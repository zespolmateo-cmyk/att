// Mateo Infinity Pro - ANALYZER LAB (etap M7).
// The audio thread only copies samples into lock-free rings; every analysis runs on the GUI thread
// (or in the tests) from those copies.
//   * SpectrumAnalyzer: FFT 4096 - 65536, window Hann / Blackman-Harris / flat-top, 75% overlap,
//     exponential averaging and peak hold. Two calibrations: a sine reads its peak level in dBFS
//     (per bin), and band levels (fractional octaves, the RTA) sum the power of the bins, so noise and
//     sines both read their true level (AES17: a full-scale sine is 0 dBFS).
//   * StereoAnalyzer: phase correlation (whole band and below 250 Hz / 250 Hz - 4 kHz / above 4 kHz),
//     balance, width (side to mid), mono compatibility, goniometer points.
//   * DynamicsAnalyzer: sample peak, RMS, crest factor, PLR and PSR (EBU R128 / BS.1770 meter of M2),
//     short-term loudness history.
//   * Spectrogram: columns of the spectrum on a logarithmic frequency axis.
#pragma once

#include "Loudness.h"
#include "../DSP/Biquad.h"
#include "../DSP/Fir.h"

#include <array>
#include <atomic>
#include <complex>
#include <deque>
#include <vector>

namespace mateo::analysis
{

// single producer (audio thread) / single consumer (GUI thread) ring of stereo float samples
class StereoRing
{
public:
    void prepare (int capacityPow2);
    // audio thread: never blocks, drops what does not fit
    void push (const double* l, const double* r, int n) noexcept;
    // GUI thread: up to max frames, returns how many
    int pop (float* l, float* r, int max) noexcept;
    int available() const noexcept;
    int dropped() const noexcept { return lost.load(); }

private:
    std::vector<float> a, b;
    int mask = 0;
    std::atomic<int> w { 0 }, rd { 0 }, lost { 0 };
};

// the same for up to 16 channels (etap M9: an Ambisonics scene for SPATIAL LAB)
class MultiRing
{
public:
    static constexpr int kMaxChannels = 16;
    void prepare (int channels, int capacityPow2);
    int channels() const noexcept { return chans; }
    // audio thread: never blocks, drops what does not fit
    void push (const double* const* ch, int numCh, int n) noexcept;
    // GUI thread: up to max frames into out[c] (channels() pointers), returns how many
    int pop (float* const* out, int max) noexcept;
    int available() const noexcept;
    int dropped() const noexcept { return lost.load(); }

private:
    std::vector<float> data;        // frames * channels, interleaved
    int mask = 0, chans = 0;
    std::atomic<int> w { 0 }, rd { 0 }, lost { 0 };
};

enum class Window { Hann = 0, BlackmanHarris = 1, FlatTop = 2 };

class SpectrumAnalyzer
{
public:
    void prepare (double fs, int fftSize, Window w = Window::BlackmanHarris);
    void setAveraging (double seconds) noexcept { avgSeconds = seconds; }
    void reset();
    void push (const float* x, int n);                 // one channel (or the mid of two)
    void push (const double* x, int n);

    int fftSize() const noexcept { return size; }
    double binHz (int k) const noexcept { return fs * k / size; }
    int frames() const noexcept { return frameCount; }
    // per bin, a sine reads its peak level (dBFS)
    std::vector<double> sineDb (bool peakHold = false) const;
    // band level (AES17 dBFS) of fractional-octave bands at the centres: power sum of the bins
    std::vector<double> bandDb (const std::vector<double>& centres, double fraction, bool peakHold = false) const;
    // last single frame (no averaging), sine calibrated, on a log grid (for the spectrogram)
    std::vector<double> lastFrameBandDb (const std::vector<double>& centres, double fraction) const;
    double windowEnbwBins() const noexcept { return enbw; }

private:
    void frame();
    double fs = 48000.0, avgSeconds = 1.0, coherentGain = 1.0, enbw = 1.5, sumW2 = 1.0;
    int size = 0, hop = 0, fill = 0, frameCount = 0;
    long long received = 0;
    std::vector<double> win, buf, work, avg, peak, last;
    std::vector<std::complex<double>> spec, scratch;
    dsp::RealFft fft;
};

// fractional-octave centres between f1 and f2 (base 1 kHz)
std::vector<double> octaveCentres (double f1, double f2, double fraction);

class StereoAnalyzer
{
public:
    void prepare (double fs, double integrationS = 0.3);
    void reset();
    void push (const float* l, const float* r, int n);
    void push (const double* l, const double* r, int n);

    double correlation() const noexcept { return corrOf (0); }
    double bandCorrelation (int band) const noexcept { return corrOf (band + 1); }   // 0 low, 1 mid, 2 high
    double balanceDb() const noexcept;      // L over R
    double widthDb() const noexcept;        // side over mid
    double monoDb() const noexcept;         // mono sum against the average channel (0 coherent, -3 uncorrelated)
    // last goniometer points (mid, side), most recent last
    const std::deque<std::array<float, 2>>& scope() const noexcept { return points; }

private:
    void sample (double l, double r);
    double corrOf (int i) const noexcept;
    double fs = 48000.0, a = 0.0;
    std::array<double, 4> ll {}, rr {}, lr {};          // whole, low, mid, high
    double mm = 0.0, ss = 0.0;
    // Linkwitz-Riley splits at 250 Hz and 4 kHz
    std::array<dsp::Biquad, 2> lowL, lowR, highL, highR;
    std::array<dsp::Biquad, 4> midL, midR;
    std::deque<std::array<float, 2>> points;
    int decim = 0;
};

class DynamicsAnalyzer
{
public:
    void prepare (double fs);
    void reset();
    void push (const float* l, const float* r, int n);

    double samplePeakDb() const noexcept { return peakDb; }
    double rmsDb() const noexcept;                      // AES17 (a full-scale sine is 0 dBFS), since reset
    double crestDb() const noexcept { return peakDb - rmsDb(); }
    double truePeakDb() const noexcept { return meter.truePeakDb(); }
    double integratedLufs() const noexcept { return meter.integrated(); }
    double shortTermLufs() const noexcept { return meter.shortTerm(); }
    double plrDb() const noexcept;                      // true peak - integrated loudness
    double psrDb() const noexcept;                      // true peak of the last 3 s - short-term loudness (same 3 s)
    double lraLu() const noexcept { return meter.loudnessRange(); }
    const std::vector<double>& history() const noexcept { return hist; }   // short-term LUFS every 100 ms (last 10 min)

private:
    LoudnessMeter meter;
    double fs = 48000.0, peakDb = -200.0, sumSq = 0.0;
    long long count = 0;
    int sinceHist = 0;
    std::vector<double> hist;
    std::array<double, 30> tp3 {};                      // true peak of each 100 ms of the last 3 s
    int tpPos = 0;
    std::vector<double> bl, br;
};

class Spectrogram
{
public:
    void prepare (int rows, int columns, double f1 = 20.0, double f2 = 20000.0);
    void add (const SpectrumAnalyzer& a);               // a column from the analyzer's last frame
    int rows() const noexcept { return nr; }
    int columns() const noexcept { return nc; }
    float at (int column, int row) const noexcept;      // dBFS; column 0 = oldest
    const std::vector<double>& rowHz() const noexcept { return hz; }

private:
    int nr = 0, nc = 0, head = 0;
    std::vector<float> data;
    std::vector<double> hz;
    double fraction = 24.0;
};

} // namespace mateo::analysis
