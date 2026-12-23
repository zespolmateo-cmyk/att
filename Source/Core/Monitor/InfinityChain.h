// Mateo Infinity Pro - one signal chain for both machines:
//   input -> ANALOG MACHINE (L/R) -> mix / reference switch -> monitor engine -> output
// MIX: only the analog machine runs; everything meant for listening is locked, so the output is
//      bit for bit the one of version 2.0.
// MONITOR: the monitor engine runs; the analog machine is off unless "analog w odsłuchu" is on.
// Offline export (non-realtime) never contains anything that is meant only for listening.
#pragma once

#include "MonitorEngine.h"
#include "HeadphoneStage.h"
#include "RoomCorrection.h"
#include "../Analysis/Analyzers.h"
#include "../Analysis/Loudness.h"
#include "../Analysis/ReferenceMatch.h"
#include "../DSP/Filters.h"
#include "../Engine/AnalogEngine.h"
#include "../Engine/Meters.h"

#include <array>
#include <atomic>
#include <vector>

namespace mateo::monitor
{

enum class ListenMode { Mix = 0, Monitor = 1 };

struct ChainSettings
{
    ListenMode mode = ListenMode::Mix;
    bool analogInMonitor = false;
    int translation = 0;            // 0 = off
    bool listenReference = false;
    bool standalone = false;        // the Standalone app is always a listening context
    bool nonRealtime = false;       // offline export
    bool roomCorrection = false;    // etap M5: the correction profile is heard (listening contexts only)
    bool correctionCompare = false; // A/B: correction bypassed at matched loudness
    // etap M6
    bool mixingWork = false;        // MIKS: FIR correction with latency; NAGRANIE (false): no latency
    bool bassManagement = false;    // mains high-passed, their low end to the LFE channel (subwoofer)
    double crossoverHz = 80.0;
    bool lfePlus10 = false;         // LFE channel of the mix +10 dB (film convention)
    // etap M7: this instance feeds headphones (no speaker stage); virtual control room, headphone EQ
    bool headphones = false;
    bool virtualRoom = false;
    bool headphoneEq = false;
};

struct TransportInfo
{
    bool playing = true;
    bool valid = false;
    double seconds = 0.0;
};

class InfinityChain
{
public:
    static constexpr int kMaxChannels = 16;
    static constexpr int kMaxLatency = 32768;

    // names (etap M10): the speaker of every channel ("L", "P", "C", "LFE", "Lss", "Ltf" ...), empty when unknown
    void prepare (double fs, int maxBlock, int numChannels, const std::vector<ChannelRole>& roles,
                  const std::vector<std::string>& names = {});
    // ch: numCh channel pointers, n <= maxBlock. The analog engine processes the Left / Right channels.
    void process (engine::AnalogEngine& analog, const ChainSettings& s, double* const* ch, int numCh, int n, const TransportInfo& t) noexcept;

    static bool analogNominal (const ChainSettings& s) noexcept { return s.mode == ListenMode::Mix || s.analogInMonitor; }
    static bool listeningAllowed (const ChainSettings& s) noexcept { return ! s.nonRealtime && (s.mode == ListenMode::Monitor || s.standalone); }
    // latency the host compensates: the analog machine's when it is part of the chain, else none
    static int latencyFor (const engine::AnalogEngine& a, const ChainSettings& s) noexcept { return analogNominal (s) ? a.latencySamples() : 0; }
    // a listening context, whether or not the audio is heard now (an offline export keeps the latency)
    static bool listeningContext (const ChainSettings& s) noexcept { return s.mode == ListenMode::Monitor || s.standalone; }
    // FIR latency of MIKS (etap M6): only with the correction on and a profile that reaches this bus
    int roomLatency (const ChainSettings& s) const noexcept { return listeningContext (s) && ! s.headphones && s.roomCorrection && s.mixingWork ? room.firLatency() : 0; }
    // the virtual control room (etap M7): one short partition
    int phonesLatency (const ChainSettings& s) const noexcept { return listeningContext (s) && s.headphones && s.virtualRoom ? phones.roomLatency() : 0; }
    // everything the host must compensate
    int totalLatency (const engine::AnalogEngine& a, const ChainSettings& s) const noexcept { return latencyFor (a, s) + roomLatency (s) + phonesLatency (s); }

    analysis::LoudnessMeter& mixMeter() noexcept { return mixLoud; }
    analysis::LoudnessMeter& outputMeter() noexcept { return outLoud; }
    // etap M7: ANALYZER LAB copies L / P at the mix point (what goes to the export) and at the output
    void setAnalyzerTaps (analysis::StereoRing* mix, analysis::StereoRing* out) noexcept { mixTap = mix; outTap = out; }
    analysis::ReferencePlayer& reference() noexcept { return ref; }
    MonitorEngine& monitor() noexcept { return mon; }
    RoomCorrection& roomCorrection() noexcept { return room; }
    const RoomCorrection& roomCorrection() const noexcept { return room; }
    HeadphoneStage& headphoneStage() noexcept { return phones; }
    const HeadphoneStage& headphoneStage() const noexcept { return phones; }

    // GUI read-outs
    engine::ScopeRing<16384> mixMid;                      // mid signal of the mix (spectrum)
    std::atomic<float> mixCorrelation { 1.0f }, mixSideToMidDb { -200.0f };
    std::atomic<bool> analogRunning { true }, referenceAudible { false };

private:
    void runAnalog (engine::AnalogEngine& a, double* const* ch, int numCh, int n) noexcept;

    double sampleRate = 48000.0;
    int blockMax = 512, channels = 2, leftIdx = 0, rightIdx = 1;
    std::array<ChannelRole, kMaxChannels> role {};
    std::array<dsp::DelayLine, kMaxChannels> delay;
    MonitorEngine mon;
    RoomCorrection room;
    HeadphoneStage phones;
    analysis::LoudnessMeter mixLoud, outLoud;
    analysis::StereoRing* mixTap = nullptr;
    analysis::StereoRing* outTap = nullptr;
    analysis::ReferencePlayer ref;
    std::vector<double> refL, refR;
    SwitchFade fade;
    bool analogApplied = true, first = true;
    int delayApplied = 0;
    double xf = 0.0, xfStep = 0.001;
    double sLL = 0.0, sRR = 0.0, sLR = 0.0, sM = 0.0, sS = 0.0, avg = 0.9999;
};

} // namespace mateo::monitor
