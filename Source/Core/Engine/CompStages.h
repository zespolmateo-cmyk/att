// Mateo Engineering Studio Pro - compressors (Etap 2)
// Four gain-control physics, each with its own detector topology:
//  VCA      feed-forward RMS detector, log-domain gain computer with a soft knee, exponential
//           transistor gain cell (VCA): tiny even-order distortion and control feedthrough that
//           grow with gain reduction; console op-amp makeup amplifier.
//  OPTO     feedback detector driving an electroluminescent panel; a CdS photoresistor with a fast
//           and a slow conductance pool and light memory: release slows down after long or heavy
//           compression (program dependent). No ratio: the curve comes from the cell. Tube makeup.
//  FET      feedback peak detector, a JFET used as a voltage-controlled shunt resistor (Shichman-
//           Hodges model shared with the circuit lab) with the classic drain-to-gate linearisation;
//           the signal itself modulates the channel -> FET distortion. "ALL" mode (ratio > 20)
//           weakens the linearisation and lowers the knee. Discrete class-A makeup amplifier.
//  VARI-MU  feedback rectifier + RC timing network moving the grid bias of a push-pull pair of
//           remote-cutoff tubes. Gain follows the tube's transconductance, so the ratio grows with
//           level by itself; push-pull cancels even harmonics unless the pair is mismatched.
// Detectors can be stereo-linked; the sidechain has a high-pass filter; MIX gives parallel compression.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "Stages.h"

namespace mateo::engine
{

class CompressorStage : public Stage
{
public:
    enum class Kind { Vca, Opto, Fet, VariMu };

    explicit CompressorStage (Kind k)
        : kind (k),
          amp { std::make_unique<OpAmpStage> (k == Kind::Fet ? models::opAmpDiscreteClassA() : models::opAmpConsole(), k == Kind::Fet ? 24.0 : 16.0, k == Kind::Fet ? 0.86 : 1.0),
                std::make_unique<OpAmpStage> (k == Kind::Fet ? models::opAmpDiscreteClassA() : models::opAmpConsole(), k == Kind::Fet ? 24.0 : 16.0, k == Kind::Fet ? 0.86 : 1.0) },
          tube { std::make_unique<TubeStage> (models::triode12AU7()), std::make_unique<TubeStage> (models::triode12AU7()) }
    {}

    bool isStereo() const noexcept override { return true; }
    RailType rail() const noexcept override { return (kind == Kind::Opto || kind == Kind::VariMu) ? RailType::TubeHT : RailType::OpAmp; }
    double inputImpedance (double) const noexcept override { return (kind == Kind::VariMu || kind == Kind::Opto) ? 600.0 : 10e3; }
    double outputImpedance (double z) const noexcept override
    {
        if (kind == Kind::Opto || kind == Kind::VariMu) return 600.0;   // tube units with output transformers
        return amp[0]->outputImpedance (z);
    }

    void prepare (double fsOs) override
    {
        setRate (fsOs);
        activityCoeff = 1.0 - std::exp (-1.0 / (0.05 * fs));
        for (int c = 0; c < 2; ++c) { amp[c]->prepare (fsOs); tube[c]->prepare (fsOs); }
        configure (StageControls());
        reset();
    }

    void configure (const StageControls& c) override
    {
        cc = c.comp;
        for (int ch = 0; ch < 2; ++ch)
        {
            StageControls sc = c;
            sc.channel = ch;
            sc.harmonics = 0.3;
            sc.zSource = 0.0;   // makeup amplifiers are driven by the gain cell
            amp[ch]->configure (sc);
            tube[ch]->configure (sc);
            scHp[ch].setCutoff (std::max (cc.scHpf, 10.0), fs);
            const auto d = ToleranceDraw::make (c.seed, "comp.cell", ch);
            cellMismatch[ch] = d.factor (0.04, c.randomization, c.mismatch) - 1.0;   // +-4 % between halves / channels
        }
        makeup = dbToGain (cc.makeupDb);
        thresholdLin = cc.voltsFS * dbToGain (cc.threshold);
        // feedback detectors (opto, vari-mu) need a finite attack to keep the loop stable
        const double minAttack = (kind == Kind::VariMu) ? 0.2 : 0.0;
        attackCoeff = coeff (std::max (cc.attackMs, minAttack) * 0.001);
        releaseCoeff = coeff (cc.releaseMs * 0.001);
        autoRelease = cc.releaseMs >= 2500.0;
        rmsCoeff = coeff (0.004);
        fetAll = cc.ratio > 20.0;
    }

    void reset() override
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            amp[ch]->reset(); tube[ch]->reset(); scHp[ch].reset();
            gr[ch] = 0.0; rms[ch] = 0.0; slowGr[ch] = 0.0; lastOut[ch] = 0.0;
            g1[ch] = g2[ch] = light[ch] = memory[ch] = 0.0;
            vsc[ch] = vscSlow[ch] = 0.0; fetV[ch] = 0.0; vgs[ch] = -2.5; cvPrev[ch] = 0.0;
        }
        activity = 0.0;
        meterGr = 0.0;
    }

    double process (double v, const StageEnv&) noexcept override { return v; } // stereo stage: see processStereo

    void processStereo (double* l, double* r, int n, const double* railOs) noexcept override
    {
        double* buf[2] = { l, r };
        StageEnv env;
        double peakGr = 0.0;
        for (int i = 0; i < n; ++i)
        {
            env.rail = railOs != nullptr ? railOs[i] : 1.0;
            const double in[2] = { buf[0][i], buf[1][i] };

            // ---- detector level (feed-forward types look at the input, feedback types at the output)
            double det[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const double src = (kind == Kind::Vca || kind == Kind::Fet) ? in[ch] : lastOut[ch];
                det[ch] = scHp[ch].highpass (src);
            }

            double gain[2];
            switch (kind)
            {
                case Kind::Vca:    vcaControl (det, gain); break;
                case Kind::Opto:   optoControl (det, gain); break;
                case Kind::Fet:    fetControl (det, gain); break;
                case Kind::VariMu: variMuControl (det, gain); break;
            }

            for (int ch = 0; ch < 2; ++ch)
            {
                double y = cell (ch, in[ch], gain[ch]);
                y *= makeup;
                if (kind == Kind::Opto) y = tube[ch]->process (y, env);
                else if (kind == Kind::Vca || kind == Kind::Fet) y = amp[ch]->process (y, env);
                lastOut[ch] = y;
                buf[ch][i] = in[ch] + cc.mix * (y - in[ch]);
                peakGr = std::max (peakGr, -gainToDb (std::max (gain[ch], 1e-6)));
            }
        }
        meterGr = peakGr;
        trackActivity (peakGr / 20.0);
        // supply: makeup amplifiers, EL panel driver, vari-mu plate current
        double p = 0.0;
        if (kind == Kind::Opto) p = tube[0]->supplyPower() + tube[1]->supplyPower() + 0.4 * (light[0] + light[1]);
        else if (kind == Kind::VariMu) p = 250.0 * (plateCurrent[0] + plateCurrent[1]);
        else p = amp[0]->supplyPower() + amp[1]->supplyPower();
        power = p;
    }

    double supplyPower() const noexcept override { return power; }
    double quiescentPower() const noexcept override
    {
        if (kind == Kind::Opto) return tube[0]->quiescentPower() * 2.0;
        if (kind == Kind::VariMu) return 250.0 * 2.0 * kI0 * kVs * softplus (kVb0 / kVs);
        return amp[0]->quiescentPower() * 2.0;
    }
    double gainReductionDb() const noexcept { return meterGr; }
    std::string operatingPoint() const override
    {
        static const char* names[] = { "VCA (wykładnicze ogniwo tranzystorowe)", "OPTO (panel EL + fotorezystor CdS)", "FET (JFET jako rezystor sterowany)", "VARI-MU (lampy remote-cutoff push-pull)" };
        return std::string (names[static_cast<int> (kind)]) + "  redukcja " + std::to_string (meterGr).substr (0, 5) + " dB";
    }

private:
    double coeff (double seconds) const noexcept { return 1.0 - std::exp (-1.0 / (std::max (seconds, 1e-6) * fs)); }

    // soft-knee static curve in dB (over = level above threshold)
    static double curve (double overDb, double ratio, double knee) noexcept
    {
        const double slope = 1.0 - 1.0 / std::max (ratio, 1.0);
        if (overDb <= -0.5 * knee) return 0.0;
        if (overDb >= 0.5 * knee) return overDb * slope;
        const double t = overDb + 0.5 * knee;
        return slope * t * t / (2.0 * knee);
    }

    void ballistics (int ch, double target, double att, double rel) noexcept
    {
        if (target > gr[ch]) gr[ch] += (target - gr[ch]) * att;
        else
        {
            double rc = rel;
            if (autoRelease)
            {
                // program dependent: short peaks release fast, sustained reduction releases slowly
                slowGr[ch] += (gr[ch] - slowGr[ch]) * coeff (2.0);
                const double sustained = clampd (slowGr[ch] / std::max (gr[ch], 0.5), 0.0, 1.0);
                rc = coeff (0.1 + 1.1 * sustained);
            }
            gr[ch] += (target - gr[ch]) * rc;
        }
    }

    // ---------------- VCA
    void vcaControl (const double* det, double* gain) noexcept
    {
        double lvl[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            rms[ch] += (det[ch] * det[ch] - rms[ch]) * rmsCoeff;
            lvl[ch] = gainToDb (std::sqrt (std::max (rms[ch], 1e-20)) * 1.4142 / thresholdLin);
        }
        if (cc.link) lvl[0] = lvl[1] = std::max (lvl[0], lvl[1]);
        for (int ch = 0; ch < 2; ++ch)
        {
            ballistics (ch, curve (lvl[ch], cc.ratio, 6.0), attackCoeff, releaseCoeff);
            gain[ch] = dbToGain (-gr[ch]);
        }
    }

    // ---------------- OPTO (T4-style cell)
    void optoControl (const double* det, double* gain) noexcept
    {
        const bool limit = cc.ratio > 8.0;
        const double scGain = limit ? 1.6 : 1.0;
        double drive[2];
        for (int ch = 0; ch < 2; ++ch) drive[ch] = std::abs (det[ch]) / thresholdLin * scGain;
        if (cc.link) drive[0] = drive[1] = std::max (drive[0], drive[1]);
        const double aLight = coeff (0.001), rLight = coeff (0.012);
        for (int ch = 0; ch < 2; ++ch)
        {
            // EL panel: fast rise, phosphor persistence on decay
            const double tgt = std::max (0.0, drive[ch] - 0.3);
            light[ch] += (tgt - light[ch]) * (tgt > light[ch] ? aLight : rLight);
            // light memory: long exposure makes the cell slow to recover
            memory[ch] += ((light[ch] > 0.4 ? 1.0 : 0.0) - memory[ch]) * coeff (light[ch] > 0.4 ? 6.0 : 25.0);
            const double gt = (limit ? 10.0 : 3.5) * std::pow (light[ch], 0.8) * (1.0 + cellMismatch[ch]);
            const double w = 0.45;
            const double t1 = gt * (1.0 - w), t2 = gt * w;
            g1[ch] += (t1 - g1[ch]) * (t1 > g1[ch] ? coeff (0.010) : coeff (0.060));
            g2[ch] += (t2 - g2[ch]) * (t2 > g2[ch] ? coeff (0.8) : coeff (0.5 + 3.0 * memory[ch]));
            // shunt photoresistor in a series/shunt divider (R_series * G normalised)
            gain[ch] = 1.0 / (1.0 + g1[ch] + g2[ch]);
        }
    }

    // ---------------- FET
    void fetControl (const double* det, double* gain) noexcept
    {
        double lvl[2];
        for (int ch = 0; ch < 2; ++ch) lvl[ch] = gainToDb (std::abs (det[ch]) / thresholdLin);
        if (cc.link) lvl[0] = lvl[1] = std::max (lvl[0], lvl[1]);
        const double ratio = fetAll ? 20.0 : cc.ratio;
        const double knee = fetAll ? 1.0 : 3.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            // peak detector; "all buttons" lowers the knee point and overshoots by 3 dB
            const double target = curve (lvl[ch] + (fetAll ? 3.0 : 0.0), ratio, knee);
            ballistics (ch, target, attackCoeff, releaseCoeff);
            // desired small-signal gain -> drain-source resistance -> gate voltage
            const double g = dbToGain (-gr[ch]);
            const double rds = kFetRs * g / std::max (1.0 - g, 1e-9);
            const double vov = 1.0 / (2.0 * kFetBeta * std::max (rds, 1.0));
            const double nv = 0.03;
            const double x = std::min (vov / nv, 30.0);
            vgs[ch] = kFetVto + nv * std::log (std::max (std::expm1 (x), 1e-30));
            gain[ch] = g;
        }
    }

    // ---------------- VARI-MU
    void variMuControl (const double* det, double* gain) noexcept
    {
        // rectifier with threshold, variable sidechain gain (ratio control) -> RC timing network
        double rect[2];
        const double kac = 0.6 + 0.25 * std::min (cc.ratio, 20.0);
        for (int ch = 0; ch < 2; ++ch) rect[ch] = std::max (0.0, std::abs (det[ch]) / thresholdLin * kac - kac * 0.8);
        if (cc.link) rect[0] = rect[1] = std::max (rect[0], rect[1]);
        for (int ch = 0; ch < 2; ++ch)
        {
            if (rect[ch] > vsc[ch]) vsc[ch] += (rect[ch] - vsc[ch]) * attackCoeff;
            else vsc[ch] += (rect[ch] - vsc[ch]) * (autoRelease ? coeff (0.3) : releaseCoeff);
            if (autoRelease)
            {
                if (rect[ch] > vscSlow[ch]) vscSlow[ch] += (rect[ch] - vscSlow[ch]) * coeff (1.5);
                else vscSlow[ch] += (rect[ch] - vscSlow[ch]) * coeff (10.0);
            }
            const double control = autoRelease ? std::max (vsc[ch], 0.6 * vscSlow[ch]) : vsc[ch];
            const double vb = kVb0 - 3.0 * control;
            // remote cutoff: gm follows sigmoid(Vb / Vs) -> exponential at strong negative bias
            gain[ch] = sigmoid (vb / kVs) / sigmoid (kVb0 / kVs);
            biasNow[ch] = vb;
        }
    }

    double cell (int ch, double x, double g) noexcept
    {
        switch (kind)
        {
            case Kind::Vca:
            {
                // exponential-pair VCA: even-order term from Vbe mismatch, grows with gain reduction
                const double eps = 0.0008 + 0.004 * std::abs (cellMismatch[ch]);
                const double xn = x / cc.voltsFS;
                const double cv = gr[ch];
                const double feed = 2e-4 * (cv - cvPrev[ch]) * cc.voltsFS;  // control feedthrough
                cvPrev[ch] = cv;
                return g * x * (1.0 + eps * (1.0 - g) * xn) + feed;
            }
            case Kind::Opto:
                return g * x; // CdS cell is (almost) linear; the colour comes from the tube makeup
            case Kind::Fet:
            {
                // JFET shunt: (vin - v)/Rs = Id(Vgs + k*v, v); signal at the FET is small (x * kIn)
                const double kIn = 0.002; // millivolts at the FET keep it in its linear (triode) region
                const double vin = x * kIn;
                // the drain-gate linearisation network has tolerances: each channel distorts slightly differently
                const double lin = (fetAll ? 0.25 : 0.5) * (1.0 + 0.5 * cellMismatch[ch]);
                models::JfetParams jp;
                jp.vto = kFetVto; jp.beta = kFetBeta; jp.lambda = 0.0;
                double v = fetV[ch];
                for (int it = 0; it < 4; ++it)
                {
                    const auto e = models::evalJfet (jp, vgs[ch] + lin * v, v);
                    const double f = (vin - v) / kFetRs - e.id;
                    const double df = -1.0 / kFetRs - (e.dIddVgs * lin + e.dIddVds);
                    const double dv = -f / df;
                    v += dv;
                    if (std::abs (dv) < 1e-10) break;
                }
                if (! std::isfinite (v)) v = vin * g;
                fetV[ch] = v;
                return v / kIn;
            }
            case Kind::VariMu:
            {
                // push-pull remote-cutoff pair, grids driven with +-a*x/2, mismatched halves
                const double a = 0.08;
                const double vb = biasNow[ch];
                const double m = cellMismatch[ch];
                auto I = [] (double v) { return kI0 * kVs * softplus (v / kVs); };
                const double i1 = (1.0 + m) * I (vb + 0.5 * a * x);
                const double i2 = (1.0 - m) * I (vb - 0.5 * a * x);
                const double i0 = (1.0 + m) * I (vb) - (1.0 - m) * I (vb); // static imbalance (thump) removed by the output transformer
                plateCurrent[ch] = 0.5 * (i1 + i2);
                const double gm0 = kI0 * sigmoid (kVb0 / kVs);
                return (i1 - i2 - i0) / (a * gm0);
            }
        }
        return x;
    }

    Kind kind;
    CompControls cc;
    std::unique_ptr<OpAmpStage> amp[2];
    std::unique_ptr<TubeStage> tube[2];
    dsp::OnePole scHp[2];
    double makeup = 1.0, thresholdLin = 1.0, attackCoeff = 0.01, releaseCoeff = 0.001, rmsCoeff = 0.01;
    bool autoRelease = false, fetAll = false;
    double gr[2] {}, rms[2] {}, slowGr[2] {}, lastOut[2] {}, cellMismatch[2] {};
    double g1[2] {}, g2[2] {}, light[2] {}, memory[2] {};
    double vsc[2] {}, vscSlow[2] {}, biasNow[2] { -2.0, -2.0 }, plateCurrent[2] {};
    double fetV[2] {}, vgs[2] { -2.5, -2.5 }, cvPrev[2] {};
    double meterGr = 0.0, power = 0.0;

    static constexpr double kFetRs = 2.2e3, kFetBeta = 10e-3, kFetVto = -2.5;
    static constexpr double kI0 = 1.0e-3, kVs = 4.0, kVb0 = -2.0;
};

} // namespace mateo::engine
