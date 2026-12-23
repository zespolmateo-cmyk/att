// Mateo Infinity Pro - automatic room correction (etap M5).
// From the averaged response at the listening position and a target curve, every speaker gets:
//   * parametric EQ bands (peaks are cut precisely; dips are filled only as far as their 1/3 octave
//     average allows and never above the boost limit, so narrow cancellations are not "fed" with power),
//   * a level trim (speakers matched to the quietest one; the subwoofer to the target level),
//   * a delay that makes all sounds arrive together,
//   * a common headroom gain that keeps every channel at or below 0 dB (nothing can clip because of it).
// Everything stays inside the chosen frequency range and fades out half an octave beyond it.
#pragma once

#include "TargetCurve.h"
#include "../DSP/ParametricEq.h"

#include <string>
#include <vector>

namespace mateo::acoustic
{

struct CorrectionOptions
{
    double fLow = 20.0, fHigh = 500.0;      // range of the correction
    double maxBoostDb = 4.0, maxCutDb = -15.0;
    int maxBands = 10;
    bool alignLevels = true, alignTime = true;
    double designFs = 48000.0;
};

struct SpeakerInput
{
    std::string name;
    bool isSub = false;
    std::vector<double> hz, db;             // response at the listening position (power average of positions)
    double flightMs = -1.0;                 // arrival after the interface latency (primary position)
};

struct SpeakerCorrection
{
    std::string name;
    bool isSub = false;
    std::vector<dsp::EqBand> bands;
    double trimDb = 0.0;                    // level match
    double gainDb = 0.0;                    // trim + common headroom: the gain the channel gets
    double delayMs = 0.0;
    double fLow = 0.0, fHigh = 0.0;         // range actually corrected
    std::vector<double> hz, smoothed, target, correctionDb, predicted;   // measurement grid, dB
    double rmsBeforeDb = 0.0, rmsAfterDb = 0.0;   // deviation from the target inside the range
    double maxBoostDb = 0.0;                // highest gain of the EQ
    std::string note;                       // Polish
};

struct CorrectionSet
{
    bool ok = false;
    std::string message;                    // Polish
    std::string targetId;
    CorrectionOptions options;
    std::vector<SpeakerCorrection> speakers;
    double headroomDb = 0.0;                // common gain that keeps everything <= 0 dB
    double bypassMatchDb = 0.0;             // loudness of the corrected sound vs the uncorrected one
};

CorrectionSet designCorrection (const std::vector<SpeakerInput>& in, const TargetCurve& target, const CorrectionOptions& o);

// least squares fit of peaking bands to a desired correction curve (dB) with weights;
// exposed for the tests
std::vector<dsp::EqBand> fitParametric (const std::vector<double>& hz, const std::vector<double>& desired, const std::vector<double>& weight,
                                        double maxBoostDb, double maxCutDb, int maxBands, double fs);

} // namespace mateo::acoustic
