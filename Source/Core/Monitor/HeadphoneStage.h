// Mateo Infinity Pro - listening on headphones (etap M7): the last stage of the monitor chain when the
// output of an instance is SŁUCHAWKI instead of the speakers.
//   1. the bus becomes two ear signals: through the virtual control room (one binaural room impulse
//      response per speaker and ear, a shared late tail; partitioned convolution, latency of one short
//      partition) or by the ITU-R BS.775 downmix (a stereo bus passes untouched);
//   2. the headphone correction: preamp + parametric filters of the headphone profile;
//   3. a protective limiter at -0.2 dBFS (only when 1 or 2 changes the sound).
// The ears go to L and P of the bus; every other channel is silent. Like the speaker stage it runs
// only when listening is allowed (MONITOR, Standalone), swaps its data without locks or allocation and
// fades every change.
#pragma once

#include "MonitorEngine.h"
#include "../DSP/Biquad.h"
#include "../DSP/Filters.h"
#include "../DSP/Fir.h"
#include "../Headphone/HeadphoneProfile.h"
#include "../Spatial/VirtualRoom.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace mateo::monitor
{

struct HeadphoneSettings
{
    bool active = false;            // listening on headphones is allowed now
    bool virtualRoom = false;       // binaural virtual control room
    bool eq = false;                // headphone correction
    int latency = 0;                // reported to the host (kept as a delay when the room cannot be heard)
    bool lfePlus10 = false;
};

class HeadphoneStage
{
public:
    static constexpr int kMaxChannels = 16, kMaxSpeakers = 8, kMaxBands = headphone::kMaxHeadphoneBands;
    static constexpr double kLimitDbfs = -0.2, kMaxEarlyS = 0.25, kMaxLateS = 1.6;

    static int earlyPartition (double fs) noexcept;     // 128 at 44.1 / 48 kHz
    static int latePartition (double fs) noexcept;      // 512 at 44.1 / 48 kHz
    static int latencyFor (double fs) noexcept { return earlyPartition (fs); }

    HeadphoneStage();
    // message thread
    void prepare (double fs, int maxBlock, int numChannels, const std::array<ChannelRole, kMaxChannels>& roles);
    void setBrirs (const spatial::BrirSet* set);         // nullptr removes the virtual room
    void setProfile (const headphone::HeadphoneProfile* p);
    bool hasRoom() const noexcept { return roomInstalled.load(); }
    bool hasProfile() const noexcept { return profileInstalled.load(); }
    // the speakers of the bus the virtual room needs (names "L", "P", "C", "Ls", "Ps")
    std::vector<std::string> busSpeakers() const;
    int roomLatency() const noexcept { return hasRoom() ? latencyFor (sampleRate) : 0; }

    // audio thread
    void process (double* const* ch, int numCh, int n, const HeadphoneSettings& st) noexcept;

    bool running() const noexcept { return isRunning.load(); }
    bool roomRunning() const noexcept { return isRoom.load(); }
    bool eqRunning() const noexcept { return isEq.load(); }
    double limiterDb() const noexcept { return limiterGr.load(); }
    int appliedLatency() const noexcept { return latencyNow.load(); }

private:
    struct Slot
    {
        int serial = 0;
        bool room = false, eq = false;
        // per bus channel: speaker of the room (-1 none); the LFE channel goes to C or to L / P
        std::array<int, kMaxChannels> speakerOf {};
        int speakers = 0, centre = -1, left = -1, right = -1;
        std::array<std::array<dsp::FirPartitions, 2>, kMaxSpeakers> early;
        std::array<dsp::FirPartitions, 2> late;
        int eqBands = 0;
        std::array<dsp::BiquadCoeffs, kMaxBands> coeffs {};
        double preamp = 1.0;
    };
    struct State
    {
        bool on = false, room = false, eq = false, lfe10 = false;
        int latency = 0, serial = -1;
        bool active() const noexcept { return on || latency > 0; }
        bool operator!= (const State& o) const noexcept
        {
            return on != o.on || room != o.room || eq != o.eq || lfe10 != o.lfe10 || latency != o.latency || serial != o.serial;
        }
    };
    void publish();
    void build (Slot& s) const;
    State desired (const Slot& s, const HeadphoneSettings& st) const noexcept;
    void load (const Slot& s, const State& a) noexcept;

    double sampleRate = 48000.0;
    int channels = 2, blockMax = 512, busL = -1, busR = -1, busC = -1, busLs = -1, busRs = -1, busLfe = -1;
    std::array<ChannelRole, kMaxChannels> role {};
    std::array<Slot, 3> slots;
    static constexpr int kDirty = 4;
    std::atomic<int> middle { 1 };
    int back = 2, front = 0, serialCounter = 0;
    State applied;
    dsp::RealFft fftEarly, fftLate;
    std::array<std::array<dsp::PartitionedConvolver, 2>, kMaxSpeakers> convEarly;
    std::array<dsp::PartitionedConvolver, 2> convLate;
    std::array<std::array<dsp::Biquad, kMaxBands>, 2> eqFilt;
    std::array<dsp::DelayLine, kMaxChannels> latDelay;
    std::vector<std::vector<double>> feeds;
    std::vector<double> ear[2], tmp, sum;
    std::array<double, 2> limGain { { 1.0, 1.0 } };
    double release = 0.999, lfeGain = 1.0;
    SwitchFade fade;
    std::atomic<bool> isRunning { false }, isRoom { false }, isEq { false }, roomInstalled { false }, profileInstalled { false };
    std::atomic<int> latencyNow { 0 };
    std::atomic<double> limiterGr { 0.0 };
    std::mutex lock;
    std::unique_ptr<spatial::BrirSet> storedRoom;
    std::unique_ptr<headphone::HeadphoneProfile> storedProfile;
};

} // namespace mateo::monitor
