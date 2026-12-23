// Mateo Engineering Studio Pro - Circuit-to-Audio translator (Etap 3)
//
// Turns a CIRCUIT LAB netlist into a real-time audio device. The netlist is compiled once, off the
// audio thread: parsed, the operating point is solved, the small-signal gain, input and output
// impedances are measured with AC analyses, and every buffer of the real-time solver is allocated.
// In real time each (oversampled) sample is one implicit time step of the same MNA equations the lab
// solver uses (trapezoidal companions, Newton-Raphson with junction limiting, extrapolation
// predictor), so the translated device behaves exactly like the circuit in .TRAN.
//
// Conventions (optional line ".audio in=VIN out=V(out) norm=on"):
//   * the audio enters through the voltage source VIN (the first SIN / AC source if there is none),
//   * the audio leaves at the first .probe V(node) (or the node "out"),
//   * DC supply sources follow the plugin power network (sag, ripple, mains voltage),
//   * in the Analog Matrix the previous device's output impedance is put in series with VIN and the
//     next device's input impedance loads the output node.
#pragma once

#include "Stages.h"
#include "../Circuit/Circuit.h"
#include "../Circuit/Devices.h"
#include "../Circuit/SpiceParser.h"
#include "../DSP/Filters.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <complex>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace mateo::engine
{

constexpr int kMatrixSlots = 8;

struct NetlistInfo
{
    bool ok = false;
    std::string message;                 // Polish, UTF-8
    std::vector<std::string> warnings;
    int unknowns = 0, nonlinear = 0, devices = 0;
    double gain1kDb = 0.0, zin = 10e3, zout = 1e3, supplyW = 0.0, supplyVolts = 0.0;
    std::string input, output;
    bool normalise = true;
};

class NetlistStage : public Stage
{
public:
    static std::unique_ptr<NetlistStage> compile (const std::string& text, NetlistInfo& info)
    {
        using namespace circuit;
        info = NetlistInfo();
        auto st = std::unique_ptr<NetlistStage> (new NetlistStage());
        auto& c = st->circ;

        // ---- .audio directive
        std::string inName = "vin", outProbe;
        std::string body;
        {
            std::istringstream is (text);
            std::string line;
            while (std::getline (is, line))
            {
                std::string t = lower (trim (line));
                if (t.rfind (".audio", 0) == 0)
                {
                    std::istringstream ts (t.substr (6));
                    std::string tok;
                    while (ts >> tok)
                    {
                        const auto eq = tok.find ('=');
                        if (eq == std::string::npos) continue;
                        const auto k = tok.substr (0, eq), v = tok.substr (eq + 1);
                        if (k == "in") inName = v;
                        else if (k == "out") outProbe = v;
                        else if (k == "norm") info.normalise = ! (v == "off" || v == "0" || v == "nie");
                    }
                    continue;
                }
                body += line + "\n";
            }
        }

        const auto pr = SpiceParser::parse (body, c);
        info.warnings = pr.warnings;
        if (! pr.ok)
        {
            info.message = "Błąd netlisty: " + (pr.errors.empty() ? std::string ("nieznany") : pr.errors.front());
            return nullptr;
        }

        // ---- input source
        VoltageSource* vin = nullptr;
        for (auto& d : c.devices())
            if (auto* v = dynamic_cast<VoltageSource*> (d.get()))
                if (lower (v->name) == inName) vin = v;
        if (vin == nullptr)
            for (auto& d : c.devices())
                if (auto* v = dynamic_cast<VoltageSource*> (d.get()))
                    if (vin == nullptr && (v->wave.type == Waveform::Type::Sin || v->acMag != 0.0)) vin = v;
        if (vin == nullptr)
        {
            info.message = "Brak źródła wejściowego: dodaj źródło VIN (np. VIN in 0 SIN(0 1 1k) AC 1)";
            return nullptr;
        }
        info.input = vin->name;
        const std::string inNode = lower (vin->p.name);

        // ---- output probe
        if (outProbe.empty())
        {
            for (const auto& p : pr.probes)
            {
                const auto lp = lower (p);
                if (lp.rfind ("v(", 0) == 0 && lp.find (inNode) != 2) { outProbe = lp; break; }
            }
            if (outProbe.empty()) outProbe = "v(out)";
        }
        std::string outA, outB = "0";
        {
            const auto lp = lower (outProbe);
            const auto l = lp.find ('('), r = lp.find (')');
            if (lp.empty() || lp[0] != 'v' || l == std::string::npos || r == std::string::npos || r <= l + 1)
            {
                info.message = "Wyjście musi być napięciem węzła, np. out=V(out)";
                return nullptr;
            }
            const auto inside = lp.substr (l + 1, r - l - 1);
            const auto comma = inside.find (',');
            outA = trim (inside.substr (0, comma));
            if (comma != std::string::npos) outB = trim (inside.substr (comma + 1));
        }
        info.output = "V(" + outA + (outB == "0" ? std::string() : "," + outB) + ")";

        // ---- interface elements (driving impedance in series with VIN, load at the output)
        vin->p = NodeRef ("__mateo_src");
        st->rSrc = static_cast<Resistor*> (c.add (std::make_unique<Resistor> ("rzsrc_mateo", NodeRef ("__mateo_src"), NodeRef (inNode), 100.0)));
        st->rLoad = static_cast<Resistor*> (c.add (std::make_unique<Resistor> ("rzload_mateo", NodeRef (outA), NodeRef (outB), 1e9)));

        // ---- audio input and supplies driven by the engine
        NetlistStage* self = st.get();
        st->vinDc = vin->wave.dcValue();
        vin->wave.type = Waveform::Type::Custom;
        vin->wave.custom = [self] (double) { return self->vinDc + self->inputV; };
        vin->acMag = 1.0; vin->acPhaseDeg = 0.0;
        for (auto& d : c.devices())
        {
            auto* v = dynamic_cast<VoltageSource*> (d.get());
            if (v == nullptr || v == vin || v->wave.type != Waveform::Type::DC) continue;
            const double dc = v->wave.dc;
            v->wave.type = Waveform::Type::Custom;
            v->wave.custom = [self, dc] (double) { return dc * self->railScale; };
            st->supplies.push_back ({ v->name, dc, -1 });
            info.supplyVolts = std::max (info.supplyVolts, std::abs (dc));
        }

        c.finalize();
        const int nn = c.numNodes();
        st->outIdxA = c.findNode (outA);
        st->outIdxB = outB == "0" ? kGround : c.findNode (outB);
        if (st->outIdxA < 0 || (outB != "0" && st->outIdxB < 0))
        {
            info.message = "Nie ma węzła wyjściowego " + info.output;
            return nullptr;
        }
        for (auto& sp : st->supplies) sp.branch = c.branchIndexOf (sp.name);

        // ---- operating point
        auto op = c.operatingPoint();
        if (! op.ok)
        {
            info.message = "Punkt pracy nie jest zbieżny: " + op.message;
            return nullptr;
        }
        st->opPoint = op.x;
        st->outDc = nodeV (op.x, st->outIdxA) - nodeV (op.x, st->outIdxB);
        for (const auto& sp : st->supplies)
            if (sp.branch >= 0) info.supplyW += std::abs (sp.volts * op.x[static_cast<size_t> (sp.branch)]);
        st->quiescentW = info.supplyW;
        st->supplyVolts = info.supplyVolts;

        // ---- small-signal measurements at 1 kHz
        auto acGain = [&] (double rs, double rl, std::complex<double>* vInNode) -> std::complex<double>
        {
            st->rSrc->value = rs; st->rLoad->value = rl;
            const std::string probe = "v(" + outA + (outB == "0" ? std::string() : "," + outB) + ")";
            auto r = c.ac (1, 1000.0, 1000.0 * 1.0000001, { probe, "v(" + inNode + ")" });
            if (! r.ok || r.data.size() < 2 || r.data[0].empty()) return { 0.0, 0.0 };
            if (vInNode != nullptr) *vInNode = r.data[1][0];
            return r.data[0][0];
        };
        using cd = std::complex<double>;
        cd vInN;
        const cd gOpen = acGain (1e3, 1e9, &vInN);
        const cd iIn = (cd (1.0, 0.0) - vInN) / 1e3;
        const cd zinC = std::abs (iIn) > 1e-15 ? vInN / iIn : cd (1e9, 0.0);
        const cd gLoaded = acGain (1e3, 1e3, nullptr);
        const cd zoutC = std::abs (gLoaded) > 1e-12 ? 1e3 * (gOpen / gLoaded - 1.0) : cd (1e3, 0.0);
        info.zin = std::clamp (std::abs (zinC), 1.0, 1e9);
        info.zout = std::clamp (std::abs (zoutC), 1.0, 1e8);
        const cd gNom = acGain (100.0, 100e3, nullptr);
        info.gain1kDb = gainToDb (std::abs (gNom) + 1e-30);
        // Thevenin model of the device at 1 kHz: the level is normalised for the actual driving and
        // load impedances (like every built-in stage), so the matrix changes character, not level
        st->zinC = zinC; st->zoutC = zoutC;
        st->gThevenin = std::abs (zinC) > 1e-9 ? gOpen * (zinC + 1e3) / zinC : gOpen;
        st->normalise = info.normalise && std::abs (gNom) > 1e-4;
        st->norm = st->normalise ? 1.0 / std::abs (gNom) : 1.0;
        st->rSrc->value = 100.0; st->rLoad->value = 100e3;
        st->zin = info.zin; st->zout = info.zout;

        // ---- real-time buffers
        st->circ.rtPrepare (st->opPoint, 1.0 / 96000.0);
        st->linear = ! c.hasNonlinearDevices();
        info.unknowns = c.numUnknowns();
        for (auto& d : c.devices())
            if (d.get() != st->rSrc && d.get() != st->rLoad) ++info.devices;
        info.nonlinear = c.nonlinearCount();
        (void) nn;
        st->summary = info;
        info.ok = true;
        info.message = "OK";
        return st;
    }

    // ---- Stage interface
    void prepare (double fsOs) override
    {
        setRate (fsOs);
        dcBlock.setCutoff (3.0, fs);
        reset();
    }

    void configure (const StageControls& c) override
    {
        rSrc->value = std::max (1.0, c.zSource > 0.0 ? c.zSource : 100.0);
        rLoad->value = c.zLoad > 0.0 ? std::max (c.zLoad, 1.0) : 100e3;
        maxIt = std::max (3, c.maxIterations + 2);
        if (normalise)
        {
            const std::complex<double> zs (rSrc->value, 0.0), zl (rLoad->value, 0.0);
            const auto g = gThevenin * zinC / (zinC + zs) * zl / (zl + zoutC);
            if (std::abs (g) > 1e-6) norm = 1.0 / std::abs (g);
        }
    }

    void reset() override
    {
        circ.rtPrepare (opPoint, 1.0 / fs);
        dcBlock.reset();
        inputV = 0.0;
        power = quiescentW;
    }

    double process (double v, const StageEnv& env) noexcept override
    {
        inputV = v + env.noiseA;
        railScale = env.rail;
        circ.rtStep (maxIt);
        const auto& x = circ.rtSolution();
        double y = circuit::nodeV (x, outIdxA) - circuit::nodeV (x, outIdxB) - outDc;
        double p = 0.0;
        for (const auto& sp : supplies)
            if (sp.branch >= 0) p += std::abs (sp.volts * railScale * x[static_cast<size_t> (sp.branch)]);
        power = p;
        y = dcBlock.highpass (y) * norm;
        if (! std::isfinite (y)) { y = 0.0; reset(); }
        return y;
    }

    double supplyPower() const noexcept override { return power; }
    double quiescentPower() const noexcept override { return quiescentW; }
    RailType rail() const noexcept override
    {
        if (supplyVolts <= 0.0) return RailType::None;
        if (supplyVolts > 60.0) return RailType::TubeHT;
        if (supplyVolts > 18.0) return RailType::ClassA;
        return RailType::OpAmp;
    }
    double inputImpedance (double) const noexcept override { return zin; }
    double outputImpedance (double) const noexcept override { return zout; }
    std::string operatingPoint() const override
    {
        std::ostringstream o;
        o.precision (3);
        o << "netlista: " << summary.unknowns << " niewiadomych, " << summary.nonlinear << " elem. nieliniowych, wzm. 1 kHz "
          << summary.gain1kDb << " dB, Zwe " << zin << " ohm, Zwy " << zout << " ohm, błędy Newtona " << circ.rtFailures;
        return o.str();
    }
    const NetlistInfo& info() const noexcept { return summary; }
    int failures() const noexcept { return circ.rtFailures; }

private:
    NetlistStage() = default;

    static std::string lower (std::string s)
    {
        for (auto& ch : s) ch = static_cast<char> (std::tolower (static_cast<unsigned char> (ch)));
        return s;
    }
    static std::string trim (const std::string& s)
    {
        const auto a = s.find_first_not_of (" \t\r\n");
        if (a == std::string::npos) return {};
        const auto b = s.find_last_not_of (" \t\r\n");
        return s.substr (a, b - a + 1);
    }

    struct Supply { std::string name; double volts; int branch; };

    circuit::Circuit circ;
    circuit::Resistor* rSrc = nullptr;
    circuit::Resistor* rLoad = nullptr;
    std::vector<Supply> supplies;
    std::vector<double> opPoint;
    NetlistInfo summary;
    dsp::OnePole dcBlock;
    int outIdxA = -1, outIdxB = circuit::kGround, maxIt = 6;
    double inputV = 0.0, vinDc = 0.0, railScale = 1.0, outDc = 0.0, norm = 1.0;
    double zin = 10e3, zout = 1e3, quiescentW = 0.0, supplyVolts = 0.0, power = 0.0;
    std::complex<double> zinC { 10e3, 0.0 }, zoutC { 1e3, 0.0 }, gThevenin { 1.0, 0.0 };
    bool linear = false, normalise = true;
};

// Placeholder in the stage pool: forwards to the compiled netlist of its matrix slot, or passes the
// signal through while nothing is compiled.
class NetlistProxyStage : public Stage
{
public:
    void setTarget (Stage* t) noexcept { target = t; }
    Stage* getTarget() const noexcept { return target; }

    void prepare (double fsOs) override { setRate (fsOs); if (target) target->prepare (fsOs); }
    void configure (const StageControls& c) override { if (target) target->configure (c); }
    void reset() override { if (target) target->reset(); }
    double process (double v, const StageEnv& env) noexcept override { return target ? target->process (v, env) : v; }
    double supplyPower() const noexcept override { return target ? target->supplyPower() : 0.0; }
    double quiescentPower() const noexcept override { return target ? target->quiescentPower() : 0.0; }
    RailType rail() const noexcept override { return target ? target->rail() : RailType::None; }
    double inputImpedance (double z) const noexcept override { return target ? target->inputImpedance (z) : 1e6; }
    double outputImpedance (double z) const noexcept override { return target ? target->outputImpedance (z) : std::max (z, 1.0); }
    std::string operatingPoint() const override
    {
        return target ? target->operatingPoint() : std::string ("brak netlisty: w CIRCUIT LAB naciśnij TŁUMACZ NA AUDIO");
    }

private:
    Stage* target = nullptr;
};

// one compiled netlist for every matrix slot and channel (each needs its own circuit state)
struct NetlistBank
{
    std::array<std::array<std::unique_ptr<NetlistStage>, kMatrixSlots>, 2> stages;
    NetlistInfo info;
    std::string text;

    // slotMask: which matrix slots get an instance (all of them for the plugin, so any slot can use it)
    static std::unique_ptr<NetlistBank> build (const std::string& netlist, NetlistInfo& info, unsigned slotMask = 0xFFu)
    {
        auto b = std::make_unique<NetlistBank>();
        b->text = netlist;
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < kMatrixSlots; ++k)
            {
                if ((slotMask & (1u << k)) == 0u) continue;
                NetlistInfo inf;
                auto s = NetlistStage::compile (netlist, inf);
                if (s == nullptr) { info = inf; return nullptr; }
                if (ch == 0) info = inf;
                b->stages[static_cast<size_t> (ch)][static_cast<size_t> (k)] = std::move (s);
            }
        b->info = info;
        return b;
    }
};

} // namespace mateo::engine
