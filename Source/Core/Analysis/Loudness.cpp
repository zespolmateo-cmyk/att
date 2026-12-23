// Mateo Infinity Pro - BS.1770-4 loudness, EBU R128 gating, EBU Tech 3342 loudness range, true peak
#include <cstdint>   // GCC 15: no longer included indirectly
#include "Loudness.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace mateo::analysis
{

//==============================================================================
void kWeighting (double fs, dsp::BiquadCoeffs& shelf, dsp::BiquadCoeffs& highPass)
{
    // analog prototypes of the BS.1770 filters, re-derived for the actual sample rate
    // (at 48 kHz they reproduce the coefficients printed in the recommendation)
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (constants::pi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
        shelf.b1 = 2.0 * (K * K - Vh) / a0;
        shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf.a1 = 2.0 * (K * K - 1.0) / a0;
        shelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (constants::pi * f0 / fs);
        const double d = 1.0 + K / Q + K * K;
        highPass.b0 = 1.0; highPass.b1 = -2.0; highPass.b2 = 1.0;
        highPass.a1 = 2.0 * (K * K - 1.0) / d;
        highPass.a2 = (1.0 - K / Q + K * K) / d;
    }
}

//==============================================================================
namespace
{
    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < 1e-14 * sum) break;
        }
        return sum;
    }
}

void TruePeakDetector::prepare (double fs)
{
    factor = fs <= 50000.0 ? 4 : (fs <= 100000.0 ? 2 : 1);
    const int n = factor * kTapsPerPhase;
    std::vector<double> h (static_cast<size_t> (n), 0.0);
    if (factor == 1)
    {
        h[0] = 1.0;
    }
    else
    {
        const double fc = 0.5 / factor;           // cycles per oversampled sample
        const double beta = 8.0, centre = 0.5 * (n - 1);
        double sum = 0.0;
        for (int k = 0; k < n; ++k)
        {
            const double t = k - centre;
            const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (constants::twoPi * fc * t) / (constants::twoPi * fc * t);
            const double r = t / (0.5 * n);
            const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
            h[static_cast<size_t> (k)] = sinc * w;
            sum += h[static_cast<size_t> (k)];
        }
        for (auto& v : h) v *= factor / sum;
    }
    taps.assign (static_cast<size_t> (n), 0.0);
    for (int p = 0; p < factor; ++p)
        for (int m = 0; m < kTapsPerPhase; ++m)
        {
            const int k = p + m * factor;
            taps[static_cast<size_t> (p * kTapsPerPhase + m)] = k < n ? h[static_cast<size_t> (k)] : 0.0;
        }
    reset();
}

void TruePeakDetector::reset() noexcept
{
    hist.fill (0.0);
    pos = 0;
}

double TruePeakDetector::process (double x) noexcept
{
    if (factor == 1) return std::abs (x);
    pos = (pos + 1) % kTapsPerPhase;
    hist[static_cast<size_t> (pos)] = x;
    double peak = 0.0;
    for (int p = 0; p < factor; ++p)
    {
        const double* t = taps.data() + p * kTapsPerPhase;
        double y = 0.0;
        int idx = pos;
        for (int m = 0; m < kTapsPerPhase; ++m)
        {
            y += t[m] * hist[static_cast<size_t> (idx)];
            idx = idx == 0 ? kTapsPerPhase - 1 : idx - 1;
        }
        peak = std::max (peak, std::abs (y));
    }
    return peak;
}

//==============================================================================
LoudnessHistogram::LoudnessHistogram()
    : counts (static_cast<size_t> (kBins), 0u), energies (static_cast<size_t> (kBins), 0.0)
{
}

void LoudnessHistogram::reset() noexcept
{
    std::fill (counts.begin(), counts.end(), 0u);
    std::fill (energies.begin(), energies.end(), 0.0);
    total = 0;
    totalEnergy = 0.0;
}

void LoudnessHistogram::add (double lufs, double energy) noexcept
{
    const int b = std::clamp (static_cast<int> (std::floor ((lufs - kLo) / kStep)), 0, kBins - 1);
    ++counts[static_cast<size_t> (b)];
    energies[static_cast<size_t> (b)] += energy;
    ++total;
    totalEnergy += energy;
}

double LoudnessHistogram::relativeThreshold (double relativeGateLu) const noexcept
{
    if (total == 0) return kSilenceLufs;
    return energyToLufs (totalEnergy / static_cast<double> (total)) - relativeGateLu;
}

double LoudnessHistogram::gatedMean (double relativeGateLu) const noexcept
{
    if (total == 0) return kSilenceLufs;
    const double thr = relativeThreshold (relativeGateLu);
    const int start = std::clamp (static_cast<int> (std::ceil ((thr - kLo) / kStep)), 0, kBins - 1);
    double e = 0.0;
    std::uint64_t n = 0;
    for (int b = start; b < kBins; ++b)
    {
        n += counts[static_cast<size_t> (b)];
        e += energies[static_cast<size_t> (b)];
    }
    return n > 0 ? energyToLufs (e / static_cast<double> (n)) : kSilenceLufs;
}

double LoudnessHistogram::range (double relativeGateLu) const noexcept
{
    if (total == 0) return 0.0;
    const double thr = relativeThreshold (relativeGateLu);
    const int start = std::clamp (static_cast<int> (std::ceil ((thr - kLo) / kStep)), 0, kBins - 1);
    std::uint64_t n = 0;
    for (int b = start; b < kBins; ++b) n += counts[static_cast<size_t> (b)];
    if (n == 0) return 0.0;
    auto percentile = [&] (double q)
    {
        const double target = q * static_cast<double> (n);
        std::uint64_t acc = 0;
        for (int b = start; b < kBins; ++b)
        {
            acc += counts[static_cast<size_t> (b)];
            if (static_cast<double> (acc) >= target) return kLo + (b + 0.5) * kStep;
        }
        return kHi;
    };
    return std::max (0.0, percentile (0.95) - percentile (0.10));
}

//==============================================================================
void LoudnessMeter::prepare (double fs, int numChannels)
{
    sampleRate = fs;
    channels = std::clamp (numChannels, 1, kMaxChannels);
    subLen = std::max (1, static_cast<int> (std::lround (fs * 0.1)));
    dsp::BiquadCoeffs s, h;
    kWeighting (fs, s, h);
    for (int c = 0; c < kMaxChannels; ++c)
    {
        shelf[static_cast<size_t> (c)].set (s);
        hp[static_cast<size_t> (c)].set (h);
        tp[static_cast<size_t> (c)].prepare (fs);
        if (weight[static_cast<size_t> (c)] == 0.0 && c < channels) weight[static_cast<size_t> (c)] = 1.0;
    }
    for (int c = 0; c < kMaxChannels; ++c)
    {
        shelf[static_cast<size_t> (c)].reset();
        hp[static_cast<size_t> (c)].reset();
    }
    subSum.fill (0.0);
    ring.fill (0.0);
    subPos = subCount = ringPos = 0;
    mom = kSilenceLufs;
    st = kSilenceLufs;
    doReset();
}

void LoudnessMeter::setChannelWeight (int channel, double w) noexcept
{
    if (channel >= 0 && channel < kMaxChannels) weight[static_cast<size_t> (channel)] = std::max (0.0, w);
}

void LoudnessMeter::doReset() noexcept
{
    blocks.reset();
    shortTerms.reset();
    tpHold = 0.0;
    integ = kSilenceLufs;
    lra = 0.0;
    tpMax = kSilenceLufs;
    seconds = 0.0;
    for (auto& d : tp) d.reset();
}

void LoudnessMeter::process (const double* const* in, int numChannels, int numSamples) noexcept
{
    if (resetRequested.exchange (false)) doReset();
    const int nc = std::min (numChannels, channels);
    int i = 0;
    while (i < numSamples)
    {
        const int chunk = std::min (numSamples - i, subLen - subPos);
        for (int c = 0; c < nc; ++c)
        {
            const double* x = in[c] + i;
            auto& s1 = shelf[static_cast<size_t> (c)];
            auto& s2 = hp[static_cast<size_t> (c)];
            auto& det = tp[static_cast<size_t> (c)];
            double acc = 0.0, peak = tpBlock;
            for (int k = 0; k < chunk; ++k)
            {
                const double y = s2.process (s1.process (x[k]));
                acc += y * y;
                peak = std::max (peak, det.process (x[k]));
            }
            subSum[static_cast<size_t> (c)] += acc;
            tpBlock = peak;
        }
        subPos += chunk;
        i += chunk;
        if (subPos >= subLen) finishSubBlock();
    }
}

void LoudnessMeter::finishSubBlock() noexcept
{
    double z = 0.0;
    for (int c = 0; c < channels; ++c)
        z += weight[static_cast<size_t> (c)] * subSum[static_cast<size_t> (c)] / static_cast<double> (subLen);
    subSum.fill (0.0);
    subPos = 0;
    ring[static_cast<size_t> (ringPos)] = z;
    ringPos = (ringPos + 1) % 30;
    ++subCount;

    auto meanOfLast = [this] (int count)
    {
        double s = 0.0;
        for (int k = 1; k <= count; ++k) s += ring[static_cast<size_t> ((ringPos - k + 30) % 30)];
        return s / count;
    };

    const double zm = meanOfLast (std::min (subCount, 4));
    const double lm = energyToLufs (zm);
    mom = lm;
    if (subCount >= 4 && lm > -70.0)
    {
        blocks.add (lm, zm);
        seconds = seconds.load() + 0.1;
    }
    const double zs = meanOfLast (std::min (subCount, 30));
    const double ls = energyToLufs (zs);
    st = ls;
    if (subCount >= 30 && ls > -70.0) shortTerms.add (ls, zs);

    integ = blocks.gatedMean (10.0);
    lra = shortTerms.range (20.0);

    tpHold = std::max (tpHold, tpBlock);
    tpRecent = tpBlock > 0.0 ? 20.0 * std::log10 (tpBlock) : kSilenceLufs;
    tpMax = tpHold > 0.0 ? 20.0 * std::log10 (tpHold) : kSilenceLufs;
    tpBlock = 0.0;
}

double LoudnessMeter::integratedOf (const float* l, const float* r, int n, double fs)
{
    auto m = std::make_unique<LoudnessMeter>();
    const int nc = r != nullptr ? 2 : 1;
    m->prepare (fs, nc);
    constexpr int kChunk = 4096;
    std::vector<double> a (kChunk), b (kChunk);
    for (int off = 0; off < n; off += kChunk)
    {
        const int len = std::min (kChunk, n - off);
        for (int i = 0; i < len; ++i)
        {
            a[static_cast<size_t> (i)] = l[off + i];
            b[static_cast<size_t> (i)] = r != nullptr ? r[off + i] : 0.0;
        }
        const double* ch[2] = { a.data(), b.data() };
        m->process (ch, nc, len);
    }
    return m->integrated();
}

} // namespace mateo::analysis
