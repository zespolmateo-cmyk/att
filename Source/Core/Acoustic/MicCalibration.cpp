// Mateo Infinity Pro - microphone calibration file reader
#include "MicCalibration.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace mateo::acoustic
{

double MicCalibration::deviationDb (double f) const noexcept
{
    if (! loaded() || f <= 0.0) return 0.0;
    if (f <= hz.front()) return db.front();
    if (f >= hz.back()) return db.back();
    const auto it = std::upper_bound (hz.begin(), hz.end(), f);
    const size_t i = static_cast<size_t> (it - hz.begin());
    const double a = std::log (hz[i - 1]), b = std::log (hz[i]);
    const double t = (std::log (f) - a) / (b - a);
    return db[i - 1] + (db[i] - db[i - 1]) * t;
}

namespace
{
    std::string lower (std::string s)
    {
        for (auto& c : s) c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
        return s;
    }

    bool toNumber (const std::string& tok, double& v)
    {
        if (tok.empty()) return false;
        char* end = nullptr;
        v = std::strtod (tok.c_str(), &end);
        return end != tok.c_str() && *end == '\0' && std::isfinite (v);
    }

    // numbers of one line; decides whether commas are decimal marks or separators
    std::vector<double> numbersOf (std::string line)
    {
        for (auto& c : line) if (c == '\t' || c == ';') c = ' ';
        const bool hasDot = line.find ('.') != std::string::npos;
        std::istringstream ws (line);
        std::vector<std::string> words;
        for (std::string w; ws >> w;) words.push_back (w);
        const bool commaIsDecimal = ! hasDot && words.size() >= 2;
        std::vector<std::string> toks;
        for (auto w : words)
        {
            if (commaIsDecimal) { std::replace (w.begin(), w.end(), ',', '.'); toks.push_back (w); continue; }
            std::string cur;
            for (char c : w)
            {
                if (c == ',') { if (! cur.empty()) toks.push_back (cur); cur.clear(); }
                else cur += c;
            }
            if (! cur.empty()) toks.push_back (cur);
        }
        std::vector<double> out;
        for (const auto& t : toks)
        {
            double v;
            if (! toNumber (t, v)) break;          // stop at the first word that is not a number
            out.push_back (v);
        }
        return out;
    }
}

MicCalibration MicCalibration::parse (const std::string& text, const std::string& name, std::string& error)
{
    MicCalibration c;
    c.name = name;
    std::istringstream in (text);
    std::string line;
    double lastHz = 0.0;
    int bad = 0;
    while (std::getline (in, line))
    {
        if (! line.empty() && line.back() == '\r') line.pop_back();
        const auto first = line.find_first_not_of (" \t");
        if (first == std::string::npos) continue;
        line = line.substr (first);
        const std::string low = lower (line);
        const auto sf = low.find ("sens factor");
        if (sf != std::string::npos)
        {
            const auto eq = low.find_first_of ("=:", sf);
            if (eq != std::string::npos)
            {
                std::string rest = line.substr (eq + 1);
                std::replace (rest.begin(), rest.end(), ',', '.');
                const double v = std::strtod (rest.c_str(), nullptr);
                c.sensFactorDb = v;
                c.hasSensFactor = true;
            }
            continue;
        }
        if (line[0] == '*' || line[0] == '#' || line[0] == '"' || line[0] == '/' || std::isalpha (static_cast<unsigned char> (line[0])))
            continue;
        const auto nums = numbersOf (line);
        if (nums.size() < 2) { ++bad; continue; }
        const double f = nums[0], d = nums[1];
        if (f <= 0.0 || f > 100000.0 || std::abs (d) > 60.0) { ++bad; continue; }
        if (f <= lastHz) { ++bad; continue; }
        c.hz.push_back (f);
        c.db.push_back (d);
        lastHz = f;
    }
    if (! c.loaded())
    {
        error = "W pliku nie ma co najmniej 3 wierszy \"częstotliwość  dB\" - to nie jest plik kalibracji mikrofonu.";
        return {};
    }
    if (bad > static_cast<int> (c.hz.size()))
    {
        error = "Plik zawiera więcej błędnych wierszy niż poprawnych - sprawdź, czy to właściwy plik.";
        return {};
    }
    error.clear();
    return c;
}

} // namespace mateo::acoustic
