// Etap M2 plugin-level tests: sessions of version 2.0, a new instance, mode state, bus layouts,
// latency per mode, MIX bit exactness through the processor, reference loading end to end.
#include <cstdint>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/Settings.h"
#include "../Source/Plugin/HeadphoneProfiles.h"
#include "../Source/Plugin/ListeningProfiles.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstdlib>

namespace
{
    constexpr double kTwoPi = 6.283185307179586;

    float paramValue (MateoProcessor& p, const char* id)
    {
        auto* rp = p.apvts.getParameter (id);
        return rp != nullptr ? rp->convertFrom0to1 (rp->getValue()) : -9999.0f;
    }

    void fillTest (juce::AudioBuffer<float>& b, long& t)
    {
        for (int i = 0; i < b.getNumSamples(); ++i, ++t)
            for (int c = 0; c < b.getNumChannels(); ++c)
                b.setSample (c, i, static_cast<float> (0.3 * std::sin (kTwoPi * (220.0 + 31.0 * c) * t / 48000.0) + 0.05 * std::sin (kTwoPi * 2900.0 * t / 48000.0)));
    }
}

MTEST (P2_SessionOfVersion20_OpensUnchanged)
{
    const juce::File f (juce::String (MATEO_TEST_FIXTURES) + "/state_v2_0.bin");
    CHECK (f.existsAsFile());
    juce::MemoryBlock mb;
    f.loadFileAsData (mb);
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setStateInformation (mb.getData(), static_cast<int> (mb.getSize()));
    CHECK_NEAR (paramValue (p, "drive"), 63.0f, 0.01f);
    CHECK_NEAR (paramValue (p, "mode"), 1.0f, 0.01f);
    CHECK_NEAR (paramValue (p, "outTrim"), -2.5f, 0.01f);
    CHECK_NEAR (paramValue (p, "harmonics"), 41.0f, 0.01f);
    CHECK_NEAR (paramValue (p, "seed"), 1234.0f, 0.5f);
    CHECK (static_cast<int> (p.uiState.getProperty ("theme")) == 2);
    CHECK (static_cast<int> (p.uiState.getProperty ("tab")) == 3);
    // no MASZYNA POMIAROWA in a 2.0 session: MIX, nothing for listening
    CHECK (p.monitorState.mode.load() == 0);
    CHECK (p.monitorState.translation.load() == 0);
    CHECK (! p.monitorState.analogInMonitor.load());
}

MTEST (P2_NewInstanceStartsInMix_AndPluginIdIsKept)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    CHECK (p.monitorState.mode.load() == 0);
    CHECK (p.monitorState.translation.load() == 0);
    CHECK (! p.monitorState.listenReference.load());
    CHECK (juce::String (JucePlugin_Name) == "Mateo Infinity Pro");
}

MTEST (P2_MonitorStateIsSavedWithTheSession)
{
    juce::MemoryBlock mb;
    {
        auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
        auto& p = *pHeap;
        p.monitorState.mode = 1;
        p.monitorState.analogInMonitor = true;
        p.monitorState.translation = 5;
        p.monitorState.listenReference = true;
        p.setParam ("drive", 71.0f);
        p.getStateInformation (mb);
    }
    auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& q = *qHeap;
    q.setStateInformation (mb.getData(), static_cast<int> (mb.getSize()));
    CHECK (q.monitorState.mode.load() == 1);
    CHECK (q.monitorState.analogInMonitor.load());
    CHECK (q.monitorState.translation.load() == 5);
    CHECK (! q.monitorState.listenReference.load());       // never restored as "listening to the reference"
    CHECK_NEAR (paramValue (q, "drive"), 71.0f, 0.01f);
    // presets and A/B snapshots do not touch the mode of the instance
    q.loadFactoryPreset (3);
    CHECK (q.monitorState.mode.load() == 1);
}

MTEST (P2_BusLayouts)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    auto layout = [] (const juce::AudioChannelSet& in, const juce::AudioChannelSet& out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.outputBuses.add (out);
        return l;
    };
    using CS = juce::AudioChannelSet;
    CHECK (p.checkBusesLayoutSupported (layout (CS::mono(), CS::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (CS::stereo(), CS::stereo())));
    CHECK (p.checkBusesLayoutSupported (layout (CS::create5point1(), CS::create5point1())));
    CHECK (p.checkBusesLayoutSupported (layout (CS::create7point1point4(), CS::create7point1point4())));
    CHECK (p.checkBusesLayoutSupported (layout (CS::create9point1point6(), CS::create9point1point6())));
    CHECK (! p.checkBusesLayoutSupported (layout (CS::stereo(), CS::create5point1())));
    // etap M9 changed this on purpose: Ambisonics of orders 1-3 (in == out) is decoded by SPATIAL LAB;
    // higher orders and a change of format between input and output are still refused
    CHECK (p.checkBusesLayoutSupported (layout (CS::ambisonic (1), CS::ambisonic (1))));
    CHECK (! p.checkBusesLayoutSupported (layout (CS::ambisonic (4), CS::ambisonic (4))));
    CHECK (! p.checkBusesLayoutSupported (layout (CS::ambisonic (1), CS::ambisonic (2))));
    CHECK (! p.checkBusesLayoutSupported (layout (CS::disabled(), CS::disabled())));
}

MTEST (P2_LatencyPerMode)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    const int analogLat = p.engine().latencySamples();
    CHECK (p.getLatencySamples() == analogLat);                 // MIX
    p.monitorState.mode = 1;
    p.prepareToPlay (48000.0, 512);
    CHECK (p.getLatencySamples() == 0);                         // MONITOR: analog off, nothing to compensate
    p.monitorState.analogInMonitor = true;
    p.prepareToPlay (48000.0, 512);
    CHECK (p.getLatencySamples() == analogLat);
    mtest::report ("latency MIX / MONITOR+analog [samples]", analogLat);
}

MTEST (P2_MixThroughTheProcessorIsTheAnalogMachine)
{
    // the processor in MIX gives exactly what the analog engine gives for the same parameters
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setParam ("drive", 58.0f);
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    p.monitorState.translation = 4;           // locked in MIX
    auto direct = std::make_unique<mateo::engine::AnalogEngine>();
    direct->setParams (p.currentEngineParams());
    direct->prepare (48000.0, 512);
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer m;
    std::vector<double> l (512), r (512);
    long t = 0, diffs = 0;
    for (int blk = 0; blk < 150; ++blk)
    {
        fillTest (b, t);
        for (int i = 0; i < 512; ++i) { l[static_cast<size_t> (i)] = b.getSample (0, i); r[static_cast<size_t> (i)] = b.getSample (1, i); }
        p.processBlock (b, m);
        double* ch[2] = { l.data(), r.data() };
        direct->process (ch, 2, 512);
        for (int i = 0; i < 512; ++i)
            if (b.getSample (0, i) != static_cast<float> (l[static_cast<size_t> (i)]) || b.getSample (1, i) != static_cast<float> (r[static_cast<size_t> (i)])) ++diffs;
    }
    mtest::report ("MIX: samples different from the analog machine", static_cast<double> (diffs));
    CHECK (diffs == 0);
}

MTEST (P2_MixMatchesTheVersion20Render)
{
    // optional: a render made with the version 2.0 build on the same machine (MATEO_V2_RENDER=file)
    const char* path = std::getenv ("MATEO_V2_RENDER");
    if (path == nullptr) { std::printf ("    (pominięto: brak MATEO_V2_RENDER)\n"); return; }
    juce::MemoryBlock ref;
    juce::File (juce::String (path)).loadFileAsData (ref);
    const juce::File f (juce::String (MATEO_TEST_FIXTURES) + "/state_v2_0.bin");
    juce::MemoryBlock st;
    f.loadFileAsData (st);
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setStateInformation (st.getData(), static_cast<int> (st.getSize()));
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    std::uint32_t lcg = 12345u;
    const auto* want = static_cast<const float*> (ref.getData());
    const size_t total = ref.getSize() / sizeof (float);
    size_t k = 0, diffs = 0;
    for (int off = 0; off < 96000; off += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double tt = (off + i) / 48000.0;
            lcg = lcg * 1664525u + 1013904223u;
            const double noise = ((lcg >> 8) / 16777216.0 - 0.5) * 0.05;
            buf.setSample (0, i, static_cast<float> (0.4 * std::sin (kTwoPi * 220.0 * tt) + noise));
            buf.setSample (1, i, static_cast<float> (0.3 * std::sin (kTwoPi * 331.0 * tt) - noise));
        }
        p.processBlock (buf, midi);
        for (int i = 0; i < 512 && k + 1 < total; ++i, k += 2)
            if (buf.getSample (0, i) != want[k] || buf.getSample (1, i) != want[k + 1]) ++diffs;
    }
    mtest::report ("version 3.0 MIX vs 2.0 render: different samples", static_cast<double> (diffs));
    CHECK (k > 0);
    CHECK (diffs == 0);
}

MTEST (P2_ReferenceLoadsConvertsAndPlaysMatched)
{
    // a 44.1 kHz WAV is converted to the session rate (48 kHz) and played at the loudness of the mix
    const auto wavFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_p2_reference.wav");
    {
        const int n = 44100 * 6;
        juce::AudioBuffer<float> rb (2, n);
        for (int i = 0; i < n; ++i)
        {
            const float v = static_cast<float> (0.7 * std::sin (kTwoPi * 440.0 * i / 44100.0));
            rb.setSample (0, i, v);
            rb.setSample (1, i, v);
        }
        wavFile.deleteFile();
        juce::WavAudioFormat wav;
        auto os = std::unique_ptr<juce::OutputStream> (wavFile.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (24));
        CHECK (w != nullptr);
        if (w != nullptr) w->writeFromAudioSampleBuffer (rb, 0, n);
    }
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    p.loadReference (wavFile);
    for (int i = 0; i < 500 && p.referenceBusy(); ++i) juce::Thread::sleep (20);
    p.installPendingReference();
    const auto* t = p.chain().reference().uiTrack();
    CHECK (t != nullptr);
    if (t == nullptr) return;
    CHECK_NEAR (t->fs, 48000.0, 0.01);
    CHECK (std::abs (static_cast<double> (t->l.size()) - 6.0 * 48000.0) <= 2.0);
    // stereo 440 Hz sine, amplitude 0.7: -0.691 + 10 log10 (2 * 0.7^2 / 2 * |K(440 Hz)|^2) LUFS
    mateo::dsp::BiquadCoeffs ks, kh;
    mateo::analysis::kWeighting (48000.0, ks, kh);
    const double want = -0.691 + 10.0 * std::log10 (0.49 * ks.magnitudeSquared (440.0, 48000.0) * kh.magnitudeSquared (440.0, 48000.0));
    mtest::report ("reference loudness after conversion [LUFS]", t->integratedLufs);
    mtest::report ("expected [LUFS]", want);
    CHECK_NEAR (t->integratedLufs, want, 0.05);

    p.monitorState.mode = 1;
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer m;
    long tt = 0;
    double outE = 0.0;
    int counted = 0;
    for (int blk = 0; blk < 600; ++blk)
    {
        p.monitorState.listenReference = blk >= 400;
        fillTest (b, tt);
        p.processBlock (b, m);
        if (blk >= 450) { for (int i = 0; i < 512; ++i) outE += b.getSample (0, i) * b.getSample (0, i); counted += 512; }
    }
    CHECK (p.chain().referenceAudible.load());
    mtest::report ("reference gain while matched [dB]", p.chain().reference().appliedGainDb());
    CHECK (std::abs (p.chain().reference().appliedGainDb()) > 1.0);   // the reference was brought to the mix level
    CHECK (outE / counted > 1e-4);
    p.clearReference();
    p.housekeeping();
    CHECK (p.chain().reference().uiTrack() == nullptr);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    // the tests never touch the real preferences file
    const auto prefs = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_test_prefs.settings");
    prefs.deleteFile();
    mateo::GlobalSettings::useFileForTesting (prefs);
    const auto session = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_test_acoustic.json");
    session.deleteFile();
    mateo::AcousticSession::useFileForTesting (session);
    const auto profiles = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_test_profiles");
    profiles.deleteRecursively();
    mateo::CorrectionProfiles::useFolderForTesting (profiles);
    const auto phones = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_test_headphones");
    phones.deleteRecursively();
    mateo::HeadphoneProfiles::useFolderForTesting (phones);
    const auto listening = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_test_listening");
    listening.deleteRecursively();
    mateo::ListeningProfiles::useFolderForTesting (listening);
    return mtest::runAll (argc > 1 ? argv[1] : nullptr);
}
