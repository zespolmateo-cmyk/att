// Mateo Engineering Studio Pro - Etap 5: hardware matching ("learning" a real device),
// circuit identification and the CPU benchmark.
//
// Workflow: the plugin writes a calibration signal (sync chirp, logarithmic sweep, 1 kHz bursts at
// seven levels, 100 Hz bursts, silence). The user plays it through the real device and records the
// result. analyseCalibration() aligns the recording (cross-correlation with the sync chirp) and
// measures frequency response, gain against level (compression), 2nd / 3rd harmonics and THD at each
// level, low-frequency saturation and the noise floor. fitToHardware() then searches the macro
// controls of the analog engine (Nelder-Mead) until the engine produces the same measurements, and
// sets the output trim for the same absolute gain. identifyCircuit() compares the measurements with
// every built-in circuit model and ranks them.
#pragma once

#include "AnalogEngine.h"

#include <functional>
#include <string>
#include <vector>

namespace mateo::engine::lab
{

struct CalibrationLayout
{
    double fs = 48000.0;
    int syncStart = 0, syncEnd = 0;
    int sweepStart = 0, sweepEnd = 0;
    double sweepF0 = 20.0, sweepF1 = 20000.0, sweepAmp = 0.1;
    std::vector<int> burstStart, burstEnd;      // 1 kHz bursts, then the 100 Hz bursts
    std::vector<double> burstDb, burstHz;
    int tailStart = 0, total = 0;
};

CalibrationLayout calibrationLayout (double fs);
std::vector<double> makeCalibrationSignal (double fs);

struct HwFeatures
{
    bool ok = false;
    std::string message;
    int delay = 0;
    bool inverted = false;
    std::vector<double> freqs, respDb;          // frequency response relative to 1 kHz
    std::vector<double> levelsDb, gainDb;       // 1 kHz bursts: input level, gain out/in [dB]
    std::vector<double> h2Db, h3Db, thdPct;     // harmonics relative to the fundamental
    double lfGainDb[2] {}, lfH2Db[2] {}, lfH3Db[2] {};
    double noiseDbfs = -200.0;
};

HwFeatures analyseCalibration (const std::vector<double>& recording, double fs);
HwFeatures measureEngineFeatures (const EngineParams& p, double fs);
double featureDistance (const HwFeatures& target, const HwFeatures& candidate, bool absoluteGain);

using StopProgress = std::function<bool (float, const std::string&)>;   // return false to stop

struct FitResult
{
    bool ok = false;
    std::string message;
    EngineParams params;
    double errorBefore = 0.0, errorAfter = 0.0;
    int evaluations = 0;
    HwFeatures fitted;
    std::vector<std::string> log;
};
FitResult fitToHardware (const HwFeatures& target, EngineParams start, double fs, const StopProgress& progress = {}, int maxEvaluations = 70);

struct IdMatch { ModelId model = ModelId::BritClassA; double drive = 0.5; double distance = 0.0; double similarity = 0.0; };
std::vector<IdMatch> identifyCircuit (const HwFeatures& target, double fs, const StopProgress& progress = {},
                                      const std::vector<double>& drives = { 0.25, 0.5, 0.75 });

struct BenchRow { std::string name; double cpu[4] {}; double usPerSample[4] {}; };   // oversampling x1 x2 x4 x8
std::vector<BenchRow> benchmark (double fs, double seconds, const StopProgress& progress = {});

} // namespace mateo::engine::lab
