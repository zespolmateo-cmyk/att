// Mateo Engineering Studio Pro - lock-free metering / diagnostics shared with the GUI
// The audio thread writes, the GUI thread reads. Nothing here blocks.
#pragma once

#include <atomic>
#include <array>
#include <cstring>

namespace mateo::engine
{

// single-producer ring of float samples; the reader takes the most recent N samples
template <int Size>
class ScopeRing
{
public:
    void push (float v) noexcept
    {
        const int w = writePos.load (std::memory_order_relaxed);
        buf[static_cast<size_t> (w)] = v;
        writePos.store ((w + 1) & (Size - 1), std::memory_order_release);
    }
    // copies the latest 'count' samples (oldest first). Tearing is harmless for display.
    void readLatest (float* dst, int count) const noexcept
    {
        int w = writePos.load (std::memory_order_acquire);
        int start = (w - count) & (Size - 1);
        for (int i = 0; i < count; ++i)
            dst[i] = buf[static_cast<size_t> ((start + i) & (Size - 1))];
    }
    static constexpr int capacity() { return Size; }

private:
    std::array<float, Size> buf {};
    std::atomic<int> writePos { 0 };
};

constexpr int kMaxStagesShown = 11;
constexpr int kRailsShown = 3;

struct Diagnostics
{
    // levels (linear)
    std::atomic<float> inPeak[2], inRms[2], outPeak[2], outRms[2];
    // stereo
    std::atomic<float> correlation { 1.0f }, dryCorrelation { 1.0f }, monoLossDb { 0.0f };
    // null analyser: wet (gain compensated) minus dry, relative to dry
    std::atomic<float> nullResidualDb { -200.0f };
    // environment
    std::atomic<float> railVolts { 0.0f }, railNominal { 0.0f }, railFactor { 1.0f }, ripplePP { 0.0f };
    std::atomic<float> supplyCurrent { 0.0f };
    std::atomic<int> busInstances { 0 };
    std::atomic<float> stageTempC[kMaxStagesShown];
    std::atomic<float> stageActivity[kMaxStagesShown];
    std::atomic<float> stageCpuUs[kMaxStagesShown];
    std::atomic<int> stageType[kMaxStagesShown];
    std::atomic<int> numStages { 0 };
    std::atomic<float> newtonIterations { 0.0f };
    std::atomic<float> cpuLoad { 0.0f };          // fraction of real time
    std::atomic<int> oversampling { 1 };
    std::atomic<int> latency { 0 };
    std::atomic<float> transformerFlux { 0.0f };  // Tesla (first transformer, left)
    std::atomic<float> gainCompDb { 0.0f };
    std::atomic<float> depthCornerHz[2];
    // Etap 2
    std::atomic<float> railV[kRailsShown], railNom[kRailsShown], railRipple[kRailsShown];
    std::atomic<int> railUsed[kRailsShown];
    std::atomic<float> mainsLoad { 1.0f };
    std::atomic<float> compGainReductionDb { 0.0f };
    std::atomic<float> humDbfs { -200.0f };
    // Etap 3: Analog Matrix port impedances per chain position [ohm]
    std::atomic<float> zOutOhms[kMaxStagesShown], zLoadOhms[kMaxStagesShown];
    std::atomic<int> netlistFailures { 0 };
    // Etap 4: transient analyser (seqlock: odd = being written)
    static constexpr int kTransPoints = 256;
    std::atomic<int> transSeq { 0 }, transCount { 0 };
    std::atomic<float> transIn[kTransPoints], transOut[kTransPoints];
    std::atomic<float> transPeakInDb { -200.0f }, transPeakOutDb { -200.0f }, transCrestInDb { 0.0f }, transCrestOutDb { 0.0f };
    std::atomic<float> transAttackInMs { 0.0f }, transAttackOutMs { 0.0f }, transAvgCrestChangeDb { 0.0f };

    Diagnostics()
    {
        for (int i = 0; i < 2; ++i)
        {
            inPeak[i] = 0.0f; inRms[i] = 0.0f; outPeak[i] = 0.0f; outRms[i] = 0.0f; depthCornerHz[i] = 0.0f;
        }
        for (int i = 0; i < kMaxStagesShown; ++i)
        {
            stageTempC[i] = 25.0f; stageActivity[i] = 0.0f; stageCpuUs[i] = 0.0f; stageType[i] = 0;
            zOutOhms[i] = 0.0f; zLoadOhms[i] = 0.0f;
        }
        for (int i = 0; i < kTransPoints; ++i) { transIn[i] = 0.0f; transOut[i] = 0.0f; }
        for (int i = 0; i < kRailsShown; ++i)
        {
            railV[i] = 0.0f; railNom[i] = 1.0f; railRipple[i] = 0.0f; railUsed[i] = 0;
        }
    }
};

} // namespace mateo::engine
