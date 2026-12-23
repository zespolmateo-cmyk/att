// Mateo Infinity Pro - loopback test: a cable from a spare output to a spare input of the interface
// (Ferrofish A16 -> A16, one clock). A logarithmic sweep is played and recorded; deconvolution gives
// the impulse response of the whole path: round-trip latency as the program sees it (sub-sample),
// gain, polarity, noise floor and signal-to-noise ratio. The latency is needed later to align
// acoustic measurements (etap M4).
#pragma once

#include <string>
#include <vector>

namespace mateo::measure
{

struct LoopbackSignal
{
    double fs = 48000.0;
    double levelDbfs = -30.0;          // peak level of the sweep
    int preSilence = 0;                // samples of silence before the sweep (noise floor)
    int sweepLength = 0;
    int total = 0;                     // stimulus length = recording length
    double f1 = 20.0, f2 = 20000.0;
    std::vector<double> stimulus;
};

// 0.3 s silence, 1.5 s log sweep (50 ms fades), 1.2 s silence: latencies up to about 1 s fit
LoopbackSignal makeLoopbackSignal (double fs, double levelDbfs);

struct LoopbackResult
{
    bool ok = false;
    std::string message;               // Polish, UTF-8
    double latencySamples = 0.0;       // round trip, fractional
    double latencyMs = 0.0;
    double gainDb = 0.0;               // output -> input level change
    bool inverted = false;
    double noiseFloorDbfs = -200.0;    // RMS of the input before the sweep arrives
    double signalDbfs = -200.0;        // RMS of the recorded sweep
    double snrDb = 0.0;
    double peakDbfs = -200.0;          // largest recorded sample
    bool clipped = false;
    std::vector<float> impulseDb;      // |h| in dB around the peak (for display)
    int impulsePeakIndex = 0;          // index of the peak inside impulseDb
};

LoopbackResult analyseLoopback (const LoopbackSignal& s, const std::vector<double>& recorded);

} // namespace mateo::measure
