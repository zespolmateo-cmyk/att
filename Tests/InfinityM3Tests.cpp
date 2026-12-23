// Etap M3 verification: the loopback test (latency with sub-sample precision, gain, polarity,
// noise floor, a missing cable, clipping) at several sample rates
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Measure/Loopback.h"

#include <cmath>
#include <random>

using namespace mateo;
using namespace mateo::measure;

namespace
{
    // the cable: delay (fractional, windowed sinc), gain, polarity, noise
    std::vector<double> throughCable (const LoopbackSignal& s, double delay, double gainDb, bool invert, double noiseDbfs, unsigned seed = 1)
    {
        std::vector<double> y (static_cast<size_t> (s.total), 0.0);
        const int di = static_cast<int> (std::floor (delay));
        const double frac = delay - di;
        const double g = std::pow (10.0, gainDb / 20.0) * (invert ? -1.0 : 1.0);
        for (int n = 0; n < s.total; ++n)
        {
            double acc = 0.0;
            for (int k = -32; k <= 32; ++k)
            {
                const int idx = n - di - k;
                if (idx < 0 || idx >= s.total) continue;
                const double t = k - frac;   // x(n - delay) = sum x[m] sinc(n - delay - m), m = n - di - k
                const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (3.141592653589793 * t) / (3.141592653589793 * t);
                const double w = 0.5 + 0.5 * std::cos (3.141592653589793 * t / 33.0);
                acc += s.stimulus[static_cast<size_t> (idx)] * sinc * w;
            }
            y[static_cast<size_t> (n)] = g * acc;
        }
        std::mt19937 rng (seed);
        std::normal_distribution<double> nd (0.0, std::pow (10.0, noiseDbfs / 20.0));
        for (auto& v : y) v += nd (rng);
        return y;
    }
}

MTEST (M3_Loopback_LatencyGainPolarity)
{
    struct Case { double fs, delay, gainDb; bool invert; };
    const Case cases[] = { { 48000.0, 37.0, -0.5, false }, { 48000.0, 1234.0, -6.0, true }, { 48000.0, 9600.3, 3.0, false },
                           { 44100.0, 523.75, -1.2, false }, { 96000.0, 2049.5, 0.0, true }, { 48000.0, 40000.0, -10.0, false } };
    double worstLat = 0.0, worstGain = 0.0;
    for (const auto& c : cases)
    {
        const auto s = makeLoopbackSignal (c.fs, -30.0);
        const auto rec = throughCable (s, c.delay, c.gainDb, c.invert, -100.0);
        const auto r = analyseLoopback (s, rec);
        CHECK (r.ok);
        CHECK (r.inverted == c.invert);
        worstLat = std::max (worstLat, std::abs (r.latencySamples - c.delay));
        worstGain = std::max (worstGain, std::abs (r.gainDb - c.gainDb));
        CHECK_NEAR (r.latencyMs, 1000.0 * c.delay / c.fs, 0.01);
    }
    mtest::report ("loopback: worst latency error [samples]", worstLat);
    mtest::report ("loopback: worst gain error [dB]", worstGain);
    CHECK (worstLat < 0.1);
    CHECK (worstGain < 0.05);
}

MTEST (M3_Loopback_NoiseFloorAndSnr)
{
    const auto s = makeLoopbackSignal (48000.0, -30.0);
    const auto rec = throughCable (s, 1500.0, 0.0, false, -80.0, 7);
    const auto r = analyseLoopback (s, rec);
    mtest::report ("noise floor [dBFS] (want -80)", r.noiseFloorDbfs);
    mtest::report ("recorded sweep [dBFS RMS]", r.signalDbfs);
    mtest::report ("SNR [dB]", r.snrDb);
    CHECK (r.ok);
    CHECK_NEAR (r.noiseFloorDbfs, -80.0, 0.5);
    // the sweep is a sine at -30 dBFS peak: -33 dBFS RMS
    CHECK_NEAR (r.signalDbfs, -33.0, 0.3);
    CHECK_NEAR (r.snrDb, 47.0, 1.0);
    CHECK (r.impulseDb.size() > 100 && r.impulseDb[static_cast<size_t> (r.impulsePeakIndex)] > -0.1f);
}

MTEST (M3_Loopback_MissingCableAndClipping)
{
    const auto s = makeLoopbackSignal (48000.0, -30.0);
    // nothing connected: only noise on the input
    const auto none = throughCable (s, 100.0, -200.0, false, -70.0, 3);
    const auto r1 = analyseLoopback (s, none);
    CHECK (! r1.ok);
    CHECK (r1.message.find ("Brak") != std::string::npos);

    // input overloaded: +32 dB on a -30 dBFS sweep gives peaks above full scale
    auto hot = throughCable (s, 100.0, 32.0, false, -100.0, 4);
    for (auto& v : hot) v = std::clamp (v, -1.0, 1.0);
    const auto r2 = analyseLoopback (s, hot);
    CHECK (r2.clipped);
    CHECK (! r2.ok);

    // a recording that stopped early
    std::vector<double> shortRec (static_cast<size_t> (s.total / 2), 0.0);
    CHECK (! analyseLoopback (s, shortRec).ok);
}

MTEST (M3_Loopback_SignalShape)
{
    const auto s = makeLoopbackSignal (48000.0, -24.0);
    CHECK (s.total == static_cast<int> (std::lround (3.0 * 48000.0)));
    double peak = 0.0;
    for (double v : s.stimulus) peak = std::max (peak, std::abs (v));
    CHECK_NEAR (20.0 * std::log10 (peak), -24.0, 0.05);
    // silence before and after, smooth start (fade-in)
    CHECK (s.stimulus[static_cast<size_t> (s.preSilence - 1)] == 0.0);
    CHECK (std::abs (s.stimulus[static_cast<size_t> (s.preSilence + 10)]) < 1e-3 * peak + 1e-9);
    CHECK (s.stimulus.back() == 0.0);
    // level limits (speaker safety): never above -6 dBFS
    const auto hotSig = makeLoopbackSignal (48000.0, 0.0);
    CHECK_NEAR (hotSig.levelDbfs, -6.0, 1e-9);
}
