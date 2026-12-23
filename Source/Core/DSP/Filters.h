// Mateo Engineering Studio Pro - basic DSP building blocks (double precision)
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../Common/MathUtil.h"
#include <vector>

namespace mateo::dsp
{

// Topology-preserving one-pole (bilinear, prewarped). Gives LP, HP and AP outputs.
class OnePole
{
public:
    void setCutoff (double hz, double fs) noexcept
    {
        const double fc = clampd (hz, 0.01, 0.49 * fs);
        const double g = std::tan (constants::pi * fc / fs);
        G = g / (1.0 + g);
    }
    void reset (double v = 0.0) noexcept { s = v; }
    double lowpass (double x) noexcept
    {
        const double v = (x - s) * G;
        const double y = v + s;
        s = y + v;
        return y;
    }
    double highpass (double x) noexcept { return x - lowpass (x); }
    double allpass (double x) noexcept { return 2.0 * lowpass (x) - x; }
    double state() const noexcept { return s; }

private:
    double G = 0.5, s = 0.0;
};

// Topology-preserving state variable filter (Zavalishin). Used for transformer HF resonance.
class Svf
{
public:
    void set (double hz, double q, double fs) noexcept
    {
        const double fc = clampd (hz, 1.0, 0.49 * fs);
        g = std::tan (constants::pi * fc / fs);
        k = 1.0 / std::max (q, 0.05);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = 0.0; }
    double lowpass (double x) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v2;
    }

private:
    double g = 0.1, k = 1.4, a1 = 0.0, a2 = 0.0, a3 = 0.0, ic1 = 0.0, ic2 = 0.0;
};

class DcBlocker
{
public:
    void prepare (double fs, double hz = 5.0) noexcept { R = std::exp (-constants::twoPi * hz / fs); }
    void reset() noexcept { x1 = y1 = 0.0; }
    double process (double x) noexcept
    {
        const double y = x - x1 + R * y1;
        x1 = x;
        y1 = flushDenormal (y);
        return y;
    }

private:
    double R = 0.9995, x1 = 0.0, y1 = 0.0;
};

// Exponential parameter smoother
class Smoother
{
public:
    void prepare (double fs, double ms) noexcept { coeff = std::exp (-1.0 / (0.001 * ms * fs)); }
    void setTarget (double t) noexcept { target = t; }
    void snap (double v) noexcept { value = target = v; }
    double next() noexcept
    {
        value = target + coeff * (value - target);
        return value;
    }
    double current() const noexcept { return value; }
    double getTarget() const noexcept { return target; }

private:
    double coeff = 0.99, value = 0.0, target = 0.0;
};

// Integer delay line (latency compensation of the dry path)
class DelayLine
{
public:
    void prepare (int maxDelay)
    {
        buf.assign (static_cast<size_t> (std::max (1, maxDelay + 1)), 0.0);
        pos = 0;
    }
    void setDelay (int d) noexcept { delay = std::clamp (d, 0, static_cast<int> (buf.size()) - 1); }
    void reset() noexcept { std::fill (buf.begin(), buf.end(), 0.0); }
    void fill (double v) noexcept { std::fill (buf.begin(), buf.end(), v); }
    double process (double x) noexcept
    {
        if (delay == 0) return x;
        buf[static_cast<size_t> (pos)] = x;
        int r = pos - delay;
        if (r < 0) r += static_cast<int> (buf.size());
        pos = (pos + 1) % static_cast<int> (buf.size());
        return buf[static_cast<size_t> (r)];
    }
    int getDelay() const noexcept { return delay; }

private:
    std::vector<double> buf;
    int pos = 0, delay = 0;
};

// Pink (1/f) noise with analytic calibration: sum of Lorentzians spaced one decade apart.
// Output density ~ density1k^2 * 1000/f  [V^2/Hz] when scaled by the caller.
class FlickerNoise
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        const double corners[5] = { 1.0, 10.0, 100.0, 1000.0, 10000.0 };
        for (int i = 0; i < 5; ++i)
        {
            const double fc = std::min (corners[i], 0.45 * fs);
            poles[i].setCutoff (fc, fs);
            // Lorentzian DC density A_i = c / f_i with c = 1000 / 0.682 for unit density at 1 kHz
            const double c = 1000.0 / 0.682;
            const double ai = c / corners[i];
            sigma[i] = std::sqrt (ai * fs * 0.5);
        }
    }
    // white: array of 5 independent unit gaussians
    double process (const double* white) noexcept
    {
        double s = 0.0;
        for (int i = 0; i < 5; ++i)
            s += poles[i].lowpass (sigma[i] * white[i]);
        return s; // unit density (1 V/sqrt(Hz)) at 1 kHz
    }
    void reset() noexcept { for (auto& p : poles) p.reset(); }

private:
    OnePole poles[5];
    double sigma[5] {};
    double sampleRate = 48000.0;
};

} // namespace mateo::dsp
