// Mateo Engineering Studio Pro - equaliser stages (Etap 2)
//
// PASSIVE LC EQ: a passive program-equaliser network solved as a real circuit (LinearCircuitRT):
//   source 600 ohm -> series arm [R_ser || (R_hb + coil R + L + C : HF boost resonance)] -> [R_la || C_la : LF atten]
//   -> output node -> shunt arm [R_sh + (R_lb || C_lb) : LF boost], [R_ha + C_ha : HF atten], 10 k makeup-amp input
// Boost and atten sections share nodes, so they interact like the real network: boosting and
// attenuating the same low frequency gives the famous dip just above the boost. The HF boost
// inductor saturates with its own current (inductance drops, resonance rises, boost compresses).
// The ~22 dB network loss is made up by a 12AU7 stage, which therefore sees the boosted bands hotter.
//
// CONSOLE EQ: active op-amp equaliser (HPF, LF shelf, two proportional-Q bells, HF shelf); each
// band is the analog transfer function of its op-amp/gyrator network, discretised with frequency
// pre-warping, between two console op-amp stages that clip and slew with the supply rail.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "Stages.h"
#include "LinearCircuitRT.h"

namespace mateo::engine
{

// Bilinear biquad designed from analog prototypes with pre-warping (RBJ forms)
class Biquad
{
public:
    void setIdentity() noexcept { b0 = 1.0; b1 = b2 = a1 = a2 = 0.0; }
    void reset() noexcept { z1 = z2 = 0.0; }

    double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void peaking (double fs, double f, double q, double gainDb) noexcept
    {
        if (std::abs (gainDb) < 1e-4) { setIdentity(); return; }
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = constants::twoPi * clampd (f, 10.0, 0.45 * fs) / fs;
        const double al = std::sin (w) / (2.0 * q);
        const double c = std::cos (w);
        set (1.0 + al * A, -2.0 * c, 1.0 - al * A, 1.0 + al / A, -2.0 * c, 1.0 - al / A);
    }

    void lowShelf (double fs, double f, double q, double gainDb) noexcept
    {
        if (std::abs (gainDb) < 1e-4) { setIdentity(); return; }
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = constants::twoPi * clampd (f, 10.0, 0.45 * fs) / fs;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), s2 = 2.0 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + s2), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s2),
             (A + 1) + (A - 1) * c + s2, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s2);
    }

    void highShelf (double fs, double f, double q, double gainDb) noexcept
    {
        if (std::abs (gainDb) < 1e-4) { setIdentity(); return; }
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = constants::twoPi * clampd (f, 10.0, 0.45 * fs) / fs;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), s2 = 2.0 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + s2), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s2),
             (A + 1) - (A - 1) * c + s2, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s2);
    }

    void highPass (double fs, double f, double q) noexcept
    {
        const double w = constants::twoPi * clampd (f, 5.0, 0.45 * fs) / fs;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }

    std::complex<double> response (double f, double fs) const noexcept
    {
        const auto z = std::polar (1.0, -constants::twoPi * f / fs);
        return (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
    }

private:
    void set (double n0, double n1, double n2, double d0, double d1, double d2) noexcept
    {
        b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
    }
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
};

//==============================================================================
class PassiveEqStage : public Stage
{
public:
    double inputImpedance (double) const noexcept override { return rSrcIn; }
    double outputImpedance (double) const noexcept override { return 600.0; }   // unit with output transformer

    PassiveEqStage() : makeup (models::triode12AU7()) {}

    static double lowFreqHz (int i)   { static const double f[] = { 20.0, 30.0, 60.0, 100.0 }; return f[std::clamp (i, 0, 3)]; }
    static double highFreqHz (int i)  { static const double f[] = { 3000.0, 4000.0, 5000.0, 8000.0, 10000.0, 12000.0, 16000.0 }; return f[std::clamp (i, 0, 6)]; }
    static double attenFreqHz (int i) { static const double f[] = { 5000.0, 10000.0, 20000.0 }; return f[std::clamp (i, 0, 2)]; }

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.08 * fs));
        build();
        net.prepare (fs);
        makeup.prepare (fsOs);
        envCoeff = std::exp (-1.0 / (0.05 * fs));
        configure (StageControls());
        reset();
    }

    void configure (const StageControls& c) override
    {
        const auto& q = c.peq;
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };

        // targets in dB from the 0..10 knobs
        const double lb = 1.4 * clampd (q.lowBoost, 0.0, 10.0);
        const double la = 1.75 * clampd (q.lowAtten, 0.0, 10.0);
        const double hb = 1.6 * clampd (q.highBoost, 0.0, 10.0);
        const double ha = 2.0 * clampd (q.highAtten, 0.0, 10.0);
        const double fl = lowFreqHz (q.lowFreq), fh = highFreqHz (q.highFreq), fa = attenFreqHz (q.attenFreq);

        const double zsh0 = rSh * rLoad / (rSh + rLoad);
        g0 = zsh0 / (rSrc + rSer + zsh0);

        // LF boost: shunt arm grows at low frequencies
        {
            const double g = std::min (g0 * dbToGain (lb), 0.45);
            const double zsh = g * (rSrc + rSer) / (1.0 - g);
            double rlb = zsh * rLoad / std::max (rLoad - zsh, 1.0) - rSh;
            rlb = std::max (rlb, 1e-3);
            net.setValue (eRlb, rlb);
            net.setValue (eClb, 1.0 / (constants::twoPi * fl * 1800.0) * tol ("pq.clb", 0.10));
        }
        // LF atten: series arm grows at low frequencies
        {
            const double g = g0 * dbToGain (-la);
            const double rla = std::max (zsh0 / g - zsh0 - rSrc - rSer, 1e-3);
            net.setValue (eRla, rla);
            net.setValue (eCla, 1.0 / (constants::twoPi * fl * 2.2 * 12000.0) * tol ("pq.cla", 0.10));
        }
        // HF boost: series resonance bypassing R_ser; bandwidth = characteristic impedance of the LC
        {
            const double z0 = logMap (clampd (q.bandwidth, 0.0, 10.0) / 10.0, 20000.0, 1200.0) * tol ("pq.z0", 0.05);
            const double l = z0 / (constants::twoPi * fh), cc = 1.0 / (constants::twoPi * fh * z0);
            const double coil = constants::twoPi * fh * l / 30.0;  // coil Q = 30
            double rb = 1e9;
            if (hb > 0.01)
            {
                const double g = std::min (g0 * dbToGain (hb), 0.55);
                const double zser = zsh0 / g - zsh0 - rSrc;
                rb = std::max (zser * rSer / std::max (rSer - zser, 1.0) - coil, 1.0);
            }
            net.setValue (eRhb, rb + coil);
            lNominal = l * tol ("pq.l", 0.05);
            net.setValue (eLhb, lNominal);
            net.setValue (eChb, cc * tol ("pq.chb", 0.05));
            net.setWarp (eLhb, fh);
            net.setWarp (eChb, fh);
        }
        // HF atten: shunt R + C at the output node
        {
            double rha = 1e9;
            if (ha > 0.01)
            {
                const double g = dbToGain (-ha);
                rha = std::max (zsh0 * g / (1.0 - g), 1.0);
            }
            const double rth = (rSrc + rSer) * zsh0 / (rSrc + rSer + zsh0);
            net.setValue (eRha, rha);
            net.setValue (eCha, 3.0 / (constants::twoPi * fa * (std::min (rha, 1e5) + rth)) * tol ("pq.cha", 0.10));
            net.setWarp (eCha, fa);
        }
        isat = logMap (c.transformer, 0.045, 0.006);   // HF inductor core size follows TRANSFORMER
        StageControls mc = c;
        mc.zSource = 0.0;           // the makeup tube is driven by the network
        makeup.configure (mc);
    }

    void reset() override
    {
        net.reset();
        makeup.reset();
        iEnv = 0.0;
        counter = 0;
        net.setValue (eLhb, lNominal);
        activity = 0.0;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        net.process (v);
        const double out = net.nodeVoltage (nOut) / g0;
        // quasi-static inductor core saturation (updated every 16 samples)
        const double i = std::abs (net.elementCurrent (eLhb));
        iEnv = std::max (i, iEnv * envCoeff);
        if (++counter >= 16)
        {
            counter = 0;
            const double l = lNominal / std::sqrt (1.0 + (iEnv / isat) * (iEnv / isat));
            if (std::abs (l - net.value (eLhb)) > 0.003 * lNominal)
                net.setValue (eLhb, l);
        }
        trackActivity (1.0 - net.value (eLhb) / lNominal + makeup.activity);
        return makeup.process (out, env);
    }

    double supplyPower() const noexcept override { return makeup.supplyPower(); }
    double quiescentPower() const noexcept override { return makeup.quiescentPower(); }
    double dissipation() const noexcept override { return makeup.dissipation(); }
    RailType rail() const noexcept override { return RailType::TubeHT; }
    NoiseSpec noise() const noexcept override { return makeup.noise(); }
    std::string operatingPoint() const override
    {
        return "tłumienie sieci " + std::to_string (gainToDb (g0)).substr (0, 6) + " dB, cewka HF " + std::to_string (net.value (eLhb) * 1000.0).substr (0, 6)
               + " mH, wzmacniacz " + makeup.operatingPoint();
    }

    // exact analog magnitude of the network (for tests / lab), relative to the flat loss
    double networkResponseDb (double hz) const { return gainToDb (net.magnitudeAt (hz, nOut) / g0); }

private:
    void build()
    {
        net = LinearCircuitRT();
        nIn = net.addNode(); nA = net.addNode(); nOut = net.addNode();
        nH1 = net.addNode(); nH2 = net.addNode(); nB = net.addNode(); nC = net.addNode();
        net.setInput (nIn, rSrc);
        using K = LinearCircuitRT::Kind;
        net.add (K::R, nIn, nA, rSer);
        eRhb = net.add (K::R, nIn, nH1, 1e9);
        eLhb = net.add (K::L, nH1, nH2, 0.1);
        eChb = net.add (K::C, nH2, nA, 1e-9);
        eRla = net.add (K::R, nA, nOut, 1e-3);
        eCla = net.add (K::C, nA, nOut, 1e-6);
        net.add (K::R, nOut, nB, rSh);
        eRlb = net.add (K::R, nB, LinearCircuitRT::kGround, 1e-3);
        eClb = net.add (K::C, nB, LinearCircuitRT::kGround, 1e-6);
        eRha = net.add (K::R, nOut, nC, 1e9);
        eCha = net.add (K::C, nC, LinearCircuitRT::kGround, 1e-9);
        net.add (K::R, nOut, LinearCircuitRT::kGround, rLoad);
    }

    LinearCircuitRT net;
    TubeStage makeup;
    int nIn = 0, nA = 0, nOut = 0, nH1 = 0, nH2 = 0, nB = 0, nC = 0;
    int eRhb = 0, eLhb = 0, eChb = 0, eRla = 0, eCla = 0, eRlb = 0, eClb = 0, eRha = 0, eCha = 0;
    const double rSrc = 600.0, rSer = 10e3, rSh = 1e3, rLoad = 10e3;
    const double rSrcIn = 600.0;   // input impedance presented to the previous device (input transformer)
    double g0 = 0.079, lNominal = 0.1, isat = 0.02, iEnv = 0.0, envCoeff = 0.999;
    int counter = 0;
};

//==============================================================================
class ConsoleEqStage : public Stage
{
public:
    double inputImpedance (double) const noexcept override { return 10e3; }
    double outputImpedance (double z) const noexcept override { return outAmp.outputImpedance (z); }

    ConsoleEqStage() : inAmp (models::opAmpConsole(), 16.0, 1.0), outAmp (models::opAmpConsole(), 16.0, 1.0) {}

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.08 * fs));
        inAmp.prepare (fsOs);
        outAmp.prepare (fsOs);
        configure (StageControls());
        reset();
    }

    void configure (const StageControls& c) override
    {
        const auto& q = c.ceq;
        auto tol = [&] (const char* nm, double t) { return ToleranceDraw::make (c.seed, nm, c.channel).factor (t, c.randomization, c.mismatch); };
        hpfOn = q.hpf > 12.0;
        if (hpfOn) hpf.highPass (fs, q.hpf * tol ("cq.hpf", 0.05), 0.707); else hpf.setIdentity();
        // proportional Q: the bells narrow as they are boosted or cut (gyrator networks in feedback)
        auto propQ = [] (double qk, double g) { return qk * (0.45 + 0.55 * std::min (std::abs (g), 15.0) / 15.0); };
        low.lowShelf (fs, q.lowFreq * tol ("cq.lf", 0.05), 0.6, q.lowGain);
        lmf.peaking (fs, q.lmfFreq * tol ("cq.lmf", 0.05), propQ (q.lmfQ, q.lmfGain), q.lmfGain);
        hmf.peaking (fs, q.hmfFreq * tol ("cq.hmf", 0.05), propQ (q.hmfQ, q.hmfGain), q.hmfGain);
        high.highShelf (fs, q.highFreq * tol ("cq.hf", 0.05), 0.6, q.highGain);
        StageControls ac = c;
        ac.harmonics = 0.25;   // the EQ amplifiers run at modest gain (more loop gain, cleaner)
        ac.zSource = 0.0;
        StageControls ai = ac;
        ai.zLoad = 0.0;        // internal: the filter network
        inAmp.configure (ai);
        outAmp.configure (ac);
    }

    void reset() override
    {
        hpf.reset(); low.reset(); lmf.reset(); hmf.reset(); high.reset();
        inAmp.reset(); outAmp.reset();
        activity = 0.0;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        double x = inAmp.process (v, env);
        x = hpf.process (x);
        x = low.process (x);
        x = lmf.process (x);
        x = hmf.process (x);
        x = high.process (x);
        x = outAmp.process (x, env);
        trackActivity (0.5 * (inAmp.activity + outAmp.activity));
        return x;
    }

    double supplyPower() const noexcept override { return inAmp.supplyPower() + outAmp.supplyPower(); }
    double quiescentPower() const noexcept override { return inAmp.quiescentPower() + outAmp.quiescentPower(); }
    RailType rail() const noexcept override { return RailType::OpAmp; }
    NoiseSpec noise() const noexcept override { return inAmp.noise(); }
    std::string operatingPoint() const override { return "korektor konsolowy, wzmacniacze: " + inAmp.operatingPoint(); }

    double designResponseDb (double hz) const
    {
        auto r = low.response (hz, fs) * lmf.response (hz, fs) * hmf.response (hz, fs) * high.response (hz, fs);
        if (hpfOn) r *= hpf.response (hz, fs);
        return gainToDb (std::abs (r));
    }

private:
    OpAmpStage inAmp, outAmp;
    Biquad hpf, low, lmf, hmf, high;
    bool hpfOn = false;
};

} // namespace mateo::engine
