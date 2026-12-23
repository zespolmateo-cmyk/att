// M∞ Mateo Infinity Pro - ACOUSTIC LAB on the audio interface (Standalone).
// One extra device callback that:
//   * meters the microphone input all the time it is attached (Z fast / slow, A, C, 1 kHz band),
//   * averages a level for the SPL calibration (calibrator tone, or a weighting while pink noise plays),
//   * plays pink noise on one speaker for the sound level meter,
//   * measures speakers one after another: level check with a quiet pink-noise ramp, then the sweep
//     on the speaker and on the loopback output while the microphone and the loopback input record,
//   * stops everything on overload, on too much SPL, or on STOP - always with a 10 ms fade.
// The plugin itself is silent while any test signal plays.
#pragma once

#include "../Core/Acoustic/AcousticMeasurement.h"
#include "../Core/Acoustic/Safety.h"
#include "../Core/Acoustic/Weighting.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <functional>

namespace mateo
{

class AcousticRunner : public juce::AudioIODeviceCallback, private juce::AsyncUpdater
{
public:
    enum class Phase { Idle, Noise, LevelCheck, Pause, Sweep, Done, Failed, Aborted };
    enum class CaptureKind { Band1k = 0, Z = 1, A = 2, C = 3, Raw = 4 };   // Raw: the samples are kept (background noise)

    struct Target
    {
        juce::String name;
        int outChannel = 0;
        bool isSub = false;
        std::vector<dsp::BiquadCoeffs> eq;      // verification: the correction the speaker gets (etap M5)
        double eqGain = 1.0;
        double delayMs = 0.0;                   // etap M10: verification of the time alignment (whole samples, as played)
    };
    struct Job
    {
        std::vector<Target> speakers;
        int loopOut = -1, loopIn = -1;       // loopback cable (optional)
        bool calibrated = false;
        double offsetDb = 0.0;               // K of the SPL calibration
        double maxOutputDbfs = -20.0, maxSpl = 90.0, targetLevel = 75.0;
    };

    explicit AcousticRunner (std::atomic<bool>& pluginMute) : mute (pluginMute) {}
    ~AcousticRunner() override;

    // message thread ---------------------------------------------------------------
    bool attach (juce::AudioDeviceManager& dm, int micChannel, juce::String& error);   // meters start
    void detach();
    bool attached() const noexcept { return ready; }
    // tests: no device, the test calls the audio callback itself
    void attachForTesting (double sampleRate, int numInputs, int numOutputs, int micChannel);
    void deliverNow() { handleUpdateNowIfNeeded(); }
    int micChannel() const noexcept { return micCh; }

    bool startNoise (int outChannel, double rmsDbfs, bool isSub, juce::String& error);
    void stopNoise();
    bool startCapture (CaptureKind kind, double seconds, juce::String& error);
    bool captureReady() const noexcept { return captureDone.load(); }
    double capturedRms() const noexcept { return captured.load(); }
    const std::vector<float>& capturedSamples() const noexcept { return rawBuf; }   // Raw, after captureReady

    bool startMeasurement (const Job& job, juce::String& error);
    void emergencyStop();                       // STOP: 10 ms fade, then silence

    Phase phase() const noexcept { return ph.load(); }
    bool busy() const noexcept;
    int currentSpeaker() const noexcept { return speakerIndex.load(); }
    float progress() const noexcept;            // of the current step
    double rampLevelDbfs() const noexcept { return rampLevel.load(); }
    juce::String statusText() const;            // Polish
    juce::String failMessage() const { return failText; }
    double sampleRate() const noexcept { return fs; }

    // microphone meters (dBFS RMS; add K for dB SPL)
    double levelZFast() const noexcept { return lzf.load(); }
    double levelZSlow() const noexcept { return lzs.load(); }
    double levelA() const noexcept { return la.load(); }
    double levelC() const noexcept { return lc.load(); }
    double level1k() const noexcept { return lb.load(); }
    double micPeakDbfs() const noexcept { return lpk.load(); }

    // a finished sweep: recordings handed to the message thread for analysis
    std::function<void (const Target&, const acoustic::SweepPlan&, const std::vector<double>& mic, const std::vector<double>* loop)> onSweepRecorded;
    std::function<void()> onFinished;

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    void handleAsyncUpdate() override;
    int activeIndex (const juce::BigInteger& mask, int channel) const;
    void beginSpeaker (int i) noexcept;
    void fail (const char* utf8) noexcept;
    bool setup (double sampleRate, const juce::BigInteger& ins, const juce::BigInteger& outs, int micChannel);

    std::atomic<bool>& mute;
    juce::AudioDeviceManager* manager = nullptr;
    bool ready = false;
    double fs = 48000.0;
    int micCh = -1, micIdx = -1;
    juce::BigInteger activeIn, activeOut;

    // meters
    acoustic::WeightingFilter wA, wC;
    dsp::Biquad band[2];
    double msZf = 0, msZs = 0, msA = 0, msC = 0, msB = 0, msMid = 0, kFast = 0.99, kSlow = 0.999, kMid = 0.999;
    float pk = 0.0f;
    std::atomic<double> lzf { -200 }, lzs { -200 }, la { -200 }, lc { -200 }, lb { -200 }, lpk { -200 };

    // noise / capture
    acoustic::PinkNoise noise;
    int noiseOutIdx = -1;
    double noiseRms = 0.0, fadeGain = 0.0;
    CaptureKind capKind = CaptureKind::Band1k;
    int capLen = 0, capPos = 0;
    double capSum = 0.0;
    std::atomic<bool> captureDone { false }, capturing { false };
    std::atomic<double> captured { 0.0 };

    // measurement
    Job job;
    std::vector<int> outIdx;
    int loopOutIdx = -1, loopInIdx = -1;
    acoustic::SweepPlan planMain, planSub;       // generated at -6 dBFS, scaled when played
    std::vector<std::vector<double>> recMic, recLoop, play;
    std::vector<char> hasPlay;
    std::vector<float> rawBuf;
    acoustic::LevelRamp ramp;
    acoustic::SafetyMonitor safety;
    acoustic::PinkNoise rampNoise, rampNoiseSub;
    double sweepGain = 0.0, holdSeconds = 0.0, pauseFade = 0.0;
    int pos = 0, pauseLeft = 0;
    std::atomic<int> speakerIndex { -1 }, recordedCount { 0 }, deliveredCount { 0 }, sweepPos { 0 };
    std::atomic<double> rampLevel { -200.0 };
    std::atomic<Phase> ph { Phase::Idle };
    std::atomic<bool> stopRequested { false }, outputActive { false }, failPending { false }, notified { true };
    std::atomic<const char*> failReason { nullptr };
    juce::String failText;
    std::vector<double> sweepLevels;              // level each speaker was measured at
};

} // namespace mateo
