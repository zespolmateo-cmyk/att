// Mateo Infinity Pro - offline sample-rate conversion (windowed sinc, Kaiser, 24 zero crossings)
// Used for reference tracks: the file is converted once, on a background thread.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../Common/MathUtil.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace mateo::dsp
{

class SincResampler
{
public:
    SincResampler (double fsIn, double fsOut) : ratio (fsOut / fsIn)
    {
        const double scale = std::min (1.0, ratio);
        fc = 0.5 * scale * 0.96;                                  // cutoff in cycles per input sample
        halfLen = static_cast<int> (std::ceil (kZeroCrossings / scale));
        table.resize (static_cast<size_t> (halfLen * kTableRes + 2));
        const double i0b = bessel (kBeta);
        for (size_t i = 0; i < table.size(); ++i)
        {
            const double u = static_cast<double> (i) / kTableRes;
            const double x = 2.0 * fc * u;
            const double sinc = u < 1e-12 ? 1.0 : std::sin (constants::pi * x) / (constants::pi * x);
            const double r = u / halfLen;
            const double w = r >= 1.0 ? 0.0 : bessel (kBeta * std::sqrt (1.0 - r * r)) / i0b;
            table[i] = 2.0 * fc * sinc * w;
        }
    }

    // progress(fraction) may return false to cancel; returns an empty vector when cancelled
    std::vector<float> process (const float* x, int n, const std::function<bool (float)>& progress = {}) const
    {
        const auto outLen = static_cast<size_t> (std::floor (static_cast<double> (n) * ratio));
        std::vector<float> y (outLen);
        for (size_t j = 0; j < outLen; ++j)
        {
            const double t = static_cast<double> (j) / ratio;
            const int i0 = static_cast<int> (std::floor (t));
            double acc = 0.0;
            const int k0 = std::max (0, i0 - halfLen + 1), k1 = std::min (n - 1, i0 + halfLen);
            for (int k = k0; k <= k1; ++k)
                acc += x[k] * kernel (t - k);
            y[j] = static_cast<float> (acc);
            if (progress && (j & 65535) == 0 && ! progress (static_cast<float> (j) / static_cast<float> (outLen)))
                return {};
        }
        return y;
    }

    // etap M11, streaming: one output sample at input time t from x[0..n), where x[0] is input sample 'first'
    double sampleAt (const float* x, int n, int64_t first, double t) const noexcept
    {
        const auto i0 = static_cast<int64_t> (std::floor (t));
        double acc = 0.0;
        const int64_t k0 = std::max<int64_t> (first, i0 - halfLen + 1), k1 = std::min<int64_t> (first + n - 1, i0 + halfLen);
        for (int64_t k = k0; k <= k1; ++k) acc += x[k - first] * kernel (t - static_cast<double> (k));
        return acc;
    }
    int halfLength() const noexcept { return halfLen; }
    double rate() const noexcept { return ratio; }

private:
    static constexpr int kZeroCrossings = 24, kTableRes = 512;
    static constexpr double kBeta = 8.5;

    static double bessel (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 50; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < 1e-15 * sum) break;
        }
        return sum;
    }

    double kernel (double u) const noexcept
    {
        u = std::abs (u) * kTableRes;
        const auto i = static_cast<size_t> (u);
        if (i + 1 >= table.size()) return 0.0;
        const double f = u - static_cast<double> (i);
        return table[i] + (table[i + 1] - table[i]) * f;
    }

    double ratio = 1.0, fc = 0.5;
    int halfLen = 24;
    std::vector<double> table;
};

} // namespace mateo::dsp
