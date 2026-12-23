// Mateo Infinity Pro - assessment of the listening room against EBU Tech 3276 and ITU-R BS.1116-3
// (etap M5). Every criterion says what was measured, what the document requires, the verdict and
// what to do. Values that cannot be measured (no calibration, no room dimensions, no noise
// measurement) are reported as missing, never guessed.
//
// Tolerance masks (the documents give them as figures; values used here):
//   operational room response, EBU Tech 3276: +-3 dB from 50 Hz to 2 kHz, above 2 kHz the lower limit
//     falls 1 dB/octave (-6 dB at 16 kHz), upper limit +3 dB; Lm = mean of the 1/3 octave bands 200 Hz-4 kHz
//   ITU-R BS.1116-3: as EBU, the lower limit falls 1.5 dB/octave above 2 kHz
//   loudspeaker match (BS.1116-3): responses of the speakers within 2 dB of each other, 50 Hz-16 kHz
//   early reflections (both): within 15 ms at least 10 dB below the direct sound, 1-8 kHz
//   reverberation: Tm (200 Hz-4 kHz) between 0.2 and 0.4 s (EBU), nominal Tm = 0.25 (V / 100 m3)^(1/3);
//     per band relative to Tm: +0.3 s at 63 Hz to +0.05 s at 200 Hz, +-0.05 s 200 Hz-4 kHz,
//     +0.1 / -0.1 s at 8 kHz, -0.1 s at 63 Hz to -0.05 s at 100 Hz (read from BS.1116-3, Fig. 1)
//   background noise: NR 10 preferred, NR 15 at most
//   room: floor 20-60 m2 (two-channel), l/h < 3, w/h < 3, 1.1 w/h <= l/h <= 4.5 w/h - 4,
//     no ratio within 5 % of an integer (EBU)
//   arrival time difference of the speakers: 100 us (3.4 cm)
#pragma once

#include "RoomAnalysis.h"

#include <string>
#include <vector>

namespace mateo::acoustic
{

enum class Verdict { Pass = 0, Warn = 1, Fail = 2, Missing = 3 };

struct Criterion
{
    std::string group, name, standard, measured, required, advice;   // Polish
    Verdict verdict = Verdict::Missing;
};

struct AssessedSpeaker
{
    std::string name;
    bool isSub = false;
    std::vector<double> hz, db;              // averaged response at the listening position
    std::vector<DecayBand> decay;            // octave bands 63 Hz - 8 kHz
    ReflectionAnalysis reflections;
    double distanceM = -1.0;
};

struct AssessmentInput
{
    std::vector<AssessedSpeaker> speakers;
    RoomDimensions dims;
    std::vector<double> noiseOctaves;        // dB SPL, 31.5 Hz - 8 kHz (empty = not measured)
    bool calibrated = false;
};

struct RoomAssessment
{
    std::vector<Criterion> items;
    double tmMeasured = -1.0, tmNominal = -1.0;
    double noiseRatingValue = -1.0;
    int passed = 0, warned = 0, failed = 0, missing = 0;
};

// masks (relative values)
double orrUpperDb (double hz);
double orrLowerEbuDb (double hz);
double orrLowerItuDb (double hz);
double rtUpperS (double hz);
double rtLowerS (double hz);

// 1/3 octave operational room response relative to Lm (bands 50 Hz - 16 kHz)
struct OperationalResponse
{
    std::vector<double> centres, levels, relative;
    double lm = 0.0;
};
OperationalResponse operationalResponse (const std::vector<double>& hz, const std::vector<double>& db);

RoomAssessment assessRoom (const AssessmentInput& in);

} // namespace mateo::acoustic
