// Mateo Engineering Studio Pro - Component library for the laboratory solver
// R, C (ESR, leakage, dielectric absorption), L (winding R), K (coupling), V, I,
// D, BJT (NPN/PNP), JFET (N/P), triode (Koren), op-amp macromodel with real supply rails.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "Circuit.h"
#include "DeviceModels.h"
#include <sstream>
#include <iomanip>
#include <cmath>

namespace mateo::circuit
{

std::string formatValue (double v);

struct NodeRef
{
    std::string name;
    int idx = kGround;
    bool fixed = false;

    NodeRef() = default;
    NodeRef (std::string n) : name (std::move (n)) {}
    static NodeRef index (int i) { NodeRef r; r.idx = i; r.fixed = true; return r; }
    void resolve (Circuit& c) { if (! fixed) idx = c.node (name); }
    std::string label (const Circuit& c) const { return idx < 0 ? std::string ("0") : c.nodeName (idx); }
};

//==============================================================================
class CompositeDevice : public Device
{
public:
    using Device::Device;
    void setupNodes (Circuit& c) override
    {
        children.clear();
        build (c);
        for (auto& ch : children) ch->setupNodes (c);
    }
    void setupBranches (Circuit& c) override { for (auto& ch : children) ch->setupBranches (c); }
    void collect (std::vector<Device*>& out) override { for (auto& ch : children) ch->collect (out); }
    void stamp (Stamper&, const std::vector<double>&, const SimState&) override {}
    void stampAC (ComplexStamper&, const std::vector<double>&, double, const SimState&) override {}

protected:
    virtual void build (Circuit& c) = 0;
    template <typename T, typename... Args>
    T* addChild (Args&&... args)
    {
        auto p = std::make_unique<T> (std::forward<Args> (args)...);
        T* raw = p.get();
        children.push_back (std::move (p));
        return raw;
    }
    std::vector<std::unique_ptr<Device>> children;
};

//==============================================================================
class Resistor : public Device
{
public:
    Resistor (std::string n, NodeRef a_, NodeRef b_, double r) : Device (std::move (n)), a (std::move (a_)), b (std::move (b_)), nominal (r), value (r) {}

    void setupNodes (Circuit& c) override { a.resolve (c); b.resolve (c); }
    double rAt (const SimState& s) const { return std::max (1e-9, value * (1.0 + tc1 * (s.tempK - constants::tNominal))); }

    void stamp (Stamper& st, const std::vector<double>&, const SimState& s) override { st.conductance (a.idx, b.idx, 1.0 / rAt (s)); }
    void stampAC (ComplexStamper& st, const std::vector<double>&, double, const SimState& s) override { st.admittance (a.idx, b.idx, 1.0 / rAt (s)); }

    std::string toSpice (const Circuit& c) const override
    {
        std::string s = name + " " + a.label (c) + " " + b.label (c) + " " + formatValue (nominal);
        if (tc1 != 0.0) s += " TC1=" + formatValue (tc1);
        if (tolerance > 0.0) s += " TOL=" + formatValue (tolerance * 100.0) + "%";
        return s;
    }
    double dissipation (const std::vector<double>& x) const override
    {
        const double v = nodeV (x, a.idx) - nodeV (x, b.idx);
        return v * v / value;
    }
    void applyTolerance (double d) override { value = nominal * (1.0 + tolerance * d); }

    NodeRef a, b;
    double nominal, value, tc1 = 0.0;
};

//==============================================================================
class CapacitorCore : public Device
{
public:
    CapacitorCore (std::string n, NodeRef a_, NodeRef b_, double c) : Device (std::move (n)), a (std::move (a_)), b (std::move (b_)), cap (c) {}

    void setupNodes (Circuit& c) override { a.resolve (c); b.resolve (c); }

    void stamp (Stamper& st, const std::vector<double>&, const SimState& s) override
    {
        if (! s.transient || cap <= 0.0)
            return;
        if (s.method == Integration::Trapezoidal)
        {
            geq = 2.0 * cap / s.dt;
            ihist = geq * vPrev + iPrev;
        }
        else
        {
            geq = cap / s.dt;
            ihist = geq * vPrev;
        }
        st.conductance (a.idx, b.idx, geq);
        st.currentAB (a.idx, b.idx, -ihist);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>&, double w, const SimState&) override
    {
        st.admittance (a.idx, b.idx, std::complex<double> (0.0, w * cap));
    }

    void initTransient (const std::vector<double>& x, const SimState&) override
    {
        vPrev = nodeV (x, a.idx) - nodeV (x, b.idx);
        iPrev = 0.0;
        if (hasIC) vPrev = ic;
    }

    void accept (const std::vector<double>& x, const SimState&) override
    {
        const double v = nodeV (x, a.idx) - nodeV (x, b.idx);
        iPrev = geq * v - ihist;
        vPrev = v;
    }

    NodeRef a, b;
    double cap;
    double vPrev = 0.0, iPrev = 0.0, geq = 0.0, ihist = 0.0;
    bool hasIC = false;
    double ic = 0.0;
};

// User-facing capacitor: ideal C + optional ESR, leakage and dielectric absorption network
class Capacitor : public CompositeDevice
{
public:
    Capacitor (std::string n, NodeRef a_, NodeRef b_, double c) : CompositeDevice (std::move (n)), a (std::move (a_)), b (std::move (b_)), nominal (c), value (c) {}

    void build (Circuit& c) override
    {
        a.resolve (c); b.resolve (c);
        int top = a.idx;
        if (esr > 0.0)
        {
            top = c.internalNode (name + "_esr");
            addChild<Resistor> (name + "#esr", NodeRef::index (a.idx), NodeRef::index (top), esr);
        }
        core = addChild<CapacitorCore> (name + "#c", NodeRef::index (top), NodeRef::index (b.idx), value);
        core->hasIC = hasIC; core->ic = ic;
        if (rleak > 0.0)
            addChild<Resistor> (name + "#leak", NodeRef::index (a.idx), NodeRef::index (b.idx), rleak);
        if (da > 0.0)
        {
            // two-branch dielectric absorption network (fast and slow relaxation)
            const double taus[2] = { 0.05, 2.0 };
            for (int i = 0; i < 2; ++i)
            {
                const double cda = 0.5 * da * value;
                const double rda = taus[i] / cda;
                const int dn = c.internalNode (name + "_da" + std::to_string (i));
                addChild<Resistor> (name + "#rda" + std::to_string (i), NodeRef::index (top), NodeRef::index (dn), rda);
                addChild<CapacitorCore> (name + "#cda" + std::to_string (i), NodeRef::index (dn), NodeRef::index (b.idx), cda);
            }
        }
    }

    std::string toSpice (const Circuit& c) const override
    {
        std::string s = name + " " + a.label (c) + " " + b.label (c) + " " + formatValue (nominal);
        if (esr > 0.0)   s += " ESR=" + formatValue (esr);
        if (rleak > 0.0) s += " RLEAK=" + formatValue (rleak);
        if (da > 0.0)    s += " DA=" + formatValue (da);
        if (tolerance > 0.0) s += " TOL=" + formatValue (tolerance * 100.0) + "%";
        if (hasIC)       s += " IC=" + formatValue (ic);
        return s;
    }
    void applyTolerance (double d) override { value = nominal * (1.0 + tolerance * d); }

    NodeRef a, b;
    double nominal, value;
    double esr = 0.0, rleak = 0.0, da = 0.0;
    bool hasIC = false;
    double ic = 0.0;
    CapacitorCore* core = nullptr;
};

//==============================================================================
class Inductor : public Device
{
public:
    Inductor (std::string n, NodeRef a_, NodeRef b_, double l) : Device (std::move (n)), a (std::move (a_)), b (std::move (b_)), ind (l) {}

    void setupNodes (Circuit& c) override { a.resolve (c); b.resolve (c); }
    void setupBranches (Circuit& c) override { k = c.allocateBranch (name); }

    void stamp (Stamper& st, const std::vector<double>&, const SimState& s) override
    {
        st.add (a.idx, k, 1.0); st.add (b.idx, k, -1.0);
        st.add (k, a.idx, 1.0); st.add (k, b.idx, -1.0);
        if (! s.transient)
        {
            st.add (k, k, -rser);
            return;
        }
        if (s.method == Integration::Trapezoidal)
        {
            const double z = 2.0 * ind / s.dt;
            st.add (k, k, -(rser + z));
            st.rhs (k, -z * iPrev - vLPrev);
        }
        else
        {
            const double z = ind / s.dt;
            st.add (k, k, -(rser + z));
            st.rhs (k, -z * iPrev);
        }
    }

    void stampAC (ComplexStamper& st, const std::vector<double>&, double w, const SimState&) override
    {
        st.add (a.idx, k, 1.0); st.add (b.idx, k, -1.0);
        st.add (k, a.idx, 1.0); st.add (k, b.idx, -1.0);
        st.add (k, k, -std::complex<double> (rser, w * ind));
    }

    void initTransient (const std::vector<double>& x, const SimState&) override
    {
        iPrev = x[static_cast<size_t> (k)];
        vLPrev = 0.0;
    }

    void accept (const std::vector<double>& x, const SimState&) override
    {
        const double i = x[static_cast<size_t> (k)];
        vLPrev = (nodeV (x, a.idx) - nodeV (x, b.idx)) - rser * i;
        iPrev = i;
    }

    std::string toSpice (const Circuit& c) const override
    {
        std::string s = name + " " + a.label (c) + " " + b.label (c) + " " + formatValue (ind);
        if (rser > 0.0) s += " R=" + formatValue (rser);
        return s;
    }

    NodeRef a, b;
    double ind, rser = 0.0;
    int k = -1;
    double iPrev = 0.0, vLPrev = 0.0;
};

class Coupling : public Device
{
public:
    Coupling (std::string n, std::string l1n, std::string l2n, double kk) : Device (std::move (n)), l1Name (std::move (l1n)), l2Name (std::move (l2n)), kc (kk) {}

    void setupNodes (Circuit& c) override
    {
        l1 = dynamic_cast<Inductor*> (c.find (l1Name));
        l2 = dynamic_cast<Inductor*> (c.find (l2Name));
    }

    double mutual() const { return (l1 && l2) ? kc * std::sqrt (l1->ind * l2->ind) : 0.0; }

    void stamp (Stamper& st, const std::vector<double>&, const SimState& s) override
    {
        if (! l1 || ! l2 || ! s.transient) return;
        const double z = (s.method == Integration::Trapezoidal ? 2.0 : 1.0) * mutual() / s.dt;
        st.add (l1->k, l2->k, -z); st.rhs (l1->k, -z * l2->iPrev);
        st.add (l2->k, l1->k, -z); st.rhs (l2->k, -z * l1->iPrev);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>&, double w, const SimState&) override
    {
        if (! l1 || ! l2) return;
        const std::complex<double> z (0.0, w * mutual());
        st.add (l1->k, l2->k, -z);
        st.add (l2->k, l1->k, -z);
    }

    std::string toSpice (const Circuit&) const override { return name + " " + l1Name + " " + l2Name + " " + formatValue (kc); }

    std::string l1Name, l2Name;
    double kc;
    Inductor* l1 = nullptr;
    Inductor* l2 = nullptr;
};

//==============================================================================
struct Waveform
{
    enum class Type { DC, Sin, Pulse, Custom } type = Type::DC;
    double dc = 0.0;
    bool hasDC = false;
    double p[7] {}; // SIN: vo va freq td theta phase ; PULSE: v1 v2 td tr tf pw per
    std::function<double (double)> custom;

    double at (double t) const
    {
        switch (type)
        {
            case Type::DC: return dc;
            case Type::Sin:
            {
                const double vo = p[0], va = p[1], f = p[2], td = p[3], th = p[4], ph = p[5] * constants::pi / 180.0;
                if (t < td) return vo + va * std::sin (ph);
                const double tt = t - td;
                return vo + va * std::exp (-th * tt) * std::sin (constants::twoPi * f * tt + ph);
            }
            case Type::Pulse:
            {
                const double v1 = p[0], v2 = p[1], td = p[2], tr = std::max (p[3], 1e-12), tf = std::max (p[4], 1e-12), pw = p[5], per = p[6];
                if (t < td) return v1;
                double tt = t - td;
                if (per > 0.0) tt = std::fmod (tt, per);
                if (tt < tr) return v1 + (v2 - v1) * tt / tr;
                if (tt < tr + pw) return v2;
                if (tt < tr + pw + tf) return v2 + (v1 - v2) * (tt - tr - pw) / tf;
                return v1;
            }
            case Type::Custom: return custom ? custom (t) : 0.0;
        }
        return 0.0;
    }

    double dcValue() const
    {
        if (hasDC) return dc;
        if (type == Type::Sin) return p[0];
        return at (0.0);
    }

    std::string toSpice() const
    {
        std::ostringstream o;
        switch (type)
        {
            case Type::DC: o << "DC " << formatValue (dc); break;
            case Type::Sin: o << "SIN(" << formatValue (p[0]) << " " << formatValue (p[1]) << " " << formatValue (p[2]) << " "
                              << formatValue (p[3]) << " " << formatValue (p[4]) << " " << formatValue (p[5]) << ")"; break;
            case Type::Pulse: o << "PULSE(";
                for (int i = 0; i < 7; ++i) o << formatValue (p[i]) << (i < 6 ? " " : ")");
                break;
            case Type::Custom: o << "DC 0 * custom waveform"; break;
        }
        return o.str();
    }
};

class VoltageSource : public Device
{
public:
    VoltageSource (std::string n, NodeRef p_, NodeRef n_, Waveform w) : Device (std::move (n)), p (std::move (p_)), m (std::move (n_)), wave (std::move (w)) {}

    void setupNodes (Circuit& c) override { p.resolve (c); m.resolve (c); }
    void setupBranches (Circuit& c) override { k = c.allocateBranch (name); }

    void stamp (Stamper& st, const std::vector<double>&, const SimState& s) override
    {
        st.add (p.idx, k, 1.0); st.add (m.idx, k, -1.0);
        st.add (k, p.idx, 1.0); st.add (k, m.idx, -1.0);
        const double v = s.transient ? wave.at (s.t) : wave.dcValue();
        st.rhs (k, v * s.sourceFactor);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>&, double, const SimState&) override
    {
        st.add (p.idx, k, 1.0); st.add (m.idx, k, -1.0);
        st.add (k, p.idx, 1.0); st.add (k, m.idx, -1.0);
        st.rhs (k, std::polar (acMag, acPhaseDeg * constants::pi / 180.0));
    }

    std::string toSpice (const Circuit& c) const override
    {
        std::string s = name + " " + p.label (c) + " " + m.label (c) + " " + wave.toSpice();
        if (wave.hasDC && wave.type != Waveform::Type::DC) s += " DC " + formatValue (wave.dc);
        if (acMag != 0.0) s += " AC " + formatValue (acMag) + (acPhaseDeg != 0.0 ? " " + formatValue (acPhaseDeg) : std::string());
        return s;
    }

    NodeRef p, m;
    Waveform wave;
    double acMag = 0.0, acPhaseDeg = 0.0;
    int k = -1;
};

class CurrentSource : public Device
{
public:
    CurrentSource (std::string n, NodeRef p_, NodeRef n_, Waveform w) : Device (std::move (n)), p (std::move (p_)), m (std::move (n_)), wave (std::move (w)) {}

    void setupNodes (Circuit& c) override { p.resolve (c); m.resolve (c); }

    void stamp (Stamper& st, const std::vector<double>&, const SimState& s) override
    {
        const double i = (s.transient ? wave.at (s.t) : wave.dcValue()) * s.sourceFactor;
        st.currentAB (p.idx, m.idx, i);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>&, double, const SimState&) override
    {
        const auto i = std::polar (acMag, acPhaseDeg * constants::pi / 180.0);
        st.rhs (p.idx, -i); st.rhs (m.idx, i);
    }

    std::string toSpice (const Circuit& c) const override
    {
        std::string s = name + " " + p.label (c) + " " + m.label (c) + " " + wave.toSpice();
        if (acMag != 0.0) s += " AC " + formatValue (acMag);
        return s;
    }

    NodeRef p, m;
    Waveform wave;
    double acMag = 0.0, acPhaseDeg = 0.0;
};

//==============================================================================
class DiodeCore : public Device
{
public:
    DiodeCore (std::string n, NodeRef a_, NodeRef k_, double is_, double n_) : Device (std::move (n)), a (std::move (a_)), k (std::move (k_)), is (is_), nEm (n_) {}

    void setupNodes (Circuit& c) override { a.resolve (c); k.resolve (c); }
    bool isNonlinear() const override { return true; }

    void stamp (Stamper& st, const std::vector<double>& x, const SimState& s) override
    {
        const double vt = thermalVoltage (s.tempK);
        const double vReq = nodeV (x, a.idx) - nodeV (x, k.idx);
        const double v = pnjlim (vReq, vLast, nEm * vt, criticalVoltage (nEm * vt, is));
        st.markLimited (vReq, v);
        vLast = v;
        const auto e = models::evalDiode (is, nEm, vt, v);
        const double g = e.g + s.gmin;
        const double i = e.i + s.gmin * v;
        st.conductance (a.idx, k.idx, g);
        st.currentAB (a.idx, k.idx, i - g * v);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>& x, double, const SimState& s) override
    {
        const double v = nodeV (x, a.idx) - nodeV (x, k.idx);
        st.admittance (a.idx, k.idx, models::evalDiode (is, nEm, thermalVoltage (s.tempK), v).g + s.gmin);
    }

    NodeRef a, k;
    double is, nEm;
    double vLast = 0.0;
};

class Diode : public CompositeDevice
{
public:
    Diode (std::string n, NodeRef a_, NodeRef k_) : CompositeDevice (std::move (n)), a (std::move (a_)), k (std::move (k_)) {}

    void build (Circuit& c) override
    {
        a.resolve (c); k.resolve (c);
        int an = a.idx;
        if (rs > 0.0)
        {
            an = c.internalNode (name + "_rs");
            addChild<Resistor> (name + "#rs", NodeRef::index (a.idx), NodeRef::index (an), rs);
        }
        core = addChild<DiodeCore> (name + "#j", NodeRef::index (an), NodeRef::index (k.idx), is, nEm);
        if (cjo > 0.0)
            addChild<CapacitorCore> (name + "#cj", NodeRef::index (an), NodeRef::index (k.idx), cjo);
    }

    std::string toSpice (const Circuit& c) const override
    {
        const std::string mdl = modelName.empty() ? name + "_MDL" : modelName;
        return name + " " + a.label (c) + " " + k.label (c) + " " + mdl + "\n.model " + mdl + " D(IS=" + formatValue (is) + " N=" + formatValue (nEm)
               + " RS=" + formatValue (rs) + " CJO=" + formatValue (cjo) + ")";
    }

    std::string opInfo (const std::vector<double>& x, const SimState& s) const override
    {
        const double v = nodeV (x, core->a.idx) - nodeV (x, k.idx);
        const auto e = models::evalDiode (is, nEm, thermalVoltage (s.tempK), v);
        std::ostringstream o;
        o << name << ": Vd=" << formatValue (v) << "V Id=" << formatValue (e.i) << "A gd=" << formatValue (e.g) << "S";
        return o.str();
    }

    NodeRef a, k;
    std::string modelName;
    double is = 2.52e-9, nEm = 1.752, rs = 0.568, cjo = 4e-12;
    DiodeCore* core = nullptr;
};

//==============================================================================
class BjtCore : public Device
{
public:
    BjtCore (std::string n, NodeRef c_, NodeRef b_, NodeRef e_, models::BjtParams p) : Device (std::move (n)), c (std::move (c_)), b (std::move (b_)), e (std::move (e_)), prm (std::move (p)) {}

    void setupNodes (Circuit& cc) override { c.resolve (cc); b.resolve (cc); e.resolve (cc); }
    bool isNonlinear() const override { return true; }

    struct Lin
    {
        models::BjtEval ev;
        double vbe = 0.0, vbc = 0.0, pol = 1.0;
    };

    Lin linearize (const std::vector<double>& x, const SimState& s, bool limit, Stamper* st = nullptr)
    {
        Lin l;
        l.pol = prm.pnp ? -1.0 : 1.0;
        const double vb = nodeV (x, b.idx), vc = nodeV (x, c.idx), ve = nodeV (x, e.idx);
        double vbe = l.pol * (vb - ve), vbc = l.pol * (vb - vc);
        if (limit)
        {
            const double vt = thermalVoltage (s.tempK);
            const double is = models::bjtIsAtTemp (prm, s.tempK);
            const double vbeReq = vbe, vbcReq = vbc;
            vbe = pnjlim (vbe, vbeLast, prm.nf * vt, criticalVoltage (prm.nf * vt, is));
            vbc = pnjlim (vbc, vbcLast, prm.nr * vt, criticalVoltage (prm.nr * vt, is));
            if (st != nullptr) { st->markLimited (vbeReq, vbe); st->markLimited (vbcReq, vbc); }
            vbeLast = vbe; vbcLast = vbc;
        }
        l.vbe = vbe; l.vbc = vbc;
        l.ev = models::evalBjt (prm, vbe, vbc, s.tempK);
        return l;
    }

    // stamp one terminal current I(vbe, vbc) leaving node 'row'
    static void stampTerminal (Stamper& st, int row, double pol, double i0, double gbe, double gbc, double vbe0, double vbc0, int nb, int ne, int nc)
    {
        st.rhs (row, -pol * (i0 - gbe * vbe0 - gbc * vbc0));
        st.add (row, nb, gbe + gbc);
        st.add (row, ne, -gbe);
        st.add (row, nc, -gbc);
    }

    void stamp (Stamper& st, const std::vector<double>& x, const SimState& s) override
    {
        const Lin l = linearize (x, s, true, &st);
        const auto& v = l.ev;
        // collector
        stampTerminal (st, c.idx, l.pol, v.ic, v.dIcdVbe, v.dIcdVbc, l.vbe, l.vbc, b.idx, e.idx, c.idx);
        // base
        stampTerminal (st, b.idx, l.pol, v.ib, v.dIbdVbe, v.dIbdVbc, l.vbe, l.vbc, b.idx, e.idx, c.idx);
        // emitter = -(collector + base)
        stampTerminal (st, e.idx, l.pol, -(v.ic + v.ib), -(v.dIcdVbe + v.dIbdVbe), -(v.dIcdVbc + v.dIbdVbc), l.vbe, l.vbc, b.idx, e.idx, c.idx);
        st.conductance (b.idx, e.idx, s.gmin);
        st.conductance (b.idx, c.idx, s.gmin);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>& x, double, const SimState& s) override
    {
        const Lin l = linearize (x, s, false);
        const auto& v = l.ev;
        auto put = [&] (int row, double gbe, double gbc)
        {
            st.add (row, b.idx, gbe + gbc);
            st.add (row, e.idx, -gbe);
            st.add (row, c.idx, -gbc);
        };
        put (c.idx, v.dIcdVbe, v.dIcdVbc);
        put (b.idx, v.dIbdVbe, v.dIbdVbc);
        put (e.idx, -(v.dIcdVbe + v.dIbdVbe), -(v.dIcdVbc + v.dIbdVbc));
        st.admittance (b.idx, e.idx, s.gmin);
        st.admittance (b.idx, c.idx, s.gmin);
    }

    NodeRef c, b, e;
    models::BjtParams prm;
    double vbeLast = 0.6, vbcLast = 0.0;
};

class Bjt : public CompositeDevice
{
public:
    Bjt (std::string n, NodeRef c_, NodeRef b_, NodeRef e_, models::BjtParams p) : CompositeDevice (std::move (n)), c (std::move (c_)), b (std::move (b_)), e (std::move (e_)), prm (std::move (p)) {}

    void build (Circuit& cc) override
    {
        c.resolve (cc); b.resolve (cc); e.resolve (cc);
        core = addChild<BjtCore> (name + "#q", NodeRef::index (c.idx), NodeRef::index (b.idx), NodeRef::index (e.idx), prm);
        if (prm.cje > 0.0) addChild<CapacitorCore> (name + "#cbe", NodeRef::index (b.idx), NodeRef::index (e.idx), prm.cje);
        if (prm.cjc > 0.0) addChild<CapacitorCore> (name + "#cbc", NodeRef::index (b.idx), NodeRef::index (c.idx), prm.cjc);
    }

    std::string toSpice (const Circuit& cc) const override
    {
        const std::string mdl = modelName.empty() ? name + "_MDL" : modelName;
        std::ostringstream o;
        o << name << " " << c.label (cc) << " " << b.label (cc) << " " << e.label (cc) << " " << mdl << "\n.model " << mdl
          << (prm.pnp ? " PNP(" : " NPN(") << "IS=" << formatValue (prm.is) << " BF=" << formatValue (prm.bf) << " BR=" << formatValue (prm.br)
          << " NF=" << formatValue (prm.nf) << " VAF=" << formatValue (prm.vaf) << " CJE=" << formatValue (prm.cje) << " CJC=" << formatValue (prm.cjc) << ")";
        return o.str();
    }

    std::string opInfo (const std::vector<double>& x, const SimState& s) const override
    {
        const double pol = prm.pnp ? -1.0 : 1.0;
        const double vb = nodeV (x, b.idx), vc = nodeV (x, c.idx), ve = nodeV (x, e.idx);
        const auto ev = models::evalBjt (prm, pol * (vb - ve), pol * (vb - vc), s.tempK);
        std::ostringstream o;
        o << name << (prm.pnp ? " (PNP)" : " (NPN)") << ": Ic=" << formatValue (pol * ev.ic) << "A Ib=" << formatValue (pol * ev.ib)
          << "A Vce=" << formatValue (vc - ve) << "V Vbe=" << formatValue (vb - ve) << "V gm=" << formatValue (ev.dIcdVbe)
          << "S Pd=" << formatValue (dissipation (x)) << "W";
        return o.str();
    }

    double dissipation (const std::vector<double>& x) const override
    {
        const double pol = prm.pnp ? -1.0 : 1.0;
        const double vb = nodeV (x, b.idx), vc = nodeV (x, c.idx), ve = nodeV (x, e.idx);
        const auto ev = models::evalBjt (prm, pol * (vb - ve), pol * (vb - vc), constants::tNominal);
        return std::abs ((vc - ve) * pol * ev.ic) + std::abs ((vb - ve) * pol * ev.ib);
    }

    NodeRef c, b, e;
    models::BjtParams prm;
    std::string modelName;
    BjtCore* core = nullptr;
};

//==============================================================================
class JfetCore : public Device
{
public:
    JfetCore (std::string n, NodeRef d_, NodeRef g_, NodeRef s_, models::JfetParams p) : Device (std::move (n)), d (std::move (d_)), g (std::move (g_)), s (std::move (s_)), prm (std::move (p)) {}
    void setupNodes (Circuit& c) override { d.resolve (c); g.resolve (c); s.resolve (c); }
    bool isNonlinear() const override { return true; }

    void stamp (Stamper& st, const std::vector<double>& x, const SimState& ss) override
    {
        const double pol = prm.pchannel ? -1.0 : 1.0;
        double vgs = pol * (nodeV (x, g.idx) - nodeV (x, s.idx));
        double vds = pol * (nodeV (x, d.idx) - nodeV (x, s.idx));
        const double vgsReq = vgs, vdsReq = vds;
        vgs = vgsLast + clampd (vgs - vgsLast, -0.5, 0.5);
        vds = vdsLast + clampd (vds - vdsLast, -5.0, 5.0);
        st.markLimited (vgsReq, vgs); st.markLimited (vdsReq, vds);
        vgsLast = vgs; vdsLast = vds;
        const auto ev = models::evalJfet (prm, vgs, vds);
        const double gm = ev.dIddVgs, gds = ev.dIddVds;
        const double c0 = pol * (ev.id - gm * vgs - gds * vds);
        // drain current leaves drain node, enters source node
        st.rhs (d.idx, -c0); st.rhs (s.idx, c0);
        st.add (d.idx, g.idx, gm);  st.add (d.idx, d.idx, gds); st.add (d.idx, s.idx, -(gm + gds));
        st.add (s.idx, g.idx, -gm); st.add (s.idx, d.idx, -gds); st.add (s.idx, s.idx, gm + gds);
        st.conductance (d.idx, s.idx, ss.gmin);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>& x, double, const SimState& ss) override
    {
        const double pol = prm.pchannel ? -1.0 : 1.0;
        const auto ev = models::evalJfet (prm, pol * (nodeV (x, g.idx) - nodeV (x, s.idx)), pol * (nodeV (x, d.idx) - nodeV (x, s.idx)));
        const double gm = ev.dIddVgs, gds = ev.dIddVds;
        st.add (d.idx, g.idx, gm);  st.add (d.idx, d.idx, gds); st.add (d.idx, s.idx, -(gm + gds));
        st.add (s.idx, g.idx, -gm); st.add (s.idx, d.idx, -gds); st.add (s.idx, s.idx, gm + gds);
        st.admittance (d.idx, s.idx, ss.gmin);
    }

    NodeRef d, g, s;
    models::JfetParams prm;
    double vgsLast = 0.0, vdsLast = 0.0;
};

class Jfet : public CompositeDevice
{
public:
    Jfet (std::string n, NodeRef d_, NodeRef g_, NodeRef s_, models::JfetParams p) : CompositeDevice (std::move (n)), d (std::move (d_)), g (std::move (g_)), s (std::move (s_)), prm (std::move (p)) {}

    void build (Circuit& c) override
    {
        d.resolve (c); g.resolve (c); s.resolve (c);
        core = addChild<JfetCore> (name + "#ch", NodeRef::index (d.idx), NodeRef::index (g.idx), NodeRef::index (s.idx), prm);
        const bool p = prm.pchannel;
        // gate junction diodes (anode = gate for N-channel)
        addChild<DiodeCore> (name + "#dgs", NodeRef::index (p ? s.idx : g.idx), NodeRef::index (p ? g.idx : s.idx), prm.is, 1.0);
        addChild<DiodeCore> (name + "#dgd", NodeRef::index (p ? d.idx : g.idx), NodeRef::index (p ? g.idx : d.idx), prm.is, 1.0);
        if (prm.cgs > 0.0) addChild<CapacitorCore> (name + "#cgs", NodeRef::index (g.idx), NodeRef::index (s.idx), prm.cgs);
        if (prm.cgd > 0.0) addChild<CapacitorCore> (name + "#cgd", NodeRef::index (g.idx), NodeRef::index (d.idx), prm.cgd);
    }

    std::string toSpice (const Circuit& c) const override
    {
        const std::string mdl = modelName.empty() ? name + "_MDL" : modelName;
        std::ostringstream o;
        o << name << " " << d.label (c) << " " << g.label (c) << " " << s.label (c) << " " << mdl << "\n.model " << mdl << (prm.pchannel ? " PJF(" : " NJF(")
          << "VTO=" << formatValue (prm.vto) << " BETA=" << formatValue (prm.beta) << " LAMBDA=" << formatValue (prm.lambda) << " IS=" << formatValue (prm.is) << ")";
        return o.str();
    }

    std::string opInfo (const std::vector<double>& x, const SimState&) const override
    {
        const double pol = prm.pchannel ? -1.0 : 1.0;
        const double vgs = nodeV (x, g.idx) - nodeV (x, s.idx), vds = nodeV (x, d.idx) - nodeV (x, s.idx);
        const auto ev = models::evalJfet (prm, pol * vgs, pol * vds);
        std::ostringstream o;
        o << name << ": Id=" << formatValue (pol * ev.id) << "A Vgs=" << formatValue (vgs) << "V Vds=" << formatValue (vds) << "V gm=" << formatValue (ev.dIddVgs) << "S";
        return o.str();
    }

    NodeRef d, g, s;
    models::JfetParams prm;
    std::string modelName;
    JfetCore* core = nullptr;
};

//==============================================================================
// MOSFET - SPICE level 1 (Shichman-Hodges). Same channel equations as the JFET core with
// beta = KP/2 * W/L and an insulated gate (no gate diodes). Bulk is tied to the source.
class Mosfet : public CompositeDevice
{
public:
    Mosfet (std::string n, NodeRef d_, NodeRef g_, NodeRef s_, bool pmos_, double vto_, double kp_, double lambda_, double w_, double l_)
        : CompositeDevice (std::move (n)), d (std::move (d_)), g (std::move (g_)), s (std::move (s_)), pmos (pmos_), vto (vto_), kp (kp_), lambda (lambda_), w (w_), l (l_) {}

    void build (Circuit& c) override
    {
        d.resolve (c); g.resolve (c); s.resolve (c);
        models::JfetParams p;
        p.pchannel = pmos;
        p.vto = pmos ? std::abs (vto) : vto;   // model polarity: threshold as seen by an N device
        p.beta = 0.5 * kp * w / l;
        p.lambda = lambda;
        p.name = modelName;
        core = addChild<JfetCore> (name + "#ch", NodeRef::index (d.idx), NodeRef::index (g.idx), NodeRef::index (s.idx), p);
        if (cgs > 0.0) addChild<CapacitorCore> (name + "#cgs", NodeRef::index (g.idx), NodeRef::index (s.idx), cgs);
        if (cgd > 0.0) addChild<CapacitorCore> (name + "#cgd", NodeRef::index (g.idx), NodeRef::index (d.idx), cgd);
    }

    std::string toSpice (const Circuit& c) const override
    {
        const std::string mdl = modelName.empty() ? name + "_MDL" : modelName;
        std::ostringstream o;
        o << name << " " << d.label (c) << " " << g.label (c) << " " << s.label (c) << " " << s.label (c) << " " << mdl
          << " W=" << formatValue (w) << " L=" << formatValue (l) << "\n.model " << mdl << (pmos ? " PMOS(" : " NMOS(")
          << "VTO=" << formatValue (vto) << " KP=" << formatValue (kp) << " LAMBDA=" << formatValue (lambda) << ")";
        return o.str();
    }

    std::string opInfo (const std::vector<double>& x, const SimState&) const override
    {
        if (core == nullptr) return {};
        const double pol = pmos ? -1.0 : 1.0;
        const double vgs = nodeV (x, g.idx) - nodeV (x, s.idx), vds = nodeV (x, d.idx) - nodeV (x, s.idx);
        const auto ev = models::evalJfet (core->prm, pol * vgs, pol * vds);
        std::ostringstream o;
        o << name << (pmos ? " (PMOS)" : " (NMOS)") << ": Id=" << formatValue (pol * ev.id) << "A Vgs=" << formatValue (vgs) << "V Vds=" << formatValue (vds)
          << "V gm=" << formatValue (ev.dIddVgs) << "S";
        return o.str();
    }

    NodeRef d, g, s;
    bool pmos = false;
    double vto = 1.0, kp = 2e-5, lambda = 0.0, w = 1e-4, l = 1e-6;
    double cgs = 0.0, cgd = 0.0;
    std::string modelName;
    JfetCore* core = nullptr;
};

//==============================================================================
class TriodeCore : public Device
{
public:
    TriodeCore (std::string n, NodeRef p_, NodeRef g_, NodeRef k_, models::TriodeParams pr) : Device (std::move (n)), p (std::move (p_)), g (std::move (g_)), k (std::move (k_)), prm (std::move (pr)) {}

    void setupNodes (Circuit& c) override { p.resolve (c); g.resolve (c); k.resolve (c); }
    bool isNonlinear() const override { return true; }

    void stamp (Stamper& st, const std::vector<double>& x, const SimState& s) override
    {
        double vpk = nodeV (x, p.idx) - nodeV (x, k.idx);
        double vgk = nodeV (x, g.idx) - nodeV (x, k.idx);
        const double vpkReq = vpk, vgkReq = vgk;
        vpk = vpkLast + clampd (vpk - vpkLast, -40.0, 40.0);
        vgk = vgkLast + clampd (vgk - vgkLast, -2.0, 2.0);
        st.markLimited (vpkReq, vpk); st.markLimited (vgkReq, vgk);
        vpkLast = vpk; vgkLast = vgk;
        const auto ev = models::evalTriode (prm, vpk, vgk, emission);

        // plate current: leaves plate, enters cathode
        const double cp = ev.ip - ev.dIpdVpk * vpk - ev.dIpdVgk * vgk;
        st.rhs (p.idx, -cp); st.rhs (k.idx, cp);
        st.add (p.idx, p.idx, ev.dIpdVpk); st.add (p.idx, g.idx, ev.dIpdVgk); st.add (p.idx, k.idx, -(ev.dIpdVpk + ev.dIpdVgk));
        st.add (k.idx, p.idx, -ev.dIpdVpk); st.add (k.idx, g.idx, -ev.dIpdVgk); st.add (k.idx, k.idx, ev.dIpdVpk + ev.dIpdVgk);

        // grid current: leaves grid, enters cathode
        const double cg = ev.ig - ev.dIgdVgk * vgk;
        st.rhs (g.idx, -cg); st.rhs (k.idx, cg);
        st.add (g.idx, g.idx, ev.dIgdVgk); st.add (g.idx, k.idx, -ev.dIgdVgk);
        st.add (k.idx, g.idx, -ev.dIgdVgk); st.add (k.idx, k.idx, ev.dIgdVgk);

        st.conductance (p.idx, k.idx, s.gmin);
        st.conductance (g.idx, k.idx, s.gmin);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>& x, double, const SimState& s) override
    {
        const double vpk = nodeV (x, p.idx) - nodeV (x, k.idx);
        const double vgk = nodeV (x, g.idx) - nodeV (x, k.idx);
        const auto ev = models::evalTriode (prm, vpk, vgk, emission);
        st.add (p.idx, p.idx, ev.dIpdVpk); st.add (p.idx, g.idx, ev.dIpdVgk); st.add (p.idx, k.idx, -(ev.dIpdVpk + ev.dIpdVgk));
        st.add (k.idx, p.idx, -ev.dIpdVpk); st.add (k.idx, g.idx, -ev.dIpdVgk); st.add (k.idx, k.idx, ev.dIpdVpk + ev.dIpdVgk);
        st.add (g.idx, g.idx, ev.dIgdVgk); st.add (g.idx, k.idx, -ev.dIgdVgk);
        st.add (k.idx, g.idx, -ev.dIgdVgk); st.add (k.idx, k.idx, ev.dIgdVgk);
        st.admittance (p.idx, k.idx, s.gmin);
        st.admittance (g.idx, k.idx, s.gmin);
    }

    NodeRef p, g, k;
    models::TriodeParams prm;
    double emission = 1.0;
    double vpkLast = 0.0, vgkLast = 0.0;
};

class Triode : public CompositeDevice
{
public:
    Triode (std::string n, NodeRef p_, NodeRef g_, NodeRef k_, models::TriodeParams pr) : CompositeDevice (std::move (n)), p (std::move (p_)), g (std::move (g_)), k (std::move (k_)), prm (std::move (pr)) {}

    void build (Circuit& c) override
    {
        p.resolve (c); g.resolve (c); k.resolve (c);
        core = addChild<TriodeCore> (name + "#t", NodeRef::index (p.idx), NodeRef::index (g.idx), NodeRef::index (k.idx), prm);
        core->emission = emission;
        addChild<CapacitorCore> (name + "#cgk", NodeRef::index (g.idx), NodeRef::index (k.idx), prm.cgk);
        addChild<CapacitorCore> (name + "#cgp", NodeRef::index (g.idx), NodeRef::index (p.idx), prm.cgp);
        addChild<CapacitorCore> (name + "#cpk", NodeRef::index (p.idx), NodeRef::index (k.idx), prm.cpk);
    }

    std::string toSpice (const Circuit& c) const override
    {
        std::ostringstream o;
        o << name << " " << p.label (c) << " " << g.label (c) << " " << k.label (c) << " " << prm.name;
        if (emission != 1.0) o << " EMISSION=" << formatValue (emission);
        return o.str();
    }

    std::string opInfo (const std::vector<double>& x, const SimState&) const override
    {
        const double vpk = nodeV (x, p.idx) - nodeV (x, k.idx), vgk = nodeV (x, g.idx) - nodeV (x, k.idx);
        const auto ev = models::evalTriode (prm, vpk, vgk, emission);
        std::ostringstream o;
        o << name << " (" << prm.name << "): Ip=" << formatValue (ev.ip) << "A Vpk=" << formatValue (vpk) << "V Vgk=" << formatValue (vgk)
          << "V gm=" << formatValue (ev.dIpdVgk) << "S rp=" << formatValue (ev.dIpdVpk > 0 ? 1.0 / ev.dIpdVpk : 0.0)
          << "ohm mu=" << formatValue (ev.dIpdVpk > 0 ? ev.dIpdVgk / ev.dIpdVpk : 0.0) << " Pd=" << formatValue (vpk * ev.ip) << "W";
        return o.str();
    }

    double dissipation (const std::vector<double>& x) const override
    {
        const double vpk = nodeV (x, p.idx) - nodeV (x, k.idx), vgk = nodeV (x, g.idx) - nodeV (x, k.idx);
        return vpk * models::evalTriode (prm, vpk, vgk, emission).ip;
    }

    NodeRef p, g, k;
    models::TriodeParams prm;
    double emission = 1.0;
    TriodeCore* core = nullptr;
};

//==============================================================================
class PentodeCore : public Device
{
public:
    PentodeCore (std::string n, int p_, int g2_, int g1_, int k_, models::PentodeParams pr) : Device (std::move (n)), p (p_), g2 (g2_), g1 (g1_), k (k_), prm (std::move (pr)) {}
    bool isNonlinear() const override { return true; }

    // stamp a terminal current I(vg1k, vg2k, vpk) leaving 'row'
    template <typename St, typename T>
    void stampCurrent (St& st, int row, double i0, double d1, double d2, double dp, double v1, double v2, double vp, T rhsUse) const
    {
        st.add (row, g1, d1); st.add (row, g2, d2); st.add (row, p, dp); st.add (row, k, -(d1 + d2 + dp));
        rhsUse (row, -(i0 - d1 * v1 - d2 * v2 - dp * vp));
    }

    void stamp (Stamper& st, const std::vector<double>& x, const SimState& s) override
    {
        const double vk = nodeV (x, k);
        double v1 = nodeV (x, g1) - vk, v2 = nodeV (x, g2) - vk, vp = nodeV (x, p) - vk;
        const double r1 = v1, r2 = v2, rp = vp;
        v1 = l1 + clampd (v1 - l1, -2.0, 2.0); v2 = l2 + clampd (v2 - l2, -40.0, 40.0); vp = lp + clampd (vp - lp, -40.0, 40.0);
        st.markLimited (r1, v1); st.markLimited (r2, v2); st.markLimited (rp, vp);
        l1 = v1; l2 = v2; lp = vp;
        const auto e = models::evalPentode (prm, vp, v2, v1, emission);
        auto rhs = [&st] (int row, double v) { st.rhs (row, v); };
        // plate current leaves the plate, screen current leaves the screen, grid current leaves g1
        stampCurrent (st, p, e.ip, e.dIpdVg1k, e.dIpdVg2k, e.dIpdVpk, v1, v2, vp, rhs);
        stampCurrent (st, g2, e.ig2, e.dIg2dVg1k, e.dIg2dVg2k, 0.0, v1, v2, vp, rhs);
        stampCurrent (st, g1, e.ig1, e.dIg1dVg1k, 0.0, 0.0, v1, v2, vp, rhs);
        // all of it returns through the cathode
        const double it = e.ip + e.ig2 + e.ig1;
        stampCurrent (st, k, -it, -(e.dIpdVg1k + e.dIg2dVg1k + e.dIg1dVg1k), -(e.dIpdVg2k + e.dIg2dVg2k), -e.dIpdVpk, v1, v2, vp, rhs);
        st.conductance (p, k, s.gmin); st.conductance (g1, k, s.gmin); st.conductance (g2, k, s.gmin);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>& x, double, const SimState& s) override
    {
        const double vk = nodeV (x, k);
        const double v1 = nodeV (x, g1) - vk, v2 = nodeV (x, g2) - vk, vp = nodeV (x, p) - vk;
        const auto e = models::evalPentode (prm, vp, v2, v1, emission);
        auto row = [&] (int r, double d1, double d2, double dp)
        {
            st.add (r, g1, d1); st.add (r, g2, d2); st.add (r, p, dp); st.add (r, k, -(d1 + d2 + dp));
        };
        row (p, e.dIpdVg1k, e.dIpdVg2k, e.dIpdVpk);
        row (g2, e.dIg2dVg1k, e.dIg2dVg2k, 0.0);
        row (g1, e.dIg1dVg1k, 0.0, 0.0);
        row (k, -(e.dIpdVg1k + e.dIg2dVg1k + e.dIg1dVg1k), -(e.dIpdVg2k + e.dIg2dVg2k), -e.dIpdVpk);
        st.admittance (p, k, s.gmin); st.admittance (g1, k, s.gmin); st.admittance (g2, k, s.gmin);
    }

    int p, g2, g1, k;
    models::PentodeParams prm;
    double emission = 1.0;
    double l1 = -1.0, l2 = 100.0, lp = 100.0;
};

class Pentode : public CompositeDevice
{
public:
    Pentode (std::string n, NodeRef p_, NodeRef g2_, NodeRef g1_, NodeRef k_, models::PentodeParams pr)
        : CompositeDevice (std::move (n)), p (std::move (p_)), g2 (std::move (g2_)), g1 (std::move (g1_)), k (std::move (k_)), prm (std::move (pr)) {}

    void build (Circuit& c) override
    {
        p.resolve (c); g2.resolve (c); g1.resolve (c); k.resolve (c);
        core = addChild<PentodeCore> (name + "#t", p.idx, g2.idx, g1.idx, k.idx, prm);
        core->emission = emission;
        addChild<CapacitorCore> (name + "#cg1k", NodeRef::index (g1.idx), NodeRef::index (k.idx), prm.cg1k);
        addChild<CapacitorCore> (name + "#cpk", NodeRef::index (p.idx), NodeRef::index (k.idx), prm.cpk);
        addChild<CapacitorCore> (name + "#cg1p", NodeRef::index (g1.idx), NodeRef::index (p.idx), prm.cg1p);
    }

    std::string toSpice (const Circuit& c) const override
    {
        return name + " " + p.label (c) + " " + g2.label (c) + " " + g1.label (c) + " " + k.label (c) + " " + prm.name;
    }

    std::string opInfo (const std::vector<double>& x, const SimState&) const override
    {
        const double vk = nodeV (x, k.idx);
        const auto e = models::evalPentode (prm, nodeV (x, p.idx) - vk, nodeV (x, g2.idx) - vk, nodeV (x, g1.idx) - vk, emission);
        std::ostringstream o;
        o << name << " (" << prm.name << "): Ip=" << formatValue (e.ip) << "A Ig2=" << formatValue (e.ig2) << "A Vpk=" << formatValue (nodeV (x, p.idx) - vk)
          << "V Vg2k=" << formatValue (nodeV (x, g2.idx) - vk) << "V gm=" << formatValue (e.dIpdVg1k) << "S";
        return o.str();
    }

    NodeRef p, g2, g1, k;
    models::PentodeParams prm;
    double emission = 1.0;
    PentodeCore* core = nullptr;
};

//==============================================================================
// Op-amp macromodel: slew-limited transconductance input stage -> integrator (GBW, AOL)
// -> rail-limited output buffer referenced to the REAL supply nodes -> output resistance.
// Supply current (quiescent + load) is drawn from the rail nodes, so a power-supply network
// in the same netlist sags with the program.
inline double railSat (double x, double& deriv) noexcept
{
    const double x2 = x * x;
    const double x6 = x2 * x2 * x2;
    const double base = 1.0 + x6;
    const double r = std::pow (base, -1.0 / 6.0);
    deriv = r / base; // (1+x^6)^(-7/6)
    return x * r;
}

class OpAmpInputCore : public Device
{
public:
    OpAmpInputCore (std::string n, int inp_, int inn_, int nint_, int vcc_, int vee_, double gm_, double imax_)
        : Device (std::move (n)), inp (inp_), inn (inn_), nint (nint_), vcc (vcc_), vee (vee_), gm (gm_), imax (imax_) {}

    bool isNonlinear() const override { return true; }

    void stamp (Stamper& st, const std::vector<double>& x, const SimState&) override
    {
        const double vd = nodeV (x, inp) - nodeV (x, inn);
        const double arg = gm * vd / imax;
        const double i0 = imax * std::tanh (arg);
        const double g = gm * sech2 (arg);
        // current injected into nint (leaving = -I)
        st.add (nint, inp, -g); st.add (nint, inn, g);
        st.rhs (nint, i0 - g * vd);

        // internal node clamp relative to the actual rails
        const double v = nodeV (x, nint);
        const double hi = nodeV (x, vcc) + 0.5, lo = nodeV (x, vee) - 0.5;
        const double vs = 0.05, gc = 1e-3;
        const double ic = gc * vs * (softplus ((v - hi) / vs) - softplus ((lo - v) / vs));
        const double gcl = gc * (sigmoid ((v - hi) / vs) + sigmoid ((lo - v) / vs));
        st.add (nint, nint, gcl);
        st.rhs (nint, -(ic - gcl * v));
    }

    void stampAC (ComplexStamper& st, const std::vector<double>& x, double, const SimState&) override
    {
        const double vd = nodeV (x, inp) - nodeV (x, inn);
        const double g = gm * sech2 (gm * vd / imax);
        st.add (nint, inp, -g); st.add (nint, inn, g);
    }

    int inp, inn, nint, vcc, vee;
    double gm, imax;
};

class OpAmpOutputCore : public Device
{
public:
    OpAmpOutputCore (std::string n, int nint_, int nob_, int vcc_, int vee_, double headroom_)
        : Device (std::move (n)), nint (nint_), nob (nob_), vcc (vcc_), vee (vee_), headroom (headroom_) {}

    bool isNonlinear() const override { return true; }
    void setupBranches (Circuit& c) override { k = c.allocateBranch (name); }

    static double smoothPos (double x, double& d) noexcept
    {
        const double eps = 1e-6;
        const double r = std::sqrt (x * x + eps * eps);
        d = 0.5 * (1.0 + x / r);
        return 0.5 * (x + r);
    }

    void stamp (Stamper& st, const std::vector<double>& x, const SimState&) override
    {
        const double vp = nodeV (x, vcc), vn = nodeV (x, vee), vi = nodeV (x, nint);
        const double mid = 0.5 * (vp + vn);
        const double half = std::max (0.2, 0.5 * (vp - vn) - headroom);
        double ds = 0.0;
        const double u = (vi - mid) / half;
        const double sat = railSat (u, ds);
        const double vout = mid + half * sat;

        // partial derivatives of vout
        const double dVi = ds;
        const double dHalf = sat - u * ds;          // d(half*sat(u))/d(half) with u=(vi-mid)/half
        const double dMid = 1.0 - ds;
        const double dVp = 0.5 * dMid + 0.5 * dHalf;
        const double dVn = 0.5 * dMid - 0.5 * dHalf;

        // branch: V(nob) - vout(vi, vp, vn) = 0 (linearised)
        st.add (nob, k, 1.0);
        st.add (k, nob, 1.0);
        st.add (k, nint, -dVi);
        st.add (k, vcc, -dVp);
        st.add (k, vee, -dVn);
        st.rhs (k, vout - dVi * vi - dVp * vp - dVn * vn);

        // supply rail currents. branch current x[k] flows from nob into the source.
        const double ik = x[static_cast<size_t> (k)];
        double dSrc = 0.0, dSnk = 0.0;
        const double src = smoothPos (-ik, dSrc); // sourcing: drawn from vcc
        const double snk = smoothPos (ik, dSnk);  // sinking: returned into vee
        // leaving vcc: src(-ik) -> d/dik = -dSrc
        st.add (vcc, k, -dSrc);
        st.rhs (vcc, -(src - (-dSrc) * ik));
        // leaving vee: -snk(ik)
        st.add (vee, k, -dSnk);
        st.rhs (vee, snk - dSnk * ik);
    }

    void stampAC (ComplexStamper& st, const std::vector<double>& x, double, const SimState&) override
    {
        const double vp = nodeV (x, vcc), vn = nodeV (x, vee), vi = nodeV (x, nint);
        const double mid = 0.5 * (vp + vn);
        const double half = std::max (0.2, 0.5 * (vp - vn) - headroom);
        double ds = 0.0;
        railSat ((vi - mid) / half, ds);
        st.add (nob, k, 1.0);
        st.add (k, nob, 1.0);
        st.add (k, nint, -ds);
    }

    int nint, nob, vcc, vee;
    double headroom;
    int k = -1;
};

class OpAmp : public CompositeDevice
{
public:
    OpAmp (std::string n, NodeRef inp_, NodeRef inn_, NodeRef out_, NodeRef vcc_, NodeRef vee_, models::OpAmpParams p)
        : CompositeDevice (std::move (n)), inp (std::move (inp_)), inn (std::move (inn_)), out (std::move (out_)), vcc (std::move (vcc_)), vee (std::move (vee_)), prm (std::move (p)) {}

    void build (Circuit& c) override
    {
        inp.resolve (c); inn.resolve (c); out.resolve (c); vcc.resolve (c); vee.resolve (c);
        const int nint = c.internalNode (name + "_int");
        const int nob  = c.internalNode (name + "_ob");
        const double gm = 1e-3;
        const double aol = dbToGain (prm.aolDb);
        const double rint = aol / gm;
        const double cint = gm / (constants::twoPi * prm.gbw);
        const double imax = prm.slewRate * cint;
        addChild<OpAmpInputCore> (name + "#in", inp.idx, inn.idx, nint, vcc.idx, vee.idx, gm, imax);
        addChild<Resistor> (name + "#rint", NodeRef::index (nint), NodeRef::index (kGround), rint);
        addChild<CapacitorCore> (name + "#cint", NodeRef::index (nint), NodeRef::index (kGround), cint);
        addChild<OpAmpOutputCore> (name + "#out", nint, nob, vcc.idx, vee.idx, prm.headroom);
        addChild<Resistor> (name + "#rout", NodeRef::index (nob), NodeRef::index (out.idx), prm.rout);
        Waveform iq; iq.dc = quiescent; iq.hasDC = true;
        addChild<CurrentSource> (name + "#iq", NodeRef::index (vcc.idx), NodeRef::index (vee.idx), iq);
    }

    std::string toSpice (const Circuit& c) const override
    {
        std::ostringstream o;
        o << name << " " << inp.label (c) << " " << inn.label (c) << " " << out.label (c) << " " << vcc.label (c) << " " << vee.label (c) << " " << prm.name
          << " GBW=" << formatValue (prm.gbw) << " SR=" << formatValue (prm.slewRate) << " AOL=" << formatValue (prm.aolDb) << " ROUT=" << formatValue (prm.rout);
        return o.str();
    }

    NodeRef inp, inn, out, vcc, vee;
    models::OpAmpParams prm;
    double quiescent = 2.0e-3;
};

} // namespace mateo::circuit
