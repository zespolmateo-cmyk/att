// Mateo Infinity Pro - listening to an Ambisonics scene (etap M9). The stage of an instance whose bus
// is Ambisonics (orders 1-3: 4, 9 or 16 channels; in the DAW in == out) and of the Standalone program
// SCENA PRZESTRZENNA:
//   1. the input format (AmbiX = ACN / SN3D, N3D, FuMa) becomes AmbiX;
//   2. the scene is turned (yaw, pitch, roll; the matrix glides over a block, no clicks);
//   3. it is decoded: to the speakers of a layout (feeds in the channel order of the layout, from the
//      first channel; the rest of the bus silent) or binaurally to headphones (L and P in the first
//      two channels, a MIMO partitioned convolution with the latency of one short partition);
//   4. headphones: the correction of the headphone profile (M7);
//   5. a protective limiter at -0.2 dBFS.
// Like the other listening stages it runs only when listening is allowed (MONITOR, Standalone,
// real time), swaps its data without locks or allocation and fades every change. Off, it does not
// touch a sample (MIX stays bit for bit the input).
#pragma once

#include "MonitorEngine.h"
#include "HeadphoneStage.h"
#include "../DSP/Biquad.h"
#include "../DSP/Filters.h"
#include "../DSP/Fir.h"
#include "../Headphone/HeadphoneProfile.h"
#include "../Spatial/AmbiDecoder.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace mateo::monitor
{

enum class AmbiTarget { Speakers = 0, Headphones = 1 };

struct AmbiSettings
{
    bool active = false;                          // listening allowed now
    AmbiTarget target = AmbiTarget::Speakers;
    ambi::Norm format = ambi::Norm::SN3D;
    ambi::Rotation rotation {};
    bool eq = false;                              // headphone correction (headphones only)
    int latency = 0;                              // reported to the host (kept as a delay when off)
};

class AmbisonicStage
{
public:
    static constexpr int kMaxChannels = ambi::kMaxChannels, kMaxBands = headphone::kMaxHeadphoneBands;
    static constexpr double kLimitDbfs = -0.2, kMaxFilterS = 0.05;
    static int partition (double fs) noexcept { return HeadphoneStage::earlyPartition (fs); }

    AmbisonicStage();
    // message thread
    void prepare (double fs, int maxBlock, int order, int busChannels);
    int order() const noexcept { return sceneOrder; }
    void setDecoder (const ambi::SpeakerDecoder* d);          // nullptr removes it
    void setBinaural (const ambi::BinauralDecoder* b);
    void setProfile (const headphone::HeadphoneProfile* p);
    bool hasDecoder() const noexcept { return decoderInstalled.load(); }
    bool hasBinaural() const noexcept { return binauralInstalled.load(); }
    bool hasProfile() const noexcept { return profileInstalled.load(); }
    int latencyFor (AmbiTarget t) const noexcept { return t == AmbiTarget::Headphones && hasBinaural() ? partition (sampleRate) : 0; }

    // audio thread: ch[0..numCh) in place
    void process (double* const* ch, int numCh, int n, const AmbiSettings& st) noexcept;
    // any thread: the next block starts from silence (a source that was paused comes back)
    void requestReset() noexcept { resetRequest = true; }

    bool running() const noexcept { return isRunning.load(); }
    int appliedTarget() const noexcept { return targetNow.load(); }     // -1 off, 0 speakers, 1 headphones
    double limiterDb() const noexcept { return limiterGr.load(); }
    int appliedLatency() const noexcept { return latencyNow.load(); }
    double outputPeak (int ch) const noexcept { return ch >= 0 && ch < kMaxChannels ? peaks[static_cast<size_t> (ch)].load() : 0.0; }
    void resetPeaks() noexcept { for (auto& p : peaks) p = 0.0; }

private:
    struct Slot
    {
        int serial = 0;
        bool speakers = false, binaural = false, eq = false;
        int outs = 0;                                          // channels of the layout
        std::array<double, kMaxChannels * kMaxChannels> matrix {};
        dsp::MimoFilters bin;
        int eqBands = 0;
        std::array<dsp::BiquadCoeffs, kMaxBands> coeffs {};
        double preamp = 1.0;
    };
    struct State
    {
        bool on = false, eq = false;
        int target = -1, latency = 0, serial = -1;
        ambi::Norm format = ambi::Norm::SN3D;
        bool active() const noexcept { return on || latency > 0; }
        bool operator!= (const State& o) const noexcept
        {
            return on != o.on || eq != o.eq || target != o.target || latency != o.latency || serial != o.serial || format != o.format;
        }
    };
    void publish();
    void build (Slot& s) const;
    State desired (const Slot& s, const AmbiSettings& st) const noexcept;
    void load (const Slot& s, const State& a) noexcept;

    double sampleRate = 48000.0;
    int blockMax = 512, sceneOrder = 1, sceneChannels = 4, busCh = 4;
    std::array<Slot, 3> slots;
    static constexpr int kDirty = 4;
    std::atomic<int> middle { 1 };
    int back = 2, front = 0, serialCounter = 0;
    State applied;
    dsp::RealFft fft;
    dsp::MimoConvolver conv;
    ambi::ShRotator rotator;
    std::array<double, kMaxChannels * kMaxChannels> rotNow {}, rotNext {};
    ambi::Rotation rotApplied {};
    bool rotIdentity = true;
    std::array<std::array<dsp::Biquad, kMaxBands>, 2> eqFilt;
    std::array<dsp::DelayLine, kMaxChannels> latDelay;
    std::vector<std::vector<double>> a, b;                     // scene (converted, rotated), outputs
    std::array<double, kMaxChannels> limGain {};
    double release = 0.999;
    SwitchFade fade;
    std::atomic<bool> resetRequest { false };
    std::atomic<bool> isRunning { false }, decoderInstalled { false }, binauralInstalled { false }, profileInstalled { false };
    std::atomic<int> latencyNow { 0 }, targetNow { -1 };
    std::atomic<double> limiterGr { 0.0 };
    std::array<std::atomic<double>, kMaxChannels> peaks {};
    std::mutex lock;
    std::unique_ptr<ambi::SpeakerDecoder> storedDecoder;
    std::unique_ptr<ambi::BinauralDecoder> storedBinaural;
    std::unique_ptr<headphone::HeadphoneProfile> storedProfile;
};

} // namespace mateo::monitor
