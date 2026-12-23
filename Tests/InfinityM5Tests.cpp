// Etap M5 verification: band levels, decay times (ISO 3382) on responses with a known decay, early
// reflections, resonances, room modes, background noise (NR), target curves, the parametric fit, the
// correction designer (limits, dips, levels, delays, headroom), the correction in the monitor chain
// (gain, delay, fades, limiter, MIX and offline export untouched, no allocation) and the EBU/ITU assessment.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "AllocCounter.h"
#include "../Source/Core/Acoustic/Assessment.h"
#include "../Source/Core/Acoustic/Correction.h"
#include "../Source/Core/Acoustic/RoomAnalysis.h"
#include "../Source/Core/Acoustic/AcousticMeasurement.h"
#include "../Source/Core/Monitor/InfinityChain.h"
#include "../Source/Core/Engine/AnalogEngine.h"

#include <cmath>
#include <random>

using namespace mateo;
using namespace mateo::acoustic;

namespace
{
    constexpr double kPi = 3.141592653589793;

    // impulse response: direct sound at 20 ms, then exponentially decaying noise per octave band
    // onsetMs: the diffuse field builds up over this time (0 = from the direct sound on)
    std::vector<float> syntheticIr (double fs, const std::vector<double>& t60PerOctave, double noiseFloorDb, double reverbDb = -20.0, unsigned seed = 3, double onsetMs = 0.0)
    {
        const int n = static_cast<int> (1.02 * fs), d0 = static_cast<int> (0.02 * fs);
        std::vector<double> sum (static_cast<size_t> (n), 0.0);
        const auto oct = decayOctaveCentres();
        // decay time at any frequency: interpolated between the octave values (a real room changes smoothly)
        auto tAt = [&] (double f)
        {
            if (f <= oct.front()) return t60PerOctave.front();
            if (f >= oct.back()) return t60PerOctave.back();
            size_t k = 0;
            while (k + 1 < oct.size() && oct[k + 1] < f) ++k;
            const double u = std::log (f / oct[k]) / std::log (oct[k + 1] / oct[k]);
            return t60PerOctave[k] + u * (t60PerOctave[k + 1] - t60PerOctave[k]);
        };
        std::mt19937 rng (seed);
        std::normal_distribution<double> g (0.0, 1.0);
        const double amp = std::pow (10.0, reverbDb / 20.0) * std::sqrt (3.0);     // 1/3 octaves: same total as octaves
        for (int k = -14; k <= 10; ++k)
        {
            const double fc = 1000.0 * std::pow (2.0, k / 3.0);
            std::vector<double> x (static_cast<size_t> (n), 0.0);
            for (int i = d0 + 1; i < n; ++i) x[static_cast<size_t> (i)] = g (rng);
            const double lo = fc / std::pow (2.0, 1.0 / 6.0), hi = fc * std::pow (2.0, 1.0 / 6.0);
            std::vector<dsp::BiquadCoeffs> c;
            for (double q : { 0.5176, 0.7071, 1.9319 }) c.push_back (dsp::rbj::design (dsp::rbj::Type::HighPass, lo, q, 0.0, fs));
            if (hi < 0.45 * fs) for (double q : { 0.5176, 0.7071, 1.9319 }) c.push_back (dsp::rbj::design (dsp::rbj::Type::LowPass, hi, q, 0.0, fs));
            for (const auto& kk : c) { dsp::Biquad bq; bq.set (kk); for (auto& v : x) v = bq.process (v); }
            const double t60 = tAt (fc);
            for (int i = d0 + 1; i < n; ++i)
            {
                const double t = (i - d0) / fs;
                const double build = onsetMs > 0.0 ? std::min (1.0, t / (onsetMs * 0.001)) : 1.0;
                sum[static_cast<size_t> (i)] += amp * build * build * x[static_cast<size_t> (i)] * std::exp (-6.907755 * t / t60);
            }
        }
        const double nf = std::pow (10.0, noiseFloorDb / 20.0);
        std::vector<float> ir (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i) ir[static_cast<size_t> (i)] = static_cast<float> (sum[static_cast<size_t> (i)] + nf * g (rng));
        ir[static_cast<size_t> (d0)] += 1.0f;
        return ir;
    }

    std::vector<double> grid() { return logGrid (20.0, 20000.0, 48); }

    double peakDb (double f, double f0, double q, double gain, double fs = 48000.0)
    {
        return 10.0 * std::log10 (dsp::rbj::design (dsp::rbj::Type::Peak, f0, q, gain, fs).magnitudeSquared (f, fs));
    }
    double hpDb (double f, double f0, double fs = 48000.0)
    {
        return 10.0 * std::log10 (dsp::rbj::design (dsp::rbj::Type::HighPass, f0, 0.7071, 0.0, fs).magnitudeSquared (f, fs));
    }

    std::vector<monitor::ChannelRole> stereoRoles() { return { monitor::ChannelRole::Left, monitor::ChannelRole::Right }; }
}

MTEST (M5_BandLevelsAndSmoothing)
{
    const auto hz = grid();
    std::vector<double> flat (hz.size(), 80.0);
    const auto c = bandCentres (48.0, 16500.0, 3);
    CHECK (c.size() == 26);
    CHECK_NEAR (c.front(), 49.6, 0.1);
    for (double v : bandLevels (hz, flat, c, 3)) CHECK_NEAR (v, 80.0, 1e-9);
    // a +6 dB plateau from 1 kHz: the 2 kHz band reads +6, the 500 Hz band 0
    std::vector<double> step (hz.size());
    for (size_t i = 0; i < hz.size(); ++i) step[i] = hz[i] >= 1000.0 ? 86.0 : 80.0;
    const auto lv = bandLevels (hz, step, { 500.0, 2000.0 }, 3);
    CHECK_NEAR (lv[0], 80.0, 1e-9);
    CHECK_NEAR (lv[1], 86.0, 1e-9);
    const auto sv = smoothVariable (hz, flat, 24.0, 3.0);
    for (double v : sv) CHECK_NEAR (v, 80.0, 1e-9);
    // narrow peak: lightly smoothed at 100 Hz, strongly at 8 kHz
    std::vector<double> pk (hz.size());
    for (size_t i = 0; i < hz.size(); ++i) pk[i] = 80.0 + peakDb (hz[i], 100.0, 10.0, 10.0) + peakDb (hz[i], 8000.0, 10.0, 10.0);
    const auto sp2 = smoothVariable (hz, pk, 24.0, 3.0);
    const double at100 = valueAt (hz, sp2, 100.0) - 80.0, at8k = valueAt (hz, sp2, 8000.0) - 80.0;
    mtest::report ("10 dB Q10 peak after variable smoothing: 100 Hz [dB]", at100);
    mtest::report ("10 dB Q10 peak after variable smoothing: 8 kHz [dB]", at8k);
    CHECK (at100 > 8.5 && at8k < at100 - 3.0);
}

MTEST (M5_DecayTimes_ISO3382)
{
    const double fs = 48000.0;
    const auto centres = decayOctaveCentres();
    // a decay is a random process: one response fluctuates, most in the bass. The spread of a single
    // T20 is about 0.88 sqrt((1 + 1.52 / BT) / BT) (Davy, B = bandwidth), so every case averages
    // twelve responses and is judged against 2.5 times the spread of that average (at least 3 %)
    constexpr int kRuns = 12;
    auto averaged = [&] (const std::vector<double>& t)
    {
        std::vector<DecayBand> sum (centres.size());
        for (unsigned seed = 1; seed <= kRuns; ++seed)
        {
            const auto d = decayTimes (syntheticIr (fs, t, -85.0, -20.0, seed), fs, centres);
            for (size_t b = 0; b < d.size(); ++b)
            {
                sum[b].edt += d[b].edt / kRuns; sum[b].t20 += d[b].t20 / kRuns; sum[b].t30 += d[b].t30 / kRuns;
                sum[b].reliable = (seed == 1 || sum[b].reliable) && d[b].reliable;
                sum[b].centreHz = centres[b];
            }
        }
        for (auto& b : sum) { b.edt += 1.0; b.t20 += 1.0; b.t30 += 1.0; }   // started at -1
        return sum;
    };
    auto tolerance = [&] (double fc, double t)
    {
        const double bt = 0.707 * fc * t;
        return std::max (0.03, 2.5 * 0.88 * std::sqrt ((1.0 + 1.52 / bt) / bt) / std::sqrt (static_cast<double> (kRuns)));
    };
    // the same decay in every band
    {
        const auto d = averaged (std::vector<double> (centres.size(), 0.35));
        double worst = 0.0;
        for (size_t b = 0; b < d.size(); ++b)
        {
            CHECK (d[b].reliable);
            const double e = std::abs (d[b].t20 - 0.35) / 0.35;
            CHECK (e < tolerance (centres[b], 0.35));
            worst = std::max (worst, centres[b] > 125.0 ? e : 0.0);
            if (centres[b] >= 500.0) { CHECK (std::abs (d[b].t30 - 0.35) / 0.35 < tolerance (centres[b], 0.35)); CHECK (std::abs (d[b].edt - 0.35) / 0.35 < 0.10); }
            mtest::report ("  " + std::to_string (static_cast<int> (centres[b])) + " Hz: EDT / T20 / T30 [s]", d[b].edt);
            mtest::report ("", d[b].t20);
            mtest::report ("", d[b].t30);
        }
        mtest::report ("T20 0.35 s, 250 Hz - 8 kHz: worst error [%]", 100.0 * worst);
    }
    // a typical small room: long bass, short top
    {
        // (a band whose decay changes inside it measures towards its slowest part, so the profile is gentle)
        const std::vector<double> t { 0.50, 0.42, 0.36, 0.32, 0.30, 0.27, 0.24, 0.20 };
        const auto d = averaged (t);
        double worst = 0.0;
        for (size_t b = 0; b < d.size(); ++b)
        {
            const double e = std::abs (d[b].t20 - t[b]) / t[b];
            CHECK (e < tolerance (centres[b], t[b]) + 0.05);     // + a band whose decay changes inside it
            worst = std::max (worst, e);
            mtest::report ("  " + std::to_string (static_cast<int> (centres[b])) + " Hz: T20 / want [s]", d[b].t20);
            mtest::report ("", t[b]);
        }
        mtest::report ("T20 0.50 ... 0.20 s per octave: worst error [%]", 100.0 * worst);
        CHECK (d[0].t20 > d[3].t20 && d[3].t20 > d[7].t20);
    }
    // a noisier measurement gives the same answer (truncation and tail compensation)
    {
        const auto quiet = decayOfBand (syntheticIr (fs, std::vector<double> (centres.size(), 0.35), -85.0), fs, 1000.0);
        const auto noisy = decayOfBand (syntheticIr (fs, std::vector<double> (centres.size(), 0.35), -62.0), fs, 1000.0);
        mtest::report ("1 kHz T20, noise -85 dB [s]", quiet.t20);
        mtest::report ("1 kHz T20, noise -62 dB [s]", noisy.t20);
        mtest::report ("1 kHz dynamic range at -62 dB noise [dB]", noisy.dynamicRangeDb);
        CHECK (noisy.reliable);
        CHECK (std::abs (noisy.t20 - quiet.t20) / quiet.t20 < 0.06);
        // too much noise: not measurable rather than a wrong number
        const auto bad = decayOfBand (syntheticIr (fs, std::vector<double> (centres.size(), 0.35), -30.0), fs, 1000.0);
        CHECK (! bad.reliable);
    }
}

MTEST (M5_EarlyReflections)
{
    const double fs = 48000.0;
    const int n = static_cast<int> (0.3 * fs), d0 = static_cast<int> (0.02 * fs);
    std::vector<float> ir (static_cast<size_t> (n), 0.0f);
    std::mt19937 rng (11);
    std::normal_distribution<float> g (0.0f, 1e-5f);
    for (auto& v : ir) v = g (rng);
    ir[static_cast<size_t> (d0)] += 1.0f;
    ir[static_cast<size_t> (d0 + 144)] += static_cast<float> (std::pow (10.0, -8.0 / 20.0));    // 3 ms, -8 dB (desk)
    ir[static_cast<size_t> (d0 + 1056)] += static_cast<float> (std::pow (10.0, -20.0 / 20.0));  // 22 ms, -20 dB (back wall)
    const auto r = analyseReflections (ir, fs, -20.0);
    CHECK (r.valid);
    mtest::report ("strongest early reflection [dB]", r.strongestEarlyDb);
    mtest::report ("its delay [ms]", r.strongestEarlyMs);
    CHECK_NEAR (r.strongestEarlyDb, -8.0, 0.5);
    CHECK_NEAR (r.strongestEarlyMs, 3.0, 0.06);
    bool late = false;
    for (const auto& x : r.reflections)
        if (std::abs (x.delayMs - 22.0) < 0.1) { late = true; CHECK_NEAR (x.levelDb, -20.0, 1.0); CHECK_NEAR (x.extraPathM, 7.546, 0.05); }
    CHECK (late);
    // the direct sound alone: nothing above -30 dB
    std::vector<float> clean (static_cast<size_t> (n), 0.0f);
    clean[static_cast<size_t> (d0)] = 1.0f;
    const auto c = analyseReflections (clean, fs, -20.0);
    CHECK (c.reflections.empty());
    CHECK (c.strongestEarlyDb < -30.0);
}

MTEST (M5_ResonancesAndRoomModes)
{
    const auto hz = grid();
    std::vector<double> db (hz.size());
    for (size_t i = 0; i < hz.size(); ++i) db[i] = 80.0 + peakDb (hz[i], 50.0, 6.0, 8.0) + peakDb (hz[i], 120.0, 8.0, -12.0);
    const auto r = findResonances (hz, db, 25.0, 300.0, 3.0, 6.0);
    bool pk = false, dp = false;
    for (const auto& x : r)
    {
        if (x.peak && std::abs (x.hz - 50.0) < 2.0) { pk = true; mtest::report ("mode 50 Hz found: gain [dB]", x.gainDb); mtest::report ("mode 50 Hz found: Q", x.q); CHECK (x.gainDb > 6.5 && x.q > 3.0); }
        if (! x.peak && std::abs (x.hz - 120.0) < 3.0) { dp = true; mtest::report ("dip 120 Hz found [dB]", x.gainDb); CHECK (x.gainDb < -8.0); }
    }
    CHECK (pk && dp);

    RoomDimensions d { 5.0, 4.0, 2.5 };
    CHECK (d.valid());
    const auto m = roomModes (d, 100.0);
    CHECK (! m.empty());
    CHECK_NEAR (m.front().hz, 34.3, 0.01);          // 343 / (2 * 5)
    CHECK (m.front().nx == 1 && m.front().kind == 1);
    bool ax2 = false;
    for (const auto& x : m) if (x.nx == 0 && x.ny == 1 && x.nz == 0) { ax2 = true; CHECK_NEAR (x.hz, 42.875, 0.01); }
    CHECK (ax2);
    CHECK_NEAR (schroederFrequency (0.3, 50.0), 2000.0 * std::sqrt (0.3 / 50.0), 1e-9);
}

MTEST (M5_BackgroundNoiseRating)
{
    // levels exactly on the NR 12 curve
    std::vector<double> lv;
    for (int b = 0; b < 9; ++b) lv.push_back (nrCurveLevel (b, 12.0));
    CHECK_NEAR (noiseRating (lv), 12.0, 1e-9);
    // values of the tables: NR 10 at 31.5 Hz = 62 dB, at 8 kHz = 2 dB
    CHECK_NEAR (nrCurveLevel (0, 10.0), 62.2, 0.05);
    CHECK_NEAR (nrCurveLevel (8, 10.0), 2.3, 0.05);
    // one loud band decides
    lv[3] = nrCurveLevel (3, 20.0);
    CHECK_NEAR (noiseRating (lv), 20.0, 1e-9);
    // octave analysis of a recording: 1 kHz tone at -40 dBFS RMS with K = 124 -> 84 dB in the 1 kHz band
    const double fs = 48000.0;
    std::vector<float> x (static_cast<size_t> (6.0 * fs));
    for (size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (0.01 * std::sqrt (2.0) * std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / fs));
    const auto o = octaveBandLevels (x, fs, 124.0, nullptr);
    CHECK (o.size() == 9);
    mtest::report ("1 kHz band of a 84 dB tone [dB]", o[5]);
    CHECK_NEAR (o[5], 84.0, 0.2);
    mtest::report ("250 Hz / 4 kHz bands of the same tone [dB]", o[3]);
    mtest::report ("", o[7]);
    CHECK (o[3] < 40.0 && o[7] < 40.0);
}

MTEST (M5_TargetCurves)
{
    CHECK (targetPresets().size() >= 8);
    for (const auto& t : targetPresets())
    {
        CHECK_NEAR (t.valueDb (1000.0), 0.0, 1e-9);
        CHECK (! t.name.empty() && ! t.description.empty());
        CHECK (findTarget (t.id) == &t);
    }
    CHECK_NEAR (findTarget ("flat")->valueDb (10000.0), 0.0, 1e-9);
    CHECK_NEAR (findTarget ("ebu")->valueDb (16000.0), -3.0, 1e-9);
    CHECK_NEAR (findTarget ("itu")->valueDb (16000.0), -4.5, 1e-9);
    CHECK_NEAR (findTarget ("ebu")->valueDb (1500.0), 0.0, 1e-9);
    const auto* h = findTarget ("harman");
    CHECK (h->valueDb (30.0) > 4.0 && h->valueDb (16000.0) < -2.5);
    const auto* l = findTarget ("loud");
    CHECK (l->valueDb (40.0) > 5.0);
    const auto c = customTarget (-0.5, -2.0, 3000.0, 4.0, 80.0);
    CHECK (c.id == "custom");
    CHECK_NEAR (c.valueDb (1000.0), 0.0, 1e-9);
    CHECK (c.valueDb (50.0) > 3.0);
    const auto wild = customTarget (-30.0, 30.0, 1.0, 99.0, 1.0);          // limited to sane values
    CHECK (wild.tiltDbPerOct >= -3.0 && wild.hfSlopeDbPerOct <= 1.0 && wild.bassDb <= 10.0);
}

MTEST (M5_ParametricFit)
{
    const auto hz = grid();
    const double fs = 48000.0;
    std::vector<double> want (hz.size()), w (hz.size());
    for (size_t i = 0; i < hz.size(); ++i)
    {
        want[i] = -(peakDb (hz[i], 50.0, 6.0, 8.0) + peakDb (hz[i], 3000.0, 2.0, 3.0));
        w[i] = hz[i] >= 20.0 && hz[i] <= 16000.0 ? 1.0 : 0.0;
    }
    const auto bands = fitParametric (hz, want, w, 4.0, -15.0, 8, fs);
    double err = 0.0;
    int n = 0;
    for (size_t i = 0; i < hz.size(); ++i)
        if (w[i] > 0.0) { const double e = dsp::eqDb (bands, hz[i], fs) - want[i]; err += e * e; ++n; }
    err = std::sqrt (err / n);
    mtest::report ("bands used for two resonances", static_cast<double> (bands.size()));
    mtest::report ("fit error RMS [dB]", err);
    CHECK (err < 0.3);
    CHECK (bands.size() <= 4);
    // a boost that is wanted beyond the limit is not given
    std::vector<double> deep (hz.size());
    for (size_t i = 0; i < hz.size(); ++i) deep[i] = 10.0 * std::exp (-std::pow (std::log2 (hz[i] / 100.0) / 0.5, 2.0));
    const auto b2 = fitParametric (hz, deep, w, 4.0, -15.0, 8, fs);
    double top = -100.0;
    for (double f : hz) top = std::max (top, dsp::eqDb (b2, f, fs));
    mtest::report ("10 dB boost wanted, limit 4 dB: highest gain [dB]", top);
    CHECK (top <= 4.0 + 0.05);
}

MTEST (M5_CorrectionDesign)
{
    const auto hz = grid();
    // L: high-pass 40 Hz, room mode +8 dB at 50 Hz, narrow cancellation -15 dB at 120 Hz, +4 dB at 200 Hz
    // P: the same speaker 2 dB louder, 5 cm further; SUB: low-pass 120 Hz, 6 dB too loud
    auto speaker = [&] (double level, bool sub)
    {
        std::vector<double> db (hz.size());
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const double f = hz[i];
            double v = level + peakDb (f, 50.0, 6.0, 8.0) + peakDb (f, 120.0, 10.0, -15.0);
            if (sub) v += 10.0 * std::log10 (dsp::rbj::design (dsp::rbj::Type::LowPass, 120.0, 0.5412, 0.0, 48000.0).magnitudeSquared (f, 48000.0))
                         + 10.0 * std::log10 (dsp::rbj::design (dsp::rbj::Type::LowPass, 120.0, 1.3066, 0.0, 48000.0).magnitudeSquared (f, 48000.0)) + hpDb (f, 22.0);
            else v += hpDb (f, 40.0) + peakDb (f, 200.0, 3.0, 4.0);
            db[i] = v;
        }
        return db;
    };
    std::vector<SpeakerInput> in { { "L", false, hz, speaker (85.0, false), 7.00 }, { "P", false, hz, speaker (87.0, false), 7.15 },
                                   { "SUB", true, hz, speaker (91.0, true), 9.40 } };
    CorrectionOptions o;
    o.fLow = 20.0; o.fHigh = 500.0; o.maxBoostDb = 4.0;
    const auto set = designCorrection (in, *findTarget ("flat"), o);
    CHECK (set.ok);
    CHECK (set.speakers.size() == 3);
    for (const auto& c : set.speakers)
    {
        mtest::report (c.name + ": bands", static_cast<double> (c.bands.size()));
        mtest::report (c.name + ": deviation before [dB RMS]", c.rmsBeforeDb);
        mtest::report (c.name + ": deviation after [dB RMS]", c.rmsAfterDb);
        CHECK (c.rmsAfterDb < c.rmsBeforeDb);
        // apart from the cancellation at 120 Hz and the speaker's own roll-off (both left alone on purpose)
        // the result follows the target
        const auto pr = smoothFractional (c.hz, c.predicted, 6.0);
        double e2 = 0.0, b2 = 0.0;
        int n2 = 0;
        for (size_t i = 0; i < c.hz.size(); ++i)
            if (c.hz[i] >= c.fLow * std::pow (2.0, 1.0 / 3.0) && c.hz[i] <= c.fHigh && (c.hz[i] < 95.0 || c.hz[i] > 150.0))   // above the no-boost edge
            {
                const double e = pr[i] - c.target[i] - (c.isSub ? 0.0 : c.trimDb), b = c.smoothed[i] - c.target[i];
                e2 += e * e; b2 += b * b; ++n2;
            }
        mtest::report (c.name + ": outside the cancellation, before / after [dB RMS]", std::sqrt (b2 / std::max (1, n2)));
        mtest::report ("", std::sqrt (e2 / std::max (1, n2)));
        CHECK (std::sqrt (e2 / std::max (1, n2)) < 1.0);
        CHECK (c.maxBoostDb <= o.maxBoostDb + 0.05);
        CHECK (static_cast<int> (c.bands.size()) <= o.maxBands);
        // nothing above the range (half an octave fade)
        double above = 0.0;
        for (size_t i = 0; i < c.hz.size(); ++i)
            if (c.hz[i] > 1.5 * c.fHigh) above = std::max (above, std::abs (c.correctionDb[i]));
        mtest::report (c.name + ": range [Hz]", c.fLow);
        mtest::report ("", c.fHigh);
        mtest::report (c.name + ": largest correction above 1.5 x range [dB]", above);
        CHECK (above < 0.6);
        // the channel never gets louder than 0 dB anywhere (headroom)
        double top = -100.0;
        for (size_t i = 0; i < c.hz.size(); ++i) top = std::max (top, c.correctionDb[i] + c.gainDb);
        CHECK (top <= 1e-6);
    }
    const auto& L = set.speakers[0];
    const auto& P = set.speakers[1];
    const auto& S = set.speakers[2];
    // the room mode is cut, the 120 Hz cancellation is not "filled"
    const double at50 = valueAt (L.hz, L.correctionDb, 50.0), at120 = valueAt (L.hz, L.correctionDb, 120.0);
    mtest::report ("L: correction at the 50 Hz mode [dB]", at50);
    mtest::report ("L: correction at the 120 Hz cancellation [dB]", at120);
    CHECK (at50 < -6.0);
    CHECK (at120 < 2.5);
    // the low end below the speaker's -6 dB point is not boosted
    CHECK (L.fLow > 25.0);
    CHECK (valueAt (L.hz, L.correctionDb, 25.0) < 1.0);
    // levels: P (2 dB louder) is brought down to L
    mtest::report ("trim L / P [dB]", L.trimDb);
    mtest::report ("", P.trimDb);
    CHECK_NEAR (P.trimDb - L.trimDb, -2.0, 0.3);
    CHECK (L.trimDb <= 1e-9 && P.trimDb <= 1e-9);
    // subwoofer: 6 dB too loud
    mtest::report ("SUB trim [dB]", S.trimDb);
    CHECK_NEAR (S.trimDb, -6.0, 1.0);
    CHECK (S.fHigh <= 200.0);
    // delays: everything arrives with the latest speaker (SUB, 9.40 ms)
    CHECK_NEAR (L.delayMs, 2.40, 1e-9);
    CHECK_NEAR (P.delayMs, 2.25, 1e-9);
    CHECK_NEAR (S.delayMs, 0.0, 1e-9);
    // prediction: the 50 Hz mode is gone within 1.5 dB of the target
    const auto pred = smoothFractional (L.hz, L.predicted, 6.0);
    mtest::report ("L: predicted at 50 Hz vs target [dB]", valueAt (L.hz, pred, 50.0) - valueAt (L.hz, L.target, 50.0) - L.trimDb);
    CHECK (std::abs (valueAt (L.hz, pred, 50.0) - valueAt (L.hz, L.target, 50.0) - L.trimDb) < 1.5);
    CHECK (set.headroomDb <= 0.0);
    CHECK (set.bypassMatchDb < 0.0 && set.bypassMatchDb > -12.0);
    // full range with a target that falls: the treble follows the target, gently
    o.fHigh = 16000.0;
    const auto full = designCorrection ({ in[0] }, *findTarget ("ebu"), o);
    const auto& F = full.speakers[0];
    const double after = valueAt (F.hz, smoothFractional (F.hz, F.predicted, 3.0), 12000.0) - valueAt (F.hz, F.target, 12000.0) - F.trimDb;
    mtest::report ("full range, EBU target: predicted at 12 kHz vs target [dB]", after);
    CHECK (std::abs (after) < 1.0);
}

MTEST (M5_RoomCorrectionInTheChain)
{
    const double fs = 48000.0;
    const int nBlock = 256;
    monitor::CorrectionProfile p;
    p.name = "test";
    monitor::CorrectionProfile::Channel l;
    l.speaker = "L";
    l.role = monitor::ChannelRole::Left;
    l.bands = { { 0, 1000.0, 2.0, -6.0 } };
    l.gainDb = -3.0;
    l.delayMs = 1.0;
    p.channels.push_back (l);
    p.bypassMatchDb = -4.5;
    std::string err;
    CHECK (p.validate (err));
    CHECK_NEAR (p.channelMaxGainDb (p.channels[0]), -3.0, 0.05);

    auto run = [&] (monitor::RoomCorrection& rc, const std::vector<double>& inL, bool on, bool cmp)
    {
        std::vector<double> L (inL), R (inL.size(), 0.0);
        for (size_t s = 0; s < L.size(); s += static_cast<size_t> (nBlock))
        {
            double* ch[2] = { L.data() + s, R.data() + s };
            rc.process (ch, 2, static_cast<int> (std::min<size_t> (static_cast<size_t> (nBlock), L.size() - s)), on, cmp);
        }
        return L;
    };
    std::array<monitor::ChannelRole, 16> roles {};
    roles[0] = monitor::ChannelRole::Left;
    roles[1] = monitor::ChannelRole::Right;
    // 1 kHz sine: -6 dB (EQ) -3 dB (gain) = -9 dB after the 10 + 10 ms switch
    {
        monitor::RoomCorrection rc;
        rc.prepare (fs, 2, roles);
        rc.setProfile (&p);
        std::vector<double> x (static_cast<size_t> (0.5 * fs));
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5 * std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / fs);
        const auto y = run (rc, x, true, false);
        double pk = 0.0;
        for (size_t i = y.size() / 2; i < y.size(); ++i) pk = std::max (pk, std::abs (y[i]));
        mtest::report ("1 kHz through the correction [dB]", 20.0 * std::log10 (pk / 0.5));
        CHECK_NEAR (20.0 * std::log10 (pk / 0.5), -9.0, 0.05);
        CHECK (rc.running());
        CHECK (rc.correctedChannels() == 1);
        // A/B: uncorrected at the matched loudness (-4.5 dB)
        const auto z = run (rc, x, true, true);
        pk = 0.0;
        for (size_t i = z.size() / 2; i < z.size(); ++i) pk = std::max (pk, std::abs (z[i]));
        CHECK_NEAR (20.0 * std::log10 (pk / 0.5), -4.5, 0.05);
        CHECK (rc.comparing());
        // off: the signal passes bit for bit once the fade is over
        run (rc, x, false, false);
        const auto o = run (rc, x, false, false);
        CHECK (o == x);
        CHECK (! rc.running());
    }
    // delay: an impulse comes out 48 samples (1 ms) later
    {
        monitor::RoomCorrection rc;
        rc.prepare (fs, 2, roles);
        rc.setProfile (&p);
        run (rc, std::vector<double> (static_cast<size_t> (0.1 * fs), 0.0), true, false);
        std::vector<double> imp (4096, 0.0);
        imp[100] = 1.0;
        const auto y = run (rc, imp, true, false);
        size_t at = 0;
        for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[at])) at = i;
        CHECK (at >= 148 && at <= 150);
    }
    // a profile that would boost too much is refused
    {
        auto bad = p;
        bad.channels[0].bands = { { 0, 60.0, 1.0, 10.0 } };
        bad.channels[0].gainDb = 0.0;
        CHECK (! bad.validate (err));
        mtest::report ("refused: " + err, 0.0);
        CHECK (err.find ("+6 dB") != std::string::npos);
        auto bad2 = p;
        bad2.channels[0].delayMs = 80.0;
        CHECK (! bad2.validate (err));
    }
    // protective limiter: +6 dB on a full-scale signal stays below -0.2 dBFS
    {
        auto hot = p;
        hot.channels[0].bands.clear();
        hot.channels[0].gainDb = 6.0;
        hot.channels[0].delayMs = 0.0;
        CHECK (hot.validate (err));
        monitor::RoomCorrection rc;
        rc.prepare (fs, 2, roles);
        rc.setProfile (&hot);
        std::vector<double> x (static_cast<size_t> (0.3 * fs));
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.99 * std::sin (2.0 * kPi * 200.0 * static_cast<double> (i) / fs);
        const auto y = run (rc, x, true, false);
        double pk = 0.0;
        for (double v : y) pk = std::max (pk, std::abs (v));
        mtest::report ("full scale + 6 dB, output peak [dBFS]", 20.0 * std::log10 (pk));
        CHECK (pk <= std::pow (10.0, -0.2 / 20.0) + 1e-9);
        CHECK (rc.limiterDb() > 3.0);
    }
    // in the chain: MIX and the offline export are untouched even with the correction switched on
    {
        auto mk = [fs]
        {
            auto e = std::make_unique<engine::AnalogEngine>();
            engine::EngineParams ep;
            ep.seed = 77;
            e->setParams (ep);
            e->prepare (fs, 512);
            return e;
        };
        auto ea = mk(), eb = mk();
        auto ca = std::make_unique<monitor::InfinityChain>(), cb = std::make_unique<monitor::InfinityChain>();
        ca->prepare (fs, 512, 2, stereoRoles());
        cb->prepare (fs, 512, 2, stereoRoles());
        ca->roomCorrection().setProfile (&p);
        monitor::ChainSettings s, s0;
        s.mode = s0.mode = monitor::ListenMode::Mix;
        s.roomCorrection = true;
        std::vector<double> La (512), Ra (512), Lb (512), Rb (512);
        std::mt19937 rng (2);
        std::uniform_real_distribution<double> u (-0.5, 0.5);
        bool same = true;
        for (int blk = 0; blk < 40; ++blk)
        {
            for (int i = 0; i < 512; ++i) { La[static_cast<size_t> (i)] = Lb[static_cast<size_t> (i)] = u (rng); Ra[static_cast<size_t> (i)] = Rb[static_cast<size_t> (i)] = u (rng); }
            double* pa[2] = { La.data(), Ra.data() };
            double* pb[2] = { Lb.data(), Rb.data() };
            ca->process (*ea, s, pa, 2, 512, {});
            cb->process (*eb, s0, pb, 2, 512, {});
            same = same && La == Lb && Ra == Rb;
        }
        CHECK (same);
        CHECK (! ca->roomCorrection().running());
        s.mode = monitor::ListenMode::Monitor;
        s.nonRealtime = true;
        for (int blk = 0; blk < 40; ++blk)
        {
            double* ch[2] = { La.data(), Ra.data() };
            ca->process (*ea, s, ch, 2, 512, {});
        }
        CHECK (! ca->roomCorrection().running());
        s.nonRealtime = false;
        for (int blk = 0; blk < 40; ++blk)
        {
            double* ch[2] = { La.data(), Ra.data() };
            ca->process (*ea, s, ch, 2, 512, {});
        }
        CHECK (ca->roomCorrection().running());
        // switching on, off, A/B and new profiles: no allocation on the audio thread
        gAllocs = 0;
        gCountAllocs = true;
        for (int blk = 0; blk < 300; ++blk)
        {
            s.roomCorrection = (blk / 40) % 2 == 0;
            s.correctionCompare = (blk / 25) % 3 == 0;
            double* ch[2] = { La.data(), Ra.data() };
            gCountAllocs = false;
            if (blk % 60 == 30) ca->roomCorrection().setProfile (&p);        // message thread work, not counted
            gCountAllocs = true;
            ca->process (*ea, s, ch, 2, 512, {});
        }
        gCountAllocs = false;
        mtest::report ("allocations in 300 blocks with the correction", static_cast<double> (gAllocs.load()));
        CHECK (gAllocs.load() == 0);
    }
    CHECK (monitor::roleForSpeaker ("L", false) == monitor::ChannelRole::Left);
    CHECK (monitor::roleForSpeaker ("P", false) == monitor::ChannelRole::Right);
    CHECK (monitor::roleForSpeaker ("SUB", true) == monitor::ChannelRole::Lfe);
}

MTEST (M5_AssessmentEbuItu)
{
    const double fs = 48000.0;
    const auto hz = grid();
    auto makeSpeaker = [&] (const std::string& name, double modeGain, double reflDb, double distance, unsigned seed)
    {
        AssessedSpeaker s;
        s.name = name;
        s.hz = hz;
        for (double f : hz) s.db.push_back (80.0 + peakDb (f, 60.0, 4.0, modeGain) + hpDb (f, 30.0));
        const auto centres = decayOctaveCentres();
        auto ir = syntheticIr (fs, std::vector<double> (centres.size(), 0.28), -85.0, -20.0, seed, 30.0);
        ir[static_cast<size_t> (0.02 * fs) + 144] += static_cast<float> (std::pow (10.0, reflDb / 20.0));
        s.decay = decayTimes (ir, fs, centres);
        s.reflections = analyseReflections (ir, fs, -20.0);
        s.distanceM = distance;
        return s;
    };
    auto verdictOf = [] (const RoomAssessment& a, const std::string& key) -> Verdict
    {
        for (const auto& c : a.items) if (c.name.find (key) != std::string::npos) return c.verdict;
        return Verdict::Missing;
    };
    // a good room
    AssessmentInput good;
    good.speakers = { makeSpeaker ("L", 2.0, -14.0, 2.40, 5), makeSpeaker ("P", 2.0, -14.0, 2.41, 6) };
    good.dims = { 7.5, 6.5, 2.9 };                   // 141 m3: nominal Tm 0.28 s
    for (int b = 0; b < 9; ++b) good.noiseOctaves.push_back (nrCurveLevel (b, 8.0));
    good.calibrated = true;
    const auto a = assessRoom (good);
    for (const auto& c : a.items) if (c.verdict != Verdict::Pass) mtest::report ("good room, not passed: " + c.name + " / " + c.measured, static_cast<double> (c.verdict));
    mtest::report ("good room: Tm [s]", a.tmMeasured);
    CHECK_NEAR (a.tmMeasured, 0.28, 0.03);
    CHECK (a.failed == 0);
    CHECK (verdictOf (a, "najsilniejsze odbicie") == Verdict::Pass);
    CHECK (verdictOf (a, "Szum tła") == Verdict::Pass);
    CHECK (verdictOf (a, "Powierzchnia") == Verdict::Pass);
    CHECK (verdictOf (a, "Odległość") == Verdict::Pass);
    CHECK (verdictOf (a, "Średni czas pogłosu") == Verdict::Pass);
    // a difficult room
    AssessmentInput bad;
    bad.speakers = { makeSpeaker ("L", 10.0, -4.0, 2.40, 5), makeSpeaker ("P", 4.0, -14.0, 2.52, 6) };
    bad.dims = { 4.0, 4.0, 2.0 };
    for (int b = 0; b < 9; ++b) bad.noiseOctaves.push_back (nrCurveLevel (b, b == 2 ? 22.0 : 9.0));
    bad.calibrated = true;
    const auto b = assessRoom (bad);
    CHECK (verdictOf (b, "Głośnik L: tolerancja") != Verdict::Pass);
    CHECK (verdictOf (b, "Zgodność") != Verdict::Pass);
    CHECK (verdictOf (b, "Głośnik L: najsilniejsze") == Verdict::Fail);
    CHECK (verdictOf (b, "Szum tła") == Verdict::Fail);
    CHECK (verdictOf (b, "Powierzchnia") != Verdict::Pass);       // 16 m2
    CHECK (verdictOf (b, "bliskie liczb") == Verdict::Warn);      // 4 x 4 x 2
    CHECK (verdictOf (b, "Odległość") == Verdict::Fail);          // 12 cm
    CHECK (verdictOf (b, "Głośnik L: rezonanse") == Verdict::Warn);
    mtest::report ("difficult room: passed / warnings / failed", static_cast<double> (b.passed));
    mtest::report ("", static_cast<double> (b.warned));
    mtest::report ("", static_cast<double> (b.failed));
    // nothing known: missing, not guessed
    AssessmentInput none;
    none.speakers = { makeSpeaker ("L", 2.0, -14.0, -1.0, 5) };
    const auto c = assessRoom (none);
    CHECK (verdictOf (c, "Szum tła") == Verdict::Missing);
    CHECK (verdictOf (c, "Powierzchnia") == Verdict::Missing);
    // masks
    CHECK_NEAR (orrLowerEbuDb (16000.0), -6.0, 1e-9);
    CHECK_NEAR (orrLowerItuDb (16000.0), -7.5, 1e-9);
    CHECK_NEAR (rtUpperS (63.0), 0.3, 1e-9);
    CHECK_NEAR (rtUpperS (1000.0), 0.05, 1e-9);
    CHECK_NEAR (rtLowerS (8000.0), -0.1, 1e-9);
}
