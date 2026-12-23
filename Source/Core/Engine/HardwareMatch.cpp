// Mateo Engineering Studio Pro - Etap 5: hardware matching, identification, benchmark
#include "HardwareMatch.h"
#include "Measurement.h"
#include "../DSP/FFT.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace mateo::engine::lab
{

namespace
{
    const double kThirdOct[] = { 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600,
                                 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000 };

    double toDb (double g) { return 20.0 * std::log10 (std::max (1e-12, g)); }

    // amplitude of a sinusoid at hz inside [a, b) (Blackman-Harris projection)
    double toneAmplitude (const std::vector<double>& x, int a, int b, double hz, double fs)
    {
        a = std::max (0, a);
        b = std::min (static_cast<int> (x.size()), b);
        const int n = b - a;
        if (n < 16) return 0.0;
        const auto w = dsp::blackmanHarris (static_cast<size_t> (n));
        std::complex<double> acc (0.0, 0.0);
        double ws = 0.0;
        const double om = constants::twoPi * hz / fs;
        for (int i = 0; i < n; ++i)
        {
            const double wi = w[static_cast<size_t> (i)];
            acc += wi * x[static_cast<size_t> (a + i)] * std::polar (1.0, -om * i);
            ws += wi;
        }
        return 2.0 * std::abs (acc) / std::max (1e-12, ws);
    }

    double rms (const std::vector<double>& x, int a, int b)
    {
        a = std::max (0, a);
        b = std::min (static_cast<int> (x.size()), b);
        double s = 0.0;
        for (int i = a; i < b; ++i) s += x[static_cast<size_t> (i)] * x[static_cast<size_t> (i)];
        return b > a ? std::sqrt (s / (b - a)) : 0.0;
    }

    EngineParams fitDefaults (EngineParams p)
    {
        p.noise = 0.0; p.drift = 0.0; p.randomization = 0.0;
        p.bypass = false; p.mix = 1.0;
        p.oversampling = 2;
        p.highQuality = false;
        if (p.autoGain == 2) p.autoGain = 1;
        p.stereoRealism = 0.0;
        p.matching = true;
        return p;
    }
}

//==============================================================================
CalibrationLayout calibrationLayout (double fs)
{
    CalibrationLayout L;
    L.fs = fs;
    auto s = [fs] (double sec) { return static_cast<int> (std::lround (sec * fs)); };
    int t = s (0.20);
    L.syncStart = t; t += s (0.05); L.syncEnd = t;
    t += s (0.20);
    L.sweepStart = t; t += s (1.20); L.sweepEnd = t;
    t += s (0.15);
    for (double db : { -40.0, -34.0, -28.0, -22.0, -16.0, -10.0, -4.0 })
    {
        L.burstStart.push_back (t); t += s (0.20); L.burstEnd.push_back (t); t += s (0.05);
        L.burstDb.push_back (db); L.burstHz.push_back (1000.0);
    }
    for (double db : { -22.0, -10.0 })
    {
        L.burstStart.push_back (t); t += s (0.25); L.burstEnd.push_back (t); t += s (0.05);
        L.burstDb.push_back (db); L.burstHz.push_back (100.0);
    }
    L.tailStart = t;
    t += s (0.30);
    L.total = t;
    return L;
}

std::vector<double> makeCalibrationSignal (double fs)
{
    const auto L = calibrationLayout (fs);
    std::vector<double> x (static_cast<size_t> (L.total), 0.0);
    auto fade = [fs] (int i, int a, int b)
    {
        const double f = 0.01 * fs;
        const double u = std::min ((i - a) / f, (b - 1 - i) / f);
        return u >= 1.0 ? 1.0 : 0.5 - 0.5 * std::cos (constants::pi * std::max (0.0, u));
    };
    // sync chirp 200 Hz -> 10 kHz, -12 dBFS
    {
        const double T = (L.syncEnd - L.syncStart) / fs, k = std::log (10000.0 / 200.0);
        for (int i = L.syncStart; i < L.syncEnd; ++i)
        {
            const double tt = (i - L.syncStart) / fs;
            const double ph = constants::twoPi * 200.0 * T / k * (std::exp (tt * k / T) - 1.0);
            const double u = static_cast<double> (i - L.syncStart) / (L.syncEnd - L.syncStart);
            x[static_cast<size_t> (i)] = 0.25 * std::sin (ph) * std::sin (constants::pi * u);
        }
    }
    // logarithmic sweep
    {
        const double T = (L.sweepEnd - L.sweepStart) / fs, k = std::log (L.sweepF1 / L.sweepF0);
        for (int i = L.sweepStart; i < L.sweepEnd; ++i)
        {
            const double tt = (i - L.sweepStart) / fs;
            const double ph = constants::twoPi * L.sweepF0 * T / k * (std::exp (tt * k / T) - 1.0);
            x[static_cast<size_t> (i)] = L.sweepAmp * std::sin (ph) * fade (i, L.sweepStart, L.sweepEnd);
        }
    }
    for (size_t b = 0; b < L.burstStart.size(); ++b)
    {
        const double a = dbToGain (L.burstDb[b]);
        for (int i = L.burstStart[b]; i < L.burstEnd[b]; ++i)
            x[static_cast<size_t> (i)] = a * std::sin (constants::twoPi * L.burstHz[b] * (i - L.burstStart[b]) / fs) * fade (i, L.burstStart[b], L.burstEnd[b]);
    }
    return x;
}

//==============================================================================
HwFeatures analyseCalibration (const std::vector<double>& recIn, double fs)
{
    HwFeatures f;
    const auto L = calibrationLayout (fs);
    const auto ref = makeCalibrationSignal (fs);
    if (recIn.size() < static_cast<size_t> (L.total / 2)) { f.message = "nagranie jest za krótkie"; return f; }

    // alignment: cross-correlation of the first part with the sync chirp (lags up to 1 s)
    const int maxLag = static_cast<int> (1.0 * fs);
    const int span = L.syncEnd + maxLag;
    size_t nfft = 1;
    while (nfft < static_cast<size_t> (2 * span)) nfft <<= 1;
    std::vector<std::complex<double>> A (nfft), B (nfft);
    for (int i = 0; i < span && i < static_cast<int> (recIn.size()); ++i) A[static_cast<size_t> (i)] = recIn[static_cast<size_t> (i)];
    for (int i = L.syncStart; i < L.syncEnd; ++i) B[static_cast<size_t> (i)] = ref[static_cast<size_t> (i)];
    dsp::fft (A); dsp::fft (B);
    for (size_t i = 0; i < nfft; ++i) A[i] *= std::conj (B[i]);
    dsp::fft (A, true);
    int best = 0;
    double bestV = 0.0;
    for (int lag = 0; lag < maxLag; ++lag)
    {
        const double v = std::abs (A[static_cast<size_t> (lag)].real());
        if (v > bestV) { bestV = v; best = lag; }
    }
    f.delay = best;
    f.inverted = A[static_cast<size_t> (best)].real() < 0.0;
    double refEnergy = 0.0;
    for (int i = L.syncStart; i < L.syncEnd; ++i) refEnergy += ref[static_cast<size_t> (i)] * ref[static_cast<size_t> (i)];
    if (bestV < 1e-4 * refEnergy) { f.message = "nie znaleziono sygnału synchronizacji - sprawdź, czy nagranie zawiera sygnał testowy"; return f; }

    std::vector<double> rec (static_cast<size_t> (L.total), 0.0);
    for (int i = 0; i < L.total; ++i)
    {
        const size_t j = static_cast<size_t> (i + best);
        if (j < recIn.size()) rec[static_cast<size_t> (i)] = recIn[j];
    }

    // frequency response from the sweep (envelope at the instantaneous frequency)
    const double T = (L.sweepEnd - L.sweepStart) / fs, k = std::log (L.sweepF1 / L.sweepF0);
    std::vector<double> absDb;
    for (double fa : kThirdOct)
    {
        if (fa > 0.45 * fs) break;
        const double tc = T * std::log (fa / L.sweepF0) / k;
        const double half = std::max (0.012, 2.0 / fa);
        const int a = L.sweepStart + static_cast<int> ((tc - half) * fs), b = L.sweepStart + static_cast<int> ((tc + half) * fs);
        const int ca = std::max (a, L.sweepStart + static_cast<int> (0.012 * fs)), cb = std::min (b, L.sweepEnd - static_cast<int> (0.012 * fs));
        if (cb - ca < 32) continue;
        f.freqs.push_back (fa);
        absDb.push_back (toDb (rms (rec, ca, cb) / (L.sweepAmp / std::sqrt (2.0))));
    }
    double ref1k = 0.0;
    for (size_t i = 0; i < f.freqs.size(); ++i) if (f.freqs[i] == 1000.0) ref1k = absDb[i];
    for (double d : absDb) f.respDb.push_back (d - ref1k);

    // bursts
    for (size_t b = 0; b < L.burstStart.size(); ++b)
    {
        const int len = L.burstEnd[b] - L.burstStart[b];
        const int a = L.burstStart[b] + static_cast<int> (0.25 * len), e = L.burstEnd[b] - static_cast<int> (0.15 * len);
        const double hz = L.burstHz[b];
        const double fund = toneAmplitude (rec, a, e, hz, fs);
        const double h2 = toneAmplitude (rec, a, e, 2 * hz, fs), h3 = toneAmplitude (rec, a, e, 3 * hz, fs);
        double hs = 0.0;
        for (int h = 2; h <= 7; ++h) if (h * hz < 0.45 * fs) { const double v = toneAmplitude (rec, a, e, h * hz, fs); hs += v * v; }
        const double gain = toDb (fund) - L.burstDb[b];
        const double r2 = toDb (h2 / std::max (1e-12, fund)), r3 = toDb (h3 / std::max (1e-12, fund));
        if (hz == 1000.0)
        {
            f.levelsDb.push_back (L.burstDb[b]);
            f.gainDb.push_back (gain);
            f.h2Db.push_back (r2);
            f.h3Db.push_back (r3);
            f.thdPct.push_back (100.0 * std::sqrt (hs) / std::max (1e-12, fund));
        }
        else
        {
            const int idx = L.burstDb[b] < -15.0 ? 0 : 1;
            f.lfGainDb[idx] = gain; f.lfH2Db[idx] = r2; f.lfH3Db[idx] = r3;
        }
    }
    const double nr = rms (rec, L.tailStart + static_cast<int> (0.05 * fs), L.total);
    f.noiseDbfs = toDb (nr * std::sqrt (2.0));
    f.ok = true;
    f.message = "analiza zakończona";
    return f;
}

HwFeatures measureEngineFeatures (const EngineParams& p, double fs)
{
    const auto sig = makeCalibrationSignal (fs);
    std::vector<double> l, r;
    render (p, fs, sig, sig, l, r, 512, 0x5EEDull);
    // the engine's latency is found by the same alignment as for a hardware recording
    l.resize (l.size() + static_cast<size_t> (0.05 * fs), 0.0);
    return analyseCalibration (l, fs);
}

double featureDistance (const HwFeatures& t, const HwFeatures& c, bool absoluteGain)
{
    if (! t.ok || ! c.ok) return 1e9;
    auto floorDb = [] (double v) { return std::max (-85.0, v); };
    double resp = 0.0; int nr = 0;
    for (size_t i = 0; i < t.freqs.size() && i < c.freqs.size(); ++i)
    {
        const double d = t.respDb[i] - c.respDb[i];
        resp += d * d; ++nr;
    }
    double comp = 0.0, harm = 0.0; int nc = 0, nh = 0;
    for (size_t i = 0; i < t.gainDb.size() && i < c.gainDb.size(); ++i)
    {
        const double d = (t.gainDb[i] - t.gainDb[0]) - (c.gainDb[i] - c.gainDb[0]);
        comp += d * d; ++nc;
        const double d2 = floorDb (t.h2Db[i]) - floorDb (c.h2Db[i]), d3 = floorDb (t.h3Db[i]) - floorDb (c.h3Db[i]);
        harm += d2 * d2 + d3 * d3; nh += 2;
    }
    for (int i = 0; i < 2; ++i)
    {
        const double d2 = floorDb (t.lfH2Db[i]) - floorDb (c.lfH2Db[i]), d3 = floorDb (t.lfH3Db[i]) - floorDb (c.lfH3Db[i]);
        harm += d2 * d2 + d3 * d3; nh += 2;
        const double dg = (t.lfGainDb[i] - t.gainDb[3]) - (c.lfGainDb[i] - c.gainDb[3]);
        comp += dg * dg; ++nc;
    }
    double cost = (nr ? resp / nr : 0.0) + 4.0 * (nc ? comp / nc : 0.0) + 0.12 * (nh ? harm / nh : 0.0);
    if (absoluteGain && ! t.gainDb.empty() && ! c.gainDb.empty())
    {
        const double d = t.gainDb[0] - c.gainDb[0];
        cost += 0.25 * d * d;
    }
    return cost;
}

//==============================================================================
FitResult fitToHardware (const HwFeatures& target, EngineParams start, double fs, const StopProgress& progress, int maxEvaluations)
{
    FitResult res;
    if (! target.ok) { res.message = "brak poprawnej analizy nagrania"; return res; }
    const EngineParams base = fitDefaults (start);
    static constexpr int kN = 5;   // static: MSVC 2026 needs it as an array size inside the lambda below
    const char* names[kN] = { "WYSTEROWANIE", "HARMONICZNE", "OBCIĄŻENIE", "TRANSFORMATOR", "SPADEK ZASIL." };
    auto apply = [&] (const double* x)
    {
        EngineParams p = base;
        p.drive = x[0]; p.harmonics = x[1]; p.load = x[2]; p.transformer = x[3]; p.sag = x[4];
        return p;
    };
    int evals = 0;
    bool stop = false;
    auto cost = [&] (const std::vector<double>& xv)
    {
        double x[kN];
        for (int i = 0; i < kN; ++i) x[i] = std::clamp (xv[static_cast<size_t> (i)], 0.0, 1.0);
        const auto fe = measureEngineFeatures (apply (x), fs);
        ++evals;
        if (progress && ! progress (0.9f * std::min (1.0f, evals / static_cast<float> (maxEvaluations)), "uczenie: symulacja " + std::to_string (evals))) stop = true;
        return featureDistance (target, fe, false);
    };

    std::vector<std::vector<double>> sx (kN + 1, std::vector<double> (kN));
    sx[0] = { start.drive, start.harmonics, start.load, start.transformer, start.sag };
    for (int k = 1; k <= kN; ++k)
    {
        sx[static_cast<size_t> (k)] = sx[0];
        double& v = sx[static_cast<size_t> (k)][static_cast<size_t> (k - 1)];
        v = v + (v < 0.7 ? 0.25 : -0.25);
    }
    std::vector<double> fv (kN + 1);
    for (int k = 0; k <= kN && ! stop; ++k) fv[static_cast<size_t> (k)] = cost (sx[static_cast<size_t> (k)]);
    res.errorBefore = fv[0];
    while (evals < maxEvaluations && ! stop)
    {
        std::vector<size_t> o (kN + 1);
        for (size_t k = 0; k <= kN; ++k) o[k] = k;
        std::sort (o.begin(), o.end(), [&] (size_t a, size_t b) { return fv[a] < fv[b]; });
        const size_t best = o[0], worst = o[kN], second = o[kN - 1];
        if (fv[worst] - fv[best] < 1e-4) break;
        std::vector<double> cen (kN, 0.0);
        for (size_t k = 0; k <= kN; ++k) if (k != worst) for (size_t i = 0; i < kN; ++i) cen[i] += sx[k][i] / kN;
        auto along = [&] (double a) { std::vector<double> q (kN); for (size_t i = 0; i < kN; ++i) q[i] = std::clamp (cen[i] + a * (sx[worst][i] - cen[i]), 0.0, 1.0); return q; };
        const auto xr = along (-1.0); const double fr = cost (xr);
        if (fr < fv[best])
        {
            const auto xe = along (-2.0); const double fe = cost (xe);
            if (fe < fr) { sx[worst] = xe; fv[worst] = fe; } else { sx[worst] = xr; fv[worst] = fr; }
        }
        else if (fr < fv[second]) { sx[worst] = xr; fv[worst] = fr; }
        else
        {
            const auto xc = along (fr < fv[worst] ? -0.5 : 0.5); const double fc = cost (xc);
            if (fc < std::min (fr, fv[worst])) { sx[worst] = xc; fv[worst] = fc; }
            else
                for (size_t k = 0; k <= kN && ! stop; ++k)
                    if (k != best)
                    {
                        for (size_t i = 0; i < kN; ++i) sx[k][i] = sx[best][i] + 0.5 * (sx[k][i] - sx[best][i]);
                        fv[k] = cost (sx[k]);
                    }
        }
    }
    size_t bi = 0;
    for (size_t k = 1; k <= kN; ++k) if (fv[k] < fv[bi]) bi = k;
    double x[kN];
    for (int i = 0; i < kN; ++i) x[i] = std::clamp (sx[bi][static_cast<size_t> (i)], 0.0, 1.0);

    // absolute level: output trim so the device and the plugin have the same gain
    EngineParams fitted = apply (x);
    res.fitted = measureEngineFeatures (fitted, fs);
    ++evals;
    const double trim = (target.gainDb.empty() || res.fitted.gainDb.empty()) ? 0.0 : target.gainDb[0] - res.fitted.gainDb[0];
    res.params = start;
    res.params.drive = x[0]; res.params.harmonics = x[1]; res.params.load = x[2]; res.params.transformer = x[3]; res.params.sag = x[4];
    res.params.outputTrimDb = std::clamp (start.outputTrimDb + trim, -24.0, 24.0);
    res.errorAfter = featureDistance (target, res.fitted, false);
    res.evaluations = evals;
    res.ok = true;
    res.message = stop ? "uczenie przerwane - zapisano najlepszy wynik" : "uczenie zakończone";
    char buf[160];
    for (int i = 0; i < kN; ++i)
    {
        std::snprintf (buf, sizeof (buf), "%s: %.0f%%", names[i], 100.0 * x[i]);
        res.log.push_back (buf);
    }
    std::snprintf (buf, sizeof (buf), "TRYM WYJŚCIA: %+.1f dB", res.params.outputTrimDb);
    res.log.push_back (buf);
    std::snprintf (buf, sizeof (buf), "błąd dopasowania: %.2f -> %.2f (%d symulacji)", res.errorBefore, res.errorAfter, evals);
    res.log.push_back (buf);
    if (progress) progress (1.0f, res.message);
    return res;
}

std::vector<IdMatch> identifyCircuit (const HwFeatures& target, double fs, const StopProgress& progress, const std::vector<double>& drives)
{
    std::vector<IdMatch> all;
    const int nm = static_cast<int> (ModelId::Count);
    const int total = nm * static_cast<int> (drives.size());
    int done = 0;
    for (int m = 0; m < nm; ++m)
    {
        IdMatch best;
        best.model = static_cast<ModelId> (m);
        best.distance = 1e18;
        for (double d : drives)
        {
            EngineParams p;
            p.mode = EngineMode::SingleAnalog;
            p.model = static_cast<ModelId> (m);
            p.drive = d;
            p = fitDefaults (p);
            const auto fe = measureEngineFeatures (p, fs);
            const double dist = featureDistance (target, fe, false);
            if (dist < best.distance) { best.distance = dist; best.drive = d; }
            ++done;
            if (progress && ! progress (static_cast<float> (done) / total, std::string ("porównuję: ") + modelNamePl (static_cast<ModelId> (m))))
                return all;
        }
        best.similarity = 100.0 / (1.0 + best.distance / 8.0);
        all.push_back (best);
    }
    std::sort (all.begin(), all.end(), [] (const IdMatch& a, const IdMatch& b) { return a.distance < b.distance; });
    return all;
}

std::vector<BenchRow> benchmark (double fs, double seconds, const StopProgress& progress)
{
    std::vector<BenchRow> rows;
    const int nm = static_cast<int> (ModelId::Count);
    const int total = (nm + 2) * 4;
    int done = 0;
    const int os[4] = { 1, 2, 4, 8 };
    for (int r = 0; r < nm + 2; ++r)
    {
        EngineParams p;
        BenchRow row;
        if (r < nm) { p.model = static_cast<ModelId> (r); row.name = modelNamePl (p.model); }
        else if (r == nm)
        {
            p.mode = EngineMode::FullChain;
            p.eqType = StageType::EqPassive;
            p.compType = StageType::CompOpto;
            row.name = "PEŁNY TOR + EQ + KOMPRESOR";
        }
        else
        {
            p.mode = EngineMode::Matrix;
            p.matrix[0].type = StageType::TransformerNickel;
            p.matrix[1].type = StageType::Tube12AX7;
            p.matrix[2].type = StageType::OpAmpModern;
            p.matrix[3].type = StageType::TransformerSteel;
            row.name = "MATRYCA (4 URZĄDZENIA)";
        }
        for (int k = 0; k < 4; ++k)
        {
            p.oversampling = os[k];
            row.cpu[k] = measureCpu (p, fs, seconds);
            row.usPerSample[k] = row.cpu[k] / 100.0 * 1e6 / fs;
            ++done;
            if (progress && ! progress (static_cast<float> (done) / total, "pomiar: " + row.name)) { rows.push_back (row); return rows; }
        }
        rows.push_back (row);
    }
    return rows;
}

} // namespace mateo::engine::lab
