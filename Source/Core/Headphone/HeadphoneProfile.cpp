// Mateo Infinity Pro - headphone correction profiles
#include "HeadphoneProfile.h"
#include "../Acoustic/AcousticMeasurement.h"
#include "../Acoustic/Correction.h"
#include "../Acoustic/RoomAnalysis.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace mateo::headphone
{

double HeadphoneProfile::eqDb (double f, double fs) const
{
    return dsp::eqDb (bands, f, fs) + preampDb;
}

double HeadphoneProfile::maxGainDb (double fs) const
{
    double top = -1e9;
    for (double f = 20.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 48.0))
        top = std::max (top, eqDb (f, fs));
    return top;
}

bool HeadphoneProfile::validate (std::string& error) const
{
    auto fail = [&error] (const std::string& e) { error = e; return false; };
    if (bands.empty()) return fail ("Profil słuchawek nie ma żadnego filtra.");
    if (static_cast<int> (bands.size()) > kMaxHeadphoneBands) return fail ("Profil ma więcej niż 20 filtrów.");
    if (! (preampDb >= -30.0 && preampDb <= 0.0)) return fail ("Preamp musi być między -30 a 0 dB.");
    for (const auto& b : bands)
        if (! (b.hz >= 10.0 && b.hz <= 24000.0 && b.q >= 0.1 && b.q <= 20.0 && std::abs (b.gainDb) <= 20.0 && b.type >= 0 && b.type <= 2))
            return fail ("Filtr poza dozwolonym zakresem (10 Hz - 24 kHz, Q 0,1 - 20, ±20 dB).");
    // the EQ with its preamp must not raise the level: a small rounding of the file is tolerated
    if (maxGainDb() > 0.5) return fail ("Filtry z preampem podnoszą poziom ponad 0 dB - zbyt mały preamp.");
    return true;
}

namespace
{
    std::string upper (std::string s)
    {
        for (auto& c : s) c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
        return s;
    }
    std::vector<std::string> words (const std::string& line)
    {
        std::vector<std::string> w;
        std::istringstream in (line);
        std::string x;
        while (in >> x) w.push_back (x);
        return w;
    }
    bool number (const std::string& s, double& v)
    {
        std::string t = s;
        std::replace (t.begin(), t.end(), ',', '.');
        char* end = nullptr;
        v = std::strtod (t.c_str(), &end);
        return end != t.c_str() && std::isfinite (v);
    }
    // value after a keyword ("Fc 105 Hz", "Gain -3.2 dB", "Q 0.7")
    bool after (const std::vector<std::string>& w, const char* key, double& v)
    {
        for (size_t i = 0; i + 1 < w.size(); ++i)
            if (upper (w[i]) == key) return number (w[i + 1], v);
        return false;
    }
}

bool parseEqualizerApo (const std::string& text, HeadphoneProfile& out, std::string& error)
{
    HeadphoneProfile p;
    p.source = "APO";
    bool preamp = false;
    std::istringstream in (text);
    std::string line;
    int lineNo = 0;
    while (std::getline (in, line))
    {
        ++lineNo;
        if (! line.empty() && line.back() == '\r') line.pop_back();
        const auto w = words (line);
        if (w.empty() || w[0][0] == '#') continue;
        const std::string head = upper (w[0]);
        if (head == "PREAMP:")
        {
            if (w.size() < 2 || ! number (w[1], p.preampDb)) { error = "Niezrozumiała linia Preamp (" + std::to_string (lineNo) + ")."; return false; }
            preamp = true;
            continue;
        }
        if (head.rfind ("FILTER", 0) != 0) continue;            // other APO commands are not filters
        // Filter 3: ON PK Fc 105 Hz Gain -3.2 dB Q 0.70
        size_t k = 1;
        while (k < w.size() && upper (w[k]) != "ON" && upper (w[k]) != "OFF") ++k;
        if (k + 1 >= w.size()) { error = "Niezrozumiała linia filtra (" + std::to_string (lineNo) + ")."; return false; }
        if (upper (w[k]) == "OFF") continue;
        const std::string type = upper (w[k + 1]);
        dsp::EqBand b;
        double q = 0.0;
        const bool hasQ = after (w, "Q", q);
        if (type == "PK" || type == "PEQ") { b.type = 0; if (! hasQ) { error = "Filtr PK bez Q (linia " + std::to_string (lineNo) + ")."; return false; } }
        else if (type == "LSC" || type == "LS") { b.type = 1; if (! hasQ) q = 0.70710678; }
        else if (type == "HSC" || type == "HS") { b.type = 2; if (! hasQ) q = 0.70710678; }
        else
        {
            error = "Filtr typu " + w[k + 1] + " nie jest obsługiwany (linia " + std::to_string (lineNo) + "); obsługiwane: PK, LSC, HSC, LS, HS.";
            return false;
        }
        if (! after (w, "FC", b.hz) || ! after (w, "GAIN", b.gainDb))
        {
            error = "Filtr bez Fc lub Gain (linia " + std::to_string (lineNo) + ").";
            return false;
        }
        b.q = q;
        p.bands.push_back (b);
    }
    if (p.bands.empty()) { error = "Plik nie zawiera filtrów Equalizer APO (linie \"Filter N: ON PK Fc ... Gain ... Q ...\")."; return false; }
    if (! preamp)   // no Preamp line: enough headroom for the highest boost
    {
        double top = 0.0;
        for (double f = 20.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 48.0)) top = std::max (top, dsp::eqDb (p.bands, f, 48000.0));
        p.preampDb = -top;
    }
    if (! p.validate (error)) return false;
    out = std::move (p);
    return true;
}

bool parseAutoEqCsv (const std::string& text, std::vector<double>& hz, std::vector<double>& raw, std::vector<double>& target, std::string& error)
{
    std::istringstream in (text);
    std::string line;
    if (! std::getline (in, line)) { error = "Pusty plik."; return false; }
    if (! line.empty() && line.back() == '\r') line.pop_back();
    std::vector<std::string> cols;
    {
        std::istringstream h (line);
        std::string c;
        while (std::getline (h, c, ',')) cols.push_back (upper (c));
    }
    int cf = -1, cr = -1, ct = -1;
    for (int i = 0; i < static_cast<int> (cols.size()); ++i)
    {
        if (cols[static_cast<size_t> (i)] == "FREQUENCY") cf = i;
        if (cols[static_cast<size_t> (i)] == "RAW") cr = i;
        if (cols[static_cast<size_t> (i)] == "TARGET") ct = i;
    }
    if (cf < 0 || cr < 0) { error = "Brak kolumn frequency i raw (plik wyników AutoEQ)."; return false; }
    if (ct < 0) { error = "Brak kolumny target: bez krzywej docelowej nie wiadomo, do czego korygować słuchawki."; return false; }
    hz.clear(); raw.clear(); target.clear();
    while (std::getline (in, line))
    {
        if (! line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> v;
        std::istringstream r (line);
        std::string c;
        while (std::getline (r, c, ',')) v.push_back (c);
        double f = 0.0, a = 0.0, t = 0.0;
        if (static_cast<int> (v.size()) <= std::max ({ cf, cr, ct })) continue;
        if (! number (v[static_cast<size_t> (cf)], f) || ! number (v[static_cast<size_t> (cr)], a) || ! number (v[static_cast<size_t> (ct)], t)) continue;
        if (f <= 0.0 || (! hz.empty() && f <= hz.back())) continue;
        hz.push_back (f);
        raw.push_back (a);
        target.push_back (t);
    }
    if (hz.size() < 50 || hz.front() > 40.0 || hz.back() < 12000.0)
    {
        error = "Za mało punktów albo za wąski zakres (potrzeba 20 Hz - 12 kHz).";
        return false;
    }
    return true;
}

HeadphoneProfile designFromResponse (const std::string& name, const std::vector<double>& hz, const std::vector<double>& raw,
                                     const std::vector<double>& target, double fs)
{
    HeadphoneProfile p;
    p.name = name;
    p.source = "CSV";
    // on our 1/48 octave grid (log-frequency interpolation)
    const auto grid = acoustic::logGrid (20.0, 20000.0, 48);
    auto at = [&hz] (const std::vector<double>& v, double f)
    {
        if (f <= hz.front()) return v.front();
        if (f >= hz.back()) return v.back();
        const auto it = std::upper_bound (hz.begin(), hz.end(), f);
        const size_t i = static_cast<size_t> (it - hz.begin());
        const double t = std::log (f / hz[i - 1]) / std::log (hz[i] / hz[i - 1]);
        return v[i - 1] + t * (v[i] - v[i - 1]);
    };
    std::vector<double> err (grid.size());
    for (size_t k = 0; k < grid.size(); ++k) err[k] = at (raw, grid[k]) - at (target, grid[k]);
    // headphone measurements are reliable in detail below a few kHz only
    const auto sm = acoustic::smoothVariable (grid, err, 12.0, 6.0, 1000.0, 4000.0);
    // a broadband offset is a volume, not a correction
    std::vector<double> mid;
    for (size_t k = 0; k < grid.size(); ++k) if (grid[k] >= 200.0 && grid[k] <= 2000.0) mid.push_back (sm[k]);
    std::sort (mid.begin(), mid.end());
    const double off = mid.empty() ? 0.0 : mid[mid.size() / 2];
    std::vector<double> desired (grid.size()), weight (grid.size());
    for (size_t k = 0; k < grid.size(); ++k)
    {
        desired[k] = -(sm[k] - off);
        weight[k] = grid[k] <= 10000.0 ? 1.0 : (grid[k] <= 16000.0 ? 0.3 : 0.0);
    }
    p.bands = acoustic::fitParametric (grid, desired, weight, 6.0, -12.0, 10, fs);
    double before = 0.0, after = 0.0;
    int n = 0;
    for (size_t k = 0; k < grid.size(); ++k)
        if (grid[k] <= 10000.0)
        {
            const double e = sm[k] - off;
            before += e * e;
            const double a = e + dsp::eqDb (p.bands, grid[k], fs);
            after += a * a;
            ++n;
        }
    p.rmsBeforeDb = n > 0 ? std::sqrt (before / n) : 0.0;
    p.rmsAfterDb = n > 0 ? std::sqrt (after / n) : 0.0;
    double top = 0.0;
    for (double f = 20.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 48.0)) top = std::max (top, dsp::eqDb (p.bands, f, fs));
    p.preampDb = -top;
    p.hz = grid;
    for (double f : grid) { p.rawDb.push_back (at (raw, f) - off); p.targetDb.push_back (at (target, f)); }
    return p;
}

} // namespace mateo::headphone
