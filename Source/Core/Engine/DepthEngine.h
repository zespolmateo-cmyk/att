// Mateo Engineering Studio Pro - Analog Depth Engine
// No reverb, no widening. Depth is built from what real analog channels do to a stereo signal:
//  * a varactor-loaded node per channel: its RC corner moves with the instantaneous voltage
//    (asymmetric junction under reverse bias) -> amplitude dependent phase, mild intermodulation
//  * L/R component differences of that node (seeded tolerances, scaled by DEPTH and mismatch)
//  * capacitive crosstalk between channels (rises 6 dB/oct, 90 degree bleed)
//  * common ground impedance crosstalk modulated by the return current (dynamic crosstalk)
// All interchannel differences are small and bounded, so the mono sum stays safe.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly
#include <cstdint>   // GCC 15: no longer included indirectly

#include "../Common/MathUtil.h"
#include "../Common/Random.h"
#include "../DSP/Filters.h"
#include "Environment.h"

namespace mateo::engine
{

class DepthEngine
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        reset();
    }

    void configure (double depth, double phase, double crosstalk, double mismatch, double randomization, std::uint64_t seed, bool monoSafe)
    {
        depthAmt = clampd (depth, 0.0, 1.0);
        active = depthAmt > 1e-4;
        // node corner: 80 kHz (barely there) down to 28 kHz at full depth; PHASE moves it lower
        const double base = logMap (depthAmt, 80000.0, 28000.0) / logMap (phase, 0.85, 1.25);
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto d = ToleranceDraw::make (seed, "depth.node", ch);
            const double spread = monoSafe ? 0.0 : (0.04 + 0.16 * depthAmt) * mismatch;
            f0[ch] = base * (1.0 + 0.05 * randomization * d.common + spread * d.channel);
        }
        sensitivity = 0.5 * depthAmt;       // junction grading exponent in use
        nodeGain = 0.1;                      // node sits 20 dB below line level

        // capacitive crosstalk: time constant R_node * C_parasitic
        ctActive = crosstalk > 1e-4;
        const double tau = logMap (crosstalk, 2e-11, 5e-7);
        const double fHp = std::min (40000.0, 0.4 * fs);
        hpCorner = fHp;
        capGain = constants::twoPi * fHp * tau;
        for (auto& h : hp) h.setCutoff (fHp, fs);
        gndGain = logMap (crosstalk, 1e-6, 2.5e-3);
    }

    void reset()
    {
        for (auto& s : lpState) s = 0.0;
        for (auto& h : hp) h.reset();
    }

    void process (double& l, double& r) noexcept
    {
        if (active)
        {
            l = varactorNode (0, l);
            r = varactorNode (1, r);
        }
        if (ctActive)
        {
            const double bleedToL = capGain * hp[1].highpass (r);
            const double bleedToR = capGain * hp[0].highpass (l);
            // ground return current modulates the common-impedance bleed
            const double ret = 1.0 + 0.5 * (std::abs (l) + std::abs (r)) / 8.7;
            const double gl = gndGain * ret;
            const double nl = l + bleedToL + gl * r;
            const double nr = r + bleedToR + gl * l;
            l = nl; r = nr;
        }
    }

    double cornerHz (int ch) const noexcept { return f0[ch]; }

private:
    double varactorNode (int ch, double x) noexcept
    {
        // C(v) = C0 (1 + (Vb + v)/Vj)^-m, normalised to the bias point -> fc follows 1/C
        const double vb = 2.0, vj = 0.7;
        const double v = clampd (x * nodeGain, -vb + 0.05, 50.0);
        // (1 + y)^s with y = v / (Vj + Vb): Pade [1/1] approximation, monotonic, positive
        const double yv = v / (vj + vb);
        const double ratio = 1.0 + sensitivity * yv / (1.0 + 0.5 * (1.0 - sensitivity) * yv);
        const double fc = std::min (f0[ch] * ratio, 0.45 * fs);
        const double w = constants::pi * fc / fs;
        const double w2 = w * w;
        const double g = w < 1.25 ? w * (15.0 - w2) / (15.0 - 6.0 * w2) : std::tan (w);
        const double G = g / (1.0 + g);
        const double vv = (x - lpState[ch]) * G;
        const double y = vv + lpState[ch];
        lpState[ch] = flushDenormal (y + vv);
        return y;
    }

    double fs = 96000.0;
    bool active = false, ctActive = false;
    double depthAmt = 0.0, sensitivity = 0.0, nodeGain = 0.25;
    double f0[2] { 40000.0, 40000.0 };
    double lpState[2] { 0.0, 0.0 };
    double capGain = 0.0, gndGain = 0.0, hpCorner = 40000.0;
    dsp::OnePole hp[2];
};

} // namespace mateo::engine
