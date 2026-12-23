// Mateo Infinity Pro - Ambisonics basics (etap M9)
#include "Ambisonics.h"

#include <algorithm>
#include <cmath>

namespace mateo::ambi
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDeg = kPi / 180.0;

    double factorial (int n)
    {
        double f = 1.0;
        for (int i = 2; i <= n; ++i) f *= i;
        return f;
    }
    // associated Legendre P_n^m (x), m >= 0, without the Condon-Shortley phase
    double assocLegendre (int n, int m, double x) noexcept
    {
        const double s = std::sqrt (std::max (0.0, 1.0 - x * x));
        double pmm = 1.0;
        for (int i = 1; i <= m; ++i) pmm *= (2.0 * i - 1.0) * s;
        if (n == m) return pmm;
        double pm1 = x * (2.0 * m + 1.0) * pmm;
        if (n == m + 1) return pm1;
        double pn = 0.0;
        for (int l = m + 2; l <= n; ++l)
        {
            pn = ((2.0 * l - 1.0) * x * pm1 - (l + m - 1.0) * pmm) / (l - m);
            pmm = pm1;
            pm1 = pn;
        }
        return pn;
    }
    // SN3D normalisation of order n, degree |m|
    double sn3d (int n, int m) noexcept
    {
        static const auto table = []
        {
            std::array<std::array<double, kMaxOrder + 1>, kMaxOrder + 1> t {};
            for (int a = 0; a <= kMaxOrder; ++a)
                for (int b = 0; b <= a; ++b)
                    t[static_cast<size_t> (a)][static_cast<size_t> (b)] = std::sqrt ((b == 0 ? 1.0 : 2.0) * factorial (a - b) / factorial (a + b));
            return t;
        }();
        return table[static_cast<size_t> (n)][static_cast<size_t> (m)];
    }
    // FuMa (MaxN) channels in ACN order: their weight relative to SN3D
    constexpr double kFumaGain[kMaxChannels] = {
        0.70710678118654752, 1.0, 1.0, 1.0,
        1.15470053837925153, 1.15470053837925153, 1.0, 1.15470053837925153, 1.15470053837925153,
        1.26491106406735174, 1.34164078649987382, 1.18585412256213793, 1.0, 1.18585412256213793, 1.34164078649987382, 1.26491106406735174 };
    // FuMa order W X Y Z R S T U V K L M N O P Q -> ACN
    constexpr int kAcnOfFuma[kMaxChannels] = { 0, 3, 1, 2, 6, 7, 5, 8, 4, 12, 13, 11, 14, 10, 15, 9 };
}

int orderForChannels (int channels) noexcept
{
    for (int o = 1; o <= kMaxOrder; ++o) if (channels == channelsFor (o)) return o;
    return -1;
}

Vec3 direction (double azDeg, double elDeg) noexcept
{
    const double a = azDeg * kDeg, e = elDeg * kDeg;
    return { std::cos (e) * std::cos (a), std::cos (e) * std::sin (a), std::sin (e) };
}

void angles (const Vec3& v, double& azDeg, double& elDeg) noexcept
{
    azDeg = std::atan2 (v.y, v.x) / kDeg;
    elDeg = std::atan2 (v.z, std::sqrt (v.x * v.x + v.y * v.y)) / kDeg;
}

void sh (int order, const Vec3& d0, Norm norm, double* out) noexcept
{
    order = std::clamp (order, 0, kMaxOrder);
    const double len = std::sqrt (d0.x * d0.x + d0.y * d0.y + d0.z * d0.z);
    const Vec3 d = len > 1e-12 ? Vec3 { d0.x / len, d0.y / len, d0.z / len } : Vec3 {};
    const double phi = std::atan2 (d.y, d.x), x = std::clamp (d.z, -1.0, 1.0);
    for (int n = 0; n <= order; ++n)
        for (int m = -n; m <= n; ++m)
        {
            const int am = std::abs (m);
            const double p = sn3d (n, am) * assocLegendre (n, am, x);
            const double v = m >= 0 ? p * std::cos (am * phi) : p * std::sin (am * phi);
            const int acn = n * n + n + m;
            out[acn] = v * normGain (acn, norm);
        }
}

double normGain (int acn, Norm n) noexcept
{
    if (acn < 0 || acn >= kMaxChannels) return 1.0;
    switch (n)
    {
        case Norm::SN3D: return 1.0;
        case Norm::N3D: return std::sqrt (2.0 * orderOf (acn) + 1.0);
        case Norm::FuMa: return kFumaGain[acn];
    }
    return 1.0;
}

int acnOfFumaIndex (int fuma) noexcept { return fuma >= 0 && fuma < kMaxChannels ? kAcnOfFuma[fuma] : fuma; }

int fumaIndexOfAcn (int acn) noexcept
{
    for (int f = 0; f < kMaxChannels; ++f) if (kAcnOfFuma[f] == acn) return f;
    return acn;
}

void toSn3dAcn (double* const* ch, int order, Norm from, int n) noexcept
{
    const int k = channelsFor (std::clamp (order, 0, kMaxOrder));
    if (from == Norm::SN3D) return;
    if (from == Norm::N3D)
    {
        for (int c = 0; c < k; ++c)
        {
            const double g = 1.0 / normGain (c, Norm::N3D);
            for (int i = 0; i < n; ++i) ch[c][i] *= g;
        }
        return;
    }
    // FuMa: other channel order and weights
    double v[kMaxChannels];
    for (int i = 0; i < n; ++i)
    {
        for (int f = 0; f < k; ++f) v[f] = ch[f][i];
        for (int acn = 0; acn < k; ++acn) ch[acn][i] = v[fumaIndexOfAcn (acn)] / kFumaGain[acn];
    }
}

double legendre (int n, double x) noexcept { return assocLegendre (n, 0, x); }

std::array<double, kMaxOrder + 1> maxReWeights (int order) noexcept
{
    std::array<double, kMaxOrder + 1> g {};
    order = std::clamp (order, 0, kMaxOrder);
    const double c = std::cos (137.9 * kDeg / (order + 1.51));
    for (int n = 0; n <= kMaxOrder; ++n) g[static_cast<size_t> (n)] = n <= order ? legendre (n, c) : 0.0;
    return g;
}

std::array<std::array<double, 3>, 3> rotationMatrix (const Rotation& r) noexcept
{
    const double cy = std::cos (r.yaw * kDeg), sy = std::sin (r.yaw * kDeg);
    const double b = -r.pitch * kDeg, cb = std::cos (b), sb = std::sin (b);
    const double cr = std::cos (r.roll * kDeg), sr = std::sin (r.roll * kDeg);
    const double Rz[3][3] = { { cy, -sy, 0 }, { sy, cy, 0 }, { 0, 0, 1 } };
    const double Ry[3][3] = { { cb, 0, sb }, { 0, 1, 0 }, { -sb, 0, cb } };
    const double Rx[3][3] = { { 1, 0, 0 }, { 0, cr, -sr }, { 0, sr, cr } };
    double t[3][3] {};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) t[i][j] += Ry[i][k] * Rx[k][j];
    std::array<std::array<double, 3>, 3> m {};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) m[static_cast<size_t> (i)][static_cast<size_t> (j)] += Rz[i][k] * t[k][j];
    return m;
}

Vec3 rotate (const std::array<std::array<double, 3>, 3>& m, const Vec3& v) noexcept
{
    return { m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
             m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
             m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z };
}

std::vector<Vec3> fibonacciSphere (int count)
{
    std::vector<Vec3> p (static_cast<size_t> (std::max (1, count)));
    const double golden = kPi * (3.0 - std::sqrt (5.0));
    for (int i = 0; i < count; ++i)
    {
        const double z = 1.0 - (2.0 * i + 1.0) / count;
        const double r = std::sqrt (std::max (0.0, 1.0 - z * z));
        const double a = golden * i;
        p[static_cast<size_t> (i)] = { r * std::cos (a), r * std::sin (a), z };
    }
    return p;
}

std::vector<Vec3> symmetricSphere (int count)
{
    // half of the points folded onto y >= 0 (uniform there, twice as dense), then mirrored
    const auto half = fibonacciSphere (std::max (2, count / 2));
    std::vector<Vec3> p;
    p.reserve (half.size() * 2);
    for (const auto& v : half)
    {
        if (std::abs (v.y) < 1e-9) { p.push_back ({ v.x, 0.0, v.z }); continue; }
        p.push_back ({ v.x, std::abs (v.y), v.z });
        p.push_back ({ v.x, -std::abs (v.y), v.z });
    }
    return p;
}

bool invert (std::vector<double>& a, int n)
{
    std::vector<double> inv (static_cast<size_t> (n * n), 0.0);
    for (int i = 0; i < n; ++i) inv[static_cast<size_t> (i * n + i)] = 1.0;
    for (int c = 0; c < n; ++c)
    {
        int piv = c;
        for (int r = c + 1; r < n; ++r)
            if (std::abs (a[static_cast<size_t> (r * n + c)]) > std::abs (a[static_cast<size_t> (piv * n + c)])) piv = r;
        if (std::abs (a[static_cast<size_t> (piv * n + c)]) < 1e-14) return false;
        if (piv != c)
            for (int j = 0; j < n; ++j)
            {
                std::swap (a[static_cast<size_t> (c * n + j)], a[static_cast<size_t> (piv * n + j)]);
                std::swap (inv[static_cast<size_t> (c * n + j)], inv[static_cast<size_t> (piv * n + j)]);
            }
        const double d = a[static_cast<size_t> (c * n + c)];
        for (int j = 0; j < n; ++j) { a[static_cast<size_t> (c * n + j)] /= d; inv[static_cast<size_t> (c * n + j)] /= d; }
        for (int r = 0; r < n; ++r)
        {
            if (r == c) continue;
            const double f = a[static_cast<size_t> (r * n + c)];
            if (f == 0.0) continue;
            for (int j = 0; j < n; ++j)
            {
                a[static_cast<size_t> (r * n + j)] -= f * a[static_cast<size_t> (c * n + j)];
                inv[static_cast<size_t> (r * n + j)] -= f * inv[static_cast<size_t> (c * n + j)];
            }
        }
    }
    a = std::move (inv);
    return true;
}

std::vector<double> pseudoInverse (const std::vector<double>& a, int rows, int cols)
{
    // (A^T A)^-1 A^T, A: rows x cols
    std::vector<double> ata (static_cast<size_t> (cols * cols), 0.0);
    for (int i = 0; i < cols; ++i)
        for (int j = 0; j < cols; ++j)
        {
            double s = 0.0;
            for (int r = 0; r < rows; ++r) s += a[static_cast<size_t> (r * cols + i)] * a[static_cast<size_t> (r * cols + j)];
            ata[static_cast<size_t> (i * cols + j)] = s;
        }
    if (! invert (ata, cols)) return {};
    std::vector<double> p (static_cast<size_t> (cols * rows), 0.0);
    for (int i = 0; i < cols; ++i)
        for (int r = 0; r < rows; ++r)
        {
            double s = 0.0;
            for (int j = 0; j < cols; ++j) s += ata[static_cast<size_t> (i * cols + j)] * a[static_cast<size_t> (r * cols + j)];
            p[static_cast<size_t> (i * rows + r)] = s;
        }
    return p;
}

//==============================================================================
ShRotator::ShRotator()
{
    const auto p = fibonacciSphere (kPoints);
    for (int i = 0; i < kPoints; ++i) pts[static_cast<size_t> (i)] = p[static_cast<size_t> (i)];
    for (int n = 0; n <= kMaxOrder; ++n)
    {
        const int w = 2 * n + 1, base = n * n;
        // A^T: kPoints x w (rows: points), its pseudo-inverse w x kPoints; we need pinv of A (w x kPoints) = A^T (A A^T)^-1
        std::vector<double> at (static_cast<size_t> (kPoints * w));
        double y[kMaxChannels];
        for (int i = 0; i < kPoints; ++i)
        {
            sh (n, pts[static_cast<size_t> (i)], Norm::SN3D, y);
            for (int k = 0; k < w; ++k) at[static_cast<size_t> (i * w + k)] = y[base + k];
        }
        // pinv (A^T) = (A A^T)^-1 A : w x kPoints;  pinv (A) = pinv (A^T)^T : kPoints x w
        const auto pt = pseudoInverse (at, kPoints, w);
        auto& out = pinv[static_cast<size_t> (n)];
        out.assign (static_cast<size_t> (kPoints * w), 0.0);
        for (int i = 0; i < kPoints; ++i)
            for (int k = 0; k < w; ++k) out[static_cast<size_t> (i * w + k)] = pt[static_cast<size_t> (k * kPoints + i)];
    }
}

void ShRotator::compute (const Rotation& r, int order, double* m) const noexcept
{
    std::fill (m, m + kMaxChannels * kMaxChannels, 0.0);
    order = std::clamp (order, 0, kMaxOrder);
    const auto R = rotationMatrix (r);
    double rotated[kPoints][kMaxChannels];
    for (int i = 0; i < kPoints; ++i) sh (order, rotate (R, pts[static_cast<size_t> (i)]), Norm::SN3D, rotated[i]);
    m[0] = 1.0;
    for (int n = 1; n <= order; ++n)
    {
        const int w = 2 * n + 1, base = n * n;
        const auto& pv = pinv[static_cast<size_t> (n)];
        // M_n = B_n pinv (A_n): B_n (w x points) the harmonics at the rotated points
        for (int a = 0; a < w; ++a)
            for (int b = 0; b < w; ++b)
            {
                double s = 0.0;
                for (int i = 0; i < kPoints; ++i) s += rotated[i][base + a] * pv[static_cast<size_t> (i * w + b)];
                m[(base + a) * kMaxChannels + base + b] = s;
            }
    }
}

} // namespace mateo::ambi
