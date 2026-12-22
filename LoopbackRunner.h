// M∞ Mateo Infinity Pro - runs the loopback test on the audio interface (Standalone): an extra
// device callback plays the sweep on one output channel and records one input channel, sample
// aligned, while the plugin itself is muted.
#pragma once

#include "../Core/Measure/Loopback.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <functional>

namespace mateo
{

class LoopbackRunner : public juce::AudioIODeviceCallback, private juce::AsyncUpdater
{
public:
    enum class State { Idle, Running, Done, Failed };

    explicit LoopbackRunner (std::atomic<bool>& pluginMute) : mute (pluginMute) {}
    ~LoopbackRunner() override;

    // device channel numbers (0-based, as in the device's channel name lists)
    bool start (juce::AudioDeviceManager& dm, int outChannel, int inChannel, double levelDbfs, juce::String& error);
    void stop();

    State state() const noexcept { return st.load(); }
    float progress() const noexcept;
    const measure::LoopbackResult& result() const noexcept { return res; }   // valid after Done / Failed
    juce::String deviceName() const { return devName; }
    double sampleRate() const noexcept { return sig.fs; }
    int outChannel() const noexcept { return outCh; }
    int inChannel() const noexcept { return inCh; }
    std::function<void()> onFinished;                                         // message thread

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    void handleAsyncUpdate() override;
    void finish (bool analyse, const juce::String& failMessage);

    std::atomic<bool>& mute;
    juce::AudioDeviceManager* manager = nullptr;
    measure::LoopbackSignal sig;
    std::vector<double> rec;
    std::atomic<int> pos { 0 };
    std::atomic<State> st { State::Idle };
    std::atomic<bool> recorded { false }, deviceRestarted { false };
    int outCh = -1, inCh = -1, outIdx = -1, inIdx = -1;
    measure::LoopbackResult res;
    juce::String devName;
};

} // namespace mateo
