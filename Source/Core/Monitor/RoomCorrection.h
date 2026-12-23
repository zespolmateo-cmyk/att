// Mateo Infinity Pro - speaker stage of the monitor chain: bass management (etap M6), room correction
// (etap M5, IIR / FIR since M6) and the speaker protection limiter.
// A correction profile (made by ACOUSTIC LAB in the Standalone program, read by every instance)
// gives each speaker parametric EQ bands, a gain and a delay, and the subwoofer alignment for every
// crossover. The stage runs only when listening is allowed (MONITOR or Standalone, never in MIX, never
// in an offline export). Profiles are swapped without locks or allocation on the audio thread; every
// change is faded (10 ms out, 10 ms in).
//   NAGRANIE (recording): the EQ runs as minimum phase biquads, no latency.
//   MIKS (mixing): the same magnitude as FIR filters. MIESZANA (mixed) phase keeps the bands below
//   250 Hz minimum phase (room modes are minimum phase, no pre-ringing) and makes everything above
//   linear phase; LINIOWA makes all bands linear phase. The latency is reported to the host; when the
//   FIR cannot run (A/B, offline export) the same latency is kept as a plain delay.
// A protective peak limiter at -0.2 dBFS runs on every channel the stage changes.
#pragma once

#include "BassManager.h"
#include "MonitorEngine.h"
#include "../DSP/Filters.h"
#include "../DSP/Fir.h"
#include "../DSP/ParametricEq.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace mateo::monitor
{

enum class PhaseMode { Minimum = 0, Mixed = 1, Linear = 2 };

struct CorrectionProfile
{
    struct Channel
    {
        std::string speaker;                  // "L", "P", "SUB", ...
        ChannelRole role = ChannelRole::Left;
        std::vector<dsp::EqBand> bands;
        double gainDb = 0.0, delayMs = 0.0;
        // etap M10: the measured position of the speaker (IMMERSIVE LAB), for the decoder of "Twój system"
        bool placed = false;
        double az = 0.0, el = 0.0;
    };
    std::string name, target, created;
    std::vector<Channel> channels;
    double bypassMatchDb = 0.0;               // gain of the uncorrected sound in an A/B comparison
    std::vector<BassAlignment> bass;          // etap M6: subwoofer alignment per crossover and phase mode

    // highest gain of one channel between 10 Hz and 20 kHz (EQ + gain)
    double channelMaxGainDb (const Channel& c, double fs = 48000.0) const;
    // checks every value; error in Polish
    bool validate (std::string& error) const;
    const BassAlignment* alignmentFor (double hz, int phaseMode) const noexcept;
    // etap M10: every speaker that is not a subwoofer has its measured position (at least three of them)
    bool hasPlacedSystem() const noexcept;
};

ChannelRole roleForSpeaker (const std::string& name, bool isSub);
// etap M10: the same speaker under its other names (SUB = LFE, R = P, Rs = Ps ...)
bool sameSpeaker (const std::string& a, const std::string& b);

struct StageSettings
{
    bool correction = false;        // the correction profile is heard
    bool compare = false;           // A/B: correction bypassed at matched loudness
    bool fir = false;               // MIKS: FIR in the chosen phase mode; NAGRANIE: biquads
    int latency = 0;                // latency the host was told about (MIKS); kept as a delay when the FIR is not heard
    bool bass = false;              // bass management
    double crossoverHz = 80.0;
    bool lfePlus10 = false;
};

class RoomCorrection
{
public:
    static constexpr int kMaxChannels = 16, kMaxBands = 16;
    static constexpr double kMaxDelayMs = 50.0, kMaxGainDb = 6.0, kLimitDbfs = -0.2, kMixedSplitHz = 250.0;

    RoomCorrection();

    // FIR sizes at a sample rate: mixed 4096 taps at 48 kHz (48 ms), linear 32768 taps (363 ms)
    static int firTaps (PhaseMode m, double fs) noexcept;
    static int firPartition (PhaseMode m, double fs) noexcept;
    static int firLatencyFor (PhaseMode m, double fs) noexcept;   // taps / 2 + one partition; 0 for Minimum

    // message thread (no audio running): allocates. names (etap M10): the speaker of every bus channel
    // ("L", "P", "C", "LFE", "Ls", "Lss", "Lrs", "Lw", "Ltf", "Ltm", "Ltr" ...; empty when unknown): a profile
    // channel goes to the channel of its own name first; a channel of a classic profile (L, P, C, SUB,
    // Ls, Ps) that finds no name goes by its role as before
    void prepare (double fs, int numChannels, const std::array<ChannelRole, kMaxChannels>& roles,
                  const std::array<std::string, kMaxChannels>& names = {});
    // message thread: install a checked profile (nullptr removes it)
    void setProfile (const CorrectionProfile* p);
    // message thread: phase mode of MIKS (Mixed or Linear); redesigns the FIR filters
    void setPhaseMode (PhaseMode m);
    PhaseMode phaseMode() const noexcept { return mode.load(); }

    // audio thread
    void process (double* const* ch, int numCh, int n, const StageSettings& st) noexcept;
    // etap M5 form: NAGRANIE, no bass management
    void process (double* const* ch, int numCh, int n, bool enabled, bool compare) noexcept
    {
        StageSettings st;
        st.correction = enabled;
        st.compare = compare;
        process (ch, numCh, n, st);
    }

    // what the host must be told in MIKS with the correction on (0 when no profile reaches this bus)
    int firLatency() const noexcept { return nominalLatency.load(); }
    double firErrorDb() const noexcept { return nominalError.load(); }    // largest |FIR - EQ| 20 Hz - 20 kHz of the installed profile
    bool hasProfile() const noexcept { return profileInstalled.load(); }
    bool bassRoutable() const noexcept { return bm.routable(); }
    int lfeChannel() const noexcept { return bm.lfeChannel(); }

    bool running() const noexcept { return isRunning.load(); }           // filters in the signal now
    bool comparing() const noexcept { return isComparing.load(); }
    bool firRunning() const noexcept { return isFir.load(); }
    bool bassRunning() const noexcept { return isBass.load(); }
    int appliedLatency() const noexcept { return latencyNow.load(); }
    double bassSubDelayMs() const noexcept { return bassSubMs.load(); }
    double bassMainsDelayMs() const noexcept { return bassMainsMs.load(); }
    bool bassInverted() const noexcept { return bassInv.load(); }
    bool bassAligned() const noexcept { return bassFromMeasurement.load(); }
    double limiterDb() const noexcept { return limiterGr.load(); }        // highest gain reduction of the last block
    int correctedChannels() const noexcept { return mapped.load(); }     // channels of the bus that the profile reaches

private:
    struct Slot
    {
        int serial = 0;
        bool valid = false;
        PhaseMode mode = PhaseMode::Mixed;
        std::array<int, kMaxChannels> bands {}, iirInFir {};          // bands; of them, minimum phase in the FIR modes
        std::array<std::array<dsp::BiquadCoeffs, kMaxBands>, kMaxChannels> coeffs {}, coeffsLow {};   // all (profile order) / minimum phase part of MIESZANA
        std::array<double, kMaxChannels> gain {};
        std::array<int, kMaxChannels> delay {};
        std::array<bool, kMaxChannels> used {};
        std::array<dsp::FirPartitions, kMaxChannels> fir;              // empty: no linear phase bands
        double bypassGain = 1.0, firError = 0.0;
        int usedChannels = 0, latency = 0;
        std::vector<BassAlignment> bass;
    };
    struct State
    {
        bool on = false, compare = false, fir = false, bass = false, lfe10 = false;
        int latency = 0, serial = -1;
        double fc = 0.0;
        bool active() const noexcept { return on || bass || latency > 0; }
        bool operator== (const State& o) const noexcept
        {
            return on == o.on && compare == o.compare && fir == o.fir && bass == o.bass && lfe10 == o.lfe10
                && latency == o.latency && serial == o.serial && fc == o.fc;
        }
        bool operator!= (const State& o) const noexcept { return ! (*this == o); }
    };
    void build (Slot& s, const CorrectionProfile* p, PhaseMode m) const;
    void publish();                                                  // message thread, profileLock held
    State desired (const Slot& s, const StageSettings& st) const noexcept;
    void load (const Slot& s, const State& a) noexcept;

    double sampleRate = 48000.0;
    int channels = 2;
    std::array<ChannelRole, kMaxChannels> role {};
    std::array<std::string, kMaxChannels> busName {};
    std::array<Slot, 3> slots;
    static constexpr int kDirty = 4;
    std::atomic<int> middle { 1 };
    int back = 2, front = 0;                 // message thread / audio thread
    int serialCounter = 0;
    State applied;
    dsp::RealFft fftMixed, fftLinear;
    std::array<std::array<dsp::Biquad, kMaxBands>, kMaxChannels> filt;
    std::array<int, kMaxChannels> iirNow {}, latUse {};
    std::array<bool, kMaxChannels> convNow {}, limitNow {};
    std::array<dsp::PartitionedConvolver, kMaxChannels> convMixed, convLinear;
    std::array<dsp::DelayLine, kMaxChannels> delays, latDelay;
    std::array<double, kMaxChannels> limGain {};
    BassManager bm;
    double release = 0.999;
    SwitchFade fade;
    std::atomic<PhaseMode> mode { PhaseMode::Mixed };
    std::atomic<bool> isRunning { false }, isComparing { false }, isFir { false }, isBass { false }, bassInv { false }, bassFromMeasurement { false };
    std::atomic<bool> profileInstalled { false };
    std::atomic<int> mapped { 0 }, nominalLatency { 0 }, latencyNow { 0 };
    std::atomic<double> limiterGr { 0.0 }, nominalError { 0.0 }, bassSubMs { 0.0 }, bassMainsMs { 0.0 };
    std::mutex profileLock;                  // message thread only: the stored profile copy
    std::unique_ptr<CorrectionProfile> stored;
};

} // namespace mateo::monitor
