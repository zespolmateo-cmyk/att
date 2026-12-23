// M∞ Mateo Infinity Pro - loopback test on the interface
#include <algorithm>   // GCC 15: no longer included indirectly
#include "LoopbackRunner.h"

namespace mateo
{

LoopbackRunner::~LoopbackRunner()
{
    cancelPendingUpdate();
    if (manager != nullptr && st.load() == State::Running) manager->removeAudioCallback (this);
    mute = false;
}

bool LoopbackRunner::start (juce::AudioDeviceManager& dm, int outChannel, int inChannel, double levelDbfs, juce::String& error)
{
    if (st.load() == State::Running) { error = juce::String::fromUTF8 ("Test już trwa."); return false; }
    auto* device = dm.getCurrentAudioDevice();
    if (device == nullptr) { error = juce::String::fromUTF8 ("Brak otwartego urządzenia audio."); return false; }
    const auto activeOut = device->getActiveOutputChannels();
    const auto activeIn = device->getActiveInputChannels();
    if (outChannel < 0 || ! activeOut[outChannel])
    {
        error = juce::String::fromUTF8 ("Wybrane wyjście nie jest włączone w urządzeniu - zaznacz je na liście kanałów wyjściowych.");
        return false;
    }
    if (inChannel < 0 || ! activeIn[inChannel])
    {
        error = juce::String::fromUTF8 ("Wybrane wejście nie jest włączone w urządzeniu - zaznacz je na liście kanałów wejściowych.");
        return false;
    }
    outCh = outChannel;
    inCh = inChannel;
    outIdx = activeOut.getBitRange (0, outChannel).countNumberOfSetBits();
    inIdx = activeIn.getBitRange (0, inChannel).countNumberOfSetBits();
    sig = measure::makeLoopbackSignal (device->getCurrentSampleRate(), levelDbfs);
    rec.assign (static_cast<size_t> (sig.total), 0.0);
    pos = 0;
    recorded = false;
    deviceRestarted = false;
    res = {};
    devName = device->getTypeName() + ": " + device->getName();
    manager = &dm;
    mute = true;               // the plugin is silent while the sweep plays
    st = State::Running;
    dm.addAudioCallback (this);
    return true;
}

void LoopbackRunner::stop()
{
    if (st.load() != State::Running) return;
    cancelPendingUpdate();
    if (manager != nullptr) manager->removeAudioCallback (this);
    mute = false;
    res = {};
    res.message = "Test przerwany.";
    st = State::Idle;
}

float LoopbackRunner::progress() const noexcept
{
    return sig.total > 0 ? juce::jlimit (0.0f, 1.0f, static_cast<float> (pos.load()) / static_cast<float> (sig.total)) : 0.0f;
}

void LoopbackRunner::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                                       const juce::AudioIODeviceCallbackContext&)
{
    // this callback's outputs are added to the plugin's: write silence everywhere except the test output
    for (int c = 0; c < numOut; ++c)
        if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
    if (st.load() != State::Running || recorded.load()) return;

    const int p = pos.load (std::memory_order_relaxed);
    const int len = std::min (n, sig.total - p);
    if (len <= 0) return;
    if (outIdx < numOut && out[outIdx] != nullptr)
        for (int i = 0; i < len; ++i) out[outIdx][i] = static_cast<float> (sig.stimulus[static_cast<size_t> (p + i)]);
    if (inIdx < numIn && in[inIdx] != nullptr)
        for (int i = 0; i < len; ++i) rec[static_cast<size_t> (p + i)] = in[inIdx][i];
    pos.store (p + len, std::memory_order_relaxed);
    if (p + len >= sig.total)
    {
        recorded = true;
        triggerAsyncUpdate();
    }
}

void LoopbackRunner::audioDeviceAboutToStart (juce::AudioIODevice*)
{
    // called once when the callback is added; a later restart in the middle of the test spoils it
    if (st.load() == State::Running && pos.load() > 0)
    {
        deviceRestarted = true;
        triggerAsyncUpdate();
    }
}

void LoopbackRunner::audioDeviceStopped()
{
    if (st.load() == State::Running && ! recorded.load())
    {
        deviceRestarted = true;
        triggerAsyncUpdate();
    }
}

void LoopbackRunner::handleAsyncUpdate()
{
    if (st.load() != State::Running) return;
    if (deviceRestarted.load())
        finish (false, juce::String::fromUTF8 ("Urządzenie audio zostało zatrzymane lub uruchomione ponownie w trakcie testu - powtórz test."));
    else if (recorded.load())
        finish (true, {});
}

void LoopbackRunner::finish (bool analyse, const juce::String& failMessage)
{
    if (manager != nullptr) manager->removeAudioCallback (this);
    mute = false;
    if (analyse)
    {
        res = measure::analyseLoopback (sig, rec);
        st = res.ok ? State::Done : State::Failed;
    }
    else
    {
        res = {};
        res.message = failMessage.toStdString();
        st = State::Failed;
    }
    if (onFinished) onFinished();
}

} // namespace mateo
