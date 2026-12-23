// Mateo Engineering Studio Pro - SPICE netlist import
#include "SpiceParser.h"
#include "Devices.h"
#include "ModelLibrary.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <set>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>

namespace mateo::circuit
{

namespace
{
    std::string lower (std::string s)
    {
        std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
        return s;
    }

    std::string upper (std::string s)
    {
        std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return static_cast<char> (std::toupper (c)); });
        return s;
    }

    void replaceAll (std::string& s, const std::string& from, const std::string& to)
    {
        size_t pos = 0;
        while ((pos = s.find (from, pos)) != std::string::npos)
        {
            s.replace (pos, from.size(), to);
            pos += to.size();
        }
    }

    std::vector<std::string> tokenize (std::string line)
    {
        replaceAll (line, "(", " ( ");
        replaceAll (line, ")", " ) ");
        replaceAll (line, ",", " ");
        replaceAll (line, "\t", " ");
        for (int i = 0; i < 4; ++i)
        {
            replaceAll (line, " =", "=");
            replaceAll (line, "= ", "=");
        }
        std::vector<std::string> out;
        std::istringstream is (line);
        std::string t;
        while (is >> t)
            out.push_back (t);
        return out;
    }

    struct Model
    {
        std::string type;
        std::map<std::string, double> params;
    };

    using Params = std::map<std::string, std::string>;

    // splits tokens into positional tokens and KEY=VALUE pairs
    void splitParams (const std::vector<std::string>& toks, size_t start, std::vector<std::string>& positional, Params& kv)
    {
        for (size_t i = start; i < toks.size(); ++i)
        {
            const auto& t = toks[i];
            const auto eq = t.find ('=');
            if (eq != std::string::npos && eq > 0)
                kv[upper (t.substr (0, eq))] = t.substr (eq + 1);
            else
                positional.push_back (t);
        }
    }

    bool isTubeName (const std::string& u)
    {
        return u == "12AX7" || u == "ECC83" || u == "12AU7" || u == "ECC82" || u == "12AT7" || u == "ECC81" || u == "TRIODE";
    }

    bool isPentodeName (const std::string& u)
    {
        return u == "EF86" || u == "6267" || u == "PENTODE";
    }

    bool isOpAmpName (const std::string& u)
    {
        return u.rfind ("OPAMP", 0) == 0;
    }

    // ---------------------------------------------------------------- Etap 5: preprocessor
    // .param, {expressions}, .subckt/.ends with parameters, nested instances and the automatic
    // library of manufacturer models (built-in + user library from the Component Designer).

    std::mutex& userLibMutex() { static std::mutex m; return m; }
    std::string& userLibText() { static std::string s; return s; }

    struct ExprParser
    {
        std::string s;
        const std::map<std::string, double>& vars;
        size_t p = 0;
        bool ok = true;
        std::string error;

        void skip() { while (p < s.size() && std::isspace (static_cast<unsigned char> (s[p]))) ++p; }
        double expr()
        {
            double v = term();
            for (;;)
            {
                skip();
                if (p < s.size() && (s[p] == '+' || s[p] == '-')) { const char op = s[p++]; const double r = term(); v = op == '+' ? v + r : v - r; }
                else return v;
            }
        }
        double term()
        {
            double v = factor();
            for (;;)
            {
                skip();
                if (p < s.size() && (s[p] == '*' || s[p] == '/'))
                {
                    const char op = s[p++];
                    const double r = factor();
                    if (op == '*') v *= r;
                    else { if (r == 0.0) { ok = false; error = "dzielenie przez zero"; return 0.0; } v /= r; }
                }
                else return v;
            }
        }
        double factor()
        {
            skip();
            if (p >= s.size()) { ok = false; error = "niepełne wyrażenie"; return 0.0; }
            const char c = s[p];
            if (c == '-') { ++p; return -factor(); }
            if (c == '+') { ++p; return factor(); }
            if (c == '(')
            {
                ++p;
                const double v = expr();
                skip();
                if (p < s.size() && s[p] == ')') ++p; else { ok = false; error = "brak nawiasu ')'"; }
                return v;
            }
            if (std::isdigit (static_cast<unsigned char> (c)) || c == '.')
            {
                const size_t b = p;
                while (p < s.size() && (std::isalnum (static_cast<unsigned char> (s[p])) || s[p] == '.'
                                        || ((s[p] == '-' || s[p] == '+') && p > b && (s[p - 1] == 'e' || s[p - 1] == 'E')
                                            && std::isdigit (static_cast<unsigned char> (s[p - 2])))))
                    ++p;
                double v = 0.0;
                if (! SpiceParser::parseValue (s.substr (b, p - b), v)) { ok = false; error = "zła liczba '" + s.substr (b, p - b) + "'"; }
                return v;
            }
            if (std::isalpha (static_cast<unsigned char> (c)) || c == '_')
            {
                const size_t b = p;
                while (p < s.size() && (std::isalnum (static_cast<unsigned char> (s[p])) || s[p] == '_')) ++p;
                const std::string id = lower (s.substr (b, p - b));
                skip();
                if (p < s.size() && s[p] == '(')
                {
                    ++p;
                    const double a = expr();
                    skip();
                    if (p < s.size() && s[p] == ')') ++p;
                    if (id == "sqrt") return std::sqrt (std::max (0.0, a));
                    if (id == "log10") return std::log10 (std::max (1e-300, a));
                    if (id == "exp") return std::exp (std::min (700.0, a));
                    if (id == "abs") return std::fabs (a);
                    ok = false; error = "nieznana funkcja '" + id + "'";
                    return 0.0;
                }
                auto it = vars.find (id);
                if (it == vars.end()) { ok = false; error = "nieznany parametr '" + id + "'"; return 0.0; }
                return it->second;
            }
            ok = false; error = std::string ("nieoczekiwany znak '") + c + "'";
            return 0.0;
        }
    };

    std::string fmtNumber (double v)
    {
        char buf[64];
        std::snprintf (buf, sizeof (buf), "%.12g", v);
        return buf;
    }

    std::string substituteBraces (const std::string& line, const std::map<std::string, double>& vars, ParseResult& res)
    {
        if (line.find ('{') == std::string::npos) return line;
        std::string out;
        size_t i = 0;
        while (i < line.size())
        {
            const auto a = line.find ('{', i);
            if (a == std::string::npos) { out += line.substr (i); break; }
            const auto b = line.find ('}', a);
            if (b == std::string::npos) { res.errors.push_back ("brak '}' w: " + line); out += line.substr (i); break; }
            out += line.substr (i, a - i);
            ExprParser ep { line.substr (a + 1, b - a - 1), vars, 0, true, {} };
            const double v = ep.expr();
            if (! ep.ok) res.errors.push_back ("wyrażenie {" + line.substr (a + 1, b - a - 1) + "}: " + ep.error);
            out += fmtNumber (v);
            i = b + 1;
        }
        return out;
    }

    double evalParamValue (const std::string& text, const std::map<std::string, double>& vars, ParseResult& res)
    {
        std::string t = text;
        if (! t.empty() && t.front() == '{' && t.back() == '}') t = t.substr (1, t.size() - 2);
        ExprParser ep { t, vars, 0, true, {} };
        const double v = ep.expr();
        if (! ep.ok) res.errors.push_back ("parametr '" + text + "': " + ep.error);
        return v;
    }

    struct Subckt
    {
        std::string name;
        std::vector<std::string> pins;     // lower case
        std::vector<std::pair<std::string, std::string>> defaults;
        std::vector<std::string> body;
    };

    std::string joinTokens (const std::vector<std::string>& toks)
    {
        std::string s;
        for (const auto& t : toks) { if (! s.empty()) s += ' '; s += t; }
        return s;
    }

    // number of node tokens among the positional tokens of an element line
    size_t nodeCount (char kind, size_t positional)
    {
        switch (kind)
        {
            case 'r': case 'c': case 'l': case 'v': case 'i': case 'd': return 2;
            case 'q': case 'm': return positional >= 5 ? 4 : 3;
            case 'j': return 3;
            case 'x': return positional > 0 ? positional - 1 : 0;
            case 'k': return 0;
            default: return 2;
        }
    }

    // indices (into toks) of the positional tokens
    std::vector<size_t> positionalIndices (const std::vector<std::string>& toks)
    {
        std::vector<size_t> idx;
        for (size_t i = 1; i < toks.size(); ++i)
        {
            const auto eq = toks[i].find ('=');
            if (eq == std::string::npos || eq == 0) idx.push_back (i);
        }
        return idx;
    }

    // splits a library text into blocks: .model lines and .subckt ... .ends blocks, keyed by upper-case name
    void indexLibrary (const std::string& text, std::map<std::string, std::vector<std::string>>& out)
    {
        std::istringstream is (text);
        std::string raw;
        std::vector<std::string> block;
        std::string blockName;
        while (std::getline (is, raw))
        {
            if (! raw.empty() && raw.back() == '\r') raw.pop_back();
            const auto toks = tokenize (raw);
            if (toks.empty() || toks[0][0] == '*') continue;
            const std::string head = lower (toks[0]);
            if (! blockName.empty())
            {
                block.push_back (raw);
                if (head == ".ends") { out[blockName] = block; block.clear(); blockName.clear(); }
                continue;
            }
            if (head == ".model" && toks.size() >= 3) out[upper (toks[1])] = { raw };
            else if (head == ".subckt" && toks.size() >= 2) { blockName = upper (toks[1]); block = { raw }; }
        }
    }

    void preprocess (std::vector<std::string>& lines, ParseResult& res)
    {
        // 1. global .param
        std::map<std::string, double> globals;
        std::vector<std::string> rest;
        for (const auto& l : lines)
        {
            const auto toks = tokenize (l);
            if (! toks.empty() && lower (toks[0]) == ".param")
            {
                for (size_t i = 1; i < toks.size(); ++i)
                {
                    const auto eq = toks[i].find ('=');
                    if (eq == std::string::npos || eq == 0) continue;
                    globals[lower (toks[i].substr (0, eq))] = evalParamValue (toks[i].substr (eq + 1), globals, res);
                }
                continue;
            }
            rest.push_back (l);
        }

        // 2. collect .subckt blocks (nested .model lines become global)
        std::map<std::string, Subckt> subs;
        std::vector<std::string> top, globalModels;
        auto addSubckt = [&] (const std::vector<std::string>& block)
        {
            const auto toks = tokenize (block.front());
            Subckt sc;
            sc.name = upper (toks[1]);
            for (size_t i = 2; i < toks.size(); ++i)
            {
                const std::string t = toks[i];
                if (lower (t) == "params:") continue;
                const auto eq = t.find ('=');
                if (eq != std::string::npos && eq > 0) sc.defaults.emplace_back (lower (t.substr (0, eq)), t.substr (eq + 1));
                else sc.pins.push_back (lower (t));
            }
            for (size_t i = 1; i + 1 < block.size(); ++i)
            {
                const auto bt = tokenize (block[i]);
                if (! bt.empty() && lower (bt[0]) == ".model") globalModels.push_back (block[i]);
                else sc.body.push_back (block[i]);
            }
            subs[sc.name] = sc;
        };
        {
            std::vector<std::string> block;
            int depth = 0;
            for (const auto& l : rest)
            {
                const auto toks = tokenize (l);
                const std::string head = toks.empty() ? std::string() : lower (toks[0]);
                if (head == ".subckt")
                {
                    if (depth > 0) { res.errors.push_back ("zagnieżdżona definicja .subckt nie jest obsługiwana: " + l); continue; }
                    if (toks.size() < 2) { res.errors.push_back ("błędna linia .subckt: " + l); continue; }
                    depth = 1; block = { l };
                    continue;
                }
                if (depth > 0)
                {
                    block.push_back (l);
                    if (head == ".ends") { addSubckt (block); depth = 0; block.clear(); }
                    continue;
                }
                if (head == ".lib" || head == ".include" || head == ".inc")
                {
                    res.warnings.push_back ("pominięto " + head + " - modele z biblioteki producentów są dołączane automatycznie");
                    continue;
                }
                top.push_back (substituteBraces (l, globals, res));
            }
            if (depth > 0) res.errors.push_back ("brak .ends dla podobwodu: " + block.front());
        }

        // 3. automatic library: built-in manufacturer models and the user library
        std::set<std::string> localModels;
        for (const auto& l : top)
        {
            const auto toks = tokenize (l);
            if (toks.size() >= 2 && lower (toks[0]) == ".model") localModels.insert (upper (toks[1]));
        }
        for (const auto& l : globalModels)
        {
            const auto toks = tokenize (l);
            if (toks.size() >= 2) localModels.insert (upper (toks[1]));
        }
        std::map<std::string, std::vector<std::string>> userLib;
        {
            std::lock_guard<std::mutex> lk (userLibMutex());
            indexLibrary (userLibText(), userLib);
        }
        std::set<std::string> added;
        auto references = [] (const std::string& l, std::vector<std::string>& names)
        {
            const auto toks = tokenize (l);
            if (toks.empty() || toks[0][0] == '.' || toks[0][0] == '*') return;
            const char kind = static_cast<char> (std::tolower (static_cast<unsigned char> (toks[0][0])));
            std::vector<std::string> pos;
            Params kv;
            splitParams (toks, 1, pos, kv);
            if (pos.empty()) return;
            if (kind == 'd' && pos.size() >= 3) names.push_back (upper (pos[2]));
            if ((kind == 'q' || kind == 'm') && pos.size() >= 4) { names.push_back (upper (pos.back())); names.push_back (upper (pos[3])); }
            if (kind == 'j' && pos.size() >= 4) names.push_back (upper (pos[3]));
            if (kind == 'x') names.push_back (upper (pos.back()));
        };
        for (int pass = 0; pass < 6; ++pass)
        {
            std::vector<std::string> names;
            for (const auto& l : top) references (l, names);
            for (const auto& [n, sc] : subs) for (const auto& l : sc.body) references (l, names);
            bool any = false;
            for (const auto& n : names)
            {
                if (localModels.count (n) || subs.count (n) || added.count (n)) continue;
                std::vector<std::string> block;
                if (auto it = userLib.find (n); it != userLib.end()) block = it->second;
                else if (auto* e = findLibraryEntry (n))
                {
                    std::istringstream is (e->spice);
                    std::string bl;
                    while (std::getline (is, bl)) block.push_back (bl);
                }
                if (block.empty()) continue;
                added.insert (n);
                any = true;
                if (lower (tokenize (block.front())[0]) == ".subckt") addSubckt (block);
                else { globalModels.push_back (block.front()); localModels.insert (n); }
            }
            if (! any) break;
        }

        // 4. expand subcircuit instances
        std::vector<std::string> out = globalModels;
        std::function<void (const std::string&, const std::string&, const std::map<std::string, std::string>&, const std::map<std::string, double>&, int)> emit;
        emit = [&] (const std::string& line, const std::string& prefix, const std::map<std::string, std::string>& nodeMap,
                    const std::map<std::string, double>& vars, int depth)
        {
            auto toks = tokenize (prefix.empty() ? line : substituteBraces (line, vars, res));
            if (toks.empty()) return;
            if (toks[0][0] == '.') { if (prefix.empty()) out.push_back (line); return; }
            const char kind = static_cast<char> (std::tolower (static_cast<unsigned char> (toks[0][0])));
            const auto pidx = positionalIndices (toks);
            const size_t nn = std::min (nodeCount (kind, pidx.size()), pidx.size());
            if (! prefix.empty())
            {
                auto mapNode = [&] (const std::string& n)
                {
                    const std::string ln = lower (n);
                    if (ln == "0" || ln == "gnd") return std::string ("0");
                    if (auto it = nodeMap.find (ln); it != nodeMap.end()) return it->second;
                    return prefix + "." + n;
                };
                toks[0] = toks[0] + "_" + prefix;
                for (size_t k = 0; k < nn; ++k) toks[pidx[k]] = mapNode (toks[pidx[k]]);
                if (kind == 'k')
                    for (size_t k = 0; k < std::min<size_t> (2, pidx.size()); ++k) toks[pidx[k]] = toks[pidx[k]] + "_" + prefix;
            }
            if (kind == 'x' && ! pidx.empty())
            {
                auto it = subs.find (upper (toks[pidx.back()]));
                if (it != subs.end())
                {
                    const Subckt& sc = it->second;
                    if (depth > 8) { res.errors.push_back ("zbyt głębokie zagnieżdżenie podobwodów: " + line); return; }
                    if (nn != sc.pins.size())
                    {
                        res.errors.push_back ("podobwód " + sc.name + " wymaga " + std::to_string (sc.pins.size()) + " węzłów: " + line);
                        return;
                    }
                    std::map<std::string, std::string> pins;
                    for (size_t k = 0; k < nn; ++k) pins[sc.pins[k]] = toks[pidx[k]];
                    std::map<std::string, double> local = globals;
                    for (const auto& [k, v] : sc.defaults) local[k] = evalParamValue (v, local, res);
                    for (size_t i = 1; i < toks.size(); ++i)
                    {
                        const auto eq = toks[i].find ('=');
                        if (eq != std::string::npos && eq > 0) local[lower (toks[i].substr (0, eq))] = evalParamValue (toks[i].substr (eq + 1), vars, res);
                    }
                    for (const auto& bl : sc.body) emit (bl, toks[0], pins, local, depth + 1);
                    return;
                }
            }
            out.push_back (prefix.empty() ? line : joinTokens (toks));
        };
        for (const auto& l : top) emit (l, std::string(), {}, globals, 0);
        lines = out;
    }
}

void SpiceParser::setUserLibrary (const std::string& text)
{
    std::lock_guard<std::mutex> lk (userLibMutex());
    userLibText() = text;
}

std::string SpiceParser::userLibrary()
{
    std::lock_guard<std::mutex> lk (userLibMutex());
    return userLibText();
}

namespace
{
}

bool SpiceParser::parseValue (const std::string& tokenIn, double& value)
{
    std::string token = lower (tokenIn);
    replaceAll (token, "\xC2\xB5", "u"); // micro sign
    if (token.empty())
        return false;
    const char* start = token.c_str();
    char* end = nullptr;
    const double v = std::strtod (start, &end);
    if (end == start)
        return false;
    std::string suffix (end);
    double scale = 1.0;
    if (suffix.rfind ("meg", 0) == 0) scale = 1e6;
    else if (suffix.rfind ("mil", 0) == 0) scale = 25.4e-6;
    else if (! suffix.empty())
    {
        switch (suffix[0])
        {
            case 'f': scale = 1e-15; break;
            case 'p': scale = 1e-12; break;
            case 'n': scale = 1e-9; break;
            case 'u': scale = 1e-6; break;
            case 'm': scale = 1e-3; break;
            case 'k': scale = 1e3; break;
            case 'g': scale = 1e9; break;
            case 't': scale = 1e12; break;
            default: break; // unit letters like V, A, F, H, ohm
        }
    }
    value = v * scale;
    return true;
}

ParseResult SpiceParser::parse (const std::string& text, Circuit& out)
{
    ParseResult res;

    // 1. logical lines (continuations, comments)
    std::vector<std::string> lines;
    {
        std::istringstream is (text);
        std::string raw;
        bool first = true;
        while (std::getline (is, raw))
        {
            if (! raw.empty() && raw.back() == '\r') raw.pop_back();
            std::string l = raw;
            const auto semi = l.find (';');
            if (semi != std::string::npos) l = l.substr (0, semi);
            const auto dollar = l.find (" $");
            if (dollar != std::string::npos) l = l.substr (0, dollar);

            size_t p = 0;
            while (p < l.size() && std::isspace (static_cast<unsigned char> (l[p]))) ++p;
            l = l.substr (p);
            if (l.empty()) continue;

            if (l[0] == '*')
            {
                if (first) out.title = l.substr (1);
                first = false;
                continue;
            }
            first = false;
            if (l[0] == '+' && ! lines.empty())
            {
                lines.back() += " " + l.substr (1);
                continue;
            }
            lines.push_back (l);
        }
    }

    preprocess (lines, res);

    // 2. models
    std::map<std::string, Model> models;
    for (const auto& l : lines)
    {
        const auto toks = tokenize (l);
        if (toks.empty() || lower (toks[0]) != ".model") continue;
        if (toks.size() < 3) { res.errors.push_back ("błędna linia .model: " + l); continue; }
        Model m;
        m.type = upper (toks[2]);
        for (size_t i = 3; i < toks.size(); ++i)
        {
            const auto eq = toks[i].find ('=');
            if (eq == std::string::npos) continue;
            double v = 0.0;
            if (parseValue (toks[i].substr (eq + 1), v))
                m.params[upper (toks[i].substr (0, eq))] = v;
        }
        models[lower (toks[1])] = m;
    }

    auto num = [&res] (const std::string& t, double& v, const std::string& ctx) -> bool
    {
        if (parseValue (t, v)) return true;
        res.errors.push_back ("nie można odczytać wartości '" + t + "' w: " + ctx);
        return false;
    };
    auto pget = [] (const Model& m, const char* key, double def)
    {
        auto it = m.params.find (key);
        return it == m.params.end() ? def : it->second;
    };
    auto percent = [] (const std::string& t) -> double
    {
        double v = 0.0;
        std::string s = t;
        const bool pct = ! s.empty() && s.back() == '%';
        if (pct) s.pop_back();
        SpiceParser::parseValue (s, v);
        return pct || v >= 1.0 ? v / 100.0 : v;
    };

    // 3. elements and commands
    for (const auto& l : lines)
    {
        const auto toks = tokenize (l);
        if (toks.empty()) continue;
        const std::string head = lower (toks[0]);
        const char kind = head[0];

        if (kind == '.')
        {
            if (head == ".model") continue;
            if (head == ".end") break;
            if (head == ".op") { AnalysisCommand c; c.type = AnalysisCommand::Type::Op; out.commands.push_back (c); continue; }
            if (head == ".tran")
            {
                AnalysisCommand c; c.type = AnalysisCommand::Type::Tran;
                if (toks.size() < 3 || ! num (toks[1], c.tstep, l) || ! num (toks[2], c.tstop, l)) { res.errors.push_back (".tran wymaga: tstep tstop"); continue; }
                if (toks.size() > 3) num (toks[3], c.tstart, l);
                if (toks.size() > 4) num (toks[4], c.tmax, l);
                out.commands.push_back (c);
                continue;
            }
            if (head == ".ac")
            {
                AnalysisCommand c; c.type = AnalysisCommand::Type::Ac;
                if (toks.size() < 5) { res.errors.push_back (".ac wymaga: dec N fstart fstop"); continue; }
                double n = 20.0;
                num (toks[2], n, l);
                c.pointsPerDecade = std::max (1, static_cast<int> (n));
                num (toks[3], c.fstart, l);
                num (toks[4], c.fstop, l);
                if (lower (toks[1]) != "dec") res.warnings.push_back (".ac: obsługiwane jest tylko przemiatanie 'dec', użyto dec");
                out.commands.push_back (c);
                continue;
            }
            if (head == ".temp" && toks.size() > 1) { num (toks[1], out.temperatureC, l); continue; }
            if (head == ".probe" || head == ".print" || head == ".plot")
            {
                for (size_t i = 1; i < toks.size(); ++i)
                {
                    const std::string t = lower (toks[i]);
                    if (t == "tran" || t == "ac" || t == "dc") continue;
                    if ((t == "v" || t == "i") && i + 2 < toks.size() && toks[i + 1] == "(")
                    {
                        std::string probe = t + "(";
                        size_t j = i + 2;
                        bool firstArg = true;
                        while (j < toks.size() && toks[j] != ")")
                        {
                            probe += (firstArg ? "" : ",") + toks[j];
                            firstArg = false;
                            ++j;
                        }
                        probe += ")";
                        res.probes.push_back (probe);
                        i = j;
                    }
                }
                continue;
            }
            res.warnings.push_back ("pominięto linię sterującą: " + l);
            continue;
        }

        std::vector<std::string> pos;
        Params kv;
        splitParams (toks, 1, pos, kv);
        const std::string name = toks[0];

        auto need = [&] (size_t n) -> bool
        {
            if (pos.size() >= n) return true;
            res.errors.push_back ("za mało pól: " + l);
            return false;
        };

        switch (kind)
        {
            case 'r':
            {
                if (! need (3)) break;
                double v = 0.0;
                if (! num (pos[2], v, l)) break;
                auto r = std::make_unique<Resistor> (name, NodeRef (pos[0]), NodeRef (pos[1]), v);
                if (kv.count ("TC1")) num (kv["TC1"], r->tc1, l);
                if (kv.count ("TOL")) r->tolerance = percent (kv["TOL"]);
                out.add (std::move (r));
                break;
            }
            case 'c':
            {
                if (! need (3)) break;
                double v = 0.0;
                if (! num (pos[2], v, l)) break;
                auto c = std::make_unique<Capacitor> (name, NodeRef (pos[0]), NodeRef (pos[1]), v);
                if (kv.count ("ESR"))   num (kv["ESR"], c->esr, l);
                if (kv.count ("RLEAK")) num (kv["RLEAK"], c->rleak, l);
                if (kv.count ("DA"))    num (kv["DA"], c->da, l);
                if (kv.count ("TOL"))   c->tolerance = percent (kv["TOL"]);
                if (kv.count ("IC"))  { num (kv["IC"], c->ic, l); c->hasIC = true; }
                out.add (std::move (c));
                break;
            }
            case 'l':
            {
                if (! need (3)) break;
                double v = 0.0;
                if (! num (pos[2], v, l)) break;
                auto ind = std::make_unique<Inductor> (name, NodeRef (pos[0]), NodeRef (pos[1]), v);
                if (kv.count ("R")) num (kv["R"], ind->rser, l);
                out.add (std::move (ind));
                break;
            }
            case 'k':
            {
                if (! need (3)) break;
                double k = 0.0;
                if (! num (pos[2], k, l)) break;
                out.add (std::make_unique<Coupling> (name, pos[0], pos[1], std::clamp (k, -1.0, 1.0)));
                break;
            }
            case 'v':
            case 'i':
            {
                if (! need (2)) break;
                Waveform w;
                double acMag = 0.0, acPh = 0.0;
                for (size_t i = 2; i < pos.size(); ++i)
                {
                    const std::string t = lower (pos[i]);
                    if (t == "dc" && i + 1 < pos.size()) { num (pos[++i], w.dc, l); w.hasDC = true; }
                    else if (t == "ac")
                    {
                        acMag = 1.0;
                        if (i + 1 < pos.size()) { double m = 0.0; if (parseValue (pos[i + 1], m)) { acMag = m; ++i;
                            if (i + 1 < pos.size()) { double ph = 0.0; if (parseValue (pos[i + 1], ph)) { acPh = ph; ++i; } } } }
                    }
                    else if ((t == "sin" || t == "pulse") && i + 1 < pos.size() && pos[i + 1] == "(")
                    {
                        const bool isSin = t == "sin";
                        w.type = isSin ? Waveform::Type::Sin : Waveform::Type::Pulse;
                        size_t j = i + 2;
                        int idx = 0;
                        while (j < pos.size() && pos[j] != ")")
                        {
                            if (idx < 7) num (pos[j], w.p[idx], l);
                            ++idx; ++j;
                        }
                        i = j;
                    }
                    else
                    {
                        double v = 0.0;
                        if (parseValue (pos[i], v)) { w.dc = v; w.hasDC = true; }
                        else res.warnings.push_back ("pominięto element '" + pos[i] + "' w: " + l);
                    }
                }
                if (kind == 'v')
                {
                    auto v = std::make_unique<VoltageSource> (name, NodeRef (pos[0]), NodeRef (pos[1]), w);
                    v->acMag = acMag; v->acPhaseDeg = acPh;
                    out.add (std::move (v));
                }
                else
                {
                    auto c = std::make_unique<CurrentSource> (name, NodeRef (pos[0]), NodeRef (pos[1]), w);
                    c->acMag = acMag; c->acPhaseDeg = acPh;
                    out.add (std::move (c));
                }
                break;
            }
            case 'd':
            {
                if (! need (3)) break;
                auto d = std::make_unique<Diode> (name, NodeRef (pos[0]), NodeRef (pos[1]));
                auto it = models.find (lower (pos[2]));
                if (it != models.end())
                {
                    const Model& m = it->second;
                    d->is = pget (m, "IS", d->is); d->nEm = pget (m, "N", d->nEm);
                    d->rs = pget (m, "RS", d->rs); d->cjo = pget (m, "CJO", d->cjo);
                    d->modelName = pos[2];
                }
                else res.warnings.push_back ("nie znaleziono modelu diody '" + pos[2] + "', użyto parametrów podobnych do 1N4148");
                out.add (std::move (d));
                break;
            }
            case 'q':
            {
                if (! need (4)) break;
                std::string mdl = pos.size() >= 5 ? pos[4] : pos[3];
                if (models.find (lower (mdl)) == models.end() && pos.size() >= 5) mdl = pos[3];
                models::BjtParams p;
                auto it = models.find (lower (mdl));
                if (it != models.end())
                {
                    const Model& m = it->second;
                    p.pnp = m.type == "PNP";
                    p.is = pget (m, "IS", p.is); p.bf = pget (m, "BF", p.bf); p.br = pget (m, "BR", p.br);
                    p.nf = pget (m, "NF", p.nf); p.nr = pget (m, "NR", p.nr); p.vaf = pget (m, "VAF", p.vaf);
                    p.cje = pget (m, "CJE", p.cje); p.cjc = pget (m, "CJC", p.cjc);
                    p.eg = pget (m, "EG", p.eg); p.xti = pget (m, "XTI", p.xti);
                    p.name = mdl;
                }
                else res.warnings.push_back ("nie znaleziono modelu BJT '" + mdl + "', użyto ogólnego NPN");
                auto q = std::make_unique<Bjt> (name, NodeRef (pos[0]), NodeRef (pos[1]), NodeRef (pos[2]), p);
                q->modelName = mdl;
                out.add (std::move (q));
                break;
            }
            case 'j':
            {
                if (! need (4)) break;
                models::JfetParams p;
                auto it = models.find (lower (pos[3]));
                if (it != models.end())
                {
                    const Model& m = it->second;
                    p.pchannel = m.type == "PJF";
                    p.vto = pget (m, "VTO", p.vto); p.beta = pget (m, "BETA", p.beta);
                    p.lambda = pget (m, "LAMBDA", p.lambda); p.is = pget (m, "IS", p.is);
                    p.cgs = pget (m, "CGS", p.cgs); p.cgd = pget (m, "CGD", p.cgd);
                    p.name = pos[3];
                }
                else res.warnings.push_back ("nie znaleziono modelu JFET '" + pos[3] + "', użyto ogólnego NJF");
                auto j = std::make_unique<Jfet> (name, NodeRef (pos[0]), NodeRef (pos[1]), NodeRef (pos[2]), p);
                j->modelName = pos[3];
                out.add (std::move (j));
                break;
            }
            case 'm':
            {
                // M d g s [b] model [W= L=]
                if (! need (4)) break;
                std::string mdl = pos.size() >= 5 ? pos[4] : pos[3];
                if (models.find (lower (mdl)) == models.end() && pos.size() >= 5) mdl = pos[3];
                bool pmos = false;
                double vto = 1.0, kp = 2e-5, lambda = 0.0, w = 1e-4, len = 1e-6, cgs = 0.0, cgd = 0.0;
                auto it = models.find (lower (mdl));
                if (it != models.end())
                {
                    const Model& m = it->second;
                    pmos = m.type == "PMOS";
                    vto = pget (m, "VTO", pmos ? -1.0 : 1.0); kp = pget (m, "KP", kp); lambda = pget (m, "LAMBDA", lambda);
                    cgs = pget (m, "CGSO", 0.0) * w; cgd = pget (m, "CGDO", 0.0) * w;
                }
                else res.warnings.push_back ("nie znaleziono modelu MOSFET '" + mdl + "', użyto ogólnego NMOS");
                if (kv.count ("W")) num (kv["W"], w, l);
                if (kv.count ("L")) num (kv["L"], len, l);
                auto mo = std::make_unique<Mosfet> (name, NodeRef (pos[0]), NodeRef (pos[1]), NodeRef (pos[2]), pmos, vto, kp, lambda, w, std::max (len, 1e-9));
                mo->cgs = cgs; mo->cgd = cgd;
                mo->modelName = mdl;
                out.add (std::move (mo));
                break;
            }
            case 'x':
            {
                if (pos.empty()) { res.errors.push_back ("pusta linia X: " + l); break; }
                const std::string type = upper (pos.back());
                if (isTubeName (type))
                {
                    if (! need (4)) break;
                    models::TriodeParams p = (type == "12AU7" || type == "ECC82") ? models::triode12AU7()
                                           : (type == "12AT7" || type == "ECC81") ? models::triode12AT7() : models::triode12AX7();
                    auto rd = [&] (const char* key, double& dst) { if (kv.count (key)) num (kv[key], dst, l); };
                    rd ("MU", p.mu); rd ("EX", p.ex); rd ("KG1", p.kg1); rd ("KP", p.kp); rd ("KVB", p.kvb);
                    rd ("RGI", p.rgi); rd ("CGK", p.cgk); rd ("CGP", p.cgp); rd ("CPK", p.cpk);
                    auto t = std::make_unique<Triode> (name, NodeRef (pos[0]), NodeRef (pos[1]), NodeRef (pos[2]), p);
                    if (kv.count ("EMISSION")) num (kv["EMISSION"], t->emission, l);
                    out.add (std::move (t));
                }
                else if (isPentodeName (type))
                {
                    // X<name> plate screen grid cathode EF86
                    if (! need (5)) break;
                    auto pt = std::make_unique<Pentode> (name, NodeRef (pos[0]), NodeRef (pos[1]), NodeRef (pos[2]), NodeRef (pos[3]), models::pentodeEF86());
                    if (kv.count ("EMISSION")) num (kv["EMISSION"], pt->emission, l);
                    out.add (std::move (pt));
                }
                else if (isOpAmpName (type))
                {
                    if (! need (6)) break;
                    models::OpAmpParams p = type == "OPAMP_VINTAGE" ? models::opAmpVintage741()
                                          : type == "OPAMP_CONSOLE" ? models::opAmpConsole()
                                          : type == "OPAMP_MODERN" ? models::opAmpModernLowNoise()
                                          : type == "OPAMP_DISCRETE" ? models::opAmpDiscreteClassA() : models::OpAmpParams();
                    auto rd = [&] (const char* key, double& dst) { if (kv.count (key)) num (kv[key], dst, l); };
                    rd ("GBW", p.gbw); rd ("SR", p.slewRate); rd ("AOL", p.aolDb); rd ("ROUT", p.rout); rd ("HEADROOM", p.headroom);
                    out.add (std::make_unique<OpAmp> (name, NodeRef (pos[0]), NodeRef (pos[1]), NodeRef (pos[2]), NodeRef (pos[3]), NodeRef (pos[4]), p));
                }
                else
                {
                    res.errors.push_back ("nieznany podobwód '" + pos.back() + "' - zdefiniuj go przez .subckt albo użyj nazwy z biblioteki producentów");
                }
                break;
            }
            default:
                res.warnings.push_back ("nieobsługiwany element: " + l);
                break;
        }
    }

    res.ok = res.errors.empty();
    return res;
}

} // namespace mateo::circuit
