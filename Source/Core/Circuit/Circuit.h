// Mateo Engineering Studio Pro - Laboratory circuit solver
// Modified Nodal Analysis + Newton-Raphson. Analyses: .OP, .TRAN, .AC
// This is the "exact" lab solver. The real-time audio stages use compact solvers built
// from the same device equations (DeviceModels.h).
#pragma once

#include <vector>
#include <string>
#include <memory>
#include <complex>
#include <map>
#include <functional>
#include <cstdint>
#include <cmath>

namespace mateo::circuit
{

constexpr int kGround = -1;

enum class Integration { BackwardEuler, Trapezoidal };

struct SimState
{
    bool transient = false;
    double t = 0.0;
    double dt = 1e-5;
    Integration method = Integration::Trapezoidal;
    double tempK = 300.15;
    double gmin = 1e-12;
    double sourceFactor = 1.0;
};

class Stamper
{
public:
    void reset (int n)
    {
        size = n;
        A.assign (static_cast<size_t> (n * n), 0.0);
        b.assign (static_cast<size_t> (n), 0.0);
        limited = false;
    }
    void add (int r, int c, double v)
    {
        if (r >= 0 && c >= 0) A[static_cast<size_t> (r * size + c)] += v;
    }
    // devices call this when junction/step limiting changed their linearisation point
    void markLimited (double requested, double used, double tol = 1e-6)
    {
        if (std::abs (requested - used) > tol) limited = true;
    }
    bool limited = false;
    void rhs (int r, double v)
    {
        if (r >= 0) b[static_cast<size_t> (r)] += v;
    }
    void conductance (int a, int c, double g)
    {
        add (a, a, g); add (c, c, g); add (a, c, -g); add (c, a, -g);
    }
    // a known current I flowing from node a to node c through an element
    void currentAB (int a, int c, double i)
    {
        rhs (a, -i); rhs (c, i);
    }
    int size = 0;
    std::vector<double> A, b;
};

class ComplexStamper
{
public:
    using cd = std::complex<double>;
    void reset (int n)
    {
        size = n;
        A.assign (static_cast<size_t> (n * n), cd (0.0));
        b.assign (static_cast<size_t> (n), cd (0.0));
    }
    void add (int r, int c, cd v)
    {
        if (r >= 0 && c >= 0) A[static_cast<size_t> (r * size + c)] += v;
    }
    void rhs (int r, cd v)
    {
        if (r >= 0) b[static_cast<size_t> (r)] += v;
    }
    void admittance (int a, int c, cd y)
    {
        add (a, a, y); add (c, c, y); add (a, c, -y); add (c, a, -y);
    }
    int size = 0;
    std::vector<cd> A, b;
};

inline double nodeV (const std::vector<double>& x, int n) { return n < 0 ? 0.0 : x[static_cast<size_t> (n)]; }

class Circuit;

class Device
{
public:
    virtual ~Device() = default;
    explicit Device (std::string n) : name (std::move (n)) {}

    std::string name;

    virtual void setupNodes (Circuit&) {}
    virtual void setupBranches (Circuit&) {}
    virtual void collect (std::vector<Device*>& out) { out.push_back (this); }

    virtual void stamp (Stamper&, const std::vector<double>& x, const SimState&) = 0;
    virtual void stampAC (ComplexStamper&, const std::vector<double>& xop, double omega, const SimState&) = 0;
    virtual void initTransient (const std::vector<double>& /*x*/, const SimState&) {}
    virtual void accept (const std::vector<double>& /*x*/, const SimState&) {}
    virtual bool isNonlinear() const { return false; }

    // SPICE line for export (children of composite devices return empty)
    virtual std::string toSpice (const Circuit&) const { return {}; }
    // Operating point description for the lab's Operating Point view
    virtual std::string opInfo (const std::vector<double>& /*x*/, const SimState&) const { return {}; }
    virtual double dissipation (const std::vector<double>& /*x*/) const { return 0.0; }

    // Tolerance support (Monte Carlo / component matching)
    virtual void applyTolerance (double /*sigmaDraw*/) {}
    double tolerance = 0.0; // relative (0.01 = 1 %)
};

struct OpResult
{
    bool ok = false;
    int iterations = 0;
    std::string message;
    std::vector<double> x;
};

struct TranResult
{
    bool ok = false;
    std::string message;
    std::vector<double> time;
    std::vector<std::string> probes;
    std::vector<std::vector<double>> data; // [probe][sample]
};

struct AcResult
{
    bool ok = false;
    std::string message;
    std::vector<double> freq;
    std::vector<std::string> probes;
    std::vector<std::vector<std::complex<double>>> data; // [probe][freq]
};

struct AnalysisCommand
{
    enum class Type { None, Op, Tran, Ac } type = Type::None;
    double tstep = 1e-5, tstop = 1e-3, tstart = 0.0, tmax = 0.0;
    int pointsPerDecade = 20;
    double fstart = 10.0, fstop = 100000.0;
};

class Circuit
{
public:
    Circuit();
    ~Circuit();

    // Topology
    int node (const std::string& name);               // creates if needed; "0"/"gnd" -> ground
    int findNode (const std::string& name) const;     // -2 if unknown
    int internalNode (const std::string& hint);
    int allocateBranch (const std::string& hint);
    const std::string& nodeName (int idx) const;
    int numNodes() const { return static_cast<int> (nodeNames.size()); }
    int numUnknowns() const { return numNodes() + static_cast<int> (branchNames.size()); }
    int branchIndexOf (const std::string& deviceName) const;

    Device* add (std::unique_ptr<Device> d);
    Device* find (const std::string& deviceName) const;
    const std::vector<std::unique_ptr<Device>>& devices() const { return owned; }

    void finalize(); // must be called after all devices are added
    bool isFinalized() const { return finalized; }

    // Analyses
    OpResult operatingPoint (SimState s = {});
    TranResult transient (double tstep, double tstop, double tstart, const std::vector<std::string>& probes,
                          SimState s = {}, double tmax = 0.0);
    AcResult ac (int pointsPerDecade, double fstart, double fstop, const std::vector<std::string>& probes, SimState s = {});

    // Probe evaluation: "V(n)", "V(a,b)", "I(Vname)"
    double evalProbe (const std::string& probe, const std::vector<double>& x) const;
    std::complex<double> evalProbeAC (const std::string& probe, const std::vector<std::complex<double>>& x) const;

    std::string operatingPointReport (const OpResult& r, const SimState& s) const;
    std::string toSpice() const;

    // Monte Carlo / Component Matching: re-draw toleranced component values (deterministic per seed)
    void applyTolerances (std::uint64_t seed);

    // ---- real-time stepping (Circuit-to-Audio translator, Etap 3) ----
    // rtPrepare allocates its buffers (call it off the audio thread once); later calls with the
    // same circuit only refill them. rtStep advances one time step of dt and never allocates.
    bool rtPrepare (const std::vector<double>& opPoint, double dt);
    bool rtStep (int maxIterations);
    const std::vector<double>& rtSolution() const noexcept { return rtX; }
    bool hasNonlinearDevices() const;
    int nonlinearCount() const;
    int rtFailures = 0;

    std::vector<AnalysisCommand> commands;
    std::string title;
    double temperatureC = 27.0;

    // Newton settings
    int maxNewtonIterations = 150;
    double reltol = 1e-6, vntol = 1e-7, abstol = 1e-12;

private:
    bool newton (std::vector<double>& x, const SimState& s, int maxIter, int& iterations);
    void acceptAll (const std::vector<double>& x, const SimState& s);

    std::vector<std::string> nodeNames;
    std::map<std::string, int> nodeIndex;
    std::vector<std::string> branchNames;
    std::vector<std::unique_ptr<Device>> owned;
    std::vector<Device*> active;
    Stamper stamper;
    bool finalized = false;

    std::vector<double> rtX, rtXPrev, rtTrial, rtNew, rtOp;
    std::vector<int> rtPerm;
    SimState rtState;
    bool rtLinear = false;
};

} // namespace mateo::circuit
