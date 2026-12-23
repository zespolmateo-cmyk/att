// Etap 2 verification: equalisers, compressors, pentode, power network, ground loop, bus crosstalk
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Engine/AnalogEngine.h"
#include "../Source/Core/Engine/Measurement.h"
#include "../Source/Core/DSP/FFT.h"

#include <memory>

using namespace mateo;
using namespace mateo::engine;

static const double kFs2 = 48000.0;

// a neutral chain (line in/out only) with the processors under test
static EngineParams neutral()
{
    EngineParams p;
    p.mode = EngineMode::FullChain;
    p.slotIn = p.slotA = p.slotB = p.slotOut = StageType::None;
    p.depth = 0.0; p.crosstalk = 0.0; p.noise = 0.0; p.drift = 0.0; p.phase = 0.0;
    p.oversampling = 4;
    return p;
}

static double respAt (const std::vector<lab::FreqPoint>& r, double hz)
{
    double best = 1e9, v = 0.0;
    for (const auto& f : r) if (std::abs (std::log (f.hz / hz)) < best) { best = std::abs (std::log (f.hz / hz)); v = f.magDb; }
    return v;
}

MTEST (EQ_Passive_LowBoostAndTheDip)
{
    auto p = neutral();
    p.eqType = StageType::EqPassive;
    p.peq.lowFreq = 2; p.peq.lowBoost = 5;
    const std::vector<double> f { 30, 60, 100, 250, 1000 };
    const auto boost = lab::measureResponse (p, kFs2, f, -36.0);
    p.peq.lowBoost = 7; p.peq.lowAtten = 5;
    const auto trick = lab::measureResponse (p, kFs2, f, -36.0);
    mtest::report ("boost 5 @60 Hz: gain at 30 Hz", respAt (boost, 30), "dB");
    mtest::report ("boost 5 @60 Hz: gain at 1 kHz", respAt (boost, 1000), "dB");
    mtest::report ("boost 7 + atten 5: gain at 30 Hz", respAt (trick, 30), "dB");
    mtest::report ("boost 7 + atten 5: gain at 100 Hz (dip)", respAt (trick, 100), "dB");
    CHECK (respAt (boost, 30) > 4.5);
    CHECK (std::abs (respAt (boost, 1000)) < 0.4);
    CHECK (respAt (trick, 100) < -1.0);              // the famous dip above the boost
    CHECK (respAt (trick, 30) > respAt (trick, 100) + 1.5);
}

MTEST (EQ_Passive_HighBoostResonance)
{
    auto p = neutral();
    p.eqType = StageType::EqPassive;
    p.peq.highFreq = 4; p.peq.highBoost = 6; p.peq.bandwidth = 2;   // 10 kHz, fairly sharp
    const auto r = lab::measureResponse (p, kFs2, { 1000, 5000, 10000, 16000 }, -36.0);
    mtest::report ("HF boost 6 @10 kHz: at 10 kHz", respAt (r, 10000), "dB");
    mtest::report ("HF boost 6 @10 kHz: at 5 kHz", respAt (r, 5000), "dB");
    CHECK (respAt (r, 10000) > 7.0);
    CHECK (respAt (r, 10000) > respAt (r, 5000) + 3.0);
    CHECK (std::abs (respAt (r, 1000)) < 0.5);
}

MTEST (EQ_Passive_InductorSaturatesWithLevel)
{
    auto p = neutral();
    p.eqType = StageType::EqPassive;
    p.peq.highFreq = 2; p.peq.highBoost = 10; p.peq.bandwidth = 1;   // 5 kHz peak
    p.transformer = 1.0;                                             // small inductor core
    p.autoGain = 1;
    const auto lo = lab::measureResponse (p, kFs2, { 5000 }, -40.0);
    const auto hi = lab::measureResponse (p, kFs2, { 5000 }, -10.0);
    mtest::report ("5 kHz boost at -40 dBFS", lo[0].magDb, "dB");
    mtest::report ("5 kHz boost at -10 dBFS (core current)", hi[0].magDb, "dB");
    CHECK (hi[0].magDb < lo[0].magDb - 0.3);   // the resonance detunes / compresses when driven
}

MTEST (EQ_Console_BellAndProportionalQ)
{
    auto p = neutral();
    p.eqType = StageType::EqConsole;
    p.ceq.lmfFreq = 1000.0; p.ceq.lmfGain = 9.0; p.ceq.lmfQ = 1.0;
    const auto r = lab::measureResponse (p, kFs2, { 500, 1000, 2000 }, -30.0);
    mtest::report ("console bell +9 dB @1 kHz: at 1 kHz", respAt (r, 1000), "dB");
    CHECK (std::abs (respAt (r, 1000) - 9.0) < 0.6);
    // proportional Q: relative width (gain at one octave / centre gain) shrinks with gain
    p.ceq.lmfGain = 3.0;
    const auto s = lab::measureResponse (p, kFs2, { 500, 1000 }, -30.0);
    p.ceq.lmfGain = 15.0;
    const auto t = lab::measureResponse (p, kFs2, { 500, 1000 }, -30.0);
    const double wideSmall = respAt (s, 500) / respAt (s, 1000), wideBig = respAt (t, 500) / respAt (t, 1000);
    mtest::report ("octave/centre ratio at +3 dB", wideSmall);
    mtest::report ("octave/centre ratio at +15 dB", wideBig);
    CHECK (wideBig < wideSmall - 0.05);
}

MTEST (EQ_Console_HighPass)
{
    auto p = neutral();
    p.eqType = StageType::EqConsole;
    p.ceq.hpf = 100.0;
    const auto r = lab::measureResponse (p, kFs2, { 25, 100, 1000 }, -30.0);
    mtest::report ("HPF 100 Hz: at 100 Hz", respAt (r, 100), "dB");
    mtest::report ("HPF 100 Hz: at 25 Hz", respAt (r, 25), "dB");
    CHECK (std::abs (respAt (r, 100) + 3.0) < 0.7);
    CHECK (respAt (r, 25) < -20.0);
}

static double slopeAbove (const std::vector<lab::CurvePoint>& c, double from, double to)
{
    const lab::CurvePoint* a = nullptr; const lab::CurvePoint* b = nullptr;
    for (const auto& p : c) { if (std::abs (p.inDb - from) < 0.01) a = &p; if (std::abs (p.inDb - to) < 0.01) b = &p; }
    if (! a || ! b) return 0.0;
    return (b->outDb - a->outDb) / (b->inDb - a->inDb);
}

MTEST (Comp_VCA_StaticCurve)
{
    auto p = neutral();
    p.compType = StageType::CompVca;
    p.comp.threshold = -24.0; p.comp.ratio = 4.0; p.comp.attackMs = 3.0; p.comp.releaseMs = 300.0;
    const auto c = lab::measureCompressionCurve (p, kFs2, -42.0, 0.0, 3.0);
    const double s = slopeAbove (c, -12.0, 0.0);
    mtest::report ("VCA 4:1 slope above the knee", s);
    mtest::report ("VCA GR at 0 dBFS", c.back().grDb, "dB");
    CHECK (std::abs (s - 0.25) < 0.05);
    CHECK (c.front().grDb < 0.3);
}

MTEST (Comp_FET_Ratio_And_Distortion)
{
    auto p = neutral();
    p.compType = StageType::CompFet;
    p.comp.threshold = -24.0; p.comp.ratio = 8.0; p.comp.attackMs = 0.3; p.comp.releaseMs = 200.0;
    const auto c = lab::measureCompressionCurve (p, kFs2, -42.0, 0.0, 3.0);
    const double s = slopeAbove (c, -12.0, 0.0);
    mtest::report ("FET 8:1 slope above the knee", s);
    CHECK (std::abs (s - 0.125) < 0.05);
    // at a similar amount of gain reduction the FET cell distorts more than the VCA cell
    auto v = p; v.compType = StageType::CompVca; v.comp.ratio = 8.0;
    const auto tf = lab::measureThd (p, kFs2, 1000.0, -12.0);
    const auto tv = lab::measureThd (v, kFs2, 1000.0, -12.0);
    mtest::report ("THD FET at ~10 dB GR", tf.thdPercent, "%");
    mtest::report ("THD VCA at ~10 dB GR", tv.thdPercent, "%");
    CHECK (tf.thdPercent > tv.thdPercent);
}

MTEST (Comp_VariMu_RatioGrowsWithLevel)
{
    auto p = neutral();
    p.compType = StageType::CompVariMu;
    p.comp.threshold = -24.0; p.comp.ratio = 6.0; p.comp.attackMs = 1.0; p.comp.releaseMs = 400.0;
    const auto c = lab::measureCompressionCurve (p, kFs2, -42.0, 0.0, 3.0);
    const double nearKnee = slopeAbove (c, -24.0, -15.0), high = slopeAbove (c, -9.0, 0.0);
    mtest::report ("vari-mu slope near threshold", nearKnee);
    mtest::report ("vari-mu slope at high level", high);
    CHECK (high < nearKnee - 0.05);   // stronger compression (higher ratio) at higher level
    CHECK (c.back().grDb > 3.0);
}

MTEST (Comp_Opto_ProgramDependentRelease)
{
    auto p = neutral();
    p.compType = StageType::CompOpto;
    p.comp.threshold = -26.0; p.comp.ratio = 4.0;
    const double shortBurst = lab::measureReleaseTime (p, kFs2, -6.0, 0.25);
    const double longBurst = lab::measureReleaseTime (p, kFs2, -6.0, 6.0);
    mtest::report ("opto release after 0.25 s of compression", shortBurst, "s");
    mtest::report ("opto release after 6 s of compression", longBurst, "s");
    CHECK (longBurst > 1.5 * shortBurst);   // the photocell remembers the light
}

MTEST (Comp_StereoLink)
{
    auto run = [] (bool link)
    {
        auto p = neutral();
        p.compType = StageType::CompVca;
        p.comp.threshold = -30.0; p.comp.ratio = 10.0; p.comp.link = link;
        const size_t n = static_cast<size_t> (kFs2);
        std::vector<double> l (n), r (n), oL, oR;
        for (size_t i = 0; i < n; ++i)
        {
            l[i] = 0.5 * std::sin (constants::twoPi * 1000.0 * i / kFs2);   // loud left
            r[i] = 0.01 * std::sin (constants::twoPi * 700.0 * i / kFs2);   // quiet right
        }
        lab::render (p, kFs2, l, r, oL, oR);
        double ein = 0.0, eout = 0.0;
        for (size_t i = n / 2; i < n; ++i) { ein += r[i] * r[i]; eout += oR[i] * oR[i]; }
        return gainToDb (std::sqrt (eout / ein));
    };
    const double linked = run (true), unlinked = run (false);
    mtest::report ("quiet channel gain, linked", linked, "dB");
    mtest::report ("quiet channel gain, unlinked", unlinked, "dB");
    CHECK (linked < -6.0);
    CHECK (std::abs (unlinked) < 0.5);
}

MTEST (Chain_FullChainSafeAndExact)
{
    auto p = neutral();
    p.slotIn = StageType::TransformerNickel; p.slotA = StageType::PentodeEF86; p.slotB = StageType::BjtClassA; p.slotOut = StageType::TransformerSteel;
    p.eqType = StageType::EqPassive; p.peq.lowBoost = 6; p.peq.highBoost = 4;
    p.compType = StageType::CompOpto; p.comp.threshold = -20.0;
    p.noise = 0.6; p.drift = 0.5; p.depth = 0.5; p.crosstalk = 0.3;
    const auto st = lab::measureStability (p, kFs2);
    mtest::report ("full chain max output under abuse", st.maxOutput);
    CHECK (st.finite);
    CHECK (st.impulseDecays);
    CHECK (lab::checkBypassExact (p, kFs2));
    CHECK (lab::checkDeterministic (p, kFs2));
    p.compBeforeEq = true;
    CHECK (lab::checkDeterministic (p, kFs2));
}

MTEST (Power_MainsVoltage_RegulatedVsUnregulated)
{
    auto run = [] (double mains, int rail)
    {
        auto p = neutral();
        p.slotA = StageType::Tube12AX7;
        p.eqType = StageType::EqConsole;   // puts the regulated op-amp rail in the network
        p.mainsVoltage = mains;
        auto e = std::make_unique<AnalogEngine>();
        e->setParams (p);
        e->prepare (kFs2, 512);
        std::vector<double> l (512, 0.0), r (512, 0.0);
        double* ch[2] = { l.data(), r.data() };
        for (int b = 0; b < 400; ++b) { std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0); e->process (ch, 2, 512); }
        return static_cast<double> (e->diagnostics().railV[rail].load());
    };
    const double tubeNom = run (0.0, 0), tubeLow = run (-0.1, 0);
    const double opNom = run (0.0, 2), opLow = run (-0.1, 2);
    mtest::report ("tube HT at nominal mains", tubeNom, "V");
    mtest::report ("tube HT at mains -10 %", tubeLow, "V");
    mtest::report ("op-amp rail at nominal mains", opNom, "V");
    mtest::report ("op-amp rail at mains -10 %", opLow, "V");
    CHECK (tubeLow < tubeNom * 0.93);
    CHECK (std::abs (opLow - opNom) < 0.05);   // the regulator holds
}

static double bandEnergyDb (const std::vector<double>& x, size_t start, int n, double f0, double fs)
{
    std::vector<std::complex<double>> b (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i) b[static_cast<size_t> (i)] = x[start + static_cast<size_t> (i)] * (0.5 - 0.5 * std::cos (constants::twoPi * i / n));
    dsp::fft (b);
    const int k = static_cast<int> (std::lround (f0 * n / fs));
    double e = 0.0;
    for (int j = k - 2; j <= k + 2; ++j) e += std::norm (b[static_cast<size_t> (j)]);
    return 10.0 * std::log10 (e + 1e-30);
}

MTEST (GroundLoop_HumIsControlled)
{
    auto p = neutral();
    p.slotA = StageType::Tube12AX7;
    p.mainsHz = 50.0;
    const size_t n = static_cast<size_t> (kFs2 * 1.5);
    std::vector<double> in (n, 0.0), oL, oR;
    p.groundLoop = 0.0;
    lab::render (p, kFs2, in, in, oL, oR);
    double off = 0.0; for (size_t i = n / 2; i < n; ++i) off = std::max (off, std::abs (oL[i]));
    p.groundLoop = 0.7;
    lab::render (p, kFs2, in, in, oL, oR);
    double on = 0.0; for (size_t i = n / 2; i < n; ++i) on = std::max (on, std::abs (oL[i]));
    const double e50 = bandEnergyDb (oL, n / 2, 32768, 50.0, kFs2), e75 = bandEnergyDb (oL, n / 2, 32768, 75.0, kFs2);
    const double e100 = bandEnergyDb (oL, n / 2, 32768, 100.0, kFs2);
    mtest::report ("hum peak, star ground", gainToDb (off), "dBFS");
    mtest::report ("hum peak, ground loop 70 %", gainToDb (on), "dBFS");
    mtest::report ("50 Hz vs 75 Hz energy", e50 - e75, "dB");
    mtest::report ("100 Hz (rectifier buzz) vs 75 Hz", e100 - e75, "dB");
    CHECK (gainToDb (off) < -140.0);
    CHECK (gainToDb (on) > -80.0 && gainToDb (on) < -40.0);
    CHECK (e50 > e75 + 20.0);
    CHECK (e100 > e75 + 10.0);
}

MTEST (Bus_CrosstalkBetweenTracks)
{
    auto run = [] (double amount)
    {
        auto p = neutral();
        p.powerGroup = 4;                 // bus D
        p.busCrosstalk = amount;
        auto a = std::make_unique<AnalogEngine>();
        auto b = std::make_unique<AnalogEngine>();
        a->setParams (p); a->prepare (kFs2, 512);
        b->setParams (p); b->prepare (kFs2, 512);
        std::vector<double> la (512), ra (512), lb (512), rb (512);
        double* cha[2] = { la.data(), ra.data() };
        double* chb[2] = { lb.data(), rb.data() };
        double ph = 0.0, e = 0.0;
        for (int blk = 0; blk < 200; ++blk)
        {
            for (int i = 0; i < 512; ++i) { la[static_cast<size_t> (i)] = ra[static_cast<size_t> (i)] = 0.5 * std::sin (ph); ph += constants::twoPi * 3000.0 / kFs2; }
            std::fill (lb.begin(), lb.end(), 0.0); std::fill (rb.begin(), rb.end(), 0.0);
            a->process (cha, 2, 512);
            b->process (chb, 2, 512);
            if (blk > 100) for (double v : lb) e += v * v;
        }
        return gainToDb (std::sqrt (2.0 * e / (99.0 * 512.0)) / 0.5);
    };
    const double none = run (0.0), some = run (0.8);
    mtest::report ("bleed into silent track, crosstalk 0 %", none, "dB");
    mtest::report ("bleed into silent track, crosstalk 80 % (3 kHz)", some, "dB");
    CHECK (none < -150.0);
    CHECK (some > -70.0 && some < -30.0);
}
