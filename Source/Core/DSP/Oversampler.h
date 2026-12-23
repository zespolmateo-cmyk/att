// Mateo Engineering Studio Pro - linear-phase oversampling x1..x32 (64-bit)
// Cascade of Kaiser-windowed half-band FIR stages. First stage ~110 dB image/alias
// rejection with a 20 kHz passband; later stages are short because their transition
// band is wide. The total latency is padded to a whole number of base-rate samples,
// so the dry path can be delayed exactly and bypass/null tests are sample-accurate.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../Common/MathUtil.h"
#include <vector>
#include <memory>

namespace mateo::dsp
{

inline double besselI0 (double x) noexcept
{
    double sum = 1.0, term = 1.0;
    const double q = x * x * 0.25;
    for (int k = 1; k < 60; ++k)
    {
        term *= q / (static_cast<double> (k) * k);
        sum += term;
        if (term < sum * 1e-17) break;
    }
    return sum;
}

// half-band lowpass (cutoff fs/4), length N = 4k + 3
inline std::vector<double> designHalfband (int numTaps, double attenuationDb)
{
    std::vector<double> h (static_cast<size_t> (numTaps));
    const double beta = attenuationDb > 50.0 ? 0.1102 * (attenuationDb - 8.7)
                                             : 0.5842 * std::pow (attenuationDb - 21.0, 0.4) + 0.07886 * (attenuationDb - 21.0);
    const double c = 0.5 * (numTaps - 1);
    const double i0b = besselI0 (beta);
    double sum = 0.0;
    for (int n = 0; n < numTaps; ++n)
    {
        const double m = n - c;
        double sinc;
        if (std::abs (m) < 1e-12) sinc = 0.5;
        else if (static_cast<long long> (std::llround (m)) % 2 == 0) sinc = 0.0;
        else sinc = std::sin (0.5 * constants::pi * m) / (constants::pi * m);
        const double r = m / c;
        const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
        h[static_cast<size_t> (n)] = sinc * w;
        sum += h[static_cast<size_t> (n)];
    }
    for (auto& v : h) v /= sum; // unity DC gain
    return h;
}

class HalfbandStage
{
public:
    void prepare (int numTaps, double attenuationDb)
    {
        taps = numTaps;
        k = (numTaps - 3) / 4;
        const auto h = designHalfband (numTaps, attenuationDb);
        even.clear();
        for (int j = 0; j * 2 < numTaps; ++j)
            even.push_back (h[static_cast<size_t> (2 * j)]);
        center = h[static_cast<size_t> ((numTaps - 1) / 2)];
        histLen = static_cast<int> (even.size()) + 2;
        upHist.assign (static_cast<size_t> (2 * histLen), 0.0);
        dnEven.assign (static_cast<size_t> (2 * histLen), 0.0);
        dnOdd.assign (static_cast<size_t> (2 * histLen), 0.0);
        upPos = dnPos = 0;
    }

    void reset()
    {
        std::fill (upHist.begin(), upHist.end(), 0.0);
        std::fill (dnEven.begin(), dnEven.end(), 0.0);
        std::fill (dnOdd.begin(), dnOdd.end(), 0.0);
        upPos = dnPos = 0;
    }

    int centerDelay() const noexcept { return (taps - 1) / 2; } // at the high rate

    // one input sample -> two output samples
    void upsample (double x, double& y0, double& y1) noexcept
    {
        // mirrored circular buffer: write at pos and pos+len
        upPos = (upPos == 0 ? histLen : upPos) - 1;
        upHist[static_cast<size_t> (upPos)] = x;
        upHist[static_cast<size_t> (upPos + histLen)] = x;
        const double* p = &upHist[static_cast<size_t> (upPos)];
        double acc = 0.0;
        const int ne = static_cast<int> (even.size());
        for (int j = 0; j < ne; ++j)
            acc += even[static_cast<size_t> (j)] * p[j];
        y0 = 2.0 * acc;
        y1 = 2.0 * center * p[k];
    }

    // two input samples -> one output sample
    double downsample (double x0, double x1) noexcept
    {
        dnPos = (dnPos == 0 ? histLen : dnPos) - 1;
        dnEven[static_cast<size_t> (dnPos)] = x0;
        dnEven[static_cast<size_t> (dnPos + histLen)] = x0;
        // odd history is one sample "older" relative to the current even sample
        const double oddDelayed = dnOdd[static_cast<size_t> (dnPos + 1 + k)];
        dnOdd[static_cast<size_t> (dnPos)] = x1;
        dnOdd[static_cast<size_t> (dnPos + histLen)] = x1;
        const double* p = &dnEven[static_cast<size_t> (dnPos)];
        double acc = 0.0;
        const int ne = static_cast<int> (even.size());
        for (int j = 0; j < ne; ++j)
            acc += even[static_cast<size_t> (j)] * p[j];
        return acc + center * oddDelayed;
    }

private:
    std::vector<double> even;
    double center = 0.5;
    int taps = 3, k = 0, histLen = 4;
    std::vector<double> upHist, dnEven, dnOdd;
    int upPos = 0, dnPos = 0;
};

class Oversampler
{
public:
    // factor must be 1, 2, 4, 8, 16 or 32
    void prepare (int factor, int maxBlock)
    {
        numStages = 0;
        while ((1 << numStages) < factor && numStages < 5) ++numStages;
        stages.assign (static_cast<size_t> (numStages), HalfbandStage());
        for (int s = 0; s < numStages; ++s)
        {
            // first stage: steep (20 kHz passband at 44.1 kHz), later stages: wide transition
            const int n = s == 0 ? 151 : (s == 1 ? 35 : 23);
            stages[static_cast<size_t> (s)].prepare (n, s == 0 ? 110.0 : 100.0);
        }

        // latency in base samples: sum c_s / 2^s, padded to an integer at the top rate
        long long scaled = 0;
        const int top = 1 << numStages;
        for (int s = 0; s < numStages; ++s)
            scaled += static_cast<long long> (stages[static_cast<size_t> (s)].centerDelay()) * (top >> s);
        pad = numStages > 0 ? static_cast<int> ((top - (scaled % top)) % top) : 0;
        latencySamples = numStages > 0 ? static_cast<int> ((scaled + pad) / top) : 0;

        padLine.assign (static_cast<size_t> (pad + 1), 0.0);
        padPos = 0;
        work.assign (static_cast<size_t> (std::max (1, maxBlock) * top * 2), 0.0);
        work2.assign (work.size(), 0.0);
    }

    void reset()
    {
        for (auto& s : stages) s.reset();
        std::fill (padLine.begin(), padLine.end(), 0.0);
        padPos = 0;
    }

    int factor() const noexcept { return 1 << numStages; }
    int latency() const noexcept { return latencySamples; }

    // in: n samples, out: n*factor samples
    void up (const double* in, int n, double* out) noexcept
    {
        if (numStages == 0)
        {
            for (int i = 0; i < n; ++i) out[i] = in[i];
            return;
        }
        const double* src = in;
        int len = n;
        for (int s = 0; s < numStages; ++s)
        {
            double* dst = (s == numStages - 1) ? out : (s % 2 == 0 ? work.data() : work2.data());
            auto& st = stages[static_cast<size_t> (s)];
            for (int i = 0; i < len; ++i)
                st.upsample (src[i], dst[2 * i], dst[2 * i + 1]);
            src = dst;
            len *= 2;
        }
        if (pad > 0)
        {
            const int L = pad + 1;
            for (int i = 0; i < len; ++i)
            {
                padLine[static_cast<size_t> (padPos)] = out[i];
                int r = padPos - pad;
                if (r < 0) r += L;
                out[i] = padLine[static_cast<size_t> (r)];
                padPos = (padPos + 1) % L;
            }
        }
    }

    // in: n*factor samples (modified in place as scratch), out: n samples
    void down (double* in, int n, double* out) noexcept
    {
        if (numStages == 0)
        {
            for (int i = 0; i < n; ++i) out[i] = in[i];
            return;
        }
        int len = n << numStages;
        double* src = in;
        for (int s = numStages - 1; s >= 0; --s)
        {
            double* dst = (s == 0) ? out : (s % 2 == 0 ? work.data() : work2.data());
            auto& st = stages[static_cast<size_t> (s)];
            const int outLen = len / 2;
            for (int i = 0; i < outLen; ++i)
                dst[i] = st.downsample (src[2 * i], src[2 * i + 1]);
            src = dst;
            len = outLen;
        }
    }

private:
    std::vector<HalfbandStage> stages;
    int numStages = 0;
    int latencySamples = 0;
    int pad = 0;
    std::vector<double> padLine;
    int padPos = 0;
    std::vector<double> work, work2;
};

} // namespace mateo::dsp
