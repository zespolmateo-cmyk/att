// Etap M6 verification: real FFT and partitioned convolution against direct sums, linear phase FIR
// design (magnitude, symmetry, constant delay), the phase modes of the speaker stage (NAGRANIE = minimum
// phase biquads, MIKS = mixed or linear phase FIR, its latency, A/B, the delay kept when the FIR cannot
// run), bass management (Linkwitz-Riley sum, LFE, routing, alignment), the subwoofer alignment designer
// against an exact model and against the physics of moving the subwoofer, the latency the chain
// reports, MIX untouched, no allocation and the cost of 16 FIR channels.
#include "TestFramework.h"
#include "AllocCounter.h"
#include "../Source/Core/Acoustic/BassAlignment.h"
#include "../Source/Core/DSP/Fir.h"
#include "../Source/Core/Monitor/InfinityChain.h"
#include "../Source/Core/Engine/AnalogEngine.h"

#include <chrono>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

using namespace mateo;

namespace
{
    constexpr double kPi = 3.141592653589793;
    using cd = std::complex<double>;
    using monitor::ChannelRole;

    std::array<ChannelRole, 16> rolesOf (std::initializer_list<ChannelRole> r)
    {
        std::array<ChannelRole, 16> a {};
        a.fill (ChannelRole::Other);
        size_t i = 0;
        for (auto x : r) a[i++] = x;
        return a;
    }

    // runs the stage over numCh channels of equal length in blocks of the given size
    void runStage (monitor::RoomCorrection& rc, std::vector<std::vector<double>>& x, const monitor::StageSettings& st, int block = 256)
    {
        const size_t len = x[0].size();
        std::vector<double*> p (x.size());
        for (size_t s = 0; s < len; s += static_cast<size_t> (block))
        {
            for (size_t c = 0; c < x.size(); ++c) p[c] = x[c].data() + s;
            rc.process (p.data(), static_cast<int> (x.size()), static_cast<int> (std::min<size_t> (static_cast<size_t> (block), len - s)), st);
        }
    }

    // impulse response of every channel: silence to let fades finish, then an impulse on channel src
    std::vector<std::vector<double>> stageIr (monitor::RoomCorrection& rc, int numCh, int src, const monitor::StageSettings& st, double fs, double seconds)
    {
        std::vector<std::vector<double>> warm (static_cast<size_t> (numCh), std::vector<double> (static_cast<size_t> (0.1 * fs), 0.0));
        runStage (rc, warm, st);
        // an impulse of 0.5 stays below the protective limiter; the result is scaled back (exactly)
        std::vector<std::vector<double>> x (static_cast<size_t> (numCh), std::vector<double> (static_cast<size_t> (seconds * fs), 0.0));
        x[static_cast<size_t> (src)][0] = 0.5;
        runStage (rc, x, st);
        for (auto& c : x) for (auto& v : c) v *= 2.0;
        return x;
    }

    double magDb (const std::vector<double>& ir, double f, double fs) { return 20.0 * std::log10 (std::max (std::abs (dsp::firResponse (ir, f, fs)), 1e-12)); }
    // group delay in seconds
    double groupDelay (const std::vector<double>& ir, double f, double fs)
    {
        const double d = 0.2;        // small enough that the phase of a 0.4 s delay does not wrap
        const cd a = dsp::firResponse (ir, f - d, fs), b = dsp::firResponse (ir, f + d, fs);
        return -std::arg (b * std::conj (a)) / (2.0 * kPi * 2.0 * d);
    }
    cd biq (const dsp::BiquadCoeffs& k, double f, double fs)
    {
        const cd z1 = std::polar (1.0, -2.0 * kPi * f / fs), z2 = z1 * z1;
        return (k.b0 + k.b1 * z1 + k.b2 * z2) / (1.0 + k.a1 * z1 + k.a2 * z2);
    }

    monitor::CorrectionProfile testProfile()
    {
        monitor::CorrectionProfile p;
        p.name = "Test M6";
        monitor::CorrectionProfile::Channel l;
        l.speaker = "L";
        l.role = ChannelRole::Left;
        l.bands = { { 0, 1000.0, 2.0, -6.0 }, { 0, 60.0, 8.0, -8.0 }, { 0, 3000.0, 1.5, 3.0 } };
        l.gainDb = -3.0;
        l.delayMs = 1.0;
        p.channels.push_back (l);
        p.bypassMatchDb = -4.5;
        return p;
    }

    // a speaker of the synthetic room: filters, distance, sensitivity
    struct Spk
    {
        std::vector<dsp::BiquadCoeffs> f;
        double distM = 2.4, gain = 1.0;
        cd at (double hz, double fs, double latencyS) const
        {
            cd h = gain * std::polar (1.0, -2.0 * kPi * hz * (latencyS + distM / 343.0));
            for (const auto& k : f) h *= biq (k, hz, fs);
            return h;
        }
    };
    Spk mainSpeaker (double fs, double dist)
    {
        Spk s;
        s.f = { dsp::rbj::design (dsp::rbj::Type::HighPass, 45.0, 0.7071, 0.0, fs) };
        s.distM = dist;
        return s;
    }
    Spk subSpeaker (double fs, double dist)
    {
        Spk s;
        s.f = { dsp::rbj::design (dsp::rbj::Type::HighPass, 25.0, 0.7071, 0.0, fs),
                dsp::rbj::design (dsp::rbj::Type::LowPass, 120.0, 0.5412, 0.0, fs),
                dsp::rbj::design (dsp::rbj::Type::LowPass, 120.0, 1.3066, 0.0, fs) };
        s.distM = dist;
        return s;
    }
    // what ACOUSTIC LAB stores: impulse response from 20 ms before the arrival, 1 s long
    acoustic::AcousticResult measured (const Spk& s, double fs, int latencySamples)
    {
        acoustic::AcousticResult r;
        r.ok = true;
        r.fs = fs;
        const int flight = static_cast<int> (std::lround (s.distM / 343.0 * fs));
        const int pre = static_cast<int> (0.02 * fs), len = pre + static_cast<int> (fs);
        std::vector<dsp::Biquad> b (s.f.size());
        for (size_t k = 0; k < b.size(); ++k) b[k].set (s.f[k]);
        r.ir.assign (static_cast<size_t> (len), 0.0f);
        for (int i = 0; i < len - pre; ++i)
        {
            double v = i == 0 ? s.gain : 0.0;
            for (auto& q : b) v = q.process (v);
            r.ir[static_cast<size_t> (pre + i)] = static_cast<float> (v);
        }
        r.irStartMs = -20.0;
        r.arrivalMs = 1000.0 * (latencySamples + flight) / fs;
        return r;
    }
}

MTEST (M6_RealFftAndConvolution)
{
    std::mt19937 rng (11);
    std::normal_distribution<double> g;
    double worstF = 0.0, worstI = 0.0;
    for (int n : { 8, 64, 4096 })
    {
        dsp::RealFft f (n);
        std::vector<double> x (static_cast<size_t> (n)), y (static_cast<size_t> (n));
        for (auto& v : x) v = g (rng);
        std::vector<cd> X (static_cast<size_t> (n / 2 + 1)), w (static_cast<size_t> (n / 2));
        f.forward (x.data(), X.data(), w.data());
        for (int k = 0; k <= n / 2; k += std::max (1, n / 64))
        {
            cd s {};
            // the angle is reduced with integers first: sin / cos of angles up to ~13 000 rad lose ~1e-12 in some C libraries
            for (int i = 0; i < n; ++i) s += x[static_cast<size_t> (i)] * std::polar (1.0, -2.0 * kPi * static_cast<double> ((static_cast<long long> (k) * i) % n) / n);
            worstF = std::max (worstF, std::abs (s - X[static_cast<size_t> (k)]) / std::sqrt (static_cast<double> (n)));
        }
        f.inverse (X.data(), y.data(), w.data());
        for (int i = 0; i < n; ++i) worstI = std::max (worstI, std::abs (y[static_cast<size_t> (i)] - x[static_cast<size_t> (i)]));
    }
    mtest::report ("real FFT against the DFT, worst error", worstF);
    mtest::report ("real FFT forward + inverse, worst error", worstI);
    CHECK (worstF < 1e-12);
    CHECK (worstI < 1e-12);

    // partitioned convolution = direct convolution delayed by one partition, any block size
    std::vector<double> taps (3000);
    for (auto& v : taps) v = 0.01 * g (rng);
    const int P = 256;
    dsp::RealFft plan (2 * P);
    dsp::FirPartitions fp;
    fp.make (taps, P, plan);
    CHECK (fp.parts == 12);
    dsp::PartitionedConvolver cv;
    cv.prepare (P, 16);
    CHECK (cv.latency() == P);
    std::vector<double> in (20000), out;
    for (auto& v : in) v = g (rng);
    out = in;
    std::uniform_int_distribution<int> bl (1, 700);
    gAllocs = 0;
    gCountAllocs = true;
    for (size_t pos = 0; pos < out.size();)
    {
        const int n = std::min (static_cast<int> (out.size() - pos), bl (rng));
        cv.process (fp, plan, out.data() + pos, n);
        pos += static_cast<size_t> (n);
    }
    gCountAllocs = false;
    CHECK (gAllocs.load() == 0);
    double worst = 0.0;
    for (int i = P; i < 20000; ++i)
    {
        double s = 0.0;
        const int j = i - P;
        for (int k = 0; k < 3000 && k <= j; ++k) s += taps[static_cast<size_t> (k)] * in[static_cast<size_t> (j - k)];
        worst = std::max (worst, std::abs (s - out[static_cast<size_t> (i)]));
    }
    mtest::report ("partitioned convolution against the direct sum, worst error", worst);
    CHECK (worst < 1e-12);
}

MTEST (M6_LinearPhaseFir)
{
    // bands of MIESZANA (all at or above 250 Hz): FIR of 4096 taps at 48 kHz
    const std::vector<dsp::EqBand> hi { { 0, 300.0, 6.0, -6.0 }, { 0, 800.0, 3.0, 3.0 }, { 0, 2500.0, 2.0, -4.0 }, { 2, 8000.0, 0.7, -2.0 } };
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        const int taps = monitor::RoomCorrection::firTaps (monitor::PhaseMode::Mixed, fs);
        const auto mag = [&] (double f) { return dsp::eqDb (hi, f, fs); };
        const auto t = dsp::linearPhaseFir (mag, fs, taps);
        CHECK (static_cast<int> (t.size()) == taps);
        bool sym = true;
        for (int k = 1; k < taps / 2; ++k) sym = sym && t[static_cast<size_t> (taps / 2 + k)] == t[static_cast<size_t> (taps / 2 - k)];
        CHECK (sym);
        const double err = dsp::firMagnitudeError (t, mag, fs, 20.0, std::min (20000.0, 0.45 * fs));
        mtest::report ("MIESZANA FIR at " + std::to_string (static_cast<int> (fs)) + " Hz, largest magnitude error [dB]", err);
        CHECK (err < 0.1);
        double gdWorst = 0.0;
        for (double f : { 100.0, 300.0, 1000.0, 5000.0, 15000.0 })
            gdWorst = std::max (gdWorst, std::abs (groupDelay (t, f, fs) * fs - taps / 2));
        CHECK (gdWorst < 1e-6);
    }
    // sizes and latencies at the usual rates
    using RC = monitor::RoomCorrection;
    CHECK (RC::firLatencyFor (monitor::PhaseMode::Mixed, 48000.0) == 2304);
    CHECK (RC::firLatencyFor (monitor::PhaseMode::Mixed, 44100.0) == 2304);
    CHECK (RC::firLatencyFor (monitor::PhaseMode::Mixed, 96000.0) == 4608);
    CHECK (RC::firLatencyFor (monitor::PhaseMode::Linear, 48000.0) == 17408);
    CHECK (RC::firLatencyFor (monitor::PhaseMode::Linear, 96000.0) == 34816);
    CHECK (RC::firLatencyFor (monitor::PhaseMode::Linear, 192000.0) == 34816);
    CHECK (RC::firLatencyFor (monitor::PhaseMode::Minimum, 48000.0) == 0);
    mtest::report ("MIKS latency at 48 kHz: MIESZANA [ms]", 2304.0 / 48.0);
    mtest::report ("MIKS latency at 48 kHz: LINIOWA [ms]", 17408.0 / 48.0);
}

MTEST (M6_PhaseModesInTheStage)
{
    const double fs = 48000.0;
    const auto p = testProfile();
    const auto roles = rolesOf ({ ChannelRole::Left, ChannelRole::Right });
    const auto& L = p.channels[0];
    const auto want = [&] (double f) { return dsp::eqDb (L.bands, f, fs) + L.gainDb; };
    const std::vector<double> probe { 30.0, 60.0, 120.0, 400.0, 1000.0, 2000.0, 3000.0, 6000.0, 12000.0 };

    monitor::RoomCorrection rc;
    rc.prepare (fs, 2, roles);
    CHECK (rc.firLatency() == 0);                       // no profile: nothing to report
    rc.setProfile (&p);
    CHECK (rc.phaseMode() == monitor::PhaseMode::Mixed);
    CHECK (rc.firLatency() == 2304);
    mtest::report ("MIESZANA: FIR accuracy of the profile [dB]", rc.firErrorDb());
    CHECK (rc.firErrorDb() < 0.1);

    // NAGRANIE: minimum phase biquads, no latency
    monitor::StageSettings rec;
    rec.correction = true;
    auto irRec = stageIr (rc, 2, 0, rec, fs, 1.0);
    CHECK (rc.running() && ! rc.firRunning() && rc.appliedLatency() == 0);
    double worst = 0.0;
    for (double f : probe) worst = std::max (worst, std::abs (magDb (irRec[0], f, fs) - want (f)));
    mtest::report ("NAGRANIE: magnitude against the profile [dB]", worst);
    CHECK (worst < 0.02);
    double gdMin = 1e9, gdMax = -1e9;
    for (double f : { 600.0, 1000.0, 2000.0, 3000.0, 5000.0 })
    {
        const double gd = groupDelay (irRec[0], f, fs);
        gdMin = std::min (gdMin, gd);
        gdMax = std::max (gdMax, gd);
    }
    mtest::report ("NAGRANIE: group delay spread 600 Hz - 5 kHz [ms]", 1000.0 * (gdMax - gdMin));
    CHECK (gdMax - gdMin > 5e-5);
    const double gd60Rec = groupDelay (irRec[0], 60.0, fs);

    // MIKS, MIESZANA: same magnitude; above 250 Hz linear phase, below it the same minimum phase
    monitor::StageSettings mix = rec;
    mix.fir = true;
    mix.latency = rc.firLatency();
    auto irMix = stageIr (rc, 2, 0, mix, fs, 1.0);
    CHECK (rc.running() && rc.firRunning() && rc.appliedLatency() == 2304);
    worst = 0.0;
    for (double f : probe) worst = std::max (worst, std::abs (magDb (irMix[0], f, fs) - want (f)));
    mtest::report ("MIESZANA: magnitude against the profile [dB]", worst);
    CHECK (worst < 0.1);
    gdMin = 1e9;
    gdMax = -1e9;
    for (double f : { 600.0, 1000.0, 2000.0, 3000.0, 5000.0, 10000.0 })
    {
        const double gd = groupDelay (irMix[0], f, fs);
        gdMin = std::min (gdMin, gd);
        gdMax = std::max (gdMax, gd);
    }
    mtest::report ("MIESZANA: group delay spread 600 Hz - 10 kHz [ms]", 1000.0 * (gdMax - gdMin));
    mtest::report ("MIESZANA: group delay at 2 kHz [samples]", groupDelay (irMix[0], 2000.0, fs) * fs);
    CHECK (gdMax - gdMin < 2e-5);
    CHECK_NEAR (groupDelay (irMix[0], 2000.0, fs) * fs, 2304.0 + 48.0, 1.0);
    // the 60 Hz band is still minimum phase: its own group delay + the latency + the 1 ms alignment
    // (in NAGRANIE the 1 and 3 kHz bands add a little minimum phase delay at 60 Hz too)
    {
        const auto k60 = dsp::designEqBand (L.bands[1], fs);
        const double gdBand = -std::arg (biq (k60, 60.2, fs) * std::conj (biq (k60, 59.8, fs))) / (2.0 * kPi * 0.4);
        mtest::report ("MIESZANA: group delay at 60 Hz minus latency and alignment [samples]", groupDelay (irMix[0], 60.0, fs) * fs - 2304.0 - 48.0);
        mtest::report ("  the 60 Hz band alone (minimum phase) [samples]", gdBand * fs);
        CHECK_NEAR (groupDelay (irMix[0], 60.0, fs) * fs, 2304.0 + 48.0 + gdBand * fs, 0.2);
        CHECK (std::abs (gd60Rec * fs - 48.0 - gdBand * fs) > 1.0);
    }
    // a channel without a correction is delayed by the same latency (everything stays together)
    size_t at = 0;
    for (size_t i = 0; i < irMix[1].size(); ++i) if (std::abs (irMix[1][i]) > 0.5) { at = i; break; }
    CHECK (at == 0);   // R got no impulse here
    auto irR = stageIr (rc, 2, 1, mix, fs, 0.2);
    for (size_t i = 0; i < irR[1].size(); ++i) if (std::abs (irR[1][i]) > 0.5) { at = i; break; }
    CHECK (at == 2304);
    CHECK (irR[1][2304] == 1.0);

    // A/B in MIKS: uncorrected, matched loudness, same latency on both channels
    monitor::StageSettings ab = mix;
    ab.compare = true;
    auto irAb = stageIr (rc, 2, 0, ab, fs, 0.2);
    CHECK (rc.comparing());
    CHECK_NEAR (irAb[0][2304], std::pow (10.0, -4.5 / 20.0), 1e-12);
    double rest = 0.0;
    for (size_t i = 0; i < irAb[0].size(); ++i) if (i != 2304) rest = std::max (rest, std::abs (irAb[0][i]));
    CHECK (rest < 1e-12);

    // offline export / correction off with the latency reported: a plain delay
    monitor::StageSettings off;
    off.fir = true;
    off.latency = 2304;
    auto irOff = stageIr (rc, 2, 0, off, fs, 0.2);
    CHECK (! rc.running() && rc.appliedLatency() == 2304);
    CHECK (irOff[0][2304] == 1.0);

    // LINIOWA: all bands linear phase, longer latency, constant group delay down to the lowest band
    rc.setPhaseMode (monitor::PhaseMode::Linear);
    CHECK (rc.firLatency() == 17408);
    mix.latency = rc.firLatency();
    auto irLin = stageIr (rc, 2, 0, mix, fs, 1.0);
    CHECK (rc.appliedLatency() == 17408);
    worst = 0.0;
    for (double f : probe) worst = std::max (worst, std::abs (magDb (irLin[0], f, fs) - want (f)));
    mtest::report ("LINIOWA: magnitude against the profile [dB]", worst);
    mtest::report ("LINIOWA: FIR accuracy of the profile [dB]", rc.firErrorDb());
    CHECK (worst <= rc.firErrorDb() + 0.05);
    CHECK (worst < 0.2);
    gdMin = 1e9;
    gdMax = -1e9;
    for (double f : { 40.0, 60.0, 200.0, 1000.0, 5000.0 })
    {
        const double gd = groupDelay (irLin[0], f, fs);
        gdMin = std::min (gdMin, gd);
        gdMax = std::max (gdMax, gd);
    }
    mtest::report ("LINIOWA: group delay spread 40 Hz - 5 kHz [ms]", 1000.0 * (gdMax - gdMin));
    CHECK (gdMax - gdMin < 2e-5);
    CHECK_NEAR (gdMin * fs, 17408.0 + 48.0, 1.0);

    // switching NAGRANIE / MIKS / A/B / off never allocates and never produces anything wrong
    {
        rc.setPhaseMode (monitor::PhaseMode::Mixed);
        std::vector<std::vector<double>> x (2, std::vector<double> (256, 0.0));
        std::mt19937 rng (4);
        std::uniform_real_distribution<double> u (-0.5, 0.5);
        bool finite = true;
        gAllocs = 0;
        gCountAllocs = true;
        for (int blk = 0; blk < 600; ++blk)
        {
            for (auto& c : x) for (auto& v : c) v = u (rng);
            monitor::StageSettings st;
            st.correction = (blk / 50) % 4 != 3;
            st.fir = (blk / 70) % 2 == 1;
            st.compare = (blk / 110) % 2 == 1;
            st.latency = st.fir ? 2304 : 0;
            double* ptr[2] = { x[0].data(), x[1].data() };
            rc.process (ptr, 2, 256, st);
            for (auto& c : x) for (double v : c) finite = finite && std::isfinite (v) && std::abs (v) < 1.0;
        }
        gCountAllocs = false;
        mtest::report ("allocations in 600 blocks switching NAGRANIE / MIKS / A/B", static_cast<double> (gAllocs.load()));
        CHECK (gAllocs.load() == 0);
        CHECK (finite);
    }
}

MTEST (M6_FirCostSixteenChannels)
{
    // 9.1.6 bus, every channel corrected, both MIKS phase modes, 10 s of audio in 256-sample blocks
    const double fs = 48000.0;
    auto roles = rolesOf ({ ChannelRole::Left, ChannelRole::Right, ChannelRole::Centre, ChannelRole::Lfe, ChannelRole::SurroundLeft, ChannelRole::SurroundRight });
    monitor::CorrectionProfile p;
    for (int c = 0; c < 16; ++c)
    {
        monitor::CorrectionProfile::Channel ch;
        ch.speaker = "K" + std::to_string (c + 1);
        ch.role = roles[static_cast<size_t> (c)];
        ch.bands = { { 0, 45.0 + c, 6.0, -5.0 }, { 0, 90.0, 4.0, -3.0 }, { 0, 400.0 + 10 * c, 4.0, -3.0 }, { 0, 1500.0, 2.0, 2.0 }, { 0, 6000.0, 1.0, -2.0 } };
        ch.gainDb = -4.0;
        p.channels.push_back (ch);
    }
    std::string err;
    CHECK (p.validate (err));
    for (auto m : { monitor::PhaseMode::Mixed, monitor::PhaseMode::Linear })
    {
        monitor::RoomCorrection rc;
        rc.prepare (fs, 16, roles);
        rc.setPhaseMode (m);
        rc.setProfile (&p);
        CHECK (rc.correctedChannels() == 16);
        monitor::StageSettings st;
        st.correction = true;
        st.fir = true;
        st.latency = rc.firLatency();
        std::vector<std::vector<double>> x (16, std::vector<double> (256, 0.0));
        std::vector<double*> ptr (16);
        std::mt19937 rng (9);
        std::uniform_real_distribution<double> u (-0.3, 0.3);
        const int blocks = static_cast<int> (10.0 * fs / 256);
        double busy = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            for (size_t c = 0; c < 16; ++c) { for (auto& v : x[c]) v = u (rng); ptr[c] = x[c].data(); }
            const auto t0 = std::chrono::steady_clock::now();
            rc.process (ptr.data(), 16, 256, st);
            busy += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        }
        CHECK (rc.firRunning());
        const double load = busy / 10.0;
        mtest::report (std::string ("16 channels, ") + (m == monitor::PhaseMode::Mixed ? "MIESZANA" : "LINIOWA") + ": share of one core", load);
        CHECK (load < 0.5);
    }
}

MTEST (M6_BassManager)
{
    const double fs = 48000.0;
    const auto roles31 = rolesOf ({ ChannelRole::Left, ChannelRole::Right, ChannelRole::Centre, ChannelRole::Lfe });
    monitor::RoomCorrection rc;
    rc.prepare (fs, 4, roles31);
    CHECK (rc.bassRoutable());
    CHECK (rc.lfeChannel() == 3);
    monitor::StageSettings st;
    st.bass = true;
    st.crossoverHz = 80.0;
    // L only: the high-passed L and the low-passed subwoofer add up to a flat magnitude (all-pass)
    auto ir = stageIr (rc, 4, 0, st, fs, 1.0);
    CHECK (rc.bassRunning());
    std::vector<double> sum (ir[0].size());
    for (size_t i = 0; i < sum.size(); ++i) sum[i] = ir[0][i] + ir[3][i];
    double flat = 0.0;
    for (double f = 20.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 6.0)) flat = std::max (flat, std::abs (magDb (sum, f, fs)));
    mtest::report ("L high-pass + subwoofer low-pass, largest deviation 20 Hz - 20 kHz [dB]", flat);
    CHECK (flat < 0.01);
    mtest::report ("at the crossover: L [dB]", magDb (ir[0], 80.0, fs));
    CHECK_NEAR (magDb (ir[0], 80.0, fs), -6.02, 0.02);
    CHECK_NEAR (magDb (ir[3], 80.0, fs), -6.02, 0.02);
    CHECK_NEAR (magDb (ir[0], 20.0, fs), 20.0 * std::log10 (std::norm (biq (monitor::BassManager::highPass (80.0, fs), 20.0, fs))), 0.01);
    CHECK (magDb (ir[0], 20.0, fs) < -44.0);
    CHECK (magDb (ir[3], 320.0, fs) < -44.0);
    double cMax = 0.0;
    for (double v : ir[2]) cMax = std::max (cMax, std::abs (v));
    CHECK (cMax == 0.0);
    // the LFE channel of the mix passes unfiltered, +10 dB on request
    auto lfe = stageIr (rc, 4, 3, st, fs, 0.1);
    CHECK_NEAR (lfe[3][0], 1.0, 1e-12);
    st.lfePlus10 = true;
    {
        std::vector<std::vector<double>> warm (4, std::vector<double> (4800, 0.0));
        runStage (rc, warm, st);
        std::vector<std::vector<double>> x (4, std::vector<double> (480, 0.0));
        x[3][0] = 0.1;
        runStage (rc, x, st);
        CHECK_NEAR (20.0 * std::log10 (x[3][0] / 0.1), 10.0, 1e-9);
    }
    st.lfePlus10 = false;
    // the same bass in L and P: the subwoofer gets both (+6 dB), like the two mains would give
    {
        std::vector<std::vector<double>> warm (4, std::vector<double> (4800, 0.0));
        runStage (rc, warm, st);
        std::vector<std::vector<double>> x (4, std::vector<double> (static_cast<size_t> (fs), 0.0));
        x[0][0] = x[1][0] = 1.0;
        runStage (rc, x, st);
        CHECK_NEAR (magDb (x[3], 40.0, fs) - magDb (ir[3], 40.0, fs), 6.02, 0.01);
    }
    // another crossover
    st.crossoverHz = 120.0;
    ir = stageIr (rc, 4, 0, st, fs, 1.0);
    CHECK_NEAR (magDb (ir[3], 120.0, fs), -6.02, 0.02);
    // a stereo bus has no LFE channel: nothing is changed
    {
        monitor::RoomCorrection st2;
        st2.prepare (fs, 2, rolesOf ({ ChannelRole::Left, ChannelRole::Right }));
        CHECK (! st2.bassRoutable());
        std::vector<std::vector<double>> x (2, std::vector<double> (4800));
        std::mt19937 rng (3);
        std::uniform_real_distribution<double> u (-0.5, 0.5);
        for (auto& c : x) for (auto& v : c) v = u (rng);
        const auto y0 = x;
        monitor::StageSettings b;
        b.bass = true;
        runStage (st2, x, b);
        CHECK (x == y0);
        CHECK (! st2.bassRunning());
    }
    // the alignment of the profile: subwoofer 2 ms later and inverted, only with the correction heard
    {
        monitor::CorrectionProfile p;
        for (auto r : { ChannelRole::Left, ChannelRole::Right, ChannelRole::Lfe })
        {
            monitor::CorrectionProfile::Channel c;
            c.speaker = r == ChannelRole::Lfe ? "SUB" : (r == ChannelRole::Left ? "L" : "P");
            c.role = r;
            p.channels.push_back (c);
        }
        monitor::BassAlignment a;
        a.hz = 80.0;
        a.subDelayMs = 2.0;
        a.invert = true;
        p.bass.push_back (a);
        std::string err;
        CHECK (p.validate (err));
        rc.setProfile (&p);
        monitor::StageSettings s2;
        s2.bass = true;
        s2.correction = true;
        s2.crossoverHz = 80.0;
        auto al = stageIr (rc, 4, 0, s2, fs, 0.5);
        CHECK (rc.bassAligned() && rc.bassInverted());
        CHECK_NEAR (rc.bassSubDelayMs(), 2.0, 1e-9);
        monitor::StageSettings s3 = s2;
        s3.correction = false;
        auto plain = stageIr (rc, 4, 0, s3, fs, 0.5);
        CHECK (! rc.bassAligned());
        bool same = true;
        for (size_t i = 96; i < al[3].size(); ++i) same = same && std::abs (al[3][i] + plain[3][i - 96]) < 1e-12;
        CHECK (same);
        CHECK (al[0] == plain[0]);
        // a wrong alignment is refused
        p.bass[0].subDelayMs = 35.0;
        CHECK (! p.validate (err));
        rc.setProfile (nullptr);
    }
    // in the chain: MIX stays bit for bit with bass management switched on; MONITOR runs it
    {
        auto mk = [fs]
        {
            auto e = std::make_unique<engine::AnalogEngine>();
            engine::EngineParams ep;
            ep.seed = 7;
            e->setParams (ep);
            e->prepare (fs, 512);
            return e;
        };
        const std::vector<ChannelRole> r { ChannelRole::Left, ChannelRole::Right, ChannelRole::Centre, ChannelRole::Lfe };
        auto ea = mk(), eb = mk();
        auto ca = std::make_unique<monitor::InfinityChain>(), cb = std::make_unique<monitor::InfinityChain>();
        ca->prepare (fs, 512, 4, r);
        cb->prepare (fs, 512, 4, r);
        monitor::ChainSettings s, s0;
        s.bassManagement = true;
        s.mixingWork = true;
        std::vector<std::vector<double>> a (4, std::vector<double> (512)), b (4, std::vector<double> (512));
        std::mt19937 rng (2);
        std::uniform_real_distribution<double> u (-0.5, 0.5);
        bool same = true;
        for (int blk = 0; blk < 40; ++blk)
        {
            for (size_t c = 0; c < 4; ++c) for (size_t i = 0; i < 512; ++i) a[c][i] = b[c][i] = u (rng);
            double* pa[4] = { a[0].data(), a[1].data(), a[2].data(), a[3].data() };
            double* pb[4] = { b[0].data(), b[1].data(), b[2].data(), b[3].data() };
            ca->process (*ea, s, pa, 4, 512, {});
            cb->process (*eb, s0, pb, 4, 512, {});
            same = same && a == b;
        }
        CHECK (same);
        CHECK (! ca->roomCorrection().bassRunning());
        CHECK (ca->totalLatency (*ea, s) == eb->latencySamples());
        s.mode = monitor::ListenMode::Monitor;
        gAllocs = 0;
        gCountAllocs = true;
        for (int blk = 0; blk < 40; ++blk)
        {
            double* pa[4] = { a[0].data(), a[1].data(), a[2].data(), a[3].data() };
            ca->process (*ea, s, pa, 4, 512, {});
        }
        gCountAllocs = false;
        CHECK (gAllocs.load() == 0);
        CHECK (ca->roomCorrection().bassRunning());
    }
}

MTEST (M6_BassAlignmentDesign)
{
    const double fs = 48000.0;
    const int lat = 300;                      // interface latency, the same for every speaker
    const auto grid = acoustic::logGrid (25.0, 260.0, 48);
    // complexResponse reproduces the exact response of a measured speaker, timing included
    {
        const auto s = subSpeaker (fs, 3.5);
        const auto c = acoustic::complexResponse (measured (s, fs, lat), grid);
        CHECK (c.ok());
        double magErr = 0.0, phErr = 0.0;
        for (size_t k = 0; k < grid.size(); ++k)
        {
            const cd t = s.at (grid[k], fs, lat / fs);
            const double flightS = std::lround (3.5 / 343.0 * fs) / fs - 3.5 / 343.0;   // the sample grid
            const cd tt = t * std::polar (1.0, -2.0 * kPi * grid[k] * flightS);
            magErr = std::max (magErr, std::abs (20.0 * std::log10 (std::abs (c.h[k]) / std::abs (tt))));
            phErr = std::max (phErr, std::abs (std::arg (c.h[k] * std::conj (tt))) * 180.0 / kPi);
        }
        mtest::report ("measured subwoofer response against the exact one: magnitude [dB]", magErr);
        mtest::report ("measured subwoofer response against the exact one: phase [deg]", phErr);
        CHECK (magErr < 0.05);
        CHECK (phErr < 0.5);
    }
    auto channels = [&] (double subDist)
    {
        std::vector<acoustic::BassChannel> in;
        const std::pair<const char*, Spk> spk[3] = { { "L", mainSpeaker (fs, 2.40) }, { "P", mainSpeaker (fs, 2.43) }, { "SUB", subSpeaker (fs, subDist) } };
        for (const auto& [name, s] : spk)
        {
            acoustic::BassChannel b;
            b.name = name;
            b.isSub = std::string (name) == "SUB";
            b.resp = acoustic::complexResponse (measured (s, fs, lat), grid);
            in.push_back (b);
        }
        // the correction of M5 delays the nearer speakers to the latest arrival
        const double latest = std::max ({ 2.40, 2.43, subDist }) / 343.0 * 1000.0;
        in[0].delayMs = latest - 2.40 / 343.0 * 1000.0;
        in[1].delayMs = latest - 2.43 / 343.0 * 1000.0;
        in[2].delayMs = latest - subDist / 343.0 * 1000.0;
        in[2].bands = { { 0, 50.0, 5.0, -6.0 } };
        return in;
    };
    const auto in = channels (3.5);
    const auto al = acoustic::designBassAlignment (in, fs);
    CHECK (al.size() == 21);                  // 7 crossovers x 3 phase modes
    bool better = true;
    for (const auto& a : al) better = better && a.lossAfterDb <= a.lossBeforeDb + 1e-9 && a.worstAfterDb <= a.worstBeforeDb + 1e-6;
    CHECK (better);
    const monitor::BassAlignment* a80 = nullptr;
    for (const auto& a : al) if (a.hz == 80.0 && a.phaseMode == 0) a80 = &a;
    CHECK (a80 != nullptr);
    if (a80 == nullptr) return;
    mtest::report ("80 Hz: average loss before [dB]", a80->lossBeforeDb);
    mtest::report ("80 Hz: deepest loss before [dB]", a80->worstBeforeDb);
    mtest::report ("80 Hz: average loss after [dB]", a80->lossAfterDb);
    mtest::report ("80 Hz: subwoofer delay [ms]", a80->subDelayMs);
    mtest::report ("80 Hz: mains delay [ms]", a80->mainsDelayMs);
    mtest::report ("80 Hz: polarity inverted", a80->invert ? 1.0 : 0.0);
    CHECK (a80->lossAfterDb < 0.5);
    CHECK (a80->worstBeforeDb > 3.0);
    // the same search on the exact model of the room gives the same optimum
    {
        const auto hp = monitor::BassManager::highPass (80.0, fs), lp = monitor::BassManager::lowPass (80.0, fs);
        const auto L = mainSpeaker (fs, 2.40), P = mainSpeaker (fs, 2.43), S = subSpeaker (fs, 3.5);
        double best = 1e9;
        for (int inv = 0; inv < 2; ++inv)
            for (double r = -20.0; r <= 20.0; r += 0.01)
            {
                double sum = 0.0;
                int n = 0;
                for (double f : grid)
                {
                    if (f < 40.0 * 0.999 || f > 160.0 * 1.001) continue;
                    const auto corr = [&] (const acoustic::BassChannel& c) { return acoustic::correctionResponse (c.bands, c.gainDb, c.delayMs, 0, f, fs); };
                    const cd hpR = biq (hp, f, fs), lpR = biq (lp, f, fs);
                    const cd m = (L.at (f, fs, lat / fs) * corr (in[0]) + P.at (f, fs, lat / fs) * corr (in[1])) * hpR * hpR;
                    const cd s = 2.0 * S.at (f, fs, lat / fs) * corr (in[2]) * lpR * lpR * (inv ? -1.0 : 1.0);
                    const double om = 2.0 * kPi * f * r * 0.001;
                    const cd t = m * std::polar (1.0, std::min (0.0, om)) + s * std::polar (1.0, -std::max (0.0, om));
                    sum += 20.0 * std::log10 ((std::abs (m) + std::abs (s)) / std::abs (t));
                    ++n;
                }
                best = std::min (best, sum / n);
            }
        mtest::report ("80 Hz: best average loss of the exact model [dB]", best);
        CHECK (a80->lossAfterDb <= best + 0.05);
    }
    // physics: 1 m further away the subwoofer arrives 2.92 ms later; the alignment moves by as much
    {
        const auto far = channels (4.5);
        const auto al2 = acoustic::designBassAlignment (far, fs, { 80.0 });
        CHECK (! al2.empty());
        if (! al2.empty())
        {
            // with the correction delays (all aligned to the latest arrival) the relative timing is unchanged
            const double r1 = a80->subDelayMs - a80->mainsDelayMs, r2 = al2[0].subDelayMs - al2[0].mainsDelayMs;
            mtest::report ("subwoofer 1 m further, change of the alignment [ms]", r2 - r1);
            CHECK_NEAR (r2 - r1, 0.0, 0.1);
            CHECK (al2[0].invert == a80->invert);
            // without the arrival correction the alignment must take the 2.92 ms itself
            auto raw1 = channels (3.5), raw2 = channels (4.5);
            for (auto* v : { &raw1, &raw2 }) for (auto& c : *v) c.delayMs = 0.0;
            const auto b1 = acoustic::designBassAlignment (raw1, fs, { 80.0 }), b2 = acoustic::designBassAlignment (raw2, fs, { 80.0 });
            const double d1 = b1[0].subDelayMs - b1[0].mainsDelayMs, d2 = b2[0].subDelayMs - b2[0].mainsDelayMs;
            mtest::report ("without arrival correction, change of the alignment [ms]", d2 - d1);
            CHECK_NEAR (d2 - d1, -1.0 / 343.0 * 1000.0, 0.15);
        }
    }
    // end to end in the time domain: bass management with the alignment, the room, the microphone.
    // The loss against perfect addition seen at the microphone must be the one the model predicted.
    {
        monitor::CorrectionProfile p;
        for (int k = 0; k < 3; ++k)
        {
            monitor::CorrectionProfile::Channel c;
            c.speaker = in[static_cast<size_t> (k)].name;
            c.role = monitor::roleForSpeaker (c.speaker, k == 2);
            c.bands = in[static_cast<size_t> (k)].bands;
            c.delayMs = in[static_cast<size_t> (k)].delayMs;
            p.channels.push_back (c);
        }
        std::string err;
        p.bass = al;
        CHECK (p.validate (err));
        const auto roles = rolesOf ({ ChannelRole::Left, ChannelRole::Right, ChannelRole::Lfe });
        const std::pair<int, Spk> spk[3] = { { 0, mainSpeaker (fs, 2.40) }, { 1, mainSpeaker (fs, 2.43) }, { 2, subSpeaker (fs, 3.5) } };
        // RMS amplitude at the microphone of the speakers in 'which' (bit mask)
        auto micAmp = [&] (const std::vector<std::vector<double>>& x, int which)
        {
            const int len = static_cast<int> (x[0].size());
            std::vector<double> mic (static_cast<size_t> (len), 0.0);
            for (const auto& [c, s] : spk)
            {
                if ((which & (1 << c)) == 0) continue;
                std::vector<dsp::Biquad> b (s.f.size());
                for (size_t k = 0; k < b.size(); ++k) b[k].set (s.f[k]);
                const int d = static_cast<int> (std::lround (s.distM / 343.0 * fs));
                for (int i = 0; i + d < len; ++i)
                {
                    double v = x[static_cast<size_t> (c)][static_cast<size_t> (i)];
                    for (auto& q : b) v = q.process (v);
                    mic[static_cast<size_t> (i + d)] += v;
                }
            }
            double e = 0.0;
            for (int i = len / 2; i < len; ++i) e += mic[static_cast<size_t> (i)] * mic[static_cast<size_t> (i)];
            return std::sqrt (2.0 * e / (len / 2));
        };
        double worstDiff = 0.0, gain80 = 0.0;
        for (double f : { 56.6, 80.0, 113.0 })
            for (int aligned = 0; aligned < 2; ++aligned)
            {
                auto prof = p;
                if (aligned == 0) prof.bass.clear();
                monitor::RoomCorrection rc;
                rc.prepare (fs, 3, roles);
                rc.setProfile (&prof);
                monitor::StageSettings st;
                st.correction = true;
                st.bass = true;
                st.crossoverHz = 80.0;
                const int len = static_cast<int> (1.5 * fs);
                std::vector<std::vector<double>> x (3, std::vector<double> (static_cast<size_t> (len), 0.0));
                for (int i = 0; i < len; ++i) x[0][static_cast<size_t> (i)] = x[1][static_cast<size_t> (i)] = 0.25 * std::sin (2.0 * kPi * f * i / fs);
                runStage (rc, x, st);
                CHECK (rc.bassAligned() == (aligned == 1));
                const double a = micAmp (x, 3), b = micAmp (x, 4), ab = micAmp (x, 7);
                const double tdLoss = 20.0 * std::log10 ((a + b) / ab);
                // the model at this one frequency
                std::vector<acoustic::BassChannel> one = in;
                const Spk models[3] = { mainSpeaker (fs, 2.40), mainSpeaker (fs, 2.43), subSpeaker (fs, 3.5) };
                for (int k = 0; k < 3; ++k) one[static_cast<size_t> (k)].resp = acoustic::complexResponse (measured (models[k], fs, lat), { f });
                const double rel = aligned == 1 ? a80->subDelayMs - a80->mainsDelayMs : 0.0;
                const double model = acoustic::crossoverLoss (one, 80.0, 0, rel, aligned == 1 && a80->invert, fs).meanDb;
                mtest::report ("at " + std::to_string (f).substr (0, 5) + " Hz, " + (aligned ? "aligned" : "plain") + ": loss at the microphone / predicted [dB]", tdLoss);
                worstDiff = std::max (worstDiff, std::abs (tdLoss - model));
                if (f == 80.0) gain80 += aligned == 1 ? -tdLoss : tdLoss;
            }
        mtest::report ("time domain against the model, worst difference [dB]", worstDiff);
        CHECK (worstDiff < 0.2);
        mtest::report ("at 80 Hz the alignment gains [dB]", gain80);
        CHECK (gain80 >= 0.0);
    }
}

MTEST (M6_LatencyInTheChain)
{
    const double fs = 48000.0;
    auto e = std::make_unique<engine::AnalogEngine>();
    engine::EngineParams ep;
    ep.seed = 3;
    e->setParams (ep);
    e->prepare (fs, 512);
    auto chain = std::make_unique<monitor::InfinityChain>();
    chain->prepare (fs, 512, 2, { ChannelRole::Left, ChannelRole::Right });
    monitor::ChainSettings s;
    s.mode = monitor::ListenMode::Monitor;
    s.roomCorrection = true;
    s.mixingWork = true;
    CHECK (chain->totalLatency (*e, s) == 0);        // no profile
    const auto p = testProfile();
    chain->roomCorrection().setProfile (&p);
    CHECK (chain->totalLatency (*e, s) == 2304);
    s.mixingWork = false;
    CHECK (chain->totalLatency (*e, s) == 0);        // NAGRANIE
    s.mixingWork = true;
    s.roomCorrection = false;
    CHECK (chain->totalLatency (*e, s) == 0);
    s.roomCorrection = true;
    s.analogInMonitor = true;
    CHECK (chain->totalLatency (*e, s) == 2304 + e->latencySamples());
    s.analogInMonitor = false;
    monitor::ChainSettings mixS = s;
    mixS.mode = monitor::ListenMode::Mix;
    CHECK (chain->totalLatency (*e, mixS) == e->latencySamples());
    // offline export in MONITOR + MIKS: nothing for listening is heard, but the reported latency is kept
    s.nonRealtime = true;
    CHECK (chain->totalLatency (*e, s) == 2304);
    std::vector<double> L (512, 0.0), R (512, 0.0);
    for (int blk = 0; blk < 10; ++blk)
    {
        double* pp[2] = { L.data(), R.data() };
        chain->process (*e, s, pp, 2, 512, {});
    }
    std::vector<double> outL, outR;
    for (int blk = 0; blk < 10; ++blk)
    {
        std::fill (L.begin(), L.end(), 0.0);
        std::fill (R.begin(), R.end(), 0.0);
        if (blk == 0) L[0] = R[0] = 0.5;
        double* pp[2] = { L.data(), R.data() };
        chain->process (*e, s, pp, 2, 512, {});
        outL.insert (outL.end(), L.begin(), L.end());
        outR.insert (outR.end(), R.begin(), R.end());
    }
    CHECK (outL[2304] == 0.5 && outR[2304] == 0.5);
    double other = 0.0;
    for (size_t i = 0; i < outL.size(); ++i) if (i != 2304) other = std::max ({ other, std::abs (outL[i]), std::abs (outR[i]) });
    CHECK (other == 0.0);
    CHECK (! chain->roomCorrection().running());
}
