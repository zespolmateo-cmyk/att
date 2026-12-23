// Mateo Infinity Pro - subwoofer to mains alignment
#include "BassAlignment.h"
#include "../Common/MathUtil.h"

#include <algorithm>
#include <cmath>

namespace mateo::acoustic
{

using cd = std::complex<double>;

ComplexCurve complexResponse (const AcousticResult& r, const std::vector<double>& hz, double windowMs)
{
    ComplexCurve c;
    if (! r.ok || r.ir.empty() || r.fs <= 0.0) return c;
    const double t0 = (r.arrivalMs + r.irStartMs) * 0.001;
    const int pre = static_cast<int> (std::lround (-r.irStartMs * 0.001 * r.fs));
    const int len = std::min (static_cast<int> (r.ir.size()), pre + static_cast<int> (windowMs * 0.001 * r.fs));
    const int taper = std::max (1, (len - pre) / 4);
    std::vector<double> w (static_cast<size_t> (len));
    for (int i = 0; i < len; ++i)
    {
        double g = 1.0;
        if (i > len - taper) g = 0.5 + 0.5 * std::cos (constants::pi * (i - (len - taper)) / taper);
        w[static_cast<size_t> (i)] = g * r.ir[static_cast<size_t> (i)];
    }
    c.hz = hz;
    c.h.reserve (hz.size());
    for (double f : hz)
    {
        const double om = constants::twoPi * f;
        const cd step = std::polar (1.0, -om / r.fs);
        cd z = std::polar (1.0, -om * t0), s {};
        for (int i = 0; i < len; ++i)
        {
            s += w[static_cast<size_t> (i)] * z;
            z *= step;
            if ((i & 4095) == 4095) z = std::polar (1.0, -om * (t0 + (i + 1) / r.fs));
        }
        c.h.push_back (s);
    }
    return c;
}

static cd biquadResponse (const dsp::BiquadCoeffs& k, double hz, double fs)
{
    const double w = constants::twoPi * hz / fs;
    const cd z1 = std::polar (1.0, -w), z2 = z1 * z1;
    return (k.b0 + k.b1 * z1 + k.b2 * z2) / (1.0 + k.a1 * z1 + k.a2 * z2);
}

cd correctionResponse (const std::vector<dsp::EqBand>& bands, double gainDb, double delayMs, int phaseMode, double hz, double fs, double split)
{
    cd h = std::pow (10.0, gainDb / 20.0) * std::polar (1.0, -constants::twoPi * hz * delayMs * 0.001);
    for (const auto& b : bands)
    {
        const cd r = biquadResponse (dsp::designEqBand (b, fs), hz, fs);
        const bool minimum = phaseMode == 0 || (phaseMode == 1 && b.hz < split);
        h *= minimum ? r : cd (std::abs (r), 0.0);
    }
    return h;
}

namespace
{
    struct Parts { std::vector<double> hz; std::vector<cd> mains, sub; };

    Parts parts (const std::vector<BassChannel>& in, double fc, int phaseMode, double fs, double lo = -1.0, double hi = -1.0)
    {
        if (lo < 0.0) lo = fc * 0.5;
        if (hi < 0.0) hi = fc * 2.0;
        Parts p;
        const BassChannel* sub = nullptr;
        bool anyFront = false;
        for (const auto& c : in)
        {
            if (c.isSub && sub == nullptr && c.resp.ok()) sub = &c;
            if (! c.isSub && c.front && c.resp.ok()) anyFront = true;
        }
        if (sub == nullptr) return p;
        const auto& grid = sub->resp.hz;
        const auto hp = monitor::BassManager::highPass (fc, fs), lp = monitor::BassManager::lowPass (fc, fs);
        for (size_t k = 0; k < grid.size(); ++k)
        {
            const double f = grid[k];
            if (f < lo * 0.999 || f > hi * 1.001) continue;
            const cd hpR = biquadResponse (hp, f, fs), lpR = biquadResponse (lp, f, fs);
            cd m {};
            int count = 0;
            for (const auto& c : in)
            {
                if (c.isSub || ! c.resp.ok() || c.resp.hz.size() != grid.size()) continue;
                if (anyFront && ! c.front) continue;
                m += c.resp.h[k] * correctionResponse (c.bands, c.gainDb, c.delayMs, phaseMode, f, fs);
                ++count;
            }
            if (count == 0) continue;
            // the subwoofer gets the sum of the mains: count times the mono low end
            const cd s = static_cast<double> (count) * sub->resp.h[k] * correctionResponse (sub->bands, sub->gainDb, sub->delayMs, phaseMode, f, fs) * lpR * lpR;
            p.hz.push_back (f);
            p.mains.push_back (m * hpR * hpR);
            p.sub.push_back (s);
        }
        return p;
    }

    SumLoss loss (const Parts& p, double relMs, bool invert)
    {
        SumLoss r;
        if (p.hz.empty()) return r;
        const double pol = invert ? -1.0 : 1.0;
        double sum = 0.0;
        for (size_t k = 0; k < p.hz.size(); ++k)
        {
            // positive: the subwoofer later; negative: the mains later
            const double om = constants::twoPi * p.hz[k] * relMs * 0.001;
            const cd s = p.sub[k] * pol * std::polar (1.0, -std::max (0.0, om));
            const cd m = p.mains[k] * std::polar (1.0, std::min (0.0, om));
            const double ideal = std::abs (p.mains[k]) + std::abs (p.sub[k]);
            const double got = std::abs (m + s);
            const double l = ideal > 1e-15 ? std::min (40.0, 20.0 * std::log10 (ideal / std::max (got, ideal * 0.01))) : 0.0;
            sum += l;
            r.worstDb = std::max (r.worstDb, l);
        }
        r.meanDb = sum / static_cast<double> (p.hz.size());
        return r;
    }
}

CrossoverCurves crossoverCurves (const std::vector<BassChannel>& in, double fc, int phaseMode, const monitor::BassAlignment* a, double fs)
{
    CrossoverCurves c;
    const auto p = parts (in, fc, phaseMode, fs, 0.0, 1.0e9);
    const double rel = a != nullptr ? a->subDelayMs - a->mainsDelayMs : 0.0;
    const double pol = a != nullptr && a->invert ? -1.0 : 1.0;
    auto db = [] (cd v) { return 20.0 * std::log10 (std::max (std::abs (v), 1e-12)); };
    for (size_t k = 0; k < p.hz.size(); ++k)
    {
        const double om = constants::twoPi * p.hz[k] * rel * 0.001;
        c.hz.push_back (p.hz[k]);
        c.mainsDb.push_back (db (p.mains[k]));
        c.subDb.push_back (db (p.sub[k]));
        c.plainDb.push_back (db (p.mains[k] + p.sub[k]));
        c.alignedDb.push_back (db (p.mains[k] * std::polar (1.0, std::min (0.0, om)) + pol * p.sub[k] * std::polar (1.0, -std::max (0.0, om))));
    }
    return c;
}

SumLoss crossoverLoss (const std::vector<BassChannel>& in, double fc, int phaseMode, double relDelayMs, bool invert, double fs)
{
    return loss (parts (in, fc, phaseMode, fs), relDelayMs, invert);
}

std::vector<monitor::BassAlignment> designBassAlignment (const std::vector<BassChannel>& in, double fs, const std::vector<double>& crossovers)
{
    std::vector<monitor::BassAlignment> out;
    const double maxMs = monitor::BassManager::kMaxDelayMs;
    for (int mode = 0; mode < 3; ++mode)
        for (double fc : crossovers)
        {
            const auto p = parts (in, fc, mode, fs);
            if (p.hz.size() < 8) continue;
            monitor::BassAlignment a;
            a.hz = fc;
            a.phaseMode = mode;
            const auto before = loss (p, 0.0, false);
            a.lossBeforeDb = before.meanDb;
            a.worstBeforeDb = before.worstDb;
            // coarse search, then a fine one around the best point; short delays win a tie
            double bestCost = 1e9, bestMs = 0.0;
            bool bestInv = false;
            auto consider = [&] (double ms, bool inv)
            {
                const double cost = loss (p, ms, inv).meanDb + 0.002 * std::abs (ms);
                if (cost < bestCost) { bestCost = cost; bestMs = ms; bestInv = inv; }
            };
            for (int inv = 0; inv < 2; ++inv)
                for (double ms = -maxMs; ms <= maxMs + 1e-9; ms += 0.05) consider (ms, inv == 1);
            const double c0 = bestMs;
            const bool i0 = bestInv;
            for (double ms = c0 - 0.06; ms <= c0 + 0.06; ms += 0.002) consider (std::clamp (ms, -maxMs, maxMs), i0);
            const auto after = loss (p, bestMs, bestInv);
            a.subDelayMs = bestMs > 0.0 ? bestMs : 0.0;
            a.mainsDelayMs = bestMs < 0.0 ? -bestMs : 0.0;
            a.invert = bestInv;
            a.lossAfterDb = after.meanDb;
            a.worstAfterDb = after.worstDb;
            out.push_back (a);
        }
    return out;
}

} // namespace mateo::acoustic
