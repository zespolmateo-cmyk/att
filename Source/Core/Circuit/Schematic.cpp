// Mateo Engineering Studio Pro - Etap 5: schematic model implementation
#include "Schematic.h"

#include <algorithm>
#include <numeric>
#include <sstream>

namespace mateo::circuit::schematic
{

const KindInfo& kindInfo (PartKind k)
{
    static const KindInfo info[] = {
        { "R",    "Rezystor",               'R', "10k",  "",       "" },
        { "C",    "Kondensator",            'C', "100n", "",       "" },
        { "CEL",  "Kondensator elektrolityczny", 'C', "10u", "",   "" },
        { "L",    "Cewka",                  'L', "10m",  "",       "" },
        { "D",    "Dioda",                  'D', "",     "1N4148", "D" },
        { "NPN",  "Tranzystor NPN",         'Q', "",     "2N3904", "NPN" },
        { "PNP",  "Tranzystor PNP",         'Q', "",     "2N3906", "PNP" },
        { "NJF",  "JFET kanał N",           'J', "",     "2N5457", "NJF" },
        { "NMOS", "MOSFET kanał N",         'M', "",     "2N7000", "NMOS" },
        { "TRI",  "Trioda",                 'X', "",     "12AX7",  "TRIODE" },
        { "OPA",  "Wzmacniacz operacyjny",  'X', "",     "TL072",  "OPAMP" },
        { "VDC",  "Zasilacz DC",            'V', "12",   "",       "" },
        { "VIN",  "Źródło sygnału (VIN)",   'V', "0.1",  "1k",     "" },
        { "GND",  "Masa",                   '0', "",     "",       "" },
        { "OUT",  "Wyjście (out)",          '0', "",     "",       "" },
    };
    return info[static_cast<int> (k)];
}

std::vector<GridPoint> localPins (PartKind k)
{
    switch (k)
    {
        case PartKind::Npn: case PartKind::Pnp:   return { { 1, -2 }, { -2, 0 }, { 1, 2 } };        // C B E
        case PartKind::Njf: case PartKind::Nmos:  return { { 1, -2 }, { -2, 0 }, { 1, 2 } };        // D G S
        case PartKind::Triode:                    return { { 0, -3 }, { -3, 0 }, { 0, 3 } };        // P G K
        case PartKind::OpAmp:                     return { { -3, 1 }, { -3, -1 }, { 0, -2 }, { 0, 2 }, { 3, 0 } }; // IN+ IN- V+ V- OUT
        case PartKind::Ground: case PartKind::Output: return { { 0, 0 } };
        default:                                  return { { 0, -2 }, { 0, 2 } };
    }
}

std::vector<std::string> pinNames (PartKind k)
{
    switch (k)
    {
        case PartKind::Npn: case PartKind::Pnp:   return { "C", "B", "E" };
        case PartKind::Njf: case PartKind::Nmos:  return { "D", "G", "S" };
        case PartKind::Triode:                    return { "P", "G", "K" };
        case PartKind::OpAmp:                     return { "IN+", "IN-", "V+", "V-", "OUT" };
        case PartKind::Diode:                     return { "A", "K" };
        case PartKind::Electrolytic: case PartKind::VSupply: case PartKind::VSignal: return { "+", "-" };
        case PartKind::Ground: case PartKind::Output: return { "" };
        default:                                  return { "1", "2" };
    }
}

int currentPin (PartKind k) { return k == PartKind::OpAmp ? 4 : 0; }

GridPoint rotate (GridPoint p, int rot)
{
    for (int i = 0; i < ((rot % 4) + 4) % 4; ++i) p = { -p.y, p.x };
    return p;
}

std::vector<GridPoint> pinsOf (const Part& p)
{
    std::vector<GridPoint> out;
    for (auto lp : localPins (p.kind))
    {
        const auto r = rotate (lp, p.rot);
        out.push_back ({ p.x + r.x, p.y + r.y });
    }
    return out;
}

//==============================================================================
std::string Schematic::uniqueName (PartKind k) const
{
    const auto& ki = kindInfo (k);
    if (ki.prefix == '0') return {};
    std::string base;
    switch (k)
    {
        case PartKind::Triode:  base = "XV"; break;
        case PartKind::OpAmp:   base = "XU"; break;
        case PartKind::VSignal: base = "VIN"; break;
        default: base = std::string (1, ki.prefix); break;
    }
    for (int n = 1; n < 1000; ++n)
    {
        const std::string cand = (k == PartKind::VSignal && n == 1) ? base : base + std::to_string (n);
        bool used = false;
        for (const auto& p : parts) if (p.name == cand) { used = true; break; }
        if (! used) return cand;
    }
    return base + "_x";
}

Part& Schematic::add (PartKind k, int x, int y, int rot, const std::string& value, const std::string& model)
{
    Part p;
    p.kind = k; p.x = x; p.y = y; p.rot = rot;
    p.name = uniqueName (k);
    p.value = value.empty() ? kindInfo (k).defValue : value;
    p.model = model.empty() ? kindInfo (k).defModel : model;
    parts.push_back (p);
    return parts.back();
}

void Schematic::wire (GridPoint a, GridPoint b)
{
    if (a == b) return;
    if (a.x != b.x && a.y != b.y) { route (a, b); return; }
    wires.push_back ({ a, b });
}

void Schematic::route (GridPoint a, GridPoint b, bool horizontalFirst)
{
    if (a.x == b.x || a.y == b.y) { wire (a, b); return; }
    const GridPoint corner = horizontalFirst ? GridPoint { b.x, a.y } : GridPoint { a.x, b.y };
    wires.push_back ({ a, corner });
    wires.push_back ({ corner, b });
}

bool Schematic::onWire (const Wire& w, GridPoint p, bool includeEnds) const
{
    if (! includeEnds && (p == w.a || p == w.b)) return false;
    if (w.a.x == w.b.x)
        return p.x == w.a.x && p.y >= std::min (w.a.y, w.b.y) && p.y <= std::max (w.a.y, w.b.y);
    if (w.a.y == w.b.y)
        return p.y == w.a.y && p.x >= std::min (w.a.x, w.b.x) && p.x <= std::max (w.a.x, w.b.x);
    return false;
}

int Schematic::partAt (GridPoint g) const
{
    for (int i = static_cast<int> (parts.size()) - 1; i >= 0; --i)
    {
        const auto& p = parts[static_cast<size_t> (i)];
        int minX = 0, maxX = 0, minY = 0, maxY = 0;
        for (auto pin : localPins (p.kind)) { minX = std::min (minX, pin.x); maxX = std::max (maxX, pin.x); minY = std::min (minY, pin.y); maxY = std::max (maxY, pin.y); }
        if (p.kind == PartKind::Ground || p.kind == PartKind::Output) { minX = -1; maxX = 1; minY = -1; maxY = 1; }
        if (maxX - minX < 2) { minX -= 1; maxX += 1; }
        const auto a = rotate ({ minX, minY }, p.rot), b = rotate ({ maxX, maxY }, p.rot);
        if (g.x >= p.x + std::min (a.x, b.x) && g.x <= p.x + std::max (a.x, b.x) && g.y >= p.y + std::min (a.y, b.y) && g.y <= p.y + std::max (a.y, b.y))
            return i;
    }
    return -1;
}

void Schematic::removePart (int index)
{
    if (index >= 0 && index < static_cast<int> (parts.size())) parts.erase (parts.begin() + index);
}

void Schematic::removeWiresAt (GridPoint p)
{
    wires.erase (std::remove_if (wires.begin(), wires.end(), [&] (const Wire& w) { return onWire (w, p, true); }), wires.end());
}

//==============================================================================
namespace
{
    struct UnionFind
    {
        std::vector<int> parent;
        int make() { parent.push_back (static_cast<int> (parent.size())); return parent.back(); }
        int find (int a) { while (parent[static_cast<size_t> (a)] != a) a = parent[static_cast<size_t> (a)] = parent[static_cast<size_t> (parent[static_cast<size_t> (a)])]; return a; }
        void unite (int a, int b) { a = find (a); b = find (b); if (a != b) parent[static_cast<size_t> (std::max (a, b))] = std::min (a, b); }
    };

    std::string sanitize (std::string s)
    {
        for (auto& c : s) if (c == ' ' || c == '\t') c = '_';
        return s;
    }
}

NetlistOutput Schematic::toNetlist (const NetlistOptions& o) const
{
    NetlistOutput out;
    UnionFind uf;
    std::map<GridPoint, int> id;
    auto idOf = [&] (GridPoint p) { auto it = id.find (p); if (it != id.end()) return it->second; const int n = uf.make(); id[p] = n; return n; };

    std::vector<std::vector<GridPoint>> pins (parts.size());
    for (size_t i = 0; i < parts.size(); ++i) { pins[i] = pinsOf (parts[i]); for (auto p : pins[i]) idOf (p); }
    for (const auto& w : wires) uf.unite (idOf (w.a), idOf (w.b));
    // T junctions: wire ends and pins lying on another wire
    std::vector<GridPoint> points;
    for (const auto& [p, n] : id) points.push_back (p);
    for (const auto& w : wires)
        for (auto p : points)
            if (onWire (w, p, false)) uf.unite (id[p], id[w.a]);

    // node names
    std::map<int, std::string> name;
    int supplies = 0, counter = 0;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& p = parts[i];
        if (p.kind == PartKind::Ground) name[uf.find (id[pins[i][0]])] = "0";
    }
    auto setName = [&] (GridPoint g, const std::string& n) { const int r = uf.find (id[g]); if (! name.count (r)) name[r] = n; };
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& p = parts[i];
        if (p.kind == PartKind::Output) setName (pins[i][0], "out");
        if (p.kind == PartKind::VSignal) setName (pins[i][0], "in");
    }
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& p = parts[i];
        if (p.kind != PartKind::VSupply) continue;
        const int rp = uf.find (id[pins[i][0]]), rn = uf.find (id[pins[i][1]]);
        const bool posGnd = name.count (rp) && name[rp] == "0";
        ++supplies;
        const std::string suffix = supplies > 1 ? std::to_string (supplies) : std::string();
        if (posGnd) { if (! name.count (rn)) name[rn] = "vee" + suffix; }
        else if (! name.count (rp)) name[rp] = "vcc" + suffix;
    }
    auto nodeOf = [&] (GridPoint g)
    {
        const int r = uf.find (id[g]);
        auto it = name.find (r);
        if (it != name.end()) return it->second;
        name[r] = "n" + std::to_string (++counter);
        return name[r];
    };

    // connectivity checks
    std::map<int, int> pinCount;
    for (size_t i = 0; i < parts.size(); ++i) for (auto g : pins[i]) ++pinCount[uf.find (id[g])];
    std::map<int, int> wireCount;
    for (const auto& w : wires) ++wireCount[uf.find (id[w.a])];

    bool hasGround = false;
    for (const auto& p : parts) if (p.kind == PartKind::Ground) hasGround = true;
    if (! hasGround) out.errors.push_back ("schemat nie ma masy - dodaj symbol masy");

    std::ostringstream net;
    net << "* " << o.title << "\n";
    out.pinNodes.resize (parts.size());
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& p = parts[i];
        for (size_t k = 0; k < pins[i].size(); ++k) out.pinNodes[i].push_back (nodeOf (pins[i][k]));
        if (p.kind == PartKind::Ground || p.kind == PartKind::Output) continue;
        for (size_t k = 0; k < pins[i].size(); ++k)
        {
            const int r = uf.find (id[pins[i][k]]);
            if (pinCount[r] < 2 && wireCount[r] == 0 && out.pinNodes[i][k] != "0")
                out.warnings.push_back ("niepodłączony pin " + p.name + "." + pinNames (p.kind)[k]);
        }
        if (pins[i].size() == 2 && out.pinNodes[i][0] == out.pinNodes[i][1])
            out.warnings.push_back ("element " + p.name + " jest zwarty (oba końce w tym samym węźle)");
    }

    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& p = parts[i];
        if (p.kind == PartKind::Ground || p.kind == PartKind::Output) continue;
        auto nodes = out.pinNodes[i];
        const bool isSource = p.kind == PartKind::VSupply || p.kind == PartKind::VSignal;
        if (isSource) out.currentProbe[p.name] = "I(" + p.name + ")";
        else if (o.ammeters || o.probePart == p.name)
        {
            const int cp = currentPin (p.kind);
            const std::string am = "am_" + p.name;
            net << "VAM_" << p.name << " " << nodes[static_cast<size_t> (cp)] << " " << am << " DC 0\n";
            nodes[static_cast<size_t> (cp)] = am;
            out.currentProbe[p.name] = "I(VAM_" + p.name + ")";
        }
        const std::string val = sanitize (p.value), mdl = sanitize (p.model);
        switch (p.kind)
        {
            case PartKind::Resistor:     net << p.name << " " << nodes[0] << " " << nodes[1] << " " << val << "\n"; break;
            case PartKind::Capacitor:    net << p.name << " " << nodes[0] << " " << nodes[1] << " " << val << "\n"; break;
            case PartKind::Electrolytic: net << p.name << " " << nodes[0] << " " << nodes[1] << " " << val << " ESR=0.5\n"; break;
            case PartKind::Inductor:     net << p.name << " " << nodes[0] << " " << nodes[1] << " " << val << " R=2\n"; break;
            case PartKind::Diode:        net << p.name << " " << nodes[0] << " " << nodes[1] << " " << mdl << "\n"; break;
            case PartKind::Npn: case PartKind::Pnp: case PartKind::Njf:
                net << p.name << " " << nodes[0] << " " << nodes[1] << " " << nodes[2] << " " << mdl << "\n"; break;
            case PartKind::Nmos:
                net << p.name << " " << nodes[0] << " " << nodes[1] << " " << nodes[2] << " " << nodes[2] << " " << mdl << "\n"; break;
            case PartKind::Triode:
                net << p.name << " " << nodes[0] << " " << nodes[1] << " " << nodes[2] << " " << (mdl.empty() ? "12AX7" : mdl) << "\n"; break;
            case PartKind::OpAmp:
                net << p.name << " " << nodes[0] << " " << nodes[1] << " " << nodes[2] << " " << nodes[3] << " " << nodes[4] << " " << (mdl.empty() ? "TL072" : mdl) << "\n"; break;
            case PartKind::VSupply:      net << p.name << " " << nodes[0] << " " << nodes[1] << " DC " << val << "\n"; break;
            case PartKind::VSignal:      net << p.name << " " << nodes[0] << " " << nodes[1] << " SIN(0 " << val << " " << (mdl.empty() ? "1k" : mdl) << ") AC 1\n"; break;
            default: break;
        }
    }
    bool hasOut = false;
    for (const auto& p : parts) if (p.kind == PartKind::Output) hasOut = true;
    net << o.analyses;
    if (hasOut) net << ".probe V(out)\n";
    net << ".end\n";
    out.text = net.str();
    for (const auto& [g, n] : id) out.nodeAt[g] = nodeOf (g);
    return out;
}

//==============================================================================
std::string Schematic::serialise() const
{
    std::ostringstream s;
    s << "MATEO-SCHEMAT 1\n";
    for (const auto& p : parts)
        s << "P " << kindInfo (p.kind).key << " " << p.x << " " << p.y << " " << p.rot << " " << sanitize (p.name)
          << " " << (p.value.empty() ? "-" : sanitize (p.value)) << " " << (p.model.empty() ? "-" : sanitize (p.model)) << "\n";
    for (const auto& w : wires) s << "W " << w.a.x << " " << w.a.y << " " << w.b.x << " " << w.b.y << "\n";
    return s.str();
}

bool Schematic::deserialise (const std::string& text)
{
    std::istringstream is (text);
    std::string line;
    if (! std::getline (is, line) || line.rfind ("MATEO-SCHEMAT", 0) != 0) return false;
    Schematic s;
    while (std::getline (is, line))
    {
        std::istringstream ls (line);
        std::string tag;
        ls >> tag;
        if (tag == "P")
        {
            std::string key, nm, val, mdl;
            Part p;
            ls >> key >> p.x >> p.y >> p.rot >> nm >> val >> mdl;
            bool found = false;
            for (int k = 0; k < static_cast<int> (PartKind::Count); ++k)
                if (key == kindInfo (static_cast<PartKind> (k)).key) { p.kind = static_cast<PartKind> (k); found = true; }
            if (! found) continue;
            p.name = nm == "-" ? std::string() : nm;
            p.value = val == "-" ? std::string() : val;
            p.model = mdl == "-" ? std::string() : mdl;
            s.parts.push_back (p);
        }
        else if (tag == "W")
        {
            Wire w;
            ls >> w.a.x >> w.a.y >> w.b.x >> w.b.y;
            s.wires.push_back (w);
        }
    }
    *this = s;
    return true;
}

//==============================================================================
int Schematic::exampleCount() { return 5; }

std::string Schematic::exampleName (int i)
{
    switch (i)
    {
        case 0: return "Filtr RC dolnoprzepustowy (1 kHz)";
        case 1: return "Clipper diodowy 1N4148";
        case 2: return "Wzmacniacz tranzystorowy klasy A (2N3904)";
        case 3: return "Stopień lampowy 12AX7";
        default: return "Wzmacniacz odwracający TL072 (x10)";
    }
}

Schematic Schematic::example (int i)
{
    Schematic s;
    using P = PartKind;
    switch (i)
    {
        case 0:
        {
            s.add (P::VSignal, 6, 12, 0, "0.5", "1k");
            s.add (P::Resistor, 14, 8, 1, "10k");
            s.add (P::Capacitor, 22, 12, 0, "15n");
            s.add (P::Ground, 14, 18);
            s.add (P::Output, 28, 8);
            s.wire ({ 6, 10 }, { 6, 8 }); s.wire ({ 6, 8 }, { 12, 8 });
            s.wire ({ 16, 8 }, { 28, 8 });
            s.wire ({ 22, 8 }, { 22, 10 });
            s.wire ({ 6, 14 }, { 6, 18 }); s.wire ({ 6, 18 }, { 22, 18 }); s.wire ({ 22, 14 }, { 22, 18 });
            break;
        }
        case 1:
        {
            s.add (P::VSignal, 6, 12, 0, "2", "1k");
            s.add (P::Resistor, 12, 8, 1, "4.7k");
            s.add (P::Diode, 18, 12, 0, {}, "1N4148");
            s.add (P::Diode, 22, 12, 2, {}, "1N4148");
            s.add (P::Ground, 10, 18);
            s.add (P::Output, 26, 8);
            s.wire ({ 6, 10 }, { 6, 8 }); s.wire ({ 6, 8 }, { 10, 8 });
            s.wire ({ 14, 8 }, { 26, 8 });
            s.wire ({ 18, 8 }, { 18, 10 }); s.wire ({ 22, 8 }, { 22, 10 });
            s.wire ({ 18, 14 }, { 18, 18 }); s.wire ({ 22, 14 }, { 22, 18 });
            s.wire ({ 6, 14 }, { 6, 18 }); s.wire ({ 6, 18 }, { 22, 18 });
            break;
        }
        case 2:
        {
            s.add (P::VSignal, 6, 18, 0, "0.01", "1k");
            s.add (P::Capacitor, 14, 14, 1, "1u");
            s.add (P::Resistor, 20, 8, 0, "47k");
            s.add (P::Resistor, 20, 18, 0, "10k");
            s.add (P::Resistor, 30, 8, 0, "4.7k");
            s.add (P::Npn, 29, 14, 0, {}, "2N3904");
            s.add (P::Resistor, 30, 20, 0, "1k");
            s.add (P::Electrolytic, 34, 20, 0, "100u");
            s.add (P::Capacitor, 36, 10, 1, "10u");
            s.add (P::Resistor, 44, 14, 0, "100k");
            s.add (P::VSupply, 48, 14, 0, "12");
            s.add (P::Ground, 14, 24);
            s.add (P::Output, 44, 10);
            s.wire ({ 20, 6 }, { 48, 6 }); s.wire ({ 48, 6 }, { 48, 12 });
            s.wire ({ 30, 10 }, { 30, 12 });
            s.wire ({ 20, 10 }, { 20, 16 });
            s.wire ({ 27, 14 }, { 20, 14 });
            s.wire ({ 16, 14 }, { 20, 14 });
            s.wire ({ 6, 16 }, { 6, 14 }); s.wire ({ 6, 14 }, { 12, 14 });
            s.wire ({ 30, 16 }, { 30, 18 }); s.wire ({ 30, 18 }, { 34, 18 });
            s.wire ({ 30, 22 }, { 30, 24 }); s.wire ({ 34, 22 }, { 34, 24 }); s.wire ({ 20, 20 }, { 20, 24 });
            s.wire ({ 30, 10 }, { 34, 10 }); s.wire ({ 38, 10 }, { 44, 10 }); s.wire ({ 44, 10 }, { 44, 12 });
            s.wire ({ 44, 16 }, { 44, 24 }); s.wire ({ 48, 16 }, { 48, 24 });
            s.wire ({ 6, 20 }, { 6, 24 }); s.wire ({ 6, 24 }, { 48, 24 });
            break;
        }
        case 3:
        {
            s.add (P::VSignal, 8, 18, 0, "0.1", "1k");
            s.add (P::Capacitor, 16, 14, 1, "100n");
            s.add (P::Resistor, 22, 20, 0, "1Meg");
            s.add (P::Triode, 30, 14, 0, {}, "12AX7");
            s.add (P::Resistor, 30, 7, 0, "100k");
            s.add (P::Resistor, 30, 21, 0, "1.5k");
            s.add (P::Electrolytic, 34, 21, 0, "22u");
            s.add (P::Capacitor, 36, 11, 1, "100n");
            s.add (P::Resistor, 44, 15, 0, "470k");
            s.add (P::VSupply, 50, 10, 0, "250");
            s.add (P::Ground, 12, 26);
            s.add (P::Output, 44, 11);
            s.wire ({ 30, 5 }, { 30, 3 }); s.wire ({ 30, 3 }, { 50, 3 }); s.wire ({ 50, 3 }, { 50, 8 });
            s.wire ({ 30, 9 }, { 30, 11 });
            s.wire ({ 30, 17 }, { 30, 19 }); s.wire ({ 30, 19 }, { 34, 19 });
            s.wire ({ 30, 23 }, { 30, 26 }); s.wire ({ 34, 23 }, { 34, 26 });
            s.wire ({ 27, 14 }, { 22, 14 }); s.wire ({ 22, 14 }, { 22, 18 }); s.wire ({ 22, 22 }, { 22, 26 });
            s.wire ({ 18, 14 }, { 22, 14 });
            s.wire ({ 8, 16 }, { 8, 14 }); s.wire ({ 8, 14 }, { 14, 14 });
            s.wire ({ 30, 11 }, { 34, 11 }); s.wire ({ 38, 11 }, { 44, 11 }); s.wire ({ 44, 11 }, { 44, 13 });
            s.wire ({ 44, 17 }, { 44, 26 }); s.wire ({ 50, 12 }, { 50, 26 });
            s.wire ({ 8, 20 }, { 8, 26 }); s.wire ({ 8, 26 }, { 50, 26 });
            break;
        }
        default:
        {
            s.add (P::VSignal, 12, 17, 0, "0.2", "1k");
            s.add (P::Resistor, 20, 13, 1, "10k");
            s.add (P::OpAmp, 30, 14, 0, {}, "TL072");
            s.add (P::Resistor, 30, 3, 1, "100k");
            s.add (P::VSupply, 30, 10, 2, "15");
            s.add (P::VSupply, 30, 18, 2, "15");
            s.add (P::Ground, 30, 8, 2);     // above the positive supply
            s.add (P::Ground, 30, 20);       // the negative supply: + to ground, - to V-
            s.add (P::Ground, 12, 19);
            s.add (P::Ground, 27, 17);
            s.add (P::Resistor, 41, 18, 0, "10k");
            s.add (P::Ground, 41, 20);
            s.add (P::Output, 41, 14);
            s.wire ({ 12, 15 }, { 12, 13 }); s.wire ({ 12, 13 }, { 18, 13 });
            s.wire ({ 22, 13 }, { 27, 13 });
            s.wire ({ 24, 13 }, { 24, 3 }); s.wire ({ 24, 3 }, { 28, 3 });
            s.wire ({ 32, 3 }, { 37, 3 }); s.wire ({ 37, 3 }, { 37, 14 });
            s.wire ({ 33, 14 }, { 41, 14 }); s.wire ({ 41, 14 }, { 41, 16 });
            s.wire ({ 27, 15 }, { 27, 17 });
            break;
        }
    }
    return s;
}

} // namespace mateo::circuit::schematic
