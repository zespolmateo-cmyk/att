// Mateo Infinity Pro - Ambisonics scenes (etap M9)
//   * TestScene: a test signal encoded in ACN / SN3D: pink noise (above 30 Hz) from one direction, a source going
//     round, bursts from nine directions in turn (eight around and one above) or a diffuse field of
//     32 uncorrelated sources. For checking a decoder, the speakers and the headphones by ear.
//   * ScenePlayer: an Ambisonics file (AmbiX, FuMa) played in a loop; the file is read on a
//     background thread and swapped in without locks.
//   * SceneAnalyzer: what is in a scene: the steered-response power of max-rE beams on a 5-degree
//     grid (an energy map), the direction of the sound intensity of the first order and the
//     diffuseness psi = 1 - |I| / E (0: one plane wave, 1: diffuse field), the level of W.
#pragma once

#include "Ambisonics.h"
#include "../DSP/Biquad.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mateo::ambi
{

enum class SceneKind { Point = 0, Orbit = 1, Around = 2, Diffuse = 3 };

class TestScene
{
public:
    static constexpr int kDiffuseSources = 32;
    static constexpr int kAroundSteps = 9;
    // message thread (allocates)
    void prepare (double fs, int order);
    // any thread (atomics); the audio thread takes them at the next block
    void setKind (SceneKind k) noexcept { kind.store (static_cast<int> (k)); }
    void setDirection (double azDeg, double elDeg) noexcept { az.store (azDeg); el.store (elDeg); }
    void setLevelDb (double db) noexcept { levelDb.store (db); }       // RMS of W (pink noise), dBFS
    SceneKind getKind() const noexcept { return static_cast<SceneKind> (kind.load()); }
    // the direction heard now (Point, Orbit, Around), for the GUI
    double currentAz() const noexcept { return nowAz.load(); }
    double currentEl() const noexcept { return nowEl.load(); }
    bool sounding() const noexcept { return nowOn.load(); }
    static double aroundAz (int step) noexcept;
    static double aroundEl (int step) noexcept;

    // audio thread: channelsFor (order) channels of SN3D ACN, n samples, no allocation
    void reset() noexcept;
    void render (double* const* ch, int numCh, int n) noexcept;

private:
    struct Pink
    {
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        double next (double white) noexcept;
    };
    double white() noexcept;

    double sampleRate = 48000.0;
    int sceneOrder = 1, channels = 4;
    std::atomic<int> kind { 0 };
    std::atomic<double> az { 30.0 }, el { 0.0 }, levelDb { -20.0 };
    std::atomic<double> nowAz { 0.0 }, nowEl { 0.0 };
    std::atomic<bool> nowOn { false };
    std::uint64_t rng = 0x9E3779B97F4A7C15ull;
    std::array<Pink, kDiffuseSources> pink {};
    std::array<dsp::Biquad, kDiffuseSources> highPass {};          // 30 Hz: nothing a speaker cannot play
    dsp::BiquadCoeffs hpCoeffs {};
    std::vector<std::array<double, kMaxChannels>> diffuseGains;    // per source: SN3D gains
    double pinkNorm = 1.0;         // 1 / RMS of the pink filter (measured once in prepare)
    double phase = 0.0;            // Orbit: turns; Around: seconds into the cycle
    double env = 0.0;
    std::array<double, kMaxChannels> gains {};
    int appliedKind = -1;
};

//==============================================================================
struct SceneFile
{
    double fs = 48000.0;
    int order = 1;
    std::vector<std::vector<float>> ch;      // channelsFor (order) channels, already at the project rate
    std::string name;
    double seconds() const noexcept { return ch.empty() || fs <= 0.0 ? 0.0 : static_cast<double> (ch[0].size()) / fs; }
};

class ScenePlayer
{
public:
    ScenePlayer() = default;
    ~ScenePlayer();
    ScenePlayer (const ScenePlayer&) = delete;
    ScenePlayer& operator= (const ScenePlayer&) = delete;

    // message thread
    void install (std::unique_ptr<SceneFile> f);
    void clear();
    void collectRetired();
    const SceneFile* uiFile() const noexcept { return latest; }

    // audio thread: plays in a loop into numCh channels (missing ones silent), no allocation
    void render (double* const* ch, int numCh, int n) noexcept;
    bool ready() const noexcept { return current != nullptr; }
    double positionSeconds() const noexcept { return pos.load(); }

private:
    static constexpr int kRetireSlots = 8;
    bool retire (SceneFile* f) noexcept;
    std::atomic<SceneFile*> pending { nullptr };
    std::atomic<bool> clearRequest { false };
    SceneFile* current = nullptr;
    SceneFile* latest = nullptr;
    std::array<std::atomic<SceneFile*>, kRetireSlots> retired {};
    long long idx = 0;
    std::atomic<double> pos { 0.0 };
};

//==============================================================================
struct SceneSnapshot
{
    bool valid = false;
    int order = 1, frames = 0;
    double wRmsDb = -200.0;                   // level of W (omni), dBFS
    double energyDb = -200.0;
    double diffuseness = 1.0;                 // 0 plane wave .. 1 diffuse
    double doaAz = 0.0, doaEl = 0.0;          // intensity direction (first order)
    double peakAz = 0.0, peakEl = 0.0;        // strongest direction of the map
    static constexpr int kAz = 72, kEl = 37;  // 5-degree grid: azimuth -180..175, elevation -90..90
    std::vector<float> mapDb;                 // kEl x kAz, relative to the strongest direction (0 dB)
};

class SceneAnalyzer
{
public:
    // order of the scene; frames: the window (GUI thread, allocates once)
    void prepare (int order);
    // ch: channelsFor (order) channels of SN3D ACN
    void analyse (const float* const* ch, int frames, SceneSnapshot& out);

private:
    int order = 1;
    std::vector<std::array<double, kMaxChannels>> beams;    // per grid direction: max-rE beam (SN3D in)
    std::vector<double> cov;
};

} // namespace mateo::ambi
