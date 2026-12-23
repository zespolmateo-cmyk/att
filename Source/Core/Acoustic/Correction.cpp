// Mateo Infinity Pro - automatic room correction
#include "Correction.h"
#include "AcousticMeasurement.h"
#include "RoomAnalysis.h"

#include <algorithm>
#include <cmath>

namespace mateo::acoustic
{

namespace
{
    struct Fit
    {
        const std::vector<double>* hz = nullptr;
        std::vector<double> desired, sw;          // desired curve, sqrt(weight)
        std::vector<size_t> idx;                  // grid points with weight
        double maxBoost = 4.0, maxCut = -15.0, fs = 48000.0, fLo = 20.0, fHi = 20000.0;
        static constexpr double kPenalty = 3.0;

        // parameters: log2 f, log2 q, gain (3 per band)
        static dsp::EqBand band (const std::vector<double>& p, size_t k)
        {
            dsp::EqBand b;
            b.hz = std::pow (2.0, p[3 * k]);
            b.q = std::pow (2.0, p[3 * k + 1]);
            b.gainDb = p[3 * k + 2];
            return b;
        }
        std::vector<double> bandCurve (const dsp::EqBand& b) const
        {
            std::vector<double> r (idx.size());
            for (size_t i = 0; i < idx.size(); ++i) r[i] = dsp::eqBandDb (b, (*hz)[idx[i]], fs);
            return r;
        }
        // residuals: weighted model - desired, plus a penalty where the sum boosts more than allowed
        void residuals (const std::vector<double>& model, std::vector<double>& r) const
        {
            r.resize (2 * idx.size());
            for (size_t i = 0; i < idx.size(); ++i)
            {
                r[i] = sw[i] * (model[i] - desired[i]);
                r[idx.size() + i] = kPenalty * std::max (0.0, model[i] - maxBoost);
            }
        }
        void clamp (std::vector<double>& p) const
        {
            for (size_t k = 0; k < p.size() / 3; ++k)
            {
                p[3 * k] = std::clamp (p[3 * k], std::log2 (fLo), std::log2 (fHi));
                const double g = std::clamp (p[3 * k + 2], maxCut, maxBoost);
                p[3 * k + 2] = g;
                // boosts stay broad (Q <= 3); cuts may be narrow only where room modes live (low frequencies),
                // higher up the response is shaped gently
                const double hz = std::pow (2.0, p[3 * k]);
                const double qMax = g > 0.0 ? 3.0 : (hz < 250.0 ? 16.0 : (hz < 1000.0 ? 6.0 : 3.0));
                p[3 * k + 1] = std::clamp (p[3 * k + 1], std::log2 (0.4), std::log2 (qMax));
            }
        }
        double cost (const std::vector<double>& r) const
        {
            double c = 0.0;
            for (double v : r) c += v * v;
            return c;
        }
    };

    bool solve (std::vector<double> a, std::vector<double> b, size_t n, std::vector<double>& x)
    {
        for (size_t c = 0; c < n; ++c)
        {
            size_t piv = c;
            for (size_t r = c + 1; r < n; ++r) if (std::abs (a[r * n + c]) > std::abs (a[piv * n + c])) piv = r;
            if (std::abs (a[piv * n + c]) < 1e-14) return false;
            if (piv != c) { for (size_t k = 0; k < n; ++k) std::swap (a[c * n + k], a[piv * n + k]); std::swap (b[c], b[piv]); }
            for (size_t r = c + 1; r < n; ++r)
            {
                const double f = a[r * n + c] / a[c * n + c];
                if (f == 0.0) continue;
                for (size_t k = c; k < n; ++k) a[r * n + k] -= f * a[c * n + k];
                b[r] -= f * b[c];
            }
        }
        x.assign (n, 0.0);
        for (size_t r = n; r-- > 0;)
        {
            double s = b[r];
            for (size_t k = r + 1; k < n; ++k) s -= a[r * n + k] * x[k];
            x[r] = s / a[r * n + r];
        }
        return true;
    }

    // Levenberg-Marquardt over all bands; numeric derivatives touch only the band of each parameter
    void refine (const Fit& f, std::vector<double>& p, int iterations)
    {
        const size_t nb = p.size() / 3, np = p.size(), m = f.idx.size();
        if (nb == 0) return;
        std::vector<std::vector<double>> curves (nb);
        auto modelOf = [&] (const std::vector<std::vector<double>>& cs)
        {
            std::vector<double> s (m, 0.0);
            for (const auto& c : cs) for (size_t i = 0; i < m; ++i) s[i] += c[i];
            return s;
        };
        for (size_t k = 0; k < nb; ++k) curves[k] = f.bandCurve (Fit::band (p, k));
        auto model = modelOf (curves);
        std::vector<double> r;
        f.residuals (model, r);
        double c0 = f.cost (r), mu = 1e-3;
        const double steps[3] = { 0.002, 0.01, 0.01 };
        std::vector<double> J (2 * m * np);
        for (int it = 0; it < iterations; ++it)
        {
            // Jacobian (2m x np)
            std::vector<double> rp, rm;
            for (size_t j = 0; j < np; ++j)
            {
                const size_t k = j / 3;
                auto pp = p, pm = p;
                pp[j] += steps[j % 3];
                pm[j] -= steps[j % 3];
                const auto cp = f.bandCurve (Fit::band (pp, k)), cm = f.bandCurve (Fit::band (pm, k));
                auto mp = model, mm = model;
                for (size_t i = 0; i < m; ++i) { mp[i] += cp[i] - curves[k][i]; mm[i] += cm[i] - curves[k][i]; }
                f.residuals (mp, rp);
                f.residuals (mm, rm);
                for (size_t i = 0; i < 2 * m; ++i) J[i * np + j] = (rp[i] - rm[i]) / (2.0 * steps[j % 3]);
            }
            std::vector<double> A (np * np, 0.0), g (np, 0.0);
            for (size_t i = 0; i < 2 * m; ++i)
            {
                const double* row = &J[i * np];
                if (r[i] == 0.0 && std::all_of (row, row + np, [] (double v) { return v == 0.0; })) continue;
                for (size_t a = 0; a < np; ++a)
                {
                    if (row[a] == 0.0) continue;
                    g[a] -= row[a] * r[i];
                    for (size_t b = 0; b < np; ++b) A[a * np + b] += row[a] * row[b];
                }
            }
            bool improved = false;
            for (int tries = 0; tries < 8 && ! improved; ++tries)
            {
                auto Ad = A;
                for (size_t a = 0; a < np; ++a) Ad[a * np + a] += mu * std::max (A[a * np + a], 1e-6);
                std::vector<double> d;
                if (! solve (Ad, g, np, d)) { mu *= 10.0; continue; }
                auto pn = p;
                for (size_t a = 0; a < np; ++a) pn[a] += d[a];
                f.clamp (pn);
                std::vector<std::vector<double>> cn (nb);
                for (size_t k = 0; k < nb; ++k) cn[k] = f.bandCurve (Fit::band (pn, k));
                const auto mn = modelOf (cn);
                std::vector<double> rn;
                f.residuals (mn, rn);
                const double c1 = f.cost (rn);
                if (c1 < c0)
                {
                    p = pn; curves = cn; model = mn; r = rn;
                    improved = c0 - c1 > 1e-9 * c0;
                    c0 = c1;
                    mu = std::max (1e-7, mu / 3.0);
                    if (! improved) return;
                    improved = true;
                }
                else mu *= 4.0;
            }
            if (! improved) return;
        }
    }

    double mean (const std::vector<double>& hz, const std::vector<double>& v, double lo, double hi)
    {
        double s = 0.0;
        int n = 0;
        for (size_t i = 0; i < hz.size() && i < v.size(); ++i)
            if (hz[i] >= lo && hz[i] <= hi) { s += v[i]; ++n; }
        return n > 0 ? s / n : 0.0;
    }

    double windowWeight (double f, double lo, double hi)
    {
        if (f >= lo && f <= hi) return 1.0;
        const double oct = f < lo ? std::log2 (lo / f) : std::log2 (f / hi);
        return oct >= 0.5 ? 0.0 : 0.5 + 0.5 * std::cos (3.141592653589793 * oct / 0.5);
    }
}

std::vector<dsp::EqBand> fitParametric (const std::vector<double>& hz, const std::vector<double>& desired, const std::vector<double>& weight,
                                        double maxBoostDb, double maxCutDb, int maxBands, double fs)
{
    Fit f;
    f.hz = &hz;
    f.maxBoost = maxBoostDb;
    f.maxCut = maxCutDb;
    f.fs = fs;
    double lo = 1e9, hi = 0.0;
    for (size_t i = 0; i < hz.size() && i < desired.size() && i < weight.size(); ++i)
        if (weight[i] > 0.0)
        {
            f.idx.push_back (i);
            f.desired.push_back (desired[i]);
            f.sw.push_back (std::sqrt (weight[i]));
            lo = std::min (lo, hz[i]);
            hi = std::max (hi, hz[i]);
        }
    if (f.idx.size() < 4) return {};
    f.fLo = lo;
    f.fHi = std::min (hi, 0.45 * fs);

    std::vector<double> p;
    std::vector<double> model (f.idx.size(), 0.0);
    for (int nb = 0; nb < maxBands; ++nb)
    {
        // largest weighted remaining error
        size_t best = 0;
        double bv = 0.0;
        for (size_t i = 0; i < f.idx.size(); ++i)
        {
            const double e = (f.desired[i] - model[i]) * f.sw[i] * f.sw[i];
            if (std::abs (e) > std::abs (bv)) { bv = e; best = i; }
        }
        const double rem = f.desired[best] - model[best];
        if (std::abs (bv) < 0.6 || std::abs (rem) < 0.6) break;
        // width where the remaining error falls to half
        size_t a = best, b = best;
        while (a > 0 && (f.desired[a] - model[a]) * rem > 0.5 * rem * rem) --a;
        while (b + 1 < f.idx.size() && (f.desired[b] - model[b]) * rem > 0.5 * rem * rem) ++b;
        const double bw = std::max (1.0 / 24.0, std::log2 (hz[f.idx[b]] / hz[f.idx[a]]));
        const double p2 = std::pow (2.0, bw);
        const double q = std::sqrt (p2) / (p2 - 1.0);
        p.push_back (std::log2 (hz[f.idx[best]]));
        p.push_back (std::log2 (q));
        p.push_back (rem);
        f.clamp (p);
        refine (f, p, 12);
        std::fill (model.begin(), model.end(), 0.0);
        for (size_t k = 0; k < p.size() / 3; ++k)
        {
            const auto c = f.bandCurve (Fit::band (p, k));
            for (size_t i = 0; i < model.size(); ++i) model[i] += c[i];
        }
    }
    refine (f, p, 40);
    // bands that ended up doing nothing are dropped
    std::vector<dsp::EqBand> out;
    for (size_t k = 0; k < p.size() / 3; ++k)
    {
        const auto b = Fit::band (p, k);
        if (std::abs (b.gainDb) >= 0.3) out.push_back (b);
    }
    // overlapping boosts may add up above the limit: the boosts are scaled down until they do not
    for (int it = 0; it < 20; ++it)
    {
        double top = -100.0;
        for (double v = 10.0; v <= 0.45 * fs; v *= std::pow (2.0, 1.0 / 48.0)) top = std::max (top, dsp::eqDb (out, v, fs));
        if (top <= maxBoostDb + 0.01) break;
        const double k = std::max (0.0, (maxBoostDb - 0.02) / top);
        for (auto& b : out) if (b.gainDb > 0.0) b.gainDb *= k;
    }
    std::sort (out.begin(), out.end(), [] (const dsp::EqBand& x, const dsp::EqBand& y) { return x.hz < y.hz; });
    return out;
}

CorrectionSet designCorrection (const std::vector<SpeakerInput>& in, const TargetCurve& target, const CorrectionOptions& o)
{
    CorrectionSet set;
    set.targetId = target.id;
    set.options = o;
    const double fs = o.designFs;
    // level of the target against the main speakers (300 Hz - 3 kHz): every main speaker follows the
    // target at its own level (levels are matched by the trims); the subwoofer at the mains' level
    double mainOffset = 0.0;
    int mains = 0;
    for (const auto& s : in)
    {
        if (s.isSub || s.hz.size() != s.db.size() || s.hz.size() < 16) continue;
        const auto coarse = smoothFractional (s.hz, s.db, 3.0);
        std::vector<double> diff (s.hz.size());
        for (size_t i = 0; i < s.hz.size(); ++i) diff[i] = coarse[i] - target.valueDb (s.hz[i]);
        mainOffset += mean (s.hz, diff, 300.0, 3000.0);
        ++mains;
    }
    if (mains > 0) mainOffset /= mains;

    for (const auto& s : in)
    {
        SpeakerCorrection c;
        c.name = s.name;
        c.isSub = s.isSub;
        if (s.hz.size() != s.db.size() || s.hz.size() < 16) { c.note = "brak pomiaru"; set.speakers.push_back (c); continue; }
        const auto& hz = s.hz;
        c.hz = hz;
        // fine below 100 Hz (room modes), broad from 1 kHz (what the ear hears in a reverberant room)
        const auto fine = smoothVariable (hz, s.db, 24.0, 3.0, 100.0, 1000.0);
        const auto coarse = smoothFractional (hz, s.db, 3.0);
        c.smoothed = fine;
        std::vector<double> T (hz.size());
        for (size_t i = 0; i < hz.size(); ++i) T[i] = target.valueDb (hz[i]);
        std::vector<double> diff (hz.size());
        for (size_t i = 0; i < hz.size(); ++i) diff[i] = coarse[i] - T[i];
        double offset = s.isSub ? mainOffset : mean (hz, diff, 300.0, 3000.0);

        // range: never below the speaker's own low end (-6 dB of its one-octave smoothed level),
        // never above the measured range; narrow dips do not count as the end of the range
        const auto octave = smoothFractional (hz, s.db, 1.0);
        double lo = std::max (o.fLow, hz.front() * 1.05), hi = std::min (o.fHigh, hz.back() / 1.05);
        if (s.isSub)
        {
            const double band = mean (hz, octave, 40.0, 80.0);
            double up = 200.0, down = hz.front();
            for (size_t i = 0; i < hz.size(); ++i) if (hz[i] > 60.0 && octave[i] < band - 6.0) { up = hz[i]; break; }
            for (size_t i = 0; i < hz.size(); ++i) if (octave[i] >= band - 3.0) { down = hz[i]; break; }
            lo = std::max (lo, down);
            hi = std::min ({ hi, up, 200.0 });
            if (mains == 0) offset = band - mean (hz, T, 40.0, 80.0);
        }
        else
        {
            // the speaker's own low end (-3 dB) is left alone: boosting it costs excursion and headroom
            const double mid = mean (hz, octave, 300.0, 3000.0);
            double down = hz.front();
            for (size_t i = 0; i < hz.size(); ++i) if (octave[i] >= mid - 3.0) { down = hz[i]; break; }
            lo = std::max (lo, down);
        }
        if (hi <= lo * 1.2) { c.note = "zakres korekcji jest pusty"; set.speakers.push_back (c); continue; }
        c.fLow = lo;
        c.fHigh = hi;

        std::vector<double> Ef (hz.size()), Eo (hz.size());
        for (size_t i = 0; i < hz.size(); ++i) { Ef[i] = fine[i] - T[i] - offset; Eo[i] = octave[i] - T[i] - offset; }
        if (s.isSub)
        {
            // the subwoofer first gets its level (median of its band: a room mode does not pull it), the EQ
            // fits what remains
            std::vector<double> band;
            for (size_t i = 0; i < hz.size(); ++i) if (hz[i] >= std::max (lo, 30.0) && hz[i] <= std::min (hi, 80.0)) band.push_back (Ef[i]);
            double med = 0.0;
            if (! band.empty())
            {
                std::nth_element (band.begin(), band.begin() + static_cast<std::ptrdiff_t> (band.size() / 2), band.end());
                med = band[band.size() / 2];
            }
            c.trimDb = std::clamp (-med, -20.0, 6.0);
            for (size_t i = 0; i < hz.size(); ++i) { Ef[i] += c.trimDb; Eo[i] += c.trimDb; }
        }
        std::vector<double> D (hz.size()), W (hz.size());
        for (size_t i = 0; i < hz.size(); ++i)
        {
            double d;
            if (Ef[i] >= 0.0) d = -Ef[i];                                               // peak: cut it
            else d = std::min ({ -Ef[i], std::max (0.0, -Eo[i]), o.maxBoostDb });     // dip: only as deep as its octave average
            W[i] = windowWeight (hz[i], lo, hi);
            // outside the range and in its lowest third of an octave (near the roll-off): only cuts
            if (W[i] < 1.0 || hz[i] < lo * std::pow (2.0, 1.0 / 3.0)) d = std::min (d, 0.0);
            D[i] = std::clamp (d, o.maxCutDb, o.maxBoostDb) * W[i];
        }
        // the fit also looks one octave past the range (wanting no change there), so bands near the
        // edges do not spill into frequencies that must stay untouched
        std::vector<double> Wfit (hz.size());
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const double oct = hz[i] < lo ? std::log2 (lo / hz[i]) : (hz[i] > hi ? std::log2 (hz[i] / hi) : 0.0);
            Wfit[i] = oct <= 0.0 ? 1.0 : (oct <= 1.0 ? std::max (W[i], 0.5) : 0.0);
        }
        c.bands = fitParametric (hz, D, Wfit, o.maxBoostDb, o.maxCutDb, o.maxBands, fs);
        c.correctionDb.resize (hz.size());
        c.maxBoostDb = -100.0;
        double eb = 0.0, ea = 0.0;
        int n = 0;
        for (size_t i = 0; i < hz.size(); ++i)
        {
            c.correctionDb[i] = dsp::eqDb (c.bands, hz[i], fs);
            c.maxBoostDb = std::max (c.maxBoostDb, c.correctionDb[i]);
            if (hz[i] >= lo && hz[i] <= hi)
            {
                eb += Ef[i] * Ef[i];
                ea += (Ef[i] + c.correctionDb[i]) * (Ef[i] + c.correctionDb[i]);
                ++n;
            }
        }
        c.rmsBeforeDb = n > 0 ? std::sqrt (eb / n) : 0.0;
        c.rmsAfterDb = n > 0 ? std::sqrt (ea / n) : 0.0;
        c.target.resize (hz.size());
        for (size_t i = 0; i < hz.size(); ++i) c.target[i] = T[i] + offset;
        set.speakers.push_back (std::move (c));
    }

    // levels of the main speakers: all brought to the quietest (never louder)
    if (o.alignLevels)
    {
        double quiet = 1e9;
        std::vector<double> mid (set.speakers.size(), 0.0);
        for (size_t k = 0; k < set.speakers.size(); ++k)
        {
            auto& c = set.speakers[k];
            if (c.isSub || c.hz.empty()) continue;
            std::vector<double> corr (c.hz.size());
            const auto coarse = smoothFractional (c.hz, in[k].db, 3.0);
            for (size_t i = 0; i < c.hz.size(); ++i) corr[i] = coarse[i] + c.correctionDb[i];
            mid[k] = mean (c.hz, corr, 300.0, 3000.0);
            quiet = std::min (quiet, mid[k]);
        }
        for (size_t k = 0; k < set.speakers.size(); ++k)
            if (! set.speakers[k].isSub && ! set.speakers[k].hz.empty()) set.speakers[k].trimDb = quiet - mid[k];
    }
    else
        for (auto& c : set.speakers) if (! c.isSub) c.trimDb = 0.0;

    // common headroom: no channel above 0 dB anywhere
    double top = 0.0;
    for (const auto& c : set.speakers)
        for (size_t i = 0; i < c.hz.size(); ++i) top = std::max (top, c.correctionDb[i] + c.trimDb);
    set.headroomDb = -top;
    for (auto& c : set.speakers) c.gainDb = c.trimDb + set.headroomDb;

    // arrival times
    double latest = -1.0;
    for (size_t k = 0; k < in.size(); ++k) latest = std::max (latest, in[k].flightMs);
    for (size_t k = 0; k < set.speakers.size() && k < in.size(); ++k)
        set.speakers[k].delayMs = o.alignTime && latest > 0.0 && in[k].flightMs > 0.0 ? std::min (50.0, latest - in[k].flightMs) : 0.0;

    // predicted response and the loudness of the corrected sound (for an even A/B comparison)
    double loud = 0.0;
    int nl = 0;
    for (size_t k = 0; k < set.speakers.size(); ++k)
    {
        auto& c = set.speakers[k];
        if (c.hz.empty()) continue;
        c.predicted.resize (c.hz.size());
        double s = 0.0;
        int m = 0;
        for (size_t i = 0; i < c.hz.size(); ++i)
        {
            c.predicted[i] = in[k].db[i] + c.correctionDb[i] + c.gainDb - set.headroomDb;
            if (! c.isSub && c.hz[i] >= 100.0 && c.hz[i] <= 8000.0) { s += std::pow (10.0, (c.correctionDb[i] + c.gainDb) / 10.0); ++m; }
        }
        if (m > 0) { loud += 10.0 * std::log10 (s / m); ++nl; }
    }
    set.bypassMatchDb = nl > 0 ? loud / nl : set.headroomDb;
    set.ok = ! set.speakers.empty() && std::any_of (set.speakers.begin(), set.speakers.end(), [] (const SpeakerCorrection& c) { return ! c.hz.empty(); });
    set.message = set.ok ? "Korekcja obliczona." : "Brak pomiarów do korekcji.";
    return set;
}

} // namespace mateo::acoustic
