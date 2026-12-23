// Laboratory solver verification against closed-form results
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Circuit/Circuit.h"
#include "../Source/Core/Circuit/SpiceParser.h"

using namespace mateo::circuit;

static bool load (Circuit& c, const char* net)
{
    auto r = SpiceParser::parse (net, c);
    for (auto& e : r.errors) std::printf ("    parse error: %s\n", e.c_str());
    return r.ok;
}

MTEST (Lab_RC_StepResponse)
{
    Circuit c;
    CHECK (load (c, "* RC\nV1 in 0 PULSE(0 1 0 1n 1n 1 2)\nR1 in out 1k\nC1 out 0 1u\n"));
    auto r = c.transient (1e-6, 5e-3, 0.0, { "V(out)" });
    CHECK (r.ok);
    // tau = 1 ms -> at t = 1 ms, 1 - e^-1
    double v1ms = 0.0;
    for (size_t i = 0; i < r.time.size(); ++i)
        if (std::abs (r.time[i] - 1e-3) < 1e-9) v1ms = r.data[0][i];
    mtest::report ("V(out) at t=tau", v1ms, "V");
    CHECK_NEAR (v1ms, 1.0 - std::exp (-1.0), 2e-3);
}

MTEST (Lab_RC_AC_Corner)
{
    Circuit c;
    CHECK (load (c, "* RC AC\nV1 in 0 DC 0 AC 1\nR1 in out 1k\nC1 out 0 159.155n\n"));
    auto r = c.ac (100, 100.0, 10000.0, { "V(out)" });
    CHECK (r.ok);
    // find 1 kHz
    double magDb = 0.0, phase = 0.0;
    for (size_t i = 0; i < r.freq.size(); ++i)
        if (std::abs (r.freq[i] - 1000.0) < 1.0) { magDb = 20.0 * std::log10 (std::abs (r.data[0][i])); phase = std::arg (r.data[0][i]) * 180.0 / 3.14159265358979; }
    mtest::report ("|H| at fc", magDb, "dB");
    mtest::report ("phase at fc", phase, "deg");
    CHECK_NEAR (magDb, -3.0103, 0.01);
    CHECK_NEAR (phase, -45.0, 0.1);
}

MTEST (Lab_RLC_Resonance)
{
    Circuit c;
    // series RLC, f0 = 1/(2 pi sqrt(LC)) = 1591.55 Hz for L=10m C=1u
    CHECK (load (c, "* RLC\nV1 in 0 AC 1\nR1 in a 10\nL1 a b 10m\nC1 b 0 1u\n"));
    auto r = c.ac (200, 1000.0, 2500.0, { "I(V1)" });
    CHECK (r.ok);
    double best = 0.0, fbest = 0.0;
    for (size_t i = 0; i < r.freq.size(); ++i)
        if (std::abs (r.data[0][i]) > best) { best = std::abs (r.data[0][i]); fbest = r.freq[i]; }
    mtest::report ("resonance", fbest, "Hz");
    CHECK_NEAR (fbest, 1591.55, 12.0);
    CHECK_NEAR (best, 0.1, 0.002);
}

MTEST (Lab_Transformer_TurnsRatio)
{
    Circuit c;
    // 1:2 voltage ratio -> L2 = 4 L1, k ~ 1
    CHECK (load (c, "* XFMR\nV1 in 0 SIN(0 1 1k)\nR1 in p 1\nL1 p 0 1 R=0.5\nL2 s 0 4 R=2\nK1 L1 L2 0.9999\nRL s 0 100k\n"));
    auto r = c.transient (5e-6, 6e-3, 3e-3, { "V(s)", "V(p)" });
    CHECK (r.ok);
    double pk = 0.0, pkp = 0.0;
    for (size_t i = 0; i < r.time.size(); ++i) { pk = std::max (pk, std::abs (r.data[0][i])); pkp = std::max (pkp, std::abs (r.data[1][i])); }
    mtest::report ("secondary/primary ratio", pk / pkp);
    CHECK_NEAR (pk / pkp, 2.0, 0.02);
}

MTEST (Lab_Diode_Clipper)
{
    Circuit c;
    CHECK (load (c, "* clipper\nV1 in 0 SIN(0 5 1k)\nR1 in out 1k\nD1 out 0 DMOD\nD2 0 out DMOD\n.model DMOD D(IS=2.52n N=1.752 RS=0.568)\n"));
    auto r = c.transient (2e-6, 2e-3, 0.0, { "V(out)" });
    CHECK (r.ok);
    double pk = 0.0;
    for (double v : r.data[0]) pk = std::max (pk, v);
    mtest::report ("clipped peak", pk, "V");
    CHECK (pk > 0.6 && pk < 1.0);
}

MTEST (Lab_BJT_CommonEmitter)
{
    Circuit c;
    CHECK (load (c, "* CE amp\nVCC vcc 0 DC 15\nR1 vcc b 47k\nR2 b 0 10k\nRC vcc c 4.7k\nRE e 0 1k\nQ1 c b e QN\n.model QN NPN(IS=6.7f BF=300 VAF=74)\n"));
    auto op = c.operatingPoint();
    CHECK (op.ok);
    const double vb = c.evalProbe ("V(b)", op.x), ve = c.evalProbe ("V(e)", op.x), vc = c.evalProbe ("V(c)", op.x);
    mtest::report ("Vb", vb, "V"); mtest::report ("Ve", ve, "V"); mtest::report ("Vc", vc, "V");
    // hand analysis: Vth = 2.63 V, Rth = 8.25k, Ie ~ (2.63-0.65)/(1k + 8.25k/300) ~ 1.93 mA
    CHECK_NEAR (ve, 1.93, 0.08);
    CHECK_NEAR (vc, 15.0 - 4.7e3 * 1.92e-3, 0.4);
}

MTEST (Lab_Triode_GainStage)
{
    Circuit c;
    CHECK (load (c, "* 12AX7 common cathode\nVB bplus 0 DC 250\nVIN in 0 DC 0 AC 1\nCIN in g 100n\nRG g 0 1Meg\nRP bplus p 100k\nRK k 0 1.5k\nCK k 0 22u\nXV1 p g k 12AX7\n"));
    auto op = c.operatingPoint();
    CHECK (op.ok);
    const double vp = c.evalProbe ("V(p)", op.x), vk = c.evalProbe ("V(k)", op.x);
    mtest::report ("plate", vp, "V"); mtest::report ("cathode", vk, "V");
    CHECK (vp > 120.0 && vp < 200.0);
    CHECK (vk > 0.8 && vk < 2.5);
    auto ac = c.ac (10, 1000.0, 1000.0 * 1.0001, { "V(p)" });
    CHECK (ac.ok);
    const double gain = std::abs (ac.data[0][0]);
    mtest::report ("mid-band gain (bypassed cathode)", gain, "V/V");
    CHECK (gain > 45.0 && gain < 75.0);
}

MTEST (Lab_OpAmp_NonInverting)
{
    Circuit c;
    CHECK (load (c, "* opamp x11\nVP vcc 0 DC 15\nVN vee 0 DC -15\nVIN in 0 DC 0 AC 1\nRF out fb 10k\nRG fb 0 1k\nXU1 in fb out vcc vee OPAMP_MODERN\nRL out 0 10k\n"));
    auto ac = c.ac (20, 100.0, 1e6, { "V(out)" });
    CHECK (ac.ok);
    const double g1k = std::abs (ac.data[0][static_cast<size_t> (20)]); // 1 kHz
    mtest::report ("closed loop gain @1k", g1k, "V/V");
    CHECK_NEAR (g1k, 11.0, 0.05);
    // bandwidth ~ GBW/11 = 727 kHz
    double f3 = 0.0;
    for (size_t i = 0; i < ac.freq.size(); ++i)
        if (std::abs (ac.data[0][i]) < 11.0 / std::sqrt (2.0)) { f3 = ac.freq[i]; break; }
    mtest::report ("-3 dB bandwidth", f3, "Hz");
    CHECK (f3 > 400e3 && f3 < 1.2e6);
}

MTEST (Lab_OpAmp_SlewRate)
{
    Circuit c;
    CHECK (load (c, "* slew\nVP vcc 0 DC 15\nVN vee 0 DC -15\nVIN in 0 PULSE(-1 1 10u 1n 1n 50u 100u)\nXU1 in out out vcc vee OPAMP_VINTAGE\nRL out 0 10k\n"));
    auto r = c.transient (0.1e-6, 30e-6, 0.0, { "V(out)" });
    CHECK (r.ok);
    // measure dv/dt between -0.5 and +0.5 V
    double t1 = 0, t2 = 0;
    for (size_t i = 1; i < r.time.size(); ++i)
    {
        if (t1 == 0 && r.data[0][i] > -0.5) t1 = r.time[i];
        if (t2 == 0 && r.data[0][i] > 0.5) t2 = r.time[i];
    }
    const double sr = 1.0 / std::max (t2 - t1, 1e-12);
    mtest::report ("measured slew rate", sr / 1e6, "V/us");
    CHECK_NEAR (sr / 1e6, 0.5, 0.08);
}

MTEST (Lab_OpAmp_RailSag)
{
    Circuit c;
    // supply through 100 ohm: heavy load must pull the rail down
    CHECK (load (c, "* sag\nVP src 0 DC 15\nRS src vcc 100\nCS vcc 0 100u\nVN vee 0 DC -15\nVIN in 0 DC 1\nXU1 in out out vcc vee OPAMP_DISCRETE\nRL out 0 50\n"));
    auto op = c.operatingPoint();
    CHECK (op.ok);
    const double vcc = c.evalProbe ("V(vcc)", op.x);
    mtest::report ("rail under 20 mA load", vcc, "V");
    CHECK (vcc < 13.2 && vcc > 12.0);
}

MTEST (Lab_JFET_Bias)
{
    Circuit c;
    CHECK (load (c, "* jfet\nVDD vdd 0 DC 12\nRD vdd d 2.2k\nRS s 0 1k\nRGG g 0 1Meg\nJ1 d g s JN\n.model JN NJF(VTO=-2 BETA=1m LAMBDA=0.01)\n"));
    auto op = c.operatingPoint();
    CHECK (op.ok);
    const double vs = c.evalProbe ("V(s)", op.x);
    mtest::report ("source (self-bias)", vs, "V");
    // Id = beta (Vgs-Vto)^2 (1 + lambda Vds), Vgs = -Id*Rs -> Id ~ 1.02 mA
    CHECK_NEAR (vs, 1.02, 0.04);
}

MTEST (Lab_SpiceRoundTrip)
{
    Circuit c;
    CHECK (load (c, "* roundtrip\nR1 a b 4.7k TOL=1%\nC1 b 0 10u ESR=0.2 DA=0.02\nV1 a 0 DC 1\n.op\n"));
    c.finalize();
    const std::string out = c.toSpice();
    Circuit c2;
    CHECK (load (c2, out.c_str()));
    CHECK (c2.devices().size() == c.devices().size());
}

MTEST (Lab_MonteCarlo_Deterministic)
{
    Circuit a, b;
    const char* net = "* mc\nV1 in 0 DC 1\nR1 in out 10k TOL=5%\nR2 out 0 10k TOL=5%\n";
    CHECK (load (a, net)); CHECK (load (b, net));
    a.applyTolerances (42); b.applyTolerances (42);
    auto ra = a.operatingPoint(), rb = b.operatingPoint();
    const double va = a.evalProbe ("V(out)", ra.x), vb = b.evalProbe ("V(out)", rb.x);
    mtest::report ("divider with 5% parts (seed 42)", va, "V");
    CHECK (va == vb);
    CHECK (std::abs (va - 0.5) < 0.05);
}

MTEST (Lab_MOSFET_CommonSource)
{
    Circuit c;
    // NMOS, Vgs = 3 V, Vt = 1 V, beta = KP/2 * W/L = 1 mA/V^2 -> Id = 4 mA (saturation), Vd = 12 - 4m*1k = 8 V
    CHECK (load (c, "* nmos\nVDD vdd 0 DC 12\nVG g 0 DC 3\nRD vdd d 1k\nM1 d g 0 0 NM W=100u L=1u\n.model NM NMOS(VTO=1 KP=20u LAMBDA=0)\n"));
    auto op = c.operatingPoint();
    CHECK (op.ok);
    const double vd = c.evalProbe ("V(d)", op.x);
    mtest::report ("NMOS drain", vd, "V");
    CHECK_NEAR (vd, 8.0, 0.1);
}

MTEST (Lab_Pentode_EF86_Stage)
{
    Circuit c;
    CHECK (load (c, "* EF86\nVB bplus 0 DC 250\nVIN in 0 DC 0 AC 1\nCIN in g 100n\nRG g 0 1Meg\nRP bplus p 100k\nRG2 bplus s 390k\nCG2 s 0 100n\nRK k 0 2.2k\nCK k 0 47u\nXV1 p s g k EF86\n"));
    auto op = c.operatingPoint();
    CHECK (op.ok);
    const double vp = c.evalProbe ("V(p)", op.x), vs = c.evalProbe ("V(s)", op.x), vk = c.evalProbe ("V(k)", op.x);
    mtest::report ("EF86 plate", vp, "V"); mtest::report ("EF86 screen", vs, "V"); mtest::report ("EF86 cathode", vk, "V");
    CHECK (vp > 60.0 && vp < 220.0);
    CHECK (vs > 50.0 && vs < 200.0);
    auto ac = c.ac (10, 1000.0, 1000.0 * 1.0001, { "V(p)" });
    const double gain = std::abs (ac.data[0][0]);
    mtest::report ("EF86 mid-band gain", gain, "V/V");
    CHECK (gain > 60.0 && gain < 300.0);
}
