// Mateo Engineering Studio Pro - ANALOG 3D ENGINE (real-time)
// One coherent environment: signal level -> stage currents -> power network (three rails from one
// mains transformer) -> operating points -> saturation, phase and noise of every stage.
// Etap 2: full chain  INPUT > IN-TX > AMP A > EQ/COMP > COMP/EQ > AMP B > OUT-TX > OUTPUT,
// stereo-linked compressors, ground-loop hum and crosstalk between tracks on a shared bus.
#pragma once
#include <cstdint>   // GCC 15: no longer included indirectly

#include "StageFactory.h"
#include "DepthEngine.h"
#include "Environment.h"
#include "Meters.h"
#include "../DSP/Oversampler.h"
#include "../DSP/Filters.h"

#include <array>
#include <vector>
#include <memory>
#include <string>
#include <atomic>

namespace mateo::engine
{

enum class EngineMode { SingleAnalog = 0, FullChain = 1, Matrix = 2 };

enum class ModelId
{
    BritClassA = 0,
    ConsoleChannel,
    AmericanDiscrete,
    TubePreampAX7,
    TubeWarmAU7,
    IronVintage,
    DiscreteTransistor,
    ModernOpAmp,
    VintageIC,
    PentodePre,
    Count
};

inline const char* modelName (ModelId m)
{
    switch (m)
    {
        case ModelId::BritClassA:         return "BRIT CLASS-A PRE";
        case ModelId::ConsoleChannel:     return "CONSOLE CHANNEL";
        case ModelId::AmericanDiscrete:   return "AMERICAN DISCRETE";
        case ModelId::TubePreampAX7:      return "TUBE PREAMP AX7";
        case ModelId::TubeWarmAU7:        return "TUBE WARM AU7";
        case ModelId::IronVintage:        return "VINTAGE IRON";
        case ModelId::DiscreteTransistor: return "DISCRETE TRANSISTOR";
        case ModelId::ModernOpAmp:        return "MODERN OP-AMP";
        case ModelId::VintageIC:          return "VINTAGE IC";
        case ModelId::PentodePre:         return "PENTODE PRE EF86";
        case ModelId::Count:              break;
    }
    return "?";
}

inline const char* modelNamePl (ModelId m)
{
    switch (m)
    {
        case ModelId::BritClassA:         return "BRYTYJSKI PREAMP KLASY A";
        case ModelId::ConsoleChannel:     return "KANAŁ KONSOLI";
        case ModelId::AmericanDiscrete:   return "AMERYKAŃSKI DYSKRETNY";
        case ModelId::TubePreampAX7:      return "PREAMP LAMPOWY AX7";
        case ModelId::TubeWarmAU7:        return "CIEPŁA LAMPA AU7";
        case ModelId::IronVintage:        return "ŻELAZO VINTAGE";
        case ModelId::DiscreteTransistor: return "TRANZYSTOR DYSKRETNY";
        case ModelId::ModernOpAmp:        return "NOWOCZESNY OP-AMP";
        case ModelId::VintageIC:          return "STARY UKŁAD SCALONY";
        case ModelId::PentodePre:         return "PREAMP PENTODOWY EF86";
        case ModelId::Count:              break;
    }
    return "?";
}

inline const char* modelDescription (ModelId m)
{
    switch (m)
    {
        case ModelId::BritClassA:         return "Nickel input transformer 1:2, class-A NPN stage, steel output transformer.";
        case ModelId::ConsoleChannel:     return "Two IC gain stages on a regulated +-16 V rail.";
        case ModelId::AmericanDiscrete:   return "Steel input transformer, discrete class-A op-amp card, steel output transformer.";
        case ModelId::TubePreampAX7:      return "Nickel input transformer, 12AX7 common-cathode stage, steel output transformer.";
        case ModelId::TubeWarmAU7:        return "12AU7 low-mu stage into a vintage steel output transformer.";
        case ModelId::IronVintage:        return "Transformers only: vintage steel input, steel output.";
        case ModelId::DiscreteTransistor: return "Single discrete NPN common-emitter stage with shunt feedback.";
        case ModelId::ModernOpAmp:        return "Low-noise modern op-amp on a regulated rail.";
        case ModelId::VintageIC:          return "Early IC op-amp (slow slew rate) into a steel output transformer.";
        case ModelId::PentodePre:         return "Nickel input transformer, EF86 pentode with screen-grid sag, steel output transformer.";
        case ModelId::Count:              break;
    }
    return "";
}

// chain positions: 1..8 are the free slots of the Analog Matrix (FULL CHAIN uses 1..6 in its fixed order)
constexpr int kChainPositions = 11;
enum ChainPos { PosInput = 0, PosInTx, PosAmpA, PosProc1, PosProc2, PosAmpB, PosOutTx, PosSlot7, PosSlot8, PosSum, PosOutput };
static_assert (kMaxStagesShown >= kChainPositions, "diagnostics must cover every chain position");
static_assert (kMatrixSlots == 8, "matrix slots are positions 1..8");

// one slot of the Analog Matrix
struct MatrixSlot
{
    StageType type = StageType::None;
    bool on = true;           // relay: off = the device is taken out of the circuit
    double trimDb = 0.0;      // drive into this device (level after it is restored)
};

struct EngineParams
{
    // macro knobs, 0..1
    double drive = 0.5, load = 0.3, sag = 0.3, depth = 0.3, phase = 0.4, harmonics = 0.5;
    double crosstalk = 0.2, noise = 0.5, drift = 0.2, transformer = 0.4, dynamics = 0.5, mix = 1.0;

    // advanced
    double inputTrimDb = 0.0, outputTrimDb = 0.0;
    double calibrationDbu = 18.0;   // dBu RMS of a full-scale sine
    double ambientC = 25.0;
    double aging = 0.1, mismatch = 0.3, randomization = 0.5;
    bool matching = false;
    std::uint64_t seed = 1;
    int powerGroup = 0;             // 0 = own supply, 1..4 = shared bus A..D
    double mainsHz = 50.0;
    int oversampling = 4;
    bool highQuality = true;
    int autoGain = 1;               // 0 off, 1 static, 2 loudness
    bool monoSafe = true;
    bool bypass = false;

    EngineMode mode = EngineMode::SingleAnalog;
    ModelId model = ModelId::BritClassA;
    StageType slotIn = StageType::TransformerNickel;
    StageType slotA = StageType::Tube12AX7;
    StageType slotB = StageType::None;
    StageType slotOut = StageType::TransformerSteel;

    // Etap 2
    StageType eqType = StageType::None;     // None / EqPassive / EqConsole
    StageType compType = StageType::None;   // None / CompVca / CompOpto / CompFet / CompVariMu
    bool compBeforeEq = false;
    PassiveEqControls peq;
    ConsoleEqControls ceq;
    CompControls comp;
    double mainsVoltage = 0.0;              // relative mains deviation (-0.1 .. +0.1)
    double groundLoop = 0.0;                // 0 = star ground (no hum)
    double busCrosstalk = 0.0;              // 0 = none

    // Etap 3: Analog Matrix
    std::array<MatrixSlot, kMatrixSlots> matrix {};
    bool matrixParallel = false;            // lane A (slots 1-4) and lane B (slots 5-8) in parallel
    double matrixBlend = 0.5;               // 0 = lane A only, 1 = lane B only

    // Etap 4: Stereo Reality Engine (0 = both channels ideal twins apart from component tolerances)
    double stereoRealism = 0.0;
};

class AnalogEngine
{
public:
    AnalogEngine();
    ~AnalogEngine();

    void prepare (double sampleRate, int maxBlockSize);
    void setParams (const EngineParams& p);
    const EngineParams& params() const noexcept { return prm; }

    void process (double* const* channels, int numChannels, int numSamples) noexcept;

    int latencySamples() const noexcept;
    void resetState();
    void recall (std::uint64_t positionHash);

    Diagnostics& diagnostics() noexcept { return diag; }
    ScopeRing<8192>& scopeLeft() noexcept { return scopeL; }
    ScopeRing<8192>& scopeRight() noexcept { return scopeR; }
    ScopeRing<8192>& scopeInLeft() noexcept { return scopeInL; }     // dry input, aligned with the output
    ScopeRing<8192>& scopeInRight() noexcept { return scopeInR; }

    std::vector<std::string> operatingPointReport() const;
    static void chainFor (const EngineParams& p, StageType (&out)[kChainPositions]);

    // Circuit-to-Audio translator: hand over a compiled netlist (message thread). The audio thread
    // adopts it at the start of its next block; the replaced one comes back for deletion.
    void installNetlistBank (std::unique_ptr<NetlistBank> bank);
    void installNetlistBankNow (std::unique_ptr<NetlistBank> bank);   // not while audio runs (LAB, tests)
    void collectRetiredNetlist();
    bool hasNetlist() const noexcept { return netlistLoaded.load(); }
    double stageTempK (int ch, int pos) const noexcept { return thermal[ch & 1][pos].kelvin(); }

private:
    void rebuildChain();
    void redesignSupply (bool force);
    void applyControls (bool force);
    void processSubBlock (double* l, double* r, int n) noexcept;
    int osIndexFor (int factor) const noexcept;
    static double gaussFast (Rng& r) noexcept;
    static int railIndex (const Stage* s) noexcept;
    void computeImpedances (double* zl, double* zs) const noexcept;
    void adoptBank (NetlistBank* b);
    void linkNetlistTargets();

    EngineParams prm;
    double fs = 48000.0;
    int maxBlock = 512;
    bool prepared = false;

    std::array<std::array<std::array<std::unique_ptr<Stage>, static_cast<size_t> (StageType::Count)>, kChainPositions>, 2> pool;
    std::array<std::array<Stage*, kChainPositions>, 2> chain {};
    StageType chainTypes[kChainPositions] {};

    std::array<std::array<dsp::Oversampler, 6>, 2> os;
    int osIdx = 2;
    std::vector<double> hiL, hiR, ones;
    std::array<std::vector<double>, PowerNetwork::kRails> railOs;
    std::vector<double> dryL, dryR, wetL, wetR, driveHist, bleed, monoOut;

    // power network and shared bus
    PowerNetwork net;
    int busGroup = -1, busSlot = -1, busCount = 0;
    double ownPowerW[PowerNetwork::kRails] {};       // average stage power per rail (last grid cell)
    double othersPowerW[PowerNetwork::kRails] {};
    double ownIdleStageW[PowerNetwork::kRails] {};
    double othersIdleW[PowerNetwork::kRails] {};
    double designedOthersIdle[PowerNetwork::kRails] {};
    bool designedUsed[PowerNetwork::kRails] {};
    double powerAccum[PowerNetwork::kRails] {};
    double prevRail[PowerNetwork::kRails] { 1.0, 1.0, 1.0 };
    int powerSamples = 0;
    int gridPhase = 0;
    double dissAccum[2][kChainPositions] {};

    ThermalNode thermal[2][kChainPositions];
    DriftGenerator drift[2];
    double driftValue[2] {};

    struct NoiseChannel
    {
        Rng rng;
        dsp::FlickerNoise flicker;
        NoiseSpec spec;
    };
    NoiseChannel noise[2][kChainPositions];
    std::vector<double> noiseA[2][kChainPositions];
    std::vector<double> noiseB[2][kChainPositions];

    // ground loop
    std::vector<double> humBuf;
    double humPhase = 0.0;
    dsp::OnePole bleedHp;

    DepthEngine depth;
    dsp::DelayLine dryDelay[2];
    dsp::DelayLine driveDelay;
    dsp::Smoother driveSm, mixSm, outSm, inSm, bypassSm;
    double dynGain = 1.0, dryEnergy = 0.0, wetEnergy = 0.0, dynCoeff = 0.0;

    StageControls lastControls;
    bool controlsValid = false;
    struct SmoothedControls { double v[12] {}; } smoothCtl;
    bool smoothInit = false, firstBlock = true;
    std::uint64_t noiseSeed = 1;

    // metering
    double mInPk[2] {}, mOutPk[2] {}, mInMs[2] {}, mOutMs[2] {};
    double mLR = 0.0, mLL = 0.0, mRR = 0.0, dLR = 0.0, dLL = 0.0, dRR = 0.0;
    double mMonoW = 0.0, mMonoD = 0.0, mNull = 0.0, mDryE = 0.0;
    double stageTime[kChainPositions] {};
    double ripMin[PowerNetwork::kRails] {}, ripMax[PowerNetwork::kRails] {};

    Diagnostics diag;
    ScopeRing<8192> scopeL, scopeR, scopeInL, scopeInR;

    // Etap 4: Stereo Reality Engine and transient analyser
    void configureStereoReality() noexcept;
    void analyseTransient (double dry, double wet) noexcept;
    double chanDrive[2] { 1.0, 1.0 };              // per-channel drive asymmetry (restored at the output)
    double apCoef[2] {}, apState[2] {};            // per-channel HF all-pass (pole spread)
    bool stereoRealOn = false;
    double lastRealism = -1.0;
    std::uint64_t lastRealSeed = 0;
    struct TransientState
    {
        static constexpr int kCap = 2048, kPre = 256;
        double fast = 0.0, slow = 0.0, aFastAtt = 0.0, aFastRel = 0.0, aSlow = 0.0;
        int holdoff = 0, capturePos = -1, prePos = 0;
        float preIn[kPre] {}, preOut[kPre] {};
        float capIn[kCap] {}, capOut[kCap] {};
        double avgCrest = 0.0;
        int count = 0;
    } trans;

    // Etap 3: matrix lanes, slot trims, impedances, translated netlist
    std::vector<double> splitL, splitR, laneAL, laneAR;
    double trimState[kChainPositions] {};
    double blendState = 0.5;
    double lastZl[kChainPositions] {}, lastZs[kChainPositions] {};
    std::unique_ptr<NetlistBank> currentBank;
    std::atomic<NetlistBank*> pendingBank { nullptr }, retiredBank { nullptr };
    std::atomic<bool> netlistLoaded { false };
};

} // namespace mateo::engine
