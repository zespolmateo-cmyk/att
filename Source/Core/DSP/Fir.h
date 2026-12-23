// Mateo Infinity Pro - FIR filters (etap M6).
//   * RealFft: real FFT of a power-of-two length (complex FFT of half the length + split), tables
//     precomputed, no allocation when it runs.
//   * linearPhaseFir: a symmetric FIR for a magnitude curve (frequency sampling on a fine grid,
//     Blackman-Harris window). Delay = taps / 2 samples, no phase change at any frequency.
//   * FirPartitions / PartitionedConvolver: uniformly partitioned overlap-save convolution. The FIR
//     spectra are made on the message thread; the convolver runs on the audio thread without locks or
//     allocation and adds a latency of one partition.
#pragma once

#include <complex>
#include <algorithm>
#include <functional>
#include <vector>

namespace mateo::dsp
{

class RealFft
{
public:
    RealFft() = default;
    explicit RealFft (int size) { prepare (size); }
    void prepare (int size);                // power of two >= 4 (allocates)
    int size() const noexcept { return n; }
    // in: n real samples; out: n/2 + 1 bins (out[0] and out[n/2] real)
    void forward (const double* in, std::complex<double>* out) const noexcept;
    // in: n/2 + 1 bins; out: n real samples, scaled by 1/n (forward then inverse gives the input)
    // work: n/2 complex values of scratch
    void inverse (const std::complex<double>* in, double* out, std::complex<double>* work) const noexcept;
    // forward needs scratch too when called from several places; this one uses the caller's
    void forward (const double* in, std::complex<double>* out, std::complex<double>* work) const noexcept;

private:
    void fftHalf (std::complex<double>* a, bool inv) const noexcept;
    int n = 0, h = 0;
    std::vector<int> rev;                               // bit reversal of the half-size FFT
    std::vector<std::complex<double>> tw;               // twiddles of the half-size FFT
    std::vector<std::complex<double>> split;            // exp(-j 2 pi k / n), k < n/2
    mutable std::vector<std::complex<double>> scratch;  // for the 2-argument forward (message thread)
};

// symmetric FIR with the magnitude magDb(hz) (dB), length taps (power of two), peak at taps / 2
std::vector<double> linearPhaseFir (const std::function<double (double)>& magDb, double fs, int taps);
// complex response of an FIR at hz (direct sum; for tests and accuracy read-outs)
std::complex<double> firResponse (const std::vector<double>& taps, double hz, double fs);
// largest |FIR magnitude - wanted magnitude| (dB) between fLo and fHi, 1/24 octave steps
double firMagnitudeError (const std::vector<double>& taps, const std::function<double (double)>& magDb, double fs, double fLo, double fHi);

// frequency-domain partitions of one FIR
struct FirPartitions
{
    int partSize = 0, parts = 0;
    std::vector<std::complex<double>> spectra;          // parts * (partSize + 1)
    void make (const std::vector<double>& taps, int partitionSize, const RealFft& fft2p);   // fft2p.size() == 2 * partitionSize
    bool empty() const noexcept { return parts == 0; }
};

class PartitionedConvolver
{
public:
    // message thread: room for filters of up to maxParts partitions
    void prepare (int partitionSize, int maxParts);
    void reset() noexcept;
    // audio thread, in place. fft2p must be the plan of 2 * partitionSize. Latency: partitionSize.
    void process (const FirPartitions& f, const RealFft& fft2p, double* x, int n) noexcept;
    int latency() const noexcept { return p; }

private:
    void runBlock (const FirPartitions& f, const RealFft& fft2p) noexcept;
    int p = 0, maxP = 0, fill = 0, head = 0;
    std::vector<double> inFrame, outBlock, timeBuf, inBlock;
    std::vector<std::complex<double>> fdl, acc, work;   // fdl: maxParts * (p + 1), ring
};

// many inputs to a few outputs (etap M9: Ambisonics to two ears): every input is transformed once,
// every output once; the filters of an input / output pair are frequency-domain partitions
struct MimoFilters
{
    int ins = 0, outs = 0, partSize = 0, parts = 0;
    std::vector<FirPartitions> f;                       // index in * outs + out
    // taps[in * outs + out]; fft2p.size() == 2 * partitionSize (message thread, allocates)
    void make (const std::vector<std::vector<double>>& taps, int numIns, int numOuts, int partitionSize, const RealFft& fft2p);
    const FirPartitions& at (int in, int out) const noexcept { return f[static_cast<size_t> (in * outs + out)]; }
    bool empty() const noexcept { return ins == 0 || outs == 0; }
};

class MimoConvolver
{
public:
    // message thread
    void prepare (int partitionSize, int maxIns, int maxOuts, int maxParts);
    void reset() noexcept;
    // audio thread: in[0..f.ins), out[0..f.outs) (out must not be one of the inputs). Latency: partitionSize.
    void process (const MimoFilters& f, const RealFft& fft2p, const double* const* in, double* const* out, int n) noexcept;
    int latency() const noexcept { return p; }

private:
    void runBlock (const MimoFilters& f, const RealFft& fft2p) noexcept;
    int p = 0, maxI = 0, maxO = 0, maxP = 0, fill = 0, head = 0;
    std::vector<double> inBlocks, inFrames, outBlocks, timeBuf;
    std::vector<std::complex<double>> fdl, acc, work;   // fdl: (input, slot) rings of p + 1 bins
};

} // namespace mateo::dsp
