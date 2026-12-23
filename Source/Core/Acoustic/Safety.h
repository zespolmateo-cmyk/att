// Mateo Infinity Pro - speaker and hearing safety during acoustic measurements:
//   * pink noise for the level check (and a low-pass for subwoofers: no treble into a sub),
//   * a level ramp that starts quietly and stops at the target level or at the output ceiling,
//   * a monitor of the microphone that stops everything on overload or on too much SPL.
// All of it runs on the audio thread without allocation.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../DSP/Biquad.h"

#include <cmath>
#include <cstdint>

namespace mateo::acoustic
{

class PinkNoise
{
public:
    void prepare (double fs, std::uint32_t seed, double lowPassHz = 0.0)
    {
        state = seed != 0 ? seed : 1u;
        for (auto& v : b) v = 0.0;
        lpOn = lowPassHz > 0.0;
        if (lpOn)
        {
            lp[0].set (dsp::rbj::design (dsp::rbj::Type::LowPass, lowPassHz, 0.5412, 0.0, fs));
            lp[1].set (dsp::rbj::design (dsp::rbj::Type::LowPass, lowPassHz, 1.3066, 0.0, fs));
        }
        // unit RMS: measure ten seconds once
        scale = 1.0;
        double e = 0.0;
        const int n = static_cast<int> (10.0 * fs);
        for (int i = 0; i < n; ++i) { const double x = raw(); e += x * x; }
        scale = 1.0 / std::sqrt (std::max (e / n, 1e-20));
        state = seed != 0 ? seed : 1u;
        for (auto& v : b) v = 0.0;
        lp[0].reset();
        lp[1].reset();
    }
    double next (double rms) noexcept { return raw() * scale * rms; }

private:
    double white() noexcept
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return (state * 2.3283064365386963e-10) * 2.0 - 1.0;
    }
    double raw() noexcept
    {
        const double w = white();
        b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
        b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
        double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
        b[6] = w * 0.115926;
        if (lpOn) p = lp[1].process (lp[0].process (p));
        return p;
    }
    std::uint32_t state = 1u;
    double b[7] {};
    double scale = 1.0;
    bool lpOn = false;
    dsp::Biquad lp[2];
};

// level check: the output level rises from quiet until the microphone reaches the target
class LevelRamp
{
public:
    enum class State { Ramping, Reached, AtCeiling };

    void start (double startDbfs, double ceilingDbfs, double target, double dbPerSecond = 6.0) noexcept
    {
        levelDb = std::min (startDbfs, ceilingDbfs);
        ceiling = ceilingDbfs;
        targetDb = target;
        rate = dbPerSecond;
        st = State::Ramping;
    }
    // measured: slow level of the microphone on the same scale as the target (dB SPL or dBFS)
    double advance (double seconds, double measured) noexcept
    {
        if (st != State::Ramping) return levelDb;
        if (measured >= targetDb)
        {
            levelDb -= std::max (0.0, measured - targetDb);    // take back the overshoot of the slow meter
            st = State::Reached;
            return levelDb;
        }
        levelDb += rate * seconds;
        if (levelDb >= ceiling) { levelDb = ceiling; st = State::AtCeiling; }
        return levelDb;
    }
    State state() const noexcept { return st; }
    double level() const noexcept { return levelDb; }

private:
    double levelDb = -60.0, ceiling = -20.0, targetDb = 75.0, rate = 6.0;
    State st = State::Ramping;
};

class SafetyMonitor
{
public:
    enum Reason { Ok = 0, Overload = 1, TooLoud = 2 };

    void prepare (double fs) noexcept
    {
        fast = std::exp (-1.0 / (0.125 * fs));
        slow = std::exp (-1.0 / (1.0 * fs));
        reset();
    }
    void reset() noexcept { msFast = msSlow = 0.0; peak = 0.0; }
    // limit: calibrated -> maximum SPL plus margin; otherwise maximum RMS of the input in dBFS
    void setLimit (bool calibrated, double offsetDb, double maxLevel) noexcept { cal = calibrated; k = offsetDb; limit = maxLevel; }
    Reason process (const float* x, int n) noexcept
    {
        Reason r = Ok;
        for (int i = 0; i < n; ++i)
        {
            const double v = x[i];
            msFast = fast * msFast + (1.0 - fast) * v * v;
            msSlow = slow * msSlow + (1.0 - slow) * v * v;
            peak = std::max (peak, std::abs (v));
            if (std::abs (v) >= 0.98) r = Overload;
        }
        if (r == Ok && levelFast() > limit) r = TooLoud;
        return r;
    }
    double levelFast() const noexcept { return toLevel (msFast); }
    double levelSlow() const noexcept { return toLevel (msSlow); }
    double peakDbfs() const noexcept { return peak > 0.0 ? 20.0 * std::log10 (peak) : -200.0; }

private:
    double toLevel (double ms) const noexcept { return 10.0 * std::log10 (std::max (ms, 1e-20)) + (cal ? k : 0.0); }
    double fast = 0.999, slow = 0.9999, msFast = 0.0, msSlow = 0.0, peak = 0.0;
    bool cal = false;
    double k = 0.0, limit = 0.0;
};

} // namespace mateo::acoustic
