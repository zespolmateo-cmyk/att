// Mateo Engineering Studio Pro - Measurement Lab
// Runs an offline copy of the real-time engine with laboratory signals:
// THD / THD+N / harmonic spectrum, SMPTE IMD, frequency & phase response, noise floor,
// aliasing, impulse stability, extreme-level robustness and recovery, null/bypass exactness,
// determinism (Analog Recall), CPU. Used by the plugin's LAB panel and by the CI tests.
#pragma once
#include <cstdint>   // GCC 15: no longer included indirectly

#include "AnalogEngine.h"
#include <functional>
#include <string>
#include <vector>

namespace mateo::engine::lab
{

struct ThdResult
{
    double frequency = 1000.0;
    double levelDbfs = -18.0;
    double fundamentalDbfs = -200.0;
    double thdPercent = 0.0;
    double thdnPercent = 0.0;
    double harmonicsDb[11] {};   // [2..10] relative to fundamental (dBc), [0],[1] unused
};

struct ImdResult { double imdPercent = 0.0; };

struct FreqPoint { double hz = 0.0, magDb = 0.0, phaseDeg = 0.0; };

struct CurvePoint { double inDb = 0.0, outDb = 0.0, grDb = 0.0; };

struct StabilityResult
{
    bool finite = true;
    double maxOutput = 0.0;
    double recoveryMs = 0.0;
    bool impulseDecays = true;
};

struct LabReport
{
    std::string model;
    ThdResult thd;
    ThdResult thdHot;           // +12 dB hotter
    ImdResult imd;
    std::vector<FreqPoint> response;
    double noiseFloorDbfs = -200.0;
    double aliasingDb = -200.0;
    StabilityResult stability;
    bool bypassExact = false;
    bool mixZeroExact = false;
    bool deterministic = false;
    double monoLossDb = 0.0;
    int latency = 0;
    double cpuPercent = 0.0;
    std::vector<std::string> operatingPoints;
    std::vector<CurvePoint> compressionCurve;   // empty when no compressor is in the chain
};

// Render a signal through a fresh engine. Input/output are stereo interleaved by channel vectors.
void render (const EngineParams& p, double fs, const std::vector<double>& inL, const std::vector<double>& inR,
             std::vector<double>& outL, std::vector<double>& outR, int blockSize = 512, std::uint64_t recallHash = 0);

ThdResult measureThd (EngineParams p, double fs, double freq, double levelDbfs);
ImdResult measureImdSmpte (EngineParams p, double fs, double levelDbfs);
std::vector<FreqPoint> measureResponse (EngineParams p, double fs, const std::vector<double>& freqs, double levelDbfs);
double measureNoiseFloor (EngineParams p, double fs);
double measureAliasing (EngineParams p, double fs, double freq, double levelDbfs);
StabilityResult measureStability (EngineParams p, double fs);
bool checkBypassExact (EngineParams p, double fs);
bool checkMixZeroExact (EngineParams p, double fs);
bool checkDeterministic (EngineParams p, double fs);
double measureMonoLoss (EngineParams p, double fs);
double measureCpu (EngineParams p, double fs, double seconds = 1.0);
// static compression curve: 1 kHz sine, steady state at each input level
std::vector<CurvePoint> measureCompressionCurve (EngineParams p, double fs, double fromDb = -42.0, double toDb = 0.0, double stepDb = 3.0);
// release time: seconds from the end of a loud burst until the gain is back within 1 dB
double measureReleaseTime (EngineParams p, double fs, double burstDbfs, double burstSeconds);

using Progress = std::function<void (float, const std::string&)>;
LabReport runFullSuite (const EngineParams& p, double fs, const Progress& progress = {}, bool quick = false);

// Etap 4: Analog DNA fingerprint - the six genes measured on the running circuit (0..100 each)
struct DnaFingerprint
{
    double genes[6] {};              // warmth, saturation, space, age, stability, transients
    double evenOddDb = 0.0;          // even vs odd harmonic energy at -12 dBFS
    double tiltDb = 0.0;             // 60 Hz minus 8 kHz (relative to 1 kHz)
    double thdHotPercent = 0.0;      // THD at -6 dBFS
    double sideDb = -200.0;          // side / mid energy for a mono input
    double noiseDbfs = -200.0;
    double residualDb = -200.0;      // difference between two playbacks (noise, drift, randomness)
    double crestChangeDb = 0.0;      // crest factor of drum hits, output minus input
};
DnaFingerprint measureDna (EngineParams p, double fs, const Progress& progress = {});

// The offline lab engines compile this netlist when the Analog Matrix uses a "custom netlist" slot.
void setLabNetlist (const std::string& text);
std::string formatReport (const LabReport& r);

} // namespace mateo::engine::lab
