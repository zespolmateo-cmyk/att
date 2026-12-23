// Etap 4 verification: Stereo Reality Engine, thermal coupling of the channels, transient analyser,
// Analog DNA (generator, code, crossover, fingerprint)
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Engine/AnalogEngine.h"
#include "../Source/Core/Engine/Measurement.h"
#include "../Source/Core/Engine/AnalogDna.h"

#include <memory>

using namespace mateo;
using namespace mateo::engine;

static const double kFs4 = 48000.0;

static EngineParams twinParams()
{
    EngineParams p;
    p.model = ModelId::TubePreampAX7;
    p.noise = 0.0; p.drift = 0.0; p.depth = 0.0; p.crosstalk = 0.0;
    p.matching = true; p.mismatch = 0.0;
    p.oversampling = 4;
    return p;
}

static void renderSine (const EngineParams& p, double hz, double amp, std::vector<double>& oL, std::vector<double>& oR, double seconds = 0.5)
{
    const int n = static_cast<int> (seconds * kFs4);
    std::vector<double> in (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i) in[static_cast<size_t> (i)] = amp * std::sin (constants::twoPi * hz * i / kFs4);
    lab::render (p, kFs4, in, in, oL, oR);
}

//==============================================================================
MTEST (StereoReality_OffKeepsTwinsIdentical)
{
    auto p = twinParams();
    std::vector<double> l, r;
    renderSine (p, 1000.0, 0.3, l, r);
    double d = 0.0;
    for (size_t i = 0; i < l.size(); ++i) d = std::max (d, std::abs (l[i] - r[i]));
    mtest::report ("realism 0: max |L-R| for a mono input", d, "");
    CHECK (d < 1e-12);
}

MTEST (StereoReality_SmallPhysicalDifferences)
{
    auto p = twinParams();
    p.stereoRealism = 1.0;
    for (double hz : { 1000.0, 10000.0 })
    {
        std::vector<double> l, r;
        renderSine (p, hz, 0.1, l, r);
        // phase and level difference from the DFT projection at the test frequency (last half)
        const size_t a = l.size() / 2;
        double lc = 0, ls = 0, rc = 0, rs = 0;
        for (size_t i = a; i < l.size(); ++i)
        {
            const double w = constants::twoPi * hz * static_cast<double> (i) / kFs4;
            lc += l[i] * std::cos (w); ls += l[i] * std::sin (w);
            rc += r[i] * std::cos (w); rs += r[i] * std::sin (w);
        }
        double phase = (std::atan2 (ls, lc) - std::atan2 (rs, rc)) * 180.0 / constants::pi;
        while (phase > 180.0) phase -= 360.0;
        while (phase < -180.0) phase += 360.0;
        const double levelDb = 10.0 * std::log10 ((lc * lc + ls * ls) / (rc * rc + rs * rs));
        mtest::report (hz < 5000 ? "realism 100 %: L/R phase at 1 kHz" : "realism 100 %: L/R phase at 10 kHz", phase, "deg");
        mtest::report (hz < 5000 ? "realism 100 %: L/R level at 1 kHz" : "realism 100 %: L/R level at 10 kHz", levelDb, "dB");
        CHECK (std::abs (phase) < (hz < 5000 ? 2.0 : 8.0));
        CHECK (std::abs (levelDb) < 0.5);
        if (hz > 5000) CHECK (std::abs (phase) > 0.3);
    }
    // saturation differs a little between the channels (the drive asymmetry), the sum stays mono safe
    std::vector<double> l, r;
    renderSine (p, 1000.0, 0.5, l, r);
    double diff = 0.0, peak = 0.0;
    for (size_t i = l.size() / 2; i < l.size(); ++i) { diff = std::max (diff, std::abs (l[i] - r[i])); peak = std::max (peak, std::abs (l[i])); }
    mtest::report ("realism 100 %: max |L-R| / peak at -6 dBFS", diff / peak, "");
    CHECK (diff > 1e-4 * peak);
    CHECK (std::abs (lab::measureMonoLoss (p, kFs4)) < 0.3);
    CHECK (lab::checkDeterministic (p, kFs4));
    CHECK (lab::checkBypassExact (p, kFs4));
}

MTEST (StereoReality_PushedTransistorStaysCoherent)
{
    // regression: a pushed transistor stage (drive 75 %, harmonics 70 %) on loud drum hits used to
    // latch differently in the two channels (fully bypassed emitter, too little feedback)
    EngineParams p;
    p.model = ModelId::DiscreteTransistor;
    p.drive = 0.75; p.harmonics = 0.7; p.dynamics = 0.7; p.sag = 0.55;
    p.stereoRealism = 0.3;
    const int n = static_cast<int> (2.0 * kFs4);
    std::vector<double> in (static_cast<size_t> (n)), l, r;
    for (int i = 0; i < n; ++i)
    {
        const double th = std::fmod (i / kFs4, 0.5);
        in[static_cast<size_t> (i)] = 0.45 * std::exp (-th / 0.07) * std::sin (constants::twoPi * (55.0 + 90.0 * std::exp (-th / 0.01)) * th)
                                    + 0.2 * std::exp (-th / 0.0015) * std::sin (constants::twoPi * 3000.0 * th);
    }
    lab::render (p, kFs4, in, in, l, r);
    double ll = 0, rr = 0, lr = 0;
    for (size_t i = l.size() / 2; i < l.size(); ++i) { ll += l[i] * l[i]; rr += r[i] * r[i]; lr += l[i] * r[i]; }
    const double corr = lr / std::sqrt (ll * rr), lvl = 10.0 * std::log10 (ll / rr);
    mtest::report ("pushed transistor on drum hits: L/R correlation", corr, "");
    mtest::report ("pushed transistor on drum hits: L/R level", lvl, "dB");
    CHECK (corr > 0.98);
    CHECK (std::abs (lvl) < 1.0);
}

MTEST (StereoReality_ThermalCouplingBetweenChannels)
{
    double tR[2] {};
    for (int k = 0; k < 2; ++k)
    {
        auto p = twinParams();
        p.model = ModelId::TubeWarmAU7;
        p.drive = 0.9;
        p.stereoRealism = k == 0 ? 0.0 : 1.0;
        AnalogEngine e;
        e.setParams (p);
        e.prepare (kFs4, 512);
        std::vector<double> l (512), r (512, 0.0);
        double* ch[2] = { l.data(), r.data() };
        for (int b = 0; b < 1500; ++b)       // 16 s: the left channel is driven hard, the right is silent
        {
            for (int i = 0; i < 512; ++i) { l[static_cast<size_t> (i)] = 0.9 * std::sin (0.13 * (b * 512 + i)); r[static_cast<size_t> (i)] = 0.0; }
            e.process (ch, 2, 512);
        }
        tR[k] = e.stageTempK (1, PosAmpA) - (p.ambientC + constants::zeroCelsius);
        mtest::report (k == 0 ? "driven L stage temperature rise" : "driven L stage temperature rise (coupled)",
                       e.stageTempK (0, PosAmpA) - (p.ambientC + constants::zeroCelsius), "K");
    }
    mtest::report ("silent R temperature rise, no coupling", tR[0], "K");
    mtest::report ("silent R temperature rise, realism 100 %", tR[1], "K");
    CHECK (tR[1] > tR[0] + 0.05);   // the silent channel is warmed by its neighbour
}

MTEST (Transients_AnalyserMeasuresSoftening)
{
    auto run = [] (const EngineParams& p, int& count, float& avg)
    {
        AnalogEngine e;
        e.setParams (p);
        e.prepare (kFs4, 256);
        std::vector<double> l (256), r (256);
        double* ch[2] = { l.data(), r.data() };
        const int hits = 8, period = static_cast<int> (0.25 * kFs4);
        for (int s = 0; s < hits * period; s += 256)
        {
            for (int i = 0; i < 256; ++i)
            {
                const int t = (s + i) % period;
                const double x = 0.5 * std::exp (-t / (0.05 * kFs4)) * std::sin (constants::twoPi * 110.0 * t / kFs4)
                               + 0.3 * std::exp (-t / (0.002 * kFs4)) * std::sin (constants::twoPi * 2500.0 * t / kFs4);
                l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = x;
            }
            e.process (ch, 2, 256);
        }
        count = e.diagnostics().transCount.load();
        avg = e.diagnostics().transAvgCrestChangeDb.load();
    };
    EngineParams clean;
    clean.mode = EngineMode::FullChain;
    clean.slotIn = clean.slotA = clean.slotB = clean.slotOut = StageType::None;
    clean.noise = 0.0; clean.drift = 0.0; clean.depth = 0.0;
    int n0 = 0, n1 = 0, n2 = 0; float a0 = 0, a1 = 0, a2 = 0;
    run (clean, n0, a0);
    // an overdriven triode flattens the peaks (softening)
    EngineParams tube;
    tube.model = ModelId::TubePreampAX7;
    tube.drive = 1.0; tube.noise = 0.0; tube.drift = 0.0; tube.depth = 0.0;
    run (tube, n1, a1);
    // a compressor whose attack lets the first milliseconds through makes the hit punchier
    auto fet = clean;
    fet.compType = StageType::CompFet;
    fet.comp.threshold = -30.0; fet.comp.ratio = 20.0; fet.comp.attackMs = 0.5; fet.comp.releaseMs = 60.0;
    run (fet, n2, a2);
    mtest::report ("transients detected (8 hits), clean", n0, "");
    mtest::report ("crest change, clean chain", a0, "dB");
    mtest::report ("crest change, overdriven 12AX7", a1, "dB");
    mtest::report ("crest change, FET compressor (attack 0.5 ms)", a2, "dB");
    CHECK (n0 >= 7 && n0 <= 8);
    CHECK (std::abs (a0) < 0.6);
    CHECK (a1 < a0 - 1.5);
    CHECK (a2 > a0 + 1.0);
}

MTEST (Transients_NoFalseAlarmsOnSustainedTones)
{
    // a sung-vowel-like saw (196 Hz) with a slow syllable envelope: no attacks, no detections
    EngineParams p;
    p.noise = 0.0; p.drift = 0.0;
    AnalogEngine e;
    e.setParams (p);
    e.prepare (kFs4, 256);
    std::vector<double> l (256), r (256);
    double* ch[2] = { l.data(), r.data() };
    double ph = 0.0;
    for (int s = 0; s < static_cast<int> (3.0 * kFs4); s += 256)
    {
        for (int i = 0; i < 256; ++i)
        {
            const double t = (s + i) / kFs4;
            ph += 196.0 / kFs4; if (ph >= 1.0) ph -= 1.0;
            const double env = 0.55 + 0.45 * std::sin (constants::twoPi * 1.7 * t);
            l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.3 * env * (2.0 * ph - 1.0) * std::min (1.0, t / 0.05);
        }
        e.process (ch, 2, 256);
    }
    const int n = e.diagnostics().transCount.load();
    mtest::report ("detections on a sustained vowel (3 s)", n, "");
    CHECK (n <= 1);
}

//==============================================================================
MTEST (Dna_GeneratorIsDeterministicAndBounded)
{
    dna::Genome g;
    g.genes = { 80, 70, 40, 20, 60, 30 };
    g.mutation = 60; g.seed = 1234;
    const dna::Values cur;
    const auto a = dna::generate (g, cur, {});
    const auto b = dna::generate (g, cur, {});
    CHECK (a.size() == b.size());
    bool same = a.size() == b.size(), inRange = true;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) same = same && a[i].after == b[i].after && a[i].id == b[i].id;
    for (const auto& c : a)
        for (const auto& p : dna::paramTable())
            if (c.id == p.id) inRange = inRange && c.after >= p.lo - 1e-9 && c.after <= p.hi + 1e-9;
    CHECK (same);
    CHECK (inRange);
    g.seed = 4321;
    const auto c = dna::generate (g, cur, {});
    bool differs = false;
    for (size_t i = 0; i < std::min (a.size(), c.size()); ++i) differs = differs || a[i].after != c[i].after;
    CHECK (differs);
    mtest::report ("parameters changed by one genome", static_cast<double> (a.size()), "");
}

MTEST (Dna_GenesMoveTheRightParameters)
{
    dna::Genome lo, hi;
    lo.mutation = hi.mutation = 0;
    lo.genes[dna::Saturation] = 0; hi.genes[dna::Saturation] = 100;
    auto val = [] (const std::vector<dna::Change>& v, const char* id) { for (const auto& c : v) if (c.id == id) return c.after; return -1.0; };
    const dna::Values cur { { "drive", 0.0 }, { "harmonics", 0.0 }, { "depth", 0.0 } };
    const auto a = dna::generate (lo, cur, {}), b = dna::generate (hi, cur, {});
    mtest::report ("NASYCENIE 0 -> 100: drive", val (b, "drive") - val (a, "drive"), "%");
    CHECK (val (b, "drive") > val (a, "drive") + 30.0);
    CHECK (val (b, "harmonics") > val (a, "harmonics") + 20.0);
    // all genes at 50 and no mutation -> the neutral values, attributed to no gene
    dna::Genome n; n.mutation = 0;
    for (const auto& c : dna::generate (n, {}, {}))
        for (const auto& p : dna::paramTable())
            if (c.id == p.id) CHECK (std::abs (c.after - p.neutral) < 0.051);
    // the responsible gene is reported
    dna::Genome sp; sp.mutation = 0; sp.genes[dna::Space] = 100;
    for (const auto& c : dna::generate (sp, cur, {}))
        if (c.id == "depth") CHECK (c.gene == dna::Space);
}

MTEST (Dna_LocksAndCode)
{
    dna::Genome g;
    g.genes = { 10, 90, 55, 77, 3, 100 };
    g.family = 4; g.mutation = 33; g.seed = 40001;
    const std::string code = dna::encode (g);
    mtest::report ("DNA code length", static_cast<double> (code.size()), "");
    dna::Genome back;
    CHECK (dna::decode (code, back));
    bool equal = back.family == g.family && back.mutation == g.mutation && back.seed == g.seed;
    for (int k = 0; k < dna::kGenes; ++k) equal = equal && back.genes[static_cast<size_t> (k)] == g.genes[static_cast<size_t> (k)];
    CHECK (equal);
    std::string bad = code;
    bad[6] = bad[6] == '0' ? '1' : '0';
    CHECK (! dna::decode (bad, back));
    CHECK (! dna::decode ("DNA-1234", back));

    const dna::Values cur { { "drive", 42.0 }, { "noise", 0.0 } };
    const auto changes = dna::generate (g, cur, { "drive" });
    bool lockedListed = false, driveKept = false, modelChosen = false;
    for (const auto& c : changes)
    {
        if (c.id == "drive") { lockedListed = c.locked; driveKept = c.after == 42.0; }
        if (c.id == "model") modelChosen = c.after >= 0.0;
    }
    CHECK (lockedListed && driveKept);
    CHECK (modelChosen);
}

MTEST (Dna_CrossoverInheritsFromParents)
{
    dna::Values a, b;
    for (const auto& p : dna::paramTable()) { a.push_back ({ p.id, p.lo }); b.push_back ({ p.id, p.hi }); }
    a.push_back ({ "mode", 0 }); a.push_back ({ "model", 3 });
    b.push_back ({ "mode", 2 }); b.push_back ({ "model", 6 });
    const auto x = dna::crossover (a, b, 77, 0.0, {}, {});
    int fromA = 0, fromB = 0, invalid = 0;
    for (const auto& c : x)
    {
        if (c.id == "mode" || c.id == "model") continue;
        const double va = dna::valueOf (a, c.id), vb = dna::valueOf (b, c.id);
        if (std::abs (c.after - va) < 0.06) ++fromA;
        else if (std::abs (c.after - vb) < 0.06) ++fromB;
        else ++invalid;
    }
    mtest::report ("crossover: genes from A", fromA, "");
    mtest::report ("crossover: genes from B", fromB, "");
    CHECK (invalid == 0);
    CHECK (fromA > 2 && fromB > 2);
}

MTEST (Dna_FingerprintFollowsTheCircuit)
{
    EngineParams base;
    base.model = ModelId::TubePreampAX7;
    base.oversampling = 2;
    auto low = base; low.drive = 0.2; low.depth = 0.0; low.stereoRealism = 0.0; low.mismatch = 0.0; low.crosstalk = 0.0;
    auto high = base; high.drive = 0.85; high.depth = 0.85; high.stereoRealism = 1.0; high.mismatch = 0.9; high.crosstalk = 0.7;
    const auto a = lab::measureDna (low, kFs4);
    const auto b = lab::measureDna (high, kFs4);
    mtest::report ("fingerprint NASYCENIE, drive 20 % / 85 %", a.genes[1], "");
    mtest::report ("                                       ", b.genes[1], "");
    mtest::report ("fingerprint PRZESTRZEŃ, flat / wide", a.genes[2], "");
    mtest::report ("                                   ", b.genes[2], "");
    mtest::report ("even/odd harmonics (12AX7)", a.evenOddDb, "dB");
    mtest::report ("side/mid for a mono input (wide)", b.sideDb, "dB");
    CHECK (b.genes[1] > a.genes[1] + 15.0);
    CHECK (b.genes[2] > a.genes[2] + 15.0);
    CHECK (a.evenOddDb > 0.0);   // a single-ended triode is dominated by the 2nd harmonic
    for (double g : b.genes) CHECK (g >= 0.0 && g <= 100.0);
}
