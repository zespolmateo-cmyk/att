// Mateo Engineering Studio Pro - Core math utilities
// Pure C++17, no framework dependencies. Shared by the lab solver and the real-time engine.
#pragma once

#include <cmath>
#include <algorithm>
#include <cstdint>
#include <limits>

namespace mateo
{
namespace constants
{
    constexpr double pi        = 3.14159265358979323846;
    constexpr double twoPi     = 2.0 * pi;
    constexpr double kBoltzmann = 1.380649e-23;    // J/K
    constexpr double qElectron  = 1.602176634e-19; // C
    constexpr double mu0        = 1.25663706212e-6; // H/m
    constexpr double zeroCelsius = 273.15;
    constexpr double tNominal    = 300.15;          // 27 C, SPICE default
}

inline double thermalVoltage (double kelvin) noexcept
{
    return constants::kBoltzmann * kelvin / constants::qElectron;
}

// exp() with a linear continuation above xMax: keeps Newton iterations finite.
inline double limexp (double x, double xMax = 80.0) noexcept
{
    if (x < xMax)
        return std::exp (x);
    const double e = std::exp (xMax);
    return e * (1.0 + (x - xMax));
}

inline double limexpDeriv (double x, double xMax = 80.0) noexcept
{
    return x < xMax ? std::exp (x) : std::exp (xMax);
}

// Numerically stable softplus ln(1 + e^x)
inline double softplus (double x) noexcept
{
    if (x > 35.0)  return x;
    if (x < -35.0) return std::exp (x);
    return std::log1p (std::exp (x));
}

// softplus and its derivative (sigmoid) sharing one exp()
inline void softplusSigmoid (double x, double& sp, double& sg) noexcept
{
    if (x > 35.0) { sp = x; sg = 1.0; return; }
    if (x < -35.0) { const double e = std::exp (x); sp = e; sg = e; return; }
    const double e = std::exp (-std::abs (x));       // in (0, 1]
    const double l = std::log1p (e);
    if (x >= 0.0) { sp = x + l; sg = 1.0 / (1.0 + e); }
    else          { sp = l;     sg = e / (1.0 + e); }
}

inline double sigmoid (double x) noexcept
{
    if (x >= 0.0)
    {
        const double e = std::exp (-x);
        return 1.0 / (1.0 + e);
    }
    const double e = std::exp (x);
    return e / (1.0 + e);
}

// SPICE junction voltage limiting (pnjlim). Prevents exponential overshoot in Newton steps.
inline double pnjlim (double vNew, double vOld, double vt, double vCrit) noexcept
{
    if (vNew > vCrit && std::abs (vNew - vOld) > 2.0 * vt)
    {
        if (vOld > 0.0)
        {
            const double arg = 1.0 + (vNew - vOld) / vt;
            vNew = arg > 0.0 ? vOld + vt * std::log (arg) : vCrit;
        }
        else
        {
            vNew = vt * std::log (std::max (vNew / vt, 1e-30));
        }
    }
    return vNew;
}

inline double criticalVoltage (double vt, double is) noexcept
{
    return vt * std::log (vt / (std::sqrt (2.0) * std::max (is, 1e-30)));
}

// Langevin function L(x) = coth(x) - 1/x and derivative, series near zero.
inline double langevin (double x) noexcept
{
    if (std::abs (x) < 1e-4)
        return x / 3.0 - x * x * x / 45.0;
    return 1.0 / std::tanh (x) - 1.0 / x;
}

inline double langevinDeriv (double x) noexcept
{
    if (std::abs (x) < 1e-4)
        return 1.0 / 3.0 - x * x / 15.0;
    const double s = std::sinh (x);
    return 1.0 / (x * x) - 1.0 / (s * s);
}

inline double sech2 (double x) noexcept
{
    const double c = std::cosh (std::clamp (x, -350.0, 350.0));
    return 1.0 / (c * c);
}

inline double dbToGain (double db) noexcept   { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g, double floorDb = -200.0) noexcept
{
    return g > 0.0 ? std::max (20.0 * std::log10 (g), floorDb) : floorDb;
}

// dBu <-> volts RMS (0 dBu = 0.7746 V RMS)
inline double dbuToVrms (double dbu) noexcept { return 0.7745966692 * dbToGain (dbu); }

inline double clampd (double x, double lo, double hi) noexcept { return std::min (std::max (x, lo), hi); }

inline double lerp (double a, double b, double t) noexcept { return a + (b - a) * t; }

// Map 0..1 to lo..hi on a logarithmic scale
inline double logMap (double t, double lo, double hi) noexcept
{
    return lo * std::pow (hi / lo, clampd (t, 0.0, 1.0));
}

inline bool isFiniteD (double x) noexcept { return std::isfinite (x); }

// Flush tiny values (denormal protection in long-decay states)
inline double flushDenormal (double x) noexcept
{
    return std::abs (x) < 1e-30 ? 0.0 : x;
}

} // namespace mateo
