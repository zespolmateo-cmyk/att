// Mateo Infinity Pro - parametric EQ band (sample-rate independent description) and its response.
// Used by the room correction: designed on the measurement grid, realised as biquads at any rate.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "Biquad.h"

#include <vector>

namespace mateo::dsp
{

struct EqBand
{
    int type = 0;                   // 0 peak, 1 low shelf, 2 high shelf
    double hz = 1000.0, q = 1.0, gainDb = 0.0;
};

inline BiquadCoeffs designEqBand (const EqBand& b, double fs) noexcept
{
    const auto t = b.type == 1 ? rbj::Type::LowShelf : (b.type == 2 ? rbj::Type::HighShelf : rbj::Type::Peak);
    return rbj::design (t, b.hz, b.q, b.gainDb, fs);
}

inline double eqBandDb (const EqBand& b, double hz, double fs) noexcept
{
    return 10.0 * std::log10 (std::max (designEqBand (b, fs).magnitudeSquared (hz, fs), 1e-30));
}

inline double eqDb (const std::vector<EqBand>& bands, double hz, double fs) noexcept
{
    double s = 0.0;
    for (const auto& b : bands) s += eqBandDb (b, hz, fs);
    return s;
}

} // namespace mateo::dsp
