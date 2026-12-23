// Mateo Engineering Studio Pro - Analog Environment Engine
// Power supply (sag, ripple, filtering, regulation, recovery), shared power bus between
// plugin instances, thermal model, slow drift and component tolerance/aging draws.
// Everything that is "random" is seeded, so a given seed always gives the same unit.
#pragma once
#include <cstdint>   // GCC 15: no longer included indirectly

#include <algorithm>
#include "../Common/MathUtil.h"
#include "../Common/Random.h"
#include "../DSP/Filters.h"

#include <atomic>
#include <array>
#include <mutex>

namespace mateo::engine
{

//==============================================================================
// Power supply: transformer + rectifier + reservoir capacitor + RC filter (+ optional regulator).
// Average-value model for sag/recovery plus a rectifier ripple waveform that is filtered by the
// same RC network. The result is a normalized rail factor (1.0 = nominal loaded voltage).
struct PsuConfig
{
    double vNominal = 30.0;      // nominal loaded rail [V] (scaled per stage via rail factor)
    double vOpen = 33.0;         // unloaded rectified voltage
    double rSource = 4.0;        // transformer winding + rectifier effective resistance [ohm]
    double cReservoir = 4700e-6; // [F]
    double rFilter = 2.0;        // [ohm]
    double cFilter = 2200e-6;    // [F]
    bool regulated = false;
    double regDropout = 2.0;     // [V] headroom the regulator needs
    double regRejectionDb = 60.0;
    double quiescent = 0.060;    // idle draw of the unit itself (lamps, relays, bias) [A]
    double dropFraction = 0.06;  // designed DC drop at idle load (sag sensitivity), set by POWER SAG
    double rippleFraction = 0.01;// designed reservoir ripple (pp / Vopen) at idle load
};

// Size the supply for the idle current it has to deliver (like an engineer would):
// resistances give the designed drop, capacitors give the designed ripple.
inline void designPsu (PsuConfig& c, double idleCurrent, double mainsHz)
{
    const double i = std::max (idleCurrent, 1e-4);
    const double rTotal = c.dropFraction * c.vOpen / i;
    c.rSource = 0.3 * rTotal;
    c.rFilter = 0.7 * rTotal;
    c.cReservoir = i / (2.0 * mainsHz * c.rippleFraction * c.vOpen);
    c.cFilter = 2.0 * c.cReservoir;
}

class PowerSupply
{
public:
    void prepare (double sampleRate, const PsuConfig& c)
    {
        fs = sampleRate;
        cfg = c;
        reset();
    }

    void setConfig (const PsuConfig& c) { cfg = c; }
    const PsuConfig& config() const noexcept { return cfg; }

    void setMains (double hz) noexcept { mainsHz = hz; }
    void setOpenScale (double k) noexcept { openScale = k; }
    void setRippleScale (double s) noexcept { rippleScale = s; }

    void reset()
    {
        // settle to the quiescent operating point
        const double i = cfg.quiescent;
        vRes = cfg.vOpen - i * cfg.rSource;
        vOut = vRes - i * cfg.rFilter;
        phase = 0.0;
        rippleLp.reset();
        rippleLp.setCutoff (1.0 / (constants::twoPi * cfg.rFilter * cfg.cFilter), fs);
        nominalOut = vOut;
        if (cfg.regulated) nominalOut = cfg.vNominal;
        lastFactor = 1.0;
    }

    // advance one sample at the base rate with the total load current [A] referred to this rail
    double process (double loadCurrent) noexcept
    {
        const double dt = 1.0 / fs;
        const double iLoad = std::max (0.0, loadCurrent + cfg.quiescent);

        // average-value dynamics (implicit Euler, unconditionally stable)
        // reservoir: C dV/dt = (Vopen - V)/Rs - (V - Vout)/Rf
        // filter:    C dV/dt = (Vres - V)/Rf - I
        const double a = dt / cfg.cReservoir, b = dt / cfg.cFilter;
        const double gs = 1.0 / cfg.rSource, gf = 1.0 / cfg.rFilter;
        // solve 2x2 linear system
        const double m11 = 1.0 + a * (gs + gf), m12 = -a * gf;
        const double m21 = -b * gf,             m22 = 1.0 + b * gf;
        const double r1 = vRes + a * gs * cfg.vOpen * openScale;
        const double r2 = vOut - b * iLoad;
        const double det = m11 * m22 - m12 * m21;
        vRes = (r1 * m22 - m12 * r2) / det;
        vOut = (m11 * r2 - m21 * r1) / det;

        // rectifier ripple at 2x mains: fast recharge, slow linear discharge (asymmetric saw)
        phase += 2.0 * mainsHz * dt;
        if (phase >= 1.0) phase -= 1.0;
        const double duty = 0.82;
        const double saw = phase < duty ? 0.5 - phase / duty : -0.5 + (phase - duty) / (1.0 - duty);
        const double ripplePP = iLoad / (2.0 * mainsHz * cfg.cReservoir);
        const double ripple = rippleLp.lowpass (saw * ripplePP) * rippleScale;

        double v = vOut + ripple;
        if (cfg.regulated)
        {
            const double reject = dbToGain (-cfg.regRejectionDb);
            const double available = v - cfg.regDropout;
            const double reg = cfg.vNominal + ripple * reject;
            // smooth min(): regulation fails gracefully when the raw supply sags too far
            const double k = 0.25;
            v = 0.5 * (reg + available - std::sqrt ((reg - available) * (reg - available) + k * k));
        }
        lastFactor = v / nominalOut;
        lastVolts = v;
        lastPhase = phase;
        lastLoad = iLoad;
        return lastFactor;
    }

    double rectifierPhase() const noexcept { return lastPhase; }  // 0..1 within a half mains period
    double loadCurrent() const noexcept { return lastLoad; }

    // set the "nominal" (factor = 1) voltage to the steady state at the expected idle load
    void calibrateNominal (double idleLoad)
    {
        const double i = std::max (0.0, idleLoad) + cfg.quiescent;
        vRes = cfg.vOpen - i * cfg.rSource;
        vOut = vRes - i * cfg.rFilter;
        nominalOut = cfg.regulated ? cfg.vNominal : vOut;
        lastFactor = 1.0;
        lastVolts = nominalOut;
    }

    double factor() const noexcept { return lastFactor; }
    double volts() const noexcept { return lastVolts; }
    double nominalVolts() const noexcept { return nominalOut; }

private:
    PsuConfig cfg;
    double fs = 48000.0, mainsHz = 50.0, rippleScale = 1.0, openScale = 1.0;
    double vRes = 0.0, vOut = 0.0, phase = 0.0;
    double nominalOut = 1.0, lastFactor = 1.0, lastVolts = 0.0, lastPhase = 0.0, lastLoad = 0.0;
    dsp::OnePole rippleLp;
};

//==============================================================================
// Shared power bus: plugin instances in the same group draw from one virtual supply.
// Lock-free: each instance owns a slot and publishes its average load current per block.
class SharedPowerBus
{
public:
    static constexpr int kGroups = 4;
    static constexpr int kSlots = 64;
    static constexpr int kRails = 3;          // tube HT, class-A, op-amp
    static constexpr int kRing = 4096;        // audio crosstalk ring (mono, base rate)

    static SharedPowerBus& instance()
    {
        static SharedPowerBus bus;
        return bus;
    }

    int acquire (int group)
    {
        if (group < 0 || group >= kGroups) return -1;
        std::lock_guard<std::mutex> lock (mtx);
        for (int i = 0; i < kSlots; ++i)
        {
            auto& s = slot (group, i);
            if (! s.used)
            {
                s.used = true;
                for (int r = 0; r < kRails; ++r) { s.power[r].store (0.0); s.idle[r].store (0.0); }
                s.active.store (false);
                s.writePos.store (0);
                return i;
            }
        }
        return -1;
    }

    void release (int group, int index)
    {
        if (group < 0 || group >= kGroups || index < 0 || index >= kSlots) return;
        std::lock_guard<std::mutex> lock (mtx);
        auto& s = slot (group, index);
        s.used = false;
        s.active.store (false);
        for (int r = 0; r < kRails; ++r) { s.power[r].store (0.0); s.idle[r].store (0.0); }
    }

    // average power [W] per rail and idle (design) power per rail of one instance
    void publish (int group, int index, const double* watts, const double* idleWatts) noexcept
    {
        if (group < 0 || index < 0) return;
        auto& s = slot (group, index);
        for (int r = 0; r < kRails; ++r)
        {
            s.power[r].store (watts[r], std::memory_order_relaxed);
            s.idle[r].store (idleWatts[r], std::memory_order_relaxed);
        }
        s.active.store (true, std::memory_order_release);
    }

    // totals of all OTHER instances: returns the instance count
    int others (int group, int index, double* watts, double* idleWatts) const noexcept
    {
        for (int r = 0; r < kRails; ++r) { watts[r] = 0.0; idleWatts[r] = 0.0; }
        if (group < 0) return 0;
        int count = 0;
        for (int i = 0; i < kSlots; ++i)
        {
            if (i == index) continue;
            const auto& s = slot (group, i);
            if (! s.active.load (std::memory_order_acquire)) continue;
            ++count;
            for (int r = 0; r < kRails; ++r)
            {
                watts[r] += s.power[r].load (std::memory_order_relaxed);
                idleWatts[r] += s.idle[r].load (std::memory_order_relaxed);
            }
        }
        return count;
    }

    // ---- audio crosstalk between tracks on the same bus (one block late, order dependent)
    void writeAudio (int group, int index, const double* mono, int n) noexcept
    {
        if (group < 0 || index < 0) return;
        auto& s = slot (group, index);
        int w = s.writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            s.ring[static_cast<size_t> (w)].store (static_cast<float> (mono[i]), std::memory_order_relaxed);
            w = (w + 1) & (kRing - 1);
        }
        s.writePos.store (w, std::memory_order_release);
    }

    // sum of the most recent n samples of every OTHER instance
    void readOthers (int group, int index, double* dst, int n) const noexcept
    {
        for (int i = 0; i < n; ++i) dst[i] = 0.0;
        if (group < 0) return;
        for (int k = 0; k < kSlots; ++k)
        {
            if (k == index) continue;
            const auto& s = slot (group, k);
            if (! s.active.load (std::memory_order_acquire)) continue;
            const int w = s.writePos.load (std::memory_order_acquire);
            const int start = (w - n) & (kRing - 1);
            for (int i = 0; i < n; ++i)
                dst[i] += s.ring[static_cast<size_t> ((start + i) & (kRing - 1))].load (std::memory_order_relaxed);
        }
    }

private:
    struct Slot
    {
        bool used = false;
        std::atomic<bool> active { false };
        std::atomic<double> power[kRails];
        std::atomic<double> idle[kRails];
        std::atomic<int> writePos { 0 };
        std::array<std::atomic<float>, kRing> ring;
    };

    SharedPowerBus()
    {
        for (auto& s : slots)
        {
            for (int r = 0; r < kRails; ++r) { s.power[r].store (0.0); s.idle[r].store (0.0); }
            for (auto& v : s.ring) v.store (0.0f);
        }
    }
    Slot& slot (int g, int i) noexcept { return slots[static_cast<size_t> (g * kSlots + i)]; }
    const Slot& slot (int g, int i) const noexcept { return slots[static_cast<size_t> (g * kSlots + i)]; }

    std::array<Slot, static_cast<size_t> (kGroups * kSlots)> slots;
    std::mutex mtx;
};

//==============================================================================
// Power network (Etap 2): one mains transformer feeding up to three rails - tube HT, class-A
// supply, regulated op-amp supply. Each rail has its own rectifier / reservoir / filter (and
// regulator), sized for its idle load. The shared transformer primary couples them: when one
// rail draws more, every raw supply drops a little. Mains voltage can be set +-10 %.
class PowerNetwork
{
public:
    static constexpr int kRails = 3;

    static PsuConfig baseConfig (int rail, double sag)
    {
        PsuConfig c;
        c.dropFraction = logMap (sag, 0.02, 0.25);
        c.rippleFraction = logMap (sag, 0.004, 0.04);
        switch (rail)
        {
            case 0: c.vOpen = 310.0; c.vNominal = 250.0; c.regulated = false; c.quiescent = 0.010; break;
            case 1: c.vOpen = 30.0;  c.vNominal = 24.0;  c.regulated = false; c.quiescent = 0.040; break;
            default: c.vOpen = 22.0; c.vNominal = 16.0;  c.regulated = true;  c.regDropout = 2.0; c.regRejectionDb = 66.0; c.quiescent = 0.060;
                     c.dropFraction = std::min (c.dropFraction, 0.14); break;
        }
        return c;
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (int r = 0; r < kRails; ++r)
        {
            cfg[r] = baseConfig (r, 0.3);
            designPsu (cfg[r], cfg[r].quiescent, 50.0);
            psu[r].prepare (fs, cfg[r]);
        }
    }

    void design (const bool used[kRails], double sag, double mainsHz, double mainsRel,
                 const double ownStageIdleW[kRails], const double othersIdleW[kRails])
    {
        idleTotalW = 0.0;
        anyTube = used[0];
        for (int r = 0; r < kRails; ++r)
        {
            inUse[r] = used[r];
            cfg[r] = baseConfig (r, sag);
            const double v = cfg[r].vNominal;
            const double designCurrent = (ownStageIdleW[r] + othersIdleW[r]) / v + cfg[r].quiescent;
            designPsu (cfg[r], designCurrent, mainsHz);
            psu[r].setConfig (cfg[r]);
            psu[r].setMains (mainsHz);
            psu[r].reset();
            psu[r].calibrateNominal ((ownStageIdleW[r] + othersIdleW[r]) / v);
            if (used[r]) idleTotalW += ownStageIdleW[r] + othersIdleW[r] + cfg[r].quiescent * v;
        }
        heaterW = anyTube ? 6.0 : 0.0;
        idleTotalW = std::max (idleTotalW + heaterW, 0.5);
        regulation = logMap (sag, 0.02, 0.12);
        mainsScale = 1.0 + clampd (mainsRel, -0.15, 0.15);
    }

    void setRippleScale (double s) noexcept { for (auto& p : psu) p.setRippleScale (s); }
    void setMains (double hz) noexcept { for (auto& p : psu) p.setMains (hz); }
    void setMainsVoltage (double rel) noexcept { mainsScale = 1.0 + clampd (rel, -0.15, 0.15); }

    // one base-rate sample: stage power per rail [W] (own and other instances on the bus)
    void process (const double ownW[kRails], const double othersW[kRails]) noexcept
    {
        double total = heaterW;
        for (int r = 0; r < kRails; ++r)
            if (inUse[r]) total += ownW[r] + othersW[r] + cfg[r].quiescent * cfg[r].vNominal;
        loadRatio = total / idleTotalW;
        const double k = mainsScale * clampd (1.0 - regulation * (loadRatio - 1.0) * 0.5, 0.7, 1.1);
        for (int r = 0; r < kRails; ++r)
        {
            if (! inUse[r]) { fac[r] = 1.0; continue; }
            psu[r].setOpenScale (k);
            fac[r] = psu[r].process ((ownW[r] + othersW[r]) / cfg[r].vNominal);
        }
    }

    double factor (int r) const noexcept { return fac[r]; }
    bool used (int r) const noexcept { return inUse[r]; }
    const PowerSupply& supply (int r) const noexcept { return psu[r]; }
    const PsuConfig& config (int r) const noexcept { return cfg[r]; }
    double mainsLoad() const noexcept { return loadRatio; }
    int mainRail() const noexcept
    {
        for (int r = 0; r < kRails; ++r) if (inUse[r]) return r;
        return 2;
    }

private:
    PowerSupply psu[kRails];
    PsuConfig cfg[kRails];
    bool inUse[kRails] { false, false, false };
    double fac[kRails] { 1.0, 1.0, 1.0 };
    double fs = 48000.0, idleTotalW = 1.0, heaterW = 0.0, regulation = 0.05, mainsScale = 1.0, loadRatio = 1.0;
    bool anyTube = false;
};

//==============================================================================
// First-order thermal model: junction/plate temperature follows dissipated power.
class ThermalNode
{
public:
    void configure (double rThermal, double tauSeconds) noexcept { rTh = rThermal; tau = tauSeconds; }
    void reset (double ambientK) noexcept { temp = ambientK; }
    double update (double ambientK, double powerW, double dt) noexcept
    {
        // a device can only dissipate what its supply delivers: guard against non-physical values
        if (! std::isfinite (powerW)) powerW = 0.0;
        powerW = std::clamp (powerW, -1.0, 5.0);
        const double target = ambientK + powerW * rTh;
        const double a = 1.0 - std::exp (-dt / tau);
        temp += (target - temp) * a;
        temp = std::clamp (temp, 230.0, 573.0);
        return temp;
    }
    double kelvin() const noexcept { return temp; }

private:
    double rTh = 150.0, tau = 4.0, temp = 300.0;
};

//==============================================================================
// Slow, smooth random drift (seeded): low-pass filtered noise in the 0.02-0.3 Hz region.
class DriftGenerator
{
public:
    void prepare (double controlRate, std::uint64_t seed)
    {
        rate = controlRate;
        rng.seed (seed);
        lp1.setCutoff (0.15, rate);
        lp2.setCutoff (0.04, rate);
        lp1.reset(); lp2.reset();
        // pre-roll so the generator starts "in the middle" of its motion
        for (int i = 0; i < static_cast<int> (rate * 20.0); ++i) next();
    }
    double next() noexcept
    {
        const double w = rng.gaussian();
        const double a = lp1.lowpass (w * std::sqrt (rate) * 0.35);
        const double b = lp2.lowpass (a);
        return clampd (b, -3.0, 3.0);
    }

private:
    Rng rng;
    dsp::OnePole lp1, lp2;
    double rate = 100.0;
};

//==============================================================================
// Component tolerance draw for one channel of one stage.
// value = nominal * (1 + tol * (randomization * common + mismatch * perChannel)) * aging
struct ToleranceDraw
{
    double common = 0.0;
    double channel = 0.0;

    static ToleranceDraw make (std::uint64_t seed, const char* component, int channelIndex)
    {
        ToleranceDraw d;
        Rng rc (hashCombine (seed, hashString (component)));
        d.common = rc.truncatedGaussian (3.0) / 3.0;
        Rng rch (hashCombine (hashCombine (seed, hashString (component)), static_cast<std::uint64_t> (channelIndex + 7)));
        d.channel = rch.truncatedGaussian (3.0) / 3.0;
        return d;
    }

    double factor (double tolerance, double randomization, double mismatch) const noexcept
    {
        return 1.0 + tolerance * (randomization * common + mismatch * channel);
    }
};

} // namespace mateo::engine
