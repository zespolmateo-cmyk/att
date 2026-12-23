// Mateo Infinity Pro - acoustic measurement of one speaker at the listening position.
// A logarithmic sweep goes to the speaker and, at the same time, to the loopback output; the
// microphone and the loopback input are recorded sample-aligned. Deconvolution gives the impulse
// responses: the loopback one is the timing reference (latency of the interface), the microphone one
// gives the response in dB SPL (with the microphone calibration file and the SPL calibration),
// the phase, the time of flight and the distance to the speaker.
#pragma once

#include "MicCalibration.h"
#include "SplCalibration.h"

#include <string>
#include <vector>

namespace mateo::acoustic
{

struct SweepPlan
{
    double fs = 48000.0, f1 = 20.0, f2 = 20000.0;
    double levelDbfs = -20.0;          // peak level of the sweep
    int pre = 0, sweepLength = 0, total = 0;
    std::vector<double> stimulus;
};

// silence (noise floor), exponential sweep with 30 ms fades, silence for the room to decay
SweepPlan makeSweepPlan (double fs, double f1, double f2, double levelDbfs, double sweepSeconds = 4.0, double tailSeconds = 1.5, double preSeconds = 0.5);

struct AcousticResult
{
    bool ok = false;
    std::string message;                       // Polish, UTF-8
    double fs = 48000.0, f1 = 20.0, f2 = 20000.0, levelDbfs = -20.0;

    std::vector<double> hz, levelDb, phaseDeg; // 1/48 octave grid, not smoothed
    bool calibrated = false, micCorrected = false;
    int calMethod = 0;
    double uncertaintyDb = 0.0;

    std::vector<float> ir;                     // impulse response from 20 ms before the arrival, up to 1 s
    double irStartMs = 0.0;                    // time of ir[0] relative to the arrival of the sound
    double arrivalMs = 0.0;                    // after the stimulus left the program (includes the interface)
    double systemLatencySamples = -1.0;        // from the loopback (recorded now or from the loopback test)
    bool timingFromLoopback = false;
    double timeOfFlightMs = -1.0, distanceM = -1.0;

    double snrDb = 0.0, noiseDbfs = -200.0, micPeakDbfs = -200.0;
    bool clipped = false;
    double levelAt1k = -200.0;                 // 1/3 octave smoothed
};

std::vector<double> logGrid (double fLo, double fHi, int perOctave);

// loop: recording of the loopback input (nullptr if not wired); fallbackLatency: result of the
// loopback test in samples (< 0 if none)
AcousticResult analyseAcoustic (const SweepPlan& plan, const std::vector<double>& mic, const std::vector<double>* loop,
                                double fallbackLatency, const MicCalibration* cal, const SplCalibration& spl, double speedOfSound = 343.0);

// power smoothing over 1/fraction octave (fraction = 3 -> 1/3 octave)
std::vector<double> smoothFractional (const std::vector<double>& hz, const std::vector<double>& db, double fraction);
// power average of several curves on the same grid (several microphone positions)
std::vector<double> powerAverage (const std::vector<std::vector<double>>& curves);
double valueAt (const std::vector<double>& hz, const std::vector<double>& db, double f);

} // namespace mateo::acoustic
