// Mateo Infinity Pro - an audio source with its own clock (etap M8): the sound of Windows captured with
// WASAPI arrives from another thread, in packets, at the rate of the Windows output (e.g. 44,1 kHz),
// and its clock drifts against the audio interface. AsyncSource takes it in on the capture thread and
// gives it out on the audio thread at the rate of the interface:
//
//   * a lock-free single-producer / single-consumer ring (interleaved stereo float),
//   * a windowed-sinc resampler (Kaiser, 32 zero crossings, anti-alias filter when the input rate is
//     higher) whose step follows the clock: a PI regulator keeps the buffered audio at the target
//     (the step changes by a few ppm, far below anything audible),
//   * time stamps on both sides (the capture's QPC time of the first frame of each packet, the time of
//     the audio callback): the fill is then measured as the audio captured until this moment minus
//     what was played, without the saw-tooth of the packets (which would otherwise beat with the
//     blocks of the interface and pull the clock back and forth),
//   * a running buffer that starts only when the target is reached, fades in and out, raises the
//     target after a dropout and jumps back after an overflow; a new input format resets the stream.
//
// Nothing on the audio thread allocates, locks or waits.
#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace mateo::monitor
{

class AsyncSource
{
public:
    static constexpr int kRingFrames = 1 << 18;            // 2,7 s at 96 kHz
    static constexpr int kZeroCrossings = 32;
    static constexpr double kMaxRatio = 4.0;               // input rate / output rate (e.g. 192 -> 48 kHz)
    static constexpr double kMaxCorrection = 0.002;        // +-2000 ppm

    AsyncSource();

    // message thread, while no audio runs: the rate and largest block of the audio interface
    void prepare (double outputRate, int maxBlock);

    // capture thread -----------------------------------------------------------------------------
    // the format of what follows (a new rate restarts the stream on the audio side)
    void setInputRate (double inputRate) noexcept;
    // stereo frames; what does not fit in the ring is dropped and counted. timeSec: monotonic time
    // (seconds, the clock of monotonicSeconds()) of the first frame, or < 0 when unknown
    void push (const float* l, const float* r, int n, double timeSec = -1.0) noexcept;
    void pushInterleaved (const float* lr, int n, double timeSec = -1.0) noexcept;
    void pushSilence (int n, double timeSec = -1.0) noexcept;

    // audio thread ---------------------------------------------------------------------------------
    // timeSec: monotonic time of this block (or < 0: the fill of the ring is used instead)
    void pull (double* l, double* r, int n, double timeSec = -1.0) noexcept;

    // the shared monotonic clock (steady_clock: on Windows the QPC, the clock of WASAPI time stamps)
    static double monotonicSeconds() noexcept;

    // any thread -----------------------------------------------------------------------------------
    void requestReset() noexcept { resetRequest.fetch_add (1); }
    void setMinimumLatency (double seconds) noexcept { minLatency.store (seconds); }

    struct Stats
    {
        double inputRate = 0.0, outputRate = 0.0;
        double bufferMs = 0.0, targetMs = 0.0;    // buffered audio (smoothed) and the target
        double ppm = 0.0;                          // clock correction: + the source runs faster
        double peakL = 0.0, peakR = 0.0;           // output peaks since the last read (linear)
        long long framesIn = 0, framesOut = 0;
        int underruns = 0, overruns = 0, resets = 0, dropped = 0;
        bool running = false;                      // giving out sound (not waiting to fill the buffer)
    };
    Stats stats() noexcept;                         // resets the peaks

private:
    // kernel of the prototype low-pass (cutoff 0,47 of the input rate), table with linear interpolation
    double kernel (double u) const noexcept;
    void resetStream() noexcept;                    // audio thread
    void startBuffer() noexcept;                    // audio thread: empty history, wait for the target
    bool fillHistory (int upToIndex) noexcept;      // audio thread: ring -> history; false when short
    void setAnchor (std::uint64_t frame, double timeSec) noexcept;   // capture thread
    bool readAnchor (std::uint64_t& frame, double& timeSec) const noexcept;

    std::vector<float> ring;                        // interleaved L R
    alignas (64) std::atomic<std::uint64_t> writeIdx { 0 };
    alignas (64) std::atomic<std::uint64_t> readIdx { 0 };
    std::atomic<double> inRate { 0.0 };
    std::atomic<int> generation { 0 }, resetRequest { 0 };
    std::atomic<int> droppedFrames { 0 };
    std::atomic<long long> framesInCount { 0 };
    std::atomic<double> minLatency { 0.0 };
    // time stamp of the capture: frame index and its time (sequence lock)
    std::atomic<std::uint32_t> anchorSeq { 0 };
    std::atomic<std::uint64_t> anchorFrame { 0 };
    std::atomic<double> anchorTime { -1.0 };
    std::uint32_t anchorSeqAtReset = 0;

    // audio thread state
    double outRate = 48000.0;
    int maxBlock = 512;
    int seenGeneration = -1, seenReset = 0;
    double rate = 0.0, ratio0 = 1.0, scale = 1.0;
    int halfLen = kZeroCrossings;
    std::vector<float> histL, histR;
    int histLen = 0;
    double pos = 0.0;
    bool running = false;
    double gain = 0.0, gainStep = 0.0;
    double targetSec = 0.02, smoothed = 0.0, integral = 0.0, correction = 0.0;
    std::vector<double> table;

    // read-outs (written by the audio thread)
    std::atomic<double> statBuffer { 0.0 }, statTarget { 0.0 }, statPpm { 0.0 }, statRate { 0.0 };
    std::atomic<float> statPeakL { 0.0f }, statPeakR { 0.0f };
    std::atomic<long long> framesOutCount { 0 };
    std::atomic<int> underrunCount { 0 }, overrunCount { 0 }, resetCount { 0 };
    std::atomic<bool> statRunning { false };
};

} // namespace mateo::monitor
