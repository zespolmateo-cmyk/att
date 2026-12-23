// Mateo Engineering Studio Pro - Etap 5: schematic model behind the schematic editor
// Parts and wires on a grid -> SPICE netlist (nodes from connectivity, ammeters for current probes).
// Connection rules as in an EDA program: wire endpoints and pins that meet at a point are joined,
// an endpoint or pin lying on another wire joins it (T junction); wires that only cross do not.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace mateo::circuit::schematic
{

enum class PartKind
{
    Resistor = 0, Capacitor, Electrolytic, Inductor, Diode, Npn, Pnp, Njf, Nmos, Triode, OpAmp,
    VSupply, VSignal, Ground, Output, Count
};

struct GridPoint
{
    int x = 0, y = 0;
    bool operator== (const GridPoint& o) const noexcept { return x == o.x && y == o.y; }
    bool operator< (const GridPoint& o) const noexcept { return x != o.x ? x < o.x : y < o.y; }
};

struct Part
{
    PartKind kind = PartKind::Resistor;
    int x = 0, y = 0;
    int rot = 0;              // quarter turns clockwise
    std::string name, value, model;
};

struct Wire { GridPoint a, b; };   // horizontal or vertical segment

struct KindInfo
{
    const char* key;          // serialisation key
    const char* namePl;       // Polish name (UTF-8)
    char prefix;              // netlist letter
    const char* defValue;
    const char* defModel;
    const char* modelKind;    // library kind accepted ("" = none)
};

const KindInfo& kindInfo (PartKind k);
std::vector<GridPoint> localPins (PartKind k);              // before rotation
std::vector<std::string> pinNames (PartKind k);             // Polish pin labels
GridPoint rotate (GridPoint p, int rot);
std::vector<GridPoint> pinsOf (const Part& p);              // absolute grid points
int currentPin (PartKind k);                                // pin where the ammeter is inserted

struct NetlistOptions
{
    bool ammeters = false;         // a 0 V source in series with every part (current of every part)
    std::string probePart;         // single current probe (current scope)
    std::string analyses = ".op\n.tran 20u 20m 10m\n.ac dec 20 10 100k\n";
    std::string title = "Schemat z edytora Mateo";
};

struct NetlistOutput
{
    std::string text;
    std::vector<std::string> errors, warnings;
    std::vector<std::vector<std::string>> pinNodes;       // [part][pin] node name
    std::map<std::string, std::string> currentProbe;      // part name -> "I(VAM_x)" (or "I(Vname)" for sources)
    std::map<GridPoint, std::string> nodeAt;              // every pin and wire end -> node name
};

class Schematic
{
public:
    std::vector<Part> parts;
    std::vector<Wire> wires;

    Part& add (PartKind k, int x, int y, int rot = 0, const std::string& value = {}, const std::string& model = {});
    std::string uniqueName (PartKind k) const;
    void wire (GridPoint a, GridPoint b);                       // straight wire
    void route (GridPoint a, GridPoint b, bool horizontalFirst = true);   // L-shaped wire
    int partAt (GridPoint p) const;                             // part whose body covers p (-1)
    void removePart (int index);
    void removeWiresAt (GridPoint p);
    bool onWire (const Wire& w, GridPoint p, bool includeEnds) const;

    NetlistOutput toNetlist (const NetlistOptions& o = {}) const;
    std::string serialise() const;
    bool deserialise (const std::string& text);

    static int exampleCount();
    static std::string exampleName (int i);      // Polish (UTF-8)
    static Schematic example (int i);
};

} // namespace mateo::circuit::schematic
