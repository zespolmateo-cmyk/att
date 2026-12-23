// Mateo Engineering Studio Pro - Etap 5: extended Circuit Lab tools
//  * Failure Lab - typical faults of old audio hardware applied to a netlist
//  * PCB parasitics - stray capacitances of nodes and pads, trace inductance of the supply
//  * Optimizer - component values for a target (gain, bias, corner frequencies), E-series snapping
//  * Component Designer - characteristic curves of devices and SPICE model cards
#pragma once

#include "DeviceModels.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mateo::circuit::tools
{

// ---------------------------------------------------------------- netlist elements
struct ElementInfo
{
    std::string name;
    char kind = 0;                       // lower-case first letter
    std::vector<std::string> nodes;
    std::string value;                   // value token (R C L) or model name (D Q J M X)
    std::string line;
};
std::vector<ElementInfo> listElements (const std::string& netlist);
std::string setElementValue (const std::string& netlist, const std::string& element, double value);
std::string formatValue (double v);      // engineering notation: 4.7k, 100n, 2.2Meg

// ---------------------------------------------------------------- Failure Lab
enum class FaultType
{
    DriedElectrolytic = 0,  // capacitance drops, ESR rises
    LeakyCapacitor,         // DC leakage through the dielectric
    AgedFilmCap,            // capacitance drift of an old film / paper capacitor
    DriftedResistor,        // carbon composition resistor drifts up with age
    OpenCircuit,            // broken lead / cracked track
    ColdJoint,              // cold solder joint: series resistance and stray capacitance
    WornTube,               // cathode emission loss
    TiredTransistor,        // current gain loss
    ShortedDiode,           // shorted junction
    Count
};
const char* faultNamePl (FaultType t);           // UTF-8
const char* faultDescriptionPl (FaultType t);
bool faultApplies (FaultType t, const ElementInfo& e);

struct Fault
{
    FaultType type = FaultType::DriedElectrolytic;
    std::string element;      // element name, "*" = every element the fault applies to
    double severity = 0.5;    // 0..1
};
std::string applyFaults (const std::string& netlist, const std::vector<Fault>& faults, std::vector<std::string>* log = nullptr);

// ---------------------------------------------------------------- PCB parasitics
struct PcbOptions
{
    double nodeCapPf = 2.0;        // every node to ground plane
    double padCapPf = 0.3;         // across the pads of every two-terminal part
    double traceNh = 15.0;         // series inductance of every supply trace
    double traceMilliOhm = 80.0;   // series resistance of every supply trace
};
std::string addParasitics (const std::string& netlist, const PcbOptions& o, std::vector<std::string>* log = nullptr);

// ---------------------------------------------------------------- Optimizer
struct OptVariable { std::string element; double lo = 10.0, hi = 1e6; };
struct OptTarget
{
    enum class Kind { GainDb = 0, DcVolts, CornerLowHz, CornerHighHz } kind = Kind::GainDb;
    std::string node = "out";
    double freq = 1000.0;          // for GainDb
    double value = 0.0;
    double weight = 1.0;
};
struct OptResult
{
    bool ok = false;
    std::string message;
    std::vector<double> continuous, snapped;     // per variable
    std::vector<double> achieved;                // per target, with the snapped values
    double cost = 0.0;
    int evaluations = 0;
    std::string netlist;                         // netlist with the snapped values
};
double snapToSeries (double v, int series);      // series 0 = no snapping, 12, 24, 96
std::vector<double> evaluateTargets (const std::string& netlist, const std::vector<OptTarget>& targets, bool& ok);
OptResult optimise (const std::string& netlist, const std::vector<OptVariable>& vars, const std::vector<OptTarget>& targets,
                    int eSeries, const std::function<bool (float)>& progress = {});

// ---------------------------------------------------------------- Component Designer
struct CurveFamily
{
    std::string title, xLabel, yLabel;
    std::vector<std::string> names;
    std::vector<std::vector<double>> x, y;
    bool logY = false;
};
CurveFamily diodeCurves (double is, double n, double rs);
CurveFamily bjtCurves (const models::BjtParams& p);
CurveFamily jfetCurves (const models::JfetParams& p);
CurveFamily mosfetCurves (double vto, double kp, double lambda);
CurveFamily triodeCurves (const models::TriodeParams& p);

// parameters of a library / user part, by name (empty when unknown)
std::map<std::string, double> modelParameters (const std::string& partName, std::string& kindOut);
std::string modelCard (const std::string& kind, const std::string& name, const std::map<std::string, double>& params);

} // namespace mateo::circuit::tools
