// Etap M4 verification: A/C weighting against IEC 61672, microphone calibration files, the three
// SPL calibration methods, the acoustic measurement against a system with a known answer
// (delay, speaker, room mode, reflection, microphone deviation), smoothing, averaging and safety.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Acoustic/AcousticMeasurement.h"
#include "../Source/Core/Acoustic/Safety.h"
#include "../Source/Core/Acoustic/Weighting.h"

#include <cmath>
#include <random>

using namespace mateo;
using namespace mateo::acoustic;

MTEST (M4_Weighting_IEC61672)
{
    struct P { double hz, a, c; };
    // nominal values of IEC 61672-1, table 3
    const P table[] = { { 31.5, -39.4, -3.0 }, { 63.0, -26.2, -0.8 }, { 100.0, -19.1, -0.3 }, { 250.0, -8.6, 0.0 },
                        { 1000.0, 0.0, 0.0 }, { 2000.0, 1.2, -0.2 }, { 4000.0, 1.0, -0.8 }, { 8000.0, -1.1, -3.0 }, { 10000.0, -2.5, -4.4 } };
    double worst = 0.0, worstHf = 0.0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        WeightingFilter a, c;
        a.prepare (Weighting::A, fs);
        c.prepare (Weighting::C, fs);
        for (const auto& p : table)
        {
            // own bound: 0.2 dB up to 2 kHz, 0.8 dB above (IEC class 1 allows 0.7 .. 3 dB there)
            const double tol = p.hz <= 2000.0 ? 0.2 : 0.8;
            const double ea = std::abs (a.responseDb (p.hz) - p.a), ec = std::abs (c.responseDb (p.hz) - p.c);
            if (p.hz <= 2000.0) worst = std::max ({ worst, ea, ec }); else worstHf = std::max ({ worstHf, ea, ec });
            CHECK (ea <= tol);
            CHECK (ec <= tol);
        }
    }
    mtest::report ("A/C weighting up to 2 kHz: worst deviation from IEC nominal [dB]", worst);
    mtest::report ("A/C weighting 4 - 10 kHz: worst deviation from IEC nominal [dB]", worstHf);
}

MTEST (M4_MicCalibrationFiles)
{
    std::string err;
    // Sonarworks-like TXT with a header and tabs
    const auto s = MicCalibration::parse ("Sonarworks Measurement Microphone\nSerial: 123\nFreq(Hz)\tGain(dB)\n20.00\t-1.20\n100.0\t-0.30\n1000.0\t0.00\n10000.0\t2.00\n20000.0\t3.50\n", "sw.txt", err);
    CHECK (s.loaded() && err.empty());
    CHECK (s.hz.size() == 5);
    CHECK_NEAR (s.deviationDb (1000.0), 0.0, 1e-9);
    CHECK_NEAR (s.deviationDb (10.0), -1.2, 1e-9);                        // held below the first point
    CHECK_NEAR (s.deviationDb (std::sqrt (1000.0 * 10000.0)), 1.0, 1e-9); // log-frequency interpolation
    // miniDSP / REW with Sens Factor and a phase column
    const auto m = MicCalibration::parse ("\"Sens Factor =-1.23dB, SERNO: 7000001\"\n10.054 -0.51 0\n20.0 -0.2 0\n1000 0 0\n", "umik.txt", err);
    CHECK (m.loaded());
    CHECK (m.hasSensFactor);
    CHECK_NEAR (m.sensFactorDb, -1.23, 1e-9);
    // decimal commas with spaces, semicolons, comma-separated values
    const auto c1 = MicCalibration::parse ("20,0 -1,5\n1000,0 0,0\n20000,0 2,5\n", "pl.txt", err);
    const auto c2 = MicCalibration::parse ("20,0;-1,5\n1000,0;0,0\n20000,0;2,5\n", "pl2.txt", err);
    const auto c3 = MicCalibration::parse ("20.0,-1.5\n1000.0,0.0\n20000.0,2.5\n", "csv.txt", err);
    for (const auto* c : { &c1, &c2, &c3 })
    {
        CHECK (c->loaded());
        CHECK_NEAR (c->deviationDb (20.0), -1.5, 1e-9);
        CHECK_NEAR (c->deviationDb (20000.0), 2.5, 1e-9);
    }
    // not a calibration file
    const auto bad = MicCalibration::parse ("<html><body>Hello</body></html>\n", "x.html", err);
    CHECK (! bad.loaded());
    CHECK (! err.empty());
}

MTEST (M4_SplCalibrationMethods)
{
    // calibrator 94 dB SPL read as a 1 kHz tone of -30 dBFS RMS
    const auto k1 = SplCalibration::fromCalibrator (std::pow (10.0, -30.0 / 20.0), 94.0);
    CHECK_NEAR (k1.offsetDb, 124.0, 1e-9);
    CHECK_NEAR (k1.spl (std::pow (10.0, -30.0 / 20.0)), 94.0, 1e-9);
    CHECK_NEAR (k1.uncertaintyDb, 0.3, 1e-12);
    // meter reading 78.5 dB(C) while the input shows -42 dBFS RMS (C weighted)
    const auto k2 = SplCalibration::fromSplMeter (std::pow (10.0, -42.0 / 20.0), 78.5);
    CHECK_NEAR (k2.offsetDb, 120.5, 1e-9);
    CHECK_NEAR (k2.uncertaintyDb, 1.5, 1e-12);
    // chain: 10 mV/Pa, +40 dB preamp, 0 dBFS = +18 dBu: 1 Pa gives 1 V, a full-scale sine is 6.15 V RMS
    const auto k3 = SplCalibration::fromChain (10.0, 40.0, 18.0);
    mtest::report ("chain calibration K [dB]", k3.offsetDb);
    CHECK_NEAR (k3.offsetDb, 112.77, 0.01);
    CHECK_NEAR (k3.spl (1.0 / (0.7745966692 * std::pow (10.0, 18.0 / 20.0) / 0.7071067812)), 93.98, 0.01);
    CHECK (! SplCalibration().valid());
}

//==============================================================================
namespace
{
    // the "room": interface latency, flight time, speaker, room mode, one reflection, microphone deviation
    struct KnownSystem
    {
        double fs = 48000.0;
        int latency = 500, flight = 336;            // 336 samples = 2.401 m at 343 m/s
        double gainDb = -12.0;
        std::vector<dsp::BiquadCoeffs> speaker, mic;
        int reflection = 144;                       // 3 ms later
        double reflectionGain = 0.3;

        KnownSystem()
        {
            using T = dsp::rbj::Type;
            speaker = { dsp::rbj::design (T::HighPass, 45.0, 0.707, 0.0, fs), dsp::rbj::design (T::Peak, 50.0, 5.0, 6.0, fs),
                        dsp::rbj::design (T::Peak, 3000.0, 2.0, -3.0, fs) };
            mic = { dsp::rbj::design (T::HighShelf, 10000.0, 0.707, 2.0, fs) };
        }
        std::vector<double> run (const std::vector<double>& x, double noiseDbfs, unsigned seed) const
        {
            std::vector<double> y (x.size(), 0.0);
            const double g = std::pow (10.0, gainDb / 20.0);
            const int d = latency + flight;
            for (size_t i = 0; i < x.size(); ++i)
            {
                double v = 0.0;
                if (static_cast<int> (i) >= d) v += x[i - static_cast<size_t> (d)];
                if (static_cast<int> (i) >= d + reflection) v += reflectionGain * x[i - static_cast<size_t> (d + reflection)];
                y[i] = g * v;
            }
            for (const auto& c : speaker) { dsp::Biquad b; b.set (c); for (auto& v : y) v = b.process (v); }
            for (const auto& c : mic) { dsp::Biquad b; b.set (c); for (auto& v : y) v = b.process (v); }
            std::mt19937 rng (seed);
            std::normal_distribution<double> nd (0.0, std::pow (10.0, noiseDbfs / 20.0));
            for (auto& v : y) v += nd (rng);
            return y;
        }
        // level the measurement must show (without the microphone deviation)
        double expectedDb (double f, double levelDbfs, double k) const
        {
            double m = 1.0;
            for (const auto& c : speaker) m *= c.magnitudeSquared (f, fs);
            const double w = constants::twoPi * f * reflection / fs;
            const double comb = std::norm (std::complex<double> (1.0 + reflectionGain * std::cos (w), -reflectionGain * std::sin (w)));
            return 10.0 * std::log10 (m * comb) + gainDb + levelDbfs - 3.0103 + k;
        }
        MicCalibration micFile() const
        {
            MicCalibration c;
            c.name = "test";
            for (double f : logGrid (10.0, 24000.0, 12)) { c.hz.push_back (f); c.db.push_back (10.0 * std::log10 (mic[0].magnitudeSquared (f, fs))); }
            return c;
        }
    };
}

MTEST (M4_AcousticMeasurement_KnownSystem)
{
    KnownSystem sys;
    const auto plan = makeSweepPlan (sys.fs, 20.0, 20000.0, -20.0);
    const auto mic = sys.run (plan.stimulus, -100.0, 1);
    std::vector<double> loop (plan.stimulus.size(), 0.0);
    for (size_t i = static_cast<size_t> (sys.latency); i < loop.size(); ++i) loop[i] = plan.stimulus[i - static_cast<size_t> (sys.latency)];
    const auto cal = sys.micFile();
    const auto spl = SplCalibration::fromCalibrator (std::pow (10.0, -30.0 / 20.0), 94.0);   // K = 124
    const auto r = analyseAcoustic (plan, mic, &loop, -1.0, &cal, spl);
    CHECK (r.ok);
    CHECK (r.timingFromLoopback);
    CHECK (r.calibrated && r.micCorrected);
    double worst = 0.0;
    for (size_t i = 0; i < r.hz.size(); ++i)
        if (r.hz[i] >= 30.0 && r.hz[i] <= 15000.0)
            worst = std::max (worst, std::abs (r.levelDb[i] - sys.expectedDb (r.hz[i], -20.0, 124.0)));
    mtest::report ("response vs known system, 30 Hz - 15 kHz: worst error [dB]", worst);
    mtest::report ("distance [m] (want 2.401)", r.distanceM);
    mtest::report ("level at 1 kHz [dB SPL]", r.levelAt1k);
    mtest::report ("SNR [dB]", r.snrDb);
    CHECK (worst < 0.5);
    CHECK_NEAR (r.systemLatencySamples, 500.0, 0.1);
    CHECK_NEAR (r.distanceM, 336.0 / 48000.0 * 343.0, 0.01);
    CHECK (r.snrDb > 60.0);
    CHECK (! r.ir.empty());

    // without the loopback cable: the loopback test result is used; without both: no distance
    const auto r2 = analyseAcoustic (plan, mic, nullptr, 500.0, &cal, spl);
    CHECK_NEAR (r2.distanceM, r.distanceM, 0.01);
    CHECK (! r2.timingFromLoopback);
    const auto r3 = analyseAcoustic (plan, mic, nullptr, -1.0, &cal, spl);
    CHECK (r3.distanceM < 0.0);

    // without the microphone file the deviation (+2 dB shelf at 10 kHz) stays in the result
    const auto r4 = analyseAcoustic (plan, mic, &loop, -1.0, nullptr, spl);
    const double at12k = valueAt (r4.hz, r4.levelDb, 12000.0) - valueAt (r.hz, r.levelDb, 12000.0);
    mtest::report ("difference at 12 kHz without the mic file [dB]", at12k);
    CHECK_NEAR (at12k, cal.deviationDb (12000.0), 0.15);
    // uncalibrated: relative levels (K not added)
    const auto r5 = analyseAcoustic (plan, mic, &loop, -1.0, &cal, SplCalibration());
    CHECK (! r5.calibrated);
    CHECK_NEAR (r.levelAt1k - r5.levelAt1k, 124.0, 1e-6);
}

MTEST (M4_AcousticMeasurement_Problems)
{
    KnownSystem sys;
    const auto plan = makeSweepPlan (sys.fs, 20.0, 20000.0, -20.0);
    // microphone not connected: only noise
    std::vector<double> silent (plan.stimulus.size());
    std::mt19937 rng (3);
    std::normal_distribution<double> nd (0.0, 1e-4);
    for (auto& v : silent) v = nd (rng);
    const auto r1 = analyseAcoustic (plan, silent, nullptr, -1.0, nullptr, SplCalibration());
    CHECK (! r1.ok);
    // overload
    sys.gainDb = 30.0;
    auto hot = sys.run (plan.stimulus, -100.0, 2);
    for (auto& v : hot) v = std::clamp (v, -1.0, 1.0);
    const auto r2 = analyseAcoustic (plan, hot, nullptr, -1.0, nullptr, SplCalibration());
    CHECK (r2.clipped);
    CHECK (! r2.ok);
    // the sweep never goes above -6 dBFS
    CHECK_NEAR (makeSweepPlan (48000.0, 20.0, 20000.0, 0.0).levelDbfs, -6.0, 1e-12);
}

MTEST (M4_SmoothingAndAveraging)
{
    const auto hz = logGrid (20.0, 20000.0, 48);
    std::vector<double> flat (hz.size(), 80.0), peaky (hz.size(), 80.0);
    for (size_t i = 0; i < hz.size(); ++i) if (std::abs (std::log2 (hz[i] / 1000.0)) < 0.02) peaky[i] = 92.0;
    const auto s1 = smoothFractional (hz, flat, 3.0);
    for (double v : s1) CHECK_NEAR (v, 80.0, 1e-9);
    const auto s2 = smoothFractional (hz, peaky, 3.0);
    CHECK (valueAt (hz, s2, 1000.0) < 86.0 && valueAt (hz, s2, 1000.0) > 80.0);
    // two positions +3 / -3 dB: power average 81.25 dB (not 80)
    std::vector<double> a (hz.size(), 83.0), b (hz.size(), 77.0);
    const auto avg = powerAverage ({ a, b });
    CHECK_NEAR (avg[10], 10.0 * std::log10 ((std::pow (10.0, 8.3) + std::pow (10.0, 7.7)) / 2.0), 1e-9);
}

MTEST (M4_SafetyRampMonitorNoise)
{
    // ramp: chain of 108 dB between output and SPL; target 75 dB SPL -> about -33 dBFS
    LevelRamp ramp;
    ramp.start (-60.0, -20.0, 75.0);
    double t = 0.0;
    while (ramp.state() == LevelRamp::State::Ramping && t < 20.0)
    {
        ramp.advance (0.01, ramp.level() + 108.0);
        t += 0.01;
    }
    CHECK (ramp.state() == LevelRamp::State::Reached);
    CHECK_NEAR (ramp.level(), -33.0, 0.1);
    // a quiet chain: the ramp stops at the output ceiling, never above it
    ramp.start (-60.0, -40.0, 75.0);
    for (int i = 0; i < 2000; ++i) ramp.advance (0.01, ramp.level() + 80.0);
    CHECK (ramp.state() == LevelRamp::State::AtCeiling);
    CHECK_NEAR (ramp.level(), -40.0, 1e-9);

    // monitor: too loud (calibrated) and overload
    SafetyMonitor m;
    m.prepare (48000.0);
    m.setLimit (true, 124.0, 93.0);
    std::vector<float> quiet (4800), loud (4800), clip (480, 0.0f);
    for (size_t i = 0; i < quiet.size(); ++i)
    {
        quiet[i] = static_cast<float> (0.0316 * std::sin (0.1 * i));      // about 88 dB SPL
        loud[i] = static_cast<float> (0.2 * std::sin (0.1 * i));          // about 104 dB SPL
    }
    clip[100] = 0.99f;
    CHECK (m.process (quiet.data(), 4800) == SafetyMonitor::Ok);
    m.reset();
    SafetyMonitor::Reason r = SafetyMonitor::Ok;
    for (int k = 0; k < 4 && r == SafetyMonitor::Ok; ++k) r = m.process (loud.data(), 4800);
    CHECK (r == SafetyMonitor::TooLoud);
    m.reset();
    CHECK (m.process (clip.data(), 480) == SafetyMonitor::Overload);

    // pink noise at the requested RMS; the subwoofer version has no treble
    PinkNoise pn, sub;
    pn.prepare (48000.0, 7u);
    sub.prepare (48000.0, 7u, 200.0);
    double e = 0.0;
    std::vector<double> sv (48000 * 4);
    for (int i = 0; i < 48000 * 4; ++i) { const double v = pn.next (0.1); e += v * v; sv[static_cast<size_t> (i)] = sub.next (0.1); }
    CHECK_NEAR (20.0 * std::log10 (std::sqrt (e / (48000 * 4))), -20.0, 0.25);   // pink noise: slow bass fluctuates
    dsp::Biquad hp1, hp2;
    hp1.set (dsp::rbj::design (dsp::rbj::Type::HighPass, 2000.0, 0.54, 0.0, 48000.0));
    hp2.set (dsp::rbj::design (dsp::rbj::Type::HighPass, 2000.0, 1.31, 0.0, 48000.0));
    double eh = 0.0, et = 0.0;
    for (double v : sv) { const double h = hp2.process (hp1.process (v)); eh += h * h; et += v * v; }
    mtest::report ("subwoofer noise: energy above 2 kHz [dB]", 10.0 * std::log10 (eh / et));
    CHECK (10.0 * std::log10 (eh / et) < -60.0);
}
