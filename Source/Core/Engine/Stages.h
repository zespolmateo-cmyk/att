// Mateo Engineering Studio Pro - real-time circuit stages
// Each stage is a small physical circuit solved every (oversampled) sample with Newton-Raphson.
// Device equations come from DeviceModels.h (shared with the lab solver).
// Parasitic capacitors use backward Euler (L-stable, no Nyquist ringing on stiff nodes);
// coupling/bypass capacitors use the trapezoidal rule (accurate in the audio band).
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly
#include <cstdint>   // GCC 15: no longer included indirectly

#include "../Circuit/DeviceModels.h"
#include "../Circuit/LinearAlgebra.h"
#include "../DSP/Filters.h"
#include "Environment.h"

#include <memory>
#include <string>

namespace mateo::engine
{

//==============================================================================
// Etap 2: equaliser / compressor controls (plain data, compared field by field)
struct PassiveEqControls
{
    int lowFreq = 2;        // 20 / 30 / 60 / 100 Hz
    double lowBoost = 0.0;  // 0..10
    double lowAtten = 0.0;  // 0..10
    int highFreq = 4;       // 3 / 4 / 5 / 8 / 10 / 12 / 16 kHz
    double bandwidth = 5.0; // 0 sharp .. 10 broad
    double highBoost = 0.0; // 0..10
    int attenFreq = 1;      // 5 / 10 / 20 kHz
    double highAtten = 0.0; // 0..10

    bool operator== (const PassiveEqControls& o) const noexcept
    {
        return lowFreq == o.lowFreq && lowBoost == o.lowBoost && lowAtten == o.lowAtten && highFreq == o.highFreq
            && bandwidth == o.bandwidth && highBoost == o.highBoost && attenFreq == o.attenFreq && highAtten == o.highAtten;
    }
};

struct ConsoleEqControls
{
    double hpf = 0.0;       // Hz, <= 12 = off
    double lowFreq = 100.0, lowGain = 0.0;
    double lmfFreq = 600.0, lmfGain = 0.0, lmfQ = 1.0;
    double hmfFreq = 3000.0, hmfGain = 0.0, hmfQ = 1.0;
    double highFreq = 8000.0, highGain = 0.0;

    bool operator== (const ConsoleEqControls& o) const noexcept
    {
        return hpf == o.hpf && lowFreq == o.lowFreq && lowGain == o.lowGain && lmfFreq == o.lmfFreq && lmfGain == o.lmfGain && lmfQ == o.lmfQ
            && hmfFreq == o.hmfFreq && hmfGain == o.hmfGain && hmfQ == o.hmfQ && highFreq == o.highFreq && highGain == o.highGain;
    }
};

struct CompControls
{
    double threshold = -18.0;  // dBFS
    double ratio = 4.0;        // FET: > 20 = "all buttons"
    double attackMs = 10.0;
    double releaseMs = 300.0;  // >= 2500 = auto / program dependent
    double makeupDb = 0.0;
    double scHpf = 60.0;       // sidechain high-pass [Hz]
    double mix = 1.0;          // parallel compression
    bool link = true;
    double voltsFS = 8.72;     // calibration: volts of a full-scale peak

    bool operator== (const CompControls& o) const noexcept
    {
        return threshold == o.threshold && ratio == o.ratio && attackMs == o.attackMs && releaseMs == o.releaseMs && makeupDb == o.makeupDb
            && scHpf == o.scHpf && mix == o.mix && link == o.link && voltsFS == o.voltsFS;
    }
};

//==============================================================================
// Controls derived from the macro knobs (updated at block rate)
struct StageControls
{
    double load = 0.3, phase = 0.4, harmonics = 0.5, transformer = 0.4, dynamics = 0.5;
    double aging = 0.0, randomization = 0.5, mismatch = 0.3;
    std::uint64_t seed = 1;
    int channel = 0;
    int maxIterations = 6;
    double drift = 0.0;   // slow drift value (-1..1), already scaled by DRIFT
    PassiveEqControls peq;
    ConsoleEqControls ceq;
    CompControls comp;
    // Analog Matrix (Etap 3): real impedances of the neighbouring devices [ohm]; 0 = stand-alone default
    double zLoad = 0.0;     // what this stage drives (input impedance of the next device)
    double zSource = 0.0;   // what drives this stage (output impedance of the previous device)
};

// Per-sample environment for a stage
struct StageEnv
{
    double rail = 1.0;      // supply rail factor (sag + ripple)
    double tempK = 300.15;  // junction / component temperature
    double noiseA = 0.0;    // shaped thermal + flicker noise [V], input referred
    double noiseB = 0.0;    // white noise scaled by sqrt(bandwidth) for current-dependent shot noise
};

enum class StageType
{
    None = 0,
    InputLine,          // line input impedance network
    TransformerNickel,
    TransformerSteel,
    TransformerVintage,
    Tube12AX7,
    Tube12AU7,
    BjtClassA,
    BjtModern,
    OpAmpConsole,
    OpAmpDiscrete,
    OpAmpModern,
    OpAmpVintage,
    OutputLine,
    // Etap 2
    PentodeEF86,
    EqPassive,
    EqConsole,
    CompVca,
    CompOpto,
    CompFet,
    CompVariMu,
    // Etap 3
    CustomNetlist,      // a CIRCUIT LAB netlist translated to a real-time device (Analog Matrix only)
    Count
};

inline bool isCompressorType (StageType t) noexcept
{
    return t == StageType::CompVca || t == StageType::CompOpto || t == StageType::CompFet || t == StageType::CompVariMu;
}
inline bool isEqType (StageType t) noexcept { return t == StageType::EqPassive || t == StageType::EqConsole; }

inline const char* stageTypeName (StageType t)
{
    switch (t)
    {
        case StageType::None:               return "None";
        case StageType::InputLine:          return "Line Input";
        case StageType::TransformerNickel:  return "Transformer Nickel";
        case StageType::TransformerSteel:   return "Transformer Steel";
        case StageType::TransformerVintage: return "Transformer Vintage";
        case StageType::Tube12AX7:          return "Tube 12AX7";
        case StageType::Tube12AU7:          return "Tube 12AU7";
        case StageType::BjtClassA:          return "Class-A Transistor";
        case StageType::BjtModern:          return "Discrete Transistor";
        case StageType::OpAmpConsole:       return "Console Op-Amp";
        case StageType::OpAmpDiscrete:      return "Discrete Op-Amp";
        case StageType::OpAmpModern:        return "Modern Op-Amp";
        case StageType::OpAmpVintage:       return "Vintage Op-Amp";
        case StageType::OutputLine:         return "Line Output";
        case StageType::PentodeEF86:        return "Pentode EF86";
        case StageType::EqPassive:          return "Passive LC EQ";
        case StageType::EqConsole:          return "Console EQ";
        case StageType::CompVca:            return "VCA Compressor";
        case StageType::CompOpto:           return "Opto Compressor";
        case StageType::CompFet:            return "FET Compressor";
        case StageType::CompVariMu:         return "Vari-Mu Compressor";
        case StageType::CustomNetlist:      return "Custom Netlist";
        case StageType::Count:              break;
    }
    return "?";
}

// Polish display names (UTF-8) used by reports and the user interface
inline const char* stageTypeNamePl (StageType t)
{
    switch (t)
    {
        case StageType::None:               return "Brak";
        case StageType::InputLine:          return "Wejście liniowe";
        case StageType::TransformerNickel:  return "Transformator niklowy";
        case StageType::TransformerSteel:   return "Transformator stalowy";
        case StageType::TransformerVintage: return "Transformator vintage";
        case StageType::Tube12AX7:          return "Lampa 12AX7";
        case StageType::Tube12AU7:          return "Lampa 12AU7";
        case StageType::BjtClassA:          return "Tranzystor klasy A";
        case StageType::BjtModern:          return "Tranzystor dyskretny";
        case StageType::OpAmpConsole:       return "Op-amp konsolowy";
        case StageType::OpAmpDiscrete:      return "Op-amp dyskretny";
        case StageType::OpAmpModern:        return "Op-amp nowoczesny";
        case StageType::OpAmpVintage:       return "Op-amp vintage";
        case StageType::OutputLine:         return "Wyjście liniowe";
        case StageType::PentodeEF86:        return "Pentoda EF86";
        case StageType::EqPassive:          return "Korektor pasywny LC";
        case StageType::EqConsole:          return "Korektor konsolowy";
        case StageType::CompVca:            return "Kompresor VCA";
        case StageType::CompOpto:           return "Kompresor optyczny";
        case StageType::CompFet:            return "Kompresor FET";
        case StageType::CompVariMu:         return "Kompresor Vari-Mu";
        case StageType::CustomNetlist:      return "Układ z Circuit Lab";
        case StageType::Count:              break;
    }
    return "?";
}

// which winding of the power network feeds a stage
enum class RailType { None = 0, TubeHT, ClassA, OpAmp, Count };

struct NoiseSpec
{
    double whiteDensity = 5e-9; // V/sqrt(Hz), input referred
    double flickerCorner = 100.0; // Hz
    double shotDensity = 0.0;   // V/sqrt(Hz) at quiescent current, scales with sqrt(I/Iq)
};

//==============================================================================
class Stage
{
public:
    virtual ~Stage() = default;
    virtual void prepare (double fsOs) = 0;
    virtual void configure (const StageControls& c) = 0;
    virtual void reset() = 0;
    virtual double process (double v, const StageEnv& env) noexcept = 0;
    virtual double supplyPower() const noexcept { return 0.0; }   // [W]
    virtual double dissipation() const noexcept { return 0.0; }   // [W] in the active device
    virtual double quiescentPower() const noexcept { return 0.0; } // [W] at the operating point
    virtual NoiseSpec noise() const noexcept { return {}; }
    virtual bool usesThermal() const noexcept { return false; }
    virtual double thermalResistance() const noexcept { return 150.0; }
    virtual std::string operatingPoint() const { return {}; }
    virtual RailType rail() const noexcept { return RailType::None; }
    // port impedances [ohm] used by the Analog Matrix to load / drive the neighbouring devices
    virtual double inputImpedance (double /*zLoad*/) const noexcept { return 10e3; }
    virtual double outputImpedance (double /*zSource*/) const noexcept { return 100.0; }
    // stereo stages (compressors with linked detectors) process both channels at once
    virtual bool isStereo() const noexcept { return false; }
    virtual void processStereo (double* /*l*/, double* /*r*/, int /*n*/, const double* /*rail*/) noexcept {}

    double activity = 0.0;   // 0..1 nonlinearity indicator for the LEDs
    double lastNewtonIterations = 0.0;

protected:
    double fs = 96000.0, T = 1.0 / 96000.0;
    void setRate (double f) { fs = f; T = 1.0 / f; }
    void trackActivity (double instant) noexcept
    {
        activity += (clampd (instant, 0.0, 1.0) - activity) * activityCoeff;
    }
    double activityCoeff = 0.001;
};

// series R + C branch, trapezoidal companion
struct SeriesRC
{
    // theta method: 0.5 = trapezoidal (default), 1.0 = backward Euler (L-stable: no numerical ringing
    // when a hard-switching device drives the capacitor)
    double R = 1000.0, C = 1e-6, vC = 0.0, iPrev = 0.0, G = 1e-3, h = 0.0, k = 0.0, kExp = 0.0, theta = 0.5;
    void update (double T) noexcept { k = theta * T / C; kExp = (1.0 - theta) * T / C; G = 1.0 / (R + k); }
    void begin() noexcept { h = vC + kExp * iPrev; }
    double current (double vAcross) const noexcept { return G * (vAcross - h); }
    void commit (double i) noexcept { vC += k * i + kExp * iPrev; iPrev = flushDenormal (i); }
};

// shunt capacitor, backward Euler companion (for parasitics)
struct CapBE
{
    double C = 1e-12, v = 0.0, geq = 0.0, ih = 0.0;
    void update (double T) noexcept { geq = C / T; }
    void begin() noexcept { ih = geq * v; }
    double current (double vNew) const noexcept { return geq * vNew - ih; }
    void commit (double vNew) noexcept { v = vNew; }
};

//==============================================================================
// Common-cathode triode stage (12AX7 / 12AU7)
// input: series (Rgs + Cin) -> grid; Rleak to ground; Cgk, Cgp (Miller), grid current;
// cathode: Rk || (Rck + Ck); plate: Rp to B+ (rail with sag + ripple), Cout + Rload, Cload.
class TubeStage : public Stage
{
public:
    double inputImpedance (double) const noexcept override { return rleak; }
    double outputImpedance (double) const noexcept override
    {
        const double ri = tp.mu / std::max (opGm, 1e-5);          // internal plate resistance
        return rp * ri / (rp + ri);
    }

    explicit TubeStage (models::TriodeParams p) : tp (std::move (p)) {}

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.08 * fs));
        configure (StageControls());
        reset();
    }

    void configure (const StageControls& c) override
    {
        const bool au7 = tp.mu < 40.0;
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };

        const double phaseScale = logMap (c.phase, 0.35, 2.8);
        rgs = 33e3 * tol (au7 ? "tu.rgs" : "tx.rgs", 0.05) + c.zSource;   // grid stopper + source impedance
        inBranch.R = rgs;
        inBranch.C = 47e-9 / std::sqrt (phaseScale) * tol ("t.cin", 0.10);
        rleak = logMap (c.dynamics, 2.2e6, 220e3) * tol ("t.rleak", 0.05);
        const double bias = logMap (c.harmonics, 0.85, 1.6);
        rk = (au7 ? 1.0e3 : 1.5e3) * bias * tol ("t.rk", 0.05) * (1.0 + 0.04 * c.drift);
        rck = logMap (c.harmonics, 15e3, 10.0);
        const double tauK = logMap (c.dynamics, 1.5, 0.04);   // cathode bias time constant [s]
        kBranch.R = rck;
        kBranch.C = std::max (4.7e-6, tauK / rk) * tol ("t.ck", 0.20) * (1.0 - 0.3 * c.aging);
        rp = (au7 ? 47e3 : 100e3) * tol ("t.rp", 0.05) * (1.0 + 0.06 * c.aging);
        outBranch.R = c.zLoad > 0.0 ? c.zLoad : logMap (1.0 - c.load, 22e3, 1e6);
        outBranch.C = 100e-9 / std::sqrt (phaseScale) * tol ("t.cout", 0.10);
        cgk.C = tp.cgk * phaseScale;
        cgp.C = tp.cgp * phaseScale * tol ("t.cgp", 0.15);
        cload.C = 60e-12 * phaseScale;
        emission = (1.0 - 0.35 * c.aging) * tol ("t.emission", 0.12) * (1.0 + 0.01 * c.drift);
        vbNominal = au7 ? 200.0 : 250.0;
        inScale = au7 ? 0.22 : 0.09;
        maxIt = c.maxIterations;

        inBranch.update (T); kBranch.update (T); outBranch.update (T);
        cgk.update (T); cgp.update (T); cload.update (T);
        decouple.setCutoff (1.0 / (constants::twoPi * 22e3 * 22e-6), fs);

        solveOperatingPoint (vbNominal);
        computeNormalisation();
    }

    void reset() override
    {
        solveOperatingPoint (vbNominal);
        vg = 0.0; vk = opVk; vp = opVp;
        vgPrev = vg; vkPrev = vk; vpPrev = vp;
        inBranch.vC = 0.0; inBranch.iPrev = 0.0;
        kBranch.vC = opVk; kBranch.iPrev = 0.0;
        outBranch.vC = opVp; outBranch.iPrev = 0.0;
        cgk.v = vg - vk; cgp.v = vg - vp; cload.v = vp;
        decouple.reset (1.0);
        normSmoothed = norm;
        activity = 0.0;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        const double vin = v * inScale + env.noiseA;
        // local B+ decoupling network (22k / 22uF): ripple is filtered, sag arrives slowly ("bloom")
        const double vb = vbNominal * decouple.lowpass (env.rail);

        inBranch.begin(); kBranch.begin(); outBranch.begin();
        cgk.begin(); cgp.begin(); cload.begin();

        // linear extrapolation predictor: at oversampled rates Newton then needs 1-2 iterations
        double x[3] = { 2.0 * vg - vgPrev, 2.0 * vk - vkPrev, 2.0 * vp - vpPrev };
        vgPrev = vg; vkPrev = vk; vpPrev = vp;
        models::TriodeEval ev;
        int it = 0;
        int limit = maxIt;
        for (; it < limit; ++it)
        {
            if (it == maxIt - 1 && limit == maxIt) limit = maxIt + 24; // emergency iterations on hard transients
            const double vpk = x[2] - x[1], vgk = x[0] - x[1];
            ev = models::evalTriode (tp, vpk, vgk, emission);
            // shot noise in plate current (space-charge smoothed)
            const double ipN = ev.ip + shotCurrent (ev.ip, env.noiseB);

            const double iIn = inBranch.current (vin - x[0]);
            const double iK  = kBranch.current (x[1]);
            const double iO  = outBranch.current (x[2]);
            const double iGK = cgk.current (x[0] - x[1]);
            const double iGP = cgp.current (x[0] - x[2]);
            const double iCL = cload.current (x[2]);

            double r[3];
            r[0] = -iIn + x[0] / rleak + ev.ig + iGK + iGP;
            r[1] = -ipN - ev.ig + x[1] / rk + iK - iGK;
            r[2] = -(vb - x[2]) / rp + ipN + iO + iCL - iGP;

            const double a1 = ev.dIpdVpk, a2 = ev.dIpdVgk, gi = ev.dIgdVgk;
            double J[3][3] = {
                { inBranch.G + 1.0 / rleak + gi + cgk.geq + cgp.geq, -gi - cgk.geq,                                   -cgp.geq },
                { -a2 - gi - cgk.geq,                                 a1 + a2 + gi + 1.0 / rk + kBranch.G + cgk.geq,  -a1 },
                { a2 - cgp.geq,                                       -(a1 + a2),                                     1.0 / rp + a1 + outBranch.G + cload.geq + cgp.geq }
            };
            double d[3] = { -r[0], -r[1], -r[2] };
            if (! circuit::solveSmall<3> (J, d))
                break;
            d[0] = clampd (d[0], -2.0, 2.0);
            d[1] = clampd (d[1], -2.0, 2.0);
            d[2] = clampd (d[2], -40.0, 40.0);
            x[0] = clampd (x[0] + d[0], -600.0, 60.0);
            x[1] = clampd (x[1] + d[1], -5.0, 120.0);
            x[2] = clampd (x[2] + d[2], -20.0, 2.0 * vb + 50.0);
            if (std::abs (d[0]) + std::abs (d[1]) + 0.01 * std::abs (d[2]) < 2e-7)
            {
                ++it;
                break;
            }
        }
        lastNewtonIterations = it;

        if (! (std::isfinite (x[0]) && std::isfinite (x[1]) && std::isfinite (x[2])))
        {
            reset();
            return 0.0;
        }

        vg = x[0]; vk = x[1]; vp = x[2];
        const double iIn = inBranch.current (vin - vg);
        const double iK = kBranch.current (vk);
        const double iO = outBranch.current (vp);
        inBranch.commit (iIn); kBranch.commit (iK); outBranch.commit (iO);
        cgk.commit (vg - vk); cgp.commit (vg - vp); cload.commit (vp);

        ipLast = ev.ip;
        supplyI = (vb - vp) / rp;
        supplyV = vb;
        trackActivity (std::abs (ev.dIpdVgk - opGm) / std::max (opGm, 1e-9) + 4.0 * std::max (0.0, ev.ig * 1e4));

        normSmoothed += (norm - normSmoothed) * 0.0005;
        return iO * outBranch.R * normSmoothed;
    }

    double supplyPower() const noexcept override { return supplyI * supplyV; }
    double dissipation() const noexcept override { return (vp - vk) * ipLast; }
    double quiescentPower() const noexcept override { return vbNominal * (vbNominal - opVp) / rp; }
    RailType rail() const noexcept override { return RailType::TubeHT; }
    NoiseSpec noise() const noexcept override
    {
        NoiseSpec n;
        // grid stopper thermal noise + equivalent noise resistance 2.5/gm, flicker corner ~2 kHz
        const double req = rgs + 2.5 / std::max (opGm, 1e-5);
        n.whiteDensity = std::sqrt (4.0 * constants::kBoltzmann * 300.0 * req);
        n.flickerCorner = 2000.0;
        return n;
    }
    std::string operatingPoint() const override
    {
        return tp.name + ": Vp=" + std::to_string (opVp).substr (0, 6) + "V Vk=" + std::to_string (opVk).substr (0, 5)
               + "V Ip=" + std::to_string (opIp * 1e3).substr (0, 5) + "mA gm=" + std::to_string (opGm * 1e3).substr (0, 5) + "mS";
    }
    double smallSignalGain() const noexcept { return gainSS; }

private:
    double shotCurrent (double ip, double unitWhite) const noexcept
    {
        if (unitWhite == 0.0 || ip <= 0.0) return 0.0;
        // sqrt(2 q I Gamma^2) with space-charge reduction Gamma^2 ~ 0.1; unitWhite carries sqrt(bandwidth)
        return std::sqrt (2.0 * constants::qElectron * ip * 0.1) * unitWhite;
    }

    void solveOperatingPoint (double vb)
    {
        double k = (opVk > 0.0 && opVk < 20.0) ? opVk : rk * 0.001;
        double p = (opVp > 1.0 && opVp < vb) ? opVp : vb * 0.6;
        for (int i = 0; i < 80; ++i)
        {
            const auto ev = models::evalTriode (tp, p - k, -k, emission);
            const double f1 = ev.ip + ev.ig - k / rk;
            const double f2 = (vb - p) / rp - ev.ip;
            const double a1 = ev.dIpdVpk, a2 = ev.dIpdVgk;
            // df1/dk, df1/dp, df2/dk, df2/dp
            double J[2][2] = { { -a1 - a2 - ev.dIgdVgk - 1.0 / rk, a1 }, { a1 + a2, -1.0 / rp - a1 } };
            double d[2] = { -f1, -f2 };
            if (! circuit::solveSmall<2> (J, d)) break;
            k += clampd (d[0], -1.0, 1.0);
            p += clampd (d[1], -20.0, 20.0);
            if (std::abs (d[0]) + std::abs (d[1]) < 1e-10) break;
        }
        opVk = k; opVp = p;
        const auto ev = models::evalTriode (tp, p - k, -k, emission);
        opIp = ev.ip; opGm = ev.dIpdVgk; opA1 = ev.dIpdVpk; opGi = ev.dIgdVgk;
    }

    void computeNormalisation()
    {
        // mid-band small-signal solve: coupling caps shorted, parasitics open
        const double rkac = rk * rck / (rk + rck);
        double J[3][3] = {
            { 1.0 / rgs + 1.0 / rleak + opGi, -opGi, 0.0 },
            { -opGm - opGi, opA1 + opGm + opGi + 1.0 / rkac, -opA1 },
            { opGm, -(opA1 + opGm), 1.0 / rp + 1.0 / outBranch.R + opA1 }
        };
        double b[3] = { 1.0 / rgs, 0.0, 0.0 };
        circuit::solveSmall<3> (J, b);
        gainSS = b[2];
        const double g = gainSS * inScale;
        norm = std::abs (g) > 1e-9 ? 1.0 / g : 1.0;
    }

    models::TriodeParams tp;
    SeriesRC inBranch, kBranch, outBranch;
    CapBE cgk, cgp, cload;
    dsp::OnePole decouple;
    double rgs = 33e3, rleak = 1e6, rk = 1500.0, rck = 100.0, rp = 100e3;
    double emission = 1.0, vbNominal = 250.0, inScale = 0.1;
    double vg = 0.0, vk = 1.0, vp = 150.0, vgPrev = 0.0, vkPrev = 1.0, vpPrev = 150.0;
    double opVk = 1.0, opVp = 150.0, opIp = 1e-3, opGm = 1.6e-3, opA1 = 1.6e-5, opGi = 0.0;
    double gainSS = -60.0, norm = 1.0, normSmoothed = 1.0;
    double ipLast = 0.0, supplyI = 0.0, supplyV = 0.0;
    int maxIt = 6;
};

//==============================================================================
// EF86-type pentode preamp stage: Koren pentode, screen grid fed through R_g2 and decoupled by
// C_g2 (screen sag = slow, program-dependent memory), cathode bias network, B+ from the network.
class PentodeStage : public Stage
{
public:
    double inputImpedance (double) const noexcept override { return rleak; }
    double outputImpedance (double) const noexcept override { return rp * 1.5e6 / (rp + 1.5e6); }

    PentodeStage() : tp (models::pentodeEF86()) {}

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.08 * fs));
        configure (StageControls());
        reset();
    }

    RailType rail() const noexcept override { return RailType::TubeHT; }

    void configure (const StageControls& c) override
    {
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };
        const double phaseScale = logMap (c.phase, 0.35, 2.8);
        rgs = 22e3 * tol ("p.rgs", 0.05) + c.zSource;
        inBranch.R = rgs;
        inBranch.C = 47e-9 / std::sqrt (phaseScale) * tol ("p.cin", 0.10);
        rleak = logMap (c.dynamics, 2.2e6, 220e3) * tol ("p.rleak", 0.05);
        rk = 2.2e3 * logMap (c.harmonics, 0.85, 1.5) * tol ("p.rk", 0.05);
        rck = logMap (c.harmonics, 15e3, 10.0);
        kBranch.R = rck;
        kBranch.C = std::max (4.7e-6, logMap (c.dynamics, 1.5, 0.04) / rk) * tol ("p.ck", 0.20) * (1.0 - 0.3 * c.aging);
        rp = 100e3 * tol ("p.rp", 0.05) * (1.0 + 0.06 * c.aging);
        rg2 = 390e3 * tol ("p.rg2", 0.05) * (1.0 + 0.08 * c.aging);
        g2Branch.R = 2.0;
        g2Branch.C = logMap (c.dynamics, 470e-9, 47e-9) * tol ("p.cg2", 0.20) * (1.0 - 0.3 * c.aging);
        outBranch.R = c.zLoad > 0.0 ? c.zLoad : logMap (1.0 - c.load, 22e3, 1e6);
        outBranch.C = 100e-9 / std::sqrt (phaseScale) * tol ("p.cout", 0.10);
        cload.C = 40e-12 * phaseScale;
        emission = (1.0 - 0.35 * c.aging) * tol ("p.emission", 0.12);
        vbNominal = 250.0;
        inScale = 0.022;
        maxIt = c.maxIterations;
        inBranch.update (T); kBranch.update (T); outBranch.update (T); g2Branch.update (T); cload.update (T);
        decouple.setCutoff (1.0 / (constants::twoPi * 22e3 * 22e-6), fs);
        solveOperatingPoint (vbNominal);
        computeNormalisation();
    }

    void reset() override
    {
        solveOperatingPoint (vbNominal);
        x[0] = 0.0; x[1] = opVk; x[2] = opVp; x[3] = opVg2;
        for (int i = 0; i < 4; ++i) xp[i] = x[i];
        inBranch.vC = 0.0; inBranch.iPrev = 0.0;
        kBranch.vC = opVk; kBranch.iPrev = 0.0;
        outBranch.vC = opVp; outBranch.iPrev = 0.0;
        g2Branch.vC = opVg2; g2Branch.iPrev = 0.0;
        cload.v = opVp;
        decouple.reset (1.0);
        normSmoothed = norm;
        activity = 0.0;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        const double vin = v * inScale + env.noiseA;
        const double vb = vbNominal * decouple.lowpass (env.rail);
        inBranch.begin(); kBranch.begin(); outBranch.begin(); g2Branch.begin(); cload.begin();

        double y[4];
        for (int i = 0; i < 4; ++i) { y[i] = 2.0 * x[i] - xp[i]; xp[i] = x[i]; }
        models::PentodeEval e;
        int it = 0, limit = maxIt;
        for (; it < limit; ++it)
        {
            if (it == maxIt - 1 && limit == maxIt) limit = maxIt + 24;
            const double v1 = y[0] - y[1], v2 = y[3] - y[1], vp = y[2] - y[1];
            e = models::evalPentode (tp, vp, v2, v1, emission);
            const double iIn = inBranch.current (vin - y[0]);
            const double iK = kBranch.current (y[1]);
            const double iO = outBranch.current (y[2]);
            const double iG = g2Branch.current (y[3]);
            const double iCL = cload.current (y[2]);
            double r[4];
            r[0] = -iIn + y[0] / rleak + e.ig1;
            r[1] = -(e.ip + e.ig2 + e.ig1) + y[1] / rk + iK;
            r[2] = -(vb - y[2]) / rp + e.ip + iO + iCL;
            r[3] = -(vb - y[3]) / rg2 + e.ig2 + iG;
            const double p1 = e.dIpdVg1k, p2 = e.dIpdVg2k, pp = e.dIpdVpk;
            const double s1 = e.dIg2dVg1k, s2 = e.dIg2dVg2k, g1 = e.dIg1dVg1k;
            double J[4][4] = {
                { inBranch.G + 1.0 / rleak + g1, -g1, 0.0, 0.0 },
                { -(p1 + s1 + g1), p1 + p2 + pp + s1 + s2 + g1 + 1.0 / rk + kBranch.G, -pp, -(p2 + s2) },
                { p1, -(p1 + p2 + pp), 1.0 / rp + pp + outBranch.G + cload.geq, p2 },
                { s1, -(s1 + s2), 0.0, 1.0 / rg2 + s2 + g2Branch.G }
            };
            double d[4] = { -r[0], -r[1], -r[2], -r[3] };
            if (! circuit::solveSmall<4> (J, d)) break;
            y[0] = clampd (y[0] + clampd (d[0], -2.0, 2.0), -600.0, 60.0);
            y[1] = clampd (y[1] + clampd (d[1], -2.0, 2.0), -5.0, 120.0);
            y[2] = clampd (y[2] + clampd (d[2], -40.0, 40.0), -20.0, 2.0 * vb + 50.0);
            y[3] = clampd (y[3] + clampd (d[3], -40.0, 40.0), -20.0, 2.0 * vb + 50.0);
            if (std::abs (d[0]) + std::abs (d[1]) + 0.01 * (std::abs (d[2]) + std::abs (d[3])) < 2e-7) { ++it; break; }
        }
        lastNewtonIterations = it;
        for (double q : y) if (! std::isfinite (q)) { reset(); return 0.0; }
        for (int i = 0; i < 4; ++i) x[i] = y[i];

        inBranch.commit (inBranch.current (vin - x[0]));
        kBranch.commit (kBranch.current (x[1]));
        const double iO = outBranch.current (x[2]);
        outBranch.commit (iO);
        g2Branch.commit (g2Branch.current (x[3]));
        cload.commit (x[2]);
        ipLast = e.ip;
        supplyP = vb * ((vb - x[2]) / rp + (vb - x[3]) / rg2);
        trackActivity (std::abs (e.dIpdVg1k - opGm) / std::max (opGm, 1e-9) + 4.0 * std::max (0.0, e.ig1 * 1e4) + std::abs (x[3] - opVg2) / 20.0);
        normSmoothed += (norm - normSmoothed) * 0.0005;
        return iO * outBranch.R * normSmoothed;
    }

    double supplyPower() const noexcept override { return supplyP; }
    double dissipation() const noexcept override { return (x[2] - x[1]) * ipLast; }
    double quiescentPower() const noexcept override { return vbNominal * ((vbNominal - opVp) / rp + (vbNominal - opVg2) / rg2); }
    NoiseSpec noise() const noexcept override
    {
        NoiseSpec n;
        // pentode partition noise: equivalent noise resistance roughly 3x the triode value
        n.whiteDensity = std::sqrt (4.0 * constants::kBoltzmann * 300.0 * (rgs + 7.5 / std::max (opGm, 1e-5)));
        n.flickerCorner = 1500.0;
        return n;
    }
    std::string operatingPoint() const override
    {
        return "EF86: Vp=" + std::to_string (opVp).substr (0, 6) + "V Vg2=" + std::to_string (opVg2).substr (0, 6) + "V Vk="
               + std::to_string (opVk).substr (0, 5) + "V gm=" + std::to_string (opGm * 1e3).substr (0, 5) + "mS";
    }

private:
    void solveOperatingPoint (double vb)
    {
        double k = (opVk > 0.0 && opVk < 30.0) ? opVk : 2.0, p = (opVp > 1.0 && opVp < vb) ? opVp : 0.5 * vb, g = (opVg2 > 1.0 && opVg2 < vb) ? opVg2 : 0.6 * vb;
        for (int i = 0; i < 120; ++i)
        {
            const auto e = models::evalPentode (tp, p - k, g - k, -k, emission);
            double f[3] = { e.ip + e.ig2 + e.ig1 - k / rk, (vb - p) / rp - e.ip, (vb - g) / rg2 - e.ig2 };
            const double p1 = e.dIpdVg1k, p2 = e.dIpdVg2k, pp = e.dIpdVpk, s1 = e.dIg2dVg1k, s2 = e.dIg2dVg2k, g1 = e.dIg1dVg1k;
            // unknowns (k, p, g); Vg1k = -k, Vg2k = g - k, Vpk = p - k
            double J[3][3] = {
                { -(p1 + p2 + pp + s1 + s2 + g1) - 1.0 / rk, pp, p2 + s2 },
                { p1 + p2 + pp, -1.0 / rp - pp, -p2 },
                { s1 + s2, 0.0, -1.0 / rg2 - s2 }
            };
            double d[3] = { -f[0], -f[1], -f[2] };
            if (! circuit::solveSmall<3> (J, d)) break;
            k += clampd (d[0], -1.0, 1.0); p += clampd (d[1], -20.0, 20.0); g += clampd (d[2], -20.0, 20.0);
            if (std::abs (d[0]) + std::abs (d[1]) + std::abs (d[2]) < 1e-10) break;
        }
        opVk = k; opVp = p; opVg2 = g;
        lin = models::evalPentode (tp, p - k, g - k, -k, emission);
        opGm = lin.dIpdVg1k;
    }

    void computeNormalisation()
    {
        const double rkac = rk * rck / (rk + rck);
        const double p1 = lin.dIpdVg1k, p2 = lin.dIpdVg2k, pp = lin.dIpdVpk, s1 = lin.dIg2dVg1k, s2 = lin.dIg2dVg2k, gi = lin.dIg1dVg1k;
        // screen AC-grounded by C_g2; unknowns (vg1, vk, vp)
        double J[3][3] = {
            { 1.0 / rgs + 1.0 / rleak + gi, -gi, 0.0 },
            { -(p1 + s1 + gi), p1 + p2 + pp + s1 + s2 + gi + 1.0 / rkac, -pp },
            { p1, -(p1 + p2 + pp), 1.0 / rp + 1.0 / outBranch.R + pp }
        };
        double b[3] = { 1.0 / rgs, 0.0, 0.0 };
        circuit::solveSmall<3> (J, b);
        const double g = b[2] * inScale;
        norm = std::abs (g) > 1e-9 ? 1.0 / g : 1.0;
    }

    models::PentodeParams tp;
    SeriesRC inBranch, kBranch, outBranch, g2Branch;
    CapBE cload;
    dsp::OnePole decouple;
    double rgs = 22e3, rleak = 1e6, rk = 2.2e3, rck = 100.0, rp = 100e3, rg2 = 390e3;
    double emission = 1.0, vbNominal = 250.0, inScale = 0.022;
    double x[4] { 0.0, 3.0, 110.0, 160.0 }, xp[4] { 0.0, 3.0, 110.0, 160.0 };
    double opVk = 3.0, opVp = 110.0, opVg2 = 160.0, opGm = 2e-3;
    models::PentodeEval lin;
    double norm = 1.0, normSmoothed = 1.0, ipLast = 0.0, supplyP = 0.0;
    int maxIt = 6;
};

//==============================================================================
// Class-A common-emitter transistor stage with emitter degeneration (partially bypassed),
// collector-base shunt feedback, voltage-dependent Cbc (amplitude dependent phase),
// temperature-dependent Ebers-Moll device and bias network fed from the (sagging) rail.
class BjtStage : public Stage
{
public:
    double inputImpedance (double) const noexcept override
    {
        const double rb = r1 * r2 / (r1 + r2);
        const double rin = 300.0 / std::max (opGm, 1e-4) + 300.0 * 20.0;   // hfe * (re + bypassed emitter)
        return rb * rin / (rb + rin);
    }
    double outputImpedance (double) const noexcept override { return rc * rf / (rc + rf); }

    BjtStage (models::BjtParams p, bool vintage_) : bp (std::move (p)), vintage (vintage_) {}

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.08 * fs));
        configure (StageControls());
        reset();
    }

    bool usesThermal() const noexcept override { return true; }
    double thermalResistance() const noexcept override { return vintage ? 220.0 : 160.0; }

    void configure (const StageControls& c) override
    {
        normRef = 0.0;
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };
        const double phaseScale = logMap (c.phase, 0.35, 2.8);
        vccNominal = 24.0;
        r1 = 68e3 * tol ("b.r1", 0.05) * (1.0 + 0.05 * c.aging);
        r2 = 12e3 * tol ("b.r2", 0.05);
        rs = c.zSource > 0.0 ? c.zSource : 600.0;
        inBranch.R = rs;
        inBranch.C = 10e-6 / std::sqrt (phaseScale) * tol ("b.cin", 0.20) * (1.0 - 0.3 * c.aging);
        rc = 3.9e3 * tol ("b.rc", 0.05);
        re1 = 1.0e3 * tol ("b.re1", 0.05);
        // a fully bypassed emitter (< ~150 ohm) leaves a single stage with too much gain and too little
        // feedback: it went unstable (parasitic oscillation / latch-up) under heavy drive
        eBranch.R = std::max (logMap (c.harmonics, 2.2e3, 12.0), 150.0);
        const double tauE = logMap (c.dynamics, 0.8, 0.03);
        eBranch.C = std::max (10e-6, tauE / std::max (eBranch.R, 50.0)) * tol ("b.ce", 0.20) * (1.0 - 0.3 * c.aging);
        rf = logMap (c.harmonics, 82e3, 4.7e6);
        outBranch.R = c.zLoad > 0.0 ? c.zLoad : logMap (1.0 - c.load, 1.5e3, 220e3);
        outBranch.C = 10e-6 / std::sqrt (phaseScale) * tol ("b.cout", 0.20);
        cbc0 = bp.cjc * phaseScale * tol ("b.cjc", 0.15);
        cload.C = 120e-12 * phaseScale;
        inScale = vintage ? 0.035 : 0.03;
        maxIt = c.maxIterations;
        tempOffset = 3.0 * c.drift;

        inBranch.update (T); eBranch.update (T); outBranch.update (T); cload.update (T);
        decouple.setCutoff (1.0 / (constants::twoPi * 100.0 * 1000e-6), fs);
        solveOperatingPoint (vccNominal, constants::tNominal);
        computeNormalisation();
    }

    void reset() override
    {
        solveOperatingPoint (vccNominal, constants::tNominal);
        vb = opVb; ve = opVe; vc = opVc;
        vbPrev = vb; vePrev = ve; vcPrev = vc;
        inBranch.vC = -opVb; inBranch.iPrev = 0.0;  // input side at 0 V DC
        eBranch.vC = opVe; eBranch.iPrev = 0.0;
        outBranch.vC = opVc; outBranch.iPrev = 0.0;
        cbcV = vb - vc;
        cload.v = vc;
        decouple.reset (1.0);
        normSmoothed = norm;
        activity = 0.0;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        const double vin = v * inScale + env.noiseA;
        // local supply decoupling (100 ohm / 1000 uF)
        const double vcc = vccNominal * decouple.lowpass (env.rail);
        const double tk = env.tempK + tempOffset;
        if (tk != cachedTk) { cachedTk = tk; cachedIs = models::bjtIsAtTemp (bp, tk); }
        const double isT = cachedIs;
        const double vth = vcc * r2 / (r1 + r2);
        const double rth = r1 * r2 / (r1 + r2);
        const double gf = 1.0 / rf;

        // voltage dependent collector-base junction capacitance (semi-implicit)
        const double cbc = models::junctionCap (cbc0, bp.pnp ? -cbcV : cbcV, bp.vjc, bp.mjc);
        const double gbc = cbc / T;
        const double ihbc = gbc * cbcV;

        inBranch.begin(); eBranch.begin(); outBranch.begin(); cload.begin();

        // Etap 5: Newton starts from the previous solution. The linear predictor (2x - xprev) used in
        // Etap 1-4 jumped into a different solution branch on hard transients, which made a driven
        // stage sensitive to 1e-9 differences (L/P decorrelation at extreme settings).
        double x[3] = { vb, ve, vc };
        vbPrev = vb; vePrev = ve; vcPrev = vc;
        models::BjtEval ev;
        int it = 0;
        int limit = maxIt;
        // Etap 5: SPICE-style junction limiting (only forward steps above the critical voltage are
        // compressed, reverse swings are free) and backtracking when the residual grows. The fixed
        // 0.08 V step cap of Etap 1-4 could not follow a hard drive into cut-off within the iteration
        // budget; the non-converged steps made the stage chaotic (the two channels drifted apart).
        const double vtJ = thermalVoltage (tk) * bp.nf;
        const double vcrit = vtJ * std::log (vtJ / (1.41421356 * std::max (isT, 1e-30)));
        auto allowed = [vtJ, vcrit] (double vOld, double dv)
        {
            const double vNew = vOld + dv;
            if (dv <= 2.0 * vtJ || vNew <= vcrit) return 1.0;
            const double vl = vOld > 0.0 ? vOld + vtJ * std::log1p (dv / vtJ) : vtJ * std::log (std::max (vNew, vtJ) / vtJ);
            return clampd ((vl - vOld) / dv, 0.02, 1.0);
        };
        double xOld[3] = { x[0], x[1], x[2] }, dOld[3] {};
        double rnOld = 0.0, lam = 1.0;
        int backtracks = 0;
        for (; it < limit; ++it)
        {
            if (it == maxIt - 1 && limit == maxIt) limit = maxIt + 40; // emergency iterations on hard transients
            ev = models::evalBjt (bp, x[0] - x[1], x[0] - x[2], tk, isT);
            const double icN = ev.ic + shotCurrent (ev.ic, env.noiseB);
            const double iIn = inBranch.current (vin - x[0]);
            const double iE = eBranch.current (x[1]);
            const double iO = outBranch.current (x[2]);
            const double iCL = cload.current (x[2]);
            const double iBC = gbc * (x[0] - x[2]) - ihbc;

            double r[3];
            r[0] = -iIn - (vth - x[0]) / rth + ev.ib + gf * (x[0] - x[2]) + iBC;
            r[1] = -(icN + ev.ib) + x[1] / re1 + iE;
            r[2] = -(vcc - x[2]) / rc + icN + iO + iCL - gf * (x[0] - x[2]) - iBC;
            const double rn = std::abs (r[0]) + std::abs (r[1]) + std::abs (r[2]);
            if (it > 0 && rn > rnOld * 1.0001 && backtracks < 6)
            {
                // the full step made things worse: go back along the same direction
                lam *= 0.5;
                ++backtracks;
                for (int k = 0; k < 3; ++k) x[k] = xOld[k] + lam * dOld[k];
                continue;
            }
            backtracks = 0;
            lam = 1.0;

            const double c1 = ev.dIcdVbe, c2 = ev.dIcdVbc, b1 = ev.dIbdVbe, b2 = ev.dIbdVbc;
            double J[3][3] = {
                { inBranch.G + 1.0 / rth + b1 + b2 + gf + gbc, -b1,                          -b2 - gf - gbc },
                { -(c1 + c2 + b1 + b2),                        c1 + b1 + 1.0 / re1 + eBranch.G, c2 + b2 },
                { c1 + c2 - gf - gbc,                          -c1,                          1.0 / rc - c2 + outBranch.G + cload.geq + gf + gbc }
            };
            double d[3] = { -r[0], -r[1], -r[2] };
            if (! circuit::solveSmall<3> (J, d))
                break;
            const double sc = std::min (allowed (x[0] - x[1], d[0] - d[1]), allowed (x[0] - x[2], d[0] - d[2]));
            d[0] *= sc; d[1] *= sc; d[2] *= sc;
            d[2] = clampd (d[2], -12.0, 12.0);
            for (int k = 0; k < 3; ++k) xOld[k] = x[k];
            x[0] = clampd (x[0] + d[0], -60.0, vcc + 60.0);
            x[1] = clampd (x[1] + d[1], -5.0, vcc + 5.0);
            x[2] = clampd (x[2] + d[2], -5.0, vcc + 5.0);
            for (int k = 0; k < 3; ++k) dOld[k] = x[k] - xOld[k];
            rnOld = rn;
            if (std::abs (d[0]) + std::abs (d[1]) + 0.05 * std::abs (d[2]) < 1e-8)
            {
                ++it;
                break;
            }
        }
        lastNewtonIterations = it;

        if (! (std::isfinite (x[0]) && std::isfinite (x[1]) && std::isfinite (x[2])))
        {
            reset();
            return 0.0;
        }

        vb = x[0]; ve = x[1]; vc = x[2];
        inBranch.commit (inBranch.current (vin - vb));
        eBranch.commit (eBranch.current (ve));
        const double iO = outBranch.current (vc);
        outBranch.commit (iO);
        // a coupling capacitor between a collector and a grounded load can only hold voltages within
        // the collector swing: a non-converged step under abuse must not leave it charged far outside
        outBranch.vC = clampd (outBranch.vC, -vcc - 2.0, vcc + 2.0);
        cload.commit (vc);
        cbcV = vb - vc;

        // the transistor current is limited by the collector circuit (keeps the thermal model physical)
        icLast = clampd (ev.ic, -vcc / rc, 2.0 * vcc / rc);
        supplyP = vcc * ((vcc - vc) / rc + (vcc - vb) / r1);
        trackActivity (std::abs (ev.dIcdVbe - opGm) / std::max (opGm, 1e-9) * 0.5 + (vc < 1.0 ? 1.0 : 0.0));

        normSmoothed += (norm - normSmoothed) * 0.0005;
        // the load can never see more than the collector swing
        return clampd (iO * outBranch.R, -vcc - 2.0, vcc + 2.0) * normSmoothed;
    }

    double supplyPower() const noexcept override { return supplyP; }
    double dissipation() const noexcept override { return (vc - ve) * icLast; }
    double quiescentPower() const noexcept override { return vccNominal * ((vccNominal - opVc) / rc + (vccNominal - opVb) / r1); }
    RailType rail() const noexcept override { return RailType::ClassA; }
    NoiseSpec noise() const noexcept override
    {
        NoiseSpec n;
        const double rbb = 100.0;
        n.whiteDensity = std::sqrt (4.0 * constants::kBoltzmann * 300.0 * (rs + rbb + 0.5 / std::max (opGm, 1e-6)));
        n.flickerCorner = vintage ? 400.0 : 60.0;
        return n;
    }
    std::string operatingPoint() const override
    {
        return std::string (vintage ? "NPN vintage" : "NPN dyskretny") + ": Vc=" + std::to_string (opVc).substr (0, 5) + "V Ve=" + std::to_string (opVe).substr (0, 5)
               + "V Ic=" + std::to_string (opIc * 1e3).substr (0, 5) + "mA gm=" + std::to_string (opGm * 1e3).substr (0, 5) + "mS";
    }

private:
    double shotCurrent (double ic, double unitWhite) const noexcept
    {
        if (unitWhite == 0.0 || ic <= 0.0) return 0.0;
        return std::sqrt (2.0 * constants::qElectron * ic) * unitWhite;
    }

    void solveOperatingPoint (double vcc, double tk)
    {
        const double vth = vcc * r2 / (r1 + r2), rth = r1 * r2 / (r1 + r2);
        double b = vth * 0.9, e = std::max (0.1, vth - 0.65), c = vcc * 0.5;
        if (opValid) { b = opVb; e = opVe; c = opVc; }
        const double gf = 1.0 / rf;
        for (int i = 0; i < 200; ++i)
        {
            const auto ev = models::evalBjt (bp, b - e, b - c, tk);
            double r[3];
            r[0] = -(vth - b) / rth + ev.ib + gf * (b - c);
            r[1] = -(ev.ic + ev.ib) + e / re1;
            r[2] = -(vcc - c) / rc + ev.ic - gf * (b - c);
            const double c1 = ev.dIcdVbe, c2 = ev.dIcdVbc, b1 = ev.dIbdVbe, b2 = ev.dIbdVbc;
            double J[3][3] = {
                { 1.0 / rth + b1 + b2 + gf, -b1, -b2 - gf },
                { -(c1 + c2 + b1 + b2), c1 + b1 + 1.0 / re1, c2 + b2 },
                { c1 + c2 - gf, -c1, 1.0 / rc - c2 + gf }
            };
            double d[3] = { -r[0], -r[1], -r[2] };
            if (! circuit::solveSmall<3> (J, d)) break;
            const double dvbe = d[0] - d[1];
            double s = 1.0;
            if (std::abs (dvbe) > 0.05) s = 0.05 / std::abs (dvbe);
            b += d[0] * s; e += d[1] * s; c += clampd (d[2] * s, -2.0, 2.0);
            if ((std::abs (d[0]) + std::abs (d[1]) + std::abs (d[2])) * s < 1e-12) break;
        }
        opVb = b; opVe = e; opVc = c;
        opValid = std::isfinite (b) && std::isfinite (c);
        const auto ev = models::evalBjt (bp, b - e, b - c, tk);
        opIc = ev.ic; opGm = ev.dIcdVbe;
        lin = ev;
    }

    void computeNormalisation()
    {
        const double rth = r1 * r2 / (r1 + r2), gf = 1.0 / rf;
        const double c1 = lin.dIcdVbe, c2 = lin.dIcdVbc, b1 = lin.dIbdVbe, b2 = lin.dIbdVbc;
        const double reac = re1 * eBranch.R / (re1 + eBranch.R);
        double J[3][3] = {
            { 1.0 / rs + 1.0 / rth + b1 + b2 + gf, -b1, -b2 - gf },
            { -(c1 + c2 + b1 + b2), c1 + b1 + 1.0 / reac, c2 + b2 },
            { c1 + c2 - gf, -c1, 1.0 / rc + 1.0 / outBranch.R - c2 + gf }
        };
        double b[3] = { 1.0 / rs, 0.0, 0.0 };
        circuit::solveSmall<3> (J, b);
        gainSS = b[2];
        const double g = gainSS * inScale;
        norm = std::abs (g) > 1e-9 ? 1.0 / g : 1.0;
        // the level trim is a factory calibration: it follows the bias within a sane range, but a
        // collapsed operating point (abuse, thermal runaway) must not turn it into a huge gain
        if (normRef == 0.0) normRef = std::abs (norm);
        else norm = std::copysign (clampd (std::abs (norm), 0.25 * normRef, 4.0 * normRef), norm);
    }

    double normRef = 0.0;
    models::BjtParams bp;
    bool vintage = true;
    SeriesRC inBranch, eBranch, outBranch;
    CapBE cload;
    dsp::OnePole decouple;
    double vccNominal = 24.0, r1 = 68e3, r2 = 12e3, rs = 600.0, rc = 3.9e3, re1 = 1e3, rf = 1e6;
    double cbc0 = 5e-12, cbcV = -8.0;
    double inScale = 0.03, tempOffset = 0.0;
    double vb = 2.0, ve = 1.4, vc = 12.0, vbPrev = 2.0, vePrev = 1.4, vcPrev = 12.0;
    double opVb = 2.0, opVe = 1.4, opVc = 12.0, opIc = 1e-3, opGm = 0.04;
    bool opValid = false;
    double cachedTk = -1.0, cachedIs = 1e-14;
    models::BjtEval lin;
    double gainSS = -50.0, norm = 1.0, normSmoothed = 1.0;
    double icLast = 0.0, supplyP = 0.0;
    int maxIt = 6;
};

//==============================================================================
// Op-amp gain stage (non-inverting), macromodel: slew-limited transconductance into the
// compensation capacitor (GBW, AOL), rail-limited output that follows the supply, output
// current limit into the load, output resistance. Input attenuator keeps the stage at unity
// so HARMONICS trades loop gain for distortion like a real gain/feedback network.
class OpAmpStage : public Stage
{
public:
    double inputImpedance (double) const noexcept override { return zIn; }
    double outputImpedance (double) const noexcept override { return 47.0 + op.rout / (1.0 + aol * beta); }
    void setInputImpedance (double z) noexcept { zIn = z; }   // FET-input buffer cards: 1 Mohm

    OpAmpStage (models::OpAmpParams p, double railVolts, double negativeSwing)
        : op (std::move (p)), railNominal (railVolts), negSwing (negativeSwing) {}

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.08 * fs));
        dcServo.prepare (fs, 1.5);
        configure (StageControls());
        reset();
    }

    void configure (const StageControls& c) override
    {
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };
        gcl = logMap (c.harmonics, 1.5, 40.0) * tol ("o.gain", 0.01);
        beta = 1.0 / gcl;
        rload = c.zLoad > 0.0 ? std::max (c.zLoad, 30.0) : logMap (1.0 - c.load, 300.0, 100e3);
        const double rfb = 10e3 + 10e3 / std::max (gcl - 1.0, 0.05);
        rloadEff = rload * rfb / (rload + rfb);
        wt = constants::twoPi * op.gbw * tol ("o.gbw", 0.15) * (1.0 - 0.1 * c.aging);
        sr = op.slewRate * tol ("o.sr", 0.15) * (1.0 + 0.02 * c.drift);
        aol = dbToGain (op.aolDb);
        maxIt = std::max (4, c.maxIterations + 2);
        offset = 0.4e-3 * ToleranceDraw::make (c.seed, "o.vos", c.channel).factor (1.0, c.randomization, c.mismatch) - 0.4e-3;
        inScale = 1.0;
        norm = (rload + op.rout) / rload / inScale;
    }

    void reset() override
    {
        vint = 0.0; vintPrev = 0.0;
        dcServo.reset();
        normSmoothed = norm;
        activity = 0.0;
    }

    // soft rail limit with separate positive / negative swing
    static double sat (double v, double vpos, double vneg, double& d) noexcept
    {
        const double lim = v >= 0.0 ? vpos : vneg;
        const double out = lim * circuitRailSat (v / lim, d);
        return out;
    }

    static double circuitRailSat (double x, double& deriv) noexcept
    {
        const double x2 = x * x;
        const double base = 1.0 + x2 * x2;
        const double r = 1.0 / std::sqrt (std::sqrt (base)); // (1 + x^4)^(-1/4)
        deriv = r / base;                                      // (1 + x^4)^(-5/4)
        return x * r;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        const double vp = v * inScale * beta + env.noiseA + offset;
        const double rail = railNominal * env.rail;
        double vpos = std::max (0.5, rail - op.headroom);
        // output current limit into the load (heavy load -> earlier clipping)
        const double vI = op.ioutMax * rloadEff;
        {
            const double a2 = vpos * vpos, b2 = vI * vI;
            vpos = vpos * vI / std::sqrt (std::sqrt (a2 * a2 + b2 * b2)); // smooth min(vpos, vI)
        }
        const double vneg = vpos * negSwing;

        // backward Euler on the integrator node with safeguarded Newton
        const double vPrev = vint;
        double lo = -3.0 * rail, hi = 3.0 * rail;
        double x = clampd (2.0 * vint - vintPrev, lo, hi);
        vintPrev = vint;
        double slewUse = 0.0;
        int it = 0;
        for (; it < maxIt; ++it)
        {
            double ds = 0.0;
            const double out = sat (x, vpos, vneg, ds);
            const double vd = vp - beta * out;
            const double arg = wt * vd / sr;
            const double th = std::tanh (arg);
            const double f = sr * th - x * wt / aol;
            const double g = x - vPrev - T * f;
            const double dg = 1.0 + T * (wt * (1.0 - th * th) * beta * ds + wt / aol);
            double xn = x - g / dg;
            slewUse = std::abs (th);
            if (std::abs (xn - x) < 1e-8)
            {
                x = xn;
                ++it;
                break;
            }
            if (g > 0.0) hi = x; else lo = x;
            if (! (xn >= lo && xn <= hi))
                xn = 0.5 * (lo + hi);
            x = xn;
        }
        lastNewtonIterations = it;
        if (! std::isfinite (x)) { reset(); return 0.0; }
        vint = clampd (x, -1.2 * rail, 1.2 * rail);

        double ds = 0.0;
        const double out = sat (vint, vpos, vneg, ds);
        const double vload = out * rload / (rload + op.rout);
        iOut = std::abs (vload) / rloadEff;
        supplyP = rail * (2.0 * 0.004 + iOut);
        trackActivity ((1.0 - ds) * 2.0 + std::max (0.0, slewUse - 0.3));

        normSmoothed += (norm - normSmoothed) * 0.0005;
        return dcServo.process (vload) * normSmoothed;
    }

    double supplyPower() const noexcept override { return supplyP; }
    double quiescentPower() const noexcept override { return railNominal * 2.0 * 0.004; }
    RailType rail() const noexcept override { return RailType::OpAmp; }
    NoiseSpec noise() const noexcept override
    {
        NoiseSpec n;
        n.whiteDensity = op.noiseNv * 1e-9;
        n.flickerCorner = op.name == "OPAMP_VINTAGE" ? 200.0 : 20.0;
        return n;
    }
    std::string operatingPoint() const override
    {
        return op.name + ": wzm.=" + std::to_string (gcl).substr (0, 5) + " GBW=" + std::to_string (wt / constants::twoPi / 1e6).substr (0, 4)
               + "MHz SR=" + std::to_string (sr / 1e6).substr (0, 4) + "V/us obc.=" + std::to_string (rload).substr (0, 6) + "ohm";
    }

private:
    models::OpAmpParams op;
    double zIn = 10e3;
    dsp::DcBlocker dcServo;
    double railNominal = 15.0, negSwing = 1.0;
    double gcl = 4.0, beta = 0.25, rload = 10e3, rloadEff = 5e3, wt = 1e7, sr = 1e7, aol = 1e5;
    double vint = 0.0, vintPrev = 0.0, inScale = 1.0, norm = 1.0, normSmoothed = 1.0, offset = 0.0;
    double iOut = 0.0, supplyP = 0.0;
    int maxIt = 6;
};

//==============================================================================
// Transformer with Jiles-Atherton core (hysteresis = magnetic memory), magnetising inductance
// from core geometry, source/load impedance interaction, eddy current loss and HF leakage /
// winding capacitance resonance that depends on the load.
class TransformerStage : public Stage
{
public:
    double inputImpedance (double zLoad) const noexcept override
    {
        const double refl = std::max (zLoad, 1.0) / (ratio * ratio);
        return rsBase + refl * re / (refl + re);
    }
    double outputImpedance (double zSource) const noexcept override { return (zSource + rsBase) * ratio * ratio; }

    TransformerStage (models::JAParams core, double turnsRatio, double sourceOhms)
        : coreParams (std::move (core)), ratio (turnsRatio), rsBase (sourceOhms) {}

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.08 * fs));
        dcBlock.prepare (fs, 1.0);
        configure (StageControls());
        reset();
    }

    void configure (const StageControls& c) override
    {
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };
        ja.setParams (coreParams);
        const double phaseScale = logMap (c.phase, 0.35, 2.8);
        nTurns = 1000.0;
        area = 1.2e-4 * logMap (c.transformer, 2.5, 0.3) * tol ("x.area", 0.03);
        path = 0.08;
        rs = rsBase * tol ("x.rw", 0.05) + c.zSource;                  // winding + driving impedance
        rl = (c.zLoad > 0.0 ? c.zLoad : logMap (1.0 - c.load, 600.0, 200e3)) / (ratio * ratio);  // reflected load
        rth = rs * rl / (rs + rl);
        vthScale = rl / (rs + rl);
        // eddy-current loss as a parallel resistance referred to the primary
        re = logMap (c.transformer, 60e3, 8e3) * tol ("x.eddy", 0.10);
        den = 1.0 + rth / re;

        // HF: leakage inductance & winding capacitance with the (secondary) load
        const double lLeak = 4e-3 * std::sqrt (phaseScale) * tol ("x.lk", 0.1);
        const double cw = 180e-12 * phaseScale * tol ("x.cw", 0.1);
        const double rlSec = rl * ratio * ratio;
        const double f0 = 1.0 / (constants::twoPi * std::sqrt (lLeak * cw));
        const double w0 = constants::twoPi * f0;
        const double q = 1.0 / (w0 * (lLeak / rlSec + 40.0 * cw));
        hf.set (f0, clampd (q, 0.3, 4.0), fs);
        maxIt = std::max (4, c.maxIterations + 2);
        norm = 1.0 / (ratio * vthScale / den);
        // small-signal permeability for the activity indicator
        double s0 = 0.0;
        ja.integrate (0.0, 0.0, 1e-3 * coreParams.a, s0);
        slope0 = std::max (s0, 1.0);
    }

    void reset() override
    {
        h = 0.0; m = 0.0; b = 0.0; hPrev = 0.0; lastSlope = -1.0; lastDir = 1.0;
        dcBlock.reset();
        hf.reset();
        normSmoothed = norm;
        activity = 0.0;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        const double vin = dcBlock.process (v) + env.noiseA;
        const double vth = vin * vthScale;
        const double kI = path / nTurns;              // i_m = kI * H
        const double na = nTurns * area;
        const double mu0 = constants::mu0;

        // backward Euler: N A (B(H) - Bprev) = T (vth - Rth kI H) / den
        // physical bracket: the flux step is bounded by the source voltage
        const double dBmax = T * (std::abs (vth) + rth * kI * std::abs (h)) / (na * den) + 1e-9;
        const double span = 1.5 * dBmax / mu0 + 2.0 * coreParams.a;
        double x = clampd (2.0 * h - hPrev, h - span, h + span), lo = h - span, hi = h + span;
        hPrev = h;
        double mNew = m, slope = 0.0;
        int it = 0;
        for (; it < maxIt; ++it)
        {
            mNew = ja.integrate (h, m, x, slope, (x - h) * lastDir > 0.0 ? lastSlope : -1.0);
            const double bNew = mu0 * (x + mNew);
            const double r = na * (bNew - b) - T * (vth - rth * kI * x) / den;
            const double dr = na * mu0 * (1.0 + slope) + T * rth * kI / den;
            double xn = x - r / dr;
            if (std::abs (xn - x) < 1e-7 * (std::abs (x) + coreParams.a))
            {
                ++it;
                break; // converged: keep (x, mNew) consistent with the last evaluation
            }
            if (r > 0.0) hi = x; else lo = x;
            if (! (xn >= lo && xn <= hi)) xn = 0.5 * (lo + hi);
            x = xn;
            if (it == maxIt - 1)
                mNew = ja.integrate (h, m, x, slope);
        }
        lastNewtonIterations = it;
        if (! std::isfinite (x) || ! std::isfinite (mNew)) { reset(); return 0.0; }
        if (x != h) lastDir = x > h ? 1.0 : -1.0;
        lastSlope = slope;
        h = x; m = mNew; b = mu0 * (h + m);

        const double vcore = (vth - rth * kI * h) / den;
        const double sec = hf.lowpass (ratio * vcore);
        trackActivity (1.0 - (1.0 + slope) / slope0 + std::abs (rth * kI * h) / (std::abs (vth) + 0.05));
        fluxDensity = b;

        normSmoothed += (norm - normSmoothed) * 0.0005;
        return sec * normSmoothed;
    }

    double flux() const noexcept { return fluxDensity; }
    NoiseSpec noise() const noexcept override
    {
        // winding resistance noise (~1-2 nV/sqrt(Hz)) is far below the active stages: not generated
        NoiseSpec n;
        n.whiteDensity = 0.0;
        return n;
    }
    std::string operatingPoint() const override
    {
        return coreParams.name + " 1:" + std::to_string (ratio).substr (0, 4) + " Rth=" + std::to_string (rth).substr (0, 6) + "ohm przekrój="
               + std::to_string (area * 1e4).substr (0, 4) + "cm2";
    }

private:
    models::JAParams coreParams;
    models::JilesAtherton ja;
    double ratio = 1.0, rsBase = 200.0;
    double nTurns = 1000.0, area = 1.2e-4, path = 0.08, rs = 200.0, rl = 10e3, rth = 200.0, vthScale = 1.0, re = 30e3, den = 1.0;
    double h = 0.0, m = 0.0, b = 0.0, slope0 = 1000.0, fluxDensity = 0.0;
    double hPrev = 0.0, lastSlope = -1.0, lastDir = 1.0;
    double norm = 1.0, normSmoothed = 1.0;
    dsp::DcBlocker dcBlock;
    dsp::Svf hf;
    int maxIt = 6;
};

//==============================================================================
// Line input / output impedance networks: source impedance, input impedance (CIRCUIT LOAD),
// coupling capacitor, parasitic/cable capacitance (PHASE). Linear, but every corner comes
// from component values, so the phase behaviour is that of the circuit.
class LineStage : public Stage
{
public:
    double inputImpedance (double zLoad) const noexcept override { return output ? zLoad : 1e6; }
    double outputImpedance (double) const noexcept override { return output ? 50.0 : 100.0; }

    explicit LineStage (bool isOutput) : output (isOutput) {}

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        configure (StageControls());
        reset();
    }

    void configure (const StageControls& c) override
    {
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };
        const double phaseScale = logMap (c.phase, 0.35, 2.8);
        const double rsrc = output ? (c.zSource > 0.0 ? std::max (c.zSource, 10.0) : 50.0) : 100.0;
        const double rin = (output && c.zLoad > 0.0 ? c.zLoad : logMap (1.0 - c.load, output ? 600.0 : 2.4e3, output ? 100e3 : 1e6))
                         * tol (output ? "lo.rin" : "li.rin", 0.02);
        const double cpar = (output ? 2e-9 : 330e-12) * phaseScale * tol (output ? "lo.c" : "li.c", 0.1);
        const double ccoup = (output ? 47e-6 : 4.7e-6) / phaseScale * tol (output ? "lo.cc" : "li.cc", 0.2) * (1.0 - 0.3 * c.aging);
        hp.setCutoff (1.0 / (constants::twoPi * ccoup * (rsrc + rin)), fs);
        lp.setCutoff (1.0 / (constants::twoPi * (rsrc * rin / (rsrc + rin)) * cpar), fs);
        // flat loss normalised away
    }

    void reset() override { hp.reset(); lp.reset(); }

    double process (double v, const StageEnv& env) noexcept override
    {
        return lp.lowpass (hp.highpass (v + env.noiseA));
    }

    NoiseSpec noise() const noexcept override
    {
        NoiseSpec n;
        n.whiteDensity = 0.0; // passive network: negligible next to the active stages
        return n;
    }

private:
    bool output = false;
    dsp::OnePole hp, lp;
};

} // namespace mateo::engine
