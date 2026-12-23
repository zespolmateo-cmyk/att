// Mateo Infinity Pro - loopback test analysis (sweep deconvolution)
#include "Loopback.h"
#include "../DSP/FFT.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace mateo::measure
{

LoopbackSignal makeLoopbackSignal (double fs, double levelDbfs)
{
    LoopbackSignal s;
    s.fs = fs;
    s.levelDbfs = std::clamp (levelDbfs, -60.0, -6.0);
    s.preSilence = static_cast<int> (std::lround (0.3 * fs));
    s.sweepLength = static_cast<int> (std::lround (1.5 * fs));
    const int post = static_cast<int> (std::lround (1.2 * fs));
    s.total = s.preSilence + s.sweepLength + post;
    s.f1 = 20.0;
    s.f2 = std::min (20000.0, 0.45 * fs);
    s.stimulus.assign (static_cast<size_t> (s.total), 0.0);
    const double a = std::pow (10.0, s.levelDbfs / 20.0);
    const double T = s.sweepLength / fs, L = std::log (s.f2 / s.f1);
    const int fade = static_cast<int> (0.05 * fs);
    for (int i = 0; i < s.sweepLength; ++i)
    {
        const double t = i / fs;
        double w = 1.0;
        if (i < fade) w = 0.5 - 0.5 * std::cos (constants::pi * i / fade);
        else if (i > s.sweepLength - fade) w = 0.5 - 0.5 * std::cos (constants::pi * (s.sweepLength - i) / fade);
        s.stimulus[static_cast<size_t> (s.preSilence + i)] = a * w * std::sin (constants::twoPi * s.f1 * T / L * (std::exp (t * L / T) - 1.0));
    }
    return s;
}

namespace
{
    double rms (const std::vector<double>& x, int a, int b)
    {
        a = std::max (0, a);
        b = std::min (static_cast<int> (x.size()), b);
        if (b <= a) return 0.0;
        double e = 0.0;
        for (int i = a; i < b; ++i) e += x[static_cast<size_t> (i)] * x[static_cast<size_t> (i)];
        return std::sqrt (e / (b - a));
    }
    double toDb (double v) { return v > 1e-12 ? 20.0 * std::log10 (v) : -200.0; }
}

LoopbackResult analyseLoopback (const LoopbackSignal& s, const std::vector<double>& rec)
{
    LoopbackResult r;
    if (static_cast<int> (rec.size()) < s.total || s.total <= 0)
    {
        r.message = "Nagranie jest za krótkie - test został przerwany.";
        return r;
    }

    double peak = 0.0;
    for (int i = 0; i < s.total; ++i) peak = std::max (peak, std::abs (rec[static_cast<size_t> (i)]));
    r.peakDbfs = toDb (peak);
    r.clipped = peak >= 0.999;

    // deconvolution in the band of the sweep (raised-cosine edges)
    size_t n = 1;
    while (n < static_cast<size_t> (2 * s.total)) n <<= 1;
    std::vector<std::complex<double>> X (n), R (n);
    for (int i = 0; i < s.total; ++i)
    {
        X[static_cast<size_t> (i)] = s.stimulus[static_cast<size_t> (i)];
        R[static_cast<size_t> (i)] = rec[static_cast<size_t> (i)];
    }
    dsp::fft (X);
    dsp::fft (R);
    double xmax = 0.0;
    for (const auto& v : X) xmax = std::max (xmax, std::norm (v));
    const double lo0 = s.f1, lo1 = s.f1 * 1.5, hi1 = s.f2 / 1.15, hi0 = s.f2;
    double wEnergy = 0.0;
    std::vector<std::complex<double>> H (n);
    for (size_t k = 0; k < n; ++k)
    {
        const size_t kk = k <= n / 2 ? k : n - k;
        const double f = static_cast<double> (kk) * s.fs / static_cast<double> (n);
        double w = 0.0;
        if (f >= lo1 && f <= hi1) w = 1.0;
        else if (f > lo0 && f < lo1) w = 0.5 - 0.5 * std::cos (constants::pi * (f - lo0) / (lo1 - lo0));
        else if (f > hi1 && f < hi0) w = 0.5 + 0.5 * std::cos (constants::pi * (f - hi1) / (hi0 - hi1));
        wEnergy += w * w;
        const double xn = std::norm (X[k]);
        H[k] = w > 0.0 ? w * R[k] * std::conj (X[k]) / (xn + 1e-10 * xmax) : std::complex<double> (0.0, 0.0);
    }
    dsp::fft (H, true);
    wEnergy /= static_cast<double> (n);

    // the peak of the impulse response: causal delays up to the silence after the sweep
    const int maxDelay = s.total - s.sweepLength;
    int p = 0;
    double best = 0.0;
    for (int i = 0; i < std::min (maxDelay, static_cast<int> (n / 2)); ++i)
    {
        const double v = std::abs (H[static_cast<size_t> (i)].real());
        if (v > best) { best = v; p = i; }
    }
    auto h = [&H, n] (int i) { return H[static_cast<size_t> ((i + static_cast<int> (n)) % static_cast<int> (n))].real(); };

    // peak to the rest of the response (a missing cable gives only noise here)
    double side = 0.0;
    int cnt = 0;
    for (int i = 0; i < std::min (maxDelay, static_cast<int> (n / 2)); ++i)
        if (std::abs (i - p) > 200) { side += h (i) * h (i); ++cnt; }
    const double sideRms = cnt > 0 ? std::sqrt (side / cnt) : 0.0;

    // sub-sample position (parabola through the three samples around the peak)
    const double y0 = h (p - 1), y1 = h (p), y2 = h (p + 1);
    const double den = y0 - 2.0 * y1 + y2;
    const double delta = std::abs (den) > 1e-30 ? std::clamp (0.5 * (y0 - y2) / den, -0.5, 0.5) : 0.0;
    r.latencySamples = p + delta;
    r.latencyMs = 1000.0 * r.latencySamples / s.fs;
    r.inverted = y1 < 0.0;

    // gain from the energy of the band-limited impulse (Parseval), exact for fractional delays
    double e = 0.0;
    for (int i = p - 64; i <= p + 64; ++i) e += h (i) * h (i);
    r.gainDb = wEnergy > 0.0 ? 10.0 * std::log10 (std::max (e, 1e-30) / wEnergy) : -200.0;

    // levels
    const double noise = rms (rec, 0, s.preSilence);
    const int start = s.preSilence + static_cast<int> (std::lround (r.latencySamples));
    const double sig = rms (rec, start, start + s.sweepLength);
    r.noiseFloorDbfs = toDb (noise);
    r.signalDbfs = toDb (sig);
    r.snrDb = noise > 1e-12 ? r.signalDbfs - r.noiseFloorDbfs : 200.0;

    // response around the peak for display
    const int half = 256;
    for (int i = p - half; i <= p + half; ++i)
        r.impulseDb.push_back (static_cast<float> (std::max (-120.0, toDb (std::abs (h (i)) / std::max (best, 1e-30)))));
    r.impulsePeakIndex = half;

    const double clarity = sideRms > 0.0 ? toDb (best / sideRms) : 200.0;
    if (r.clipped)
        r.message = "Przesterowanie na wejściu - zmniejsz poziom testu albo czułość wejścia.";
    else if (r.snrDb < 20.0 || clarity < 20.0)
        r.message = "Brak wyraźnego sygnału na wybranym wejściu - sprawdź kabel pętli i wybór kanałów.";
    else
    {
        r.ok = true;
        r.message = "Pętla zmierzona.";
    }
    return r;
}

} // namespace mateo::measure
