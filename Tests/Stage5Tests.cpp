// Etap 5 verification: .subckt/.param, manufacturer library, schematic -> netlist, current probes,
// Failure Lab, PCB parasitics, optimizer, Component Designer curves
#include <algorithm>   // GCC 15: no longer included indirectly
#include <cstdint>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Circuit/Circuit.h"
#include "../Source/Core/Circuit/SpiceParser.h"
#include "../Source/Core/Circuit/Schematic.h"
#include "../Source/Core/Circuit/CircuitTools.h"
#include "../Source/Core/Circuit/ModelLibrary.h"

#include <cmath>

using namespace mateo;
using namespace mateo::circuit;

namespace
{
    bool simulateOp (const std::string& net, Circuit& c, OpResult& op, std::string* err = nullptr)
    {
        const auto pr = SpiceParser::parse (net, c);
        if (! pr.ok) { if (err) *err = pr.errors.empty() ? "?" : pr.errors.front(); return false; }
        c.finalize();
        op = c.operatingPoint();
        return op.ok;
    }

    double acGainDb (const std::string& net, double hz, const char* probe = "V(out)")
    {
        Circuit c;
        if (! SpiceParser::parse (net, c).ok) return -999.0;
        c.finalize();
        const auto r = c.ac (40, hz, hz * 1.0001, { probe });
        if (! r.ok || r.data.empty() || r.data[0].empty()) return -999.0;
        return 20.0 * std::log10 (std::abs (r.data[0][0]) + 1e-30);
    }
}

//==============================================================================
MTEST (Subckt_ExpansionParamsAndNesting)
{
    const std::string net =
        "* dzielnik w podobwodzie\n"
        ".param rtop=10k\n"
        ".subckt DIV a b PARAMS: R1={rtop} R2=10k\n"
        "Ra a m {R1}\n"
        "Rb m b {R2}\n"
        ".ends\n"
        ".subckt TWO a b\n"
        "X1 a mid DIV R1=30k R2=10k\n"
        "X2 mid b DIV\n"
        ".ends\n"
        "V1 in 0 DC 10\n"
        "XD in 0 DIV R2={rtop*3}\n"
        "XT in 0 TWO\n"
        ".op\n.end\n";
    Circuit c; OpResult op; std::string err;
    const bool ok = simulateOp (net, c, op, &err);
    CHECK (ok);
    if (! ok) { mtest::report ("błąd", 0.0, err.c_str()); return; }
    // XD: 10k over 30k -> 7.5 V at the middle; XT: 40k then 20k in series -> current 10/60k
    const double vm = c.evalProbe ("V(XD.m)", op.x);
    const double vmid = c.evalProbe ("V(XT.mid)", op.x);
    mtest::report ("podobwód z parametrem {rtop*3}: V(XD.m)", vm, "V");
    mtest::report ("zagnieżdżone podobwody: V(XT.mid)", vmid, "V");
    CHECK (std::abs (vm - 7.5) < 1e-6);
    CHECK (std::abs (vmid - 10.0 * 20.0 / 60.0) < 1e-6);
}

MTEST (Library_ManufacturerPartsPulledAutomatically)
{
    // 2N3904 emitter follower and a TL072 buffer: no .model / .subckt in the netlist
    const std::string net =
        "* biblioteka\n"
        "VCC vcc 0 DC 12\nVEE vee 0 DC -12\n"
        "VIN in 0 DC 2\n"
        "Q1 vcc in e 2N3904\nRE e 0 2.2k\n"
        "XU1 in out vcc vee out TL072\n"
        "D1 e d 1N4148\nRD d 0 10k\n"
        ".op\n.end\n";
    Circuit c; OpResult op; std::string err;
    const bool ok = simulateOp (net, c, op, &err);
    CHECK (ok);
    if (! ok) { mtest::report ("błąd", 0.0, err.c_str()); return; }
    const double ve = c.evalProbe ("V(e)", op.x), vo = c.evalProbe ("V(out)", op.x), vd = c.evalProbe ("V(d)", op.x);
    mtest::report ("2N3904 wtórnik: Ube", 2.0 - ve, "V");
    mtest::report ("TL072 bufor: V(out)", vo, "V");
    mtest::report ("1N4148 spadek przy ~0.07 mA", ve - vd, "V");
    CHECK (2.0 - ve > 0.55 && 2.0 - ve < 0.75);
    CHECK (std::abs (vo - 2.0) < 1e-3);
    CHECK (ve - vd > 0.35 && ve - vd < 0.65);
    int n = 0;
    for (const auto& e : libraryEntries()) { Circuit t; std::string s = "* t\n"; (void) e; ++n; }
    mtest::report ("części w bibliotece producentów", n, "");
    CHECK (n >= 30);
}

MTEST (Library_TriodeWrapperAndUserLibrary)
{
    // 6SN7 from the library and a user model saved from the Component Designer
    SpiceParser::setUserLibrary (".model MOJ_NPN NPN IS=10f BF=50 VAF=50\n");
    const std::string net =
        "* lampy\nVB b 0 DC 250\nRA b p 47k\nXV1 p 0 k 6SN7\nRK k 0 1k\n"
        "VC vcc 0 DC 10\nRB vcc bb 470k\nQ1 vcc bb e MOJ_NPN\nRE e 0 1k\n.op\n.end\n";
    Circuit c; OpResult op; std::string err;
    const bool ok = simulateOp (net, c, op, &err);
    SpiceParser::setUserLibrary ("");
    CHECK (ok);
    if (! ok) { mtest::report ("błąd", 0.0, err.c_str()); return; }
    const double ia = (250.0 - c.evalProbe ("V(p)", op.x)) / 47e3;
    const double ie = c.evalProbe ("V(e)", op.x) / 1e3;
    const double ib = (10.0 - c.evalProbe ("V(bb)", op.x)) / 470e3;
    mtest::report ("6SN7: prąd anody", ia * 1e3, "mA");
    mtest::report ("model użytkownika: beta zmierzona", (ie - ib) / ib, "");
    CHECK (ia > 1e-3 && ia < 8e-3);
    const double vce = 10.0 - c.evalProbe ("V(e)", op.x);
    mtest::report ("model użytkownika: beta oczekiwana z efektem Early'ego", 50.0 * (1.0 + vce / 50.0), "");
    CHECK (std::abs ((ie - ib) / ib - 50.0 * (1.0 + vce / 50.0)) < 1.5);
}

//==============================================================================
MTEST (Schematic_ExamplesSimulate)
{
    using namespace schematic;
    for (int i = 0; i < Schematic::exampleCount(); ++i)
    {
        const auto s = Schematic::example (i);
        const auto nl = s.toNetlist();
        Circuit c; OpResult op; std::string err;
        const bool ok = nl.errors.empty() && simulateOp (nl.text, c, op, &err);
        mtest::report (Schematic::exampleName (i).c_str(), static_cast<double> (nl.warnings.size()), ok ? "ostrzeżeń, OK" : err.c_str());
        CHECK (ok);
        CHECK (nl.warnings.empty());
        if (! ok) continue;
        if (i == 2)
        {
            const double vc = c.evalProbe ("V(n" + std::string() + ")", op.x);
            (void) vc;
            // collector = node of the 4.7k bottom pin
            const double vcol = c.evalProbe ("V(" + nl.pinNodes[4][1] + ")", op.x);
            mtest::report ("klasa A: napięcie kolektora", vcol, "V");
            CHECK (vcol > 4.0 && vcol < 8.0);
            const double g = acGainDb (nl.text, 1000.0);
            mtest::report ("klasa A: wzmocnienie 1 kHz", g, "dB");
            CHECK (g > 30.0 && g < 50.0);
        }
        if (i == 3)
        {
            const double vp = c.evalProbe ("V(" + nl.pinNodes[3][0] + ")", op.x);
            mtest::report ("12AX7: napięcie anody", vp, "V");
            CHECK (vp > 120.0 && vp < 220.0);
            const double g = acGainDb (nl.text, 1000.0);
            mtest::report ("12AX7: wzmocnienie 1 kHz", g, "dB");
            CHECK (g > 30.0 && g < 40.0);
        }
        if (i == 4)
        {
            const double g = acGainDb (nl.text, 1000.0);
            mtest::report ("TL072 odwracający: wzmocnienie", g, "dB");
            CHECK (std::abs (g - 20.0) < 0.1);
        }
    }
}

MTEST (Schematic_ConnectivityRulesAndSerialisation)
{
    using namespace schematic;
    Schematic s;
    s.add (PartKind::VSupply, 0, 4, 0, "10");
    s.add (PartKind::Resistor, 10, 4, 0, "1k");
    s.add (PartKind::Resistor, 20, 4, 0, "1k");
    s.add (PartKind::Ground, 0, 10);
    s.wire ({ 0, 2 }, { 20, 2 });      // R1 top lies on the wire (T junction), R2 top is the end
    s.wire ({ 0, 6 }, { 0, 10 });
    s.wire ({ 10, 6 }, { 10, 10 }); s.wire ({ 0, 10 }, { 20, 10 }); s.wire ({ 20, 6 }, { 20, 10 });
    s.wire ({ 5, 0 }, { 5, 12 });      // crosses two wires without an end on them: no connection
    const auto nl = s.toNetlist();
    Circuit c; OpResult op; std::string err;
    CHECK (simulateOp (nl.text, c, op, &err));
    const double i = -c.evalProbe ("I(V1)", op.x);
    mtest::report ("dwa rezystory 1k równolegle: prąd zasilacza", i * 1e3, "mA");
    CHECK (std::abs (i - 0.02) < 1e-6);
    Schematic back;
    CHECK (back.deserialise (s.serialise()));
    CHECK (back.parts.size() == s.parts.size() && back.wires.size() == s.wires.size());
    CHECK (back.toNetlist().text == nl.text);
}

MTEST (Schematic_CurrentProbesThroughEveryPart)
{
    using namespace schematic;
    auto s = Schematic::example (2);
    NetlistOptions o;
    o.ammeters = true;
    const auto nl = s.toNetlist (o);
    Circuit c; OpResult op; std::string err;
    CHECK (simulateOp (nl.text, c, op, &err));
    // Kirchhoff: collector current + base current = emitter current
    const double ic = c.evalProbe (nl.currentProbe.at ("Q1"), op.x);
    const double irc = c.evalProbe (nl.currentProbe.at ("R3"), op.x);
    const double ire = c.evalProbe (nl.currentProbe.at ("R4"), op.x);
    mtest::report ("amperomierz: Ic tranzystora", ic * 1e3, "mA");
    mtest::report ("amperomierz: prąd RE", ire * 1e3, "mA");
    CHECK (std::abs (ic - irc) < 1e-9);
    CHECK (ire > ic && ire < ic * 1.02);
    // the ammeters must not change the circuit
    Circuit c2; OpResult op2;
    CHECK (simulateOp (s.toNetlist().text, c2, op2));
    const double v1 = c.evalProbe ("V(out)", op.x), v2 = c2.evalProbe ("V(out)", op2.x);
    CHECK (std::abs (v1 - v2) < 1e-9);
}

//==============================================================================
MTEST (FailureLab_DriedElectrolyticLosesBass)
{
    using namespace schematic;
    const auto nl = Schematic::example (3).toNetlist().text;   // 12AX7 stage with a 22u cathode bypass
    std::vector<std::string> log;
    const auto faulty = tools::applyFaults (nl, { { tools::FaultType::DriedElectrolytic, "C2", 1.0 } }, &log);
    const double g0 = acGainDb (nl, 40.0), g1 = acGainDb (faulty, 40.0);
    mtest::report ("wyschnięty kondensator katodowy: wzmocnienie 40 Hz przed", g0, "dB");
    mtest::report ("wyschnięty kondensator katodowy: wzmocnienie 40 Hz po", g1, "dB");
    CHECK (! log.empty());
    CHECK (g1 < g0 - 1.0);
    // worn tube: less gain at 1 kHz
    const auto worn = tools::applyFaults (nl, { { tools::FaultType::WornTube, "*", 1.0 } });
    const double gw = acGainDb (worn, 1000.0), gn = acGainDb (nl, 1000.0);
    mtest::report ("zużyta lampa: spadek wzmocnienia", gn - gw, "dB");
    CHECK (gn - gw > 0.5);
    // tired transistor and open resistor in the class-A stage
    const auto can = Schematic::example (2).toNetlist();
    const auto ca = can.text;
    const auto tired = tools::applyFaults (ca, { { tools::FaultType::TiredTransistor, "Q1", 1.0 } });
    Circuit a, b; OpResult oa, ob;
    CHECK (simulateOp (ca, a, oa) && simulateOp (tired, b, ob));
    const std::string col = "V(" + can.pinNodes[4][1] + ")";
    const double dv = b.evalProbe (col, ob.x) - a.evalProbe (col, oa.x);
    mtest::report ("zmęczony tranzystor (β x0.3): kolektor przesuwa się o", dv, "V");
    CHECK (dv > 0.05);
    const auto open = tools::applyFaults (ca, { { tools::FaultType::OpenCircuit, "C3", 1.0 } });
    CHECK (acGainDb (open, 1000.0) < acGainDb (ca, 1000.0) - 40.0);
}

MTEST (Pcb_ParasiticsRollOffHighImpedanceNode)
{
    // 1 MOhm source impedance into a high-impedance node: a few pF matter in the audio band
    const std::string net = "* wysoka impedancja\nVIN in 0 AC 1\nR1 in out 1Meg\nR2 out 0 10Meg\n.ac dec 10 10 100k\n.end\n";
    tools::PcbOptions o;
    o.nodeCapPf = 5.0;
    std::vector<std::string> log;
    const auto pcb = tools::addParasitics (net, o, &log);
    const double g0 = acGainDb (net, 20000.0), g1 = acGainDb (pcb, 20000.0);
    mtest::report ("pasożyty PCB: wzmocnienie 20 kHz bez", g0, "dB");
    mtest::report ("pasożyty PCB: wzmocnienie 20 kHz z", g1, "dB");
    CHECK (g1 < g0 - 1.0);
    CHECK (std::abs (acGainDb (pcb, 100.0) - acGainDb (net, 100.0)) < 0.05);
    // supply trace inductance is inserted and the circuit still solves
    const auto ca = tools::addParasitics (schematic::Schematic::example (2).toNetlist().text, o);
    Circuit c; OpResult op;
    CHECK (simulateOp (ca, c, op));
    CHECK (ca.find ("Ltr_V1") != std::string::npos);
}

MTEST (Optimizer_FindsComponentValues)
{
    // RC low-pass: find C for a 3.4 kHz corner; snapped to E12
    const auto rc = schematic::Schematic::example (0).toNetlist().text;
    tools::OptTarget t;
    t.kind = tools::OptTarget::Kind::CornerHighHz;
    t.value = 3400.0;
    const auto r = tools::optimise (rc, { { "C1", 100e-12, 1e-6 } }, { t }, 12);
    mtest::report ("optymalizator RC: C ciągłe", r.continuous[0] * 1e9, "nF");
    mtest::report ("optymalizator RC: C z szeregu E12", r.snapped[0] * 1e9, "nF");
    mtest::report ("optymalizator RC: osiągnięta fg", r.achieved[0], "Hz");
    CHECK (r.ok);
    CHECK (std::abs (r.continuous[0] - 1.0 / (2.0 * 3.14159265 * 10e3 * 3400.0)) / r.continuous[0] < 0.03);
    CHECK (std::abs (r.snapped[0] - 4.7e-9) < 1e-12);
    // class-A stage: collector bias 6 V by changing the collector resistor, gain 40 dB by the emitter resistor
    const auto ca = schematic::Schematic::example (2).toNetlist();
    tools::OptTarget bias; bias.kind = tools::OptTarget::Kind::DcVolts; bias.node = ca.pinNodes[4][1]; bias.value = 6.0;
    const auto r2 = tools::optimise (ca.text, { { "R3", 1e3, 22e3 } }, { bias }, 24);
    mtest::report ("optymalizator: RC dla 6 V na kolektorze (E24)", r2.snapped[0], "Ω");
    mtest::report ("optymalizator: osiągnięte napięcie", r2.achieved[0], "V");
    CHECK (std::abs (r2.achieved[0] - 6.0) < 0.35);
    mtest::report ("optymalizator: liczba symulacji", r.evaluations + r2.evaluations, "");
}

MTEST (ComponentDesigner_CurvesAndModelCards)
{
    std::string kind;
    const auto prm = tools::modelParameters ("2N3904", kind);
    CHECK (kind == "NPN");
    CHECK (std::abs (prm.at ("BF") - 416.4) < 1e-6);
    models::BjtParams b; b.is = prm.at ("IS"); b.bf = prm.at ("BF"); b.vaf = prm.at ("VAF");
    const auto cf = tools::bjtCurves (b);
    CHECK (cf.x.size() == 5);
    // in the active region Ic ~ beta * Ib
    const double icTop = cf.y[4][60];
    mtest::report ("projektant: Ic przy Ib max, Uce 11 V", icTop, "mA");
    CHECK (icTop > 18.0 && icTop < 26.0);
    const auto tri = tools::triodeCurves (models::triode12AX7());
    CHECK (tri.y[0].back() > tri.y[1].back());
    const auto d = tools::diodeCurves (2.52e-9, 1.752, 0.568);
    double v1ma = 0;
    for (size_t i = 0; i < d.x[0].size(); ++i) if (d.y[0][i] >= 1e-3) { v1ma = d.x[0][i]; break; }
    mtest::report ("projektant: 1N4148 napięcie przy 1 mA", v1ma, "V");
    CHECK (v1ma > 0.55 && v1ma < 0.7);
    // a new part from the designer parses and simulates
    auto mine = prm;
    mine["BF"] = 120.0;
    const auto card = tools::modelCard ("NPN", "MOJ_3904", mine);
    SpiceParser::setUserLibrary (card);
    Circuit c; OpResult op;
    const bool ok = simulateOp ("* t\nV1 c 0 DC 5\nRB c b 100k\nQ1 c b 0 MOJ_3904\n.op\n.end\n", c, op);
    SpiceParser::setUserLibrary ("");
    CHECK (ok);
    const auto tcard = tools::modelCard ("TRIODE", "MOJA_LAMPA", { { "MU", 50.0 }, { "KG1", 900.0 } });
    SpiceParser::setUserLibrary (tcard);
    Circuit c2; OpResult op2;
    const bool ok2 = simulateOp ("* t\nVB b 0 DC 200\nRA b p 100k\nXV p 0 k MOJA_LAMPA\nRK k 0 1k\n.op\n.end\n", c2, op2);
    SpiceParser::setUserLibrary ("");
    CHECK (ok2);
}

//==============================================================================
#include "../Source/Core/Engine/HardwareMatch.h"
#include "../Source/Core/Engine/Measurement.h"
#include <chrono>

namespace
{
    engine::EngineParams hwParams (engine::ModelId m, double drive, double harm)
    {
        engine::EngineParams p;
        p.model = m; p.drive = drive; p.harmonics = harm;
        p.noise = 0.0; p.drift = 0.0; p.randomization = 0.0; p.oversampling = 2; p.highQuality = false;
        p.matching = true; p.stereoRealism = 0.0;
        return p;
    }
}

MTEST (Hardware_CalibrationAnalysisFindsDelayGainAndHarmonics)
{
    using namespace engine;
    const double fs = 48000.0;
    const auto p = hwParams (ModelId::TubePreampAX7, 0.7, 0.6);
    const auto t0 = std::chrono::steady_clock::now();
    const auto direct = lab::measureEngineFeatures (p, fs);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    mtest::report ("jeden pomiar sygnałem testowym (4.5 s audio)", secs, "s");
    // the "recording": 3217 samples of interface latency, -6 dB, inverted polarity, a little noise
    const auto sig = lab::makeCalibrationSignal (fs);
    std::vector<double> l, r;
    lab::render (p, fs, sig, sig, l, r, 512, 0x5EEDull);
    std::vector<double> rec (l.size() + 6000, 0.0);
    std::uint32_t s = 12345;
    for (size_t i = 0; i < rec.size(); ++i)
    {
        s = s * 1664525u + 1013904223u;
        rec[i] = 1e-5 * ((s >> 8) / 16777216.0 - 0.5);
        if (i >= 3217 && i - 3217 < l.size()) rec[i] += -0.5 * l[i - 3217];
    }
    const auto hw = lab::analyseCalibration (rec, fs);
    CHECK (hw.ok);
    mtest::report ("wykryte opóźnienie (latencja interfejsu + wtyczki)", hw.delay - direct.delay, "próbek");
    CHECK (hw.delay - direct.delay == 3217);
    CHECK (hw.inverted != direct.inverted);
    mtest::report ("wzmocnienie względem bezpośredniego pomiaru", hw.gainDb[0] - direct.gainDb[0], "dB");
    CHECK (std::abs (hw.gainDb[0] - direct.gainDb[0] + 6.0206) < 0.05);
    mtest::report ("H2 przy -10 dBFS", hw.h2Db[5], "dBc");
    mtest::report ("THD przy -4 dBFS", hw.thdPct[6], "%");
    CHECK (std::abs (hw.h2Db[5] - direct.h2Db[5]) < 0.5);
    double maxResp = 0.0;
    for (size_t i = 0; i < hw.respDb.size(); ++i) maxResp = std::max (maxResp, std::abs (hw.respDb[i] - direct.respDb[i]));
    mtest::report ("największa różnica charakterystyki częstotliwościowej", maxResp, "dB");
    CHECK (maxResp < 0.3);
    CHECK (lab::featureDistance (hw, direct, false) < 0.2);
}

MTEST (Hardware_FitLearnsTheDevice)
{
    using namespace engine;
    const double fs = 48000.0;
    // the "real device": a pushed 12AX7 preamp with an output 4 dB hotter
    auto dev = hwParams (ModelId::TubePreampAX7, 0.78, 0.7);
    dev.outputTrimDb = 4.0;
    const auto target = lab::measureEngineFeatures (dev, fs);
    auto start = hwParams (ModelId::TubePreampAX7, 0.5, 0.5);
    const auto fit = lab::fitToHardware (target, start, fs, {}, 45);
    for (const auto& l : fit.log) mtest::report (l.c_str(), 0.0, "");
    mtest::report ("błąd przed uczeniem", fit.errorBefore, "");
    mtest::report ("błąd po uczeniu", fit.errorAfter, "");
    CHECK (fit.ok);
    CHECK (fit.errorAfter < 0.25 * fit.errorBefore);
    mtest::report ("THD -4 dBFS: urządzenie", target.thdPct[6], "%");
    mtest::report ("THD -4 dBFS: wtyczka po uczeniu", fit.fitted.thdPct[6], "%");
    CHECK (std::abs (std::log (fit.fitted.thdPct[6] / target.thdPct[6])) < std::log (1.5));
    // same absolute gain after the output trim
    const auto after = lab::measureEngineFeatures ([&] { auto p = fit.params; p.noise = 0; p.drift = 0; p.randomization = 0; return p; }(), fs);
    mtest::report ("różnica wzmocnienia po trymie", after.gainDb[0] - target.gainDb[0], "dB");
    CHECK (std::abs (after.gainDb[0] - target.gainDb[0]) < 0.3);
}

MTEST (Hardware_IdentifiesTheCircuit)
{
    using namespace engine;
    const double fs = 48000.0;
    int correct = 0;
    for (auto m : { ModelId::PentodePre, ModelId::IronVintage, ModelId::DiscreteTransistor })
    {
        const auto target = lab::measureEngineFeatures (hwParams (m, 0.5, 0.5), fs);
        const auto ranks = lab::identifyCircuit (target, fs, {}, { 0.5 });
        CHECK (! ranks.empty());
        if (ranks.empty()) continue;
        mtest::report (modelNamePl (m), ranks[0].similarity, ranks[0].model == m ? "% podobieństwa - rozpoznany" : "% - POMYŁKA");
        mtest::report ("  drugi kandydat", ranks[1].similarity, modelNamePl (ranks[1].model));
        if (ranks[0].model == m) ++correct;
    }
    CHECK (correct == 3);
}

MTEST (Benchmark_ReportsEveryModel)
{
    const auto rows = engine::lab::benchmark (48000.0, 0.05);
    CHECK (rows.size() == static_cast<size_t> (engine::ModelId::Count) + 2);
    for (const auto& r : rows) CHECK (r.cpu[0] > 0.0 && r.cpu[3] > r.cpu[0]);
    mtest::report ("benchmark: wiersze", static_cast<double> (rows.size()), "");
    mtest::report ("benchmark: preamp lampowy x4 (µs/próbkę)", rows[3].usPerSample[2], "");
}

//==============================================================================
// Etap 4 known limitation, fixed in Etap 5: transistor stages at extreme settings
MTEST (Transistor_ExtremeSettingsStayCoherent)
{
    using namespace engine;
    const double fs = 48000.0;
    const int n = static_cast<int> (2.0 * fs);
    std::vector<double> hits (static_cast<size_t> (n)), nudged (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
    {
        const double th = std::fmod (i / fs, 0.5);
        hits[static_cast<size_t> (i)] = 0.9 * std::exp (-th / 0.07) * std::sin (constants::twoPi * (55.0 + 90.0 * std::exp (-th / 0.01)) * th)
                                      + 0.4 * std::exp (-th / 0.0015) * std::sin (constants::twoPi * 3000.0 * th);
        nudged[static_cast<size_t> (i)] = hits[static_cast<size_t> (i)] + 1e-9 * ((i * 7919) % 13 - 6);
    }
    auto corrOf = [&] (const std::vector<double>& l, const std::vector<double>& r, double& lvl)
    {
        double ll = 0, rr = 0, lr = 0;
        for (size_t i = l.size() / 2; i < l.size(); ++i) { ll += l[i] * l[i]; rr += r[i] * r[i]; lr += l[i] * r[i]; }
        lvl = 10.0 * std::log10 (ll / rr);
        return lr / std::sqrt (ll * rr);
    };
    double worst = 1.0, worstLvl = 0.0, worstChaos = 1.0;
    for (int m : { 0, 6, -1 })
        for (double h : { 0.7, 0.85, 1.0 })
        {
            EngineParams p;
            if (m >= 0) p.model = static_cast<ModelId> (m);
            else { p.mode = EngineMode::Matrix; p.matrix[0].type = StageType::BjtClassA; }   // bare class-A stage in the matrix
            p.drive = 1.0; p.harmonics = h; p.dynamics = 0.7; p.sag = 0.55; p.stereoRealism = 0.3;
            std::vector<double> l, r;
            lab::render (p, fs, hits, hits, l, r);
            double lvl = 0.0;
            const double c = corrOf (l, r, lvl);
            worst = std::min (worst, c);
            worstLvl = std::max (worstLvl, std::abs (lvl));
            // sensitivity: identical twins, inputs differing by 1e-9
            p.stereoRealism = 0.0; p.noise = 0.0; p.drift = 0.0; p.matching = true; p.mismatch = 0.0; p.depth = 0.0; p.crosstalk = 0.0;
            lab::render (p, fs, hits, nudged, l, r);
            worstChaos = std::min (worstChaos, corrOf (l, r, lvl));
        }
    mtest::report ("WYSTEROWANIE 100%, uderzenia blisko 0 dBFS: najgorsza korelacja L/P", worst, "(Etap 4: od -0.3 do 0.8)");
    mtest::report ("najgorsza różnica poziomu L/P", worstLvl, "dB");
    mtest::report ("czułość na zaburzenie 1e-9 (bliźniaki): korelacja", worstChaos, "");
    CHECK (worst > 0.99);
    CHECK (worstLvl < 0.5);
    CHECK (worstChaos > 0.9999);
}
