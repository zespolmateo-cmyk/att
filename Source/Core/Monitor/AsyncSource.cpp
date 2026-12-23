// Mateo Infinity Pro - audio source with its own clock (etap M8)
#include <cstdint>   // GCC 15: no longer included indirectly
#include "AsyncSource.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace mateo::monitor
{

namespace
{
    constexpr int kTableRes = 512;              // table points per input sample
    constexpr double kCutoff = 0.47;            // of the input rate (scale 1)
    constexpr double kBeta = 10.0;              // Kaiser window: stop band about -100 dB
    constexpr double kTau = 0.5;                // smoothing of the buffer measurement [s]
    constexpr double kKp = 0.4, kKi = 0.04;     // regulator: natural frequency 0,2 rad/s, critically damped
    constexpr double kFadeSec = 0.005;
    constexpr double kMaxTargetSec = 0.25;

    double bessel0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 60; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < 1e-16 * sum) break;
        }
        return sum;
    }
}

AsyncSource::AsyncSource()
{
    ring.assign (static_cast<size_t> (kRingFrames) * 2, 0.0f);
    table.resize (static_cast<size_t> (kZeroCrossings * kTableRes + 2));
    const double i0b = bessel0 (kBeta);
    constexpr double pi = 3.14159265358979323846;
    for (size_t i = 0; i < table.size(); ++i)
    {
        const double u = static_cast<double> (i) / kTableRes;
        const double x = 2.0 * kCutoff * u;
        const double sinc = u < 1e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
        const double q = u / kZeroCrossings;
        const double w = q >= 1.0 ? 0.0 : bessel0 (kBeta * std::sqrt (1.0 - q * q)) / i0b;
        table[i] = 2.0 * kCutoff * sinc * w;
    }
    prepare (48000.0, 512);
}

void AsyncSource::prepare (double outputRate, int block)
{
    outRate = std::max (8000.0, outputRate);
    maxBlock = std::max (16, block);
    const int halfMax = static_cast<int> (std::ceil (kZeroCrossings * kMaxRatio));
    const auto cap = static_cast<size_t> (static_cast<double> (maxBlock) * kMaxRatio * 1.01 + 4 * halfMax + 4096);
    histL.assign (cap, 0.0f);
    histR.assign (cap, 0.0f);
    seenGeneration = -1;           // the next pull starts the stream again
}

double AsyncSource::kernel (double u) const noexcept
{
    u = std::abs (u) * kTableRes;
    const auto i = static_cast<size_t> (u);
    if (i + 1 >= table.size()) return 0.0;
    const double f = u - static_cast<double> (i);
    return table[i] + (table[i + 1] - table[i]) * f;
}

//==============================================================================
void AsyncSource::setInputRate (double inputRate) noexcept
{
    if (std::abs (inputRate - inRate.load()) < 1e-6) return;
    inRate.store (inputRate);
    generation.fetch_add (1, std::memory_order_release);
}

double AsyncSource::monotonicSeconds() noexcept
{
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

void AsyncSource::setAnchor (std::uint64_t frame, double timeSec) noexcept
{
    anchorSeq.fetch_add (1, std::memory_order_acq_rel);          // odd: being written
    anchorFrame.store (frame, std::memory_order_relaxed);
    anchorTime.store (timeSec, std::memory_order_relaxed);
    anchorSeq.fetch_add (1, std::memory_order_acq_rel);          // even: complete
}

bool AsyncSource::readAnchor (std::uint64_t& frame, double& timeSec) const noexcept
{
    for (int tries = 0; tries < 4; ++tries)
    {
        const auto a = anchorSeq.load (std::memory_order_acquire);
        if ((a & 1u) != 0) continue;
        frame = anchorFrame.load (std::memory_order_relaxed);
        timeSec = anchorTime.load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        if (anchorSeq.load (std::memory_order_relaxed) == a) return a != anchorSeqAtReset && timeSec >= 0.0;
    }
    return false;
}

void AsyncSource::push (const float* l, const float* r, int n, double timeSec) noexcept
{
    if (n <= 0) return;
    const auto w = writeIdx.load (std::memory_order_relaxed);
    if (timeSec >= 0.0) setAnchor (w, timeSec);
    const auto rd = readIdx.load (std::memory_order_acquire);
    const auto space = static_cast<std::uint64_t> (kRingFrames) - (w - rd);
    const int take = static_cast<int> (std::min<std::uint64_t> (space, static_cast<std::uint64_t> (n)));
    constexpr auto mask = static_cast<std::uint64_t> (kRingFrames - 1);
    for (int i = 0; i < take; ++i)
    {
        const auto k = static_cast<size_t> ((w + static_cast<std::uint64_t> (i)) & mask) * 2;
        ring[k] = l != nullptr ? l[i] : 0.0f;
        ring[k + 1] = r != nullptr ? r[i] : (l != nullptr ? l[i] : 0.0f);
    }
    writeIdx.store (w + static_cast<std::uint64_t> (take), std::memory_order_release);
    framesInCount.fetch_add (n, std::memory_order_relaxed);
    if (take < n) droppedFrames.fetch_add (n - take, std::memory_order_relaxed);
}

void AsyncSource::pushInterleaved (const float* lr, int n, double timeSec) noexcept
{
    if (n <= 0) return;
    const auto w = writeIdx.load (std::memory_order_relaxed);
    if (timeSec >= 0.0) setAnchor (w, timeSec);
    const auto rd = readIdx.load (std::memory_order_acquire);
    const auto space = static_cast<std::uint64_t> (kRingFrames) - (w - rd);
    const int take = static_cast<int> (std::min<std::uint64_t> (space, static_cast<std::uint64_t> (n)));
    constexpr auto mask = static_cast<std::uint64_t> (kRingFrames - 1);
    for (int i = 0; i < take; ++i)
    {
        const auto k = static_cast<size_t> ((w + static_cast<std::uint64_t> (i)) & mask) * 2;
        ring[k] = lr[2 * i];
        ring[k + 1] = lr[2 * i + 1];
    }
    writeIdx.store (w + static_cast<std::uint64_t> (take), std::memory_order_release);
    framesInCount.fetch_add (n, std::memory_order_relaxed);
    if (take < n) droppedFrames.fetch_add (n - take, std::memory_order_relaxed);
}

void AsyncSource::pushSilence (int n, double timeSec) noexcept
{
    float z[256] = {};
    const double r = inRate.load();
    int done = 0;
    while (n > 0)
    {
        const int k = std::min (n, 256);
        push (z, z, k, timeSec >= 0.0 && r > 0.0 ? timeSec + done / r : -1.0);
        n -= k;
        done += k;
    }
}

//==============================================================================
void AsyncSource::startBuffer() noexcept
{
    // halfLen zeros of history, the first real sample at the centre of the first output
    std::fill (histL.begin(), histL.begin() + halfLen, 0.0f);
    std::fill (histR.begin(), histR.begin() + halfLen, 0.0f);
    histLen = halfLen;
    pos = static_cast<double> (halfLen);
    running = false;
    gain = 0.0;
    smoothed = 0.0;
}

void AsyncSource::resetStream() noexcept
{
    rate = inRate.load();
    if (rate > 0.0)
    {
        ratio0 = std::clamp (rate / outRate, 1.0 / kMaxRatio, kMaxRatio);
        scale = std::min (1.0, 1.0 / ratio0);
        halfLen = static_cast<int> (std::ceil (kZeroCrossings / scale));
    }
    // what waited in the ring belongs to the old stream
    readIdx.store (writeIdx.load (std::memory_order_acquire), std::memory_order_release);
    targetSec = 0.020 + 2.0 * maxBlock / outRate;
    anchorSeqAtReset = anchorSeq.load (std::memory_order_acquire);   // only time stamps of the new stream
    integral = 0.0;
    correction = 0.0;
    startBuffer();
    resetCount.fetch_add (1, std::memory_order_relaxed);
}

bool AsyncSource::fillHistory (int upTo) noexcept
{
    if (histLen >= upTo) return true;
    const auto w = writeIdx.load (std::memory_order_acquire);
    const auto rd = readIdx.load (std::memory_order_relaxed);
    const auto avail = static_cast<int> (std::min<std::uint64_t> (w - rd, static_cast<std::uint64_t> (kRingFrames)));
    const int room = static_cast<int> (histL.size()) - histLen;
    const int take = std::min ({ upTo - histLen, avail, room });
    constexpr auto mask = static_cast<std::uint64_t> (kRingFrames - 1);
    for (int i = 0; i < take; ++i)
    {
        const auto k = static_cast<size_t> ((rd + static_cast<std::uint64_t> (i)) & mask) * 2;
        histL[static_cast<size_t> (histLen + i)] = ring[k];
        histR[static_cast<size_t> (histLen + i)] = ring[k + 1];
    }
    histLen += std::max (0, take);
    readIdx.store (rd + static_cast<std::uint64_t> (std::max (0, take)), std::memory_order_release);
    return histLen >= upTo;
}

void AsyncSource::pull (double* l, double* r, int n, double timeSec) noexcept
{
    if (n <= 0) return;
    const int g = generation.load (std::memory_order_acquire), rq = resetRequest.load();
    if (g != seenGeneration || rq != seenReset)
    {
        const bool first = seenGeneration < 0;
        seenGeneration = g;
        seenReset = rq;
        resetStream();
        if (first) resetCount.fetch_sub (1, std::memory_order_relaxed);   // the first start is not a reset
    }
    auto silence = [&] (int from)
    {
        for (int j = from; j < n; ++j) { l[j] = 0.0; r[j] = 0.0; }
    };
    if (rate <= 0.0) { silence (0); statRunning.store (false); return; }

    // the history keeps only what the filter still needs behind the position
    {
        const int shift = static_cast<int> (std::floor (pos)) - halfLen;
        if (shift > 0)
        {
            const int keep = histLen - shift;
            std::memmove (histL.data(), histL.data() + shift, sizeof (float) * static_cast<size_t> (std::max (0, keep)));
            std::memmove (histR.data(), histR.data() + shift, sizeof (float) * static_cast<size_t> (std::max (0, keep)));
            histLen = std::max (0, keep);
            pos -= shift;
        }
    }
    const auto w = writeIdx.load (std::memory_order_acquire);
    const auto rd = readIdx.load (std::memory_order_relaxed);
    const double avail = static_cast<double> (w - rd);
    const double buffered = avail + static_cast<double> (histLen) - pos;     // input samples ahead
    const double target = std::max (targetSec, minLatency.load()) * rate;
    // the fill for the regulator: captured until now (time stamps) minus played; else the ring
    double fill = buffered;
    {
        std::uint64_t af = 0;
        double at = -1.0;
        if (timeSec >= 0.0 && readAnchor (af, at))
        {
            const double produced = static_cast<double> (af) + (timeSec - at) * rate;
            const double consumed = static_cast<double> (rd) - static_cast<double> (histLen) + pos;
            fill = produced - consumed;
        }
    }

    if (! running)
    {
        statBuffer.store (1000.0 * buffered / rate);
        statTarget.store (1000.0 * target / rate);
        statRunning.store (false);
        // start when the target is reached (by the time stamps: captured until now) and the first
        // block can really be played
        if (fill < target || buffered < halfLen + n * ratio0 + 1.0) { silence (0); return; }
        // start exactly at the target: what waited longer than that is dropped now, before anything
        // is heard (otherwise the regulator would bend the clock for seconds to take it back)
        const double excess = std::min (fill - target, buffered - halfLen - n * ratio0 - 1.0);
        if (excess >= 1.0)
        {
            const auto drop = static_cast<std::uint64_t> (std::min (excess, avail));
            readIdx.store (rd + drop, std::memory_order_release);
            fill -= static_cast<double> (drop);
        }
        running = true;
        gain = 0.0;
        gainStep = 1.0 / (kFadeSec * outRate);
        smoothed = fill;
    }

    // clock regulator, once per block
    const double dt = n / outRate;
    smoothed += (1.0 - std::exp (-dt / kTau)) * (fill - smoothed);
    const double e = (smoothed - target) / rate;          // seconds of audio too many (+) or too few (-)
    const double unclamped = kKp * e + kKi * (integral + e * dt);
    // no wind-up at the limit, and a fault (a stall of tens of ms) is left to the proportional part
    if (std::abs (unclamped) < kMaxCorrection && std::abs (e) < 0.02) integral += e * dt;
    correction = std::clamp (kKp * e + kKi * integral, -kMaxCorrection, kMaxCorrection);

    // far too much waiting (the audio device stalled): play this block out and jump to the target
    const bool overflow = smoothed > target + std::max (0.1 * rate, 2.0 * target);
    const double step = ratio0 * (1.0 + correction);
    const int need = static_cast<int> (std::floor (pos + (n - 1) * step)) + halfLen + 1;
    const bool enough = fillHistory (std::min (need, static_cast<int> (histL.size())));
    int m = n;
    if (! enough)
        m = std::clamp (static_cast<int> (std::floor ((histLen - halfLen - 1 - pos) / step)) + 1, 0, n);
    // running dry: when the next block could not be played, this block fades out now (a dropout
    // with a fade instead of a cut, one block early)
    bool lastBlock = false;
    if (enough)
    {
        const double left = static_cast<double> (histLen) + static_cast<double> (writeIdx.load (std::memory_order_acquire) - readIdx.load (std::memory_order_relaxed))
                            - (pos + n * step) - halfLen;
        lastBlock = left < n * step;
    }
    const int fadeLen = std::max (1, static_cast<int> (kFadeSec * outRate));
    const bool fadeOut = ! enough || overflow || lastBlock;
    const double fadeFrom = fadeOut ? std::max (0, m - fadeLen) : static_cast<double> (n);

    double pkL = 0.0, pkR = 0.0;
    for (int j = 0; j < m; ++j)
    {
        const int i0 = static_cast<int> (std::floor (pos));
        double accL = 0.0, accR = 0.0, sum = 0.0;
        const int k0 = i0 - halfLen + 1, k1 = i0 + halfLen;
        for (int k = k0; k <= k1; ++k)
        {
            const double wgt = kernel ((pos - k) * scale);
            accL += histL[static_cast<size_t> (k)] * wgt;
            accR += histR[static_cast<size_t> (k)] * wgt;
            sum += wgt;
        }
        const double norm = sum > 1e-9 ? 1.0 / sum : 0.0;
        if (j >= fadeFrom) gain = std::max (0.0, std::min (gain, static_cast<double> (m - 1 - j) / fadeLen));
        else gain = std::min (1.0, gain + gainStep);
        l[j] = accL * norm * gain;
        r[j] = accR * norm * gain;
        pkL = std::max (pkL, std::abs (l[j]));
        pkR = std::max (pkR, std::abs (r[j]));
        pos += step;
    }
    silence (m);
    framesOutCount.fetch_add (m, std::memory_order_relaxed);

    if (! enough || lastBlock)
    {
        // a dropout: the target grows by 10 ms, the buffer fills again and the sound fades in
        underrunCount.fetch_add (1, std::memory_order_relaxed);
        targetSec = std::min (kMaxTargetSec, targetSec + 0.010);
        startBuffer();
    }
    else if (overflow)
    {
        overrunCount.fetch_add (1, std::memory_order_relaxed);
        const auto w2 = writeIdx.load (std::memory_order_acquire);
        const auto keep = static_cast<std::uint64_t> (target);
        const auto rd2 = readIdx.load (std::memory_order_relaxed);
        if (w2 - rd2 > keep) readIdx.store (w2 - keep, std::memory_order_release);
        startBuffer();
    }

    if (pkL > statPeakL.load (std::memory_order_relaxed)) statPeakL.store (static_cast<float> (pkL), std::memory_order_relaxed);
    if (pkR > statPeakR.load (std::memory_order_relaxed)) statPeakR.store (static_cast<float> (pkR), std::memory_order_relaxed);
    statBuffer.store (1000.0 * smoothed / rate);
    statTarget.store (1000.0 * target / rate);
    statPpm.store (correction * 1e6);
    statRate.store (rate);
    statRunning.store (running);
}

AsyncSource::Stats AsyncSource::stats() noexcept
{
    Stats s;
    s.inputRate = statRate.load() > 0.0 ? statRate.load() : inRate.load();
    s.outputRate = outRate;
    s.bufferMs = statBuffer.load();
    s.targetMs = statTarget.load();
    s.ppm = statPpm.load();
    s.peakL = statPeakL.exchange (0.0f);
    s.peakR = statPeakR.exchange (0.0f);
    s.framesIn = framesInCount.load();
    s.framesOut = framesOutCount.load();
    s.underruns = underrunCount.load();
    s.overruns = overrunCount.load();
    s.resets = resetCount.load();
    s.dropped = droppedFrames.load();
    s.running = statRunning.load();
    return s;
}

} // namespace mateo::monitor
