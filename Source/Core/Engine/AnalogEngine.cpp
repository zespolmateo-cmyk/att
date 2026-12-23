// Mateo Engineering Studio Pro - ANALOG 3D ENGINE implementation
#include <algorithm>   // GCC 15: no longer included indirectly
#include <cstdint>   // GCC 15: no longer included indirectly
#include "AnalogEngine.h"

#include <chrono>
#include <cstring>

namespace mateo::engine
{

namespace
{
    constexpr int kSubBlock = 16;
    constexpr int kMaxFactor = 32;
    const int kFactors[6] = { 1, 2, 4, 8, 16, 32 };

    bool isLine (StageType t) { return t == StageType::InputLine || t == StageType::OutputLine; }
    bool isTransformer (StageType t)
    {
        return t == StageType::TransformerNickel || t == StageType::TransformerSteel || t == StageType::TransformerVintage;
    }
    // what the stage pool must hold at a position (the matrix slots accept every device)
    bool allowedAt (int pos, StageType t)
    {
        if (pos == PosInput) return t == StageType::InputLine;
        if (pos == PosOutput) return t == StageType::OutputLine;
        if (pos == PosSum) return t == StageType::OpAmpConsole;   // summing amplifier of the parallel lanes
        return ! isLine (t);
    }
    // FULL CHAIN keeps its fixed roles per position
    bool allowedInFullChain (int pos, StageType t)
    {
        if (isLine (t) || t == StageType::CustomNetlist || pos > PosOutTx) return false;
        if (pos == PosProc1 || pos == PosProc2) return isEqType (t) || isCompressorType (t);
        return ! isEqType (t) && ! isCompressorType (t);
    }

    using Clock = std::chrono::steady_clock;
}

AnalogEngine::AnalogEngine() = default;

AnalogEngine::~AnalogEngine()
{
    if (busGroup >= 0)
        SharedPowerBus::instance().release (busGroup, busSlot);
    delete pendingBank.exchange (nullptr);
    delete retiredBank.exchange (nullptr);
}

//==============================================================================
// Circuit-to-Audio translator: lock-free hand-over of compiled netlists
void AnalogEngine::installNetlistBank (std::unique_ptr<NetlistBank> bank)
{
    collectRetiredNetlist();
    delete pendingBank.exchange (bank.release());   // a bank not yet adopted is simply replaced
}

void AnalogEngine::installNetlistBankNow (std::unique_ptr<NetlistBank> bank)
{
    adoptBank (bank.release());
    collectRetiredNetlist();
}

void AnalogEngine::collectRetiredNetlist()
{
    delete retiredBank.exchange (nullptr);
}

void AnalogEngine::adoptBank (NetlistBank* b)
{
    std::unique_ptr<NetlistBank> old = std::move (currentBank);
    currentBank.reset (b);
    linkNetlistTargets();
    retiredBank.store (old.release());
    netlistLoaded = currentBank != nullptr;
    controlsValid = false;
    if (prepared) redesignSupply (true);
}

void AnalogEngine::linkNetlistTargets()
{
    const double fsOs = fs * kFactors[osIdx];
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < kMatrixSlots; ++k)
        {
            auto& slot = pool[static_cast<size_t> (ch)][static_cast<size_t> (1 + k)][static_cast<size_t> (StageType::CustomNetlist)];
            auto* proxy = static_cast<NetlistProxyStage*> (slot.get());
            if (proxy == nullptr) continue;
            Stage* target = currentBank ? currentBank->stages[static_cast<size_t> (ch)][static_cast<size_t> (k)].get() : nullptr;
            proxy->setTarget (target);
            if (target != nullptr) target->prepare (fsOs);
        }
}

// Port impedances of the Analog Matrix: every device drives the input impedance of the next one and
// is driven by the output impedance of the previous one (backward / forward pass, parallel lanes meet
// at the summing amplifier).
void AnalogEngine::computeImpedances (double* zl, double* zs) const noexcept
{
    for (int i = 0; i < kChainPositions; ++i) { zl[i] = 0.0; zs[i] = 0.0; }
    if (prm.mode != EngineMode::Matrix) return;
    const auto& c0 = chain[0];
    auto st = [&c0] (int pos) { return c0[static_cast<size_t> (pos)]; };
    const bool par = prm.matrixParallel && st (PosSum) != nullptr;
    int laneA[kMatrixSlots], laneB[kMatrixSlots], nA = 0, nB = 0;
    for (int pos = 1; pos <= kMatrixSlots; ++pos)
    {
        if (st (pos) == nullptr) continue;
        if (par && pos > kMatrixSlots / 2) laneB[nB++] = pos; else laneA[nA++] = pos;
    }
    const double rExt = logMap (1.0 - prm.load, 600.0, 100e3);
    // backward: loads
    zl[PosOutput] = rExt;
    double zNext = st (PosOutput) ? st (PosOutput)->inputImpedance (rExt) : rExt;
    if (par)
    {
        zl[PosSum] = zNext;
        zNext = st (PosSum)->inputImpedance (zNext);
    }
    auto backward = [&] (const int* lane, int n, double zEnd)
    {
        double z = zEnd;
        for (int i = n - 1; i >= 0; --i) { zl[lane[i]] = z; z = std::max (1.0, st (lane[i])->inputImpedance (z)); }
        return z;
    };
    double zIn = backward (laneA, nA, zNext);
    if (par)
    {
        const double zB = backward (laneB, nB, zNext);
        zIn = zIn * zB / (zIn + zB);
    }
    zl[PosInput] = zIn;
    // forward: sources
    zs[PosInput] = 100.0;
    const double zSplit = st (PosInput) ? st (PosInput)->outputImpedance (100.0) : 100.0;
    auto forward = [&] (const int* lane, int n, double z0)
    {
        double z = z0;
        for (int i = 0; i < n; ++i) { zs[lane[i]] = z; z = std::max (1.0, st (lane[i])->outputImpedance (z)); }
        return z;
    };
    double zOut = forward (laneA, nA, zSplit);
    if (par)
    {
        const double zB = forward (laneB, nB, zSplit);
        zs[PosSum] = zOut * zB / (zOut + zB);
        zOut = st (PosSum)->outputImpedance (zs[PosSum]);
    }
    zs[PosOutput] = zOut;
}

int AnalogEngine::osIndexFor (int factor) const noexcept
{
    for (int i = 0; i < 6; ++i)
        if (kFactors[i] >= factor) return i;
    return 5;
}

double AnalogEngine::gaussFast (Rng& r) noexcept
{
    const std::uint64_t v = r.next();
    const double a = static_cast<double> (v >> 40) * (1.0 / 16777216.0);
    const double b = static_cast<double> ((v >> 16) & 0xFFFFFF) * (1.0 / 16777216.0);
    return (a + b - 1.0) * 2.449489742783178;
}

int AnalogEngine::railIndex (const Stage* s) noexcept
{
    if (s == nullptr) return -1;
    const int r = static_cast<int> (s->rail());
    return r == 0 ? -1 : r - 1;
}

void AnalogEngine::chainFor (const EngineParams& p, StageType (&out)[kChainPositions])
{
    using S = StageType;
    for (auto& t : out) t = S::None;
    out[PosInput] = S::InputLine;
    out[PosOutput] = S::OutputLine;
    if (p.mode == EngineMode::Matrix)
    {
        for (int k = 0; k < kMatrixSlots; ++k)
        {
            const auto& m = p.matrix[static_cast<size_t> (k)];
            out[1 + k] = (m.on && m.type != S::None && allowedAt (1 + k, m.type)) ? m.type : S::None;
        }
        out[PosSum] = p.matrixParallel ? S::OpAmpConsole : S::None;
        return;
    }
    if (p.mode == EngineMode::FullChain)
    {
        auto okSlot = [] (S t, int pos) { return allowedInFullChain (pos, t) ? t : S::None; };
        out[PosInTx] = okSlot (p.slotIn, PosInTx);
        out[PosAmpA] = okSlot (p.slotA, PosAmpA);
        out[PosAmpB] = okSlot (p.slotB, PosAmpB);
        out[PosOutTx] = okSlot (p.slotOut, PosOutTx);
    }
    else
    {
        S a = S::None, b = S::None, c = S::None, d = S::None;
        switch (p.model)
        {
            case ModelId::BritClassA:         a = S::TransformerNickel;  b = S::BjtClassA;     d = S::TransformerSteel;   break;
            case ModelId::ConsoleChannel:     b = S::OpAmpConsole;       c = S::OpAmpConsole;                             break;
            case ModelId::AmericanDiscrete:   a = S::TransformerSteel;   b = S::OpAmpDiscrete; d = S::TransformerSteel;   break;
            case ModelId::TubePreampAX7:      a = S::TransformerNickel;  b = S::Tube12AX7;     d = S::TransformerSteel;   break;
            case ModelId::TubeWarmAU7:        b = S::Tube12AU7;          d = S::TransformerVintage;                       break;
            case ModelId::IronVintage:        a = S::TransformerVintage; d = S::TransformerSteel;                         break;
            case ModelId::DiscreteTransistor: b = S::BjtModern;                                                           break;
            case ModelId::ModernOpAmp:        b = S::OpAmpModern;                                                         break;
            case ModelId::VintageIC:          b = S::OpAmpVintage;       d = S::TransformerSteel;                         break;
            case ModelId::PentodePre:         a = S::TransformerNickel;  b = S::PentodeEF86;   d = S::TransformerSteel;   break;
            case ModelId::Count:              break;
        }
        out[PosInTx] = a; out[PosAmpA] = b; out[PosAmpB] = c; out[PosOutTx] = d;
    }
    // EQ and compressor slots work in both modes; their order is switchable
    const S eq = isEqType (p.eqType) ? p.eqType : S::None;
    const S cp = isCompressorType (p.compType) ? p.compType : S::None;
    out[PosProc1] = p.compBeforeEq ? cp : eq;
    out[PosProc2] = p.compBeforeEq ? eq : cp;
}

void AnalogEngine::prepare (double sampleRate, int maxBlockSize)
{
    fs = sampleRate;
    maxBlock = std::max (1, maxBlockSize);

    for (int ch = 0; ch < 2; ++ch)
    {
        for (int f = 0; f < 6; ++f)
            os[static_cast<size_t> (ch)][static_cast<size_t> (f)].prepare (kFactors[f], kSubBlock);

        for (int pos = 0; pos < kChainPositions; ++pos)
        {
            for (int t = 1; t < static_cast<int> (StageType::Count); ++t)
            {
                const auto type = static_cast<StageType> (t);
                auto& slot = pool[static_cast<size_t> (ch)][static_cast<size_t> (pos)][static_cast<size_t> (t)];
                slot.reset();
                if (! allowedAt (pos, type)) continue;
                if (ch == 1 && isCompressorType (type)) continue;   // stereo stage: one instance
                slot = makeStage (type);
            }
        }
        dryDelay[ch].prepare (4096);
        for (int pos = 0; pos < kChainPositions; ++pos)
        {
            noiseA[ch][pos].assign (kSubBlock, 0.0);
            noiseB[ch][pos].assign (kSubBlock, 0.0);
            noise[ch][pos].flicker.prepare (fs);
            thermal[ch][pos].configure (150.0, 3.0);
            thermal[ch][pos].reset (prm.ambientC + constants::zeroCelsius);
        }
    }
    driveDelay.prepare (4096);

    hiL.assign (static_cast<size_t> (kSubBlock * kMaxFactor), 0.0);
    hiR.assign (hiL.size(), 0.0);
    splitL.assign (hiL.size(), 0.0); splitR.assign (hiL.size(), 0.0);
    laneAL.assign (hiL.size(), 0.0); laneAR.assign (hiL.size(), 0.0);
    for (auto& t : trimState) t = 1.0;
    blendState = prm.matrixBlend;
    ones.assign (hiL.size(), 1.0);
    for (auto& r : railOs) r.assign (hiL.size(), 1.0);
    humBuf.assign (kSubBlock, 0.0);
    dryL.assign (static_cast<size_t> (maxBlock), 0.0);
    dryR.assign (dryL.size(), 0.0);
    wetL.assign (dryL.size(), 0.0);
    wetR.assign (dryL.size(), 0.0);
    driveHist.assign (dryL.size(), 1.0);
    bleed.assign (dryL.size(), 0.0);
    monoOut.assign (dryL.size(), 0.0);
    bleedHp.setCutoff (800.0, fs);

    driveSm.prepare (fs, 40.0);  mixSm.prepare (fs, 30.0);
    outSm.prepare (fs, 30.0);    inSm.prepare (fs, 30.0);
    bypassSm.prepare (fs, 15.0);
    dynCoeff = 1.0 - std::exp (-1.0 / (1.2 * fs));
    trans.aFastAtt = 1.0 - std::exp (-1.0 / (0.0005 * fs));
    trans.aFastRel = 1.0 - std::exp (-1.0 / (0.010 * fs));
    trans.aSlow = 1.0 - std::exp (-1.0 / (0.050 * fs));
    lastRealism = -1.0;

    osIdx = osIndexFor (prm.oversampling);
    net.prepare (fs);

    controlsValid = false;
    smoothInit = false;
    firstBlock = true;
    for (int ch = 0; ch < 2; ++ch)
        drift[ch].prepare (fs / kSubBlock, hashCombine (prm.seed, static_cast<std::uint64_t> (100 + ch)));

    for (int ch = 0; ch < 2; ++ch)
        for (int pos = 0; pos < kChainPositions; ++pos)
            for (auto& st : pool[static_cast<size_t> (ch)][static_cast<size_t> (pos)])
                if (st) st->prepare (fs * kFactors[osIdx]);

    depth.prepare (fs * kFactors[osIdx]);
    linkNetlistTargets();

    auto& bus = SharedPowerBus::instance();
    if (busGroup >= 0) bus.release (busGroup, busSlot);
    busGroup = -1; busSlot = -1;
    if (prm.powerGroup > 0)
    {
        busGroup = prm.powerGroup - 1;
        busSlot = bus.acquire (busGroup);
        if (busSlot < 0) busGroup = -1;
    }

    rebuildChain();
    applyControls (true);
    resetState();
    prepared = true;
}

void AnalogEngine::rebuildChain()
{
    StageType types[kChainPositions];
    chainFor (prm, types);
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int pos = 0; pos < kChainPositions; ++pos)
        {
            const auto t = types[pos];
            Stage* s = nullptr;
            if (t != StageType::None)
                s = pool[isCompressorType (t) ? 0 : static_cast<size_t> (ch)][static_cast<size_t> (pos)][static_cast<size_t> (t)].get();
            if (s != chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)] && s != nullptr && ch == 0)
                s->reset();
            if (s != chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)] && s != nullptr && ch == 1 && ! s->isStereo())
                s->reset();
            chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)] = s;
        }
    }
    for (int pos = 0; pos < kChainPositions; ++pos)
        chainTypes[pos] = types[pos];

    redesignSupply (true);
    for (auto& r : prevRail) r = 1.0;

    for (int pos = 0; pos < kChainPositions; ++pos)
        diag.stageType[pos].store (static_cast<int> (types[pos]));
    diag.numStages.store (kChainPositions);
}

void AnalogEngine::redesignSupply (bool force)
{
    bool used[PowerNetwork::kRails] {};
    double idle[PowerNetwork::kRails] {};
    for (int pos = 0; pos < kChainPositions; ++pos)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            Stage* s = chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)];
            if (s == nullptr || (ch == 1 && s->isStereo())) continue;
            const int r = railIndex (s);
            if (r < 0) continue;
            used[r] = true;
            idle[r] += s->quiescentPower();
        }
    }
    bool changed = force;
    for (int r = 0; r < PowerNetwork::kRails; ++r)
    {
        if (used[r] != designedUsed[r]) changed = true;
        const double ref = std::max (designedOthersIdle[r], 0.5);
        if (std::abs (othersIdleW[r] - designedOthersIdle[r]) > 0.05 * ref) changed = true;
    }
    if (! changed) return;
    for (int r = 0; r < PowerNetwork::kRails; ++r)
    {
        ownIdleStageW[r] = idle[r];
        designedUsed[r] = used[r];
        designedOthersIdle[r] = othersIdleW[r];
        ownPowerW[r] = idle[r];
    }
    net.design (used, prm.sag, prm.mainsHz, prm.mainsVoltage, idle, othersIdleW);
}

void AnalogEngine::setParams (const EngineParams& p)
{
    if (! prepared)
    {
        prm = p;
        return;
    }
    StageType before[kChainPositions], after[kChainPositions];
    chainFor (prm, before);
    chainFor (p, after);
    const bool structural = std::memcmp (before, after, sizeof (before)) != 0;
    const bool osChanged = osIndexFor (p.oversampling) != osIdx;
    const bool psuChanged = p.sag != prm.sag || p.mainsHz != prm.mainsHz;
    const bool groupChanged = p.powerGroup != prm.powerGroup;
    const bool seedChanged = p.seed != prm.seed;
    prm = p;

    if (osChanged)
    {
        osIdx = osIndexFor (p.oversampling);
        const double fsOs = fs * kFactors[osIdx];
        for (int ch = 0; ch < 2; ++ch)
        {
            os[static_cast<size_t> (ch)][static_cast<size_t> (osIdx)].reset();
            for (int pos = 0; pos < kChainPositions; ++pos)
                if (auto* s = chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)])
                    if (ch == 0 || ! s->isStereo()) s->prepare (fsOs);
        }
        depth.prepare (fsOs);
        controlsValid = false;
        lastRealism = -1.0;
    }
    if (structural)
    {
        if (! osChanged)
        {
            const double fsOs = fs * kFactors[osIdx];
            for (int ch = 0; ch < 2; ++ch)
                for (int pos = 0; pos < kChainPositions; ++pos)
                {
                    const auto t = after[pos];
                    if (t == StageType::None || (ch == 1 && isCompressorType (t))) continue;
                    if (auto& s = pool[static_cast<size_t> (ch)][static_cast<size_t> (pos)][static_cast<size_t> (t)]) s->prepare (fsOs);
                }
        }
        rebuildChain();
        controlsValid = false;
    }
    else if (psuChanged)
    {
        redesignSupply (true);
    }
    net.setMains (prm.mainsHz);
    net.setMainsVoltage (prm.mainsVoltage);

    if (groupChanged)
    {
        auto& bus = SharedPowerBus::instance();
        if (busGroup >= 0) bus.release (busGroup, busSlot);
        busGroup = -1; busSlot = -1;
        if (prm.powerGroup > 0)
        {
            busGroup = prm.powerGroup - 1;
            busSlot = bus.acquire (busGroup);
            if (busSlot < 0) busGroup = -1;
        }
        for (auto& v : othersIdleW) v = 0.0;
        for (auto& v : othersPowerW) v = 0.0;
        redesignSupply (true);
    }
    if (seedChanged)
        controlsValid = false;
}

int AnalogEngine::latencySamples() const noexcept
{
    return os[0][static_cast<size_t> (osIdx)].latency();
}

void AnalogEngine::resetState()
{
    for (int pos = 0; pos < kChainPositions; ++pos)
        trimState[pos] = (pos >= 1 && pos <= kMatrixSlots) ? dbToGain (clampd (prm.matrix[static_cast<size_t> (pos - 1)].trimDb, -24.0, 24.0)) : 1.0;
    blendState = clampd (prm.matrixBlend, 0.0, 1.0);
    apState[0] = apState[1] = 0.0;
    lastRealism = -1.0;
    configureStereoReality();
    trans.fast = trans.slow = 0.0; trans.holdoff = 0; trans.capturePos = -1;
    for (int ch = 0; ch < 2; ++ch)
    {
        for (auto* s : chain[static_cast<size_t> (ch)])
            if (s) s->reset();
        for (auto& o : os[static_cast<size_t> (ch)]) o.reset();
        dryDelay[ch].reset();
        for (int pos = 0; pos < kChainPositions; ++pos)
        {
            thermal[ch][pos].reset (prm.ambientC + constants::zeroCelsius);
            noise[ch][pos].flicker.reset();
            dissAccum[ch][pos] = 0.0;
        }
    }
    driveDelay.reset();
    firstBlock = true;
    depth.reset();
    bleedHp.reset();
    redesignSupply (true);
    for (auto& r : prevRail) r = 1.0;
    for (auto& v : powerAccum) v = 0.0;
    powerSamples = 0;
    gridPhase = 0;
    humPhase = 0.0;
    dynGain = 1.0;
    dryEnergy = wetEnergy = 0.0;
    driftValue[0] = driftValue[1] = 0.0;      // etap M12: a recall restarts the drift from its start, as a new instance
}

void AnalogEngine::recall (std::uint64_t positionHash)
{
    noiseSeed = hashCombine (prm.seed, positionHash);
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int pos = 0; pos < kChainPositions; ++pos)
            noise[ch][pos].rng.seed (hashCombine (noiseSeed, static_cast<std::uint64_t> (ch * 16 + pos)));
        drift[ch].prepare (fs / kSubBlock, hashCombine (prm.seed, static_cast<std::uint64_t> (100 + ch)));
    }
    resetState();
}

void AnalogEngine::applyControls (bool force)
{
    const double target[12] = { prm.load, prm.phase, prm.harmonics, prm.transformer, prm.dynamics, prm.aging,
                                prm.randomization, prm.matching ? 0.0 : prm.mismatch, prm.depth, prm.crosstalk, 0.0, 0.0 };
    if (! smoothInit || force)
    {
        for (int i = 0; i < 12; ++i) smoothCtl.v[i] = target[i];
        smoothInit = true;
    }
    else
    {
        for (int i = 0; i < 12; ++i)
            smoothCtl.v[i] += (target[i] - smoothCtl.v[i]) * 0.12;
    }

    StageControls c;
    c.load = smoothCtl.v[0]; c.phase = smoothCtl.v[1]; c.harmonics = smoothCtl.v[2];
    c.transformer = smoothCtl.v[3]; c.dynamics = smoothCtl.v[4]; c.aging = smoothCtl.v[5];
    c.randomization = smoothCtl.v[6]; c.mismatch = smoothCtl.v[7];
    c.seed = prm.seed;
    c.maxIterations = prm.highQuality ? 8 : 2;
    c.drift = 0.0;
    c.peq = prm.peq;
    c.ceq = prm.ceq;
    c.comp = prm.comp;
    c.comp.voltsFS = dbuToVrms (prm.calibrationDbu) * std::sqrt (2.0);

    auto differs = [] (const StageControls& a, const StageControls& b)
    {
        return std::abs (a.load - b.load) > 1e-5 || std::abs (a.phase - b.phase) > 1e-5 || std::abs (a.harmonics - b.harmonics) > 1e-5
            || std::abs (a.transformer - b.transformer) > 1e-5 || std::abs (a.dynamics - b.dynamics) > 1e-5 || std::abs (a.aging - b.aging) > 1e-5
            || std::abs (a.randomization - b.randomization) > 1e-5 || std::abs (a.mismatch - b.mismatch) > 1e-5 || a.seed != b.seed
            || a.maxIterations != b.maxIterations || ! (a.peq == b.peq) || ! (a.ceq == b.ceq) || ! (a.comp == b.comp);
    };

    // matrix impedances (re-configure only when one moves by more than 2 %)
    double zl[kChainPositions], zs[kChainPositions];
    computeImpedances (zl, zs);
    bool zMoved = false;
    for (int pos = 0; pos < kChainPositions; ++pos)
    {
        auto moved = [] (double a, double b) { return std::abs (a - b) > 0.02 * std::max (std::abs (a), std::abs (b)) + 1e-9; };
        if (moved (zl[pos], lastZl[pos]) || moved (zs[pos], lastZs[pos])) zMoved = true;
    }

    if (force || ! controlsValid || zMoved || differs (c, lastControls))
    {
        for (int pos = 0; pos < kChainPositions; ++pos) { lastZl[pos] = zl[pos]; lastZs[pos] = zs[pos]; }
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int pos = 0; pos < kChainPositions; ++pos)
            {
                Stage* s = chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)];
                if (s == nullptr || (ch == 1 && s->isStereo())) continue;
                StageControls cc = c;
                cc.channel = ch;
                cc.zLoad = zl[pos];
                cc.zSource = zs[pos];
                s->configure (cc);
                noise[ch][pos].spec = s->noise();
                thermal[ch][pos].configure (s->thermalResistance(), 3.0);
            }
        }
        lastControls = c;
        controlsValid = true;
        for (int pos = 0; pos < kChainPositions; ++pos)
        {
            const Stage* s = chain[0][static_cast<size_t> (pos)];
            diag.zLoadOhms[pos].store (s != nullptr && prm.mode == EngineMode::Matrix ? static_cast<float> (zl[pos]) : 0.0f, std::memory_order_relaxed);
            diag.zOutOhms[pos].store (s != nullptr && prm.mode == EngineMode::Matrix ? static_cast<float> (s->outputImpedance (zs[pos])) : 0.0f,
                                      std::memory_order_relaxed);
        }
    }
    depth.configure (smoothCtl.v[8], c.phase, smoothCtl.v[9], c.mismatch, c.randomization, prm.seed, prm.monoSafe);
}

//==============================================================================
// Stereo Reality Engine: the two channels of a real stereo unit are not ideal twins. Their HF poles
// differ (component spread -> a few degrees of phase at 10 kHz), the input stages run a fraction of a dB
// apart (one channel saturates a little earlier; the level is restored at the output), and the heat of one
// channel warms the other (thermal coupling, see the grid update). All of it is deterministic per unit.
void AnalogEngine::configureStereoReality() noexcept
{
    const double rl = clampd (prm.stereoRealism, 0.0, 1.0);
    if (rl == lastRealism && prm.seed == lastRealSeed) return;
    lastRealism = rl;
    lastRealSeed = prm.seed;
    stereoRealOn = rl > 1e-4;
    const double fsOs = fs * kFactors[osIdx];
    for (int ch = 0; ch < 2; ++ch)
    {
        Rng r (hashCombine (prm.seed, static_cast<std::uint64_t> (0x57E2E0 + ch)));
        const double t1 = 2.0 * (static_cast<double> (r.next() >> 11) * (1.0 / 9007199254740992.0)) - 1.0;
        const double t2 = 2.0 * (static_cast<double> (r.next() >> 11) * (1.0 / 9007199254740992.0)) - 1.0;
        // opposite signs for the two channels so the spread is always audible as a difference
        const double sgn = ch == 0 ? 1.0 : -1.0;
        chanDrive[ch] = stereoRealOn ? dbToGain (sgn * rl * (0.15 + 0.2 * std::abs (t1))) : 1.0;
        const double fc = std::min (0.42 * fsOs, 30000.0 * (1.0 + sgn * rl * (0.04 + 0.04 * std::abs (t2))));
        const double t = std::tan (constants::pi * fc / fsOs);
        apCoef[ch] = (t - 1.0) / (t + 1.0);
    }
}

// Transient analyser: onsets are detected on the (latency aligned) dry signal, 43 ms of input and output
// envelope are captured around each one and the change of crest factor and attack time is measured.
void AnalogEngine::analyseTransient (double dry, double wet) noexcept
{
    auto& t = trans;
    const double a = std::abs (dry);
    t.fast += (a - t.fast) * (a > t.fast ? t.aFastAtt : t.aFastRel);
    // the slow follower tracks the fast envelope itself: a steady tone (sung vowel, bass note) keeps the
    // ratio near 1, only a jump of the envelope (an attack) exceeds it
    t.slow += (t.fast - t.slow) * t.aSlow;
    t.preIn[t.prePos] = static_cast<float> (dry);
    t.preOut[t.prePos] = static_cast<float> (wet);
    t.prePos = (t.prePos + 1) % TransientState::kPre;
    if (t.holdoff > 0) --t.holdoff;

    if (t.capturePos < 0)
    {
        if (t.holdoff == 0 && t.fast > 1e-3 && t.fast > 2.0 * t.slow + 1e-4)
        {
            for (int i = 0; i < TransientState::kPre; ++i)
            {
                const int k = (t.prePos + i) % TransientState::kPre;
                t.capIn[i] = t.preIn[k];
                t.capOut[i] = t.preOut[k];
            }
            t.capturePos = TransientState::kPre;
            t.holdoff = static_cast<int> (0.12 * fs);
        }
        return;
    }
    t.capIn[t.capturePos] = static_cast<float> (dry);
    t.capOut[t.capturePos] = static_cast<float> (wet);
    if (++t.capturePos < TransientState::kCap) return;
    t.capturePos = -1;

    // ---- metrics
    double pkI = 0.0, pkO = 0.0, eI = 0.0, eO = 0.0;
    int pkIdxI = 0, pkIdxO = 0;
    for (int i = 0; i < TransientState::kCap; ++i)
    {
        const double ai = std::abs (t.capIn[i]), ao = std::abs (t.capOut[i]);
        if (ai > pkI) { pkI = ai; pkIdxI = i; }
        if (ao > pkO) { pkO = ao; pkIdxO = i; }
        eI += ai * ai; eO += ao * ao;
    }
    const double rmsI = std::sqrt (eI / TransientState::kCap) + 1e-12, rmsO = std::sqrt (eO / TransientState::kCap) + 1e-12;
    auto attackMs = [this] (const float* x, int pkIdx, double pk)
    {
        // running peak envelope: first crossing of 10 % and 90 % of the peak before the peak
        int i10 = -1, i90 = -1;
        double env = 0.0;
        for (int i = 0; i <= pkIdx; ++i)
        {
            env = std::max (env, static_cast<double> (std::abs (x[i])));
            if (i10 < 0 && env >= 0.1 * pk) i10 = i;
            if (i90 < 0 && env >= 0.9 * pk) i90 = i;
        }
        return (i10 >= 0 && i90 >= i10) ? 1000.0 * (i90 - i10) / fs : 0.0;
    };
    const double crestI = gainToDb (pkI / rmsI), crestO = gainToDb (pkO / rmsO);
    t.avgCrest = t.count == 0 ? crestO - crestI : 0.8 * t.avgCrest + 0.2 * (crestO - crestI);
    ++t.count;

    diag.transSeq.fetch_add (1, std::memory_order_acq_rel);    // odd: writing
    constexpr int P = Diagnostics::kTransPoints;
    constexpr int step = TransientState::kCap / P;
    for (int p = 0; p < P; ++p)
    {
        float mi = 0.0f, mo = 0.0f;
        for (int j = 0; j < step; ++j) { mi = std::max (mi, std::abs (t.capIn[p * step + j])); mo = std::max (mo, std::abs (t.capOut[p * step + j])); }
        diag.transIn[p].store (mi, std::memory_order_relaxed);
        diag.transOut[p].store (mo, std::memory_order_relaxed);
    }
    diag.transPeakInDb.store (static_cast<float> (gainToDb (pkI + 1e-12)), std::memory_order_relaxed);
    diag.transPeakOutDb.store (static_cast<float> (gainToDb (pkO + 1e-12)), std::memory_order_relaxed);
    diag.transCrestInDb.store (static_cast<float> (crestI), std::memory_order_relaxed);
    diag.transCrestOutDb.store (static_cast<float> (crestO), std::memory_order_relaxed);
    diag.transAttackInMs.store (static_cast<float> (attackMs (t.capIn, pkIdxI, pkI)), std::memory_order_relaxed);
    diag.transAttackOutMs.store (static_cast<float> (attackMs (t.capOut, pkIdxO, pkO)), std::memory_order_relaxed);
    diag.transAvgCrestChangeDb.store (static_cast<float> (t.avgCrest), std::memory_order_relaxed);
    diag.transCount.store (t.count, std::memory_order_relaxed);
    diag.transSeq.fetch_add (1, std::memory_order_acq_rel);    // even: complete
}

void AnalogEngine::processSubBlock (double* l, double* r, int n) noexcept
{
    const int F = kFactors[osIdx];
    const int nh = n * F;
    auto& osL = os[0][static_cast<size_t> (osIdx)];
    auto& osR = os[1][static_cast<size_t> (osIdx)];
    constexpr int R = PowerNetwork::kRails;

    // 1. power network at the base rate, interpolated to the oversampled rate; ground-loop hum
    const double noiseScale = prm.noise < 0.005 ? 0.0 : dbToGain (-30.0 + 60.0 * prm.noise);
    net.setRippleScale (noiseScale);
    const bool hum = prm.groundLoop > 0.001;
    const double humAmp = hum ? dbuToVrms (prm.calibrationDbu) * std::sqrt (2.0) * dbToGain (-110.0 + 70.0 * prm.groundLoop) : 0.0;
    const int mainRail = net.mainRail();
    const double designLoad = std::max (net.config (mainRail).quiescent + ownIdleStageW[mainRail] / net.config (mainRail).vNominal, 1e-4);
    for (int i = 0; i < n; ++i)
    {
        net.process (ownPowerW, othersPowerW);
        for (int k = 0; k < R; ++k)
        {
            const double f = net.factor (k);
            for (int j = 0; j < F; ++j)
                railOs[static_cast<size_t> (k)][static_cast<size_t> (i * F + j)] = prevRail[k] + (f - prevRail[k]) * (j + 1) / F;
            prevRail[k] = f;
            const double v = net.supply (k).volts();
            ripMin[k] = std::min (ripMin[k], v);
            ripMax[k] = std::max (ripMax[k], v);
        }
        if (hum)
        {
            // magnetic field of the mains transformer (fundamental + 3rd) and rectifier charging
            // pulses in the shared ground return (buzz that follows the supply load)
            humPhase += prm.mainsHz / fs;
            if (humPhase >= 1.0) humPhase -= 1.0;
            const double ph = net.supply (mainRail).rectifierPhase();
            const double pulse = ph > 0.82 ? std::pow (std::sin (constants::pi * (ph - 0.82) / 0.18), 2.0) : 0.0;
            const double loadRel = net.supply (mainRail).loadCurrent() / designLoad;
            humBuf[static_cast<size_t> (i)] = humAmp * (0.55 * std::sin (constants::twoPi * humPhase) + 0.2 * std::sin (3.0 * constants::twoPi * humPhase + 0.7)
                                                        + 0.6 * pulse * loadRel);
        }
    }

    // 2. noise (base rate, held over the oversampled samples)
    const double bw = std::sqrt (0.5 * fs);
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int pos = 0; pos < kChainPositions; ++pos)
        {
            auto& na = noiseA[ch][pos];
            auto& nb = noiseB[ch][pos];
            Stage* s = chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)];
            if (noiseScale == 0.0 || s == nullptr || s->isStereo() || noise[ch][pos].spec.whiteDensity <= 0.0)
            {
                std::fill (na.begin(), na.begin() + n, 0.0);
                std::fill (nb.begin(), nb.begin() + n, 0.0);
                continue;
            }
            auto& nc = noise[ch][pos];
            const double ew = nc.spec.whiteDensity * noiseScale;
            const double fl = nc.spec.whiteDensity * std::sqrt (nc.spec.flickerCorner / 1000.0) * noiseScale;
            for (int i = 0; i < n; ++i)
            {
                double g[5];
                for (double& v : g) v = gaussFast (nc.rng);
                na[static_cast<size_t> (i)] = ew * bw * gaussFast (nc.rng) + fl * nc.flicker.process (g);
                nb[static_cast<size_t> (i)] = noiseScale * bw * gaussFast (nc.rng);
            }
        }
    }

    // 3. hum enters at the input of the analog chain (slightly different loop area per channel)
    if (hum)
        for (int i = 0; i < n; ++i) { l[i] += humBuf[static_cast<size_t> (i)]; r[i] += 0.85 * humBuf[static_cast<size_t> (i)]; }

    // 4. upsample
    osL.up (l, n, hiL.data());
    osR.up (r, n, hiR.data());

    // 5. circuit stages, position-major (timed per module); in the Analog Matrix the two lanes run
    //    from the same split point and meet at the summing amplifier
    double power[R] {};
    const bool matrix = prm.mode == EngineMode::Matrix;
    const bool par = matrix && prm.matrixParallel && chain[0][PosSum] != nullptr;
    const size_t nhs = static_cast<size_t> (nh);
    for (int pos = 0; pos < kChainPositions; ++pos)
    {
        if (par && pos == 1)
        {
            std::copy (hiL.begin(), hiL.begin() + static_cast<std::ptrdiff_t> (nhs), splitL.begin());
            std::copy (hiR.begin(), hiR.begin() + static_cast<std::ptrdiff_t> (nhs), splitR.begin());
        }
        if (par && pos == 1 + kMatrixSlots / 2)
        {
            std::copy (hiL.begin(), hiL.begin() + static_cast<std::ptrdiff_t> (nhs), laneAL.begin());
            std::copy (hiR.begin(), hiR.begin() + static_cast<std::ptrdiff_t> (nhs), laneAR.begin());
            std::copy (splitL.begin(), splitL.begin() + static_cast<std::ptrdiff_t> (nhs), hiL.begin());
            std::copy (splitR.begin(), splitR.begin() + static_cast<std::ptrdiff_t> (nhs), hiR.begin());
        }
        if (par && pos == PosSum)
        {
            const double b0 = blendState, b1 = clampd (prm.matrixBlend, 0.0, 1.0);
            blendState = b1;
            for (int j = 0; j < nh; ++j)
            {
                const double b = b0 + (b1 - b0) * (j + 1) / nh;
                hiL[static_cast<size_t> (j)] = (1.0 - b) * laneAL[static_cast<size_t> (j)] + b * hiL[static_cast<size_t> (j)];
                hiR[static_cast<size_t> (j)] = (1.0 - b) * laneAR[static_cast<size_t> (j)] + b * hiR[static_cast<size_t> (j)];
            }
        }
        Stage* s0 = chain[0][static_cast<size_t> (pos)];
        if (s0 == nullptr) continue;
        const auto t0 = Clock::now();

        // slot drive: gain into the device, inverse gain after it (the level is restored)
        const bool trim = matrix && pos >= 1 && pos <= kMatrixSlots;
        double g0 = 1.0, g1 = 1.0;
        if (trim)
        {
            g0 = trimState[pos];
            g1 = dbToGain (clampd (prm.matrix[static_cast<size_t> (pos - 1)].trimDb, -24.0, 24.0));
            trimState[pos] = g1;
            if (g0 != 1.0 || g1 != 1.0)
                for (int j = 0; j < nh; ++j)
                {
                    const double g = g0 + (g1 - g0) * (j + 1) / nh;
                    hiL[static_cast<size_t> (j)] *= g; hiR[static_cast<size_t> (j)] *= g;
                }
        }
        const int ri = railIndex (s0);
        const double* rail = ri >= 0 ? railOs[static_cast<size_t> (ri)].data() : ones.data();
        if (s0->isStereo())
        {
            s0->processStereo (hiL.data(), hiR.data(), nh, rail);
            if (ri >= 0) power[ri] += s0->supplyPower() * nh;
            dissAccum[0][pos] += s0->dissipation() * n;
        }
        else
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                Stage* s = chain[static_cast<size_t> (ch)][static_cast<size_t> (pos)];
                if (s == nullptr) continue;
                double* buf = ch == 0 ? hiL.data() : hiR.data();
                StageEnv env;
                env.tempK = thermal[ch][pos].kelvin() + 3.0 * prm.drift * driftValue[ch];
                const auto& na = noiseA[ch][pos];
                const auto& nb = noiseB[ch][pos];
                double pAcc = 0.0, dAcc = 0.0;
                for (int j = 0; j < nh; ++j)
                {
                    env.rail = rail[j];
                    const int bi = j / F;
                    env.noiseA = na[static_cast<size_t> (bi)];
                    env.noiseB = nb[static_cast<size_t> (bi)];
                    buf[j] = s->process (buf[j], env);
                    pAcc += s->supplyPower();
                    dAcc += s->dissipation();
                }
                if (ri >= 0) power[ri] += pAcc;
                dissAccum[ch][pos] += dAcc / F;
            }
        }
        if (trim && (g0 != 1.0 || g1 != 1.0))
            for (int j = 0; j < nh; ++j)
            {
                const double g = g0 + (g1 - g0) * (j + 1) / nh;
                hiL[static_cast<size_t> (j)] /= g; hiR[static_cast<size_t> (j)] /= g;
            }
        stageTime[pos] += std::chrono::duration<double, std::micro> (Clock::now() - t0).count();
    }

    // 5b. Stereo Reality Engine: per-channel HF pole spread (first-order all-pass)
    if (stereoRealOn)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            double* b = ch == 0 ? hiL.data() : hiR.data();
            const double c = apCoef[ch];
            double z = apState[ch];
            for (int j = 0; j < nh; ++j)
            {
                const double x = b[j];
                const double y = c * x + z;
                z = x - c * y;
                b[j] = y;
            }
            apState[ch] = z;
        }
    }

    // 6. depth engine (stereo interaction at the oversampled rate)
    for (int j = 0; j < nh; ++j)
        depth.process (hiL[static_cast<size_t> (j)], hiR[static_cast<size_t> (j)]);

    // 7. downsample, then the slow per-channel gain drift
    osL.down (hiL.data(), n, l);
    osR.down (hiR.data(), n, r);
    if (prm.drift > 0.0)
    {
        const double gl = 1.0 + 0.004 * prm.drift * driftValue[0];
        const double gr = 1.0 + 0.004 * prm.drift * driftValue[1];
        for (int i = 0; i < n; ++i) { l[i] *= gl; r[i] *= gr; }
    }

    // 8. fixed 16-sample grid: supply load, bus, temperatures, drift (host block size independent)
    for (int k = 0; k < R; ++k) powerAccum[k] += power[k];
    powerSamples += nh;
    gridPhase += n;
    if (gridPhase >= kSubBlock)
    {
        for (int k = 0; k < R; ++k)
        {
            ownPowerW[k] = designedUsed[k] ? powerAccum[k] / static_cast<double> (powerSamples) : 0.0;
            powerAccum[k] = 0.0;
        }
        if (busGroup >= 0)
        {
            double pub[R], idl[R];
            for (int k = 0; k < R; ++k)
            {
                pub[k] = designedUsed[k] ? ownPowerW[k] + net.config (k).quiescent * net.config (k).vNominal : 0.0;
                idl[k] = designedUsed[k] ? ownIdleStageW[k] + net.config (k).quiescent * net.config (k).vNominal : 0.0;
            }
            auto& bus = SharedPowerBus::instance();
            bus.publish (busGroup, busSlot, pub, idl);
            busCount = bus.others (busGroup, busSlot, othersPowerW, othersIdleW);
        }
        const double dt = static_cast<double> (kSubBlock) / fs;
        // thermal coupling: the other channel's devices warm the local air (Stereo Reality Engine)
        const double ambientK = prm.ambientC + constants::zeroCelsius;
        const double coupling = stereoRealOn ? 0.35 * clampd (prm.stereoRealism, 0.0, 1.0) : 0.0;
        for (int pos = 0; pos < kChainPositions; ++pos)
        {
            const double t0 = thermal[0][pos].kelvin(), t1 = thermal[1][pos].kelvin();
            thermal[0][pos].update (ambientK + coupling * (t1 - ambientK), dissAccum[0][pos] / kSubBlock, dt);
            thermal[1][pos].update (ambientK + coupling * (t0 - ambientK), dissAccum[1][pos] / kSubBlock, dt);
            dissAccum[0][pos] = 0.0;
            dissAccum[1][pos] = 0.0;
        }
        for (int ch = 0; ch < 2; ++ch)
            driftValue[ch] = drift[ch].next();
        powerSamples = 0;
        gridPhase = 0;
    }
}

void AnalogEngine::process (double* const* channels, int numChannels, int numSamples) noexcept
{
    if (numSamples <= 0 || numChannels <= 0) return;
    const auto tStart = Clock::now();
    const bool stereo = numChannels > 1;
    double* inL = channels[0];
    double* inR = stereo ? channels[1] : channels[0];

    // a newly compiled netlist (Circuit-to-Audio) is adopted between blocks, never mid-block
    if (retiredBank.load (std::memory_order_acquire) == nullptr)
        if (auto* b = pendingBank.exchange (nullptr, std::memory_order_acq_rel))
            adoptBank (b);

    const int lat = latencySamples();
    dryDelay[0].setDelay (lat);
    dryDelay[1].setDelay (lat);
    driveDelay.setDelay (lat);

    applyControls (false);
    configureStereoReality();
    if (busGroup >= 0) redesignSupply (false);
    for (auto& t : stageTime) t = 0.0;
    for (int k = 0; k < PowerNetwork::kRails; ++k) { ripMin[k] = 1e9; ripMax[k] = -1e9; }

    const double voltsFS = dbuToVrms (prm.calibrationDbu) * std::sqrt (2.0);
    driveSm.setTarget (dbToGain (-12.0 + 36.0 * prm.drive));
    inSm.setTarget (dbToGain (prm.inputTrimDb));
    outSm.setTarget (dbToGain (prm.outputTrimDb));
    mixSm.setTarget (prm.mix);
    bypassSm.setTarget (prm.bypass ? 1.0 : 0.0);
    if (firstBlock)
    {
        driveSm.snap (driveSm.getTarget()); inSm.snap (inSm.getTarget()); outSm.snap (outSm.getTarget());
        mixSm.snap (mixSm.getTarget()); bypassSm.snap (bypassSm.getTarget());
        driveDelay.fill (driveSm.current() * inSm.current());
        firstBlock = false;
    }

    // crosstalk from the other tracks on the same bus (capacitive: rises with frequency)
    const bool xtalk = prm.busCrosstalk > 0.001 && busGroup >= 0;
    if (xtalk)
    {
        SharedPowerBus::instance().readOthers (busGroup, busSlot, bleed.data(), numSamples);
        const double g = dbToGain (-90.0 + 50.0 * prm.busCrosstalk);
        for (int i = 0; i < numSamples; ++i) bleed[static_cast<size_t> (i)] = g * bleedHp.highpass (bleed[static_cast<size_t> (i)]);
    }

    double ipk[2] = { 0, 0 }, ims[2] = { 0, 0 };
    for (int i = 0; i < numSamples; ++i)
    {
        const double a = inL[i], b = inR[i];
        ipk[0] = std::max (ipk[0], std::abs (a)); ipk[1] = std::max (ipk[1], std::abs (b));
        ims[0] += a * a; ims[1] += b * b;
        dryL[static_cast<size_t> (i)] = dryDelay[0].process (a);
        dryR[static_cast<size_t> (i)] = dryDelay[1].process (b);
        const double drv = driveSm.next();
        const double trim = inSm.next();
        const double g = drv * trim * voltsFS;
        const double x = xtalk ? bleed[static_cast<size_t> (i)] : 0.0;
        wetL[static_cast<size_t> (i)] = (a + x) * g * chanDrive[0];
        wetR[static_cast<size_t> (i)] = (b + x) * g * chanDrive[1];
        driveHist[static_cast<size_t> (i)] = driveDelay.process (drv * trim);
    }

    const bool fullyBypassed = prm.bypass && bypassSm.current() > 0.99999;
    if (! fullyBypassed)
    {
        int off = 0;
        while (off < numSamples)
        {
            const int n = std::min (kSubBlock - gridPhase, numSamples - off);
            processSubBlock (wetL.data() + off, wetR.data() + off, n);
            off += n;
        }
    }
    else
    {
        for (int i = 0; i < numSamples; ++i) { wetL[static_cast<size_t> (i)] = 0.0; wetR[static_cast<size_t> (i)] = 0.0; }
    }

    double opk[2] = { 0, 0 }, oms[2] = { 0, 0 };
    double lr = 0, ll = 0, rr = 0, dlr = 0, dll = 0, drr = 0, monoW = 0, monoD = 0, nullE = 0, dryE = 0;
    const double invVolts = 1.0 / voltsFS;
    const bool staticComp = prm.autoGain >= 1;
    const bool dynamicComp = prm.autoGain == 2;

    for (int i = 0; i < numSamples; ++i)
    {
        const size_t k = static_cast<size_t> (i);
        const double comp = staticComp ? 1.0 / std::max (driveHist[k], 1e-6) : 1.0;
        double wl = wetL[k] * invVolts * comp / chanDrive[0];
        double wr = wetR[k] * invVolts * comp / chanDrive[1];

        if (dynamicComp && ! fullyBypassed)
        {
            dryEnergy += (dryL[k] * dryL[k] + dryR[k] * dryR[k] - dryEnergy) * dynCoeff;
            wetEnergy += (wl * wl + wr * wr - wetEnergy) * dynCoeff;
            if (dryEnergy > 1e-7 && wetEnergy > 1e-9)
            {
                const double target = clampd (std::sqrt (dryEnergy / wetEnergy), 0.35, 2.8);
                dynGain += (target - dynGain) * dynCoeff * 4.0;
            }
            wl *= dynGain; wr *= dynGain;
        }

        const double el = wl - dryL[k], er = wr - dryR[k];
        nullE += el * el + er * er;
        dryE += dryL[k] * dryL[k] + dryR[k] * dryR[k];

        const double mix = mixSm.next();
        double yl = dryL[k] + mix * (wl - dryL[k]);
        double yr = dryR[k] + mix * (wr - dryR[k]);

        const double byp = bypassSm.next();
        if (byp > 0.0)
        {
            yl = byp >= 1.0 ? dryL[k] : yl + byp * (dryL[k] - yl);
            yr = byp >= 1.0 ? dryR[k] : yr + byp * (dryR[k] - yr);
        }
        const double ot = outSm.next();
        if (ot != 1.0) { yl *= ot; yr *= ot; }

        inL[i] = yl;
        if (stereo) inR[i] = yr;
        monoOut[k] = 0.5 * (yl + yr);

        opk[0] = std::max (opk[0], std::abs (yl)); opk[1] = std::max (opk[1], std::abs (yr));
        oms[0] += yl * yl; oms[1] += yr * yr;
        lr += yl * yr; ll += yl * yl; rr += yr * yr;
        dlr += dryL[k] * dryR[k]; dll += dryL[k] * dryL[k]; drr += dryR[k] * dryR[k];
        monoW += (wl + wr) * (wl + wr);
        monoD += (dryL[k] + dryR[k]) * (dryL[k] + dryR[k]);
        scopeL.push (static_cast<float> (yl));
        scopeR.push (static_cast<float> (yr));
        scopeInL.push (static_cast<float> (dryL[k]));
        scopeInR.push (static_cast<float> (dryR[k]));
        analyseTransient (0.5 * (dryL[k] + dryR[k]), 0.5 * (yl + yr));
    }

    if (busGroup >= 0)
        SharedPowerBus::instance().writeAudio (busGroup, busSlot, monoOut.data(), numSamples);

    // ----- diagnostics
    const double inv = 1.0 / numSamples;
    const double a = std::exp (-numSamples / (0.3 * fs));
    for (int c = 0; c < 2; ++c)
    {
        mInMs[c] = a * mInMs[c] + (1.0 - a) * ims[c] * inv;
        mOutMs[c] = a * mOutMs[c] + (1.0 - a) * oms[c] * inv;
        mInPk[c] = std::max (ipk[c], mInPk[c] * std::exp (-numSamples / (0.5 * fs)));
        mOutPk[c] = std::max (opk[c], mOutPk[c] * std::exp (-numSamples / (0.5 * fs)));
        diag.inPeak[c].store (static_cast<float> (mInPk[c]), std::memory_order_relaxed);
        diag.outPeak[c].store (static_cast<float> (mOutPk[c]), std::memory_order_relaxed);
        diag.inRms[c].store (static_cast<float> (std::sqrt (mInMs[c])), std::memory_order_relaxed);
        diag.outRms[c].store (static_cast<float> (std::sqrt (mOutMs[c])), std::memory_order_relaxed);
    }
    mLR = a * mLR + (1 - a) * lr; mLL = a * mLL + (1 - a) * ll; mRR = a * mRR + (1 - a) * rr;
    dLR = a * dLR + (1 - a) * dlr; dLL = a * dLL + (1 - a) * dll; dRR = a * dRR + (1 - a) * drr;
    mMonoW = a * mMonoW + (1 - a) * monoW; mMonoD = a * mMonoD + (1 - a) * monoD;
    mNull = a * mNull + (1 - a) * nullE; mDryE = a * mDryE + (1 - a) * dryE;
    diag.correlation.store (static_cast<float> (mLL * mRR > 1e-20 ? mLR / std::sqrt (mLL * mRR) : 1.0), std::memory_order_relaxed);
    diag.dryCorrelation.store (static_cast<float> (dLL * dRR > 1e-20 ? dLR / std::sqrt (dLL * dRR) : 1.0), std::memory_order_relaxed);
    {
        const double wetRatio = (mLL + mRR) > 1e-20 ? mMonoW / (mLL + mRR) : 2.0;
        const double dryRatio = (dLL + dRR) > 1e-20 ? mMonoD / (dLL + dRR) : 2.0;
        diag.monoLossDb.store (static_cast<float> (10.0 * std::log10 (std::max (wetRatio, 1e-9) / std::max (dryRatio, 1e-9))), std::memory_order_relaxed);
    }
    diag.nullResidualDb.store (static_cast<float> (mDryE > 1e-20 ? 10.0 * std::log10 (std::max (mNull / mDryE, 1e-20)) : -200.0), std::memory_order_relaxed);

    const int mainRail = net.mainRail();
    diag.railVolts.store (static_cast<float> (net.supply (mainRail).volts()), std::memory_order_relaxed);
    diag.railNominal.store (static_cast<float> (net.supply (mainRail).nominalVolts()), std::memory_order_relaxed);
    diag.railFactor.store (static_cast<float> (net.factor (mainRail)), std::memory_order_relaxed);
    if (ripMax[mainRail] > ripMin[mainRail]) diag.ripplePP.store (static_cast<float> (ripMax[mainRail] - ripMin[mainRail]), std::memory_order_relaxed);
    double totalI = 0.0;
    for (int k = 0; k < PowerNetwork::kRails; ++k)
    {
        diag.railUsed[k].store (net.used (k) ? 1 : 0, std::memory_order_relaxed);
        diag.railV[k].store (static_cast<float> (net.supply (k).volts()), std::memory_order_relaxed);
        diag.railNom[k].store (static_cast<float> (net.supply (k).nominalVolts()), std::memory_order_relaxed);
        if (ripMax[k] > ripMin[k]) diag.railRipple[k].store (static_cast<float> (ripMax[k] - ripMin[k]), std::memory_order_relaxed);
        if (net.used (k) && k == mainRail) totalI = ownPowerW[k] / net.config (k).vNominal + net.config (k).quiescent;
    }
    diag.supplyCurrent.store (static_cast<float> (totalI), std::memory_order_relaxed);
    diag.mainsLoad.store (static_cast<float> (net.mainsLoad()), std::memory_order_relaxed);
    diag.busInstances.store (busGroup >= 0 ? busCount + 1 : 0, std::memory_order_relaxed);
    diag.humDbfs.store (static_cast<float> (prm.groundLoop > 0.001 ? -110.0 + 70.0 * prm.groundLoop : -200.0), std::memory_order_relaxed);
    diag.oversampling.store (kFactors[osIdx], std::memory_order_relaxed);
    diag.latency.store (lat, std::memory_order_relaxed);
    diag.gainCompDb.store (static_cast<float> (gainToDb (dynGain)), std::memory_order_relaxed);
    diag.depthCornerHz[0].store (static_cast<float> (depth.cornerHz (0)), std::memory_order_relaxed);
    diag.depthCornerHz[1].store (static_cast<float> (depth.cornerHz (1)), std::memory_order_relaxed);

    double its = 0.0; int itCount = 0;
    float gr = 0.0f;
    for (int pos = 0; pos < kChainPositions; ++pos)
    {
        Stage* sl = chain[0][static_cast<size_t> (pos)];
        Stage* sr = chain[1][static_cast<size_t> (pos)];
        const double act = sl ? 0.5 * (sl->activity + (sr ? sr->activity : sl->activity)) : 0.0;
        diag.stageActivity[pos].store (static_cast<float> (act), std::memory_order_relaxed);
        diag.stageTempC[pos].store (static_cast<float> (0.5 * (thermal[0][pos].kelvin() + thermal[1][pos].kelvin()) - constants::zeroCelsius), std::memory_order_relaxed);
        diag.stageCpuUs[pos].store (static_cast<float> (stageTime[pos]), std::memory_order_relaxed);
        if (sl && sl->lastNewtonIterations > 0) { its += sl->lastNewtonIterations; ++itCount; }
        if (sl && isTransformer (chainTypes[pos]) && pos <= PosAmpA)
            diag.transformerFlux.store (static_cast<float> (static_cast<TransformerStage*> (sl)->flux()), std::memory_order_relaxed);
        if (sl && isCompressorType (chainTypes[pos]))
            gr = static_cast<float> (static_cast<CompressorStage*> (sl)->gainReductionDb());
    }
    diag.compGainReductionDb.store (gr, std::memory_order_relaxed);
    if (currentBank)
    {
        int fails = 0;
        for (auto& row : currentBank->stages)
            for (auto& st : row)
                if (st) fails += st->failures();
        diag.netlistFailures.store (fails, std::memory_order_relaxed);
    }
    diag.newtonIterations.store (static_cast<float> (itCount > 0 ? its / itCount : 0.0), std::memory_order_relaxed);
    const double elapsed = std::chrono::duration<double> (Clock::now() - tStart).count();
    const double load = elapsed / (numSamples / fs);
    diag.cpuLoad.store (static_cast<float> (0.9 * diag.cpuLoad.load (std::memory_order_relaxed) + 0.1 * load), std::memory_order_relaxed);
}

std::vector<std::string> AnalogEngine::operatingPointReport() const
{
    std::vector<std::string> out;
    for (int pos = 0; pos < kChainPositions; ++pos)
    {
        if (chainTypes[pos] == StageType::None) continue;
        const Stage* s = chain[0][static_cast<size_t> (pos)];
        std::string line = std::string (stageTypeNamePl (chainTypes[pos]));
        if (s)
        {
            const auto op = s->operatingPoint();
            if (! op.empty()) line += "  |  " + op;
        }
        out.push_back (line);
    }
    return out;
}

} // namespace mateo::engine
