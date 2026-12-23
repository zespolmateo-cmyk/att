// Mateo Infinity Pro - loudness and true peak (ITU-R BS.1770-4, EBU R128, EBU Tech 3341 / 3342)
// Real-time safe: prepare() allocates, process() never does. Results are published through
// atomics, so the GUI thread can read them while the audio thread measures.
#pragma once

#include "../DSP/Biquad.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace mateo::analysis
{

constexpr double kSilenceLufs = -200.0;

// K-weighting filter (pre-filter shelf + RLB high-pass) for any sample rate
void kWeighting (double fs, dsp::BiquadCoeffs& shelf, dsp::BiquadCoeffs& highPass);

// 4x (fs <= 50 kHz), 2x (fs <= 100 kHz) or 1x oversampled peak detector
class TruePeakDetector
{
public:
    void prepare (double fs);
    void reset() noexcept;
    // returns the largest absolute value of the interpolated signal around this input sample
    double process (double x) noexcept;
    int oversampling() const noexcept { return factor; }

private:
    static constexpr int kTapsPerPhase = 24;
    int factor = 4;
    std::vector<double> taps;                 // factor * kTapsPerPhase, phase-major
    std::array<double, kTapsPerPhase> hist {};
    int pos = 0;
};

// histogram with 0.01 LU bins for gated statistics without storing every block
class LoudnessHistogram
{
public:
    static constexpr double kLo = -70.0, kHi = 20.0, kStep = 0.01;
    static constexpr int kBins = 9000;
    LoudnessHistogram();
    void reset() noexcept;
    void add (double lufs, double energy) noexcept;
    // gated mean (integrated loudness, relative gate in LU below the absolute-gated mean)
    double gatedMean (double relativeGateLu) const noexcept;
    // loudness range: L95 - L10 of the values above the relative gate (EBU Tech 3342)
    double range (double relativeGateLu) const noexcept;
    std::uint64_t count() const noexcept { return total; }

private:
    std::vector<std::uint32_t> counts;
    std::vector<double> energies;
    std::uint64_t total = 0;
    double totalEnergy = 0.0;
    double relativeThreshold (double relativeGateLu) const noexcept;
};

class LoudnessMeter
{
public:
    static constexpr int kMaxChannels = 16;

    void prepare (double fs, int numChannels);
    // channel weight: 1.0 front, 1.41 surround, 0 = excluded (LFE)
    void setChannelWeight (int channel, double weight) noexcept;
    void requestReset() noexcept { resetRequested.store (true); }
    void process (const double* const* channels, int numChannels, int numSamples) noexcept;

    double momentary() const noexcept { return mom.load(); }
    double shortTerm() const noexcept { return st.load(); }
    double integrated() const noexcept { return integ.load(); }
    double loudnessRange() const noexcept { return lra.load(); }
    double truePeakDb() const noexcept { return tpMax.load(); }          // since reset, dBTP
    double truePeakRecentDb() const noexcept { return tpRecent.load(); } // last 100 ms, dBTP
    double measuredSeconds() const noexcept { return seconds.load(); }   // audio above the absolute gate

    // offline helper: integrated loudness of a whole stereo / mono signal
    static double integratedOf (const float* l, const float* r, int n, double fs);

private:
    void finishSubBlock() noexcept;
    void doReset() noexcept;

    double sampleRate = 48000.0;
    int channels = 2, subLen = 4800, subPos = 0, subCount = 0;
    std::array<double, kMaxChannels> weight {};
    std::array<dsp::Biquad, kMaxChannels> shelf, hp;
    std::array<TruePeakDetector, kMaxChannels> tp;
    std::array<double, kMaxChannels> subSum {};
    std::array<double, 30> ring {};          // weighted mean square of the last 30 sub-blocks (100 ms each)
    int ringPos = 0;
    double tpBlock = 0.0, tpHold = 0.0;
    LoudnessHistogram blocks, shortTerms;
    std::atomic<bool> resetRequested { false };
    std::atomic<double> mom { kSilenceLufs }, st { kSilenceLufs }, integ { kSilenceLufs }, lra { 0.0 };
    std::atomic<double> tpMax { kSilenceLufs }, tpRecent { kSilenceLufs }, seconds { 0.0 };
};

inline double energyToLufs (double z) noexcept { return z > 0.0 ? -0.691 + 10.0 * std::log10 (z) : kSilenceLufs; }
inline double lufsToEnergy (double l) noexcept { return std::pow (10.0, (l + 0.691) / 10.0); }

} // namespace mateo::analysis
