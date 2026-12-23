// Mateo Engineering Studio Pro - Analog DNA (Etap 4)
//
// A character is described by six genes (0..100, 50 = neutral). The generator turns a genome into
// concrete values of the circuit and environment parameters; every parameter knows which genes move
// it and by how much, so the result comes with a full list of changes and the gene responsible for
// each one. A genome (genes, device family, mutation, seed) packs into a short code with a checksum,
// so a character can be written down, sent and recreated exactly. Two snapshots can be crossed
// (per-parameter inheritance from parent A or B, seeded).
//
// No JUCE here: values are addressed by the plugin parameter IDs (real units, e.g. % or degC).
#pragma once

#include "../Common/Random.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace mateo::dna
{

enum Gene { Warmth = 0, Saturation, Space, Age, Stability, Transients, kGenes };

inline const char* geneName (int g)
{
    static const char* n[kGenes] = { "CIEPŁO", "NASYCENIE", "PRZESTRZEŃ", "WIEK", "STABILNOŚĆ", "TRANSJENTY" };
    return (g >= 0 && g < kGenes) ? n[g] : (g == -1 ? "MUTACJA" : "EGZEMPLARZ");
}

inline const char* geneDescription (int g)
{
    static const char* d[kGenes] = {
        "parzyste harmoniczne, nasycenie rdzenia przy basie, miękki zasilacz",
        "gęstość: wysterowanie, punkt pracy, obciążenie stopni",
        "głębia bez pogłosu: węzły głębi, realizm stereo, różnice L/P, pojemności",
        "starzenie, szum, dryft, temperatura, rozrzut elementów",
        "powtarzalność: mniej dryftu, szumu i losowości egzemplarza",
        "atak: sztywny zasilacz i szybki powrót polaryzacji (100) albo zaokrąglenie (0)" };
    return (g >= 0 && g < kGenes) ? d[g] : "";
}

// families of devices the generator may pick (0 = keep the current mode and model)
inline const char* familyName (int f)
{
    static const char* n[] = { "zachowaj obecny układ", "lampa (trioda)", "żelazo (transformatory)", "tranzystor dyskretny", "układ scalony", "pentoda EF86" };
    return (f >= 0 && f < 6) ? n[f] : "?";
}
constexpr int kFamilies = 6;

struct ParamSpec
{
    const char* id;          // plugin parameter id
    const char* name;        // Polish, UTF-8
    const char* unit;
    double lo, hi, neutral;  // generator range and the value at all genes = 50
    std::array<double, kGenes> weight;   // fraction of the range per full gene swing (50 -> 100)
    double mutation;         // standard deviation at 100 % mutation, fraction of the range
};

inline const std::vector<ParamSpec>& paramTable()
{
    //                                                                  W      SAT    SPC    AGE    STB    TRN
    static const std::vector<ParamSpec> t {
        { "drive",         "Wysterowanie",          "%",  20, 85, 50, {  0.10,  0.45,  0.00,  0.05,  0.00, -0.15 }, 0.10 },
        { "harmonics",     "Harmoniczne",           "%",  15, 90, 50, {  0.15,  0.35,  0.00,  0.00,  0.00, -0.05 }, 0.10 },
        { "load",          "Obciążenie",            "%",   5, 80, 30, {  0.10,  0.25,  0.00,  0.00,  0.00, -0.10 }, 0.10 },
        { "sag",           "Spadek zasilania",      "%",   5, 85, 30, {  0.20,  0.10,  0.00,  0.05, -0.10, -0.45 }, 0.10 },
        { "dynamics",      "Dynamika",              "%",  10, 90, 50, { -0.10,  0.00,  0.00,  0.00,  0.00,  0.40 }, 0.10 },
        { "transformer",   "Transformator",         "%",  10, 90, 40, {  0.40,  0.15,  0.00,  0.05,  0.00, -0.10 }, 0.10 },
        { "phase",         "Faza",                  "%",  10, 85, 40, {  0.15,  0.00,  0.25,  0.05,  0.00,  0.00 }, 0.08 },
        { "depth",         "Głębia",                "%",   0, 85, 30, {  0.00,  0.00,  0.50,  0.00,  0.00,  0.00 }, 0.08 },
        { "crosstalk",     "Przesłuch",             "%",   0, 70, 20, {  0.00,  0.00,  0.15,  0.15, -0.05,  0.00 }, 0.08 },
        { "stereoReal",    "Realizm stereo",        "%",   0, 100, 30, { 0.00,  0.00,  0.45,  0.10, -0.05,  0.00 }, 0.10 },
        { "noise",         "Szum",                  "%",   0, 90, 45, {  0.00,  0.00,  0.00,  0.35, -0.30,  0.00 }, 0.10 },
        { "drift",         "Dryft",                 "%",   0, 90, 20, {  0.00,  0.00,  0.00,  0.35, -0.45,  0.00 }, 0.10 },
        { "aging",         "Starzenie elementów",   "%",   0, 95, 10, {  0.05,  0.00,  0.00,  0.70, -0.10,  0.00 }, 0.08 },
        { "mismatch",      "Różnice elementów L/P", "%",   0, 90, 30, {  0.00,  0.00,  0.20,  0.30, -0.25,  0.00 }, 0.10 },
        { "temperature",   "Temperatura układu",    "°C", 15, 60, 25, {  0.15,  0.00,  0.00,  0.20, -0.10,  0.00 }, 0.06 },
        { "randomization", "Losowość egzemplarza",  "%",   0, 100, 50, { 0.00,  0.00,  0.05,  0.10, -0.30,  0.00 }, 0.10 },
    };
    return t;
}

struct Genome
{
    std::array<double, kGenes> genes { 50, 50, 50, 50, 50, 50 };
    int family = 0;
    double mutation = 25.0;     // 0..100 %
    std::uint32_t seed = 1;     // 1..65535
};

struct Change
{
    std::string id, name, unit;
    double before = 0.0, after = 0.0;
    int gene = -1;              // dominant gene, -1 = mutation, -2 = unit / model choice
    bool locked = false;
};

using Values = std::vector<std::pair<std::string, double>>;

inline double valueOf (const Values& v, const std::string& id, double fallback = 0.0)
{
    for (const auto& kv : v) if (kv.first == id) return kv.second;
    return fallback;
}

// model indices of the plugin (engine::ModelId order)
enum Model { BritClassA = 0, ConsoleChannel, AmericanDiscrete, TubePreampAX7, TubeWarmAU7, IronVintage, DiscreteTransistor, ModernOpAmp, VintageIC, PentodePre };

inline int modelFor (const Genome& g)
{
    const double w = g.genes[Warmth], a = g.genes[Age], s = g.genes[Stability], sat = g.genes[Saturation];
    switch (g.family)
    {
        case 1: return w > 60.0 ? TubeWarmAU7 : TubePreampAX7;
        case 2: return a > 55.0 ? IronVintage : AmericanDiscrete;
        case 3: return w > 55.0 ? BritClassA : DiscreteTransistor;
        case 4: return a > 60.0 ? VintageIC : (s > 70.0 && sat < 50.0 ? ModernOpAmp : ConsoleChannel);
        case 5: return PentodePre;
        default: return -1;
    }
}

inline double gaussian (std::uint64_t key)
{
    // Box-Muller from two hashed uniforms (deterministic per key)
    Rng r (key);
    const double u1 = std::max (1e-12, static_cast<double> (r.next() >> 11) * (1.0 / 9007199254740992.0));
    const double u2 = static_cast<double> (r.next() >> 11) * (1.0 / 9007199254740992.0);
    return std::sqrt (-2.0 * std::log (u1)) * std::cos (6.283185307179586 * u2);
}

// Turn a genome into parameter values. 'current' supplies the "before" column; locked parameters keep
// their current value (they are listed as locked). The list contains every parameter that changes.
inline std::vector<Change> generate (const Genome& g, const Values& current, const std::set<std::string>& locked)
{
    std::vector<Change> out;
    const auto& table = paramTable();
    for (size_t i = 0; i < table.size(); ++i)
    {
        const auto& p = table[i];
        const double range = p.hi - p.lo;
        double v = p.neutral;
        double best = 0.0;
        int dominant = -1;
        for (int k = 0; k < kGenes; ++k)
        {
            const double c = p.weight[static_cast<size_t> (k)] * (std::clamp (g.genes[static_cast<size_t> (k)], 0.0, 100.0) - 50.0) / 50.0 * range;
            v += c;
            if (std::abs (c) > best) { best = std::abs (c); dominant = k; }
        }
        const double m = std::clamp (g.mutation, 0.0, 100.0) / 100.0 * p.mutation * range
                         * gaussian (hashCombine (g.seed, 0xD7A0000ull + i));
        v += m;
        if (std::abs (m) > best) dominant = -1;
        v = std::clamp (v, p.lo, p.hi);
        v = std::round (v * 10.0) / 10.0;

        Change c;
        c.id = p.id; c.name = p.name; c.unit = p.unit;
        c.before = valueOf (current, p.id, p.neutral);
        c.locked = locked.count (p.id) > 0;
        c.after = c.locked ? c.before : v;
        c.gene = dominant;
        if (c.locked || std::abs (c.after - c.before) > 0.05) out.push_back (c);
    }
    // the unit itself: a new serial number from the genome seed
    {
        Change c;
        c.id = "seed"; c.name = "Numer seryjny egzemplarza"; c.unit = "";
        c.before = valueOf (current, "seed", 1.0);
        c.locked = locked.count ("seed") > 0;
        c.after = c.locked ? c.before : static_cast<double> (1 + (g.seed % 9999u));
        c.gene = -2;
        if (c.locked || c.after != c.before) out.push_back (c);
    }
    // device family -> single-device mode with a fitting model
    const int model = modelFor (g);
    if (model >= 0)
    {
        Change m;
        m.id = "mode"; m.name = "Tryb"; m.unit = "";
        m.before = valueOf (current, "mode", 0.0);
        m.locked = locked.count ("mode") > 0;
        m.after = m.locked ? m.before : 0.0;
        m.gene = -2;
        if (m.locked || m.after != m.before) out.push_back (m);
        Change c;
        c.id = "model"; c.name = "Model"; c.unit = "";
        c.before = valueOf (current, "model", 0.0);
        c.locked = locked.count ("model") > 0;
        c.after = c.locked ? c.before : static_cast<double> (model);
        c.gene = -2;
        if (c.locked || c.after != c.before) out.push_back (c);
    }
    return out;
}

// Crossing two settings: every parameter is inherited from parent A or B (seeded coin), with an
// optional small blend toward the other parent (0 = pure inheritance).
inline std::vector<Change> crossover (const Values& a, const Values& b, std::uint32_t seed, double blendTowardOther,
                                      const Values& current, const std::set<std::string>& locked)
{
    std::vector<Change> out;
    auto pick = [&] (const std::string& id, const std::string& name, const std::string& unit, double fallback, size_t salt, bool continuous)
    {
        Rng r (hashCombine (seed, 0xC4055ull + salt));
        const bool fromA = (r.next() >> 63) == 0;
        const double va = valueOf (a, id, fallback), vb = valueOf (b, id, fallback);
        double v = fromA ? va : vb;
        if (continuous) v += std::clamp (blendTowardOther, 0.0, 1.0) * ((fromA ? vb : va) - v);
        Change c;
        c.id = id; c.name = name; c.unit = unit;
        c.before = valueOf (current, id, fallback);
        c.locked = locked.count (id) > 0;
        c.after = c.locked ? c.before : std::round (v * 10.0) / 10.0;
        c.gene = fromA ? -10 : -11;     // -10 = from A, -11 = from B
        if (c.locked || std::abs (c.after - c.before) > 0.05) out.push_back (c);
    };
    const auto& table = paramTable();
    for (size_t i = 0; i < table.size(); ++i)
        pick (table[i].id, table[i].name, table[i].unit, table[i].neutral, i, true);
    // the structure is inherited as a whole from one parent
    {
        Rng r (hashCombine (seed, 0x57C0ull));
        const bool fromA = (r.next() >> 63) == 0;
        for (const char* id : { "mode", "model" })
        {
            Change c;
            c.id = id; c.name = std::string (id) == "mode" ? "Tryb" : "Model"; c.unit = "";
            c.before = valueOf (current, id, 0.0);
            c.locked = locked.count (id) > 0;
            c.after = c.locked ? c.before : valueOf (fromA ? a : b, id, 0.0);
            c.gene = fromA ? -10 : -11;
            if (c.locked || c.after != c.before) out.push_back (c);
        }
    }
    return out;
}

// ---- DNA code: "DNA-" + 11 bytes in hex (6 genes, family, mutation, seed hi/lo, checksum)
inline std::string encode (const Genome& g)
{
    std::array<unsigned, 11> b {};
    for (int k = 0; k < kGenes; ++k) b[static_cast<size_t> (k)] = static_cast<unsigned> (std::lround (std::clamp (g.genes[static_cast<size_t> (k)], 0.0, 100.0)));
    b[6] = static_cast<unsigned> (std::clamp (g.family, 0, kFamilies - 1));
    b[7] = static_cast<unsigned> (std::lround (std::clamp (g.mutation, 0.0, 100.0)));
    b[8] = (g.seed >> 8) & 0xFFu;
    b[9] = g.seed & 0xFFu;
    unsigned sum = 0x5A;
    for (int i = 0; i < 10; ++i) sum = (sum * 31u + b[static_cast<size_t> (i)] + 7u) % 251u;
    b[10] = sum;
    std::string s = "DNA";
    char hex[4];
    for (int i = 0; i < 11; ++i)
    {
        if (i % 2 == 0) s += "-";
        std::snprintf (hex, sizeof (hex), "%02X", b[static_cast<size_t> (i)]);
        s += hex;
    }
    return s;
}

inline bool decode (const std::string& code, Genome& out)
{
    std::string h;
    for (char c : code)
        if (std::isxdigit (static_cast<unsigned char> (c))) h += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
    // "DNA" contributes the hex digits 'D' and 'A'
    if (h.size() == 24 && h.compare (0, 2, "DA") == 0) h = h.substr (2);
    if (h.size() != 22) return false;
    std::array<unsigned, 11> b {};
    for (int i = 0; i < 11; ++i) b[static_cast<size_t> (i)] = static_cast<unsigned> (std::stoul (h.substr (static_cast<size_t> (2 * i), 2), nullptr, 16));
    unsigned sum = 0x5A;
    for (int i = 0; i < 10; ++i) sum = (sum * 31u + b[static_cast<size_t> (i)] + 7u) % 251u;
    if (sum != b[10]) return false;
    Genome g;
    for (int k = 0; k < kGenes; ++k)
    {
        if (b[static_cast<size_t> (k)] > 100u) return false;
        g.genes[static_cast<size_t> (k)] = b[static_cast<size_t> (k)];
    }
    if (b[6] >= static_cast<unsigned> (kFamilies) || b[7] > 100u) return false;
    g.family = static_cast<int> (b[6]);
    g.mutation = b[7];
    g.seed = (b[8] << 8) | b[9];
    if (g.seed == 0) g.seed = 1;
    out = g;
    return true;
}

} // namespace mateo::dna
