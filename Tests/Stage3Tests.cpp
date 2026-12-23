// Etap 3 verification: Analog Matrix (impedance interaction, parallel lanes, safety) and the
// Circuit-to-Audio translator (real-time netlist vs the laboratory solver)
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Engine/AnalogEngine.h"
#include "../Source/Core/Engine/Measurement.h"
#include "../Source/Core/Circuit/SpiceParser.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

using namespace mateo;
using namespace mateo::engine;

static const double kFs3 = 48000.0;

static EngineParams matrixParams()
{
    EngineParams p;
    p.mode = EngineMode::Matrix;
    for (auto& m : p.matrix) m = MatrixSlot();
    p.depth = 0.0; p.crosstalk = 0.0; p.noise = 0.0; p.drift = 0.0;
    p.oversampling = 4;
    return p;
}

static double respAt3 (const std::vector<lab::FreqPoint>& r, double hz)
{
    double best = 1e9, v = 0.0;
    for (const auto& f : r) if (std::abs (std::log (f.hz / hz)) < best) { best = std::abs (std::log (f.hz / hz)); v = f.magDb; }
    return v;
}

// steady-state RMS of a stage driven by a sine (stage prepared at fsOs)
static double stageRms (Stage& s, double fsOs, double hz, double amp, double seconds = 0.25)
{
    const int n = static_cast<int> (seconds * fsOs), skip = n / 2;
    StageEnv env;
    env.noiseA = 0.0;
    double e = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double y = s.process (amp * std::sin (constants::twoPi * hz * i / fsOs), env);
        if (i >= skip) e += y * y;
    }
    return std::sqrt (e / (n - skip));
}

//==============================================================================
MTEST (Matrix_TubeLoadedByNextDevice)
{
    // the same 12AX7 stage: light load (FET-input buffer, 1 Mohm) vs the 600 ohm input of a passive EQ
    auto p = matrixParams();
    p.matrix[0].type = StageType::Tube12AX7;
    p.matrix[1].type = StageType::OpAmpModern;
    const auto light = lab::measureThd (p, kFs3, 1000.0, -8.0);
    p.matrix[1].type = StageType::EqPassive;
    const auto heavy = lab::measureThd (p, kFs3, 1000.0, -8.0);
    mtest::report ("12AX7 into 1 Mohm (FET buffer) THD", light.thdPercent, "%");
    mtest::report ("12AX7 into 600 ohm (passive EQ) THD", heavy.thdPercent, "%");
    CHECK (heavy.thdPercent > 1.5 * light.thdPercent);
}

MTEST (Matrix_TransformerDrivenByHighImpedance)
{
    // a steel transformer driven by a low-impedance op-amp vs by the plate of a 12AX7
    auto p = matrixParams();
    p.matrix[0].type = StageType::OpAmpModern;
    p.matrix[1].type = StageType::TransformerSteel;
    const std::vector<double> f { 20, 40, 1000, 15000 };
    const auto lowZ = lab::measureResponse (p, kFs3, f, -30.0);
    p.matrix[0].type = StageType::Tube12AX7;
    const auto highZ = lab::measureResponse (p, kFs3, f, -30.0);
    const double l20 = respAt3 (lowZ, 20) - respAt3 (lowZ, 1000), h20 = respAt3 (highZ, 20) - respAt3 (highZ, 1000);
    const double l15 = respAt3 (lowZ, 15000) - respAt3 (lowZ, 1000), h15 = respAt3 (highZ, 15000) - respAt3 (highZ, 1000);
    mtest::report ("op-amp -> steel: 20 Hz rel. 1 kHz", l20, "dB");
    mtest::report ("12AX7  -> steel: 20 Hz rel. 1 kHz", h20, "dB");
    mtest::report ("op-amp -> steel: 15 kHz rel. 1 kHz", l15, "dB");
    mtest::report ("12AX7  -> steel: 15 kHz rel. 1 kHz", h15, "dB");
    CHECK (std::abs (h20 - l20) > 0.5 || std::abs (h15 - l15) > 0.5);   // the interface audibly changes the response
}

MTEST (Matrix_ImpedancesReported)
{
    auto p = matrixParams();
    p.matrix[0].type = StageType::Tube12AX7;
    p.matrix[1].type = StageType::TransformerNickel;
    p.matrix[2].type = StageType::OpAmpConsole;
    AnalogEngine e;
    e.setParams (p);
    e.prepare (kFs3, 512);
    std::vector<double> l (512, 0.0), r (512, 0.0);
    double* ch[2] = { l.data(), r.data() };
    e.process (ch, 2, 512);
    auto& d = e.diagnostics();
    const double tubeOut = d.zOutOhms[1].load(), tubeLoad = d.zLoadOhms[1].load();
    const double txLoad = d.zLoadOhms[2].load(), opOut = d.zOutOhms[3].load();
    mtest::report ("12AX7 output impedance", tubeOut, "ohm");
    mtest::report ("12AX7 load (nickel 1:2 primary)", tubeLoad, "ohm");
    mtest::report ("transformer load (op-amp input)", txLoad, "ohm");
    mtest::report ("op-amp output impedance", opOut, "ohm");
    CHECK (tubeOut > 10e3 && tubeOut < 80e3);
    CHECK (tubeLoad > 100.0 && tubeLoad < 10e3);    // 10 k reflected through 1:2 -> ~2.5 k + winding
    CHECK (std::abs (txLoad - 10e3) < 1.0);
    CHECK (opOut < 200.0);
}

MTEST (Matrix_ParallelLanesAndBlend)
{
    auto p = matrixParams();
    p.matrixParallel = true;
    p.matrix[0].type = StageType::Tube12AX7;        // lane A: tube; lane B: empty (clean)
    p.drive = 0.5;
    p.matrixBlend = 0.0;
    const auto a = lab::measureThd (p, kFs3, 1000.0, -6.0);
    p.matrixBlend = 1.0;
    const auto b = lab::measureThd (p, kFs3, 1000.0, -6.0);
    p.matrixBlend = 0.5;
    const auto m = lab::measureThd (p, kFs3, 1000.0, -6.0);
    mtest::report ("lane A only (tube) THD", a.thdPercent, "%");
    mtest::report ("lane B only (clean) THD", b.thdPercent, "%");
    mtest::report ("50 % blend THD", m.thdPercent, "%");
    CHECK (a.thdPercent > 5.0 * b.thdPercent);
    CHECK (m.thdPercent < a.thdPercent && m.thdPercent > b.thdPercent);
    // the clean lane keeps the level (summing amplifier normalised)
    const std::vector<double> f { 1000 };
    auto q = p;
    q.matrixBlend = 1.0;
    const auto r = lab::measureResponse (q, kFs3, f, -30.0);
    mtest::report ("clean lane level at 1 kHz", r[0].magDb, "dB");
    CHECK (std::abs (r[0].magDb) < 1.0);
}

MTEST (Matrix_EveryDeviceSafeAndExact)
{
    // all 20 device types spread over the two lanes, abused at +24 dBFS
    const StageType all[] = { StageType::TransformerNickel, StageType::Tube12AX7, StageType::EqPassive, StageType::CompOpto,
                              StageType::PentodeEF86, StageType::BjtClassA, StageType::EqConsole, StageType::CompFet,
                              StageType::OpAmpVintage, StageType::CompVariMu, StageType::TransformerVintage, StageType::BjtModern,
                              StageType::OpAmpDiscrete, StageType::CompVca, StageType::Tube12AU7, StageType::TransformerSteel };
    for (int set = 0; set < 2; ++set)
    {
        auto p = matrixParams();
        p.matrixParallel = set == 1;
        for (int k = 0; k < 8; ++k) { p.matrix[static_cast<size_t> (k)].type = all[set * 8 + k]; p.matrix[static_cast<size_t> (k)].trimDb = (k % 3 - 1) * 6.0; }
        p.noise = 0.5; p.drift = 0.3;
        const auto st = lab::measureStability (p, kFs3);
        mtest::report (set == 0 ? "8 devices in series: max output" : "2 parallel lanes: max output", st.maxOutput, "");
        CHECK (st.finite);
        CHECK (st.maxOutput < 64.0);
        CHECK (lab::checkBypassExact (p, kFs3));
        CHECK (lab::checkMixZeroExact (p, kFs3));
        CHECK (lab::checkDeterministic (p, kFs3));
    }
}

MTEST (Matrix_RelayOffRemovesDevice)
{
    auto p = matrixParams();
    p.matrix[0].type = StageType::Tube12AX7;
    p.matrix[0].on = false;
    StageType types[kChainPositions];
    AnalogEngine::chainFor (p, types);
    CHECK (types[1] == StageType::None);
    p.matrix[0].on = true;
    AnalogEngine::chainFor (p, types);
    CHECK (types[1] == StageType::Tube12AX7);
    CHECK (types[PosSum] == StageType::None);
    p.matrixParallel = true;
    AnalogEngine::chainFor (p, types);
    CHECK (types[PosSum] == StageType::OpAmpConsole);
}

//==============================================================================
static const char* kRcNet = "* RC\nVIN in 0 SIN(0 1 1k) AC 1\nR1 in out 1k\nC1 out 0 159.15n\n.probe V(out)\n";

MTEST (Translator_RCLowpassMatchesAnalytic)
{
    NetlistInfo info;
    auto st = NetlistStage::compile (kRcNet, info);
    CHECK (st != nullptr);
    if (! st) return;
    mtest::report ("RC: unknowns", info.unknowns, "");
    StageControls c; c.zSource = 1.0; c.zLoad = 1e9;
    const double fsOs = 96000.0;
    st->prepare (fsOs);
    st->configure (c);
    st->reset();
    const double a100 = stageRms (*st, fsOs, 100.0, 0.1, 0.4);
    st->reset();
    const double a1k = stageRms (*st, fsOs, 1000.0, 0.1);
    const double ratio = gainToDb (a100 / a1k);
    mtest::report ("RC 1 kHz: level 100 Hz vs 1 kHz", ratio, "dB");
    CHECK_NEAR (ratio, 2.99, 0.2);
    mtest::report ("RC: measured Zin at 1 kHz", info.zin, "ohm");
    CHECK_NEAR (info.zin, 1414.2, 20.0);   // R + 1/(jwC) at fc: |1k - j1k|
}

MTEST (Translator_DiodeClipperMatchesLabTransient)
{
    const char* net = "* clipper\nVIN in 0 SIN(0 4 1k)\nR1 in out 2.2k\nD1 out 0 DX\nD2 0 out DX\n.model DX D(IS=2.52n N=1.752 RS=0.568)\n"
                      ".probe V(out)\n.audio norm=off\n";
    NetlistInfo info;
    auto st = NetlistStage::compile (net, info);
    CHECK (st != nullptr);
    if (! st) return;
    const double fsOs = 96000.0, dt = 1.0 / fsOs;
    StageControls c; c.zSource = 1.0; c.zLoad = 1e9; c.maxIterations = 8;
    st->prepare (fsOs);
    st->configure (c);
    st->reset();

    circuit::Circuit lab;
    const std::string labNet = "* clipper\nVIN in 0 SIN(0 4 1k)\nRS in a 1\nR1 a out 2.2k\nD1 out 0 DX\nD2 0 out DX\n.model DX D(IS=2.52n N=1.752 RS=0.568)\n";
    CHECK (circuit::SpiceParser::parse (labNet, lab).ok);
    lab.finalize();
    const auto tr = lab.transient (dt, 0.003, 0.0, { "V(out)" });
    CHECK (tr.ok);
    StageEnv env;
    double maxErr = 0.0, peak = 0.0;
    for (size_t i = 1; i < tr.time.size(); ++i)
    {
        const double y = st->process (4.0 * std::sin (constants::twoPi * 1000.0 * tr.time[i]), env);
        if (tr.time[i] < 0.0005) continue;
        maxErr = std::max (maxErr, std::abs (y - tr.data[0][i]));
        peak = std::max (peak, std::abs (tr.data[0][i]));
    }
    mtest::report ("clipper peak (lab .TRAN)", peak, "V");
    mtest::report ("real-time vs lab: max error", maxErr, "V");
    CHECK (peak > 0.4 && peak < 1.2);
    CHECK (maxErr < 0.02 * peak);
}

MTEST (Translator_TubeStageGainMatchesAc)
{
    const char* net = "* 12AX7\nVB bplus 0 DC 250\nVIN in 0 SIN(0 1 1k) AC 1\nCIN in g 47n\nRGS g grid 33k\nRG g 0 1Meg\n"
                      "XV1 plate grid k 12AX7\nRK k 0 1.5k\nCK k 0 22u\nRP bplus plate 100k\nCOUT plate out 100n\nRL out 0 220k\n"
                      ".probe V(out)\n.audio norm=off\n";
    NetlistInfo info;
    auto st = NetlistStage::compile (net, info);
    CHECK (st != nullptr);
    if (! st) return;
    circuit::Circuit lab;
    CHECK (circuit::SpiceParser::parse (net, lab).ok);
    lab.finalize();
    const auto ac = lab.ac (1, 1000.0, 1000.0001, { "V(out)" });
    const double labDb = gainToDb (std::abs (ac.data[0][0]));
    mtest::report ("12AX7 netlist: lab .AC gain at 1 kHz", labDb, "dB");
    const double fsOs = 96000.0;
    StageControls c; c.zSource = 1.0; c.zLoad = 1e9;
    st->prepare (fsOs);
    st->configure (c);
    st->reset();
    const double amp = 0.01;
    const double rms = stageRms (*st, fsOs, 1000.0, amp, 0.5);
    const double g = gainToDb (rms / (amp / std::sqrt (2.0)));
    mtest::report ("12AX7 netlist: real-time gain at 1 kHz", g, "dB");
    mtest::report ("12AX7 netlist: supply power", info.supplyW, "W");
    CHECK (std::abs (g - labDb) < 0.5);
    CHECK (labDb > 25.0 && labDb < 40.0);
    CHECK (st->rail() == RailType::TubeHT);
}

MTEST (Translator_ErrorsAreReported)
{
    NetlistInfo info;
    CHECK (NetlistStage::compile ("* no input\nR1 a 0 1k\n", info) == nullptr);
    CHECK (! info.message.empty());
    mtest::report ("missing input message length", static_cast<double> (info.message.size()), "");
    CHECK (NetlistStage::compile ("* bad\nVIN in 0 SIN(0 1 1k)\nR1 in out 1k\nQ1\n", info) == nullptr);
}

MTEST (Translator_InTheMatrixEngine)
{
    auto p = matrixParams();
    p.matrix[0].type = StageType::CustomNetlist;
    p.oversampling = 2;
    p.drive = 0.5;
    // without a netlist the slot passes the signal
    const std::vector<double> f { 1000 };
    const auto pass = lab::measureResponse (p, kFs3, f, -30.0);
    mtest::report ("empty netlist slot at 1 kHz", pass[0].magDb, "dB");
    CHECK (std::abs (pass[0].magDb) < 0.5);

    const char* net = "* 12AX7\nVB bplus 0 DC 250\nVIN in 0 SIN(0 1 1k) AC 1\nCIN in g 47n\nRGS g grid 33k\nRG g 0 1Meg\n"
                      "XV1 plate grid k 12AX7\nRK k 0 1.5k\nCK k 0 22u\nRP bplus plate 100k\nCOUT plate out 100n\nRL out 0 220k\n.probe V(out)\n";
    lab::setLabNetlist (net);
    const auto withNet = lab::measureResponse (p, kFs3, f, -30.0);
    mtest::report ("12AX7 netlist in slot 1 at 1 kHz (normalised)", withNet[0].magDb, "dB");
    CHECK (std::abs (withNet[0].magDb) < 1.0);
    const auto thd = lab::measureThd (p, kFs3, 1000.0, -6.0);
    mtest::report ("12AX7 netlist in the matrix: THD at -6 dBFS", thd.thdPercent, "%");
    CHECK (thd.thdPercent > 0.1);
    const auto st = lab::measureStability (p, kFs3);
    CHECK (st.finite);
    CHECK (lab::checkBypassExact (p, kFs3));
    mtest::report ("12AX7 netlist x2: CPU", lab::measureCpu (p, kFs3, 0.5), "% core");
    lab::setLabNetlist ("");
}

MTEST (Translator_LockFreeHandOver)
{
    // the message thread installs new netlists while the audio thread keeps processing
    auto p = matrixParams();
    p.matrix[0].type = StageType::CustomNetlist;
    p.oversampling = 1;
    AnalogEngine e;
    e.setParams (p);
    e.prepare (kFs3, 256);
    std::atomic<bool> stop { false };
    std::atomic<int> installed { 0 };
    std::thread msg ([&]
    {
        for (int i = 0; i < 6 && ! stop; ++i)
        {
            NetlistInfo info;
            if (auto b = NetlistBank::build (kRcNet, info)) { e.installNetlistBank (std::move (b)); ++installed; }
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }
    });
    std::vector<double> l (256), r (256);
    double* ch[2] = { l.data(), r.data() };
    bool finite = true;
    for (int blk = 0; blk < 2000; ++blk)
    {
        for (int i = 0; i < 256; ++i) l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.1 * std::sin (0.05 * (blk * 256 + i));
        e.process (ch, 2, 256);
        for (double v : l) finite = finite && std::isfinite (v);
        if (blk % 50 == 0) e.collectRetiredNetlist();
    }
    stop = true;
    msg.join();
    e.collectRetiredNetlist();
    mtest::report ("netlists handed over", installed.load(), "");
    CHECK (finite);
    CHECK (e.hasNetlist());
}
