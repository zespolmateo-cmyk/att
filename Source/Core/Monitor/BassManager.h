// Mateo Infinity Pro - bass management (etap M6).
// The low end of every main speaker goes to the subwoofer: the mains get a Linkwitz-Riley 24 dB/oct
// high-pass at the crossover, the sum of the mains gets the matching low-pass and goes to the LFE
// channel of the bus, together with the LFE channel of the mix itself (optionally +10 dB, the film
// convention). High-pass + low-pass of the same Linkwitz-Riley pair add up to a flat magnitude, so when
// the subwoofer and the mains arrive in phase at the listening position nothing is lost or doubled.
// The extra delay (of the subwoofer or of the mains) and the polarity that make them arrive in phase
// come from the measurement (acoustic::designBassAlignment) or are zero.
// No allocation and no locks in process(); configure() is called by the owner between fades.
#pragma once

#include "MonitorEngine.h"
#include "../DSP/Biquad.h"
#include "../DSP/Filters.h"

#include <array>
#include <algorithm>

namespace mateo::monitor
{

struct BassAlignment
{
    double hz = 80.0;               // crossover
    int phaseMode = 0;              // phase mode of the correction it was computed for (0 minimum, 1 mixed, 2 linear)
    double subDelayMs = 0.0, mainsDelayMs = 0.0;
    bool invert = false;            // subwoofer polarity
    double lossBeforeDb = 0.0, lossAfterDb = 0.0;   // average loss of the sum against perfect addition, fc/2 - 2 fc
    double worstBeforeDb = 0.0, worstAfterDb = 0.0; // deepest point of that loss
};

class BassManager
{
public:
    static constexpr int kMaxChannels = 16;
    static constexpr double kMaxDelayMs = 20.0, kMinHz = 40.0, kMaxHz = 200.0;

    // message thread (allocates the delay lines)
    void prepare (double fs, int numChannels, const std::array<ChannelRole, kMaxChannels>& roles);
    int lfeChannel() const noexcept { return lfe; }
    int mainCount() const noexcept { return mains; }
    bool routable() const noexcept { return lfe >= 0 && mains > 0; }

    // audio thread, between fades: crossover, LFE gain, alignment. Resets the filters and delays.
    void configure (double hz, bool lfePlus10, const BassAlignment* a) noexcept;
    // audio thread: in place on the bus channels
    void process (double* const* ch, int numCh, int n) noexcept;

    double crossoverHz() const noexcept { return fc; }
    double subDelayMs() const noexcept { return subDelay.getDelay() * 1000.0 / sampleRate; }
    double mainsDelayMs() const noexcept { return mainDelayMs; }
    bool inverted() const noexcept { return invert; }

    // Linkwitz-Riley 4th order sections (two identical Butterworth biquads each)
    static dsp::BiquadCoeffs highPass (double hz, double fs) noexcept { return dsp::rbj::design (dsp::rbj::Type::HighPass, hz, 0.70710678118654752, 0.0, fs); }
    static dsp::BiquadCoeffs lowPass (double hz, double fs) noexcept { return dsp::rbj::design (dsp::rbj::Type::LowPass, hz, 0.70710678118654752, 0.0, fs); }

private:
    double sampleRate = 48000.0, fc = 80.0, lfeGain = 1.0, mainDelayMs = 0.0;
    int channels = 2, lfe = -1, mains = 0;
    bool invert = false;
    std::array<bool, kMaxChannels> isMain {};
    std::array<std::array<dsp::Biquad, 2>, kMaxChannels> hp;
    std::array<dsp::Biquad, 2> lp;
    std::array<dsp::DelayLine, kMaxChannels> mainDelay;
    dsp::DelayLine subDelay;
};

} // namespace mateo::monitor
