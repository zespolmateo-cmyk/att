// Mateo Infinity Pro - spatial calibration of a speaker system (etap M10)
#include "SpatialCalibration.h"

#include <algorithm>
#include <cmath>

namespace mateo::acoustic
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    double dot (const ambi::Vec3& a, const ambi::Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    ambi::Vec3 sub (const ambi::Vec3& a, const ambi::Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    double norm (const ambi::Vec3& a) { return std::sqrt (dot (a, a)); }

    // band-limited value of x at a fractional index (Hann-windowed sinc, 16 taps each side)
    double interp (const std::vector<float>& x, double pos)
    {
        const int i0 = static_cast<int> (std::floor (pos));
        const double f = pos - i0;
        constexpr int H = 16;
        double s = 0.0;
        for (int k = -H + 1; k <= H; ++k)
        {
            const int i = i0 + k;
            if (i < 0 || i >= static_cast<int> (x.size())) continue;
            const double t = k - f;
            const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (kPi * t) / (kPi * t);
            const double w = 0.5 + 0.5 * std::cos (kPi * t / H);
            s += x[static_cast<size_t> (i)] * sinc * w;
        }
        return s;
    }
}

ambi::Vec3 micPoint (int slot, double d) noexcept
{
    switch (slot)
    {
        case 1: return { 0.0, d, 0.0 };
        case 2: return { d, 0.0, 0.0 };
        case 3: return { 0.0, 0.0, d };
        default: return { 0.0, 0.0, 0.0 };
    }
}

const char* slotName (int slot) noexcept
{
    switch (slot)
    {
        case 1: return "W LEWO";
        case 2: return "DO PRZODU";
        case 3: return "W GÓRĘ";
        default: return "ŚRODEK";
    }
}

double relativeDelaySamples (const std::vector<float>& a, double aStart, const std::vector<float>& b, double bStart,
                             double centre, double fs, double halfWindowMs)
{
    const int W = std::max (8, static_cast<int> (std::lround (halfWindowMs * 1e-3 * fs)));
    const int L = W;                                    // lags searched: +- the window
    // a windowed around the direct sound, on integer samples of the common time line
    const int c0 = static_cast<int> (std::lround (centre));
    std::vector<double> wa (static_cast<size_t> (2 * W + 1));
    for (int i = -W; i <= W; ++i)
    {
        const double t = c0 + i - aStart;
        const double v = t >= 0.0 && t < static_cast<double> (a.size()) ? interp (a, t) : 0.0;
        wa[static_cast<size_t> (i + W)] = v * (0.5 + 0.5 * std::cos (kPi * i / W));
    }
    auto corr = [&] (double lag)
    {
        double s = 0.0;
        for (int i = -W; i <= W; ++i)
        {
            const double t = c0 + i + lag - bStart;
            if (t < 0.0 || t >= static_cast<double> (b.size())) continue;
            s += wa[static_cast<size_t> (i + W)] * interp (b, t);
        }
        return s;
    };
    // integer search, then golden-section refinement of the band-limited correlation
    int best = 0;
    double bv = -1e300;
    for (int lag = -L; lag <= L; ++lag)
    {
        const double v = corr (lag);
        if (v > bv) { bv = v; best = lag; }
    }
    double lo = best - 1.0, hi = best + 1.0;
    const double g = 0.5 * (std::sqrt (5.0) - 1.0);
    double x1 = hi - g * (hi - lo), x2 = lo + g * (hi - lo);
    double f1 = corr (x1), f2 = corr (x2);
    for (int it = 0; it < 40; ++it)
    {
        if (f1 > f2) { hi = x2; x2 = x1; f2 = f1; x1 = hi - g * (hi - lo); f1 = corr (x1); }
        else { lo = x1; x1 = x2; f1 = f2; x2 = lo + g * (hi - lo); f2 = corr (x2); }
    }
    return 0.5 * (lo + hi);
}

LocateResult locateSpeaker (const std::array<double, kLocateSlots>& r, double d)
{
    LocateResult res;
    if (d < 0.05) { res.message = "Odstęp punktów mikrofonu jest za mały (najmniej 5 cm)."; return res; }
    for (double v : r)
        if (! std::isfinite (v) || v <= d) { res.message = "Brak odległości z jednego z punktów albo głośnik bliżej niż odstęp punktów."; return res; }
    // closed form: |s|^2 = r0^2 and |s - d e|^2 = r^2 give s.e = (r0^2 - r^2 + d^2) / 2d
    const double r0 = r[0];
    ambi::Vec3 s { (r0 * r0 - r[2] * r[2] + d * d) / (2.0 * d), (r0 * r0 - r[1] * r[1] + d * d) / (2.0 * d), (r0 * r0 - r[3] * r[3] + d * d) / (2.0 * d) };
    // least squares over all four distances (Gauss-Newton)
    for (int it = 0; it < 30; ++it)
    {
        double JtJ[9] {}, Jtr[3] {};
        for (int k = 0; k < kLocateSlots; ++k)
        {
            const auto v = sub (s, micPoint (k, d));
            const double len = std::max (1e-9, norm (v));
            const double e = len - r[static_cast<size_t> (k)];
            const double j[3] = { v.x / len, v.y / len, v.z / len };
            for (int a = 0; a < 3; ++a)
            {
                Jtr[a] += j[a] * e;
                for (int b = 0; b < 3; ++b) JtJ[a * 3 + b] += j[a] * j[b];
            }
        }
        std::vector<double> m (JtJ, JtJ + 9);
        if (! ambi::invert (m, 3)) break;
        ambi::Vec3 step { m[0] * Jtr[0] + m[1] * Jtr[1] + m[2] * Jtr[2], m[3] * Jtr[0] + m[4] * Jtr[1] + m[5] * Jtr[2], m[6] * Jtr[0] + m[7] * Jtr[1] + m[8] * Jtr[2] };
        s = sub (s, step);
        if (norm (step) < 1e-9) break;
    }
    double ss = 0.0;
    for (int k = 0; k < kLocateSlots; ++k)
    {
        const double e = norm (sub (s, micPoint (k, d))) - r[static_cast<size_t> (k)];
        ss += e * e;
    }
    res.position = s;
    res.distanceM = norm (s);
    ambi::angles (s, res.az, res.el);
    res.residualMm = 1000.0 * std::sqrt (ss / kLocateSlots);
    // a distance difference error of sigma moves the direction by about sigma / d radians; sigma: the
    // residual and +-2 mm of placement at each of two points
    const double sigma = std::sqrt (std::pow (res.residualMm * 1e-3, 2.0) + 2.0 * 0.002 * 0.002);
    res.uncertaintyDeg = sigma / d * 180.0 / kPi;
    res.ok = std::isfinite (res.az) && std::isfinite (res.el) && res.distanceM > 0.0;
    if (! res.ok) res.message = "Położenia nie da się wyznaczyć z tych odległości.";
    return res;
}

//==============================================================================
std::string mirrorName (const std::string& n)
{
    if (n == "L") return "P";
    if (n == "P") return "L";
    if (n == "LFE" || n == "SUB" || n == "C" || n.empty()) return {};
    if (n[0] == 'L') return "P" + n.substr (1);
    if (n[0] == 'P') return "L" + n.substr (1);
    return {};
}

namespace
{
    bool isRightName (const std::string& n) { return ! n.empty() && n[0] == 'P'; }
    std::string leftForm (const std::string& n) { return isRightName (n) ? mirrorName (n) : n; }

    // nominal +- tolerance chosen by Mateo (where BS.2051 has a single value or nothing)
    PositionRange mateo (double az, double el, double azTol, double elTol, const std::string& why)
    {
        PositionRange r;
        r.azMin = az - azTol; r.azMax = az + azTol;
        r.elMin = el - elTol; r.elMax = el + elTol;
        r.source = why;
        return r;
    }
    PositionRange std2051 (double azMin, double azMax, double elMin, double elMax, bool azStd, bool elStd, const std::string& sys)
    {
        PositionRange r { azMin, azMax, elMin, elMax, azStd, elStd, sys };
        return r;
    }
}

bool recommendedRange (const std::string& layoutId, const std::string& speaker, PositionRange& r)
{
    const std::string n = leftForm (speaker);
    if (n == "LFE" || n == "SUB" || n.empty()) return false;
    const std::string& id = layoutId;
    // single nominal values of the Recommendation: +-5 degrees (Mateo)
    const std::string single = "BS.2051: tylko wartość nominalna, tolerancja ±5° (Mateo)";
    if (id == "2.0")
    {
        if (n == "L") { r = mateo (30.0, 0.0, 5.0, 5.0, "BS.2051 system A: " + single); return true; }
        return false;
    }
    if (id == "4.0")
    {
        if (n == "L") { r = mateo (45.0, 0.0, 10.0, 5.0, "Kwadro (poza BS.2051): nominał ±10° (Mateo)"); return true; }
        if (n == "Ls") { r = mateo (135.0, 0.0, 10.0, 5.0, "Kwadro (poza BS.2051): nominał ±10° (Mateo)"); return true; }
        return false;
    }
    const bool sysB = id == "5.1" || id == "5.1.2", sysD = id == "5.1.4";
    const bool sysI = id == "7.1" || id == "7.1.2" || id == "7.1.4" || id == "9.1.6";
    const std::string tag = id == "5.1" ? "BS.2051 system B" : (id == "5.1.4" ? "BS.2051 system D" : (id == "7.1" ? "BS.2051 system I" : (id == "7.1.4" ? "BS.2051 system J"
                          : "BS.2051 (" + std::string (sysB ? "system B" : "system I/J") + " dla wspólnych głośników)")));
    if (n == "C") { r = mateo (0.0, 0.0, 5.0, 5.0, tag + ": " + single); return true; }
    if (n == "L")
    {
        if (sysI) { r = std2051 (30.0, 45.0, -5.0, 5.0, true, false, tag + ", wysokość ±5° (Mateo)"); return true; }
        r = mateo (30.0, 0.0, 5.0, 5.0, tag + ": " + single);
        return true;
    }
    if (n == "Ls" && (sysB || sysD))
    {
        if (sysD) { r = std2051 (100.0, 120.0, -5.0, 5.0, true, false, tag + ", wysokość ±5° (Mateo)"); return true; }
        r = std2051 (100.0, 120.0, 0.0, 15.0, true, true, tag);
        return true;
    }
    if (n == "Lss" && sysI) { r = std2051 (85.0, 110.0, -5.0, 5.0, true, false, tag + ", wysokość ±5° (Mateo)"); return true; }
    if (n == "Lrs" && sysI) { r = std2051 (120.0, 150.0, -5.0, 5.0, true, false, tag + ", wysokość ±5° (Mateo)"); return true; }
    if (n == "Ltf") { r = std2051 (30.0, 45.0, 30.0, 55.0, true, true, tag); return true; }
    if (n == "Ltr")
    {
        if (sysD) { r = std2051 (100.0, 135.0, 30.0, 55.0, true, true, tag); return true; }
        r = std2051 (100.0, 150.0, 30.0, 55.0, true, true, tag);
        return true;
    }
    if (n == "Ltm") { r = std2051 (80.0, 100.0, 30.0, 55.0, false, true, "poza BS.2051: azymut 90 ±10° (Mateo), wysokość jak dla górnych głośników BS.2051"); return true; }
    if (n == "Lw") { r = mateo (60.0, 0.0, 10.0, 5.0, "poza BS.2051 (Dolby): nominał ±10° (Mateo)"); return true; }
    return false;
}

SystemCheck checkSystem (const std::string& layoutId, const std::vector<SpeakerPlace>& places)
{
    SystemCheck c;
    c.system = layoutId == "2.0" ? "ITU-R BS.2051, system A (0+2+0)" : layoutId == "5.1" ? "ITU-R BS.2051, system B (0+5+0)"
             : layoutId == "5.1.4" ? "ITU-R BS.2051, system D (4+5+0)" : layoutId == "7.1" ? "ITU-R BS.2051, system I (0+7+0)"
             : layoutId == "7.1.4" ? "ITU-R BS.2051, system J (4+7+0)" : layoutId == "4.0" ? "kwadro (poza BS.2051, zakresy Mateo)"
             : "Dolby " + layoutId + " (zakresy BS.2051 dla wspólnych głośników, reszta Mateo)";
    auto find = [&places] (const std::string& n) -> const SpeakerPlace*
    {
        for (const auto& p : places) if (p.name == n) return &p;
        return nullptr;
    };
    double arrMin = 1e9, arrMax = -1e9;
    for (const auto& p : places)
    {
        PlaceCheck pc;
        pc.name = p.name;
        if (! p.lfe)
        {
            arrMin = std::min (arrMin, p.arrivalAfterMs);
            arrMax = std::max (arrMax, p.arrivalAfterMs);
        }
        if (! p.lfe && recommendedRange (layoutId, p.name, pc.range))
        {
            pc.hasRange = true;
            // the left form: a right speaker mirrored; C against its +- range
            double az = isRightName (p.name) ? -p.az : p.az;
            if (p.name == "C") az = p.az;
            const auto& R = pc.range;
            pc.azOffBy = az < R.azMin ? R.azMin - az : (az > R.azMax ? az - R.azMax : 0.0);
            pc.elOffBy = p.el < R.elMin ? R.elMin - p.el : (p.el > R.elMax ? p.el - R.elMax : 0.0);
            pc.azOk = pc.azOffBy < 0.05;
            pc.elOk = pc.elOffBy < 0.05;
            if (! pc.azOk) ++c.problems;
            if (! pc.elOk) ++c.problems;
        }
        c.speakers.push_back (pc);
    }
    // pairs: within 10 degrees when the nominal azimuth is above 45, otherwise 5 (Mateo; BS.2051 asks
    // for perfect symmetry there)
    for (const auto& p : places)
    {
        if (p.lfe || isRightName (p.name)) continue;
        const auto m = mirrorName (p.name);
        if (m.empty()) continue;
        const auto* q = find (m);
        if (q == nullptr) continue;
        SystemCheck::Pair pr;
        pr.left = p.name;
        pr.right = m;
        pr.azDiff = std::abs (p.az + q->az);
        pr.elDiff = std::abs (p.el - q->el);
        PositionRange rr;
        const double nominal = recommendedRange (layoutId, p.name, rr) ? 0.5 * (rr.azMin + rr.azMax) : std::abs (p.az);
        pr.limit = nominal > 45.0 ? 10.0 : 5.0;
        pr.ok = pr.azDiff <= pr.limit && pr.elDiff <= pr.limit;
        if (! pr.ok) ++c.problems;
        c.pairs.push_back (pr);
    }
    // surrounds of one side: 30 - 60 degrees apart (BS.2051 systems G, I, J)
    const std::pair<std::string, std::string> sides[] = { { "Lss", "Lrs" }, { "Pss", "Prs" } };
    for (const auto& side : sides)
    {
        const auto* a = find (side.first);
        const auto* b = find (side.second);
        if (a == nullptr || b == nullptr) continue;
        SystemCheck::Spacing sp { side.first, side.second, std::abs (std::remainder (b->az - a->az, 360.0)), true };
        sp.ok = sp.deg >= 30.0 && sp.deg <= 60.0;
        if (! sp.ok) ++c.problems;
        c.spacings.push_back (sp);
    }
    c.arrivalSpreadUs = arrMax > arrMin ? 1000.0 * (arrMax - arrMin) : 0.0;
    c.arrivalOk = c.arrivalSpreadUs <= 100.0;
    if (! c.arrivalOk) ++c.problems;
    return c;
}

ambi::Layout placedLayout (const ambi::Layout& nominal, const std::vector<SpeakerPlace>& places)
{
    ambi::Layout l = nominal;
    l.id = "zmierzony";
    l.name = "Twój system (" + nominal.name + ")";
    for (auto& s : l.speakers)
        for (const auto& p : places)
            if (p.name == s.name && ! s.lfe) { s.az = p.az; s.el = p.el; }
    return l;
}

} // namespace mateo::acoustic
