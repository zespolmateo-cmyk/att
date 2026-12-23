// Mateo Infinity Pro - acoustic measurement analysis
#include "AcousticMeasurement.h"
#include "../DSP/FFT.h"
#include "../Common/MathUtil.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace mateo::acoustic
{

SweepPlan makeSweepPlan (double fs, double f1, double f2, double levelDbfs, double sweepSeconds, double tailSeconds, double preSeconds)
{
    SweepPlan p;
    p.fs = fs;
    p.f1 = std::max (5.0, f1);
    p.f2 = std::min (f2, 0.45 * fs);
    p.levelDbfs = std::min (levelDbfs, -6.0);          // never closer to full scale than -6 dBFS
    p.pre = static_cast<int> (std::lround (preSeconds * fs));
    p.sweepLength = static_cast<int> (std::lround (sweepSeconds * fs));
    p.total = p.pre + p.sweepLength + static_cast<int> (std::lround (tailSeconds * fs));
    p.stimulus.assign (static_cast<size_t> (p.total), 0.0);
    const double a = std::pow (10.0, p.levelDbfs / 20.0);
    const double T = p.sweepLength / fs, L = std::log (p.f2 / p.f1);
    const int fade = static_cast<int> (0.03 * fs);
    for (int i = 0; i < p.sweepLength; ++i)
    {
        const double t = i / fs;
        double w = 1.0;
        if (i < fade) w = 0.5 - 0.5 * std::cos (constants::pi * i / fade);
        else if (i > p.sweepLength - fade) w = 0.5 - 0.5 * std::cos (constants::pi * (p.sweepLength - i) / fade);
        p.stimulus[static_cast<size_t> (p.pre + i)] = a * w * std::sin (constants::twoPi * p.f1 * T / L * (std::exp (t * L / T) - 1.0));
    }
    return p;
}

std::vector<double> logGrid (double fLo, double fHi, int perOctave)
{
    std::vector<double> g;
    for (double f = fLo; f <= fHi * 1.0001; f *= std::pow (2.0, 1.0 / perOctave)) g.push_back (f);
    return g;
}

namespace
{
    // impulse response of rec relative to stim inside [f1, f2] (raised-cosine band edges); index 0 = no delay
    std::vector<double> deconvolveBand (const std::vector<double>& stim, const std::vector<double>& rec, int total, double fs, double f1, double f2)
    {
        size_t n = 1;
        while (n < static_cast<size_t> (2 * total)) n <<= 1;
        std::vector<std::complex<double>> X (n), R (n);
        for (int i = 0; i < total; ++i) { X[static_cast<size_t> (i)] = stim[static_cast<size_t> (i)]; R[static_cast<size_t> (i)] = rec[static_cast<size_t> (i)]; }
        dsp::fft (X);
        dsp::fft (R);
        double xmax = 0.0;
        for (const auto& v : X) xmax = std::max (xmax, std::norm (v));
        const double lo0 = f1, lo1 = f1 * 1.25, hi1 = f2 / 1.1, hi0 = f2;
        for (size_t k = 0; k < n; ++k)
        {
            const size_t kk = k <= n / 2 ? k : n - k;
            const double f = static_cast<double> (kk) * fs / static_cast<double> (n);
            double w = 0.0;
            if (f >= lo1 && f <= hi1) w = 1.0;
            else if (f > lo0 && f < lo1) w = 0.5 - 0.5 * std::cos (constants::pi * (f - lo0) / (lo1 - lo0));
            else if (f > hi1 && f < hi0) w = 0.5 + 0.5 * std::cos (constants::pi * (f - hi1) / (hi0 - hi1));
            R[k] = w > 0.0 ? w * R[k] * std::conj (X[k]) / (std::norm (X[k]) + 1e-12 * xmax) : std::complex<double> (0.0, 0.0);
        }
        dsp::fft (R, true);
        std::vector<double> h (n);
        for (size_t i = 0; i < n; ++i) h[i] = R[i].real();
        return h;
    }

    double peakPosition (const std::vector<double>& h, int maxIndex, double& peakValue)
    {
        int p = 0;
        double best = 0.0;
        for (int i = 0; i < maxIndex; ++i)
            if (std::abs (h[static_cast<size_t> (i)]) > best) { best = std::abs (h[static_cast<size_t> (i)]); p = i; }
        peakValue = best;
        const auto at = [&h] (int i) { return h[static_cast<size_t> ((i + static_cast<int> (h.size())) % static_cast<int> (h.size()))]; };
        const double y0 = at (p - 1), y1 = at (p), y2 = at (p + 1), den = y0 - 2.0 * y1 + y2;
        return p + (std::abs (den) > 1e-30 ? std::clamp (0.5 * (y0 - y2) / den, -0.5, 0.5) : 0.0);
    }

    double rms (const std::vector<double>& x, int a, int b)
    {
        a = std::max (0, a);
        b = std::min (static_cast<int> (x.size()), b);
        if (b <= a) return 0.0;
        double e = 0.0;
        for (int i = a; i < b; ++i) e += x[static_cast<size_t> (i)] * x[static_cast<size_t> (i)];
        return std::sqrt (e / (b - a));
    }
    double toDb (double v) { return v > 1e-15 ? 20.0 * std::log10 (v) : -200.0; }
}

AcousticResult analyseAcoustic (const SweepPlan& p, const std::vector<double>& mic, const std::vector<double>* loop,
                                double fallbackLatency, const MicCalibration* cal, const SplCalibration& spl, double c)
{
    AcousticResult r;
    r.fs = p.fs; r.f1 = p.f1; r.f2 = p.f2; r.levelDbfs = p.levelDbfs;
    if (static_cast<int> (mic.size()) < p.total || p.total <= 0)
    {
        r.message = "Nagranie jest za krótkie - pomiar został przerwany.";
        return r;
    }
    double peak = 0.0;
    for (int i = 0; i < p.total; ++i) peak = std::max (peak, std::abs (mic[static_cast<size_t> (i)]));
    r.micPeakDbfs = toDb (peak);
    r.clipped = peak >= 0.98;

    const int maxDelay = p.total - p.sweepLength;
    const auto h = deconvolveBand (p.stimulus, mic, p.total, p.fs, p.f1, p.f2);

    // interface latency: loopback recorded now, or the loopback test, or unknown
    if (loop != nullptr && static_cast<int> (loop->size()) >= p.total)
    {
        const auto hl = deconvolveBand (p.stimulus, *loop, p.total, p.fs, p.f1, p.f2);
        double pv = 0.0;
        const double lat = peakPosition (hl, maxDelay, pv);
        // a band-limited impulse peaks at about 2 B / fs: a narrow sweep (subwoofer) has a low peak
        const double bandwidth = 0.5 * (p.f2 / 1.1 + p.f2) - 0.5 * (p.f1 + 1.25 * p.f1);
        const double expectedPeak = std::min (1.0, 2.0 * bandwidth / p.fs);
        if (pv > 0.06 * expectedPeak) { r.systemLatencySamples = lat; r.timingFromLoopback = true; }
    }
    if (r.systemLatencySamples < 0.0 && fallbackLatency >= 0.0) r.systemLatencySamples = fallbackLatency;

    // arrival of the direct sound: the earliest point above half of the peak, up to 5 ms before it
    double best = 0.0;
    const double peakPos = peakPosition (h, maxDelay, best);
    int arrival = static_cast<int> (std::lround (peakPos));
    for (int i = arrival; i >= std::max (0, arrival - static_cast<int> (0.005 * p.fs)); --i)
        if (std::abs (h[static_cast<size_t> (i)]) >= 0.5 * best) arrival = i;
    const double arrivalPos = arrival == static_cast<int> (std::lround (peakPos)) ? peakPos : static_cast<double> (arrival);
    r.arrivalMs = 1000.0 * arrivalPos / p.fs;
    if (r.systemLatencySamples >= 0.0)
    {
        r.timeOfFlightMs = 1000.0 * (arrivalPos - r.systemLatencySamples) / p.fs;
        r.distanceM = c * r.timeOfFlightMs / 1000.0;
    }

    // impulse response for display and for later analysis (room decay)
    const int pre = static_cast<int> (0.02 * p.fs), post = static_cast<int> (1.0 * p.fs);
    const int n = static_cast<int> (h.size());
    for (int i = arrival - pre; i < std::min (arrival + post, n / 2); ++i)
        r.ir.push_back (static_cast<float> (h[static_cast<size_t> ((i + n) % n)]));
    r.irStartMs = -1000.0 * pre / p.fs;

    // frequency response: 10 ms before the arrival to 500 ms after, tapered
    const int wl = static_cast<int> (0.010 * p.fs), wr = static_cast<int> (0.5 * p.fs);
    const int len = wl + wr;
    size_t nfft = 1;
    while (nfft < static_cast<size_t> (len)) nfft <<= 1;
    std::vector<std::complex<double>> H (nfft);
    for (int i = 0; i < len; ++i)
    {
        double w = 1.0;
        const int taperL = wl / 2, taperR = wr / 4;
        if (i < taperL) w = 0.5 - 0.5 * std::cos (constants::pi * i / taperL);
        else if (i > len - taperR) w = 0.5 + 0.5 * std::cos (constants::pi * (i - (len - taperR)) / taperR);
        H[static_cast<size_t> (i)] = w * h[static_cast<size_t> ((arrival - wl + i + n) % n)];
    }
    dsp::fft (H);
    const double toSine = 20.0 * std::log10 (std::pow (10.0, p.levelDbfs / 20.0) / std::sqrt (2.0));
    const double fLo = std::max (10.0, p.f1 * 1.25), fHi = std::min (p.f2 / 1.1, 0.48 * p.fs);
    r.hz = logGrid (std::max (10.0, std::ceil (fLo)), fHi, 48);
    r.calibrated = spl.valid();
    r.calMethod = static_cast<int> (spl.method);
    r.uncertaintyDb = spl.uncertaintyDb;
    r.micCorrected = cal != nullptr && cal->loaded();
    const double delaySec = (arrivalPos - (arrival - wl)) / p.fs;        // position of the arrival inside the window
    for (double f : r.hz)
    {
        const double b = f * static_cast<double> (nfft) / p.fs;
        const size_t k0 = static_cast<size_t> (b);
        const double t = b - static_cast<double> (k0);
        const auto v = H[k0] * (1.0 - t) + H[std::min (k0 + 1, nfft / 2)] * t;
        double db = 10.0 * std::log10 (std::max (std::norm (v), 1e-30)) + toSine;
        if (r.calibrated) db += spl.offsetDb;
        if (r.micCorrected) db -= cal->deviationDb (f);
        r.levelDb.push_back (db);
        const auto ph = v * std::polar (1.0, constants::twoPi * f * delaySec);
        r.phaseDeg.push_back (std::arg (ph) * 180.0 / constants::pi);
    }
    r.levelAt1k = valueAt (r.hz, smoothFractional (r.hz, r.levelDb, 3.0), 1000.0);

    // signal to noise: silence before the sweep vs the recorded sweep
    const double noise = rms (mic, 0, p.pre);
    const int s0 = p.pre + arrival;
    const double sig = rms (mic, s0, s0 + p.sweepLength);
    r.noiseDbfs = toDb (noise);
    r.snrDb = noise > 1e-15 ? toDb (sig) - toDb (noise) : 200.0;

    if (r.clipped) r.message = "Przesterowanie wejścia mikrofonu - zmniejsz poziom pomiaru albo wzmocnienie przedwzmacniacza (potem kalibruj ponownie).";
    else if (r.snrDb < 20.0) r.message = "Za mały odstęp sygnału od szumu - sprawdź mikrofon, zasilanie phantom i wybór wejścia.";
    else
    {
        r.ok = true;
        r.message = "Pomiar poprawny.";
    }
    return r;
}

std::vector<double> smoothFractional (const std::vector<double>& hz, const std::vector<double>& db, double fraction)
{
    if (fraction <= 0.0 || hz.size() != db.size()) return db;
    std::vector<double> out (db.size());
    const double half = std::pow (2.0, 0.5 / fraction);
    size_t a = 0, b = 0;
    double sum = 0.0;
    std::vector<double> pw (db.size());
    for (size_t i = 0; i < db.size(); ++i) pw[i] = std::pow (10.0, db[i] / 10.0);
    for (size_t i = 0; i < hz.size(); ++i)
    {
        const double lo = hz[i] / half, hi = hz[i] * half;
        while (b < hz.size() && hz[b] <= hi) sum += pw[b++];
        while (a < b && hz[a] < lo) sum -= pw[a++];
        const double count = static_cast<double> (b - a);
        out[i] = count > 0 ? 10.0 * std::log10 (std::max (sum / count, 1e-30)) : db[i];
    }
    return out;
}

std::vector<double> powerAverage (const std::vector<std::vector<double>>& curves)
{
    if (curves.empty()) return {};
    std::vector<double> out (curves.front().size(), 0.0);
    for (const auto& c : curves)
        for (size_t i = 0; i < out.size() && i < c.size(); ++i) out[i] += std::pow (10.0, c[i] / 10.0);
    for (auto& v : out) v = 10.0 * std::log10 (std::max (v / static_cast<double> (curves.size()), 1e-30));
    return out;
}

double valueAt (const std::vector<double>& hz, const std::vector<double>& db, double f)
{
    if (hz.empty() || db.size() != hz.size()) return -200.0;
    if (f <= hz.front()) return db.front();
    if (f >= hz.back()) return db.back();
    const auto it = std::upper_bound (hz.begin(), hz.end(), f);
    const size_t i = static_cast<size_t> (it - hz.begin());
    const double t = (std::log (f) - std::log (hz[i - 1])) / (std::log (hz[i]) - std::log (hz[i - 1]));
    return db[i - 1] + (db[i] - db[i - 1]) * t;
}

} // namespace mateo::acoustic
