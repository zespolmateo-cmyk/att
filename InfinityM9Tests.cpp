// Etap M9 verification of Ambisonics: spherical harmonics against their closed forms and against an
// exact quadrature of the sphere, the conversions between AmbiX (SN3D), N3D and FuMa, the rotation of
// a scene, the decoders for speakers (energy and energy vector of Gerzon on a 5-degree grid) and for
// headphones (interaural time and level differences against the head related impulse responses
// themselves).
#include "TestFramework.h"
#include "AllocCounter.h"
#include "../Source/Core/Spatial/Ambisonics.h"
#include "../Source/Core/Spatial/AmbiDecoder.h"
#include "../Source/Core/Spatial/Hrir.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <random>
#include <vector>

using namespace mateo;
using namespace mateo::ambi;

namespace
{
    constexpr double kPi = 3.141592653589793;

    // Gauss-Legendre in elevation x equal steps in azimuth: exact for spherical polynomials of degree
    // < 2 * nodes in z and < steps in azimuth (here: up to degree 15, products of order-3 harmonics: 6)
    struct Quadrature { std::vector<Vec3> p; std::vector<double> w; };
    Quadrature gaussSphere (int nodes, int steps)
    {
        Quadrature q;
        for (int i = 0; i < nodes; ++i)
        {
            double x = std::cos (kPi * (i + 0.75) / (nodes + 0.5)), dp = 1.0;
            for (int it = 0; it < 100; ++it)
            {
                double p0 = 1.0, p1 = x;
                for (int k = 2; k <= nodes; ++k) { const double p2 = ((2.0 * k - 1.0) * x * p1 - (k - 1.0) * p0) / k; p0 = p1; p1 = p2; }
                dp = nodes * (x * p1 - p0) / (x * x - 1.0);
                const double dx = p1 / dp;
                x -= dx;
                if (std::abs (dx) < 1e-16) break;
            }
            const double wz = 2.0 / ((1.0 - x * x) * dp * dp);
            const double r = std::sqrt (1.0 - x * x);
            for (int a = 0; a < steps; ++a)
            {
                const double phi = 2.0 * kPi * a / steps;
                q.p.push_back ({ r * std::cos (phi), r * std::sin (phi), x });
                q.w.push_back (wz / (2.0 * steps));      // weights sum to 1 (mean over the sphere)
            }
        }
        return q;
    }

    double dotv (const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    Vec3 randomDir (std::mt19937& g)
    {
        std::normal_distribution<double> n;
        Vec3 v { n (g), n (g), n (g) };
        const double l = std::sqrt (dotv (v, v));
        return { v.x / l, v.y / l, v.z / l };
    }

    // single-bin DFT of an impulse response
    std::complex<double> bin (const std::vector<double>& h, double hz, double fs)
    {
        std::complex<double> s {};
        for (size_t i = 0; i < h.size(); ++i) s += h[i] * std::polar (1.0, -2.0 * kPi * hz * static_cast<double> (i) / fs);
        return s;
    }
    double magDb (const std::vector<double>& h, double hz, double fs) { return 20.0 * std::log10 (std::max (1e-12, std::abs (bin (h, hz, fs)))); }
    // interaural time difference from the phase difference (left minus right arrival), seconds
    double itd (const std::vector<double>& l, const std::vector<double>& r, double hz, double fs)
    {
        const double ph = std::arg (bin (r, hz, fs) / bin (l, hz, fs));
        return -ph / (2.0 * kPi * hz);
    }

    // the binaural decoder's two ear signals for a plane wave from a direction (SN3D encoding)
    void render (const BinauralDecoder& b, const Vec3& d, std::vector<double>& l, std::vector<double>& r)
    {
        double y[kMaxChannels];
        sh (b.order, d, Norm::SN3D, y);
        l.assign (static_cast<size_t> (b.length), 0.0);
        r.assign (static_cast<size_t> (b.length), 0.0);
        for (int k = 0; k < channelsFor (b.order); ++k)
            for (int i = 0; i < b.length; ++i)
            {
                l[static_cast<size_t> (i)] += y[k] * b.filter (k, 0)[static_cast<size_t> (i)];
                r[static_cast<size_t> (i)] += y[k] * b.filter (k, 1)[static_cast<size_t> (i)];
            }
    }
}

MTEST (M9_SphericalHarmonics)
{
    CHECK (channelsFor (1) == 4 && channelsFor (3) == 16 && orderForChannels (9) == 2 && orderForChannels (5) == -1);
    CHECK (orderOf (0) == 0 && orderOf (3) == 1 && orderOf (8) == 2 && orderOf (15) == 3);
    CHECK (degreeOf (0) == 0 && degreeOf (1) == -1 && degreeOf (3) == 1 && degreeOf (12) == 0 && degreeOf (9) == -3);

    // closed forms (AmbiX, SN3D, no Condon-Shortley phase), phi azimuth (to the left), t elevation
    std::mt19937 g (9);
    double worst = 0.0;
    for (int t = 0; t < 200; ++t)
    {
        const Vec3 d = randomDir (g);
        double az, el;
        angles (d, az, el);
        const double p = az * kPi / 180.0, e = el * kPi / 180.0, s = std::sin (e), c = std::cos (e);
        double y[kMaxChannels];
        sh (3, d, Norm::SN3D, y);
        const double expect[kMaxChannels] = {
            1.0, std::sin (p) * c, s, std::cos (p) * c,
            std::sqrt (3.0) / 2.0 * c * c * std::sin (2 * p), std::sqrt (3.0) * s * c * std::sin (p), 0.5 * (3 * s * s - 1),
            std::sqrt (3.0) * s * c * std::cos (p), std::sqrt (3.0) / 2.0 * c * c * std::cos (2 * p),
            std::sqrt (5.0 / 8.0) * c * c * c * std::sin (3 * p), std::sqrt (15.0) / 2.0 * s * c * c * std::sin (2 * p),
            std::sqrt (3.0 / 8.0) * c * (5 * s * s - 1) * std::sin (p), 0.5 * s * (5 * s * s - 3),
            std::sqrt (3.0 / 8.0) * c * (5 * s * s - 1) * std::cos (p), std::sqrt (15.0) / 2.0 * s * c * c * std::cos (2 * p),
            std::sqrt (5.0 / 8.0) * c * c * c * std::cos (3 * p) };
        for (int k = 0; k < kMaxChannels; ++k) worst = std::max (worst, std::abs (y[k] - expect[k]));
        // the order argument changes nothing for the lower channels
        double y1[4];
        sh (1, d, Norm::SN3D, y1);
        for (int k = 0; k < 4; ++k) worst = std::max (worst, std::abs (y1[k] - y[k]));
    }
    mtest::report ("SN3D against the closed forms: largest error", worst);
    CHECK (worst < 1e-12);

    // orthogonality on an exact quadrature: mean of Y_i Y_j = delta_ij (N3D), delta_ij / (2n+1) (SN3D)
    const auto q = gaussSphere (8, 16);
    double worstN3d = 0.0, worstSn3d = 0.0;
    std::vector<std::array<double, kMaxChannels>> yn (q.p.size()), ys (q.p.size());
    for (size_t i = 0; i < q.p.size(); ++i) { sh (3, q.p[i], Norm::N3D, yn[i].data()); sh (3, q.p[i], Norm::SN3D, ys[i].data()); }
    for (int a = 0; a < kMaxChannels; ++a)
        for (int b = 0; b < kMaxChannels; ++b)
        {
            double sn = 0.0, ss = 0.0;
            for (size_t i = 0; i < q.p.size(); ++i) { sn += q.w[i] * yn[i][static_cast<size_t> (a)] * yn[i][static_cast<size_t> (b)]; ss += q.w[i] * ys[i][static_cast<size_t> (a)] * ys[i][static_cast<size_t> (b)]; }
            worstN3d = std::max (worstN3d, std::abs (sn - (a == b ? 1.0 : 0.0)));
            worstSn3d = std::max (worstSn3d, std::abs (ss - (a == b ? 1.0 / (2.0 * orderOf (a) + 1.0) : 0.0)));
        }
    mtest::report ("N3D orthonormality (exact quadrature): largest error", worstN3d);
    mtest::report ("SN3D Gram matrix = diag (1/(2n+1)): largest error", worstSn3d);
    CHECK (worstN3d < 1e-12 && worstSn3d < 1e-12);

    // FuMa (MaxN): W = 1/sqrt 2, every other channel peaks at exactly 1 over the sphere
    double peak[kMaxChannels] {};
    for (int a = 0; a < 360; a += 1)
        for (int e = -90; e <= 90; e += 1)
        {
            double y[kMaxChannels];
            sh (3, a, e, Norm::FuMa, y);
            for (int k = 0; k < kMaxChannels; ++k) peak[k] = std::max (peak[k], std::abs (y[k]));
        }
    double worstPeak = std::abs (peak[0] - std::sqrt (0.5));
    for (int k = 1; k < kMaxChannels; ++k) worstPeak = std::max (worstPeak, std::abs (peak[k] - 1.0));
    mtest::report ("FuMa: peaks (W 1/sqrt 2, the rest 1): largest error, 1-degree grid", worstPeak);
    CHECK (worstPeak < 2e-3);
    // FuMa order: W X Y Z R S T U V K L M N O P Q
    CHECK (fumaIndexOfAcn (0) == 0 && fumaIndexOfAcn (3) == 1 && fumaIndexOfAcn (1) == 2 && fumaIndexOfAcn (2) == 3);
    CHECK (acnOfFumaIndex (4) == 6 && acnOfFumaIndex (8) == 4 && acnOfFumaIndex (9) == 12 && acnOfFumaIndex (15) == 9);
    for (int k = 0; k < kMaxChannels; ++k) CHECK (acnOfFumaIndex (fumaIndexOfAcn (k)) == k);

    // conversions of whole blocks to ACN SN3D: FuMa (its order and weights) and N3D
    for (int order = 1; order <= 3; ++order)
    {
        const int K = channelsFor (order), n = 64;
        std::vector<std::vector<double>> fuma (static_cast<size_t> (K), std::vector<double> (static_cast<size_t> (n)));
        auto n3d = fuma, ref = fuma;
        std::vector<Vec3> dirs;
        for (int i = 0; i < n; ++i) dirs.push_back (randomDir (g));
        for (int i = 0; i < n; ++i)
        {
            double yf[kMaxChannels], yn3[kMaxChannels], yr[kMaxChannels];
            sh (order, dirs[static_cast<size_t> (i)], Norm::FuMa, yf);
            sh (order, dirs[static_cast<size_t> (i)], Norm::N3D, yn3);
            sh (order, dirs[static_cast<size_t> (i)], Norm::SN3D, yr);
            for (int k = 0; k < K; ++k)
            {
                fuma[static_cast<size_t> (fumaIndexOfAcn (k))][static_cast<size_t> (i)] = yf[k];
                n3d[static_cast<size_t> (k)][static_cast<size_t> (i)] = yn3[k];
                ref[static_cast<size_t> (k)][static_cast<size_t> (i)] = yr[k];
            }
        }
        std::vector<double*> pf, pn;
        for (int k = 0; k < K; ++k) { pf.push_back (fuma[static_cast<size_t> (k)].data()); pn.push_back (n3d[static_cast<size_t> (k)].data()); }
        toSn3dAcn (pf.data(), order, Norm::FuMa, n);
        toSn3dAcn (pn.data(), order, Norm::N3D, n);
        double e = 0.0;
        for (int k = 0; k < K; ++k)
            for (int i = 0; i < n; ++i)
                e = std::max ({ e, std::abs (fuma[static_cast<size_t> (k)][static_cast<size_t> (i)] - ref[static_cast<size_t> (k)][static_cast<size_t> (i)]),
                                std::abs (n3d[static_cast<size_t> (k)][static_cast<size_t> (i)] - ref[static_cast<size_t> (k)][static_cast<size_t> (i)]) });
        mtest::report ("FuMa / N3D -> AmbiX, order " + std::to_string (order) + ": largest error", e);
        CHECK (e < 1e-12);
    }
    // a known FuMa value: a source in front gives W = 0.707, X = 1, U = 1, P = 1, the rest 0
    double f[kMaxChannels];
    sh (3, 0.0, 0.0, Norm::FuMa, f);
    CHECK_NEAR (f[0], std::sqrt (0.5), 1e-12);
    CHECK_NEAR (f[3], 1.0, 1e-12);
    CHECK_NEAR (f[8], 1.0, 1e-12);
    CHECK_NEAR (f[15], 1.0, 1e-12);
    CHECK (std::abs (f[1]) < 1e-12 && std::abs (f[2]) < 1e-12 && std::abs (f[4]) < 1e-12);
}

MTEST (M9_RotationAndWeights)
{
    // the rotation of directions: yaw to the left, pitch raises the front, roll raises the left side
    {
        double az, el;
        angles (rotate (rotationMatrix ({ 90.0, 0.0, 0.0 }), direction (0.0, 0.0)), az, el);
        CHECK_NEAR (az, 90.0, 1e-9);
        angles (rotate (rotationMatrix ({ 0.0, 30.0, 0.0 }), direction (0.0, 0.0)), az, el);
        CHECK_NEAR (el, 30.0, 1e-9);
        angles (rotate (rotationMatrix ({ 0.0, 0.0, 30.0 }), direction (90.0, 0.0)), az, el);
        CHECK_NEAR (el, 30.0, 1e-9);
    }
    // the coefficient rotation: M Y(d) = Y(R d) for every order and random rotations
    ShRotator rot;
    std::mt19937 g (19);
    std::uniform_real_distribution<double> ang (-180.0, 180.0);
    double worst = 0.0, worstOrth = 0.0;
    std::vector<double> m (kMaxChannels * kMaxChannels);
    for (int t = 0; t < 40; ++t)
    {
        const Rotation r { ang (g), ang (g) / 2.0, ang (g) };
        const auto R = rotationMatrix (r);
        for (int order = 1; order <= 3; ++order)
        {
            rot.compute (r, order, m.data());
            const int K = channelsFor (order);
            for (int s = 0; s < 8; ++s)
            {
                const Vec3 d = randomDir (g);
                double y[kMaxChannels], yr[kMaxChannels];
                sh (order, d, Norm::SN3D, y);
                sh (order, rotate (R, d), Norm::SN3D, yr);
                for (int a = 0; a < K; ++a)
                {
                    double v = 0.0;
                    for (int b = 0; b < K; ++b) v += m[static_cast<size_t> (a * kMaxChannels + b)] * y[b];
                    worst = std::max (worst, std::abs (v - yr[a]));
                }
            }
            // a rotation keeps the energy of every order (orthogonal blocks)
            for (int a = 0; a < K; ++a)
                for (int b = 0; b < K; ++b)
                {
                    double v = 0.0;
                    for (int k = 0; k < K; ++k) v += m[static_cast<size_t> (k * kMaxChannels + a)] * m[static_cast<size_t> (k * kMaxChannels + b)];
                    worstOrth = std::max (worstOrth, std::abs (v - (a == b ? 1.0 : 0.0)));
                }
        }
    }
    mtest::report ("rotation M Y(d) = Y(R d), orders 1-3, 40 rotations: largest error", worst);
    mtest::report ("rotation matrices orthogonal: largest error", worstOrth);
    CHECK (worst < 1e-10 && worstOrth < 1e-10);
    // two turns make one, a turn and its reverse make none
    {
        std::vector<double> a (256), b (256), c (256);
        rot.compute ({ 30.0, 0.0, 0.0 }, 3, a.data());
        rot.compute ({ 40.0, 0.0, 0.0 }, 3, b.data());
        rot.compute ({ 70.0, 0.0, 0.0 }, 3, c.data());
        double e = 0.0, ei = 0.0;
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j)
            {
                double v = 0.0, vi = 0.0;
                for (int k = 0; k < 16; ++k) { v += b[static_cast<size_t> (i * 16 + k)] * a[static_cast<size_t> (k * 16 + j)]; vi += a[static_cast<size_t> (k * 16 + i)] * a[static_cast<size_t> (k * 16 + j)]; }
                e = std::max (e, std::abs (v - c[static_cast<size_t> (i * 16 + j)]));
                ei = std::max (ei, std::abs (vi - (i == j ? 1.0 : 0.0)));
            }
        CHECK (e < 1e-10 && ei < 1e-10);
    }
    // compute () allocates nothing (it runs on the audio thread)
    {
        gAllocs = 0;
        gCountAllocs = true;
        rot.compute ({ 12.0, 5.0, -3.0 }, 3, m.data());
        gCountAllocs = false;
        CHECK (gAllocs.load() == 0);
    }

    // max-rE weights: the first-order weight equals |rE| of the weighted panning function, which is
    // the largest root of P_{N+1} (0.5774, 0.7746, 0.8611); the approximation must be close
    const double roots[4] = { 0.0, 0.57735, 0.77460, 0.86114 };
    for (int order = 1; order <= 3; ++order)
    {
        const auto w = maxReWeights (order);
        mtest::report ("max-rE order " + std::to_string (order) + ": g1 / largest root of P_N+1", w[1]);
        mtest::report ("", roots[order]);
        CHECK (w[0] == 1.0 && std::abs (w[1] - roots[order]) < 0.005);
        // |rE| of the weighted panning function on an exact quadrature
        const auto q = gaussSphere (12, 24);
        double e = 0.0, rx = 0.0;
        for (size_t i = 0; i < q.p.size(); ++i)
        {
            double pan = 0.0;
            for (int n = 0; n <= order; ++n) pan += (2.0 * n + 1.0) * w[static_cast<size_t> (n)] * legendre (n, q.p[i].x);
            e += q.w[i] * pan * pan;
            rx += q.w[i] * pan * pan * q.p[i].x;
        }
        CHECK (std::abs (rx / e - roots[order]) < 0.003);
    }
    CHECK (std::abs (legendre (2, 0.5) - (-0.125)) < 1e-15 && std::abs (legendre (3, 0.3) - 0.5 * (5 * 0.027 - 0.9)) < 1e-15);

    // linear algebra
    {
        std::uniform_real_distribution<double> u (-1.0, 1.0);
        std::vector<double> a (36), inv;
        for (auto& v : a) v = u (g);
        inv = a;
        CHECK (invert (inv, 6));
        double e = 0.0;
        for (int i = 0; i < 6; ++i)
            for (int j = 0; j < 6; ++j)
            {
                double v = 0.0;
                for (int k = 0; k < 6; ++k) v += a[static_cast<size_t> (i * 6 + k)] * inv[static_cast<size_t> (k * 6 + j)];
                e = std::max (e, std::abs (v - (i == j ? 1.0 : 0.0)));
            }
        CHECK (e < 1e-10);
        std::vector<double> sing { 1, 2, 2, 4 };
        CHECK (! invert (sing, 2));
        std::vector<double> tall (40);
        for (auto& v : tall) v = u (g);
        const auto p = pseudoInverse (tall, 10, 4);
        e = 0.0;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
            {
                double v = 0.0;
                for (int k = 0; k < 10; ++k) v += p[static_cast<size_t> (i * 10 + k)] * tall[static_cast<size_t> (k * 4 + j)];
                e = std::max (e, std::abs (v - (i == j ? 1.0 : 0.0)));
            }
        CHECK (p.size() == 40 && e < 1e-10);
    }
    // the symmetric point set is left / right symmetric and near uniform (mean of a dipole ~ 0)
    {
        const auto s = symmetricSphere (240);
        double sy = 0.0, sx = 0.0, sz = 0.0;
        int mirrored = 0;
        for (const auto& v : s)
        {
            sx += v.x; sy += v.y; sz += v.z;
            for (const auto& w : s) if (std::abs (w.x - v.x) < 1e-12 && std::abs (w.y + v.y) < 1e-12 && std::abs (w.z - v.z) < 1e-12) { ++mirrored; break; }
        }
        CHECK (mirrored == static_cast<int> (s.size()) && s.size() >= 238);
        CHECK (std::abs (sy) < 1e-9 && std::abs (sx) / s.size() < 0.01 && std::abs (sz) / s.size() < 0.01);
    }
}

MTEST (M9_SpeakerDecoders)
{
    // VBAP on an octahedron: 8 triangles; on a speaker one gain of 1; in between power-normalised
    {
        Vbap v;
        v.build ({ { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } });
        CHECK (v.triangles() == 8);
        std::vector<double> g;
        CHECK (v.gains ({ 0, 1, 0 }, g));
        CHECK (std::abs (g[2] - 1.0) < 1e-5 && std::abs (g[0]) < 1e-5);
        CHECK (v.gains (direction (45.0, 0.0), g));
        CHECK (std::abs (g[0] - g[2]) < 1e-5 && std::abs (g[0] * g[0] + g[2] * g[2] - 1.0) < 1e-9);
        CHECK (v.gains (direction (37.0, 21.0), g));
        double p = 0.0;
        for (double x : g) p += x * x;
        CHECK (std::abs (p - 1.0) < 1e-9 && g[0] > 0.0 && g[2] > 0.0 && g[4] > 0.0);
    }
    CHECK (layouts().size() == 9 && findLayout ("7.1.4") != nullptr && findLayout ("nic") == nullptr);
    CHECK (findLayout ("7.1.4")->channels() == 12 && findLayout ("7.1.4")->loudspeakers() == 11);
    CHECK (findLayout ("5.1")->speakers[3].lfe && findLayout ("9.1.6")->channels() == 16);

    // stereo: two virtual cardioids at +-90 degrees
    {
        const auto d = designDecoder (*findLayout ("2.0"), { 3, true, Method::AllRAD });
        CHECK (d.method == Method::Cardioids && d.effectiveOrder == 1);
        double y[kMaxChannels];
        sh (3, 90.0, 0.0, Norm::SN3D, y);
        double l = 0.0, r = 0.0;
        for (int k = 0; k < 16; ++k) { l += d.matrix[static_cast<size_t> (k)] * y[k]; r += d.matrix[static_cast<size_t> (16 + k)] * y[k]; }
        CHECK (std::abs (r) < 1e-12 && l > 0.0);
        sh (3, 0.0, 0.0, Norm::SN3D, y);
        l = r = 0.0;
        for (int k = 0; k < 16; ++k) { l += d.matrix[static_cast<size_t> (k)] * y[k]; r += d.matrix[static_cast<size_t> (16 + k)] * y[k]; }
        CHECK (std::abs (l - r) < 1e-12);
    }

    // every layout, AllRAD with max-rE: the energy stays even and the energy vector points at the
    // source. A layout in one plane is judged in that plane (it has nothing to play height with), a
    // layout with height speakers over the upper hemisphere. The numbers go to the README (table M9.1).
    // acceptance: in one plane the energy within +-1.75 dB, the mean direction error under 10 degrees
    // and 5 at the speakers; with height speakers +-2 dB over the upper hemisphere, the mean error under
    // 12 degrees (two height speakers) or 10 (four and more), 12 at the speakers
    struct Expect { const char* id; int order; bool flat; double maxSpreadDb, maxMeanErr, maxOnSpeakerErr; };
    const Expect cases[] = { { "4.0", 1, true, 3.5, 10.0, 5.0 }, { "5.1", 3, true, 3.5, 10.0, 5.0 }, { "7.1", 3, true, 3.5, 10.0, 5.0 },
                             { "5.1.2", 3, false, 4.0, 12.0, 12.0 }, { "7.1.2", 3, false, 4.0, 12.0, 12.0 },
                             { "5.1.4", 3, false, 4.0, 10.0, 12.0 }, { "7.1.4", 3, false, 4.0, 10.0, 12.0 }, { "9.1.6", 3, false, 4.0, 10.0, 12.0 } };
    for (const auto& c : cases)
    {
        const auto& L = *findLayout (c.id);
        const auto d = designDecoder (L, { c.order, true, Method::AllRAD });
        const auto q = analyse (d, L);
        mtest::report (std::string (c.id) + " AllRAD N" + std::to_string (c.order) + ": hemisphere mean |rE| / mean err / max err [deg] / E spread [dB]", q.meanRe);
        mtest::report ("", q.meanErrorDeg);
        mtest::report ("", q.maxErrorDeg);
        mtest::report ("", q.energySpreadDb);
        mtest::report ("   horizontal: mean |rE| / mean err / max err / E spread", q.horizontalMeanRe);
        mtest::report ("", q.horizontalMeanErrorDeg);
        mtest::report ("", q.horizontalMaxErrorDeg);
        mtest::report ("", q.horizontalEnergySpreadDb);
        CHECK ((c.flat ? q.horizontalEnergySpreadDb : q.energySpreadDb) < c.maxSpreadDb);
        CHECK ((c.flat ? q.horizontalMeanErrorDeg : q.meanErrorDeg) < c.maxMeanErr);
        // LFE gets nothing, every real speaker something; left and right mirror each other
        bool lfeZero = true, allUsed = true, mirror = true;
        for (int ch = 0; ch < L.channels(); ++ch)
        {
            double s = 0.0;
            for (int k = 0; k < 16; ++k) s += std::abs (d.matrix[static_cast<size_t> (ch * 16 + k)]);
            if (L.speakers[static_cast<size_t> (ch)].lfe) lfeZero = lfeZero && s == 0.0;
            else allUsed = allUsed && s > 1e-3;
            for (int o = 0; o < L.channels(); ++o)
                if (! L.speakers[static_cast<size_t> (ch)].lfe && ! L.speakers[static_cast<size_t> (o)].lfe
                    && std::abs (L.speakers[static_cast<size_t> (o)].az + L.speakers[static_cast<size_t> (ch)].az) < 1e-9
                    && L.speakers[static_cast<size_t> (o)].el == L.speakers[static_cast<size_t> (ch)].el)
                    for (int k = 0; k < 16; ++k)
                    {
                        const double sign = degreeOf (k) < 0 ? -1.0 : 1.0;
                        mirror = mirror && std::abs (d.matrix[static_cast<size_t> (ch * 16 + k)] - sign * d.matrix[static_cast<size_t> (o * 16 + k)]) < 1e-9;
                    }
        }
        CHECK (lfeZero && allUsed && mirror);
        // a source at a speaker: the energy vector points at that speaker
        double worstOn = 0.0;
        for (int ch = 0; ch < L.channels(); ++ch)
        {
            const auto& s = L.speakers[static_cast<size_t> (ch)];
            if (s.lfe) continue;
            const int ai = static_cast<int> (std::lround ((s.az + 180.0) / 5.0)) % 72, ei = static_cast<int> (std::lround ((s.el + 90.0) / 5.0));
            worstOn = std::max (worstOn, static_cast<double> (q.errorDeg[static_cast<size_t> (ei * 72 + ai)]));
        }
        mtest::report ("   source at a speaker: largest direction error [deg]", worstOn);
        CHECK (worstOn < c.maxOnSpeakerErr);
    }
    // max-rE does what it is for on a dense, even layout (50 speakers): the energy vector gets longer
    {
        Layout dense { "test", "test", {} };
        for (const auto& p : symmetricSphere (50))
        {
            double az, el;
            angles (p, az, el);
            dense.speakers.push_back ({ "s", az, el, false });
        }
        const auto basic = analyse (designDecoder (dense, { 3, false, Method::AllRAD }), dense);
        const auto re = analyse (designDecoder (dense, { 3, true, Method::AllRAD }), dense);
        mtest::report ("50 even speakers, N3: mean |rE| basic / max-rE (theory 0.861)", basic.meanRe);
        mtest::report ("", re.meanRe);
        mtest::report ("   E spread basic / max-rE [dB]", basic.energySpreadDb);
        mtest::report ("", re.energySpreadDb);
        CHECK (re.meanRe > basic.meanRe && re.meanRe > 0.8);
    }
    // the order helps: 7.1.4 at orders 1, 2, 3 gets more focused (|rE|)
    {
        const auto& L = *findLayout ("7.1.4");
        double prev = 0.0;
        for (int o = 1; o <= 3; ++o)
        {
            const auto q = analyse (designDecoder (L, { o, true, Method::AllRAD }), L);
            CHECK (q.meanRe > prev);
            prev = q.meanRe;
        }
        // on 11 speakers the basic weights measure about the same |rE| and spread (the speakers, not
        // the order, limit them); what max-rE does there is to keep the speakers on the opposite side of
        // the source quiet: the share of energy from speakers more than 90 degrees away, upper half
        const auto basic = analyse (designDecoder (L, { 3, false, Method::AllRAD }), L);
        const auto re = analyse (designDecoder (L, { 3, true, Method::AllRAD }), L);
        mtest::report ("7.1.4 N3: |rE| basic / max-rE, E spread basic / max-rE", basic.meanRe);
        mtest::report ("", re.meanRe);
        mtest::report ("", basic.energySpreadDb);
        mtest::report ("", re.energySpreadDb);
        auto opposite = [] (const SpeakerDecoder& d, const Layout& lay)
        {
            double back = 0.0, tot = 0.0;
            for (int a = -180; a < 180; a += 5)
                for (int e = 0; e <= 60; e += 5)
                {
                    const Vec3 dir = direction (a, e);
                    double y[kMaxChannels];
                    sh (3, dir, Norm::SN3D, y);
                    for (int c = 0; c < lay.channels(); ++c)
                    {
                        if (lay.speakers[static_cast<size_t> (c)].lfe) continue;
                        double gg = 0.0;
                        for (int k = 0; k < 16; ++k) gg += d.matrix[static_cast<size_t> (c * 16 + k)] * y[k];
                        tot += gg * gg;
                        if (dotv (direction (lay.speakers[static_cast<size_t> (c)].az, lay.speakers[static_cast<size_t> (c)].el), dir) < 0.0) back += gg * gg;
                    }
                }
            return back / tot;
        };
        for (const char* id : { "5.1", "7.1", "7.1.4", "9.1.6" })
        {
            const auto& LL = *findLayout (id);
            const double ob = opposite (designDecoder (LL, { 3, false, Method::AllRAD }), LL), orr = opposite (designDecoder (LL, { 3, true, Method::AllRAD }), LL);
            mtest::report (std::string (id) + " N3: energy from the opposite side, basic / max-rE [%]", 100.0 * ob);
            mtest::report ("", 100.0 * orr);
            if (LL.channels() > 8) CHECK (orr < 0.5 * ob);      // height layouts; on 5.1 / 7.1 it is only reported
        }
        const auto d = designDecoder (L, { 3, true, Method::AllRAD });
        CHECK (d.imaginaryBottom && ! d.imaginaryTop);   // tops at 45 degrees cover the zenith themselves
        const auto flat = designDecoder (*findLayout ("7.1"), { 3, true, Method::AllRAD });
        CHECK (flat.imaginaryBottom && flat.imaginaryTop);
    }
    // mode matching: a regular horizontal ring (4.0) at order 1 is exact in the horizontal plane
    {
        const auto& L = *findLayout ("4.0");
        const auto d = designDecoder (L, { 3, false, Method::ModeMatching });
        CHECK (d.effectiveOrder == 1);
        const auto q = analyse (d, L);
        mtest::report ("4.0 mode matching N1 basic: horizontal E spread [dB] / mean err [deg]", q.horizontalEnergySpreadDb);
        mtest::report ("", q.horizontalMeanErrorDeg);
        CHECK (q.horizontalEnergySpreadDb < 0.5 && q.horizontalMeanErrorDeg < 1.0);
        const auto d71 = designDecoder (*findLayout ("7.1"), { 3, true, Method::ModeMatching });
        CHECK (d71.effectiveOrder == 3);       // 7 speakers in a plane: 7 sectoral harmonics of order 3
        const auto d714 = designDecoder (*findLayout ("7.1.4"), { 3, true, Method::ModeMatching });
        CHECK (d714.effectiveOrder == 2);
        const auto q714 = analyse (d714, *findLayout ("7.1.4"));
        const auto qa = analyse (designDecoder (*findLayout ("7.1.4"), { 3, true, Method::AllRAD }), *findLayout ("7.1.4"));
        mtest::report ("7.1.4: E spread mode matching / AllRAD [dB]", q714.energySpreadDb);
        mtest::report ("", qa.energySpreadDb);
        CHECK (std::isfinite (q714.energySpreadDb) && qa.energySpreadDb < q714.energySpreadDb);   // why AllRAD is the default
    }
}

MTEST (M9_BinauralDecoder)
{
    const double fs = 48000.0;
    spatial::SphericalHeadModel head (fs);
    for (int order = 1; order <= 3; ++order)
    {
        const auto b = designBinaural (head, fs, { order, true, true, 110 });
        CHECK (b.order == order && static_cast<int> (b.filters.size()) == 2 * channelsFor (order) && b.length > 0 && b.length <= 1024);
        mtest::report ("binaural N" + std::to_string (order) + ": filter length [samples] / crossover [Hz] / largest diffuse EQ [dB] / gain [dB]", b.length);
        mtest::report ("", b.crossoverHz);
        mtest::report ("", b.maxEqDb);
        mtest::report ("", b.gainDb);
        // symmetry: channels even in y feed both ears alike, odd ones with opposite signs
        double asym = 0.0, norm = 0.0;
        for (int k = 0; k < channelsFor (order); ++k)
            for (int i = 0; i < b.length; ++i)
            {
                const double l = b.filter (k, 0)[static_cast<size_t> (i)], r = b.filter (k, 1)[static_cast<size_t> (i)];
                asym = std::max (asym, std::abs (l - (degreeOf (k) < 0 ? -r : r)));
                norm = std::max (norm, std::abs (l));
            }
        CHECK (asym < 1e-9 * norm);
        // interaural time difference below 700 Hz and level difference: rendered against the HRIR
        double worstItd = 0.0, worstIld = 0.0;
        std::vector<double> l, r;
        for (double az : { 30.0, 60.0, 90.0, 120.0, 150.0 })
        {
            render (b, direction (az, 0.0), l, r);
            const auto h = head.get (az, 0.0);
            for (double f : { 0.15 * b.crossoverHz, 0.3 * b.crossoverHz })
            {
                // relative to the ITD of the head itself
                const double ref = itd (h.left, h.right, f, fs);
                worstItd = std::max (worstItd, std::abs (itd (l, r, f, fs) - ref) / std::abs (ref));
            }
            const double ildR = magDb (l, 1000.0, fs) - magDb (r, 1000.0, fs);
            const double ildH = magDb (h.left, 1000.0, fs) - magDb (h.right, 1000.0, fs);
            worstIld = std::max (worstIld, std::abs (ildR - ildH));
            if (az == 90.0)
            {
                mtest::report ("   at 90 deg: ITD 500 Hz rendered / HRIR [ms]", 1000.0 * itd (l, r, 500.0, fs));
                mtest::report ("", 1000.0 * itd (h.left, h.right, 500.0, fs));
                double ild = 0.0, ildh = 0.0;
                int n = 0;
                for (double f = 2000.0; f <= 8000.0; f *= std::pow (2.0, 1.0 / 6.0))
                {
                    ild += magDb (l, f, fs) - magDb (r, f, fs);
                    ildh += magDb (h.left, f, fs) - magDb (h.right, f, fs);
                    ++n;
                }
                mtest::report ("   at 90 deg: mean ILD 2-8 kHz rendered / HRIR [dB]", ild / n);
                mtest::report ("", ildh / n);
                CHECK (std::abs (ild / n - ildh / n) < 3.0);      // MagLS keeps the head shadow
            }
        }
        // ITD within 10 % (order 1: 15 %) of the head's own at 0.15 and 0.3 x the limit, 30 - 150 degrees
        // (the model's largest error is at 90 degrees, where its delay curve has a corner)
        mtest::report ("   worst ITD error at 0.15 / 0.3 x limit [%], worst ILD error 1 kHz [dB]", 100.0 * worstItd);
        mtest::report ("", worstIld);
        CHECK (worstItd < (order == 1 ? 0.15 : 0.10));
        CHECK (worstIld < 2.0);
        // a source in front: equal ears, level 0 dB over 250 Hz - 4 kHz on average (the normalisation)
        render (b, direction (0.0, 0.0), l, r);
        CHECK (l == r || std::abs (magDb (l, 1000.0, fs) - magDb (r, 1000.0, fs)) < 1e-9);
        double mean = 0.0;
        int n = 0;
        for (double f = 250.0; f <= 4000.0; f *= std::pow (2.0, 1.0 / 12.0)) { mean += magDb (l, f, fs); ++n; }
        mtest::report ("   front: mean level 250 Hz - 4 kHz [dB]", mean / n);
        CHECK (std::abs (mean / n) < 1.5);
    }
#if MATEO_WITH_SOFA
    // a measured head (MIT KEMAR): the decoder is built from it the same way
    std::string err;
    auto sofa = spatial::SofaHrir::open (MATEO_TEST_SOFA, fs, err);
    CHECK (sofa != nullptr);
    if (sofa != nullptr)
    {
        const auto b = designBinaural (*sofa, fs, { 3, true, true, 110 });
        std::vector<double> l, r;
        render (b, direction (90.0, 0.0), l, r);
        const auto h = sofa->get (90.0, 0.0);
        mtest::report ("KEMAR N3 at 90 deg: ITD 500 Hz rendered / HRIR [ms]", 1000.0 * itd (l, r, 500.0, fs));
        mtest::report ("", 1000.0 * itd (h.left, h.right, 500.0, fs));
        CHECK (std::abs (itd (l, r, 500.0, fs) / itd (h.left, h.right, 500.0, fs) - 1.0) < 0.10);
        // level differences 2 - 8 kHz, 30 - 150 degrees: the mean error. (Exactly at 90 degrees the
        // measured head has its bright spot, which no order-3 field can hold; it is part of the mean.)
        double sumErr = 0.0;
        for (double az : { 30.0, 60.0, 90.0, 120.0, 150.0 })
        {
            render (b, direction (az, 0.0), l, r);
            const auto hh = sofa->get (az, 0.0);
            double ild = 0.0, ildh = 0.0;
            int n = 0;
            for (double f = 2000.0; f <= 8000.0; f *= std::pow (2.0, 1.0 / 6.0))
            {
                ild += magDb (l, f, fs) - magDb (r, f, fs);
                ildh += magDb (hh.left, f, fs) - magDb (hh.right, f, fs);
                ++n;
            }
            sumErr += std::abs (ild - ildh) / n;
        }
        mtest::report ("KEMAR N3: mean ILD error 2-8 kHz, 30-150 deg [dB]", sumErr / 5.0);
        CHECK (sumErr / 5.0 < 2.0);
        CHECK (b.hrirName == sofa->name());
    }
#endif
}

//==============================================================================
// real time: the convolver, the scenes, the analyzer and the stage

#include "../Source/Core/DSP/Fir.h"
#include "../Source/Core/Analysis/Analyzers.h"
#include "../Source/Core/Spatial/AmbiScene.h"
#include "../Source/Core/Monitor/AmbisonicStage.h"

#include <chrono>
#include <cstring>

namespace
{
    // a 16-channel scene of a test source, rendered in blocks
    std::vector<std::vector<double>> renderScene (ambi::TestScene& t, int K, int frames, int block = 480)
    {
        std::vector<std::vector<double>> s (static_cast<size_t> (K), std::vector<double> (static_cast<size_t> (frames)));
        std::vector<double*> p (static_cast<size_t> (K));
        for (int off = 0; off < frames; off += block)
        {
            const int n = std::min (block, frames - off);
            for (int k = 0; k < K; ++k) p[static_cast<size_t> (k)] = s[static_cast<size_t> (k)].data() + off;
            t.render (p.data(), K, n);
        }
        return s;
    }
    ambi::SceneSnapshot analyseScene (const std::vector<std::vector<double>>& s, int order, int from, int frames)
    {
        std::vector<std::vector<float>> f (s.size(), std::vector<float> (static_cast<size_t> (frames)));
        std::vector<const float*> p;
        for (size_t k = 0; k < s.size(); ++k)
        {
            for (int i = 0; i < frames; ++i) f[k][static_cast<size_t> (i)] = static_cast<float> (s[k][static_cast<size_t> (from + i)]);
            p.push_back (f[k].data());
        }
        ambi::SceneAnalyzer an;
        an.prepare (order);
        ambi::SceneSnapshot snap;
        an.analyse (p.data(), frames, snap);
        return snap;
    }
    double angleBetween (double az1, double el1, double az2, double el2)
    {
        const auto a = direction (az1, el1), b = direction (az2, el2);
        return std::acos (std::clamp (dotv (a, b), -1.0, 1.0)) * 180.0 / kPi;
    }
}

MTEST (M9_MimoConvolver)
{
    // 16 inputs to 2 outputs against the direct sum of convolutions, odd block sizes, three partitions
    const int p = 128, K = 16, len = 300, total = 4000;
    std::mt19937 g (3);
    std::uniform_real_distribution<double> u (-1.0, 1.0);
    std::vector<std::vector<double>> taps (static_cast<size_t> (K * 2));
    for (auto& t : taps) { t.resize (static_cast<size_t> (len)); for (auto& v : t) v = u (g) * 0.1; }
    dsp::RealFft fft (2 * p);
    dsp::MimoFilters f;
    f.make (taps, K, 2, p, fft);
    CHECK (f.parts == 3 && f.ins == K && f.outs == 2);
    dsp::MimoConvolver conv;
    conv.prepare (p, K, 2, 4);
    std::vector<std::vector<double>> x (static_cast<size_t> (K), std::vector<double> (static_cast<size_t> (total)));
    for (auto& c : x) for (auto& v : c) v = u (g);
    std::vector<std::vector<double>> y (2, std::vector<double> (static_cast<size_t> (total)));
    const int blocks[] = { 1, 7, 128, 200, 33, 512, 64 };
    int off = 0, bi = 0;
    long allocs = 0;
    while (off < total)
    {
        const int n = std::min (blocks[bi++ % 7], total - off);
        const double* in[K];
        for (int k = 0; k < K; ++k) in[k] = x[static_cast<size_t> (k)].data() + off;
        double* out[2] = { y[0].data() + off, y[1].data() + off };
        gAllocs = 0;
        gCountAllocs = true;
        conv.process (f, fft, in, out, n);
        gCountAllocs = false;
        allocs += gAllocs.load();
        off += n;
    }
    double worst = 0.0;
    for (int o = 0; o < 2; ++o)
        for (int i = p; i < total; ++i)
        {
            double ref = 0.0;
            for (int k = 0; k < K; ++k)
                for (int t = 0; t < len && t <= i - p; ++t) ref += taps[static_cast<size_t> (k * 2 + o)][static_cast<size_t> (t)] * x[static_cast<size_t> (k)][static_cast<size_t> (i - p - t)];
            worst = std::max (worst, std::abs (y[static_cast<size_t> (o)][static_cast<size_t> (i)] - ref));
        }
    mtest::report ("MIMO 16 -> 2 against direct convolution: largest error", worst);
    CHECK (worst < 1e-12);
    CHECK (allocs == 0 && conv.latency() == p);
    // the first p samples are the latency (silence)
    double head = 0.0;
    for (int i = 0; i < p; ++i) head = std::max (head, std::abs (y[0][static_cast<size_t> (i)]));
    CHECK (head == 0.0);

    // the multichannel ring of SPATIAL LAB
    analysis::MultiRing ring;
    ring.prepare (16, 4096);
    std::vector<double> c0 (1000), c1 (1000);
    for (int i = 0; i < 1000; ++i) { c0[static_cast<size_t> (i)] = i * 0.001; c1[static_cast<size_t> (i)] = -i * 0.001; }
    const double* pc[2] = { c0.data(), c1.data() };
    ring.push (pc, 2, 1000);
    CHECK (ring.available() == 1000);
    std::vector<std::vector<float>> o (16, std::vector<float> (1000));
    std::vector<float*> po;
    for (auto& v : o) po.push_back (v.data());
    CHECK (ring.pop (po.data(), 1000) == 1000);
    CHECK (std::abs (o[0][500] - 0.5f) < 1e-6f && std::abs (o[1][500] + 0.5f) < 1e-6f && o[5][500] == 0.0f);
    for (int t = 0; t < 5; ++t) ring.push (pc, 2, 1000);
    CHECK (ring.dropped() == 5000 - 4096);
}

MTEST (M9_ScenesAndAnalyzer)
{
    const double fs = 48000.0;
    for (int order = 1; order <= 3; ++order)
    {
        const int K = channelsFor (order);
        ambi::TestScene t;
        t.prepare (fs, order);
        t.setLevelDb (-20.0);
        // one source: the analyzer finds it (intensity and map), the field is not diffuse
        double worstDoa = 0.0, worstPeak = 0.0, worstPsi = 0.0, worstLevel = 0.0;
        for (const auto& d : std::vector<std::pair<double, double>> { { 30.0, 0.0 }, { 120.0, 20.0 }, { -75.0, 45.0 }, { 180.0, -10.0 } })
        {
            t.setKind (ambi::SceneKind::Point);
            t.setDirection (d.first, d.second);
            t.reset();
            const auto s = renderScene (t, K, 24000);
            const auto snap = analyseScene (s, order, 4800, 19200);
            CHECK (snap.valid);
            worstDoa = std::max (worstDoa, angleBetween (snap.doaAz, snap.doaEl, d.first, d.second));
            worstPeak = std::max (worstPeak, angleBetween (snap.peakAz, snap.peakEl, d.first, d.second));
            worstPsi = std::max (worstPsi, snap.diffuseness);
            worstLevel = std::max (worstLevel, std::abs (snap.wRmsDb - (-20.0)));
        }
        mtest::report ("scene N" + std::to_string (order) + ", one source: DOA err / map peak err [deg] / psi / W level err [dB]", worstDoa);
        mtest::report ("", worstPeak);
        mtest::report ("", worstPsi);
        mtest::report ("", worstLevel);
        CHECK (worstDoa < 1e-6 && worstPeak <= 3.6 && worstPsi < 1e-9 && worstLevel < 0.5);
        // diffuse field: psi near 1, W at the set level
        t.setKind (ambi::SceneKind::Diffuse);
        t.reset();
        const auto dif = renderScene (t, K, 48000);
        const auto ds = analyseScene (dif, order, 0, 48000);
        mtest::report ("   diffuse field: psi / W level [dBFS]", ds.diffuseness);
        mtest::report ("", ds.wRmsDb);
        CHECK (ds.diffuseness > 0.85 && std::abs (ds.wRmsDb + 20.0) < 0.5);
        // the map of a diffuse field is flat within a few dB, the one of a point source is not
        double lo = 0.0;
        for (float v : ds.mapDb) lo = std::min (lo, static_cast<double> (v));
        CHECK (lo > -6.0);
    }
    // a source going round: a quarter turn in 2 s
    {
        ambi::TestScene t;
        t.prepare (fs, 3);
        t.setKind (ambi::SceneKind::Orbit);
        t.setDirection (0.0, 0.0);
        t.reset();
        const auto s = renderScene (t, 16, 96000 + 4800);
        const auto snap = analyseScene (s, 3, 96000, 4800);
        mtest::report ("orbit: direction after 2 s [deg] (expected ~ 90 + 3.75 / 2)", snap.doaAz);
        CHECK (std::abs (snap.doaAz - 91.9) < 2.5);
        // the direction shown is the one of the last block's start: (100800 - 480) / 48000 s at 45 deg/s
        CHECK (std::abs (t.currentAz() - 94.05) < 0.01);
    }
    // around: nine directions in turn, silent gaps between them
    {
        ambi::TestScene t;
        t.prepare (fs, 1);
        t.setKind (ambi::SceneKind::Around);
        t.reset();
        const auto s = renderScene (t, 4, static_cast<int> (fs * 0.8 * 9));
        double worst = 0.0;
        for (int step = 0; step < 9; ++step)
        {
            const int from = static_cast<int> (fs * (0.8 * step + 0.1));
            const auto snap = analyseScene (s, 1, from, static_cast<int> (fs * 0.4));
            worst = std::max (worst, angleBetween (snap.doaAz, snap.doaEl, ambi::TestScene::aroundAz (step), ambi::TestScene::aroundEl (step)));
            // the gap is silent
            const auto gap = analyseScene (s, 1, static_cast<int> (fs * (0.8 * step + 0.62)), static_cast<int> (fs * 0.15));
            CHECK (gap.wRmsDb < -100.0);
        }
        mtest::report ("around: largest direction error over the nine steps [deg]", worst);
        CHECK (worst < 1e-6);
    }
    // the file player: a loop, a swap and a clear without locks
    {
        ambi::ScenePlayer pl;
        auto f = std::make_unique<ambi::SceneFile>();
        f->fs = fs;
        f->order = 1;
        f->ch.assign (4, std::vector<float> (1000));
        for (int i = 0; i < 1000; ++i) for (int k = 0; k < 4; ++k) f->ch[static_cast<size_t> (k)][static_cast<size_t> (i)] = static_cast<float> (k * 1000 + i);
        pl.install (std::move (f));
        std::vector<std::vector<double>> o (4, std::vector<double> (1500));
        std::vector<double*> p;
        for (auto& v : o) p.push_back (v.data());
        gAllocs = 0;
        gCountAllocs = true;
        pl.render (p.data(), 4, 1500);
        gCountAllocs = false;
        CHECK (gAllocs.load() == 0);
        CHECK (o[2][10] == 2010.0 && o[3][1200] == 3200.0 && o[0][999] == 999.0 && o[0][1000] == 0.0);
        pl.clear();
        pl.render (p.data(), 4, 100);
        CHECK (o[1][50] == 0.0 && ! pl.ready());
        pl.collectRetired();
    }
}

MTEST (M9_AmbisonicStage)
{
    const double fs = 48000.0;
    const int block = 256, order = 3, K = 16;
    const int p = monitor::AmbisonicStage::partition (fs);
    monitor::AmbisonicStage st;
    st.prepare (fs, block, order, K);
    const auto& L = *findLayout ("7.1.4");
    const auto dec = designDecoder (L, { order, true, Method::AllRAD });
    spatial::SphericalHeadModel head (fs);
    const auto bin = designBinaural (head, fs, { order, true, true, 110 });
    st.setDecoder (&dec);
    st.setBinaural (&bin);
    CHECK (st.hasDecoder() && st.hasBinaural() && ! st.hasProfile());
    CHECK (st.latencyFor (monitor::AmbiTarget::Headphones) == p && st.latencyFor (monitor::AmbiTarget::Speakers) == 0);

    ambi::TestScene scene;
    scene.prepare (fs, order);
    scene.setKind (ambi::SceneKind::Point);
    scene.setLevelDb (-20.0);
    std::vector<std::vector<double>> buf (static_cast<size_t> (K), std::vector<double> (static_cast<size_t> (block)));
    std::vector<double*> ptr;
    for (auto& v : buf) ptr.push_back (v.data());
    // runs blocks of the scene through the stage; returns the energy of every output channel over the last half
    auto run = [&] (const monitor::AmbiSettings& s, int blocks, std::vector<double>* energy = nullptr, double* maxStep = nullptr)
    {
        if (energy != nullptr) energy->assign (static_cast<size_t> (K), 0.0);
        double prev0 = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            scene.render (ptr.data(), K, block);
            st.process (ptr.data(), K, block, s);
            for (int i = 0; i < block; ++i)
            {
                if (maxStep != nullptr) { *maxStep = std::max (*maxStep, std::abs (buf[0][static_cast<size_t> (i)] - prev0)); prev0 = buf[0][static_cast<size_t> (i)]; }
                if (energy != nullptr && b >= blocks / 2)
                    for (int c = 0; c < K; ++c) (*energy)[static_cast<size_t> (c)] += buf[static_cast<size_t> (c)][static_cast<size_t> (i)] * buf[static_cast<size_t> (c)][static_cast<size_t> (i)];
            }
        }
    };

    // off (MIX): not a sample changes
    {
        monitor::AmbiSettings off;
        scene.setDirection (40.0, 10.0);
        bool same = true;
        for (int b = 0; b < 20; ++b)
        {
            scene.render (ptr.data(), K, block);
            auto copy = buf;
            st.process (ptr.data(), K, block, off);
            for (int c = 0; c < K; ++c) same = same && std::memcmp (copy[static_cast<size_t> (c)].data(), buf[static_cast<size_t> (c)].data(), sizeof (double) * block) == 0;
        }
        CHECK (same && ! st.running() && st.appliedTarget() == -1);
    }
    // speakers: a source at a speaker plays mostly from that speaker; LFE and the channels past the
    // layout stay silent
    monitor::AmbiSettings spk;
    spk.active = true;
    spk.target = monitor::AmbiTarget::Speakers;
    for (int c = 0; c < L.channels(); ++c)
    {
        const auto& s = L.speakers[static_cast<size_t> (c)];
        if (s.lfe) continue;
        scene.setDirection (s.az, s.el);
        std::vector<double> e;
        run (spk, 60, &e);
        double total = 0.0;
        for (double v : e) total += v;
        const double share = e[static_cast<size_t> (c)] / std::max (1e-30, total);
        CHECK (share > 0.35);
        CHECK (e[3] == 0.0 && e[12] == 0.0 && e[15] == 0.0);
        if (c == 0)
        {
            mtest::report ("7.1.4: source at L, energy share of L", share);
            CHECK (st.running() && st.appliedTarget() == 0 && st.appliedLatency() == 0);
        }
    }
    // rotation: yaw 90 puts a source from the front to the left (Lss, channel 4)
    {
        scene.setDirection (0.0, 0.0);
        auto rot = spk;
        rot.rotation = { 90.0, 0.0, 0.0 };
        std::vector<double> e;
        run (rot, 60, &e);
        size_t best = 0;
        for (size_t c = 1; c < e.size(); ++c) if (e[c] > e[best]) best = c;
        CHECK (best == 4);
        // a turn while playing: no step larger than the signal itself makes
        double step = 0.0;
        rot.rotation = { 0.0, 0.0, 0.0 };
        run (rot, 8, nullptr, &step);
        mtest::report ("rotation 90 -> 0 deg while playing: largest sample step on L", step);
        CHECK (step < 0.2);
    }
    // FuMa input gives the same speaker feeds as AmbiX (the same scene, converted before the stage)
    {
        scene.setDirection (-60.0, 30.0);
        const int nb = 40;
        std::vector<std::vector<std::vector<double>>> blocks;
        for (int b = 0; b < nb; ++b)
        {
            scene.render (ptr.data(), K, block);
            blocks.push_back (buf);
        }
        auto pass = [&] (bool fuma)
        {
            auto s2 = spk;
            s2.format = fuma ? ambi::Norm::FuMa : ambi::Norm::SN3D;
            std::vector<std::vector<double>> out;
            for (int b = 0; b < nb; ++b)
            {
                for (int k = 0; k < K; ++k)
                {
                    auto& dst = buf[static_cast<size_t> (fuma ? fumaIndexOfAcn (k) : k)];
                    for (int i = 0; i < block; ++i) dst[static_cast<size_t> (i)] = blocks[static_cast<size_t> (b)][static_cast<size_t> (k)][static_cast<size_t> (i)] * (fuma ? normGain (k, ambi::Norm::FuMa) : 1.0);
                }
                st.process (ptr.data(), K, block, s2);
                out.push_back (buf[0]);
            }
            return out;
        };
        pass (false);                       // settles after the earlier tests
        const auto ambix = pass (false);
        pass (true);                        // the format change fades out and in
        const auto fuma = pass (true);
        double worst = 0.0;
        for (int b = 0; b < nb; ++b)
            for (int i = 0; i < block; ++i) worst = std::max (worst, std::abs (ambix[static_cast<size_t> (b)][static_cast<size_t> (i)] - fuma[static_cast<size_t> (b)][static_cast<size_t> (i)]));
        mtest::report ("FuMa input against AmbiX, same scene: largest difference of L", worst);
        CHECK (worst < 1e-12);
    }
    // headphones: exactly the offline rendering with the filters, one partition later
    {
        auto hp = spk;
        hp.target = monitor::AmbiTarget::Headphones;
        scene.setDirection (90.0, 0.0);
        run (hp, 20);                   // the switch fades out and in
        CHECK (st.appliedTarget() == 1 && st.appliedLatency() == p);
        // a click through the running stage against the filters themselves
        for (int b = 0; b < 8; ++b)                       // let the convolver empty
        {
            for (auto& v : buf) std::fill (v.begin(), v.end(), 0.0);
            st.process (ptr.data(), K, block, hp);
        }
        std::vector<double> l, r;
        std::vector<double> got[2] = { std::vector<double> (2048, 0.0), std::vector<double> (2048, 0.0) };
        double y[kMaxChannels];
        sh (order, direction (90.0, 0.0), Norm::SN3D, y);
        for (int b = 0; b < 8; ++b)
        {
            for (int k = 0; k < K; ++k) std::fill (buf[static_cast<size_t> (k)].begin(), buf[static_cast<size_t> (k)].end(), 0.0);
            if (b == 0) for (int k = 0; k < K; ++k) buf[static_cast<size_t> (k)][0] = 0.01 * y[k];
            st.process (ptr.data(), K, block, hp);
            for (int i = 0; i < block; ++i) { got[0][static_cast<size_t> (b * block + i)] = buf[0][static_cast<size_t> (i)]; got[1][static_cast<size_t> (b * block + i)] = buf[1][static_cast<size_t> (i)]; }
        }
        render (bin, direction (90.0, 0.0), l, r);
        double worst = 0.0;
        for (int i = 0; i < 2048 - p; ++i)
        {
            const double el = i < static_cast<int> (l.size()) ? 0.01 * l[static_cast<size_t> (i)] : 0.0;
            const double er = i < static_cast<int> (r.size()) ? 0.01 * r[static_cast<size_t> (i)] : 0.0;
            worst = std::max ({ worst, std::abs (got[0][static_cast<size_t> (i + p)] - el), std::abs (got[1][static_cast<size_t> (i + p)] - er) });
        }
        double before = 0.0;
        for (int i = 0; i < p; ++i) before = std::max (before, std::abs (got[0][static_cast<size_t> (i)]));
        mtest::report ("headphones: stage against the filters (one partition later): largest error", worst);
        CHECK (worst < 1e-12 && before == 0.0);
        // and every channel past the ears is silent
        double rest = 0.0;
        for (int c = 2; c < K; ++c) for (double v : buf[static_cast<size_t> (c)]) rest = std::max (rest, std::abs (v));
        CHECK (rest == 0.0);
    }
    // a headphone profile on the binaural output (its preamp: -6 dB, no bands)
    {
        headphone::HeadphoneProfile prof;
        prof.name = "test";
        prof.preampDb = -6.0;
        prof.bands.push_back ({ 0, 1000.0, 1.0, 0.0 });    // a flat band: only the preamp is heard
        st.setProfile (&prof);
        CHECK (st.hasProfile());
        auto hp = spk;
        hp.target = monitor::AmbiTarget::Headphones;
        scene.setDirection (0.0, 0.0);
        std::vector<std::vector<std::vector<double>>> blocks;
        for (int b = 0; b < 40; ++b) { scene.render (ptr.data(), K, block); blocks.push_back (buf); }
        auto energyOf = [&] (bool eq)
        {
            hp.eq = eq;
            double e = 0.0;
            for (int pass = 0; pass < 2; ++pass)             // the first pass settles the switch
                for (int b = 0; b < 40; ++b)
                {
                    buf = blocks[static_cast<size_t> (b)];
                    for (int k = 0; k < K; ++k) ptr[static_cast<size_t> (k)] = buf[static_cast<size_t> (k)].data();
                    st.process (ptr.data(), K, block, hp);
                    if (pass == 1 && b >= 4) for (double v : buf[0]) e += v * v;
                }
            return e;
        };
        const double e0 = energyOf (false), e1 = energyOf (true);
        const double diff = 10.0 * std::log10 (e1 / e0);
        mtest::report ("headphone correction: preamp -6 dB heard as [dB]", diff);
        CHECK (std::abs (diff + 6.0) < 0.01);
        st.setProfile (nullptr);
    }
    // the limiter: a scene 20 dB too loud never passes -0.2 dBFS
    {
        scene.setLevelDb (6.0);
        scene.setDirection (30.0, 0.0);
        auto hp = spk;
        double peak = 0.0;
        for (int b = 0; b < 40; ++b)
        {
            scene.render (ptr.data(), K, block);
            st.process (ptr.data(), K, block, hp);
            if (b > 10) for (int c = 0; c < K; ++c) for (double v : buf[static_cast<size_t> (c)]) peak = std::max (peak, std::abs (v));
        }
        mtest::report ("limiter: output peak of a scene at +6 dBFS [dBFS]", 20.0 * std::log10 (peak));
        CHECK (peak <= std::pow (10.0, -0.2 / 20.0) + 1e-12 && st.limiterDb() > 1.0);
        scene.setLevelDb (-20.0);
    }
    // an offline export of a headphone instance: nothing decoded, the scene delayed by the announced latency
    {
        monitor::AmbiSettings off;
        off.latency = p;
        for (int b = 0; b < 10; ++b) { scene.render (ptr.data(), K, block); st.process (ptr.data(), K, block, off); }
        CHECK (! st.running() && st.appliedLatency() == p);
        std::vector<double> x (static_cast<size_t> (block * 4), 0.0), out (static_cast<size_t> (block * 4), 0.0);
        for (int i = 0; i < block * 4; ++i) x[static_cast<size_t> (i)] = std::sin (0.01 * i);
        for (int b = 0; b < 4; ++b)
        {
            for (int k = 0; k < K; ++k) std::copy (x.begin() + b * block, x.begin() + (b + 1) * block, buf[static_cast<size_t> (k)].begin());
            st.process (ptr.data(), K, block, off);
            std::copy (buf[5].begin(), buf[5].end(), out.begin() + b * block);
        }
        double worst = 0.0;
        for (int i = p + block; i < block * 4; ++i) worst = std::max (worst, std::abs (out[static_cast<size_t> (i)] - x[static_cast<size_t> (i - p)]));
        CHECK (worst < 1e-15);
    }
    // the audio thread never allocates, and the cost of order 3 to headphones
    {
        auto hp = spk;
        hp.target = monitor::AmbiTarget::Headphones;
        hp.rotation = { 10.0, 0.0, 0.0 };
        run (hp, 20);
        gAllocs = 0;
        gCountAllocs = true;
        const auto t0 = std::chrono::steady_clock::now();
        const int blocks = static_cast<int> (fs * 10.0 / block);
        for (int b = 0; b < blocks; ++b)
        {
            hp.rotation.yaw = 10.0 + 0.01 * b;          // turning all the time (worst case)
            st.process (ptr.data(), K, block, hp);
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        gCountAllocs = false;
        mtest::report ("order 3 to headphones, turning: allocations in 10 s", static_cast<double> (gAllocs.load()));
        mtest::report ("order 3 to headphones, turning: cost [% of real time]", 100.0 * secs / 10.0);
        CHECK (gAllocs.load() == 0 && secs < 1.0);
    }
}
