// Mateo Engineering Studio Pro - deterministic random numbers
// Every random process in the engine is seeded. Same seed -> same circuit, same noise:
// this is what makes "Analog Recall" and "Circuit Randomization" reproducible.
#pragma once

#include <cstdint>
#include <cmath>

namespace mateo
{

inline std::uint64_t splitmix64 (std::uint64_t& state) noexcept
{
    std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

inline std::uint64_t hashCombine (std::uint64_t a, std::uint64_t b) noexcept
{
    std::uint64_t s = a ^ (b + 0x9E3779B97F4A7C15ull + (a << 6) + (a >> 2));
    return splitmix64 (s);
}

// Stable string hash (FNV-1a) used to derive per-component seeds from names
inline std::uint64_t hashString (const char* s) noexcept
{
    std::uint64_t h = 1469598103934665603ull;
    while (s != nullptr && *s != 0)
    {
        h ^= static_cast<unsigned char> (*s++);
        h *= 1099511628211ull;
    }
    return h;
}

class Rng
{
public:
    Rng() noexcept { seed (1); }
    explicit Rng (std::uint64_t s) noexcept { seed (s); }

    void seed (std::uint64_t s) noexcept
    {
        std::uint64_t st = s;
        for (auto& v : state)
            v = splitmix64 (st);
        hasSpare = false;
    }

    std::uint64_t next() noexcept
    {
        const std::uint64_t result = rotl (state[1] * 5, 7) * 9;
        const std::uint64_t t = state[1] << 17;
        state[2] ^= state[0];
        state[3] ^= state[1];
        state[1] ^= state[2];
        state[0] ^= state[3];
        state[2] ^= t;
        state[3] = rotl (state[3], 45);
        return result;
    }

    // Uniform in [0, 1)
    double uniform() noexcept { return static_cast<double> (next() >> 11) * (1.0 / 9007199254740992.0); }

    // Uniform in [-1, 1)
    double bipolar() noexcept { return 2.0 * uniform() - 1.0; }

    // Standard normal (Box-Muller, cached pair)
    double gaussian() noexcept
    {
        if (hasSpare)
        {
            hasSpare = false;
            return spare;
        }
        double u1 = uniform();
        if (u1 < 1e-300) u1 = 1e-300;
        const double u2 = uniform();
        const double r = std::sqrt (-2.0 * std::log (u1));
        const double a = 6.283185307179586 * u2;
        spare = r * std::sin (a);
        hasSpare = true;
        return r * std::cos (a);
    }

    // Normal draw truncated to +-limit sigma (component tolerances never go wild)
    double truncatedGaussian (double limitSigma = 3.0) noexcept
    {
        for (int i = 0; i < 16; ++i)
        {
            const double g = gaussian();
            if (std::abs (g) <= limitSigma)
                return g;
        }
        return 0.0;
    }

private:
    static std::uint64_t rotl (std::uint64_t x, int k) noexcept { return (x << k) | (x >> (64 - k)); }

    std::uint64_t state[4] {};
    double spare = 0.0;
    bool hasSpare = false;
};

} // namespace mateo
