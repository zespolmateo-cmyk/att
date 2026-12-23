// Mateo Infinity Pro - headphone correction profiles (etap M7).
// A profile is a set of parametric filters plus a preamp that keeps the EQ at or below 0 dB. It comes
// from a measurement of the headphones made by somebody with an ear simulator: no microphone in a
// studio can measure headphones the way an ear hears them. Two formats are read:
//   * Equalizer APO / AutoEQ "ParametricEQ.txt": Preamp and Filter lines (PK, LSC, HSC, LS, HS);
//     any other filter type is refused, so a profile is never applied half-way;
//   * AutoEQ results CSV (frequency, raw, target, ...): the response of the headphones and the target
//     it was compared to; the filters are fitted here, with the same limits as the room correction.
// Nothing is invented: without a target in the file there is no correction.
#pragma once

#include "../DSP/ParametricEq.h"

#include <string>
#include <vector>

namespace mateo::headphone
{

struct HeadphoneProfile
{
    std::string name, source;                 // source: "APO" or "CSV"
    double preampDb = 0.0;
    std::vector<dsp::EqBand> bands;
    // a profile fitted from a response keeps it for the chart (empty for APO files)
    std::vector<double> hz, rawDb, targetDb;
    double rmsBeforeDb = 0.0, rmsAfterDb = 0.0;   // deviation from the target 20 Hz - 10 kHz

    double eqDb (double hz, double fs = 48000.0) const;        // filters + preamp
    double maxGainDb (double fs = 48000.0) const;              // highest of eqDb, 20 Hz - 20 kHz
    bool validate (std::string& error) const;                  // Polish
};

static constexpr int kMaxHeadphoneBands = 20;

bool parseEqualizerApo (const std::string& text, HeadphoneProfile& out, std::string& error);
bool parseAutoEqCsv (const std::string& text, std::vector<double>& hz, std::vector<double>& raw, std::vector<double>& target, std::string& error);
// filters that bring the response to the target (up to +6 dB boost, 10 bands), preamp for 0 dB headroom
HeadphoneProfile designFromResponse (const std::string& name, const std::vector<double>& hz, const std::vector<double>& raw,
                                     const std::vector<double>& target, double fs = 48000.0);

} // namespace mateo::headphone
