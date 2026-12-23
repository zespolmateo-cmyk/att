// Mateo Infinity Pro - room analysis
#include "RoomAnalysis.h"
#include "AcousticMeasurement.h"
#include "../DSP/Biquad.h"
#include "../DSP/FFT.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace mateo::acoustic
{

namespace
{
    double toDb (double e) { return e > 1e-30 ? 10.0 * std::log10 (e) : -300.0; }

    // Butterworth high-pass at lo and low-pass at hi; order 4 (decay analysis) or 6 (octave levels)
    std::vector<dsp::BiquadCoeffs> bandPass (double lo, double hi, double fs, int order = 4)
    {
        static const double q4[] = { 0.5412, 1.3066 }, q6[] = { 0.5176, 0.7071, 1.9319 };
        const double* q = order == 6 ? q6 : q4;
        const int nq = order == 6 ? 3 : 2;
        std::vector<dsp::BiquadCoeffs> c;
        if (lo > 0.0)
            for (int k = 0; k < nq; ++k) c.push_back (dsp::rbj::design (dsp::rbj::Type::HighPass, lo, q[k], 0.0, fs));
        if (hi < 0.45 * fs)
            for (int k = 0; k < nq; ++k) c.push_back (dsp::rbj::design (dsp::rbj::Type::LowPass, hi, q[k], 0.0, fs));
        return c;
    }

    // moving average of dB values over +-half/2 octave (a smoothing that peaks hardly lift)
    std::vector<double> dbAverage (const std::vector<double>& hz, const std::vector<double>& db, double octaves)
    {
        std::vector<double> pre (db.size() + 1, 0.0), out (db.size());
        for (size_t i = 0; i < db.size(); ++i) pre[i + 1] = pre[i] + db[i];
        const double half = std::pow (2.0, 0.5 * octaves);
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const auto a = static_cast<size_t> (std::lower_bound (hz.begin(), hz.end(), hz[i] / half) - hz.begin());
            const auto b = static_cast<size_t> (std::upper_bound (hz.begin(), hz.end(), hz[i] * half) - hz.begin());
            out[i] = b > a ? (pre[b] - pre[a]) / static_cast<double> (b - a) : db[i];
        }
        return out;
    }

    void runFilters (std::vector<double>& x, const std::vector<dsp::BiquadCoeffs>& coeffs, bool reversed)
    {
        for (const auto& k : coeffs)
        {
            dsp::Biquad b;
            b.set (k);
            if (reversed) for (size_t i = x.size(); i-- > 0;) x[i] = b.process (x[i]);
            else for (auto& v : x) v = b.process (v);
        }
    }

    // least squares line through (t, y) between the first point at or below hi and the last point at or
    // above lo, using the points inside [lo, hi] (a gap in a sparse early response is skipped, not an end)
    bool fitLine (const std::vector<double>& t, const std::vector<double>& y, double hi, double lo, double& slope, double& icpt)
    {
        int first = -1, last = -1;
        for (int i = 0; i < static_cast<int> (y.size()); ++i) if (y[static_cast<size_t> (i)] <= hi) { first = i; break; }
        for (int i = static_cast<int> (y.size()) - 1; i >= 0; --i) if (y[static_cast<size_t> (i)] >= lo) { last = i; break; }
        if (first < 0 || last <= first) return false;
        double st = 0, sy = 0, stt = 0, sty = 0;
        int n = 0;
        for (int k = first; k <= last; ++k)
        {
            const auto i = static_cast<size_t> (k);
            if (y[i] < lo || y[i] > hi) continue;
            st += t[i]; sy += y[i]; stt += t[i] * t[i]; sty += t[i] * y[i];
            ++n;
        }
        if (n < 3) return false;
        const double d = n * stt - st * st;
        if (std::abs (d) < 1e-20) return false;
        slope = (n * sty - st * sy) / d;
        icpt = (sy - slope * st) / n;
        return slope < 0.0;
    }

    int directIndex (const std::vector<float>& ir, double fs)
    {
        const int lim = std::min (static_cast<int> (ir.size()), static_cast<int> (0.04 * fs));
        int best = 0;
        float bv = 0.0f;
        for (int i = 0; i < lim; ++i)
            if (std::abs (ir[static_cast<size_t> (i)]) > bv) { bv = std::abs (ir[static_cast<size_t> (i)]); best = i; }
        return best;
    }

    // NR curves (ISO/R 1996): L = A + B * NR, octave bands 31.5 Hz .. 8 kHz
    constexpr double kNrA[9] = { 55.4, 35.5, 22.0, 12.0, 4.8, 0.0, -3.5, -6.1, -8.0 };
    constexpr double kNrB[9] = { 0.681, 0.790, 0.870, 0.930, 0.974, 1.0, 1.015, 1.025, 1.030 };
}

std::vector<double> bandCentres (double fLo, double fHi, int perOctave)
{
    std::vector<double> c;
    for (int k = -60; k <= 60; ++k)
    {
        const double f = 1000.0 * std::pow (2.0, static_cast<double> (k) / perOctave);
        if (f >= fLo * 0.999 && f <= fHi * 1.001) c.push_back (f);
    }
    return c;
}

std::vector<double> bandLevels (const std::vector<double>& hz, const std::vector<double>& db, const std::vector<double>& centres, int perOctave)
{
    std::vector<double> out;
    const double half = std::pow (2.0, 0.5 / perOctave);
    for (double fc : centres)
    {
        double s = 0.0;
        int n = 0;
        for (size_t i = 0; i < hz.size() && i < db.size(); ++i)
            if (hz[i] >= fc / half && hz[i] < fc * half) { s += std::pow (10.0, db[i] / 10.0); ++n; }
        out.push_back (n > 0 ? toDb (s / n) : -300.0);
    }
    return out;
}

std::vector<double> smoothVariable (const std::vector<double>& hz, const std::vector<double>& db, double fracLow, double fracHigh,
                                    double fLowEdge, double fHighEdge)
{
    if (hz.size() != db.size() || hz.empty()) return db;
    std::vector<double> pw (db.size()), out (db.size());
    for (size_t i = 0; i < db.size(); ++i) pw[i] = std::pow (10.0, db[i] / 10.0);
    // prefix sums over the (logarithmic) grid
    std::vector<double> pre (db.size() + 1, 0.0);
    for (size_t i = 0; i < pw.size(); ++i) pre[i + 1] = pre[i] + pw[i];
    for (size_t i = 0; i < hz.size(); ++i)
    {
        double frac = fracLow;
        if (hz[i] >= fHighEdge) frac = fracHigh;
        else if (hz[i] > fLowEdge)
        {
            const double t = std::log (hz[i] / fLowEdge) / std::log (fHighEdge / fLowEdge);
            frac = std::exp (std::log (fracLow) + t * (std::log (fracHigh) - std::log (fracLow)));
        }
        const double half = std::pow (2.0, 0.5 / frac);
        const auto a = static_cast<size_t> (std::lower_bound (hz.begin(), hz.end(), hz[i] / half) - hz.begin());
        const auto b = static_cast<size_t> (std::upper_bound (hz.begin(), hz.end(), hz[i] * half) - hz.begin());
        out[i] = b > a ? toDb ((pre[b] - pre[a]) / static_cast<double> (b - a)) : db[i];
    }
    return out;
}

std::vector<double> decayOctaveCentres() { return { 62.5, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 }; }

DecayBand decayOfBand (const std::vector<float>& ir, double fs, double centreHz, double bandwidthOct)
{
    DecayBand d;
    d.centreHz = centreHz;
    if (ir.size() < static_cast<size_t> (0.2 * fs) || centreHz * std::pow (2.0, 0.5 * bandwidthOct) >= 0.48 * fs) return d;
    std::vector<double> x (ir.begin(), ir.end());
    // band filter run backwards in time: its own ringing lands before the direct sound, not in the decay
    runFilters (x, bandPass (centreHz / std::pow (2.0, 0.5 * bandwidthOct), centreHz * std::pow (2.0, 0.5 * bandwidthOct), fs), true);
    const int n = static_cast<int> (x.size());
    std::vector<double> e (x.size());
    for (size_t i = 0; i < x.size(); ++i) e[i] = x[i] * x[i];

    // start: energy maximum near the direct sound
    const int d0 = directIndex (ir, fs);
    int start = d0;
    const int span = static_cast<int> (0.01 * fs + 2.0 * fs / centreHz);
    for (int i = std::max (0, d0 - span / 4); i < std::min (n, d0 + span); ++i)
        if (e[static_cast<size_t> (i)] > e[static_cast<size_t> (start)]) start = i;

    // energy envelope in blocks
    const int block = std::max (1, static_cast<int> (fs * (centreHz < 200.0 ? 0.010 : 0.005)));
    std::vector<double> tb, lb;
    for (int i = start; i + block <= n; i += block)
    {
        double s = 0.0;
        for (int k = i; k < i + block; ++k) s += e[static_cast<size_t> (k)];
        tb.push_back ((i - start + 0.5 * block) / fs);
        lb.push_back (toDb (s / block));
    }
    if (tb.size() < 10) return d;
    // noise floor: the last tenth of the response
    double noiseE = 0.0;
    const int nTail = std::max (block, n / 10);
    for (int i = n - nTail; i < n; ++i) noiseE += e[static_cast<size_t> (i)];
    double noiseDb = toDb (noiseE / nTail);
    const double peakDb = *std::max_element (lb.begin(), lb.end());
    d.dynamicRangeDb = peakDb - noiseDb;
    if (d.dynamicRangeDb < 20.0) return d;

    // decay line and its meeting point with the noise (simplified Lundeby iteration)
    double slope = 0.0, icpt = 0.0, tc = tb.back();
    for (int it = 0; it < 4; ++it)
    {
        if (! fitLine (tb, lb, peakDb - 5.0, noiseDb + 10.0, slope, icpt))
            if (! fitLine (tb, lb, peakDb, noiseDb + 5.0, slope, icpt)) return d;
        tc = std::clamp ((noiseDb - icpt) / slope, tb.front(), tb.back());
        // noise again from 10 dB of decay after the crossing point (if the response is long enough)
        const double tNoise = tc + (-10.0 / slope);
        const int from = start + static_cast<int> (tNoise * fs);
        if (from < n - block * 4)
        {
            double s = 0.0;
            for (int i = from; i < n; ++i) s += e[static_cast<size_t> (i)];
            noiseDb = toDb (s / (n - from));
        }
    }
    d.truncationMs = 1000.0 * tc;
    const int end = std::min (n, start + static_cast<int> (tc * fs));
    if (end - start < static_cast<int> (0.02 * fs)) return d;

    // Schroeder backward integration with the energy that the noise hides added at the end
    const double k = -slope * std::log (10.0) / 10.0;                         // 1/s
    const double densityAtEnd = std::pow (10.0, (icpt + slope * tc) / 10.0);  // energy per sample
    const double tail = densityAtEnd * fs / k;
    std::vector<double> edc (static_cast<size_t> (end - start));
    double acc = tail;
    for (int i = end - 1; i >= start; --i)
    {
        acc += e[static_cast<size_t> (i)];
        edc[static_cast<size_t> (i - start)] = acc;
    }
    const double e0 = edc.front();
    // 1 ms points of the curve for the regressions, edcStepMs points for display
    std::vector<double> te, ye;
    const int step1 = std::max (1, static_cast<int> (0.001 * fs));
    for (size_t i = 0; i < edc.size(); i += static_cast<size_t> (step1))
    {
        te.push_back (static_cast<double> (i) / fs);
        ye.push_back (toDb (edc[i] / e0));
    }
    const int stepShow = std::max (1, static_cast<int> (d.edcStepMs * 0.001 * fs));
    for (size_t i = 0; i < edc.size(); i += static_cast<size_t> (stepShow)) d.edcDb.push_back (static_cast<float> (toDb (edc[i] / e0)));

    const double range = d.dynamicRangeDb;
    double s = 0, c0 = 0;
    if (range >= 20.0 && fitLine (te, ye, 0.0, -10.0, s, c0) && ye.back() <= -10.0) d.edt = -60.0 / s;
    if (range >= 35.0 && fitLine (te, ye, -5.0, -25.0, s, c0) && ye.back() <= -25.0) d.t20 = -60.0 / s;
    if (range >= 45.0 && fitLine (te, ye, -5.0, -35.0, s, c0) && ye.back() <= -35.0) d.t30 = -60.0 / s;
    d.reliable = d.t20 > 0.0;
    return d;
}

std::vector<DecayBand> decayTimes (const std::vector<float>& ir, double fs, const std::vector<double>& centres, double bandwidthOct)
{
    std::vector<DecayBand> out;
    for (double c : centres) out.push_back (decayOfBand (ir, fs, c, bandwidthOct));
    return out;
}

ReflectionAnalysis analyseReflections (const std::vector<float>& ir, double fs, double irStartMs, double windowMs, double c)
{
    ReflectionAnalysis r;
    if (ir.size() < static_cast<size_t> (0.1 * fs) || fs < 20000.0) return r;
    (void) irStartMs;     // the direct sound is found in the response itself
    std::vector<double> x (ir.begin(), ir.end());
    // 1 - 8 kHz, forward and backward: no shift in time
    const auto bp = bandPass (1000.0, 8000.0, fs);
    runFilters (x, bp, false);
    runFilters (x, bp, true);
    // energy of the analytic signal
    size_t nfft = 1;
    while (nfft < x.size()) nfft <<= 1;
    std::vector<std::complex<double>> z (nfft);
    for (size_t i = 0; i < x.size(); ++i) z[i] = x[i];
    dsp::fft (z);
    for (size_t k = 1; k < nfft / 2; ++k) z[k] *= 2.0;
    for (size_t k = nfft / 2 + 1; k < nfft; ++k) z[k] = 0.0;
    dsp::fft (z, true);
    std::vector<double> env (x.size());
    for (size_t i = 0; i < x.size(); ++i) env[i] = std::norm (z[i]);

    const int d0 = directIndex (ir, fs);
    int direct = d0;
    for (int i = std::max (0, d0 - static_cast<int> (0.001 * fs)); i < std::min (static_cast<int> (env.size()), d0 + static_cast<int> (0.001 * fs)); ++i)
        if (env[static_cast<size_t> (i)] > env[static_cast<size_t> (direct)]) direct = i;
    const double ref = env[static_cast<size_t> (direct)];
    if (ref <= 1e-30) return r;

    // curve: -2 ms .. +50 ms, the maximum of each 0.05 ms step
    const int stepS = std::max (1, static_cast<int> (r.etcStepMs * 0.001 * fs));
    r.etcStepMs = 1000.0 * stepS / fs;
    const int from = direct - static_cast<int> (0.002 * fs), to = std::min (static_cast<int> (env.size()), direct + static_cast<int> (0.050 * fs));
    for (int i = std::max (0, from); i + stepS <= to; i += stepS)
    {
        double m = 0.0;
        for (int k = i; k < i + stepS; ++k) m = std::max (m, env[static_cast<size_t> (k)]);
        r.etcDb.push_back (static_cast<float> (toDb (m / ref)));
    }
    r.etcStartMs = 1000.0 * (std::max (0, from) - direct) / fs;

    // reflections: local maxima (the highest within +-0.25 ms) above -30 dB, from 1 ms after the direct sound
    const int halfWin = std::max (1, static_cast<int> (0.25 / r.etcStepMs));
    for (int i = 0; i < static_cast<int> (r.etcDb.size()); ++i)
    {
        const double tMs = r.etcStartMs + i * r.etcStepMs;
        if (tMs < 1.0) continue;
        const float v = r.etcDb[static_cast<size_t> (i)];
        if (v < -30.0f) continue;
        bool isMax = true;
        for (int k = std::max (0, i - halfWin); k <= std::min (static_cast<int> (r.etcDb.size()) - 1, i + halfWin); ++k)
            if (r.etcDb[static_cast<size_t> (k)] > v) { isMax = false; break; }
        if (! isMax) continue;
        if (! r.reflections.empty() && tMs - r.reflections.back().delayMs < 0.25) continue;
        r.reflections.push_back ({ tMs, v, c * tMs / 1000.0 });
        if (tMs <= windowMs && v > r.strongestEarlyDb) { r.strongestEarlyDb = v; r.strongestEarlyMs = tMs; }
    }
    if (r.strongestEarlyDb < -199.0)
    {
        // nothing above -30 dB: the highest point inside the window is the result
        for (int i = 0; i < static_cast<int> (r.etcDb.size()); ++i)
        {
            const double tMs = r.etcStartMs + i * r.etcStepMs;
            if (tMs >= 1.0 && tMs <= windowMs && r.etcDb[static_cast<size_t> (i)] > r.strongestEarlyDb)
            {
                r.strongestEarlyDb = r.etcDb[static_cast<size_t> (i)];
                r.strongestEarlyMs = tMs;
            }
        }
    }
    r.valid = true;
    return r;
}

std::vector<Resonance> findResonances (const std::vector<double>& hz, const std::vector<double>& db, double fLo, double fHi, double peakDb, double dipDb)
{
    std::vector<Resonance> out;
    if (hz.size() != db.size() || hz.size() < 10) return out;
    // deviation of the response from its running median over two octaves: the median is hardly moved
    // by a resonance or a dip, so their real height and depth come out
    const auto& fine = db;
    std::vector<double> dev (hz.size());
    const double half = 2.0;
    std::vector<double> win;
    for (size_t i = 0; i < hz.size(); ++i)
    {
        const auto a = static_cast<size_t> (std::lower_bound (hz.begin(), hz.end(), hz[i] / half) - hz.begin());
        const auto b = static_cast<size_t> (std::upper_bound (hz.begin(), hz.end(), hz[i] * half) - hz.begin());
        win.assign (db.begin() + static_cast<std::ptrdiff_t> (a), db.begin() + static_cast<std::ptrdiff_t> (b));
        std::nth_element (win.begin(), win.begin() + static_cast<std::ptrdiff_t> (win.size() / 2), win.end());
        dev[i] = fine[i] - win[win.size() / 2];
    }
    for (size_t i = 1; i + 1 < hz.size(); ++i)
    {
        if (hz[i] < fLo || hz[i] > fHi) continue;
        const bool isPeak = dev[i] >= peakDb && dev[i] >= dev[i - 1] && dev[i] > dev[i + 1];
        const bool isDip = dev[i] <= -dipDb && dev[i] <= dev[i - 1] && dev[i] < dev[i + 1];
        if (! isPeak && ! isDip) continue;
        const double half = dev[i] * 0.5;
        size_t a = i, b = i;
        while (a > 0 && (isPeak ? dev[a] > half : dev[a] < half)) --a;
        while (b + 1 < hz.size() && (isPeak ? dev[b] > half : dev[b] < half)) ++b;
        const double bw = std::max (1.0 / 48.0, std::log2 (hz[b] / hz[a]));
        const double p2 = std::pow (2.0, bw);
        Resonance r;
        r.hz = hz[i];
        r.gainDb = dev[i];
        r.q = std::sqrt (p2) / (p2 - 1.0);
        r.peak = isPeak;
        // merge with a neighbour closer than 1/6 octave (keep the larger one)
        if (! out.empty() && out.back().peak == r.peak && std::log2 (r.hz / out.back().hz) < 1.0 / 6.0)
        {
            if (std::abs (r.gainDb) > std::abs (out.back().gainDb)) out.back() = r;
            continue;
        }
        out.push_back (r);
    }
    return out;
}

std::vector<RoomMode> roomModes (const RoomDimensions& d, double maxHz, double c)
{
    std::vector<RoomMode> out;
    if (! d.valid()) return out;
    const int nxMax = static_cast<int> (2.0 * d.length * maxHz / c) + 1;
    const int nyMax = static_cast<int> (2.0 * d.width * maxHz / c) + 1;
    const int nzMax = static_cast<int> (2.0 * d.height * maxHz / c) + 1;
    for (int nx = 0; nx <= nxMax; ++nx)
        for (int ny = 0; ny <= nyMax; ++ny)
            for (int nz = 0; nz <= nzMax; ++nz)
            {
                if (nx + ny + nz == 0) continue;
                const double f = 0.5 * c * std::sqrt (std::pow (nx / d.length, 2.0) + std::pow (ny / d.width, 2.0) + std::pow (nz / d.height, 2.0));
                if (f > maxHz) continue;
                RoomMode m;
                m.hz = f;
                m.nx = nx; m.ny = ny; m.nz = nz;
                m.kind = (nx > 0) + (ny > 0) + (nz > 0);
                out.push_back (m);
            }
    std::sort (out.begin(), out.end(), [] (const RoomMode& a, const RoomMode& b) { return a.hz < b.hz; });
    return out;
}

double schroederFrequency (double t60, double volume)
{
    return t60 > 0.0 && volume > 0.0 ? 2000.0 * std::sqrt (t60 / volume) : -1.0;
}

std::vector<double> noiseOctaveCentres() { return { 31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 }; }

std::vector<double> octaveBandLevels (const std::vector<float>& x, double fs, double offsetDb, const MicCalibration* mic)
{
    std::vector<double> out;
    const auto centres = noiseOctaveCentres();
    const size_t skip = std::min (x.size() / 4, static_cast<size_t> (0.5 * fs));     // filters settle
    for (double fc : centres)
    {
        if (fc * 1.4142 >= 0.48 * fs || x.size() <= skip + 16) { out.push_back (-300.0); continue; }
        // exact octave centres for the filter (31.5 Hz band = 31.25 Hz etc.)
        const double f = 1000.0 * std::pow (2.0, std::round (std::log2 (fc / 1000.0)));
        std::vector<double> y (x.begin(), x.end());
        const auto bp = bandPass (f / std::sqrt (2.0), f * std::sqrt (2.0), fs, 6);
        runFilters (y, bp, false);
        double centreGain = 1.0;
        for (const auto& k : bp) centreGain *= k.magnitudeSquared (f, fs);
        double s = 0.0;
        for (size_t i = skip; i < y.size(); ++i) s += y[i] * y[i];
        double level = toDb (s / static_cast<double> (y.size() - skip) / centreGain) + offsetDb;
        if (mic != nullptr && mic->loaded()) level -= mic->deviationDb (f);
        out.push_back (level);
    }
    return out;
}

double nrCurveLevel (int band, double nr)
{
    band = std::clamp (band, 0, 8);
    return kNrA[band] + kNrB[band] * nr;
}

double nrOfBand (int band, double level)
{
    band = std::clamp (band, 0, 8);
    return (level - kNrA[band]) / kNrB[band];
}

double noiseRating (const std::vector<double>& levels)
{
    double nr = -100.0;
    for (int b = 0; b < 9 && b < static_cast<int> (levels.size()); ++b)
        if (levels[static_cast<size_t> (b)] > -250.0) nr = std::max (nr, nrOfBand (b, levels[static_cast<size_t> (b)]));
    return nr;
}

} // namespace mateo::acoustic
