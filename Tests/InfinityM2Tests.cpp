// Etap M2 verification (Mateo Infinity Pro 3.0): BS.1770 loudness against EBU Tech 3341 / 3342,
// true peak, playback-device presets, reference match, the MIX / MONITOR chain (bit exactness,
// offline export, locks, click-free switching), real-time safety and CPU.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Analysis/Loudness.h"
#include "../Source/Core/Analysis/ReferenceMatch.h"
#include "../Source/Core/DSP/Resampler.h"
#include "../Source/Core/Monitor/InfinityChain.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>

using namespace mateo;
using namespace mateo::analysis;
using namespace mateo::monitor;

//==============================================================================
// allocation counter (real-time safety): counts operator new while armed
// shared with the other test files through AllocCounter.h
std::atomic<bool> gCountAllocs { false };
std::atomic<long> gAllocs { 0 };

void* operator new (std::size_t n)
{
    if (gCountAllocs.load (std::memory_order_relaxed)) gAllocs.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
// etap M12: every form of new / delete on the same malloc / free (found by AddressSanitizer: the library's
// temporary buffers use the nothrow and array forms)
void* operator new[] (std::size_t n) { return operator new (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept
{
    if (gCountAllocs.load (std::memory_order_relaxed)) gAllocs.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (n > 0 ? n : 1);
}
void* operator new[] (std::size_t n, const std::nothrow_t& t) noexcept { return operator new (n, t); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }

namespace
{
    constexpr double kTwoPi = 6.283185307179586;

    // stereo sine segments (amplitude in dBFS peak) -> integrated / momentary / short-term
    struct Seg { double dbfs, seconds; };

    std::unique_ptr<LoudnessMeter> runSegments (const std::vector<Seg>& segs, double fs, int channels = 2, double hz = 1000.0)
    {
        auto m = std::make_unique<LoudnessMeter>();
        m->prepare (fs, channels);
        std::vector<double> buf (1024);
        std::vector<const double*> ch (static_cast<size_t> (channels), buf.data());
        long t = 0;
        for (const auto& s : segs)
        {
            const double a = std::pow (10.0, s.dbfs / 20.0);
            const long total = static_cast<long> (std::lround (s.seconds * fs));
            for (long off = 0; off < total; off += 1024)
            {
                const int len = static_cast<int> (std::min<long> (1024, total - off));
                for (int i = 0; i < len; ++i) buf[static_cast<size_t> (i)] = a * std::sin (kTwoPi * hz * static_cast<double> (t + i) / fs);
                t += len;
                m->process (ch.data(), channels, len);
            }
        }
        return m;
    }

    // Paul Kellet's pink noise filter
    struct Pink
    {
        double b[7] {};
        double next (double w)
        {
            b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
            b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
            const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
            b[6] = w * 0.115926;
            return p * 0.11;
        }
    };

    // stereo pink noise with L/R correlation 0.5
    struct CorrelatedPink
    {
        explicit CorrelatedPink (unsigned seed) : rng (seed) {}
        void next (double& l, double& r)
        {
            const double c = pc.next (g (rng)), u1 = p1.next (g (rng)), u2 = p2.next (g (rng));
            l = 0.70710678 * (c + u1);
            r = 0.70710678 * (c + u2);
        }
        std::mt19937 rng;
        std::normal_distribution<double> g { 0.0, 1.0 };
        Pink pc, p1, p2;
    };

    double lufsOf (const std::vector<double>& l, const std::vector<double>& r, double fs)
    {
        auto m = std::make_unique<LoudnessMeter>();
        m->prepare (fs, 2);
        const double* ch[2] = { l.data(), r.data() };
        m->process (ch, 2, static_cast<int> (l.size()));
        return m->integrated();
    }
}

//==============================================================================
MTEST (M2_KWeighting_MatchesBS1770TableAt48k)
{
    dsp::BiquadCoeffs s, h;
    kWeighting (48000.0, s, h);
    CHECK_NEAR (s.b0, 1.53512485958697, 1e-6);
    CHECK_NEAR (s.b1, -2.69169618940638, 1e-6);
    CHECK_NEAR (s.b2, 1.19839281085285, 1e-6);
    CHECK_NEAR (s.a1, -1.69065929318241, 1e-6);
    CHECK_NEAR (s.a2, 0.73248077421585, 1e-6);
    CHECK_NEAR (h.a1, -1.99004745483398, 1e-6);
    CHECK_NEAR (h.a2, 0.99007225036621, 1e-6);
}

MTEST (M2_Loudness_EBU3341_ConstantSines)
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        auto a = runSegments ({ { -23.0, 20.0 } }, fs);
        auto b = runSegments ({ { -33.0, 20.0 } }, fs);
        mtest::report ("fs " + std::to_string (static_cast<int> (fs)) + ": -23 dBFS sine, I [LUFS]", a->integrated());
        CHECK_NEAR (a->integrated(), -23.0, 0.1);
        CHECK_NEAR (a->momentary(), -23.0, 0.1);
        CHECK_NEAR (a->shortTerm(), -23.0, 0.1);
        CHECK_NEAR (b->integrated(), -33.0, 0.1);
    }
    // one channel, 0 dBFS, 1 kHz: -3.01 LUFS (BS.1770 calibration)
    auto mono = runSegments ({ { 0.0, 10.0 } }, 48000.0, 1);
    CHECK_NEAR (mono->integrated(), -3.01, 0.05);
}

MTEST (M2_Loudness_EBU3341_Gating)
{
    auto c3 = runSegments ({ { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 } }, 48000.0);
    auto c4 = runSegments ({ { -72.0, 10.0 }, { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 }, { -72.0, 10.0 } }, 48000.0);
    auto c5 = runSegments ({ { -26.0, 20.0 }, { -20.0, 20.1 }, { -26.0, 20.0 } }, 48000.0);
    mtest::report ("Tech 3341 case 3 [LUFS]", c3->integrated());
    mtest::report ("Tech 3341 case 4 [LUFS]", c4->integrated());
    mtest::report ("Tech 3341 case 5 [LUFS]", c5->integrated());
    CHECK_NEAR (c3->integrated(), -23.0, 0.1);
    CHECK_NEAR (c4->integrated(), -23.0, 0.1);
    CHECK_NEAR (c5->integrated(), -23.0, 0.1);
}

MTEST (M2_Loudness_SurroundWeight)
{
    // the same sine in a surround channel (weight 1.41) reads 1.49 dB louder than in a front channel
    auto front = std::make_unique<LoudnessMeter>();
    auto side = std::make_unique<LoudnessMeter>();
    front->prepare (48000.0, 6);
    side->prepare (48000.0, 6);
    side->setChannelWeight (4, 1.41);
    std::vector<double> sig (48000 * 5), zero (sig.size(), 0.0);
    for (size_t i = 0; i < sig.size(); ++i) sig[i] = 0.1 * std::sin (kTwoPi * 1000.0 * static_cast<double> (i) / 48000.0);
    const double* f[6] = { sig.data(), zero.data(), zero.data(), zero.data(), zero.data(), zero.data() };
    const double* s[6] = { zero.data(), zero.data(), zero.data(), zero.data(), sig.data(), zero.data() };
    front->process (f, 6, static_cast<int> (sig.size()));
    side->process (s, 6, static_cast<int> (sig.size()));
    CHECK_NEAR (side->integrated() - front->integrated(), 10.0 * std::log10 (1.41), 0.02);
}

MTEST (M2_LoudnessRange_EBU3342)
{
    auto c1 = runSegments ({ { -20.0, 20.0 }, { -30.0, 20.0 } }, 48000.0);
    auto c2 = runSegments ({ { -20.0, 20.0 }, { -15.0, 20.0 } }, 48000.0);
    auto c3 = runSegments ({ { -40.0, 20.0 }, { -20.0, 20.0 } }, 48000.0);
    auto c4 = runSegments ({ { -50.0, 20.0 }, { -35.0, 20.0 }, { -20.0, 20.0 }, { -35.0, 20.0 }, { -50.0, 20.0 } }, 48000.0);
    mtest::report ("Tech 3342 case 1 LRA [LU] (want 10)", c1->loudnessRange());
    mtest::report ("Tech 3342 case 2 LRA [LU] (want 5)", c2->loudnessRange());
    mtest::report ("Tech 3342 case 3 LRA [LU] (want 20)", c3->loudnessRange());
    mtest::report ("Tech 3342 case 4 LRA [LU] (want 15)", c4->loudnessRange());
    CHECK_NEAR (c1->loudnessRange(), 10.0, 1.0);
    CHECK_NEAR (c2->loudnessRange(), 5.0, 1.0);
    CHECK_NEAR (c3->loudnessRange(), 20.0, 1.0);
    CHECK_NEAR (c4->loudnessRange(), 15.0, 1.0);
}

MTEST (M2_TruePeak_InterSamplePeaks)
{
    // continuous sines of amplitude 0.5 (-6.02 dBTP) at phases that hide the peak between samples
    const double want = 20.0 * std::log10 (0.5);
    double worstLow = 0.0, worstHigh = 0.0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double hz : { 997.0, 5000.0, 10000.0, 12000.0, 15000.0 })
            for (double ph : { 0.0, 0.25, 0.5, 0.785398 })
            {
                TruePeakDetector d;
                d.prepare (fs);
                double peak = 0.0, samplePeak = 0.0;
                for (int i = 0; i < static_cast<int> (fs * 0.2); ++i)
                {
                    const double x = 0.5 * std::sin (kTwoPi * hz * i / fs + ph);
                    samplePeak = std::max (samplePeak, std::abs (x));
                    if (i > 200) peak = std::max (peak, d.process (x)); else d.process (x);
                }
                const double err = 20.0 * std::log10 (peak) - want;
                worstLow = std::min (worstLow, err);
                worstHigh = std::max (worstHigh, err);
            }
    mtest::report ("true peak, worst under-read [dB]", worstLow);
    mtest::report ("true peak, worst over-read [dB]", worstHigh);
    CHECK (worstLow >= -0.4);
    CHECK (worstHigh <= 0.2);

    // the sample peak of fs/4 at 45 degrees is 3 dB low; the true peak meter must see the full amplitude
    TruePeakDetector d;
    d.prepare (48000.0);
    double peak = 0.0;
    for (int i = 0; i < 4800; ++i) peak = std::max (peak, d.process (0.5 * std::sin (kTwoPi * 12000.0 * i / 48000.0 + 0.785398)));
    CHECK_NEAR (20.0 * std::log10 (peak), want, 0.1);
}

MTEST (M2_TranslationPresets_LevelMatched)
{
    for (double fs : { 44100.0, 48000.0 })
    {
        for (int p = 1; p <= static_cast<int> (translationPresets().size()); ++p)
        {
            MonitorEngine m;
            m.prepare (fs, 2, { ChannelRole::Left, ChannelRole::Right });
            m.setPreset (p);
            CorrelatedPink noise (100u + static_cast<unsigned> (p));
            const int n = static_cast<int> (fs * 12.0);
            std::vector<double> l (static_cast<size_t> (n)), r (l.size()), ol (l.size()), orr (l.size());
            for (int i = 0; i < n; ++i) noise.next (l[static_cast<size_t> (i)], r[static_cast<size_t> (i)]);
            ol = l; orr = r;
            for (int off = 0; off < n; off += 512)
            {
                double* ch[2] = { ol.data() + off, orr.data() + off };
                m.process (ch, 2, std::min (512, n - off));
            }
            // skip the 10 ms fade-in at the start
            const size_t skip = static_cast<size_t> (fs * 0.5);
            std::vector<double> il (l.begin() + static_cast<long> (skip), l.end()), ir (r.begin() + static_cast<long> (skip), r.end());
            std::vector<double> xl (ol.begin() + static_cast<long> (skip), ol.end()), xr (orr.begin() + static_cast<long> (skip), orr.end());
            const double diff = lufsOf (xl, xr, fs) - lufsOf (il, ir, fs);
            if (fs == 48000.0)
                mtest::report (std::string ("preset ") + translationPresets()[static_cast<size_t> (p - 1)].name + " loudness change [LU]", diff);
            CHECK (std::abs (diff) <= 0.2);
        }
    }
}

MTEST (M2_Resampler_QualityAndRate)
{
    const double fsIn = 44100.0, fsOut = 48000.0;
    std::vector<float> x (44100 * 2);
    for (size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (0.5 * std::sin (kTwoPi * 1000.0 * static_cast<double> (i) / fsIn));
    dsp::SincResampler rs (fsIn, fsOut);
    const auto y = rs.process (x.data(), static_cast<int> (x.size()));
    CHECK (std::abs (static_cast<double> (y.size()) - 96000.0) <= 1.0);
    // least-squares fit of a 1 kHz sine on the interior; residual = everything else
    double sc = 0, ss = 0, cc = 0, ys = 0, yc = 0;
    const size_t a = 2000, b = y.size() - 2000;
    for (size_t i = a; i < b; ++i)
    {
        const double ph = kTwoPi * 1000.0 * static_cast<double> (i) / fsOut;
        const double s = std::sin (ph), c = std::cos (ph);
        ss += s * s; cc += c * c; sc += s * c; ys += y[i] * s; yc += y[i] * c;
    }
    const double det = ss * cc - sc * sc;
    const double A = (ys * cc - yc * sc) / det, B = (yc * ss - ys * sc) / det;
    double res = 0, sig = 0;
    for (size_t i = a; i < b; ++i)
    {
        const double ph = kTwoPi * 1000.0 * static_cast<double> (i) / fsOut;
        const double fit = A * std::sin (ph) + B * std::cos (ph);
        res += (y[i] - fit) * (y[i] - fit);
        sig += fit * fit;
    }
    const double thdn = 10.0 * std::log10 (res / sig);
    mtest::report ("resampler 44.1 -> 48 kHz, THD+N [dB]", thdn);
    CHECK (thdn < -80.0);
    CHECK_NEAR (std::sqrt (A * A + B * B), 0.5, 0.005);
}

MTEST (M2_ReferenceTrack_Analysis)
{
    const double fs = 48000.0;
    std::vector<float> l (static_cast<size_t> (fs * 20)), r (l.size());
    for (size_t i = 0; i < l.size(); ++i)
    {
        const double v = std::pow (10.0, -18.0 / 20.0) * std::sin (kTwoPi * 1000.0 * static_cast<double> (i) / fs);
        l[i] = static_cast<float> (v);
        r[i] = static_cast<float> (i < l.size() / 2 ? v : 0.5 * v);
    }
    auto t = analyseReference (l, r, fs, "test");
    // first half -18, second half one channel -6 dB quieter
    const double first = t->regionLufs (0.0, 10.0), second = t->regionLufs (10.0, 20.0);
    CHECK_NEAR (first, -18.0, 0.1);
    CHECK_NEAR (second, -18.0 + 10.0 * std::log10 ((1.0 + 0.25) / 2.0), 0.1);
    CHECK (t->integratedLufs > second && t->integratedLufs < first);
    CHECK_NEAR (t->truePeakDb, -18.0, 0.2);
    CHECK_NEAR (t->correlation, 1.5 / std::sqrt (2.0 * 1.25), 0.005);   // R = L, then R = L / 2
    CHECK (t->spectrumDb.size() == compareBandCentres().size());
}

//==============================================================================
namespace
{
    std::vector<ChannelRole> stereoRoles() { return { ChannelRole::Left, ChannelRole::Right }; }
    std::vector<ChannelRole> roles51() { return { ChannelRole::Left, ChannelRole::Right, ChannelRole::Centre, ChannelRole::Lfe, ChannelRole::SurroundLeft, ChannelRole::SurroundRight }; }

    std::unique_ptr<engine::AnalogEngine> makeEngine (double fs)
    {
        auto e = std::make_unique<engine::AnalogEngine>();
        engine::EngineParams p;
        p.seed = 77;
        e->setParams (p);
        e->prepare (fs, 512);
        return e;
    }

    double testSignal (int c, long i)
    {
        return 0.3 * std::sin (kTwoPi * (220.0 + 37.0 * c) * static_cast<double> (i) / 48000.0) + 0.05 * std::sin (kTwoPi * 3100.0 * static_cast<double> (i) / 48000.0);
    }
}

MTEST (M2_Chain_MixIsBitExactAnalogMachine)
{
    // MIX: whatever the listening settings say, the output equals the analog machine alone
    auto direct = makeEngine (48000.0);
    auto viaChain = makeEngine (48000.0);
    InfinityChain chain;
    chain.prepare (48000.0, 512, 2, stereoRoles());
    ChainSettings s;
    s.mode = ListenMode::Mix;
    s.translation = 3;          // locked in MIX
    s.listenReference = true;   // locked in MIX
    std::vector<double> a (512), b (512), c (512), d (512);
    long mismatches = 0;
    for (long blk = 0; blk < 200; ++blk)
    {
        for (int i = 0; i < 512; ++i) { a[static_cast<size_t> (i)] = c[static_cast<size_t> (i)] = testSignal (0, blk * 512 + i); b[static_cast<size_t> (i)] = d[static_cast<size_t> (i)] = testSignal (1, blk * 512 + i); }
        double* p1[2] = { a.data(), b.data() };
        direct->process (p1, 2, 512);
        double* p2[2] = { c.data(), d.data() };
        chain.process (*viaChain, s, p2, 2, 512, {});
        for (int i = 0; i < 512; ++i)
            if (a[static_cast<size_t> (i)] != c[static_cast<size_t> (i)] || b[static_cast<size_t> (i)] != d[static_cast<size_t> (i)]) ++mismatches;
    }
    mtest::report ("MIX vs analog machine alone: differing samples", static_cast<double> (mismatches));
    CHECK (mismatches == 0);
    CHECK (! chain.referenceAudible.load());
    CHECK (chain.monitor().activePreset() == 0);
}

MTEST (M2_Chain_SurroundBusDelaysOtherChannels)
{
    auto e = makeEngine (48000.0);
    InfinityChain chain;
    chain.prepare (48000.0, 512, 6, roles51());
    ChainSettings s;
    const int lat = InfinityChain::latencyFor (*e, s);
    mtest::report ("analog machine latency [samples]", lat);
    std::vector<std::vector<double>> buf (6, std::vector<double> (512));
    std::vector<double> inC, outC;
    for (long blk = 0; blk < 40; ++blk)
    {
        for (int c = 0; c < 6; ++c)
            for (int i = 0; i < 512; ++i) buf[static_cast<size_t> (c)][static_cast<size_t> (i)] = testSignal (c, blk * 512 + i);
        for (int i = 0; i < 512; ++i) inC.push_back (buf[2][static_cast<size_t> (i)]);
        double* p[6];
        for (int c = 0; c < 6; ++c) p[c] = buf[static_cast<size_t> (c)].data();
        chain.process (*e, s, p, 6, 512, {});
        for (int i = 0; i < 512; ++i) outC.push_back (buf[2][static_cast<size_t> (i)]);
    }
    double maxErr = 0.0;
    for (size_t i = static_cast<size_t> (lat); i < outC.size(); ++i) maxErr = std::max (maxErr, std::abs (outC[i] - inC[i - static_cast<size_t> (lat)]));
    CHECK (lat > 0);
    CHECK (maxErr == 0.0);
}

MTEST (M2_Chain_OfflineExportHasNoListeningProcessing)
{
    // MONITOR on an offline render: no preset, no reference, no analog in monitor -> the input itself
    auto e = makeEngine (48000.0);
    InfinityChain chain;
    chain.prepare (48000.0, 512, 2, stereoRoles());
    std::vector<float> rl (48000 * 2, 0.3f), rr (rl.size(), 0.3f);
    chain.reference().install (analyseReference (rl, rr, 48000.0, "ref"));
    ChainSettings s;
    s.mode = ListenMode::Monitor;
    s.translation = 1;
    s.listenReference = true;
    s.nonRealtime = true;
    std::vector<double> a (512), b (512);
    double maxErr = 0.0;
    for (long blk = 0; blk < 100; ++blk)
    {
        for (int i = 0; i < 512; ++i) { a[static_cast<size_t> (i)] = testSignal (0, blk * 512 + i); b[static_cast<size_t> (i)] = testSignal (1, blk * 512 + i); }
        double* p[2] = { a.data(), b.data() };
        chain.process (*e, s, p, 2, 512, {});
        for (int i = 0; i < 512; ++i)
            maxErr = std::max ({ maxErr, std::abs (a[static_cast<size_t> (i)] - testSignal (0, blk * 512 + i)), std::abs (b[static_cast<size_t> (i)] - testSignal (1, blk * 512 + i)) });
    }
    CHECK (maxErr == 0.0);
    CHECK (InfinityChain::latencyFor (*e, s) == 0);

    // with "analog w odsłuchu" on, the latency stays reported, the analog itself is off offline
    s.analogInMonitor = true;
    CHECK (InfinityChain::latencyFor (*e, s) == e->latencySamples());
}

MTEST (M2_Chain_ReferenceIsLoudnessMatched)
{
    const double fs = 48000.0;
    auto e = makeEngine (fs);
    InfinityChain chain;
    chain.prepare (fs, 512, 2, stereoRoles());
    // reference: correlated pink noise about 6 dB louder than the mix
    CorrelatedPink refNoise (7u), mixNoise (8u);
    std::vector<float> rl (static_cast<size_t> (fs * 30)), rr (rl.size());
    for (size_t i = 0; i < rl.size(); ++i) { double l, r; refNoise.next (l, r); rl[i] = static_cast<float> (2.0 * l); rr[i] = static_cast<float> (2.0 * r); }
    chain.reference().install (analyseReference (rl, rr, fs, "ref"));
    ChainSettings s;
    s.mode = ListenMode::Monitor;
    std::vector<double> a (512), b (512), outL, outR;
    const int blocks = static_cast<int> (fs * 20 / 512);
    for (int blk = 0; blk < blocks; ++blk)
    {
        s.listenReference = blk * 512 >= fs * 8;          // 8 s of mix, then the reference
        for (int i = 0; i < 512; ++i) mixNoise.next (a[static_cast<size_t> (i)], b[static_cast<size_t> (i)]);
        double* p[2] = { a.data(), b.data() };
        chain.process (*e, s, p, 2, 512, {});
        if (blk * 512 >= fs * 10)
            for (int i = 0; i < 512; ++i) { outL.push_back (a[static_cast<size_t> (i)]); outR.push_back (b[static_cast<size_t> (i)]); }
    }
    const double heard = lufsOf (outL, outR, fs), mix = chain.mixMeter().integrated();
    mtest::report ("reference raw loudness [LUFS]", chain.reference().referenceLoudness());
    mtest::report ("mix loudness [LUFS]", mix);
    mtest::report ("reference as heard [LUFS]", heard);
    CHECK (chain.referenceAudible.load());
    CHECK (std::abs (heard - mix) <= 0.1);
}

MTEST (M2_Chain_SwitchingIsClickFree)
{
    const double fs = 48000.0;
    auto e = makeEngine (fs);
    InfinityChain chain;
    chain.prepare (fs, 512, 2, stereoRoles());
    // reference = the same 100 Hz sine, phase inverted: a hard cut would jump by twice the amplitude
    std::vector<float> rl (static_cast<size_t> (fs * 10)), rr (rl.size());
    for (size_t i = 0; i < rl.size(); ++i) rl[i] = rr[i] = static_cast<float> (-0.5 * std::sin (kTwoPi * 100.0 * static_cast<double> (i) / fs));
    chain.reference().install (analyseReference (rl, rr, fs, "ref"));
    chain.reference().levelMatch = false;
    ChainSettings s;
    s.mode = ListenMode::Monitor;
    std::vector<double> a (512), b (512);
    double prev = 0.0, maxStep = 0.0;
    long t = 0;
    for (int blk = 0; blk < 600; ++blk)
    {
        s.listenReference = (blk / 60) % 2 == 1;           // switch every 0.64 s
        s.analogInMonitor = (blk / 150) % 2 == 1;          // and the analog machine every 1.6 s
        s.translation = (blk / 100) % 3;                   // and the preset
        for (int i = 0; i < 512; ++i, ++t) a[static_cast<size_t> (i)] = b[static_cast<size_t> (i)] = 0.5 * std::sin (kTwoPi * 100.0 * static_cast<double> (t) / fs);
        double* p[2] = { a.data(), b.data() };
        chain.process (*e, s, p, 2, 512, {});
        for (int i = 0; i < 512; ++i)
        {
            if (blk > 2) maxStep = std::max (maxStep, std::abs (a[static_cast<size_t> (i)] - prev));
            prev = a[static_cast<size_t> (i)];
        }
    }
    mtest::report ("largest sample step while switching", maxStep);
    CHECK (maxStep < 0.06);
}

MTEST (M2_Chain_NoAllocationInProcess)
{
    const double fs = 48000.0;
    auto e = makeEngine (fs);
    auto chain = std::make_unique<InfinityChain>();
    chain->prepare (fs, 512, 6, roles51());
    std::vector<float> rl (static_cast<size_t> (fs * 4), 0.1f), rr (rl.size(), 0.1f);
    chain->reference().install (analyseReference (rl, rr, fs, "ref"));
    ChainSettings s;
    s.mode = ListenMode::Monitor;
    s.analogInMonitor = true;
    s.translation = 2;
    s.listenReference = true;
    std::vector<std::vector<double>> buf (6, std::vector<double> (512, 0.1));
    double* p[6];
    for (int c = 0; c < 6; ++c) p[c] = buf[static_cast<size_t> (c)].data();
    chain->process (*e, s, p, 6, 512, {});      // first block outside the count (pending swaps)
    gAllocs = 0;
    gCountAllocs = true;
    for (int blk = 0; blk < 400; ++blk)
    {
        s.translation = (blk / 50) % 8;
        s.listenReference = (blk / 70) % 2 == 0;
        chain->process (*e, s, p, 6, 512, {});
    }
    gCountAllocs = false;
    mtest::report ("allocations in 400 blocks", static_cast<double> (gAllocs.load()));
    CHECK (gAllocs.load() == 0);
}

MTEST (M2_Chain_CpuSixteenChannels)
{
    const double fs = 48000.0;
    auto e = makeEngine (fs);
    auto chain = std::make_unique<InfinityChain>();
    std::vector<ChannelRole> roles (16, ChannelRole::Other);
    roles[0] = ChannelRole::Left; roles[1] = ChannelRole::Right; roles[3] = ChannelRole::Lfe;
    chain->prepare (fs, 512, 16, roles);
    ChainSettings s;
    s.mode = ListenMode::Monitor;
    s.analogInMonitor = true;
    s.translation = 4;
    std::vector<std::vector<double>> buf (16, std::vector<double> (512));
    double* p[16];
    for (int c = 0; c < 16; ++c) p[c] = buf[static_cast<size_t> (c)].data();
    const int blocks = static_cast<int> (fs * 5 / 512);
    const auto t0 = std::chrono::steady_clock::now();
    for (int blk = 0; blk < blocks; ++blk)
    {
        for (int c = 0; c < 16; ++c)
            for (int i = 0; i < 512; ++i) buf[static_cast<size_t> (c)][static_cast<size_t> (i)] = testSignal (c, blk * 512 + i);
        chain->process (*e, s, p, 16, 512, {});
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double pct = 100.0 * secs / 5.0;
    mtest::report ("16 channels, analog + preset + meters: % of one core", pct);
    CHECK (pct < 100.0);
}
