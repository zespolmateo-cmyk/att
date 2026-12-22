// Mateo Infinity Pro - Ambisonics decoders (etap M9)
#include "AmbiDecoder.h"
#include "../DSP/Fir.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>

namespace mateo::ambi
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDeg = kPi / 180.0;
    using cd = std::complex<double>;

    Vec3 cross (const Vec3& a, const Vec3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    double dot (const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    Vec3 sub (const Vec3& a, const Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    Vec3 normalised (Vec3 v)
    {
        const double l = std::sqrt (dot (v, v));
        return l > 1e-15 ? Vec3 { v.x / l, v.y / l, v.z / l } : Vec3 {};
    }
    double angleDeg (const Vec3& a, const Vec3& b)
    {
        const double c = dot (normalised (a), normalised (b));
        return std::acos (std::clamp (c, -1.0, 1.0)) / kDeg;
    }

    Speaker sp (const char* n, double az, double el = 0.0) { return { n, az, el, false }; }
    Speaker lfe() { return { "LFE", 0.0, 0.0, true }; }
}

int Layout::loudspeakers() const noexcept
{
    int n = 0;
    for (const auto& s : speakers) if (! s.lfe) ++n;
    return n;
}

const std::vector<Layout>& layouts()
{
    static const std::vector<Layout> l {
        { "2.0", "Stereo 2.0", { sp ("L", 30), sp ("P", -30) } },
        { "4.0", "Kwadro 4.0", { sp ("L", 45), sp ("P", -45), sp ("Ls", 135), sp ("Ps", -135) } },
        { "5.1", "5.1 (ITU)", { sp ("L", 30), sp ("P", -30), sp ("C", 0), lfe(), sp ("Ls", 110), sp ("Ps", -110) } },
        { "7.1", "7.1 (ITU)", { sp ("L", 30), sp ("P", -30), sp ("C", 0), lfe(), sp ("Lss", 90), sp ("Pss", -90), sp ("Lrs", 135), sp ("Prs", -135) } },
        { "5.1.2", "5.1.2 (Dolby Atmos)", { sp ("L", 30), sp ("P", -30), sp ("C", 0), lfe(), sp ("Ls", 110), sp ("Ps", -110), sp ("Ltm", 90, 45), sp ("Ptm", -90, 45) } },
        { "5.1.4", "5.1.4 (Dolby Atmos)", { sp ("L", 30), sp ("P", -30), sp ("C", 0), lfe(), sp ("Ls", 110), sp ("Ps", -110),
                                            sp ("Ltf", 45, 45), sp ("Ptf", -45, 45), sp ("Ltr", 135, 45), sp ("Ptr", -135, 45) } },
        { "7.1.2", "7.1.2 (Dolby Atmos)", { sp ("L", 30), sp ("P", -30), sp ("C", 0), lfe(), sp ("Lss", 90), sp ("Pss", -90), sp ("Lrs", 135), sp ("Prs", -135),
                                            sp ("Ltm", 90, 45), sp ("Ptm", -90, 45) } },
        { "7.1.4", "7.1.4 (Dolby Atmos)", { sp ("L", 30), sp ("P", -30), sp ("C", 0), lfe(), sp ("Lss", 90), sp ("Pss", -90), sp ("Lrs", 135), sp ("Prs", -135),
                                            sp ("Ltf", 45, 45), sp ("Ptf", -45, 45), sp ("Ltr", 135, 45), sp ("Ptr", -135, 45) } },
        { "9.1.6", "9.1.6 (Dolby Atmos)", { sp ("L", 30), sp ("P", -30), sp ("C", 0), lfe(), sp ("Lss", 90), sp ("Pss", -90), sp ("Lrs", 135), sp ("Prs", -135),
                                            sp ("Lw", 60), sp ("Pw", -60), sp ("Ltf", 45, 45), sp ("Ptf", -45, 45), sp ("Ltm", 90, 45), sp ("Ptm", -90, 45),
                                            sp ("Ltr", 135, 45), sp ("Ptr", -135, 45) } } };
    return l;
}

const Layout* findLayout (const std::string& id)
{
    for (const auto& l : layouts()) if (l.id == id) return &l;
    return nullptr;
}

//==============================================================================
void Vbap::build (const std::vector<Vec3>& points)
{
    // every triple of points whose plane has no point outside is a face of the convex hull; four or
    // more points in one face plane (the trapezoid of a mirrored pair of ear-level and a mirrored pair
    // of height speakers) give every one of their triangles, so both diagonals are present and the
    // panning stays left / right symmetric
    pts.clear();
    for (const auto& p : points) pts.push_back (normalised (p));
    faces.clear();
    inverses.clear();
    const int n = static_cast<int> (pts.size());
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j)
            for (int k = j + 1; k < n; ++k)
            {
                Vec3 nv = cross (sub (pts[static_cast<size_t> (j)], pts[static_cast<size_t> (i)]), sub (pts[static_cast<size_t> (k)], pts[static_cast<size_t> (i)]));
                const double len = std::sqrt (dot (nv, nv));
                if (len < 1e-9) continue;
                nv = { nv.x / len, nv.y / len, nv.z / len };
                if (dot (nv, pts[static_cast<size_t> (i)]) < 0.0) nv = { -nv.x, -nv.y, -nv.z };
                if (dot (nv, pts[static_cast<size_t> (i)]) < 1e-9) continue;      // a plane through the centre
                bool hull = true;
                for (int m = 0; m < n && hull; ++m)
                {
                    if (m == i || m == j || m == k) continue;
                    if (dot (nv, sub (pts[static_cast<size_t> (m)], pts[static_cast<size_t> (i)])) > 1e-9) hull = false;
                }
                if (! hull) continue;
                const Vec3& a = pts[static_cast<size_t> (i)];
                const Vec3& b = pts[static_cast<size_t> (j)];
                const Vec3& c = pts[static_cast<size_t> (k)];
                std::vector<double> mtx { a.x, b.x, c.x, a.y, b.y, c.y, a.z, b.z, c.z };
                if (! invert (mtx, 3)) continue;
                faces.push_back ({ i, j, k });
                std::array<double, 9> inv {};
                std::copy (mtx.begin(), mtx.end(), inv.begin());
                inverses.push_back (inv);
            }
}

bool Vbap::gains (const Vec3& dir, std::vector<double>& g) const
{
    g.assign (pts.size(), 0.0);
    // the mean of every triangle that holds the direction (one, or two in a face of four points)
    int count = 0, best = -1;
    double bestMin = -1e9, bg[3] {};
    for (size_t f = 0; f < faces.size(); ++f)
    {
        const auto& m = inverses[f];
        const double t[3] = { m[0] * dir.x + m[1] * dir.y + m[2] * dir.z,
                              m[3] * dir.x + m[4] * dir.y + m[5] * dir.z,
                              m[6] * dir.x + m[7] * dir.y + m[8] * dir.z };
        const double mn = std::min ({ t[0], t[1], t[2] });
        if (mn > bestMin) { bestMin = mn; best = static_cast<int> (f); bg[0] = t[0]; bg[1] = t[1]; bg[2] = t[2]; }
        if (mn < -1e-9) continue;
        const double p = std::sqrt (t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        for (int v = 0; v < 3; ++v) g[static_cast<size_t> (faces[f][static_cast<size_t> (v)])] += std::max (0.0, t[v]) / std::max (1e-15, p);
        ++count;
    }
    if (count == 0)
    {
        if (best < 0 || bestMin < -1e-6) return false;
        const double p = std::sqrt (bg[0] * bg[0] + bg[1] * bg[1] + bg[2] * bg[2]);
        for (int v = 0; v < 3; ++v) g[static_cast<size_t> (faces[static_cast<size_t> (best)][static_cast<size_t> (v)])] = std::max (0.0, bg[v]) / std::max (1e-15, p);
        return true;
    }
    double p = 0.0;
    for (double v : g) p += v * v;
    p = std::sqrt (p);
    for (auto& v : g) v /= std::max (1e-15, p);
    return true;
}

//==============================================================================
SpeakerDecoder designDecoder (const Layout& layout, const DecoderOptions& o)
{
    SpeakerDecoder d;
    d.layoutId = layout.id;
    d.order = std::clamp (o.order, 1, kMaxOrder);
    d.effectiveOrder = d.order;
    d.maxRe = o.maxRe;
    // two speakers cannot surround anything: a pair of virtual cardioids (also for a measured pair)
    d.method = layout.loudspeakers() <= 2 ? Method::Cardioids : (o.method == Method::Cardioids ? Method::AllRAD : o.method);
    d.channels = layout.channels();
    d.matrix.assign (static_cast<size_t> (d.channels * kMaxChannels), 0.0);
    std::vector<int> real;
    std::vector<Vec3> dirs;
    for (int c = 0; c < d.channels; ++c)
        if (! layout.speakers[static_cast<size_t> (c)].lfe)
        {
            real.push_back (c);
            dirs.push_back (direction (layout.speakers[static_cast<size_t> (c)].az, layout.speakers[static_cast<size_t> (c)].el));
        }
    const int S = static_cast<int> (real.size());
    auto row = [&d] (int ch) { return d.matrix.data() + ch * kMaxChannels; };

    if (d.method == Method::Cardioids)
    {
        // two virtual cardioids (first order) pointing to the sides of the speakers (+-90 for +-30)
        d.effectiveOrder = 1;
        for (int s = 0; s < S; ++s)
        {
            const double az = layout.speakers[static_cast<size_t> (real[static_cast<size_t> (s)])].az;
            const Vec3 aim = direction (az * 3.0, 0.0);
            double* r = row (real[static_cast<size_t> (s)]);
            r[0] = 0.5;
            r[1] = 0.5 * aim.y;    // Y
            r[2] = 0.5 * aim.z;    // Z
            r[3] = 0.5 * aim.x;    // X
        }
    }
    else if (d.method == Method::ModeMatching)
    {
        // a layout in one plane reproduces only the horizontal (sectoral, |m| = n) harmonics
        bool flat = true;
        for (int s = 0; s < S; ++s) flat = flat && std::abs (layout.speakers[static_cast<size_t> (real[static_cast<size_t> (s)])].el) < 1.0;
        auto columns = [flat] (int order)
        {
            std::vector<int> c;
            for (int k = 0; k < channelsFor (order); ++k)
                if (! flat || std::abs (degreeOf (k)) == orderOf (k)) c.push_back (k);
            return c;
        };
        int n = d.order;
        while (n > 1 && static_cast<int> (columns (n).size()) > S) --n;
        d.effectiveOrder = n;
        const auto cols = columns (n);
        const int K = static_cast<int> (cols.size());
        const auto w = o.maxRe ? maxReWeights (n) : std::array<double, kMaxOrder + 1> { 1.0, 1.0, 1.0, 1.0 };
        // pinv of the N3D harmonics at the speakers (S x K), Tikhonov-regularised (1 % of the mean
        // diagonal of A^T A) so that a layout with a gap (no speakers below) stays finite
        std::vector<double> A (static_cast<size_t> (S * K));
        double y[kMaxChannels];
        for (int s = 0; s < S; ++s)
        {
            sh (n, dirs[static_cast<size_t> (s)], Norm::N3D, y);
            for (int k = 0; k < K; ++k) A[static_cast<size_t> (s * K + k)] = y[cols[static_cast<size_t> (k)]];
        }
        std::vector<double> ata (static_cast<size_t> (K * K), 0.0);
        double tr = 0.0;
        for (int i = 0; i < K; ++i)
            for (int j = 0; j < K; ++j)
            {
                double v = 0.0;
                for (int s = 0; s < S; ++s) v += A[static_cast<size_t> (s * K + i)] * A[static_cast<size_t> (s * K + j)];
                ata[static_cast<size_t> (i * K + j)] = v;
                if (i == j) tr += v;
            }
        for (int i = 0; i < K; ++i) ata[static_cast<size_t> (i * K + i)] += 0.01 * tr / K;
        if (invert (ata, K))
            for (int s = 0; s < S; ++s)
                for (int k = 0; k < K; ++k)
                {
                    // g = (A^T A + l I)^-1 A^T a_N3D, a_N3D = sqrt (2n+1) a_SN3D, with the order weights
                    double v = 0.0;
                    for (int j = 0; j < K; ++j) v += ata[static_cast<size_t> (k * K + j)] * A[static_cast<size_t> (s * K + j)];
                    const int acn = cols[static_cast<size_t> (k)];
                    row (real[static_cast<size_t> (s)])[acn] = v * std::sqrt (2.0 * orderOf (acn) + 1.0) * w[static_cast<size_t> (orderOf (acn))];
                }
    }
    else
    {
        // AllRAD: imaginary speakers where the layout leaves the poles open
        double maxEl = -90.0, minEl = 90.0;
        for (int s = 0; s < S; ++s)
        {
            maxEl = std::max (maxEl, layout.speakers[static_cast<size_t> (real[static_cast<size_t> (s)])].el);
            minEl = std::min (minEl, layout.speakers[static_cast<size_t> (real[static_cast<size_t> (s)])].el);
        }
        auto hullPts = dirs;
        int top = -1, bottom = -1;
        if (maxEl < 30.0) { top = static_cast<int> (hullPts.size()); hullPts.push_back ({ 0.0, 0.0, 1.0 }); d.imaginaryTop = true; }
        if (minEl > -60.0) { bottom = static_cast<int> (hullPts.size()); hullPts.push_back ({ 0.0, 0.0, -1.0 }); d.imaginaryBottom = true; }
        Vbap vbap;
        vbap.build (hullPts);
        d.triangles = vbap.triangles();
        std::vector<int> topNeighbours;
        if (top >= 0)
        {
            for (const auto& f : vbap.faceList())
                if (f[0] == top || f[1] == top || f[2] == top)
                    for (int v : f)
                        if (v != top && v != bottom && std::find (topNeighbours.begin(), topNeighbours.end(), v) == topNeighbours.end()) topNeighbours.push_back (v);
        }
        const auto virt = symmetricSphere (240);
        const int V = static_cast<int> (virt.size());
        const int K = channelsFor (d.order);
        const auto w = o.maxRe ? maxReWeights (d.order) : std::array<double, kMaxOrder + 1> { 1.0, 1.0, 1.0, 1.0 };
        std::vector<double> g;
        double y[kMaxChannels];
        for (int v = 0; v < V; ++v)
        {
            if (! vbap.gains (virt[static_cast<size_t> (v)], g)) continue;
            if (top >= 0 && ! topNeighbours.empty())
            {
                const double share = g[static_cast<size_t> (top)] / std::sqrt (static_cast<double> (topNeighbours.size()));
                for (int nb : topNeighbours) g[static_cast<size_t> (nb)] += share;
            }
            sh (d.order, virt[static_cast<size_t> (v)], Norm::SN3D, y);
            for (int s = 0; s < S; ++s)
            {
                const double gs = g[static_cast<size_t> (s)];
                if (gs == 0.0) continue;
                double* r = row (real[static_cast<size_t> (s)]);
                for (int k = 0; k < K; ++k)
                {
                    const int n = orderOf (k);
                    r[k] += gs * y[k] * (2.0 * n + 1.0) * w[static_cast<size_t> (n)] / V;
                }
            }
        }
    }
    // a mean energy of 1 over the sphere
    {
        const auto test = fibonacciSphere (400);
        double e = 0.0, y[kMaxChannels];
        for (const auto& t : test)
        {
            sh (d.order, t, Norm::SN3D, y);
            for (int c = 0; c < d.channels; ++c)
            {
                double g = 0.0;
                for (int k = 0; k < channelsFor (d.order); ++k) g += row (c)[k] * y[k];
                e += g * g;
            }
        }
        e /= static_cast<double> (test.size());
        d.gain = e > 1e-15 ? 1.0 / std::sqrt (e) : 1.0;
        for (auto& v : d.matrix) v *= d.gain;
    }
    return d;
}

DecoderQuality analyse (const SpeakerDecoder& d, const Layout& layout)
{
    DecoderQuality q;
    const int A = q.azSteps, E = q.elSteps;
    q.energyDb.assign (static_cast<size_t> (A * E), 0.0f);
    q.reLength = q.energyDb;
    q.errorDeg = q.energyDb;
    std::vector<Vec3> u (static_cast<size_t> (d.channels));
    for (int c = 0; c < d.channels; ++c)
        u[static_cast<size_t> (c)] = direction (layout.speakers[static_cast<size_t> (c)].az, layout.speakers[static_cast<size_t> (c)].el);
    double wsum = 0.0, reSum = 0.0, errSum = 0.0, errMax = 0.0, eMin = 1e9, eMax = -1e9;
    double hRe = 0.0, hErr = 0.0, hMax = 0.0, hMin = 1e9, hMaxE = -1e9;
    int hN = 0;
    double y[kMaxChannels];
    for (int e = 0; e < E; ++e)
        for (int a = 0; a < A; ++a)
        {
            const double az = -180.0 + 5.0 * a, el = -90.0 + 5.0 * e;
            const Vec3 dir = direction (az, el);
            sh (d.order, dir, Norm::SN3D, y);
            double en = 0.0;
            Vec3 re { 0.0, 0.0, 0.0 };
            for (int c = 0; c < d.channels; ++c)
            {
                if (layout.speakers[static_cast<size_t> (c)].lfe) continue;
                double g = 0.0;
                for (int k = 0; k < channelsFor (d.order); ++k) g += d.matrix[static_cast<size_t> (c * kMaxChannels + k)] * y[k];
                const double g2 = g * g;
                en += g2;
                re.x += g2 * u[static_cast<size_t> (c)].x;
                re.y += g2 * u[static_cast<size_t> (c)].y;
                re.z += g2 * u[static_cast<size_t> (c)].z;
            }
            const double len = en > 1e-15 ? std::sqrt (dot (re, re)) / en : 0.0;
            const double err = en > 1e-15 ? angleDeg (re, dir) : 180.0;
            const double eDb = 10.0 * std::log10 (std::max (1e-12, en));
            const auto idx = static_cast<size_t> (e * A + a);
            q.energyDb[idx] = static_cast<float> (eDb);
            q.reLength[idx] = static_cast<float> (len);
            q.errorDeg[idx] = static_cast<float> (err);
            if (el >= 0.0)
            {
                const double w = std::max (0.01, std::cos (el * kDeg));
                wsum += w;
                reSum += w * len;
                errSum += w * err;
                errMax = std::max (errMax, err);
                eMin = std::min (eMin, eDb);
                eMax = std::max (eMax, eDb);
            }
            if (el == 0.0)
            {
                hRe += len;
                hErr += err;
                hMax = std::max (hMax, err);
                hMin = std::min (hMin, eDb);
                hMaxE = std::max (hMaxE, eDb);
                ++hN;
            }
        }
    q.meanRe = reSum / std::max (1e-9, wsum);
    q.meanErrorDeg = errSum / std::max (1e-9, wsum);
    q.maxErrorDeg = errMax;
    q.energySpreadDb = eMax - eMin;
    q.horizontalMeanRe = hRe / std::max (1, hN);
    q.horizontalMeanErrorDeg = hErr / std::max (1, hN);
    q.horizontalMaxErrorDeg = hMax;
    q.horizontalEnergySpreadDb = hMaxE - hMin;
    return q;
}

//==============================================================================
BinauralDecoder designBinaural (const spatial::HrirSource& hrir, double fs, const BinauralOptions& o)
{
    BinauralDecoder b;
    b.order = std::clamp (o.order, 1, kMaxOrder);
    b.fs = fs;
    b.hrirName = hrir.name();
    const int K = channelsFor (b.order);
    const auto virt = symmetricSphere (std::max (2 * channelsFor (b.order), o.virtualSpeakers));
    const int V = static_cast<int> (virt.size());

    // the HRIRs of the virtual speakers
    std::vector<spatial::Hrir> h (static_cast<size_t> (V));
    size_t maxLen = 16;
    for (int v = 0; v < V; ++v)
    {
        double az, el;
        angles (virt[static_cast<size_t> (v)], az, el);
        h[static_cast<size_t> (v)] = hrir.get (az, el);
        maxLen = std::max ({ maxLen, h[static_cast<size_t> (v)].left.size(), h[static_cast<size_t> (v)].right.size() });
    }
    int nfft = 256;
    while (nfft < static_cast<int> (2 * maxLen + 512)) nfft *= 2;
    const int bins = nfft / 2 + 1;
    dsp::RealFft fft;
    fft.prepare (nfft);
    std::vector<cd> work (static_cast<size_t> (nfft / 2));
    std::vector<double> frame (static_cast<size_t> (nfft));
    constexpr int kPre = 32;                        // room for the spread of the zero-phase weights
    auto spectrum = [&] (const std::vector<double>& x, std::vector<cd>& out)
    {
        std::fill (frame.begin(), frame.end(), 0.0);
        for (size_t i = 0; i < x.size() && i + kPre < frame.size(); ++i) frame[i + kPre] = x[i];
        out.resize (static_cast<size_t> (bins));
        fft.forward (frame.data(), out.data(), work.data());
    };
    std::vector<std::vector<cd>> HL (static_cast<size_t> (V)), HR (static_cast<size_t> (V));
    for (int v = 0; v < V; ++v)
    {
        spectrum (h[static_cast<size_t> (v)].left, HL[static_cast<size_t> (v)]);
        spectrum (h[static_cast<size_t> (v)].right, HR[static_cast<size_t> (v)]);
    }

    // least-squares fit of the HRTFs of the virtual speakers with order-N harmonics: F = pinv (Y) H.
    // Above the limit N c / (2 pi r) the order cannot hold the phase of the far ear any more; there
    // MagLS (Schoerkhuber, Zaunschirm, Hoeldrich, DAGA 2018) fits only the magnitudes, with the phase
    // carried on from the previous frequency (keeps the level differences, removes the dull top).
    // Without MagLS: the plain fit everywhere and max-rE weights above the limit.
    b.crossoverHz = b.order * 343.0 / (2.0 * kPi * 0.0875);
    b.magLs = o.magLs;
    std::vector<double> Y (static_cast<size_t> (V * K));
    for (int v = 0; v < V; ++v)
    {
        double y[kMaxChannels];
        sh (b.order, virt[static_cast<size_t> (v)], Norm::SN3D, y);
        for (int k = 0; k < K; ++k) Y[static_cast<size_t> (v * K + k)] = y[k];
    }
    const auto P = pseudoInverse (Y, V, K);         // K x V
    // the common delay of the set (peak of the summed energy of all responses) is taken out before the
    // fit and put back after it: the phase MagLS carries from one frequency to the next is then the
    // small interaural part only, and the filters stay causal
    double tau0 = 0.0;
    {
        std::vector<double> env (maxLen, 0.0);
        for (const auto& x : h)
        {
            for (size_t i = 0; i < x.left.size(); ++i) env[i] += x.left[i] * x.left[i];
            for (size_t i = 0; i < x.right.size(); ++i) env[i] += x.right[i] * x.right[i];
        }
        tau0 = static_cast<double> (std::max_element (env.begin(), env.end()) - env.begin()) + kPre;
    }
    auto delayTerm = [&] (int i, double sign) { return std::polar (1.0, sign * 2.0 * kPi * i * tau0 / nfft); };
    for (int v = 0; v < V; ++v)
        for (int i = 0; i < bins; ++i)
        {
            HL[static_cast<size_t> (v)][static_cast<size_t> (i)] *= delayTerm (i, 1.0);
            HR[static_cast<size_t> (v)][static_cast<size_t> (i)] *= delayTerm (i, 1.0);
        }
    std::vector<std::vector<cd>> F (static_cast<size_t> (K * 2), std::vector<cd> (static_cast<size_t> (bins)));
    const int cutBin = std::clamp (static_cast<int> (std::ceil (b.crossoverHz * nfft / fs)), 1, bins);
    std::vector<cd> target (static_cast<size_t> (V));
    for (int ear = 0; ear < 2; ++ear)
    {
        const auto& H = ear == 0 ? HL : HR;
        for (int i = 0; i < bins; ++i)
        {
            const bool mag = o.magLs && i >= cutBin;
            for (int v = 0; v < V; ++v)
            {
                const cd h = H[static_cast<size_t> (v)][static_cast<size_t> (i)];
                if (! mag) { target[static_cast<size_t> (v)] = h; continue; }
                cd prev {};
                for (int k = 0; k < K; ++k) prev += Y[static_cast<size_t> (v * K + k)] * F[static_cast<size_t> (k * 2 + ear)][static_cast<size_t> (i - 1)];
                target[static_cast<size_t> (v)] = std::polar (std::abs (h), std::arg (prev));
            }
            for (int k = 0; k < K; ++k)
            {
                cd s {};
                for (int v = 0; v < V; ++v) s += P[static_cast<size_t> (k * V + v)] * target[static_cast<size_t> (v)];
                F[static_cast<size_t> (k * 2 + ear)][static_cast<size_t> (i)] = s;
            }
        }
    }
    for (auto& x : F)
        for (int i = 0; i < bins; ++i) x[static_cast<size_t> (i)] *= delayTerm (i, -1.0);
    if (! o.magLs)
    {
        const auto re = maxReWeights (b.order);
        for (int k = 0; k < K; ++k)
            for (int i = 0; i < bins; ++i)
            {
                const double t = std::clamp (std::log2 (std::max (fs * i / nfft, 1.0) / b.crossoverHz) + 0.5, 0.0, 1.0);
                const double sm = 0.5 - 0.5 * std::cos (kPi * t);
                const double wgt = (1.0 - sm) + sm * re[static_cast<size_t> (orderOf (k))];
                F[static_cast<size_t> (k * 2)][static_cast<size_t> (i)] *= wgt;
                F[static_cast<size_t> (k * 2 + 1)][static_cast<size_t> (i)] *= wgt;
            }
    }

    // rendered response of a direction, both ears (power, averaged)
    auto renderedPower = [&] (const Vec3& d, std::vector<double>& p)
    {
        double yy[kMaxChannels];
        sh (b.order, d, Norm::SN3D, yy);
        p.assign (static_cast<size_t> (bins), 0.0);
        for (int i = 0; i < bins; ++i)
        {
            cd l {}, r {};
            for (int k = 0; k < K; ++k)
            {
                l += yy[k] * F[static_cast<size_t> (k * 2)][static_cast<size_t> (i)];
                r += yy[k] * F[static_cast<size_t> (k * 2 + 1)][static_cast<size_t> (i)];
            }
            p[static_cast<size_t> (i)] = 0.5 * (std::norm (l) + std::norm (r));
        }
    };
    // diffuse-field equalisation: rendered against measured, over the virtual directions
    if (o.diffuseEq)
    {
        std::vector<double> dfR (static_cast<size_t> (bins), 0.0), dfO (static_cast<size_t> (bins), 0.0), p;
        for (int v = 0; v < V; ++v)
        {
            renderedPower (virt[static_cast<size_t> (v)], p);
            for (int i = 0; i < bins; ++i)
            {
                dfR[static_cast<size_t> (i)] += p[static_cast<size_t> (i)];
                dfO[static_cast<size_t> (i)] += 0.5 * (std::norm (HL[static_cast<size_t> (v)][static_cast<size_t> (i)]) + std::norm (HR[static_cast<size_t> (v)][static_cast<size_t> (i)]));
            }
        }
        // 1/3 octave smoothing of both, then the ratio (limited to +-9 dB)
        auto smooth = [&] (const std::vector<double>& x)
        {
            std::vector<double> s (x.size());
            for (int i = 0; i < bins; ++i)
            {
                const double f = std::max (1.0, static_cast<double> (i));
                const int lo = std::max (0, static_cast<int> (f * std::pow (2.0, -1.0 / 6.0)));
                const int hi = std::min (bins - 1, static_cast<int> (std::ceil (f * std::pow (2.0, 1.0 / 6.0))));
                double sum = 0.0;
                for (int j = lo; j <= hi; ++j) sum += x[static_cast<size_t> (j)];
                s[static_cast<size_t> (i)] = sum / (hi - lo + 1);
            }
            return s;
        };
        const auto sR = smooth (dfR), sO = smooth (dfO);
        for (int i = 0; i < bins; ++i)
        {
            const double f = fs * i / nfft;
            double eqDb = 10.0 * std::log10 (std::max (1e-20, sO[static_cast<size_t> (i)]) / std::max (1e-20, sR[static_cast<size_t> (i)]));
            eqDb = std::clamp (eqDb, -9.0, 9.0);
            if (f < 100.0) eqDb *= std::clamp ((f - 20.0) / 80.0, 0.0, 1.0);       // no correction of the lowest end
            if (f >= 200.0 && f <= 16000.0) b.maxEqDb = std::max (b.maxEqDb, std::abs (eqDb));
            const double g = std::pow (10.0, eqDb / 20.0);
            for (auto& x : F) x[static_cast<size_t> (i)] *= g;
        }
    }
    // loudness: a source in front plays with a mean power of 1 over 250 Hz - 4 kHz
    {
        std::vector<double> p;
        renderedPower ({ 1.0, 0.0, 0.0 }, p);
        double s = 0.0;
        int cnt = 0;
        for (int i = 0; i < bins; ++i)
        {
            const double f = fs * i / nfft;
            if (f >= 250.0 && f <= 4000.0) { s += p[static_cast<size_t> (i)]; ++cnt; }
        }
        const double gain = s > 1e-20 ? 1.0 / std::sqrt (s / std::max (1, cnt)) : 1.0;
        b.gainDb = 20.0 * std::log10 (gain);
        for (auto& x : F) for (auto& v : x) v *= gain;
    }
    // back to impulse responses; shortened after the last sound with a half-Hann fade
    std::vector<std::vector<double>> t (static_cast<size_t> (K * 2), std::vector<double> (static_cast<size_t> (nfft)));
    double peak = 0.0;
    for (int f = 0; f < K * 2; ++f)
    {
        fft.inverse (F[static_cast<size_t> (f)].data(), t[static_cast<size_t> (f)].data(), work.data());
        for (double v : t[static_cast<size_t> (f)]) peak = std::max (peak, std::abs (v));
    }
    int first = nfft, last = 0;
    for (const auto& x : t)
        for (int i = 0; i < nfft / 2; ++i)
            if (std::abs (x[static_cast<size_t> (i)]) > peak * 1e-3) { first = std::min (first, i); last = std::max (last, i); }
    const int lead = std::max (0, first - 16);
    int len = std::min (nfft / 2, last - lead + 64);
    len = (len + 63) / 64 * 64;
    b.length = len;
    b.leadSamples = first - lead;
    b.filters.assign (static_cast<size_t> (K * 2), std::vector<double> (static_cast<size_t> (len), 0.0));
    const int fade = 32;
    for (int f = 0; f < K * 2; ++f)
        for (int i = 0; i < len; ++i)
        {
            double v = t[static_cast<size_t> (f)][static_cast<size_t> (lead + i)];
            if (i >= len - fade) v *= 0.5 + 0.5 * std::cos (kPi * (i - (len - fade)) / fade);
            b.filters[static_cast<size_t> (f)][static_cast<size_t> (i)] = v;
        }
    return b;
}

} // namespace mateo::ambi
