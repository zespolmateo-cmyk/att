// Etap M11 plugin-level tests: an ADM BWF programme (the test scene of Mateo, written by the plugin)
// streamed as the scene of SPATIAL LAB: Standalone L / P (Ambisonics -> two cardioids), headphones
// (binaurally), the whole measured system (straight to the speakers: VBAP, beds to their speakers,
// LFE to the LFE, jumps between corners, seeking), a DAW Ambisonics bus, MIX and offline export
// untouched, mute / solo, the session state, files that are not ADM.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Plugin/PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <thread>

namespace
{
    juce::BigInteger outs (int n) { juce::BigInteger b; b.setRange (0, n, true); return b; }

    juce::File sceneFile()
    {
        static const juce::File f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_m11_scena_adm.wav");
        return f;
    }

    void writeScene (MateoProcessor& p)
    {
        juce::String err;
        CHECK (p.writeAdmTestScene (sceneFile(), err));
    }

    int channelNamed (const MateoProcessor& p, const char* name)
    {
        const auto* d = p.admDocument();
        if (d == nullptr) return -1;
        for (size_t k = 0; k < d->channels.size(); ++k)
            if (d->channels[k].objectName == name || d->channels[k].channelName == name) return static_cast<int> (k);
        return -1;
    }

    void soloOnly (MateoProcessor& p, int channel)
    {
        const auto* d = p.admDocument();
        for (size_t k = 0; k < d->channels.size(); ++k) p.setAdmFlags (static_cast<int> (k), static_cast<int> (k) == channel ? mateo::obj::Renderer::kSolo : 0);
    }

    // processes blocks a little slower than the reader thread can stream; returns the energy per output
    std::vector<double> run (MateoProcessor& p, juce::AudioBuffer<float>& b, int blocks, int skip)
    {
        juce::MidiBuffer midi;
        std::vector<double> e (static_cast<size_t> (b.getNumChannels()), 0.0);
        for (int blk = 0; blk < blocks; ++blk)
        {
            b.clear();
            p.processBlock (b, midi);
            if (blk >= skip)
                for (int c = 0; c < b.getNumChannels(); ++c)
                    for (int i = 0; i < b.getNumSamples(); ++i) e[static_cast<size_t> (c)] += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
            std::this_thread::sleep_for (std::chrono::microseconds (300));
        }
        return e;
    }

    int loudest (const std::vector<double>& e, double& share)
    {
        size_t m = 0;
        double t = 0.0;
        for (size_t c = 0; c < e.size(); ++c) { t += e[c]; if (e[c] > e[m]) m = c; }
        share = t > 0.0 ? e[m] / t : 0.0;
        return static_cast<int> (m);
    }
}

MTEST (P11_ProgrammeLoadsAndPlaysOnLP)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    writeScene (p);
    p.setSpeakerRoutingForTesting (outs (8));
    p.setInputsForTesting (outs (2));
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::discreteChannels (2));
    l.outputBuses.add (juce::AudioChannelSet::discreteChannels (8));
    CHECK (p.setBusesLayout (l));
    auto& s = p.acousticSession();
    s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, false, true } };
    s.micChannel = -1;
    s.phonesOut = 4;
    s.immersive.playThrough = false;
    p.monitorState.mode = 1;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    p.refreshSpeakerRouting();
    p.loadAdmFile (sceneFile());
    p.waitForAdmFile();
    const auto* d = p.admDocument();
    CHECK (d != nullptr && d->channels.size() == 7 && d->objectsCount == 4 && d->speakersCount == 3);
    mtest::report ("ADM status: " + p.admStatus().toStdString(), 0.0);
    CHECK (p.admStatus().contains (juce::String::fromUTF8 ("Scena testowa Mateo")) && std::abs (p.admLengthSeconds() - 16.0) < 1e-6);
    auto o = p.spatialOptions();
    o.sceneSource = 2;
    p.setSpatialOptions (o);
    CHECK (p.spatialOrder() == 3);
    p.sceneAudition = true;
    juce::AudioBuffer<float> b (8, 512);
    // the bed alone (Tło L: M+030) through two cardioids: the left speaker louder
    soloOnly (p, channelNamed (p, "Tło L"));
    auto e = run (p, b, 200, 100);
    mtest::report ("Standalone L / P, bed channel M+030 solo: L / P [dB]", 10.0 * std::log10 (e[0] / std::max (1e-30, e[1])));
    CHECK (e[0] > 2.0 * e[1] && e[0] > 0.0 && e[2] == 0.0 && p.spatialTargetNow() == 2 && ! p.admDirectActive());
    CHECK (p.admPositionSeconds() > 1.0 && p.admRenderInfo().contains ("Ambisonics"));
    // headphones: binaurally, still left
    p.monitorState.headphones = true;
    p.refreshSpeakerRouting();
    e = run (p, b, 200, 100);
    mtest::report ("headphones, bed channel M+030 solo: left / right ear [dB]", 10.0 * std::log10 (e[4] / std::max (1e-30, e[5])));
    CHECK (e[4] > e[5] && e[5] > 0.0 && e[0] == 0.0);
    p.monitorState.headphones = false;
    p.refreshSpeakerRouting();
    // paused: silence and the position stays
    p.setAdmPlaying (false);
    const double at = p.admPositionSeconds();
    e = run (p, b, 40, 20);
    CHECK (e[0] == 0.0 && e[1] == 0.0 && std::abs (p.admPositionSeconds() - at) < 1e-9);
    p.setAdmPlaying (true);
    // the scene source back to the test scene: the ADM programme stays loaded
    o.sceneSource = 0;
    p.setSpatialOptions (o);
    CHECK (p.admDocument() != nullptr);
    p.clearAdmFile();
    CHECK (p.admDocument() == nullptr && p.admPositionSeconds() == 0.0);
}

MTEST (P11_StraightToTheWholeSystem)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    writeScene (p);
    p.setSpeakerRoutingForTesting (outs (16));
    auto& s = p.acousticSession();
    s.immersive = mateo::ImmersiveSystem {};
    s.immersive.setLayout ("7.1.4", false);
    for (size_t k = 0; k < s.immersive.speakers.size(); ++k) s.immersive.speakers[k].outChannel = static_cast<int> (k) + 2;
    s.immersive.playThrough = true;
    s.micChannel = -1;
    p.monitorState.mode = 1;
    p.monitorState.bassManagement = false;          // every speaker plays its own signal (bass management has its own tests)
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    p.refreshSpeakerRouting();
    p.rebuildSpatial();
    CHECK (p.immersiveRouting() && p.systemChannels() == 12);
    auto o = p.spatialOptions();
    o.sceneSource = 2;
    o.admLoop = true;
    p.setSpatialOptions (o);
    p.loadAdmFile (sceneFile());
    p.waitForAdmFile();
    p.sceneAudition = true;
    juce::AudioBuffer<float> b (16, 512);
    // the output of a speaker of the system: speaker k of 7.1.4 sits on output k + 2
    auto outOf = [] (int k) { return k + 2; };
    // a bed channel to its own speaker, alone
    soloOnly (p, channelNamed (p, "Tło L"));
    auto e = run (p, b, 120, 60);
    double share = 0.0;
    int m = loudest (e, share);
    mtest::report ("whole system, bed M+030: energy share of L", share);
    CHECK (p.admDirectActive() && m == outOf (0) && share > 0.999 && p.admRenderInfo().contains ("bezpośrednio"));
    // the LFE channel to the LFE
    soloOnly (p, channelNamed (p, "LFE"));
    p.admSeek (0.0);
    e = run (p, b, 120, 40);
    m = loudest (e, share);
    CHECK (m == outOf (3) && share > 0.999);
    // jumps: 0-2 s at 45 / 30 deg (between L, Lss and Ltf: Ltf the loudest), 2-4 s at -45 / 30 (Ptf)
    soloOnly (p, channelNamed (p, "Skoki"));
    p.admSeek (0.2);
    e = run (p, b, 120, 40);
    m = loudest (e, share);
    mtest::report ("whole system, object at 45 / 30 deg: energy share of Ltf", share);
    CHECK (m == outOf (8) && share > 0.4 && e[static_cast<size_t> (outOf (1))] < 1e-6 * e[static_cast<size_t> (outOf (8))]);
    p.admSeek (2.2);
    e = run (p, b, 120, 40);
    m = loudest (e, share);
    CHECK (m == outOf (9));
    // the wide source at the back: many speakers sound
    soloOnly (p, channelNamed (p, "Szeroki"));
    p.admSeek (4.0);
    e = run (p, b, 120, 40);
    int sounding = 0;
    double mx = 0.0;
    for (auto v : e) mx = std::max (mx, v);
    for (auto v : e) if (v > 0.01 * mx) ++sounding;
    mtest::report ("whole system, 120 x 40 deg source at the back: speakers within 20 dB of the loudest", sounding);
    CHECK (sounding >= 5);
    // straight rendering off: the same programme through Ambisonics and the system decoder
    o.admDirect = false;
    p.setSpatialOptions (o);
    soloOnly (p, channelNamed (p, "Tło L"));
    e = run (p, b, 120, 60);
    m = loudest (e, share);
    mtest::report ("whole system through Ambisonics, bed M+030: energy share of L", share);
    CHECK (! p.admDirectActive() && m == outOf (0) && share < 0.999 && p.admRenderInfo().contains ("Ambisonics"));
    mtest::report ("underruns of the stream during the test (processing faster than real time)", p.admUnderruns());
    p.clearAdmFile();
}

MTEST (P11_DawAmbisonicBusMixAndExport)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    writeScene (p);
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::ambisonic (3));
    l.outputBuses.add (juce::AudioChannelSet::ambisonic (3));
    CHECK (p.setBusesLayout (l));
    p.setRateAndBufferSizeDetails (44100.0, 512);
    p.prepareToPlay (44100.0, 512);
    p.loadAdmFile (sceneFile());
    p.waitForAdmFile();
    CHECK (p.admDocument() != nullptr && p.admStatus().contains (juce::String::fromUTF8 ("przepróbkowanie")) && std::abs (p.admLengthSeconds() - 16.0) < 1e-4);
    auto o = p.spatialOptions();
    o.sceneSource = 2;
    p.setSpatialOptions (o);
    p.sceneAudition = true;
    juce::AudioBuffer<float> b (16, 512);
    juce::MidiBuffer midi;
    // MIX: the input passes bit for bit, the programme does not play
    {
        p.monitorState.mode = 0;
        juce::Random rnd (2);
        bool same = true;
        for (int blk = 0; blk < 20; ++blk)
        {
            for (int c = 0; c < 16; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, rnd.nextFloat() - 0.5f);
            juce::AudioBuffer<float> copy (b);
            p.processBlock (b, midi);
            for (int c = 0; c < 16; ++c) same = same && std::memcmp (b.getReadPointer (c), copy.getReadPointer (c), 512 * sizeof (float)) == 0;
        }
        CHECK (same);
    }
    // MONITOR: the programme decoded on the bus (7.1.4 in its first channels)
    p.monitorState.mode = 1;
    auto e = run (p, b, 160, 80);
    double total = 0.0;
    for (int c = 0; c < 12; ++c) total += e[static_cast<size_t> (c)];
    CHECK (total > 0.0 && e[15] == 0.0 && p.admRenderInfo().contains ("Ambisonics"));
    // offline export (non-realtime): nothing of the programme
    p.setNonRealtime (true);
    {
        b.clear();
        p.processBlock (b, midi);
        p.processBlock (b, midi);
        double z = 0.0;
        for (int c = 0; c < 16; ++c) for (int i = 0; i < 512; ++i) z += std::abs (b.getSample (c, i));
        CHECK (z == 0.0);
    }
    p.setNonRealtime (false);
    p.clearAdmFile();
}

MTEST (P11_StateAndFilesThatAreNotAdm)
{
    juce::MemoryBlock state;
    {
        auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
        auto& p = *pHeap;
        writeScene (p);
        p.prepareToPlay (48000.0, 512);
        auto o = p.spatialOptions();
        o.sceneSource = 2;
        o.admDirect = false;
        o.admLoop = false;
        p.setSpatialOptions (o);
        p.loadAdmFile (sceneFile());
        p.waitForAdmFile();
        p.getStateInformation (state);
    }
    {
        auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
        auto& q = *qHeap;
        q.prepareToPlay (48000.0, 512);
        q.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        q.waitForAdmFile();
        const auto o = q.spatialOptions();
        CHECK (o.sceneSource == 2 && ! o.admDirect && ! o.admLoop && q.admFilePath() == sceneFile() && q.admDocument() != nullptr);
    }
    // a plain WAV without axml: a clear message, nothing installed
    const auto plain = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_m11_zwykly.wav");
    {
        std::vector<std::vector<float>> ch (2, std::vector<float> (4800, 0.1f));
        std::string err;
        CHECK (mateo::bw64::write (plain.getFullPathName().toStdString(), 48000.0, ch, "", {}, {}, err));
    }
    auto rHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& r = *rHeap;
    r.prepareToPlay (48000.0, 512);
    r.loadAdmFile (plain);
    r.waitForAdmFile();
    CHECK (r.admDocument() == nullptr && r.admStatus().contains ("axml"));
    mtest::report ("not an ADM file: " + r.admStatus().toStdString(), 0.0);
    r.loadAdmFile (plain.getSiblingFile ("mateo_brak_takiego_pliku.wav"));
    r.waitForAdmFile();
    CHECK (r.admDocument() == nullptr && r.admStatus().isNotEmpty());
    plain.deleteFile();
}
