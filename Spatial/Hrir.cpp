// Mateo Infinity Pro - head related impulse responses
#include "Hrir.h"
#include "../Common/MathUtil.h"

#include <algorithm>
#include <cmath>

#if MATEO_WITH_SOFA
#include <mysofa.h>
#endif

namespace mateo::spatial
{

namespace
{
    constexpr int kHalf = 16;      // half length of the fractional delay kernel

    double sinc (double x) { return std::abs (x) < 1e-12 ? 1.0 : std::sin (constants::pi * x) / (constants::pi * x); }

    // kernel for a delay of frac (0..1) samples: taps at n = -kHalf+1 .. kHalf
    void kernel (double frac, double* k)
    {
        for (int n = -kHalf + 1; n <= kHalf; ++n)
        {
            const double x = n - frac;
            const double w = 0.5 + 0.5 * std::cos (constants::pi * x / (kHalf + 1));   // Hann over +-(kHalf+1)
            k[n + kHalf - 1] = sinc (x) * w;
        }
    }

    struct Vec { double x, y, z; };
    Vec direction (double azDeg, double elDeg)
    {
        const double az = azDeg * constants::pi / 180.0, el = elDeg * constants::pi / 180.0;
        return { std::cos (el) * std::cos (az), std::cos (el) * std::sin (az), std::sin (el) };
    }
}

void addDelayed (std::vector<double>& ir, const std::vector<double>& h, double delay, double gain)
{
    if (delay < 0.0) delay = 0.0;
    const int whole = static_cast<int> (std::floor (delay));
    double k[2 * kHalf];
    kernel (delay - whole, k);
    const int need = whole + kHalf + static_cast<int> (h.size()) + 1;
    if (static_cast<int> (ir.size()) < need) ir.resize (static_cast<size_t> (need), 0.0);
    for (size_t m = 0; m < h.size(); ++m)
    {
        const double v = gain * h[m];
        if (v == 0.0) continue;
        for (int n = -kHalf + 1; n <= kHalf; ++n)
        {
            const int idx = whole + n + static_cast<int> (m);
            if (idx >= 0) ir[static_cast<size_t> (idx)] += v * k[n + kHalf - 1];
        }
    }
}

void addDelayedImpulse (std::vector<double>& ir, double delay, double gain)
{
    addDelayed (ir, { 1.0 }, delay, gain);
}

SphericalHeadModel::SphericalHeadModel (double sampleRate, double headRadiusM, int t)
    : fs (sampleRate), a (headRadiusM), taps (t) {}

double SphericalHeadModel::earDelay (double theta, double radius, double c)
{
    // Brown & Duda (1998), eq. 2: the sound reaches the ear straight up to 90 degrees, then around the sphere
    return theta < constants::pi * 0.5 ? -(radius / c) * std::cos (theta) : (radius / c) * (theta - constants::pi * 0.5);
}

namespace
{
    double alphaOf (double theta)
    {
        constexpr double alphaMin = 0.1, thetaMin = 150.0;
        const double deg = theta * 180.0 / constants::pi;
        return (1.0 + alphaMin / 2.0) + (1.0 - alphaMin / 2.0) * std::cos (deg / thetaMin * constants::pi);
    }
}

double SphericalHeadModel::shadowDb (double theta, double hz, double radius, double c)
{
    const double w0 = c / radius, w = constants::twoPi * hz;
    const double al = alphaOf (theta);
    const double num = std::hypot (1.0, al * w / (2.0 * w0)), den = std::hypot (1.0, w / (2.0 * w0));
    return 20.0 * std::log10 (num / den);
}

Hrir SphericalHeadModel::get (double azDeg, double elDeg) const
{
    const Vec d = direction (azDeg, elDeg);
    Hrir h;
    const double c = 343.0, w0 = c / a;
    // bilinear transform of (1 + j a w / 2w0) / (1 + j w / 2w0), prewarped at the corner 2 w0
    const double wc = 2.0 * w0;
    const double k = wc / std::tan (wc / (2.0 * fs)) / wc;    // = 2 fs / wc with prewarping
    const double base = kHalf + 4 + a / c * fs;               // every ear delay stays positive
    for (int ear = 0; ear < 2; ++ear)
    {
        const double axisY = ear == 0 ? 1.0 : -1.0;
        const double cosT = std::clamp (d.y * axisY, -1.0, 1.0);
        const double theta = std::acos (cosT);
        std::vector<double> ir (static_cast<size_t> (taps), 0.0);
        addDelayedImpulse (ir, base + earDelay (theta, a, c) * fs, 1.0);
        ir.resize (static_cast<size_t> (taps));
        const double al = alphaOf (theta);
        const double b0 = (1.0 + al * k) / (1.0 + k), b1 = (1.0 - al * k) / (1.0 + k), a1 = (1.0 - k) / (1.0 + k);
        double x1 = 0.0, y1 = 0.0;
        for (auto& v : ir)
        {
            const double y = b0 * v + b1 * x1 - a1 * y1;
            x1 = v;
            y1 = y;
            v = y;
        }
        (ear == 0 ? h.left : h.right) = std::move (ir);
    }
    return h;
}

#if MATEO_WITH_SOFA
SofaHrir::~SofaHrir()
{
    if (easy != nullptr) mysofa_close (easy);
}

std::unique_ptr<SofaHrir> SofaHrir::open (const std::string& path, double rate, std::string& error)
{
    int len = 0, err = 0;
    auto* e = mysofa_open (path.c_str(), static_cast<float> (rate), &len, &err);
    if (e == nullptr || err != MYSOFA_OK)
    {
        switch (err)
        {
            case MYSOFA_INVALID_FORMAT: error = "To nie jest poprawny plik SOFA (AES69)."; break;
            case MYSOFA_UNSUPPORTED_FORMAT: error = "Ten wariant pliku SOFA nie jest obsługiwany (potrzebny SimpleFreeFieldHRIR)."; break;
            case MYSOFA_READ_ERROR: error = "Nie można odczytać pliku."; break;
            default: error = "Plik SOFA odrzucony (błąd libmysofa " + std::to_string (err) + ")."; break;
        }
        if (e != nullptr) mysofa_close (e);
        return nullptr;
    }
    std::unique_ptr<SofaHrir> s (new SofaHrir());
    s->easy = e;
    s->fs = rate;
    s->length = len;
    s->directions = static_cast<int> (e->hrtf->M);
    const auto slash = path.find_last_of ("/\\");
    s->label = "SOFA: " + (slash == std::string::npos ? path : path.substr (slash + 1));
    return s;
}

Hrir SofaHrir::get (double azDeg, double elDeg) const
{
    const Vec d = direction (azDeg, elDeg);
    std::vector<float> l (static_cast<size_t> (length)), r (static_cast<size_t> (length));
    float dl = 0.0f, dr = 0.0f;
    mysofa_getfilter_float (easy, static_cast<float> (d.x), static_cast<float> (d.y), static_cast<float> (d.z), l.data(), r.data(), &dl, &dr);
    Hrir h;
    const std::vector<double> ld (l.begin(), l.end()), rd (r.begin(), r.end());
    // the data delays (zero in most sets) as fractional delays; kHalf keeps the kernel causal
    addDelayed (h.left, ld, kHalf + dl * fs, 1.0);
    addDelayed (h.right, rd, kHalf + dr * fs, 1.0);
    const size_t n = std::max (h.left.size(), h.right.size());
    h.left.resize (n, 0.0);
    h.right.resize (n, 0.0);
    return h;
}
#endif

} // namespace mateo::spatial
