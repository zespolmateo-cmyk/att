// Mateo Engineering Studio Pro - real-time linear circuit solver (Etap 2)
// Nodal analysis of an R/L/C network with trapezoidal companion models. For a fixed sample
// period the system matrix is constant, so it is inverted once whenever a component value
// changes and every sample costs one dense matrix-vector product. Reactive elements can carry
// a "warp frequency": their values are pre-warped so that the corner / resonance they define
// lands exactly where the analog circuit has it, despite the bilinear frequency warping.
// This is the linear core of the future Circuit-to-Audio translator.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../Common/MathUtil.h"
#include <vector>
#include <array>
#include <complex>

namespace mateo::engine
{

class LinearCircuitRT
{
public:
    static constexpr int kGround = -1;
    static constexpr int kMaxNodes = 16;

    enum class Kind { R, C, L };

    int addNode()
    {
        return numNodes++;
    }

    int add (Kind k, int a, int b, double value, double warpHz = 0.0)
    {
        Element e;
        e.kind = k; e.a = a; e.b = b; e.value = value; e.warpHz = warpHz;
        elements.push_back (e);
        dirty = true;
        return static_cast<int> (elements.size()) - 1;
    }

    void setValue (int id, double v) noexcept
    {
        auto& e = elements[static_cast<size_t> (id)];
        if (v != e.value) { e.value = v; dirty = true; }
    }

    void setWarp (int id, double hz) noexcept
    {
        auto& e = elements[static_cast<size_t> (id)];
        if (hz != e.warpHz) { e.warpHz = hz; dirty = true; }
    }

    double value (int id) const noexcept { return elements[static_cast<size_t> (id)].value; }

    // source: v_in in series with rSource into 'node' (Norton equivalent)
    void setInput (int node, double rSource) noexcept { inNode = node; gIn = 1.0 / rSource; dirty = true; }

    void prepare (double sampleRate) { fs = sampleRate; T = 1.0 / fs; dirty = true; rebuild(); reset(); }

    void reset() noexcept
    {
        for (auto& e : elements) { e.v = 0.0; e.i = 0.0; e.h = 0.0; }
        x.fill (0.0);
    }

    // returns all node voltages via nodeVoltage(); call once per sample
    void process (double vin) noexcept
    {
        if (dirty) rebuild();
        std::array<double, kMaxNodes> rhs {};
        if (inNode >= 0) rhs[static_cast<size_t> (inNode)] += vin * gIn;
        for (const auto& e : elements)
        {
            if (e.kind == Kind::R) continue;
            if (e.a >= 0) rhs[static_cast<size_t> (e.a)] -= e.h;
            if (e.b >= 0) rhs[static_cast<size_t> (e.b)] += e.h;
        }
        for (int r = 0; r < numNodes; ++r)
        {
            double s = 0.0;
            const double* row = &inv[static_cast<size_t> (r * kMaxNodes)];
            for (int c = 0; c < numNodes; ++c) s += row[c] * rhs[static_cast<size_t> (c)];
            x[static_cast<size_t> (r)] = s;
        }
        // update companion histories
        for (auto& e : elements)
        {
            if (e.kind == Kind::R) continue;
            const double v = nv (e.a) - nv (e.b);
            const double i = e.geq * v + e.h;
            e.v = v; e.i = flushDenormal (i);
            e.h = e.kind == Kind::C ? -(e.geq * v + i) : (i + e.geq * v);
        }
    }

    double nodeVoltage (int n) const noexcept { return nv (n); }
    double elementCurrent (int id) const noexcept
    {
        const auto& e = elements[static_cast<size_t> (id)];
        if (e.kind == Kind::R) return (nv (e.a) - nv (e.b)) / e.eff;
        return e.i;
    }

    // DC-free steady-state transfer at one frequency (used for normalisation): exact analog response
    double magnitudeAt (double hz, int outNode) const
    {
        // complex nodal solve with the (unwarped) analog values
        const int n = numNodes;
        std::vector<std::complex<double>> A (static_cast<size_t> (n * n)), b (static_cast<size_t> (n));
        const double w = constants::twoPi * hz;
        auto add = [&] (int r, int c, std::complex<double> v) { if (r >= 0 && c >= 0) A[static_cast<size_t> (r * n + c)] += v; };
        for (int k = 0; k < n; ++k) add (k, k, 1e-9);
        if (inNode >= 0) { add (inNode, inNode, gIn); b[static_cast<size_t> (inNode)] = gIn; }
        for (const auto& e : elements)
        {
            std::complex<double> y;
            if (e.kind == Kind::R) y = 1.0 / e.value;
            else if (e.kind == Kind::C) y = std::complex<double> (0.0, w * e.value);
            else y = 1.0 / std::complex<double> (0.0, w * e.value);
            add (e.a, e.a, y); add (e.b, e.b, y); add (e.a, e.b, -y); add (e.b, e.a, -y);
        }
        // Gaussian elimination
        for (int k = 0; k < n; ++k)
        {
            int piv = k;
            for (int r = k + 1; r < n; ++r) if (std::abs (A[static_cast<size_t> (r * n + k)]) > std::abs (A[static_cast<size_t> (piv * n + k)])) piv = r;
            if (piv != k) { for (int c = 0; c < n; ++c) std::swap (A[static_cast<size_t> (k * n + c)], A[static_cast<size_t> (piv * n + c)]); std::swap (b[static_cast<size_t> (k)], b[static_cast<size_t> (piv)]); }
            const auto d = A[static_cast<size_t> (k * n + k)];
            for (int r = k + 1; r < n; ++r)
            {
                const auto f = A[static_cast<size_t> (r * n + k)] / d;
                for (int c = k; c < n; ++c) A[static_cast<size_t> (r * n + c)] -= f * A[static_cast<size_t> (k * n + c)];
                b[static_cast<size_t> (r)] -= f * b[static_cast<size_t> (k)];
            }
        }
        std::vector<std::complex<double>> xs (static_cast<size_t> (n));
        for (int r = n - 1; r >= 0; --r)
        {
            auto s = b[static_cast<size_t> (r)];
            for (int c = r + 1; c < n; ++c) s -= A[static_cast<size_t> (r * n + c)] * xs[static_cast<size_t> (c)];
            xs[static_cast<size_t> (r)] = s / A[static_cast<size_t> (r * n + r)];
        }
        return std::abs (xs[static_cast<size_t> (outNode)]);
    }

    int nodes() const noexcept { return numNodes; }

private:
    struct Element
    {
        Kind kind = Kind::R;
        int a = kGround, b = kGround;
        double value = 1.0, warpHz = 0.0;
        double eff = 1.0, geq = 0.0, v = 0.0, i = 0.0, h = 0.0;
    };

    double nv (int n) const noexcept { return n < 0 ? 0.0 : x[static_cast<size_t> (n)]; }

    double warpFactor (double hz) const noexcept
    {
        if (hz <= 0.0) return 1.0;
        const double wt = constants::pi * std::min (hz, 0.45 * fs) / fs;
        return wt / std::tan (wt);   // < 1: shrink L and C so the digital corner matches
    }

    void rebuild() noexcept
    {
        dirty = false;
        const int n = numNodes;
        std::array<double, kMaxNodes * kMaxNodes> m {};
        auto stamp = [&m] (int a, int b, double g)
        {
            if (a >= 0) m[static_cast<size_t> (a * kMaxNodes + a)] += g;
            if (b >= 0) m[static_cast<size_t> (b * kMaxNodes + b)] += g;
            if (a >= 0 && b >= 0) { m[static_cast<size_t> (a * kMaxNodes + b)] -= g; m[static_cast<size_t> (b * kMaxNodes + a)] -= g; }
        };
        for (int k = 0; k < n; ++k) m[static_cast<size_t> (k * kMaxNodes + k)] += 1e-9;
        if (inNode >= 0) m[static_cast<size_t> (inNode * kMaxNodes + inNode)] += gIn;
        for (auto& e : elements)
        {
            const double wf = warpFactor (e.warpHz);
            if (e.kind == Kind::R) { e.eff = std::max (e.value, 1e-6); stamp (e.a, e.b, 1.0 / e.eff); }
            else if (e.kind == Kind::C)
            {
                const double c = std::max (e.value, 1e-18) * wf;
                const double gNew = 2.0 * c / T;
                // keep the stored state consistent when a value changes on the fly
                e.h = -(gNew * e.v + e.i);
                e.geq = gNew; e.eff = c;
                stamp (e.a, e.b, e.geq);
            }
            else
            {
                const double l = std::max (e.value, 1e-12) * wf;
                const double gNew = T / (2.0 * l);
                e.h = e.i + gNew * e.v;
                e.geq = gNew; e.eff = l;
                stamp (e.a, e.b, e.geq);
            }
        }
        // Gauss-Jordan inverse
        std::array<double, kMaxNodes * kMaxNodes> id {};
        for (int k = 0; k < n; ++k) id[static_cast<size_t> (k * kMaxNodes + k)] = 1.0;
        for (int k = 0; k < n; ++k)
        {
            int piv = k;
            for (int r = k + 1; r < n; ++r)
                if (std::abs (m[static_cast<size_t> (r * kMaxNodes + k)]) > std::abs (m[static_cast<size_t> (piv * kMaxNodes + k)])) piv = r;
            if (piv != k)
                for (int c = 0; c < kMaxNodes; ++c)
                {
                    std::swap (m[static_cast<size_t> (k * kMaxNodes + c)], m[static_cast<size_t> (piv * kMaxNodes + c)]);
                    std::swap (id[static_cast<size_t> (k * kMaxNodes + c)], id[static_cast<size_t> (piv * kMaxNodes + c)]);
                }
            const double d = 1.0 / m[static_cast<size_t> (k * kMaxNodes + k)];
            for (int c = 0; c < n; ++c) { m[static_cast<size_t> (k * kMaxNodes + c)] *= d; id[static_cast<size_t> (k * kMaxNodes + c)] *= d; }
            for (int r = 0; r < n; ++r)
            {
                if (r == k) continue;
                const double f = m[static_cast<size_t> (r * kMaxNodes + k)];
                if (f == 0.0) continue;
                for (int c = 0; c < n; ++c)
                {
                    m[static_cast<size_t> (r * kMaxNodes + c)] -= f * m[static_cast<size_t> (k * kMaxNodes + c)];
                    id[static_cast<size_t> (r * kMaxNodes + c)] -= f * id[static_cast<size_t> (k * kMaxNodes + c)];
                }
            }
        }
        inv = id;
    }

    std::vector<Element> elements;
    int numNodes = 0;
    int inNode = -1;
    double gIn = 1.0 / 600.0;
    double fs = 96000.0, T = 1.0 / 96000.0;
    bool dirty = true;
    std::array<double, kMaxNodes * kMaxNodes> inv {};
    std::array<double, kMaxNodes> x {};
};

} // namespace mateo::engine
