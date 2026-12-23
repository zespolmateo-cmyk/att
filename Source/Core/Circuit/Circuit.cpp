// Mateo Engineering Studio Pro - Laboratory circuit solver implementation
#include <cstdint>   // GCC 15: no longer included indirectly
#include "Circuit.h"
#include "Devices.h"
#include "LinearAlgebra.h"
#include "../Common/Random.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <iomanip>

namespace mateo::circuit
{

std::string formatValue (double v)
{
    if (v == 0.0) return "0";
    if (! std::isfinite (v)) return "nan";
    struct Suffix { double scale; const char* s; };
    static const Suffix sfx[] = { { 1e12, "T" }, { 1e9, "G" }, { 1e6, "Meg" }, { 1e3, "k" }, { 1.0, "" },
                                  { 1e-3, "m" }, { 1e-6, "u" }, { 1e-9, "n" }, { 1e-12, "p" }, { 1e-15, "f" } };
    const double a = std::abs (v);
    for (const auto& s : sfx)
    {
        if (a >= s.scale * 0.999999)
        {
            std::ostringstream o;
            o << std::setprecision (6) << v / s.scale << s.s;
            return o.str();
        }
    }
    std::ostringstream o;
    o << std::setprecision (6) << v;
    return o.str();
}

static std::string lower (std::string s)
{
    std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
    return s;
}

Circuit::Circuit() = default;
Circuit::~Circuit() = default;

int Circuit::node (const std::string& rawName)
{
    const std::string n = lower (rawName);
    if (n == "0" || n == "gnd" || n == "ground")
        return kGround;
    auto it = nodeIndex.find (n);
    if (it != nodeIndex.end())
        return it->second;
    const int idx = static_cast<int> (nodeNames.size());
    nodeNames.push_back (n);
    nodeIndex[n] = idx;
    return idx;
}

int Circuit::findNode (const std::string& rawName) const
{
    const std::string n = lower (rawName);
    if (n == "0" || n == "gnd" || n == "ground")
        return kGround;
    auto it = nodeIndex.find (n);
    return it == nodeIndex.end() ? -2 : it->second;
}

int Circuit::internalNode (const std::string& hint)
{
    return node ("#" + lower (hint) + "#" + std::to_string (nodeNames.size()));
}

int Circuit::allocateBranch (const std::string& hint)
{
    branchNames.push_back (lower (hint));
    return numNodes() + static_cast<int> (branchNames.size()) - 1;
}

const std::string& Circuit::nodeName (int idx) const
{
    static const std::string gnd = "0";
    if (idx < 0 || idx >= static_cast<int> (nodeNames.size()))
        return gnd;
    return nodeNames[static_cast<size_t> (idx)];
}

int Circuit::branchIndexOf (const std::string& deviceName) const
{
    const std::string n = lower (deviceName);
    for (size_t i = 0; i < branchNames.size(); ++i)
        if (branchNames[i] == n)
            return numNodes() + static_cast<int> (i);
    return -1;
}

Device* Circuit::add (std::unique_ptr<Device> d)
{
    Device* raw = d.get();
    owned.push_back (std::move (d));
    finalized = false;
    return raw;
}

Device* Circuit::find (const std::string& deviceName) const
{
    const std::string n = lower (deviceName);
    for (const auto& d : owned)
        if (lower (d->name) == n)
            return d.get();
    return nullptr;
}

void Circuit::finalize()
{
    nodeNames.clear();
    nodeIndex.clear();
    branchNames.clear();
    for (auto& d : owned) d->setupNodes (*this);
    for (auto& d : owned) d->setupBranches (*this);
    active.clear();
    for (auto& d : owned) d->collect (active);
    finalized = true;
}

bool Circuit::newton (std::vector<double>& x, const SimState& s, int maxIter, int& iterations)
{
    const int n = numUnknowns();
    const int nn = numNodes();
    std::vector<double> xNew;
    std::vector<int> perm;

    for (int it = 0; it < maxIter; ++it)
    {
        stamper.reset (n);
        for (auto* d : active)
            d->stamp (stamper, x, s);
        for (int i = 0; i < nn; ++i)
            stamper.add (i, i, s.gmin);

        xNew = stamper.b;
        const bool wasLimited = stamper.limited;
        if (! luSolve (stamper.A, xNew, n, perm))
            return false;

        bool converged = ! wasLimited;
        double maxStep = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double a = xNew[static_cast<size_t> (i)], b = x[static_cast<size_t> (i)];
            if (! std::isfinite (a))
                return false;
            const double tol = reltol * std::max (std::abs (a), std::abs (b)) + (i < nn ? vntol : abstol);
            if (std::abs (a - b) > tol)
                converged = false;
            if (i < nn)
                maxStep = std::max (maxStep, std::abs (a - b));
        }

        const double limit = 25.0;
        if (maxStep > limit)
        {
            const double f = limit / maxStep;
            for (int i = 0; i < n; ++i)
                x[static_cast<size_t> (i)] += f * (xNew[static_cast<size_t> (i)] - x[static_cast<size_t> (i)]);
            converged = false;
        }
        else
        {
            x = xNew;
        }

        iterations = it + 1;
        if (converged && it > 0)
            return true;
    }
    return false;
}

int Circuit::nonlinearCount() const
{
    int n = 0;
    for (auto* d : active)
        if (d->isNonlinear()) ++n;
    return n;
}

bool Circuit::hasNonlinearDevices() const
{
    for (auto* d : active)
        if (d->isNonlinear()) return true;
    return false;
}

bool Circuit::rtPrepare (const std::vector<double>& opPoint, double dt)
{
    if (! finalized) finalize();
    const auto n = static_cast<size_t> (numUnknowns());
    if (opPoint.size() != n || dt <= 0.0) return false;
    rtState = SimState();
    rtState.transient = true;
    rtState.dt = dt;
    rtState.t = 0.0;
    rtState.method = Integration::Trapezoidal;
    rtState.tempK = temperatureC + constants::zeroCelsius;
    rtOp.assign (opPoint.begin(), opPoint.end());
    rtX.assign (opPoint.begin(), opPoint.end());
    rtXPrev.assign (opPoint.begin(), opPoint.end());
    rtTrial.assign (n, 0.0);
    rtNew.assign (n, 0.0);
    rtPerm.assign (n, 0);
    stamper.reset (static_cast<int> (n));
    for (auto* d : active)
        d->initTransient (rtX, rtState);
    rtLinear = ! hasNonlinearDevices();
    rtFailures = 0;
    return true;
}

bool Circuit::rtStep (int maxIterations)
{
    const int n = numUnknowns();
    const int nn = numNodes();
    rtState.t += rtState.dt;
    // linear extrapolation predictor: one Newton iteration is usually enough for audio signals
    for (int i = 0; i < n; ++i)
        rtTrial[static_cast<size_t> (i)] = 2.0 * rtX[static_cast<size_t> (i)] - rtXPrev[static_cast<size_t> (i)];

    bool converged = false;
    const int iters = rtLinear ? 1 : std::max (1, maxIterations);
    for (int it = 0; it < iters; ++it)
    {
        stamper.reset (n);
        for (auto* d : active)
            d->stamp (stamper, rtTrial, rtState);
        for (int i = 0; i < nn; ++i)
            stamper.add (i, i, rtState.gmin);
        for (int i = 0; i < n; ++i) rtNew[static_cast<size_t> (i)] = stamper.b[static_cast<size_t> (i)];
        const bool wasLimited = stamper.limited;
        if (! luSolve (stamper.A, rtNew, n, rtPerm))
            break;
        double maxStep = 0.0;
        bool finite = true, small = true;
        for (int i = 0; i < n; ++i)
        {
            const double a = rtNew[static_cast<size_t> (i)], b = rtTrial[static_cast<size_t> (i)];
            if (! std::isfinite (a)) { finite = false; break; }
            const double d = std::abs (a - b);
            const double tol = 1e-5 * std::max (std::abs (a), std::abs (b)) + (i < nn ? 1e-6 : 1e-9);
            if (d > tol) small = false;
            if (i < nn) maxStep = std::max (maxStep, d);
        }
        if (! finite) break;
        const double limit = 25.0;
        const double f = maxStep > limit ? limit / maxStep : 1.0;
        for (int i = 0; i < n; ++i)
            rtTrial[static_cast<size_t> (i)] += f * (rtNew[static_cast<size_t> (i)] - rtTrial[static_cast<size_t> (i)]);
        // Newton converges quadratically from the extrapolated guess: when the first correction is
        // already small (< 10 mV) the remaining error is far below audibility, so one solve is enough
        const bool firstSmall = it == 0 && maxStep < 1e-2;
        if (rtLinear || ((small || firstSmall) && ! wasLimited && f == 1.0)) { converged = true; break; }
    }

    bool finite = true;
    for (int i = 0; i < n && finite; ++i) finite = std::isfinite (rtTrial[static_cast<size_t> (i)]);
    if (! finite)
    {
        // hold the last good state; the time step is still consumed
        ++rtFailures;
        return false;
    }
    if (! converged) ++rtFailures;
    rtXPrev.swap (rtX);
    rtX.swap (rtTrial);
    for (auto* d : active)
        d->accept (rtX, rtState);
    return converged;
}

void Circuit::acceptAll (const std::vector<double>& x, const SimState& s)
{
    for (auto* d : active)
        d->accept (x, s);
}

OpResult Circuit::operatingPoint (SimState s)
{
    if (! finalized) finalize();
    OpResult r;
    s.transient = false;
    s.tempK = temperatureC + constants::zeroCelsius;
    const int n = numUnknowns();
    r.x.assign (static_cast<size_t> (n), 0.0);

    int its = 0;
    std::vector<double> x = r.x;
    if (newton (x, s, maxNewtonIterations, its))
    {
        r.ok = true; r.iterations = its; r.x = x; r.message = "Newton zbieżny";
        return r;
    }

    // source stepping
    x.assign (static_cast<size_t> (n), 0.0);
    bool ok = true;
    int total = 0;
    for (int step = 1; step <= 20 && ok; ++step)
    {
        SimState ss = s;
        ss.sourceFactor = step / 20.0;
        ok = newton (x, ss, maxNewtonIterations, its);
        total += its;
    }
    if (ok)
    {
        r.ok = true; r.iterations = total; r.x = x; r.message = "zbieżny przez stopniowanie źródeł";
        return r;
    }

    // gmin stepping
    x.assign (static_cast<size_t> (n), 0.0);
    ok = true;
    total = 0;
    for (double g = 1e-2; g >= s.gmin * 0.999 && ok; g *= 0.1)
    {
        SimState ss = s;
        ss.gmin = g;
        ok = newton (x, ss, maxNewtonIterations, its);
        total += its;
    }
    if (ok)
    {
        r.ok = true; r.iterations = total; r.x = x; r.message = "zbieżny przez stopniowanie gmin";
        return r;
    }

    r.ok = false;
    r.message = "punkt pracy nie jest zbieżny";
    return r;
}

TranResult Circuit::transient (double tstep, double tstop, double tstart, const std::vector<std::string>& probes, SimState s, double tmax)
{
    TranResult res;
    res.probes = probes;
    res.data.assign (probes.size(), {});

    if (tstep <= 0.0 || tstop <= 0.0)
    {
        res.message = "błędne argumenty .tran";
        return res;
    }

    const OpResult op = operatingPoint (s);
    if (! op.ok)
    {
        res.message = "błąd początkowego punktu pracy: " + op.message;
        return res;
    }

    s.tempK = temperatureC + constants::zeroCelsius;
    s.transient = true;
    s.t = 0.0;
    std::vector<double> x = op.x;
    for (auto* d : active)
        d->initTransient (x, s);

    auto record = [&] (double t)
    {
        if (t + 1e-15 < tstart) return;
        res.time.push_back (t);
        for (size_t p = 0; p < probes.size(); ++p)
            res.data[p].push_back (evalProbe (probes[p], x));
    };
    record (0.0);

    const double hMax = tmax > 0.0 ? std::min (tmax, tstep) : tstep;
    const long long points = static_cast<long long> (std::ceil (tstop / tstep - 1e-9));
    double t = 0.0;
    bool firstStep = true;

    for (long long k = 1; k <= points; ++k)
    {
        const double target = std::min (tstop, static_cast<double> (k) * tstep);
        while (t < target - 1e-15)
        {
            double h = std::min (hMax, target - t);
            bool done = false;
            for (int attempt = 0; attempt < 12 && ! done; ++attempt)
            {
                std::vector<double> trial = x;
                SimState ss = s;
                ss.t = t + h;
                ss.dt = h;
                ss.method = firstStep ? Integration::BackwardEuler : Integration::Trapezoidal;
                int its = 0;
                if (newton (trial, ss, 60, its))
                {
                    x = trial;
                    acceptAll (x, ss);
                    t += h;
                    firstStep = false;
                    done = true;
                }
                else
                {
                    h *= 0.5;
                }
            }
            if (! done)
            {
                res.message = "krok analizy czasowej nieudany przy t=" + formatValue (t);
                res.ok = false;
                return res;
            }
        }
        record (target);
    }

    res.ok = true;
    res.message = "analiza czasowa zakończona";
    return res;
}

AcResult Circuit::ac (int pointsPerDecade, double fstart, double fstop, const std::vector<std::string>& probes, SimState s)
{
    AcResult res;
    res.probes = probes;
    res.data.assign (probes.size(), {});

    const OpResult op = operatingPoint (s);
    if (! op.ok)
    {
        res.message = "błąd punktu pracy: " + op.message;
        return res;
    }
    s.tempK = temperatureC + constants::zeroCelsius;

    const int n = numUnknowns();
    const int nn = numNodes();
    ComplexStamper cs;
    std::vector<int> perm;
    const double decades = std::log10 (fstop / fstart);
    const int total = std::max (2, static_cast<int> (std::ceil (decades * pointsPerDecade)) + 1);

    for (int i = 0; i < total; ++i)
    {
        const double f = fstart * std::pow (10.0, decades * i / (total - 1));
        const double w = constants::twoPi * f;
        cs.reset (n);
        for (auto* d : active)
            d->stampAC (cs, op.x, w, s);
        for (int k = 0; k < nn; ++k)
            cs.add (k, k, s.gmin);
        std::vector<std::complex<double>> xs = cs.b;
        if (! luSolve (cs.A, xs, n, perm))
        {
            res.message = "osobliwa macierz AC przy f=" + formatValue (f);
            return res;
        }
        res.freq.push_back (f);
        for (size_t p = 0; p < probes.size(); ++p)
            res.data[p].push_back (evalProbeAC (probes[p], xs));
    }
    res.ok = true;
    res.message = "analiza AC zakończona";
    return res;
}

namespace
{
    struct ProbeSpec { char kind = 'v'; std::string a, b; bool valid = false; };

    ProbeSpec parseProbe (const std::string& raw)
    {
        ProbeSpec p;
        std::string s;
        for (char c : raw)
            if (! std::isspace (static_cast<unsigned char> (c)))
                s.push_back (static_cast<char> (std::tolower (static_cast<unsigned char> (c))));
        if (s.size() < 4 || s[1] != '(' || s.back() != ')')
        {
            // bare node name means V(node)
            if (! s.empty()) { p.kind = 'v'; p.a = s; p.valid = true; }
            return p;
        }
        p.kind = s[0];
        const std::string inner = s.substr (2, s.size() - 3);
        const auto comma = inner.find (',');
        if (comma == std::string::npos) p.a = inner;
        else { p.a = inner.substr (0, comma); p.b = inner.substr (comma + 1); }
        p.valid = (p.kind == 'v' || p.kind == 'i');
        return p;
    }
}

double Circuit::evalProbe (const std::string& probe, const std::vector<double>& x) const
{
    const ProbeSpec p = parseProbe (probe);
    if (! p.valid) return 0.0;
    if (p.kind == 'i')
    {
        const int k = branchIndexOf (p.a);
        return k >= 0 ? x[static_cast<size_t> (k)] : 0.0;
    }
    const int a = findNode (p.a);
    const int b = p.b.empty() ? kGround : findNode (p.b);
    const double va = a >= 0 ? x[static_cast<size_t> (a)] : 0.0;
    const double vb = b >= 0 ? x[static_cast<size_t> (b)] : 0.0;
    return va - vb;
}

std::complex<double> Circuit::evalProbeAC (const std::string& probe, const std::vector<std::complex<double>>& x) const
{
    const ProbeSpec p = parseProbe (probe);
    if (! p.valid) return {};
    if (p.kind == 'i')
    {
        const int k = branchIndexOf (p.a);
        return k >= 0 ? x[static_cast<size_t> (k)] : std::complex<double>();
    }
    const int a = findNode (p.a);
    const int b = p.b.empty() ? kGround : findNode (p.b);
    const auto va = a >= 0 ? x[static_cast<size_t> (a)] : std::complex<double>();
    const auto vb = b >= 0 ? x[static_cast<size_t> (b)] : std::complex<double>();
    return va - vb;
}

std::string Circuit::operatingPointReport (const OpResult& r, const SimState& sIn) const
{
    SimState s = sIn;
    s.tempK = temperatureC + constants::zeroCelsius;
    std::ostringstream o;
    o << "PUNKT PRACY (" << (r.ok ? "OK" : "BŁĄD") << ", iteracje: " << r.iterations << ", " << r.message << ")\n";
    o << "Temperatura: " << temperatureC << " °C\n\nNapięcia węzłów:\n";
    for (int i = 0; i < numNodes(); ++i)
    {
        const auto& nm = nodeNames[static_cast<size_t> (i)];
        if (! nm.empty() && nm[0] == '#') continue; // internal nodes hidden
        o << "  V(" << nm << ") = " << formatValue (r.x.empty() ? 0.0 : r.x[static_cast<size_t> (i)]) << " V\n";
    }
    o << "\nPrądy gałęzi:\n";
    for (size_t i = 0; i < branchNames.size(); ++i)
    {
        if (branchNames[i].find ('#') != std::string::npos) continue;
        o << "  I(" << branchNames[i] << ") = " << formatValue (r.x.empty() ? 0.0 : r.x[static_cast<size_t> (numNodes()) + i]) << " A\n";
    }
    o << "\nElementy:\n";
    double total = 0.0;
    for (const auto& d : owned)
    {
        if (r.x.empty()) break;
        const std::string info = d->opInfo (r.x, s);
        if (! info.empty()) o << "  " << info << "\n";
        total += d->dissipation (r.x);
    }
    o << "\nCałkowita moc tracona (R, elementy aktywne): " << formatValue (total) << " W\n";
    return o.str();
}

std::string Circuit::toSpice() const
{
    std::ostringstream o;
    o << "* " << (title.empty() ? std::string ("Mateo Engineering Studio Pro circuit") : title) << "\n";
    o << "* exported by Mateo Engineering Studio Pro (tubes/op-amps use built-in X models)\n";
    if (temperatureC != 27.0) o << ".temp " << formatValue (temperatureC) << "\n";
    for (const auto& d : owned)
    {
        const std::string line = d->toSpice (*this);
        if (! line.empty()) o << line << "\n";
    }
    for (const auto& c : commands)
    {
        switch (c.type)
        {
            case AnalysisCommand::Type::Op:   o << ".op\n"; break;
            case AnalysisCommand::Type::Tran: o << ".tran " << formatValue (c.tstep) << " " << formatValue (c.tstop)
                                                << (c.tstart > 0.0 ? " " + formatValue (c.tstart) : std::string()) << "\n"; break;
            case AnalysisCommand::Type::Ac:   o << ".ac dec " << c.pointsPerDecade << " " << formatValue (c.fstart) << " " << formatValue (c.fstop) << "\n"; break;
            case AnalysisCommand::Type::None: break;
        }
    }
    o << ".end\n";
    return o.str();
}

void Circuit::applyTolerances (std::uint64_t seed)
{
    for (auto& d : owned)
    {
        if (d->tolerance <= 0.0) continue;
        Rng rng (hashCombine (seed, hashString (lower (d->name).c_str())));
        d->applyTolerance (rng.truncatedGaussian (3.0) / 3.0);
    }
    finalized = false;
}

} // namespace mateo::circuit
