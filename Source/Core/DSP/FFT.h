// Mateo Engineering Studio Pro - radix-2 FFT (double), used by the measurement lab
#pragma once

#include "../Common/MathUtil.h"
#include <complex>
#include <vector>

namespace mateo::dsp
{

inline void fft (std::vector<std::complex<double>>& a, bool inverse = false)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = constants::twoPi / static_cast<double> (len) * (inverse ? 1.0 : -1.0);
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t j = 0; j < len / 2; ++j)
            {
                const auto u = a[i + j];
                const auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    if (inverse)
        for (auto& x : a) x /= static_cast<double> (n);
}

// 4-term Blackman-Harris window (-92 dB sidelobes)
inline std::vector<double> blackmanHarris (size_t n)
{
    std::vector<double> w (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double x = constants::twoPi * static_cast<double> (i) / static_cast<double> (n);
        w[i] = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x);
    }
    return w;
}

} // namespace mateo::dsp
