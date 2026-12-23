// Mateo Engineering Studio Pro - Etap 5: extended Circuit Lab tools (implementation)
#include "CircuitTools.h"
#include "Circuit.h"
#include "SpiceParser.h"
#include "ModelLibrary.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>

namespace mateo::circuit::tools
{

namespace
{
    std::string lower (std::string s) { for (auto& c : s) c = static_cast<char> (std::tolower (static_cast<unsigned char> (c))); return s; }
    std::string upper (std::string s) { for (auto& c : s) c = static_cast<char> (std::toupper (static_cast<unsigned char> (c))); return s; }

    std::vector<std::string> splitWs (const std::string& l)
    {
        std::vector<std::string> t;
        std::istringstream is (l);
        std::string w;
        while (is >> w) t.push_back (w);
        return t;
    }

    std::string join (const std::vector<std::string>& t)
    {
        std::string s;
        for (const auto& w : t) { if (! s.empty()) s += ' '; s += w; }
        return s;
    }

    // logical lines (continuations joined); comments kept as they are
    std::vector<std::string> logicalLines (const std::string& text)
    {
        std::vector<std::string> out;
        std::istringstream is (text);
        std::string raw;
        while (std::getline (is, raw))
        {
            if (! raw.empty() && raw.back() == '\r') raw.pop_back();
            size_t p = 0;
            while (p < raw.size() && std::isspace (static_cast<unsigned char> (raw[p]))) ++p;
            if (p < raw.size() && raw[p] == '+' && ! out.empty()) { out.back() += " " + raw.substr (p + 1); continue; }
            out.push_back (raw);
        }
        return out;
    }

    std::string joinLines (const std::vector<std::string>& lines)
    {
        std::string s;
        for (const auto& l : lines) s += l + "\n";
        return s;
    }

    bool isElementLine (const std::string& l)
    {
        size_t p = 0;
        while (p < l.size() && std::isspace (static_cast<unsigned char> (l[p]))) ++p;
        return p < l.size() && std::isalpha (static_cast<unsigned char> (l[p]));
    }

    // positional tokens of an element line ("(" ")" glued tokens kept as they are)
    void positional (const std::vector<std::string>& t, std::vector<size_t>& idx)
    {
        for (size_t i = 1; i < t.size(); ++i)
            if (t[i].find ('=') == std::string::npos) idx.push_back (i);
    }

    size_t nodeCountFor (char kind, size_t npos)
    {
        switch (kind)
        {
            case 'r': case 'c': case 'l': case 'v': case 'i': case 'd': return 2;
            case 'q': case 'm': return npos >= 5 ? 4 : 3;
            case 'j': return 3;
            case 'x': return npos > 0 ? npos - 1 : 0;
            default: return 0;
        }
    }

    double numberOf (const std::string& t, double def)
    {
        double v = def;
        if (! SpiceParser::parseValue (t, v)) return def;
        return v;
    }

    std::string kvGet (const std::vector<std::string>& t, const std::string& key)
    {
        for (const auto& w : t)
        {
            const auto eq = w.find ('=');
            if (eq != std::string::npos && upper (w.substr (0, eq)) == key) return w.substr (eq + 1);
        }
        return {};
    }

    void kvSet (std::vector<std::string>& t, const std::string& key, const std::string& value)
    {
        for (auto& w : t)
        {
            const auto eq = w.find ('=');
            if (eq != std::string::npos && upper (w.substr (0, eq)) == key) { w = key + "=" + value; return; }
        }
        t.push_back (key + "=" + value);
    }

    bool isTubeType (const std::string& u)
    {
        if (u == "12AX7" || u == "ECC83" || u == "12AU7" || u == "ECC82" || u == "12AT7" || u == "ECC81" || u == "TRIODE" || u == "EF86" || u == "PENTODE")
            return true;
        if (auto* e = findLibraryEntry (u)) return std::string (e->kind) == "TRIODE";
        return false;
    }

    // ".model NAME TYPE k=v ..." from the netlist or the libraries
    bool findModel (const std::vector<std::string>& lines, const std::string& nameUpper, std::string& type, std::map<std::string, std::string>& params)
    {
        auto parseCard = [&] (const std::string& line) -> bool
        {
            std::string l = line;
            for (auto& c : l) if (c == '(' || c == ')') c = ' ';
            const auto t = splitWs (l);
            if (t.size() < 3 || lower (t[0]) != ".model" || upper (t[1]) != nameUpper) return false;
            type = upper (t[2]);
            for (size_t i = 3; i < t.size(); ++i)
            {
                const auto eq = t[i].find ('=');
                if (eq != std::string::npos) params[upper (t[i].substr (0, eq))] = t[i].substr (eq + 1);
            }
            return true;
        };
        for (const auto& l : lines) if (parseCard (l)) return true;
        for (const auto& l : logicalLines (SpiceParser::userLibrary())) if (parseCard (l)) return true;
        if (auto* e = findLibraryEntry (nameUpper)) return parseCard (e->spice);
        return false;
    }
}

//==============================================================================
std::string formatValue (double v)
{
    struct S { double m; const char* s; };
    static const S scales[] = { { 1e9, "G" }, { 1e6, "Meg" }, { 1e3, "k" }, { 1.0, "" }, { 1e-3, "m" }, { 1e-6, "u" }, { 1e-9, "n" }, { 1e-12, "p" } };
    const double a = std::fabs (v);
    if (a == 0.0) return "0";
    for (const auto& s : scales)
        if (a >= s.m * 0.9995)
        {
            char buf[48];
            std::snprintf (buf, sizeof (buf), "%.3g%s", v / s.m, s.s);
            return buf;
        }
    char buf[48];
    std::snprintf (buf, sizeof (buf), "%.3gp", v / 1e-12);
    return buf;
}

std::vector<ElementInfo> listElements (const std::string& netlist)
{
    std::vector<ElementInfo> out;
    bool inSub = false;
    for (const auto& l : logicalLines (netlist))
    {
        const auto t = splitWs (l);
        if (t.empty()) continue;
        const std::string h = lower (t[0]);
        if (h == ".subckt") { inSub = true; continue; }
        if (h == ".ends") { inSub = false; continue; }
        if (inSub || ! isElementLine (l) || h[0] == '*') continue;
        ElementInfo e;
        e.name = t[0];
        e.kind = h[0];
        e.line = l;
        std::vector<size_t> pidx;
        positional (t, pidx);
        const size_t nn = std::min (nodeCountFor (e.kind, pidx.size()), pidx.size());
        for (size_t k = 0; k < nn; ++k) e.nodes.push_back (t[pidx[k]]);
        if (pidx.size() > nn) e.value = (e.kind == 'q' || e.kind == 'm' || e.kind == 'x') ? t[pidx.back()] : t[pidx[nn]];
        out.push_back (e);
    }
    return out;
}

std::string setElementValue (const std::string& netlist, const std::string& element, double value)
{
    auto lines = logicalLines (netlist);
    for (auto& l : lines)
    {
        auto t = splitWs (l);
        if (t.empty() || upper (t[0]) != upper (element)) continue;
        std::vector<size_t> pidx;
        positional (t, pidx);
        const char kind = static_cast<char> (std::tolower (static_cast<unsigned char> (t[0][0])));
        const size_t nn = nodeCountFor (kind, pidx.size());
        if (pidx.size() > nn && (kind == 'r' || kind == 'c' || kind == 'l'))
        {
            char buf[48];
            std::snprintf (buf, sizeof (buf), "%.6g", value);
            t[pidx[nn]] = buf;
            l = join (t);
        }
    }
    return joinLines (lines);
}

//==============================================================================
const char* faultNamePl (FaultType t)
{
    switch (t)
    {
        case FaultType::DriedElectrolytic: return "Wyschnięty elektrolit";
        case FaultType::LeakyCapacitor:    return "Upływ kondensatora";
        case FaultType::AgedFilmCap:       return "Stary kondensator foliowy";
        case FaultType::DriftedResistor:   return "Dryf rezystora węglowego";
        case FaultType::OpenCircuit:       return "Przerwa w obwodzie";
        case FaultType::ColdJoint:         return "Zimny lut";
        case FaultType::WornTube:          return "Zużyta lampa";
        case FaultType::TiredTransistor:   return "Zmęczony tranzystor";
        case FaultType::ShortedDiode:      return "Przebita dioda";
        case FaultType::Count:             break;
    }
    return "?";
}

const char* faultDescriptionPl (FaultType t)
{
    switch (t)
    {
        case FaultType::DriedElectrolytic: return "Pojemność spada nawet o 80%, rośnie ESR - mniej basu, słabsze odsprzęganie, przydźwięk.";
        case FaultType::LeakyCapacitor:    return "Prąd stały przecieka przez dielektryk - przesunięty punkt pracy, trzaski przy potencjometrach.";
        case FaultType::AgedFilmCap:       return "Pojemność dryfuje o kilkanaście procent - przesunięte częstotliwości filtrów i korektorów.";
        case FaultType::DriftedResistor:   return "Rezystor węglowy rośnie z wiekiem (do +50%) - zmiana wzmocnienia i polaryzacji.";
        case FaultType::OpenCircuit:       return "Pęknięta ścieżka lub urwana nóżka - element praktycznie znika z obwodu.";
        case FaultType::ColdJoint:         return "Szeregowa rezystancja od 10 Ω do 10 kΩ i pojemność pasożytnicza na połączeniu.";
        case FaultType::WornTube:          return "Emisja katody spada do 40% - mniejsze wzmocnienie, wcześniejsze obcinanie.";
        case FaultType::TiredTransistor:   return "Wzmocnienie prądowe β spada do 30% - przesunięty punkt pracy, więcej zniekształceń.";
        case FaultType::ShortedDiode:      return "Złącze przebite - dioda zachowuje się jak zwora (1 Ω).";
        case FaultType::Count:             break;
    }
    return "";
}

bool faultApplies (FaultType t, const ElementInfo& e)
{
    const double v = numberOf (e.value, 0.0);
    switch (t)
    {
        case FaultType::DriedElectrolytic: return e.kind == 'c' && v >= 0.99e-6;
        case FaultType::LeakyCapacitor:    return e.kind == 'c';
        case FaultType::AgedFilmCap:       return e.kind == 'c' && v < 0.99e-6;
        case FaultType::DriftedResistor:   return e.kind == 'r';
        case FaultType::OpenCircuit:       return e.kind == 'r' || e.kind == 'c' || e.kind == 'l' || e.kind == 'd';
        case FaultType::ColdJoint:         return ! e.nodes.empty() && e.kind != 'v' && e.kind != 'i' && e.kind != 'k';
        case FaultType::WornTube:          return e.kind == 'x' && isTubeType (upper (e.value));
        case FaultType::TiredTransistor:   return e.kind == 'q';
        case FaultType::ShortedDiode:      return e.kind == 'd';
        case FaultType::Count:             break;
    }
    return false;
}

std::string applyFaults (const std::string& netlist, const std::vector<Fault>& faults, std::vector<std::string>* log)
{
    auto lines = logicalLines (netlist);
    std::vector<std::string> extra;
    char buf[160];
    for (const auto& f : faults)
    {
        const double s = std::clamp (f.severity, 0.0, 1.0);
        bool inSub = false;
        for (auto& l : lines)
        {
            auto t = splitWs (l);
            if (t.empty()) continue;
            const std::string h = lower (t[0]);
            if (h == ".subckt") { inSub = true; continue; }
            if (h == ".ends") { inSub = false; continue; }
            if (inSub || ! isElementLine (l) || h[0] == '*') continue;
            if (f.element != "*" && upper (t[0]) != upper (f.element)) continue;
            ElementInfo e;
            e.name = t[0]; e.kind = h[0];
            std::vector<size_t> pidx;
            positional (t, pidx);
            const size_t nn = std::min (nodeCountFor (e.kind, pidx.size()), pidx.size());
            for (size_t k = 0; k < nn; ++k) e.nodes.push_back (t[pidx[k]]);
            if (pidx.size() > nn) e.value = (e.kind == 'q' || e.kind == 'm' || e.kind == 'x') ? t[pidx.back()] : t[pidx[nn]];
            if (! faultApplies (f.type, e)) continue;

            const double v = numberOf (e.value, 0.0);
            std::string what;
            switch (f.type)
            {
                case FaultType::DriedElectrolytic:
                {
                    const double nv = v * (1.0 - 0.8 * s);
                    const double esr = numberOf (kvGet (t, "ESR"), 0.0) + 2.0 + 30.0 * s;
                    t[pidx[nn]] = formatValue (nv);
                    std::snprintf (buf, sizeof (buf), "%.3g", esr);
                    kvSet (t, "ESR", buf);
                    what = "C " + formatValue (v) + " -> " + formatValue (nv) + "F, ESR " + buf + " Ω";
                    break;
                }
                case FaultType::LeakyCapacitor:
                {
                    const double rl = 1e9 / (1.0 + 2000.0 * s);
                    kvSet (t, "RLEAK", formatValue (rl));
                    what = "upływ " + formatValue (rl) + "Ω";
                    break;
                }
                case FaultType::AgedFilmCap:
                {
                    const double nv = v * (1.0 - 0.2 * s);
                    t[pidx[nn]] = formatValue (nv);
                    what = "C " + formatValue (v) + " -> " + formatValue (nv) + "F";
                    break;
                }
                case FaultType::DriftedResistor:
                {
                    const double nv = v * (1.0 + 0.5 * s);
                    t[pidx[nn]] = formatValue (nv);
                    what = "R " + formatValue (v) + " -> " + formatValue (nv) + "Ω";
                    break;
                }
                case FaultType::OpenCircuit:
                {
                    t = { "R" + e.name + "_przerwa", e.nodes[0], e.nodes[1], "1G" };
                    what = "element usunięty (1 GΩ)";
                    break;
                }
                case FaultType::ColdJoint:
                {
                    const double r = std::pow (10.0, 1.0 + 3.0 * s);
                    const std::string mid = "lut_" + e.name;
                    extra.push_back ("R" + e.name + "_lut " + e.nodes[0] + " " + mid + " " + formatValue (r));
                    extra.push_back ("C" + e.name + "_lut " + e.nodes[0] + " " + mid + " 2p");
                    t[pidx[0]] = mid;
                    what = "zimny lut na nóżce " + e.nodes[0] + ": " + formatValue (r) + "Ω";
                    break;
                }
                case FaultType::WornTube:
                {
                    std::snprintf (buf, sizeof (buf), "%.3g", 1.0 - 0.6 * s);
                    kvSet (t, "EMISSION", buf);
                    what = std::string ("emisja ") + buf;
                    break;
                }
                case FaultType::TiredTransistor:
                {
                    const std::string mdl = t[pidx.back()];
                    std::string type;
                    std::map<std::string, std::string> prm;
                    if (! findModel (lines, upper (mdl), type, prm)) { type = "NPN"; }
                    const double bf = numberOf (prm.count ("BF") ? prm["BF"] : "100", 100.0) * (1.0 - 0.7 * s);
                    std::snprintf (buf, sizeof (buf), "%.4g", bf);
                    prm["BF"] = buf;
                    const std::string nm = upper (mdl) + "_ZM_" + upper (e.name);
                    std::string card = ".model " + nm + " " + type;
                    for (const auto& [k, val] : prm) card += " " + k + "=" + val;
                    extra.push_back (card);
                    t[pidx.back()] = nm;
                    what = std::string ("β -> ") + buf;
                    break;
                }
                case FaultType::ShortedDiode:
                {
                    t = { "R" + e.name + "_zwarcie", e.nodes[0], e.nodes[1], "1" };
                    what = "zwarcie 1 Ω";
                    break;
                }
                case FaultType::Count: break;
            }
            l = join (t);
            if (log != nullptr) log->push_back (e.name + ": " + faultNamePl (f.type) + " - " + what);
        }
    }
    // extra elements go before the first control line
    size_t at = lines.size();
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const auto t = splitWs (lines[i]);
        if (! t.empty() && t[0][0] == '.' && lower (t[0]) != ".model" && lower (t[0]) != ".subckt" && lower (t[0]) != ".ends" && lower (t[0]) != ".param") { at = i; break; }
    }
    lines.insert (lines.begin() + static_cast<long> (at), extra.begin(), extra.end());
    return joinLines (lines);
}

//==============================================================================
std::string addParasitics (const std::string& netlist, const PcbOptions& o, std::vector<std::string>* log)
{
    auto lines = logicalLines (netlist);
    std::set<std::string> nodes;
    std::vector<std::string> extra;
    int pads = 0, traces = 0;
    bool inSub = false;
    for (auto& l : lines)
    {
        auto t = splitWs (l);
        if (t.empty()) continue;
        const std::string h = lower (t[0]);
        if (h == ".subckt") { inSub = true; continue; }
        if (h == ".ends") { inSub = false; continue; }
        if (inSub || ! isElementLine (l) || h[0] == '*') continue;
        std::vector<size_t> pidx;
        positional (t, pidx);
        const char kind = h[0];
        const size_t nn = std::min (nodeCountFor (kind, pidx.size()), pidx.size());
        for (size_t k = 0; k < nn; ++k) if (t[pidx[k]] != "0" && lower (t[pidx[k]]) != "gnd") nodes.insert (t[pidx[k]]);
        if ((kind == 'r' || kind == 'c' || kind == 'l' || kind == 'd') && nn == 2 && o.padCapPf > 0.0)
        {
            extra.push_back ("Cpad_" + t[0] + " " + t[pidx[0]] + " " + t[pidx[1]] + " " + formatValue (o.padCapPf * 1e-12));
            ++pads;
        }
        // supply traces: a DC-only voltage source feeds its node through a trace
        if (kind == 'v' && nn == 2 && lower (t[0]) != "vin" && l.find ("SIN") == std::string::npos && l.find ("sin") == std::string::npos
            && lower (l).find (" ac") == std::string::npos && lower (t[0]).rfind ("vam_", 0) != 0 && o.traceNh > 0.0)
        {
            const std::string feed = t[pidx[0]] == "0" ? t[pidx[1]] : t[pidx[0]];
            const size_t which = t[pidx[0]] == "0" ? 1 : 0;
            if (feed != "0")
            {
                const std::string src = "trc_" + t[0];
                t[pidx[which]] = src;
                char rbuf[48];
                std::snprintf (rbuf, sizeof (rbuf), "%.4g", o.traceMilliOhm * 1e-3);
                extra.push_back ("Ltr_" + t[0] + " " + src + " " + feed + " " + formatValue (o.traceNh * 1e-9) + " R=" + rbuf);
                l = join (t);
                ++traces;
            }
        }
    }
    if (o.nodeCapPf > 0.0)
        for (const auto& n : nodes)
            if (n.rfind ("trc_", 0) != 0) extra.push_back ("Cpcb_" + n + " " + n + " 0 " + formatValue (o.nodeCapPf * 1e-12));
    size_t at = lines.size();
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const auto t = splitWs (lines[i]);
        if (! t.empty() && t[0][0] == '.' && lower (t[0]) != ".model" && lower (t[0]) != ".subckt" && lower (t[0]) != ".ends" && lower (t[0]) != ".param") { at = i; break; }
    }
    lines.insert (lines.begin() + static_cast<long> (at), extra.begin(), extra.end());
    if (log != nullptr)
    {
        log->push_back ("pojemność węzłów do masy: " + std::to_string (nodes.size()) + " x " + formatValue (o.nodeCapPf * 1e-12) + "F");
        log->push_back ("pojemność padów: " + std::to_string (pads) + " x " + formatValue (o.padCapPf * 1e-12) + "F");
        log->push_back ("ścieżki zasilania: " + std::to_string (traces) + " x " + formatValue (o.traceNh * 1e-9) + "H");
    }
    return joinLines (lines);
}

//==============================================================================
double snapToSeries (double v, int series)
{
    if (series <= 0 || v <= 0.0) return v;
    static const double e12[] = { 1.0, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2 };
    static const double e24[] = { 1.0, 1.1, 1.2, 1.3, 1.5, 1.6, 1.8, 2.0, 2.2, 2.4, 2.7, 3.0, 3.3, 3.6, 3.9, 4.3, 4.7, 5.1, 5.6, 6.2, 6.8, 7.5, 8.2, 9.1 };
    std::vector<double> base;
    if (series == 12) base.assign (std::begin (e12), std::end (e12));
    else if (series == 24) base.assign (std::begin (e24), std::end (e24));
    else for (int i = 0; i < 96; ++i) base.push_back (std::round (std::pow (10.0, i / 96.0) * 100.0) / 100.0);
    const double dec = std::floor (std::log10 (v));
    double best = v, bestErr = 1e300;
    for (int d = -1; d <= 1; ++d)
        for (double b : base)
        {
            const double c = b * std::pow (10.0, dec + d);
            const double err = std::fabs (std::log (c / v));
            if (err < bestErr) { bestErr = err; best = c; }
        }
    return best;
}

static double neighbourInSeries (double v, int series, int dir)
{
    // next E value up / down
    const double step = series <= 0 ? 1.02 : std::pow (10.0, 1.0 / series);
    return snapToSeries (v * std::pow (step, dir), series);
}

std::vector<double> evaluateTargets (const std::string& netlist, const std::vector<OptTarget>& targets, bool& ok)
{
    ok = false;
    std::vector<double> out (targets.size(), 0.0);
    Circuit c;
    const auto pr = SpiceParser::parse (netlist, c);
    if (! pr.ok) return out;
    c.finalize();
    const auto op = c.operatingPoint();
    if (! op.ok) return out;
    bool needAc = false;
    std::set<std::string> acNodes;
    for (const auto& t : targets) if (t.kind != OptTarget::Kind::DcVolts) { needAc = true; acNodes.insert (t.node); }
    std::map<std::string, std::pair<std::vector<double>, std::vector<double>>> curves;
    if (needAc)
    {
        std::vector<std::string> probes;
        for (const auto& n : acNodes) probes.push_back ("V(" + n + ")");
        const auto ac = c.ac (24, 5.0, 200000.0, probes);
        if (! ac.ok) return out;
        size_t k = 0;
        for (const auto& n : acNodes)
        {
            auto& cv = curves[n];
            cv.first = ac.freq;
            for (const auto& z : ac.data[k]) cv.second.push_back (20.0 * std::log10 (std::abs (z) + 1e-30));
            ++k;
        }
    }
    for (size_t i = 0; i < targets.size(); ++i)
    {
        const auto& t = targets[i];
        if (t.kind == OptTarget::Kind::DcVolts) { out[i] = c.evalProbe ("V(" + t.node + ")", op.x); continue; }
        const auto& cv = curves[t.node];
        const auto& f = cv.first;
        const auto& g = cv.second;
        if (f.empty()) return out;
        if (t.kind == OptTarget::Kind::GainDb)
        {
            size_t j = 0;
            while (j + 1 < f.size() && f[j + 1] < t.freq) ++j;
            if (j + 1 >= f.size()) { out[i] = g.back(); continue; }
            const double a = (std::log (t.freq) - std::log (f[j])) / (std::log (f[j + 1]) - std::log (f[j]));
            out[i] = g[j] + a * (g[j + 1] - g[j]);
            continue;
        }
        const double peak = *std::max_element (g.begin(), g.end());
        const double lim = peak - 3.0;
        if (t.kind == OptTarget::Kind::CornerHighHz)
        {
            size_t pk = static_cast<size_t> (std::max_element (g.begin(), g.end()) - g.begin());
            double fc = f.back();
            for (size_t j = pk; j + 1 < f.size(); ++j)
                if (g[j] >= lim && g[j + 1] < lim) { const double a = (g[j] - lim) / (g[j] - g[j + 1]); fc = std::exp (std::log (f[j]) + a * (std::log (f[j + 1]) - std::log (f[j]))); break; }
            out[i] = fc;
        }
        else
        {
            double fc = f.front();
            for (size_t j = 0; j + 1 < f.size(); ++j)
                if (g[j] < lim && g[j + 1] >= lim) { const double a = (lim - g[j]) / (g[j + 1] - g[j]); fc = std::exp (std::log (f[j]) + a * (std::log (f[j + 1]) - std::log (f[j]))); break; }
            out[i] = fc;
        }
    }
    ok = true;
    return out;
}

OptResult optimise (const std::string& netlist, const std::vector<OptVariable>& vars, const std::vector<OptTarget>& targets,
                    int eSeries, const std::function<bool (float)>& progress)
{
    OptResult res;
    const size_t n = vars.size();
    if (n == 0 || targets.empty()) { res.message = "wybierz elementy do zmiany i cele"; return res; }

    const auto elements = listElements (netlist);
    std::vector<double> start (n);
    for (size_t i = 0; i < n; ++i)
    {
        double v = std::sqrt (vars[i].lo * vars[i].hi);
        for (const auto& e : elements) if (upper (e.name) == upper (vars[i].element)) v = numberOf (e.value, v);
        start[i] = std::clamp (v, vars[i].lo, vars[i].hi);
    }

    auto build = [&] (const std::vector<double>& vals)
    {
        std::string s = netlist;
        for (size_t i = 0; i < n; ++i) s = setElementValue (s, vars[i].element, vals[i]);
        return s;
    };
    auto costOf = [&] (const std::vector<double>& achieved, bool ok)
    {
        if (! ok) return 1e9;
        double c = 0.0;
        for (size_t i = 0; i < targets.size(); ++i)
        {
            const auto& t = targets[i];
            double e = 0.0;
            switch (t.kind)
            {
                case OptTarget::Kind::GainDb:  e = (achieved[i] - t.value) / 0.5; break;
                case OptTarget::Kind::DcVolts: e = (achieved[i] - t.value) / std::max (0.05, 0.02 * std::fabs (t.value)); break;
                default: e = std::log2 (std::max (1e-3, achieved[i]) / std::max (1e-3, t.value)) * 12.0; break;
            }
            c += t.weight * e * e;
        }
        return c;
    };
    int evals = 0;
    const int maxEvals = 160 + 40 * static_cast<int> (n);
    bool cancelled = false;
    auto f = [&] (const std::vector<double>& xlog)
    {
        std::vector<double> vals (n);
        for (size_t i = 0; i < n; ++i) vals[i] = std::pow (10.0, std::clamp (xlog[i], std::log10 (vars[i].lo), std::log10 (vars[i].hi)));
        bool ok = false;
        const auto a = evaluateTargets (build (vals), targets, ok);
        ++evals;
        if (progress && ! progress (0.85f * std::min (1.0f, static_cast<float> (evals) / maxEvals))) cancelled = true;
        return costOf (a, ok);
    };

    // Nelder-Mead in log10(value)
    std::vector<std::vector<double>> simplex (n + 1, std::vector<double> (n));
    for (size_t i = 0; i < n; ++i) simplex[0][i] = std::log10 (start[i]);
    for (size_t k = 1; k <= n; ++k)
    {
        simplex[k] = simplex[0];
        const double span = std::log10 (vars[k - 1].hi) - std::log10 (vars[k - 1].lo);
        simplex[k][k - 1] += (simplex[0][k - 1] + 0.35 < std::log10 (vars[k - 1].hi) ? 0.35 : -0.35) * std::min (1.0, span / 0.7);
    }
    std::vector<double> fv (n + 1);
    for (size_t k = 0; k <= n; ++k) fv[k] = f (simplex[k]);
    while (evals < maxEvals && ! cancelled)
    {
        std::vector<size_t> order (n + 1);
        for (size_t k = 0; k <= n; ++k) order[k] = k;
        std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return fv[a] < fv[b]; });
        const size_t best = order[0], worst = order[n], second = order[n - 1 < n ? n - 1 : 0];
        if (fv[best] < 1e-4 || std::fabs (fv[worst] - fv[best]) < 1e-7 * (1.0 + fv[best])) break;
        std::vector<double> centroid (n, 0.0);
        for (size_t k = 0; k <= n; ++k) if (k != worst) for (size_t i = 0; i < n; ++i) centroid[i] += simplex[k][i] / n;
        auto along = [&] (double a) { std::vector<double> p (n); for (size_t i = 0; i < n; ++i) p[i] = centroid[i] + a * (simplex[worst][i] - centroid[i]); return p; };
        const auto xr = along (-1.0);
        const double fr = f (xr);
        if (fr < fv[best])
        {
            const auto xe = along (-2.0);
            const double fe = f (xe);
            if (fe < fr) { simplex[worst] = xe; fv[worst] = fe; } else { simplex[worst] = xr; fv[worst] = fr; }
        }
        else if (fr < fv[second]) { simplex[worst] = xr; fv[worst] = fr; }
        else
        {
            const auto xc = along (fr < fv[worst] ? -0.5 : 0.5);
            const double fc = f (xc);
            if (fc < std::min (fr, fv[worst])) { simplex[worst] = xc; fv[worst] = fc; }
            else
                for (size_t k = 0; k <= n; ++k)
                    if (k != best)
                    {
                        for (size_t i = 0; i < n; ++i) simplex[k][i] = simplex[best][i] + 0.5 * (simplex[k][i] - simplex[best][i]);
                        fv[k] = f (simplex[k]);
                    }
        }
    }
    size_t bi = 0;
    for (size_t k = 1; k <= n; ++k) if (fv[k] < fv[bi]) bi = k;
    res.continuous.resize (n);
    for (size_t i = 0; i < n; ++i) res.continuous[i] = std::pow (10.0, std::clamp (simplex[bi][i], std::log10 (vars[i].lo), std::log10 (vars[i].hi)));

    // E-series snapping with a local search over the neighbouring values
    res.snapped = res.continuous;
    for (auto& v : res.snapped) v = snapToSeries (v, eSeries);
    auto snappedCost = [&] (const std::vector<double>& vals) { bool ok = false; const auto a = evaluateTargets (build (vals), targets, ok); ++evals; return costOf (a, ok); };
    double bestCost = snappedCost (res.snapped);
    if (eSeries > 0)
        for (int round = 0; round < 3 && ! cancelled; ++round)
        {
            bool improved = false;
            for (size_t i = 0; i < n; ++i)
                for (int dir : { -1, 1 })
                {
                    auto cand = res.snapped;
                    cand[i] = std::clamp (neighbourInSeries (cand[i], eSeries, dir), vars[i].lo, vars[i].hi);
                    const double c = snappedCost (cand);
                    if (c < bestCost - 1e-9) { bestCost = c; res.snapped = cand; improved = true; }
                }
            if (progress && ! progress (0.85f + 0.05f * (round + 1))) cancelled = true;
            if (! improved) break;
        }
    res.netlist = build (res.snapped);
    bool ok = false;
    res.achieved = evaluateTargets (res.netlist, targets, ok);
    res.cost = costOf (res.achieved, ok);
    res.evaluations = evals;
    res.ok = ok;
    res.message = cancelled ? "przerwano" : (ok ? "gotowe" : "symulacja nie powiodła się");
    if (progress) progress (1.0f);
    return res;
}

//==============================================================================
CurveFamily diodeCurves (double is, double n, double rs)
{
    CurveFamily cf;
    cf.title = "Charakterystyka I-U diody";
    cf.xLabel = "U [V]"; cf.yLabel = "I [A]"; cf.logY = true;
    cf.names.push_back ("I(U)");
    cf.x.emplace_back(); cf.y.emplace_back();
    const double vt = 0.025852;
    // current-driven sweep so the series resistance is exact
    for (int k = 0; k <= 120; ++k)
    {
        const double i = std::pow (10.0, -9.0 + 8.5 * k / 120.0);
        const double v = n * vt * std::log (i / std::max (1e-30, is) + 1.0) + i * rs;
        if (v > 2.5) break;
        cf.x[0].push_back (v);
        cf.y[0].push_back (i);
    }
    return cf;
}

CurveFamily bjtCurves (const models::BjtParams& p)
{
    CurveFamily cf;
    cf.title = "Charakterystyki wyjściowe Ic(Uce) dla kolejnych prądów bazy";
    cf.xLabel = "Uce [V]"; cf.yLabel = "Ic [mA]";
    const double kelvin = 300.15;
    const double bf = std::max (1.0, p.bf);
    const double icMax = 0.02;                       // 20 mA full scale
    for (int s = 1; s <= 5; ++s)
    {
        const double ib = icMax / bf * s / 5.0;
        char nm[48];
        std::snprintf (nm, sizeof (nm), "Ib = %.3g uA", ib * 1e6);
        cf.names.push_back (nm);
        cf.x.emplace_back(); cf.y.emplace_back();
        double vbe = 0.65;
        for (int k = 0; k <= 80; ++k)
        {
            const double vce = 0.02 + 14.98 * k / 80.0;
            for (int it = 0; it < 60; ++it)
            {
                const auto ev = models::evalBjt (p, vbe, vbe - vce, kelvin);
                const double g = ev.dIbdVbe + ev.dIbdVbc;
                const double step = (ev.ib - ib) / std::max (1e-15, g);
                vbe -= std::clamp (step, -0.05, 0.05);
                if (std::fabs (step) < 1e-9) break;
            }
            const auto ev = models::evalBjt (p, vbe, vbe - vce, kelvin);
            cf.x.back().push_back (vce);
            cf.y.back().push_back (ev.ic * 1e3);
        }
    }
    return cf;
}

CurveFamily jfetCurves (const models::JfetParams& p)
{
    CurveFamily cf;
    cf.title = "Charakterystyki wyjściowe Id(Uds) dla kolejnych napięć bramki";
    cf.xLabel = "Uds [V]"; cf.yLabel = "Id [mA]";
    for (int s = 0; s < 5; ++s)
    {
        const double vgs = p.vto * s / 5.0;
        char nm[48];
        std::snprintf (nm, sizeof (nm), "Ugs = %.2f V", vgs);
        cf.names.push_back (nm);
        cf.x.emplace_back(); cf.y.emplace_back();
        for (int k = 0; k <= 80; ++k)
        {
            const double vds = 10.0 * k / 80.0;
            cf.x.back().push_back (vds);
            cf.y.back().push_back (models::evalJfet (p, vgs, vds).id * 1e3);
        }
    }
    return cf;
}

CurveFamily mosfetCurves (double vto, double kp, double lambda)
{
    models::JfetParams p;
    p.vto = vto; p.beta = 0.5 * kp * 100.0; p.lambda = lambda;
    CurveFamily cf;
    cf.title = "Charakterystyki wyjściowe Id(Uds) MOSFET (W/L = 100)";
    cf.xLabel = "Uds [V]"; cf.yLabel = "Id [mA]";
    for (int s = 1; s <= 5; ++s)
    {
        const double vgs = vto + 0.25 * s;
        char nm[48];
        std::snprintf (nm, sizeof (nm), "Ugs = %.2f V", vgs);
        cf.names.push_back (nm);
        cf.x.emplace_back(); cf.y.emplace_back();
        for (int k = 0; k <= 80; ++k)
        {
            const double vds = 10.0 * k / 80.0;
            cf.x.back().push_back (vds);
            cf.y.back().push_back (models::evalJfet (p, vgs, vds).id * 1e3);
        }
    }
    return cf;
}

CurveFamily triodeCurves (const models::TriodeParams& p)
{
    CurveFamily cf;
    cf.title = "Charakterystyki anodowe Ia(Ua) dla kolejnych napięć siatki";
    cf.xLabel = "Ua [V]"; cf.yLabel = "Ia [mA]";
    const double step = std::max (0.25, std::round (200.0 / std::max (1.0, p.mu) * 2.0) / 4.0);
    for (int s = 0; s < 6; ++s)
    {
        const double vg = -step * s;
        char nm[48];
        std::snprintf (nm, sizeof (nm), "Ug = %.2f V", vg);
        cf.names.push_back (nm);
        cf.x.emplace_back(); cf.y.emplace_back();
        for (int k = 0; k <= 80; ++k)
        {
            const double va = 400.0 * k / 80.0;
            cf.x.back().push_back (va);
            cf.y.back().push_back (models::evalTriode (p, va, vg).ip * 1e3);
        }
    }
    return cf;
}

std::map<std::string, double> modelParameters (const std::string& partName, std::string& kindOut)
{
    std::map<std::string, double> out;
    kindOut.clear();
    const std::string u = upper (partName);
    std::string text = SpiceParser::userLibrary();
    std::string spice;
    std::string type;
    // user library first
    for (const auto& l : logicalLines (text))
    {
        auto t = splitWs (l);
        if (t.size() >= 2 && (lower (t[0]) == ".model" || lower (t[0]) == ".subckt") && upper (t[1]) == u) { spice = text; break; }
    }
    if (spice.empty())
        if (auto* e = findLibraryEntry (u)) { spice = e->spice; kindOut = e->kind; }
    if (spice.empty()) return out;
    bool inBlock = false;
    for (const auto& l : logicalLines (spice))
    {
        std::string s = l;
        for (auto& c : s) if (c == '(' || c == ')') c = ' ';
        const auto t = splitWs (s);
        if (t.empty()) continue;
        const std::string h = lower (t[0]);
        if ((h == ".model" || h == ".subckt") && t.size() >= 2) inBlock = upper (t[1]) == u;
        if (! inBlock) continue;
        if (h == ".model" && t.size() >= 3 && kindOut.empty())
        {
            const std::string ty = upper (t[2]);
            kindOut = ty == "D" ? "D" : ty;
        }
        if (h == ".subckt" && kindOut.empty())
        {
            size_t pins = 0;
            for (size_t i = 2; i < t.size(); ++i) if (t[i].find ('=') == std::string::npos && lower (t[i]) != "params:") ++pins;
            kindOut = pins >= 5 ? "OPAMP" : "TRIODE";
        }
        for (const auto& w : t)
        {
            const auto eq = w.find ('=');
            if (eq == std::string::npos || eq == 0) continue;
            double v = 0.0;
            if (SpiceParser::parseValue (w.substr (eq + 1), v)) out[upper (w.substr (0, eq))] = v;
        }
        if (h == ".ends") inBlock = false;
    }
    return out;
}

std::string modelCard (const std::string& kind, const std::string& name, const std::map<std::string, double>& params)
{
    std::ostringstream o;
    auto num = [] (double v) { char b[48]; std::snprintf (b, sizeof (b), "%.5g", v); return std::string (b); };
    const std::string k = upper (kind);
    if (k == "TRIODE")
    {
        o << ".subckt " << name << " P G K\nX1 P G K TRIODE";
        for (const auto& [key, v] : params) o << " " << key << "=" << num (v);
        o << "\n.ends";
    }
    else if (k == "OPAMP")
    {
        o << ".subckt " << name << " INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP";
        for (const auto& [key, v] : params) o << " " << key << "=" << num (v);
        o << "\n.ends";
    }
    else
    {
        o << ".model " << name << " " << k;
        for (const auto& [key, v] : params) o << " " << key << "=" << num (v);
    }
    return o.str();
}

} // namespace mateo::circuit::tools
