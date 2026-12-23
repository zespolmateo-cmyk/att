// Mateo Infinity Pro - A and C frequency weighting (IEC 61672-1), as used by sound level meters.
// Analog prototypes (pole frequencies from the standard) turned digital section by section with
// the bilinear transform pre-warped at each pole, then normalised to 0 dB at 1 kHz.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../DSP/Biquad.h"

#include <array>
#include <vector>

namespace mateo::acoustic
{

enum class Weighting { Z, A, C };

class WeightingFilter
{
public:
    void prepare (Weighting w, double fs)
    {
        type = w;
        sections.clear();
        const double f1 = 20.598997, f2 = 107.65265, f3 = 737.86223, f4 = 12194.217;
        auto hp = [fs] (double fp)
        {
            const double wp = constants::twoPi * fp, K = wp / std::tan (wp / (2.0 * fs)), d = K + wp;
            return dsp::BiquadCoeffs { K / d, -K / d, 0.0, (wp - K) / d, 0.0 };
        };
        // the high poles are pre-warped at 8 kHz instead of at the pole: this keeps the 4 - 10 kHz
        // response closest to the standard (pre-warping at the pole leaves too little attenuation)
        auto lp = [fs] (double fp)
        {
            const double wm = constants::twoPi * std::min (8000.0, 0.3 * fs);
            const double wp = constants::twoPi * fp, K = wm / std::tan (wm / (2.0 * fs)), d = K + wp;
            return dsp::BiquadCoeffs { wp / d, wp / d, 0.0, (wp - K) / d, 0.0 };
        };
        if (w == Weighting::A)
            sections = { hp (f1), hp (f1), hp (f2), hp (f3), lp (f4), lp (f4) };
        else if (w == Weighting::C)
            sections = { hp (f1), hp (f1), lp (f4), lp (f4) };
        // 0 dB at 1 kHz
        if (! sections.empty())
        {
            double m = 1.0;
            for (const auto& c : sections) m *= c.magnitudeSquared (1000.0, fs);
            const double g = 1.0 / std::sqrt (m);
            sections[0].b0 *= g;
            sections[0].b1 *= g;
            sections[0].b2 *= g;
        }
        filters.resize (sections.size());
        for (size_t i = 0; i < sections.size(); ++i) filters[i].set (sections[i]);
        fsUsed = fs;
    }
    void reset() noexcept { for (auto& f : filters) f.reset(); }
    double process (double x) noexcept
    {
        for (auto& f : filters) x = f.process (x);
        return x;
    }
    double responseDb (double hz) const
    {
        double m = 1.0;
        for (const auto& c : sections) m *= c.magnitudeSquared (hz, fsUsed);
        return 10.0 * std::log10 (std::max (m, 1e-30));
    }
    Weighting weighting() const noexcept { return type; }

private:
    Weighting type = Weighting::Z;
    double fsUsed = 48000.0;
    std::vector<dsp::BiquadCoeffs> sections;
    std::vector<dsp::Biquad> filters;
};

} // namespace mateo::acoustic
