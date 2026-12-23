// Mateo Engineering Studio Pro - dense LU solver (real and complex)
// Audio circuits are small (tens of nodes), so a dense LU with partial pivoting is
// both the most robust and the fastest option.
#pragma once

#include <vector>
#include <complex>
#include <cmath>
#include <cstddef>

namespace mateo::circuit
{

template <typename T>
inline double magnitudeOf (const T& v) { return std::abs (v); }

// Solves A x = b in place. A is row-major n*n, b has n entries and receives x.
// Returns false if the matrix is singular.
template <typename T>
bool luSolve (std::vector<T>& a, std::vector<T>& b, int n, std::vector<int>& perm)
{
    perm.resize (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        perm[static_cast<size_t> (i)] = i;

    auto at = [&a, n] (int r, int c) -> T& { return a[static_cast<size_t> (r * n + c)]; };

    for (int k = 0; k < n; ++k)
    {
        int piv = k;
        double best = magnitudeOf (at (k, k));
        for (int r = k + 1; r < n; ++r)
        {
            const double m = magnitudeOf (at (r, k));
            if (m > best) { best = m; piv = r; }
        }
        if (best < 1e-300)
            return false;

        if (piv != k)
        {
            for (int c = 0; c < n; ++c)
                std::swap (at (k, c), at (piv, c));
            std::swap (b[static_cast<size_t> (k)], b[static_cast<size_t> (piv)]);
            std::swap (perm[static_cast<size_t> (k)], perm[static_cast<size_t> (piv)]);
        }

        const T inv = T (1) / at (k, k);
        for (int r = k + 1; r < n; ++r)
        {
            const T f = at (r, k) * inv;
            if (f == T (0))
                continue;
            at (r, k) = f;
            for (int c = k + 1; c < n; ++c)
                at (r, c) -= f * at (k, c);
            b[static_cast<size_t> (r)] -= f * b[static_cast<size_t> (k)];
        }
    }

    for (int r = n - 1; r >= 0; --r)
    {
        T s = b[static_cast<size_t> (r)];
        for (int c = r + 1; c < n; ++c)
            s -= at (r, c) * b[static_cast<size_t> (c)];
        b[static_cast<size_t> (r)] = s / at (r, r);
    }
    return true;
}

// Small fixed-size Gaussian elimination for the real-time stages (no allocation).
template <int N>
inline bool solveSmall (double (&a)[N][N], double (&b)[N]) noexcept
{
    for (int k = 0; k < N; ++k)
    {
        int piv = k;
        double best = std::abs (a[k][k]);
        for (int r = k + 1; r < N; ++r)
            if (std::abs (a[r][k]) > best) { best = std::abs (a[r][k]); piv = r; }
        if (best < 1e-300)
            return false;
        if (piv != k)
        {
            for (int c = 0; c < N; ++c) std::swap (a[k][c], a[piv][c]);
            std::swap (b[k], b[piv]);
        }
        const double inv = 1.0 / a[k][k];
        for (int r = k + 1; r < N; ++r)
        {
            const double f = a[r][k] * inv;
            for (int c = k; c < N; ++c) a[r][c] -= f * a[k][c];
            b[r] -= f * b[k];
        }
    }
    for (int r = N - 1; r >= 0; --r)
    {
        double s = b[r];
        for (int c = r + 1; c < N; ++c) s -= a[r][c] * b[c];
        b[r] = s / a[r][r];
    }
    return true;
}

} // namespace mateo::circuit
