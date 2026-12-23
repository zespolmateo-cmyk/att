// Real-time engine verification: the professional test system for every model
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Engine/AnalogEngine.h"
#include "../Source/Core/Engine/Measurement.h"
#include "../Source/Core/Engine/Stages.h"

#include <memory>

using namespace mateo;
using namespace mateo::engine;

static const double kFs = 48000.0;

static EngineParams modelParams (ModelId m)
{
    EngineParams p;
    p.model = m;
    p.oversampling = 4;
    return p;
}

MTEST (Engine_AllModels_Safety)
{
    for (int m = 0; m < static_cast<int> (ModelId::Count); ++m)
    {
        const auto p = modelParams (static_cast<ModelId> (m));
        const auto st = lab::measureStability (p, kFs);
        std::printf ("    %-20s finite=%d maxOut=%.2f recovery=%.0f ms impulseDecays=%d\n", modelName (p.model), st.finite, st.maxOutput, st.recoveryMs, st.impulseDecays);
        CHECK (st.finite);
        CHECK (st.impulseDecays);
        CHECK (st.recoveryMs < 1500.0); // coupling capacitors / core remanence after +24 dBFS and DC abuse
        CHECK (st.maxOutput < 64.0); // +36 dBFS ceiling: nothing may blow up
    }
}

MTEST (Engine_NullAndBypass_Exact)
{
    for (int m : { 0, 3, 5, 7 })
    {
        const auto p = modelParams (static_cast<ModelId> (m));
        CHECK (lab::checkBypassExact (p, kFs));
        CHECK (lab::checkMixZeroExact (p, kFs));
    }
}

MTEST (Engine_Deterministic_Recall)
{
    auto p = modelParams (ModelId::TubePreampAX7);
    p.noise = 0.8; p.drift = 0.8;
    CHECK (lab::checkDeterministic (p, kFs));
}

MTEST (Engine_THD_Table)
{
    std::printf ("    %-20s %9s %9s %9s %8s %8s %8s\n", "model", "THD-18", "THD-6", "IMD", "H2", "H3", "noise");
    for (int m = 0; m < static_cast<int> (ModelId::Count); ++m)
    {
        const auto p = modelParams (static_cast<ModelId> (m));
        const auto a = lab::measureThd (p, kFs, 1000.0, -18.0);
        const auto b = lab::measureThd (p, kFs, 1000.0, -6.0);
        const auto imd = lab::measureImdSmpte (p, kFs, -12.0);
        const double nf = lab::measureNoiseFloor (p, kFs);
        std::printf ("    %-20s %8.4f%% %8.3f%% %8.3f%% %8.1f %8.1f %8.1f\n", modelName (p.model), a.thdPercent, b.thdPercent, imd.imdPercent, a.harmonicsDb[2], a.harmonicsDb[3], nf);
        CHECK (b.thdPercent >= a.thdPercent * 0.9);   // hotter is never cleaner
        CHECK (a.thdPercent < 5.0);                    // default setting stays musical
        CHECK (nf < -90.0);
    }
}

MTEST (Engine_Drive_IncreasesHarmonics)
{
    double prev = -1.0;
    for (double d : { 0.2, 0.5, 0.8 })
    {
        auto p = modelParams (ModelId::TubePreampAX7);
        p.drive = d;
        const auto r = lab::measureThd (p, kFs, 1000.0, -18.0);
        mtest::report ("tube THD at drive " + std::to_string (d).substr (0, 3), r.thdPercent, "%");
        CHECK (r.thdPercent > prev);
        prev = r.thdPercent;
    }
}

MTEST (Engine_Harmonics_Knob_Is_Feedback)
{
    auto lo = modelParams (ModelId::TubePreampAX7);
    auto hi = lo;
    lo.harmonics = 0.1; hi.harmonics = 0.9;
    const auto a = lab::measureThd (lo, kFs, 1000.0, -12.0);
    const auto b = lab::measureThd (hi, kFs, 1000.0, -12.0);
    mtest::report ("HARMONICS 10% (more feedback)", a.thdPercent, "%");
    mtest::report ("HARMONICS 90% (less feedback)", b.thdPercent, "%");
    CHECK (b.thdPercent > 1.5 * a.thdPercent);
}

MTEST (Engine_Transformer_FrequencyDependentSaturation)
{
    auto p = modelParams (ModelId::IronVintage);
    p.transformer = 0.8;
    p.drive = 0.7;
    const auto lf = lab::measureThd (p, kFs, 30.0, -6.0);
    const auto mf = lab::measureThd (p, kFs, 1000.0, -6.0);
    mtest::report ("iron THD @30 Hz", lf.thdPercent, "%");
    mtest::report ("iron THD @1 kHz", mf.thdPercent, "%");
    CHECK (lf.thdPercent > 3.0 * mf.thdPercent);
    CHECK (lf.harmonicsDb[3] > lf.harmonicsDb[2]); // symmetric core: odd harmonics dominate
}

MTEST (Engine_Transformer_MagneticMemory)
{
    TransformerStage t (models::coreVintageSteel(), 1.0, 450.0);
    t.prepare (kFs * 4);
    StageControls c;
    c.transformer = 0.9;
    t.configure (c);
    t.reset();
    StageEnv env;
    // loud 20 Hz burst, ending on a positive half wave, then silence
    const int n = static_cast<int> (kFs * 4 * 0.1);
    for (int i = 0; i < n; ++i)
        t.process (20.0 * std::sin (constants::twoPi * 20.0 * i / (kFs * 4)), env);
    for (int i = 0; i < static_cast<int> (kFs * 4 * 0.5); ++i)
        t.process (0.0, env);
    mtest::report ("remanent flux after burst", t.flux(), "T");
    CHECK (std::abs (t.flux()) > 1e-3);
}

MTEST (Engine_Oversampling_ReducesAliasing)
{
    auto p = modelParams (ModelId::TubePreampAX7);
    p.drive = 0.85;
    p.oversampling = 1;
    const double a1 = lab::measureAliasing (p, kFs, 15000.0, -6.0);
    p.oversampling = 8;
    const double a8 = lab::measureAliasing (p, kFs, 15000.0, -6.0);
    mtest::report ("aliasing x1", a1, "dBc");
    mtest::report ("aliasing x8", a8, "dBc");
    CHECK (a8 < a1 - 15.0);
}

MTEST (Engine_FrequencyResponse_Flat)
{
    for (int m : { 0, 1, 3, 7 })
    {
        auto p = modelParams (static_cast<ModelId> (m));
        const auto resp = lab::measureResponse (p, kFs, { 30, 100, 1000, 5000, 15000 }, -30.0);
        for (const auto& f : resp)
        {
            if (std::abs (f.magDb) > 1.5)
                std::printf ("    %s %.0f Hz %.2f dB\n", modelName (p.model), f.hz, f.magDb);
            CHECK (std::abs (f.magDb) < 1.5);
        }
    }
}

MTEST (Engine_Latency_Is_Exact)
{
    auto p = modelParams (ModelId::ModernOpAmp);
    p.depth = 0.0; p.crosstalk = 0.0; p.noise = 0.0; p.drift = 0.0; p.phase = 0.0;
    for (int os : { 1, 2, 4, 8, 16, 32 })
    {
        p.oversampling = os;
        auto e = std::make_unique<AnalogEngine>();
        e->setParams (p);
        e->prepare (kFs, 512);
        const int lat = e->latencySamples();
        // a band-limited click: find the centre of energy of the response
        std::vector<double> in (4096, 0.0), oL, oR;
        for (int i = -8; i <= 8; ++i) in[static_cast<size_t> (1000 + i)] = 0.3 * std::exp (-0.5 * i * i / 4.0);
        lab::render (p, kFs, in, in, oL, oR);
        size_t pk = 0;
        for (size_t i = 0; i < oL.size(); ++i) if (std::abs (oL[i]) > std::abs (oL[pk])) pk = i;
        mtest::report ("x" + std::to_string (os) + " reported / measured latency", lat, std::to_string (static_cast<int> (pk) - 1000).c_str());
        CHECK (std::abs (static_cast<int> (pk) - 1000 - lat) <= 1);
    }
}

MTEST (Engine_MonoCompatibility)
{
    auto p = modelParams (ModelId::BritClassA);
    p.depth = 1.0; p.mismatch = 1.0; p.monoSafe = false; p.crosstalk = 1.0;
    const double loss = lab::measureMonoLoss (p, kFs);
    mtest::report ("mono sum change (DEPTH 100%, mismatch 100%)", loss, "dB");
    CHECK (loss > -0.3);
}

MTEST (Engine_PowerSag_Reacts)
{
    auto p = modelParams (ModelId::TubePreampAX7);
    p.sag = 1.0; p.noise = 0.0;
    auto e = std::make_unique<AnalogEngine>();
    e->setParams (p);
    e->prepare (kFs, 512);
    std::vector<double> l (512), r (512);
    double* ch[2] = { l.data(), r.data() };
    auto run = [&] (double amp, int blocks)
    {
        double ph = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < 512; ++i) { l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = amp * std::sin (ph); ph += constants::twoPi * 100.0 / kFs; }
            e->process (ch, 2, 512);
        }
        return static_cast<double> (e->diagnostics().railFactor.load());
    };
    const double quiet = run (0.001, 200);
    const double loud = run (1.0, 200);
    mtest::report ("rail factor quiet", quiet);
    mtest::report ("rail factor loud", loud);
    CHECK (std::abs (loud - quiet) > 0.001);
}

MTEST (Engine_SharedPowerBus_Couples_Instances)
{
    // instance A plays a loud low note, instance B is silent: B must feel A through the shared rail
    auto run = [] (int groupA, int groupB, double& railB_quiet, double& railB_loud, int& count)
    {
        auto p = modelParams (ModelId::ConsoleChannel);
        p.sag = 1.0; p.noise = 0.0; p.load = 1.0;
        auto pa = p; pa.powerGroup = groupA;
        auto pb = p; pb.powerGroup = groupB;
        auto a = std::make_unique<AnalogEngine>();
        auto b = std::make_unique<AnalogEngine>();
        a->setParams (pa); a->prepare (kFs, 512);
        b->setParams (pb); b->prepare (kFs, 512);
        std::vector<double> la (512), ra (512), lb (512, 0.0), rb (512, 0.0);
        double* cha[2] = { la.data(), ra.data() };
        double* chb[2] = { lb.data(), rb.data() };
        double ph = 0.0, minQuiet = 1e9, minLoud = 1e9;
        for (int blk = 0; blk < 300; ++blk)
        {
            const double amp = blk < 150 ? 0.0 : 2.0;
            for (int i = 0; i < 512; ++i) { la[static_cast<size_t> (i)] = ra[static_cast<size_t> (i)] = amp * std::sin (ph); ph += constants::twoPi * 50.0 / kFs; }
            std::fill (lb.begin(), lb.end(), 0.0); std::fill (rb.begin(), rb.end(), 0.0);
            a->process (cha, 2, 512);
            b->process (chb, 2, 512);
            const double v = b->diagnostics().railVolts.load();
            if (blk > 100 && blk < 150) minQuiet = std::min (minQuiet, v);
            if (blk > 250) minLoud = std::min (minLoud, v);
        }
        railB_quiet = minQuiet; railB_loud = minLoud;
        count = b->diagnostics().busInstances.load();
    };
    double q = 0, l = 0, q2 = 0, l2 = 0;
    int n = 0, n2 = 0;
    run (3, 3, q, l, n);
    run (0, 0, q2, l2, n2);
    mtest::report ("B rail, A silent (shared bus C)", q, "V");
    mtest::report ("B rail, A loud   (shared bus C)", l, "V");
    mtest::report ("B rail, A loud   (separate supplies)", l2, "V");
    CHECK (n == 2);
    CHECK (q - l > 0.05);
    CHECK (std::abs (q2 - l2) < 1e-6);
}

MTEST (Engine_Noise_IsControlled)
{
    auto p = modelParams (ModelId::TubePreampAX7);
    p.noise = 0.0;
    const double off = lab::measureNoiseFloor (p, kFs);
    p.noise = 0.5;
    const double phys = lab::measureNoiseFloor (p, kFs);
    p.noise = 1.0;
    const double hot = lab::measureNoiseFloor (p, kFs);
    mtest::report ("noise floor NOISE 0%", off, "dBFS");
    mtest::report ("noise floor NOISE 50% (physical)", phys, "dBFS");
    mtest::report ("noise floor NOISE 100%", hot, "dBFS");
    CHECK (off < -130.0); // numerical floor of the Newton solvers
    CHECK (phys > off + 20.0);
    CHECK (hot > phys + 20.0);
}

MTEST (Engine_Calibration_Headroom)
{
    auto p = modelParams (ModelId::ConsoleChannel);
    p.drive = 0.7;
    p.calibrationDbu = 14.0;
    const auto lowRef = lab::measureThd (p, kFs, 1000.0, -3.0);
    p.calibrationDbu = 24.0;
    const auto highRef = lab::measureThd (p, kFs, 1000.0, -3.0);
    mtest::report ("console THD, 0 dBFS = +14 dBu", lowRef.thdPercent, "%");
    mtest::report ("console THD, 0 dBFS = +24 dBu", highRef.thdPercent, "%");
    CHECK (lowRef.thdPercent < highRef.thdPercent);
}

MTEST (Engine_CPU_Report)
{
    for (int m : { 0, 3, 7 })
    {
        auto p = modelParams (static_cast<ModelId> (m));
        for (int os : { 2, 4, 8 })
        {
            p.oversampling = os;
            mtest::report (std::string (modelName (p.model)) + " x" + std::to_string (os), lab::measureCpu (p, kFs, 0.5), "% core");
        }
    }
}
