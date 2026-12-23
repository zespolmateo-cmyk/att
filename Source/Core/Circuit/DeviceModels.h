// Mateo Engineering Studio Pro - physical device models
// One set of equations, used by BOTH the laboratory MNA solver and the real-time audio stages,
// so what you measure in the Circuit Lab is the same physics you hear in the plugin.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../Common/MathUtil.h"
#include <string>

namespace mateo::models
{

//==============================================================================
// Diode (Shockley) with emission coefficient
struct DiodeEval { double i = 0.0, g = 0.0; };

inline DiodeEval evalDiode (double is, double n, double vt, double v) noexcept
{
    const double nvt = n * vt;
    const double x = v / nvt;
    const double e = limexp (x);
    DiodeEval r;
    r.i = is * (e - 1.0);
    r.g = is * limexpDeriv (x) / nvt;
    return r;
}

//==============================================================================
// Triode - Norman Koren model, plus smooth grid-current diode.
struct TriodeParams
{
    std::string name = "12AX7";
    double mu = 100.0, ex = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0;
    double rgi = 1500.0;    // grid conduction resistance [ohm]
    double vg0 = 0.0;       // grid conduction onset [V]
    double nvg = 0.04;      // grid knee softness [V]
    double cgk = 1.6e-12, cgp = 1.7e-12, cpk = 0.46e-12;
};

inline TriodeParams triode12AX7() { return {}; }

inline TriodeParams triode12AU7()
{
    TriodeParams p;
    p.name = "12AU7"; p.mu = 21.5; p.ex = 1.3; p.kg1 = 1180.0; p.kp = 84.0; p.kvb = 300.0;
    p.cgk = 1.6e-12; p.cgp = 1.5e-12; p.cpk = 0.5e-12;
    return p;
}

inline TriodeParams triode12AT7()
{
    TriodeParams p;
    p.name = "12AT7"; p.mu = 60.0; p.ex = 1.35; p.kg1 = 460.0; p.kp = 300.0; p.kvb = 300.0;
    p.cgk = 2.2e-12; p.cgp = 1.5e-12; p.cpk = 0.5e-12;
    return p;
}

struct TriodeEval
{
    double ip = 0.0, dIpdVpk = 0.0, dIpdVgk = 0.0;
    double ig = 0.0, dIgdVgk = 0.0;
};

// emission: 1.0 = new tube, < 1.0 = worn cathode (aging)
inline TriodeEval evalTriode (const TriodeParams& p, double vpk, double vgk, double emission = 1.0) noexcept
{
    TriodeEval r;
    if (vpk > 1e-6)
    {
        const double s   = std::sqrt (p.kvb + vpk * vpk);
        const double u   = p.kp * (1.0 / p.mu + vgk / s);
        double sp = 0.0, sg = 0.0;
        softplusSigmoid (u, sp, sg);
        const double e1  = vpk / p.kp * sp;

        if (e1 > 1e-12)
        {
            const double scale = 2.0 * emission / p.kg1;
            const double pw    = std::exp (p.ex * std::log (e1));
            r.ip = scale * pw;
            const double dIpdE1 = scale * p.ex * pw / e1;
            const double dE1dVgk = vpk * sg / s;
            const double dE1dVpk = sp / p.kp - vpk * vpk * vgk * sg / (s * s * s);
            r.dIpdVgk = dIpdE1 * dE1dVgk;
            r.dIpdVpk = dIpdE1 * dE1dVpk;
        }
    }

    // grid current: smooth diode with series resistance
    const double x = (vgk - p.vg0) / p.nvg;
    if (x < -30.0)
    {
        r.ig = 0.0;
        r.dIgdVgk = 0.0;
        return r;
    }
    double sp = 0.0, sg = 0.0;
    softplusSigmoid (x, sp, sg);
    r.ig = p.nvg / p.rgi * sp;
    r.dIgdVgk = sg / p.rgi;
    return r;
}

//==============================================================================
// Pentode - Koren pentode model (plate + screen current) with the triode grid-current diode.
struct PentodeParams
{
    std::string name = "EF86";
    double mu = 38.0, ex = 1.35, kg1 = 2040.0, kg2 = 3370.0, kp = 200.0, kvb = 30.0;
    double rgi = 1500.0, vg0 = 0.0, nvg = 0.04;
    double cg1k = 3.8e-12, cpk = 5.5e-12, cg1p = 0.05e-12;
};

inline PentodeParams pentodeEF86() { return {}; }

struct PentodeEval
{
    double ip = 0.0, dIpdVg1k = 0.0, dIpdVg2k = 0.0, dIpdVpk = 0.0;
    double ig2 = 0.0, dIg2dVg1k = 0.0, dIg2dVg2k = 0.0;
    double ig1 = 0.0, dIg1dVg1k = 0.0;
};

inline PentodeEval evalPentode (const PentodeParams& p, double vpk, double vg2k, double vg1k, double emission = 1.0) noexcept
{
    PentodeEval r;
    if (vg2k > 1e-3)
    {
        const double s = vg2k;
        const double u = p.kp * (1.0 / p.mu + vg1k / s);
        double sp = 0.0, sg = 0.0;
        softplusSigmoid (u, sp, sg);
        const double e1 = s / p.kp * sp;
        if (e1 > 1e-12)
        {
            const double vp = std::max (vpk, 0.0);
            const double a = std::atan (vp / p.kvb);
            const double da = vpk > 0.0 ? (1.0 / p.kvb) / (1.0 + (vp / p.kvb) * (vp / p.kvb)) : 0.0;
            const double scale = 2.0 * emission / p.kg1;
            const double pw = std::exp (p.ex * std::log (e1));
            r.ip = scale * pw * a;
            const double dIpdE1 = scale * p.ex * pw / e1 * a;
            r.dIpdVg1k = dIpdE1 * sg;
            r.dIpdVg2k = dIpdE1 * (sp / p.kp - sg * vg1k / s);
            r.dIpdVpk = scale * pw * da;
        }
        // screen current, smoothed at cut-off
        const double nv = 0.1;
        const double w = vg2k / p.mu + vg1k;
        double spw = 0.0, sgw = 0.0;
        softplusSigmoid (w / nv, spw, sgw);
        const double weff = nv * spw;
        if (weff > 1e-12)
        {
            const double pw2 = std::exp (p.ex * std::log (weff));
            r.ig2 = emission * pw2 / p.kg2;
            const double d = emission * p.ex * pw2 / weff / p.kg2 * sgw;
            r.dIg2dVg1k = d;
            r.dIg2dVg2k = d / p.mu;
        }
    }
    const double x = (vg1k - p.vg0) / p.nvg;
    if (x > -30.0)
    {
        double sp = 0.0, sg = 0.0;
        softplusSigmoid (x, sp, sg);
        r.ig1 = p.nvg / p.rgi * sp;
        r.dIg1dVg1k = sg / p.rgi;
    }
    return r;
}

//==============================================================================
// Bipolar transistor - Ebers-Moll transport model with Early effect and temperature.
struct BjtParams
{
    std::string name = "NPN_GENERIC";
    bool pnp = false;
    double is = 1e-14, bf = 200.0, br = 2.0, nf = 1.0, nr = 1.0, vaf = 100.0;
    double cje = 12e-12, cjc = 4e-12, vje = 0.75, mje = 0.33, vjc = 0.75, mjc = 0.33;
    double eg = 1.11, xti = 3.0;
};

inline BjtParams bjtSmallSignalNPN()
{
    BjtParams p; p.name = "NPN_SMALL"; p.is = 6.7e-15; p.bf = 300.0; p.vaf = 74.0; p.cje = 22e-12; p.cjc = 7e-12;
    return p;
}

inline BjtParams bjtVintageGermaniumLikeNPN()
{
    // Low-beta, higher leakage, softer knee: "vintage" character (silicon model with tuned constants)
    BjtParams p; p.name = "NPN_VINTAGE"; p.is = 5e-12; p.bf = 80.0; p.br = 5.0; p.nf = 1.15; p.vaf = 40.0; p.cje = 40e-12; p.cjc = 15e-12;
    return p;
}

inline double bjtIsAtTemp (const BjtParams& p, double kelvin) noexcept
{
    const double ratio = kelvin / constants::tNominal;
    const double vt = thermalVoltage (kelvin);
    return p.is * std::pow (ratio, p.xti) * std::exp ((ratio - 1.0) * p.eg / vt);
}

struct BjtEval
{
    double ic = 0.0, ib = 0.0;
    double dIcdVbe = 0.0, dIcdVbc = 0.0, dIbdVbe = 0.0, dIbdVbc = 0.0;
};

// vbe, vbc in model (NPN) polarity; currents are into the collector and base terminals.
inline BjtEval evalBjt (const BjtParams& p, double vbe, double vbc, double kelvin, double isOverride = -1.0) noexcept
{
    const double vt = thermalVoltage (kelvin);
    const double is = isOverride > 0.0 ? isOverride : bjtIsAtTemp (p, kelvin);

    const double xf = vbe / (p.nf * vt);
    const double xr = vbc / (p.nr * vt);
    const double iF = is * (limexp (xf) - 1.0);
    const double iR = is * (limexp (xr) - 1.0);
    const double gF = is * limexpDeriv (xf) / (p.nf * vt);
    const double gR = is * limexpDeriv (xr) / (p.nr * vt);

    double early = 1.0, dEarlydVbc = 0.0;
    if (p.vaf > 0.0)
    {
        early = 1.0 - vbc / p.vaf;
        dEarlydVbc = -1.0 / p.vaf;
        if (early < 0.1) { early = 0.1; dEarlydVbc = 0.0; }
    }

    const double ict = (iF - iR) * early;
    BjtEval r;
    r.ic = ict - iR / p.br;
    r.ib = iF / p.bf + iR / p.br;
    r.dIcdVbe = gF * early;
    r.dIcdVbc = -gR * early + (iF - iR) * dEarlydVbc - gR / p.br;
    r.dIbdVbe = gF / p.bf;
    r.dIbdVbc = gR / p.br;
    return r;
}

// Junction (depletion) capacitance - voltage dependent: physical source of amplitude-dependent phase
inline double junctionCap (double cj0, double v, double vj, double m) noexcept
{
    const double fc = 0.5;
    if (v < fc * vj)
        return cj0 / std::pow (1.0 - v / vj, m);
    // linear extension above fc*vj (SPICE)
    const double f1 = std::pow (1.0 - fc, -(1.0 + m));
    return cj0 * f1 * (1.0 - fc * (1.0 + m) + m * v / vj);
}

//==============================================================================
// JFET - Shichman-Hodges with smoothed cutoff, symmetric in drain/source.
struct JfetParams
{
    std::string name = "NJF_GENERIC";
    bool pchannel = false;
    double vto = -2.0, beta = 1.0e-3, lambda = 0.01, is = 1e-14;
    double cgs = 3e-12, cgd = 1.5e-12;
};

struct JfetEval { double id = 0.0, dIddVgs = 0.0, dIddVds = 0.0; };

inline JfetEval evalJfetForward (const JfetParams& p, double vgs, double vds) noexcept
{
    // vds >= 0 assumed; smooth overdrive with softplus (subthreshold tail)
    const double nv = 0.03;
    const double ov = nv * softplus ((vgs - p.vto) / nv);
    const double dov = sigmoid ((vgs - p.vto) / nv);
    const double clm = 1.0 + p.lambda * vds;

    JfetEval r;
    if (vds < ov)
    {
        const double core = vds * (2.0 * ov - vds);
        r.id = p.beta * core * clm;
        r.dIddVgs = p.beta * 2.0 * vds * dov * clm;
        r.dIddVds = p.beta * ((2.0 * ov - 2.0 * vds) * clm + core * p.lambda);
    }
    else
    {
        r.id = p.beta * ov * ov * clm;
        r.dIddVgs = p.beta * 2.0 * ov * dov * clm;
        r.dIddVds = p.beta * ov * ov * p.lambda;
    }
    return r;
}

inline JfetEval evalJfet (const JfetParams& p, double vgs, double vds) noexcept
{
    if (vds >= 0.0)
        return evalJfetForward (p, vgs, vds);

    // reverse mode: swap drain and source
    const double vgd = vgs - vds;
    const JfetEval f = evalJfetForward (p, vgd, -vds);
    JfetEval r;
    r.id = -f.id;
    r.dIddVgs = -f.dIddVgs;
    r.dIddVds = f.dIddVgs + f.dIddVds;
    return r;
}

//==============================================================================
// Op-amp macromodel constants (shared by lab and real-time models)
struct OpAmpParams
{
    std::string name = "OPAMP_GENERIC";
    double aolDb = 100.0;     // open loop gain
    double gbw = 3.0e6;       // gain-bandwidth [Hz]
    double slewRate = 13.0e6; // [V/s]
    double rout = 50.0;       // output resistance [ohm]
    double headroom = 1.5;    // output swing = rail - headroom
    double ioutMax = 0.035;   // output current limit [A]
    double noiseNv = 8.0;     // input voltage noise [nV/sqrt(Hz)]
};

inline OpAmpParams opAmpVintage741()
{
    OpAmpParams p; p.name = "OPAMP_VINTAGE"; p.aolDb = 106.0; p.gbw = 1.0e6; p.slewRate = 0.5e6; p.rout = 75.0;
    p.headroom = 2.0; p.ioutMax = 0.02; p.noiseNv = 20.0; return p;
}
inline OpAmpParams opAmpConsole()
{
    OpAmpParams p; p.name = "OPAMP_CONSOLE"; p.aolDb = 100.0; p.gbw = 10.0e6; p.slewRate = 9.0e6; p.rout = 40.0;
    p.headroom = 1.4; p.ioutMax = 0.038; p.noiseNv = 5.0; return p;
}
inline OpAmpParams opAmpModernLowNoise()
{
    OpAmpParams p; p.name = "OPAMP_MODERN"; p.aolDb = 120.0; p.gbw = 8.0e6; p.slewRate = 20.0e6; p.rout = 30.0;
    p.headroom = 1.0; p.ioutMax = 0.04; p.noiseNv = 4.5; return p;
}
inline OpAmpParams opAmpDiscreteClassA()
{
    // discrete op-amp in the spirit of classic American console amplifier cards
    OpAmpParams p; p.name = "OPAMP_DISCRETE"; p.aolDb = 90.0; p.gbw = 4.0e6; p.slewRate = 6.0e6; p.rout = 8.0;
    p.headroom = 1.2; p.ioutMax = 0.12; p.noiseNv = 3.5; return p;
}

//==============================================================================
// Jiles-Atherton magnetic hysteresis (Transformer Memory Engine)
struct JAParams
{
    std::string name = "SILICON_STEEL";
    double ms = 1.35e6;    // saturation magnetisation [A/m]
    double a = 40.0;       // anhysteretic shape [A/m]
    double k = 30.0;       // pinning (coercivity) [A/m]
    double c = 0.2;        // reversibility
    double alpha = 6.0e-5; // inter-domain coupling
};

inline JAParams coreSiliconSteel() { return {}; }

inline JAParams coreNickel()
{
    JAParams p; p.name = "NICKEL_80"; p.ms = 6.4e5; p.a = 8.0; p.k = 6.0; p.c = 0.4; p.alpha = 1.5e-5;
    return p;
}

inline JAParams coreVintageSteel()
{
    JAParams p; p.name = "VINTAGE_STEEL"; p.ms = 1.2e6; p.a = 80.0; p.k = 120.0; p.c = 0.1; p.alpha = 1.0e-4;
    return p;
}

// Langevin function and derivative sharing one exp()
inline void langevinPair (double x, double& l, double& dl) noexcept
{
    const double ax = std::abs (x);
    if (ax < 1e-3)
    {
        l = x / 3.0 - x * x * x / 45.0;
        dl = 1.0 / 3.0 - x * x / 15.0;
        return;
    }
    const double ix = 1.0 / x;
    if (ax > 18.0)
    {
        l = (x > 0.0 ? 1.0 : -1.0) - ix;
        dl = ix * ix;
        return;
    }
    const double e = std::exp (-2.0 * ax);           // in (0, 1)
    const double cothAbs = (1.0 + e) / (1.0 - e);
    l = (x > 0.0 ? cothAbs : -cothAbs) - ix;
    const double sinh2inv = 4.0 * e / ((1.0 - e) * (1.0 - e)); // 1/sinh^2
    dl = ix * ix - sinh2inv;
}

class JilesAtherton
{
public:
    void setParams (const JAParams& p) noexcept { prm = p; }
    const JAParams& params() const noexcept { return prm; }

    // dM/dH with direction of travel (Venkataraman non-physical slope fix)
    double slope (double h, double m, double dir) const noexcept
    {
        const double q   = (h + prm.alpha * m) / prm.a;
        double lq = 0.0, dl = 0.0;
        langevinPair (q, lq, dl);
        const double man = prm.ms * lq;
        const double diff = man - m;

        double irr = 0.0;
        if (diff * dir > 0.0)
        {
            double den = (1.0 - prm.c) * dir * prm.k - prm.alpha * diff;
            if (std::abs (den) < 1e-9) den = (den < 0.0 ? -1e-9 : 1e-9);
            irr = (1.0 - prm.c) * diff / den;
            if (irr < 0.0) irr = 0.0;
        }

        const double rev = prm.c * prm.ms / prm.a * dl;
        double den2 = 1.0 - prm.c * prm.alpha * prm.ms / prm.a * dl;
        if (den2 < 1e-6) den2 = 1e-6;
        return (irr + rev) / den2;
    }

    // Integrate M from (h0, m0) to h1. Returns M(h1); dMdH receives slope at the end point.
    double integrate (double h0, double m0, double h1, double& dMdH, double hint = -1.0) const noexcept
    {
        const double dh = h1 - h0;
        const double dir = dh >= 0.0 ? 1.0 : -1.0;
        int n = static_cast<int> (std::ceil (std::abs (dh) / (0.5 * prm.a)));
        n = std::clamp (n, 1, 32);
        const double step = dh / n;
        double h = h0, m = m0, k2 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            // midpoint rule; the predictor slope is the hint (previous sample) when the step is small
            const double k1 = (i == 0 && hint >= 0.0 && n == 1) ? hint : slope (h, m, dir);
            const double mMid = m + 0.5 * step * k1;
            k2 = slope (h + 0.5 * step, mMid, dir);
            m += step * k2;
            h += step;
        }
        // keep inside physical bounds
        m = clampd (m, -prm.ms, prm.ms);
        dMdH = std::max (k2, 0.0);
        return m;
    }

private:
    JAParams prm;
};

} // namespace mateo::models
