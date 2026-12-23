// Mateo Infinity Pro - subwoofer to mains alignment at the crossover (etap M6).
// From the measured impulse responses at the listening position (absolute timing from the loopback
// cable, so the subwoofer and the mains share one clock) and the correction every speaker gets, the
// sum of the mains (high-passed) and the subwoofer (low-passed) is predicted around the crossover.
// The subwoofer delay (or the mains delay) and polarity are chosen so the two parts add up as fully as
// possible from half to twice the crossover frequency. Done for every crossover choice and phase mode,
// so a change in MONITORING never needs a new measurement.
#pragma once

#include "AcousticMeasurement.h"
#include "../DSP/ParametricEq.h"
#include "../Monitor/BassManager.h"

#include <complex>
#include <string>
#include <vector>

namespace mateo::acoustic
{

struct ComplexCurve
{
    std::vector<double> hz;
    std::vector<std::complex<double>> h;
    bool ok() const noexcept { return ! hz.empty() && hz.size() == h.size(); }
};

// complex response with absolute timing (t = 0: the stimulus left the program); the impulse response
// is used up to windowMs after the arrival (tapered over the last quarter)
ComplexCurve complexResponse (const AcousticResult& r, const std::vector<double>& hz, double windowMs = 500.0);

// response of one channel's correction. phaseMode 0: every EQ band minimum phase (IIR, NAGRANIE);
// 1: bands below mixedSplitHz minimum phase, the others with zero phase (FIR); 2: all zero phase.
// The constant latency of the FIR is the same on every channel and is left out.
std::complex<double> correctionResponse (const std::vector<dsp::EqBand>& bands, double gainDb, double delayMs, int phaseMode,
                                         double hz, double fs, double mixedSplitHz = 250.0);

struct BassChannel
{
    std::string name;
    bool isSub = false;
    bool front = true;                      // L / P: carries the mono low end of a stereo mix
    ComplexCurve resp;                      // measured, listening position
    std::vector<dsp::EqBand> bands;         // its correction (empty: none)
    double gainDb = 0.0, delayMs = 0.0;
};

struct SumLoss { double meanDb = 0.0, worstDb = 0.0; };

inline std::vector<double> crossoverChoices() { return { 60.0, 70.0, 80.0, 90.0, 100.0, 110.0, 120.0 }; }

// loss of the predicted sum against perfect addition, fc/2 - 2 fc; relDelayMs > 0 delays the subwoofer
SumLoss crossoverLoss (const std::vector<BassChannel>& in, double fc, int phaseMode, double relDelayMs, bool invert, double fs);
// predicted parts and sums on the whole grid of the responses (for the chart in ACOUSTIC LAB):
// mains high-passed, subwoofer low-passed, their sum without and with the alignment, dB
struct CrossoverCurves { std::vector<double> hz, mainsDb, subDb, plainDb, alignedDb; };
CrossoverCurves crossoverCurves (const std::vector<BassChannel>& in, double fc, int phaseMode, const monitor::BassAlignment* a, double fs);

// every crossover x phase mode; empty when there is no subwoofer or no main speaker with a response
std::vector<monitor::BassAlignment> designBassAlignment (const std::vector<BassChannel>& in, double fs,
                                                         const std::vector<double>& crossovers = crossoverChoices());

} // namespace mateo::acoustic
