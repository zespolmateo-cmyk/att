// Etap M3 plugin-level tests: shared preferences, the loopback test on a (simulated) interface,
// channel checks, the plugin muted during the test.
#include "TestFramework.h"
#include "SimulatedDevice.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/Settings.h"

namespace
{
    bool waitFor (const std::function<bool()>& done, int ms)
    {
        const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (ms);
        while (! done() && juce::Time::getMillisecondCounter() < end)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return done();
    }
}

MTEST (P3_PreferencesAreSharedAndSaved)
{
    auto& gs = mateo::GlobalSettings::get();
    gs.setLoudnessTarget (2, -16.5);
    gs.setTruePeakCeiling (-0.5);
    CHECK_NEAR (gs.loudnessTargetLufs(), -16.5, 1e-9);
    gs.setLoudnessTarget (0, -16.5);
    CHECK_NEAR (gs.loudnessTargetLufs(), -23.0, 1e-9);
    gs.setLoudnessTarget (1, -16.5);
    CHECK_NEAR (gs.loudnessTargetLufs(), -14.0, 1e-9);
    // the file on disk holds the values (read by a separate reader, as another instance would)
    juce::PropertiesFile::Options o;
    juce::PropertiesFile other (gs.file(), o);
    CHECK (other.getIntValue ("loudTarget", -1) == 1);
    CHECK_NEAR (other.getDoubleValue ("tpCeiling", 0.0), -0.5, 1e-9);
    // out-of-range values are clamped
    gs.setTruePeakCeiling (3.0);
    CHECK_NEAR (gs.truePeakCeiling(), 0.0, 1e-9);
    gs.setTruePeakCeiling (-1.0);
}

MTEST (P3_LoopbackTestOnTheInterface)
{
    const int cableDelay = 1000;
    mateo::testing::SimulatedDeviceManager dm (cableDelay, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    CHECK (p.deviceManager() == &dm);
    juce::String err;
    CHECK (p.loopback().start (dm, mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -30.0, err));
    CHECK (p.isMutedForMeasurement());
    // the plugin is silent while the sweep plays
    {
        juce::AudioBuffer<float> b (2, 256);
        b.applyGain (0.0f);
        for (int i = 0; i < 256; ++i) { b.setSample (0, i, 0.5f); b.setSample (1, i, 0.5f); }
        juce::MidiBuffer m;
        p.setRateAndBufferSizeDetails (48000.0, 256);
        p.prepareToPlay (48000.0, 256);
        p.processBlock (b, m);
        CHECK (b.getMagnitude (0, 256) == 0.0f);
    }
    CHECK (waitFor ([&p] { return p.loopback().state() != mateo::LoopbackRunner::State::Running; }, 15000));
    const auto& r = p.loopback().result();
    mtest::report ("simulated cable: measured latency [samples] (want 1000)", r.latencySamples);
    mtest::report ("simulated cable: gain [dB] (want -0.3)", r.gainDb);
    mtest::report ("simulated cable: noise floor [dBFS]", r.noiseFloorDbfs);
    CHECK (p.loopback().state() == mateo::LoopbackRunner::State::Done);
    CHECK (r.ok);
    CHECK_NEAR (r.latencySamples, static_cast<double> (cableDelay), 0.1);
    CHECK_NEAR (r.gainDb, -0.3, 0.05);
    CHECK (! r.inverted);
    CHECK (! p.isMutedForMeasurement());
    // saved for the acoustic measurements
    const auto rec = mateo::GlobalSettings::get().loopback();
    CHECK (rec.valid);
    CHECK_NEAR (rec.latencySamples, r.latencySamples, 1e-9);
    CHECK_NEAR (rec.sampleRate, 48000.0, 1e-9);
    CHECK (rec.device.contains ("SYMULATOR"));
    dm.closeAudioDevice();
}

MTEST (P3_LoopbackRefusesInactiveChannelsAndWorksAt96k)
{
    mateo::testing::SimulatedDeviceManager dm (2400, false);
    CHECK (dm.openAll (96000.0).isEmpty());
    auto s = dm.getAudioDeviceSetup();
    s.inputChannels.setBit (mateo::testing::SimulatedDevice::kLoopChannel, false);
    dm.setAudioDeviceSetup (s, true);
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    juce::String err;
    CHECK (! p.loopback().start (dm, mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -30.0, err));
    CHECK (err.contains (juce::String::fromUTF8 ("wejście")));
    CHECK (! p.isMutedForMeasurement());
    s.inputChannels.setBit (mateo::testing::SimulatedDevice::kLoopChannel, true);
    dm.setAudioDeviceSetup (s, true);
    // a channel that is not wired gives a clear message instead of a number
    CHECK (p.loopback().start (dm, 13, 13, -30.0, err));
    CHECK (waitFor ([&p] { return p.loopback().state() != mateo::LoopbackRunner::State::Running; }, 15000));
    CHECK (p.loopback().state() == mateo::LoopbackRunner::State::Failed);
    CHECK (juce::String::fromUTF8 (p.loopback().result().message.c_str()).contains ("Brak"));
    // the wired channel at 96 kHz
    CHECK (p.loopback().start (dm, mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -24.0, err));
    CHECK (waitFor ([&p] { return p.loopback().state() != mateo::LoopbackRunner::State::Running; }, 15000));
    CHECK (p.loopback().result().ok);
    CHECK_NEAR (p.loopback().result().latencySamples, 2400.0, 0.1);
    CHECK_NEAR (p.loopback().sampleRate(), 96000.0, 1e-9);
    // no device manager inside a DAW: the processor reports none
    auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& q = *qHeap;
    CHECK (q.deviceManager() == nullptr);
    dm.closeAudioDevice();
}
