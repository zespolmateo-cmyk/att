// Mateo Infinity Pro - Reference Match: a reference track played back at the loudness of the mix,
// with a loop region and offline analysis (LUFS, LRA, true peak, width, long-term spectrum).
#pragma once

#include "Loudness.h"

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace mateo::analysis
{

// 1/6-octave bands, 20 Hz .. 20 kHz
const std::vector<double>& compareBandCentres();

// long-term average spectrum of the mid signal, one value per band (dB, arbitrary reference)
class SpectrumAverager
{
public:
    static constexpr int kFft = 8192;
    void prepare (double fs);
    void reset();
    void addFrame (const float* mid);                   // kFft samples
    void addSignal (const float* l, const float* r, int n); // whole signal, 50 % overlap
    std::vector<double> bandsDb() const;
    int frames() const noexcept { return count; }

private:
    double fs = 48000.0;
    std::vector<double> window, power;
    std::vector<int> bandOfBin;
    int count = 0;
};

struct ReferenceTrack
{
    std::string name;
    double fs = 48000.0;
    std::vector<float> l, r;
    std::vector<double> subEnergy;      // K-weighted mean square per 100 ms
    double integratedLufs = kSilenceLufs, lra = 0.0, truePeakDb = kSilenceLufs;
    double correlation = 1.0, sideToMidDb = -200.0;
    std::vector<double> spectrumDb;
    double seconds() const noexcept { return fs > 0.0 ? static_cast<double> (l.size()) / fs : 0.0; }
    double regionLufs (double fromSeconds, double toSeconds) const;
};

// runs on a background thread after the file has been decoded and converted to the session rate
std::unique_ptr<ReferenceTrack> analyseReference (std::vector<float> l, std::vector<float> r, double fs, std::string name);

class ReferencePlayer
{
public:
    ReferencePlayer() = default;
    ~ReferencePlayer();
    ReferencePlayer (const ReferencePlayer&) = delete;
    ReferencePlayer& operator= (const ReferencePlayer&) = delete;
    void prepare (double fs);

    // message thread ---------------------------------------------------------
    void install (std::unique_ptr<ReferenceTrack> t);
    void clear();
    void collectRetired();
    const ReferenceTrack* uiTrack() const noexcept { return latest; }
    void setLoop (bool on, double fromSeconds, double toSeconds);
    void seek (double seconds) noexcept { seekRequest.store (seconds); }

    std::atomic<bool> syncToHost { false }, levelMatch { true };
    std::atomic<double> manualOffsetDb { 0.0 };

    // audio thread -----------------------------------------------------------
    // advance = transport running; targetLufs = loudness of the mix (kSilenceLufs = unknown)
    void render (double* l, double* r, int n, bool advance, bool hostValid, double hostSeconds, double targetLufs) noexcept;
    bool ready() const noexcept { return current != nullptr && std::abs (current->fs - sampleRate) < 0.5; }

    // any thread
    double positionSeconds() const noexcept { return posSeconds.load(); }
    double appliedGainDb() const noexcept { return gainDbShown.load(); }
    double referenceLoudness() const noexcept { return refLufs.load(); }
    bool loopEnabled() const noexcept { return loopOn.load(); }
    double loopFrom() const noexcept { return loopA.load(); }
    double loopTo() const noexcept { return loopB.load(); }

private:
    static constexpr int kRetireSlots = 8;
    void retire (ReferenceTrack* t) noexcept;
    double sampleRate = 48000.0;
    std::atomic<ReferenceTrack*> pending { nullptr };
    ReferenceTrack* current = nullptr;                  // audio thread
    ReferenceTrack* latest = nullptr;                   // message thread (newest installed)
    std::array<std::atomic<ReferenceTrack*>, kRetireSlots> retired {};
    std::atomic<bool> clearRequested { false };
    std::atomic<bool> loopOn { false };
    std::atomic<double> loopA { 0.0 }, loopB { 0.0 }, refLufs { kSilenceLufs }, seekRequest { -1.0 };
    std::atomic<double> posSeconds { 0.0 }, gainDbShown { 0.0 };
    double pos = 0.0, gain = 1.0, target = kSilenceLufs, smooth = 0.999;
    bool snapGain = true;
};

} // namespace mateo::analysis
