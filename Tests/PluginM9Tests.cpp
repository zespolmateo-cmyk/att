// Etap M9 plugin-level tests: an instance on an Ambisonics bus (orders 1-3, in == out) - MIX bit for
// bit with the scene analysed, MONITOR decoded to the speakers of a layout or binaurally to headphones
// with the latency reported to the host, an offline export without any listening processing, the
// rotation and the input formats; the test scene only where listening is allowed; the Standalone
// program playing the scene (stereo, binaural); an Ambisonics file read in the background; the
// project remembering every M9 setting.
#include "TestFramework.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/Settings.h"
#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <random>

namespace
{
    constexpr double kPi = 3.141592653589793;
    using mateo::ambi::Norm;

    bool waitFor (const std::function<bool()>& done, int ms)
    {
        const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (ms);
        while (! done() && juce::Time::getMillisecondCounter() < end)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        return done();
    }

    juce::AudioProcessor::BusesLayout layoutOf (const juce::AudioChannelSet& s)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (s);
        l.outputBuses.add (s);
        return l;
    }

    void ambisonicInstance (MateoProcessor& p, int order, int block = 512)
    {
        CHECK (p.setBusesLayout (layoutOf (juce::AudioChannelSet::ambisonic (order))));
        p.setRateAndBufferSizeDetails (48000.0, block);
        p.prepareToPlay (48000.0, block);
        p.rebuildSpatial();
    }

    // a 1 kHz tone (with a little noise) from one direction, encoded in AmbiX (or another format)
    struct Source
    {
        double az = 0.0, el = 0.0, level = 0.1;
        Norm norm = Norm::SN3D;
        long long t = 0;
        std::mt19937 g { 5 };
        void fill (juce::AudioBuffer<float>& b, int order)
        {
            double y[mateo::ambi::kMaxChannels];
            mateo::ambi::sh (order, az, el, norm, y);
            const int K = mateo::ambi::channelsFor (order);
            std::uniform_real_distribution<double> u (-1.0, 1.0);
            for (int i = 0; i < b.getNumSamples(); ++i, ++t)
            {
                const double s = level * (std::sin (2.0 * kPi * 1000.0 * t / 48000.0) + 0.3 * u (g));
                for (int k = 0; k < K; ++k)
                {
                    const int ch = norm == Norm::FuMa ? mateo::ambi::fumaIndexOfAcn (k) : k;
                    b.setSample (ch, i, static_cast<float> (s * y[k]));
                }
            }
        }
    };

    std::vector<double> energy (MateoProcessor& p, juce::AudioBuffer<float>& b, Source& src, int order, int blocks)
    {
        juce::MidiBuffer midi;
        std::vector<double> e (static_cast<size_t> (b.getNumChannels()), 0.0);
        for (int blk = 0; blk < blocks; ++blk)
        {
            src.fill (b, order);
            p.processBlock (b, midi);
            if (blk >= blocks / 2)
                for (int c = 0; c < b.getNumChannels(); ++c)
                    for (int i = 0; i < b.getNumSamples(); ++i) e[static_cast<size_t> (c)] += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
        }
        return e;
    }

    juce::BigInteger channels (int n) { juce::BigInteger b; b.setRange (0, n, true); return b; }
}

MTEST (P9_AmbisonicBuses)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    for (int o = 1; o <= 3; ++o) CHECK (p.checkBusesLayoutSupported (layoutOf (juce::AudioChannelSet::ambisonic (o))));
    CHECK (! p.checkBusesLayoutSupported (layoutOf (juce::AudioChannelSet::ambisonic (4))));
    juce::AudioProcessor::BusesLayout mixed;
    mixed.inputBuses.add (juce::AudioChannelSet::ambisonic (1));
    mixed.outputBuses.add (juce::AudioChannelSet::create7point1point4());
    CHECK (! p.checkBusesLayoutSupported (mixed));
    CHECK (p.checkBusesLayoutSupported (layoutOf (juce::AudioChannelSet::stereo())));
    ambisonicInstance (p, 3);
    CHECK (p.ambisonicBusOrder() == 3 && p.spatialOrder() == 3 && p.numMonitorChannels() == 16);
    CHECK (p.busLayoutName().contains ("AMBISONICS 3"));
    CHECK (p.plannedDecoder() != nullptr && p.plannedQuality() != nullptr && p.binauralDecoder() != nullptr);
    CHECK (p.plannedDecoder()->layoutId == "7.1.4" && p.binauralDecoder()->order == 3);
    ambisonicInstance (p, 1);
    CHECK (p.ambisonicBusOrder() == 1 && p.binauralDecoder()->order == 1 && p.plannedDecoder()->order == 1);
    // a stereo bus: no Ambisonics; the scene of SPATIAL LAB is played at its own order
    CHECK (p.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
    p.prepareToPlay (48000.0, 512);
    p.rebuildSpatial();
    CHECK (p.ambisonicBusOrder() == 0 && p.spatialOrder() == 3);
}

MTEST (P9_MixIsBitExactAndAnalysed)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    ambisonicInstance (p, 3);
    p.monitorState.mode = 0;
    p.monitorState.headphones = true;          // even an instance for headphones leaves MIX alone
    juce::AudioBuffer<float> b (16, 512);
    juce::MidiBuffer midi;
    Source src { 70.0, 20.0, 0.3 };
    bool same = true;
    for (int blk = 0; blk < 40; ++blk)
    {
        src.fill (b, 3);
        juce::AudioBuffer<float> copy (b);
        p.processBlock (b, midi);
        for (int c = 0; c < 16; ++c) same = same && std::memcmp (copy.getReadPointer (c), b.getReadPointer (c), sizeof (float) * 512) == 0;
    }
    CHECK (same && p.getLatencySamples() == 0 && ! p.ambisonicStage().running());
    // double precision too
    juce::AudioBuffer<double> d (16, 512);
    bool sameD = true;
    for (int blk = 0; blk < 5; ++blk)
    {
        for (int c = 0; c < 16; ++c) for (int i = 0; i < 512; ++i) d.setSample (c, i, std::sin (0.001 * (blk * 512 + i) * (c + 1)) * 0.3);
        juce::AudioBuffer<double> copy (d);
        p.processBlock (d, midi);
        for (int c = 0; c < 16; ++c) sameD = sameD && std::memcmp (copy.getReadPointer (c), d.getReadPointer (c), sizeof (double) * 512) == 0;
    }
    CHECK (sameD);
    // the scene went to SPATIAL LAB: the analyzer finds the source
    auto& ring = p.sceneRing();
    CHECK (ring.available() > 4096);
    std::vector<std::vector<float>> f (16, std::vector<float> (static_cast<size_t> (ring.available())));
    std::vector<float*> fp;
    for (auto& v : f) fp.push_back (v.data());
    const int n = ring.pop (fp.data(), static_cast<int> (f[0].size()));
    // the first 40 blocks are the tone; analyse them
    mateo::ambi::SceneAnalyzer an;
    an.prepare (3);
    mateo::ambi::SceneSnapshot snap;
    std::vector<const float*> cp (fp.begin(), fp.end());
    an.analyse (cp.data(), std::min (n, 40 * 512), snap);
    mtest::report ("MIX: the scene analysed, intensity direction az / el [deg]", snap.doaAz);
    mtest::report ("", snap.doaEl);
    CHECK (std::abs (snap.doaAz - 70.0) < 1.0 && std::abs (snap.doaEl - 20.0) < 1.0 && snap.diffuseness < 0.01);
}

MTEST (P9_MonitorDecodesToSpeakers)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    ambisonicInstance (p, 3);
    p.monitorState.mode = 1;
    juce::AudioBuffer<float> b (16, 512);
    // 7.1.4: L R C LFE Lss Pss Lrs Prs Ltf Ptf Ltr Ptr; a source at Lss (90 deg) plays from channel 4
    Source src { 90.0, 0.0, 0.1 };
    auto e = energy (p, b, src, 3, 60);
    size_t best = 0;
    double total = 0.0;
    for (size_t c = 0; c < e.size(); ++c) { total += e[c]; if (e[c] > e[best]) best = c; }
    mtest::report ("MONITOR 7.1.4, source at 90 deg: energy share of Lss (channel 5)", e[4] / total);
    CHECK (best == 4 && e[4] / total > 0.5);
    CHECK (e[3] == 0.0 && e[12] == 0.0 && e[13] == 0.0 && e[14] == 0.0 && e[15] == 0.0);
    CHECK (p.ambisonicStage().running() && p.spatialTargetNow() == 0 && p.getLatencySamples() == 0);
    // a height source goes to the height speakers
    src.az = -135.0;
    src.el = 45.0;
    e = energy (p, b, src, 3, 60);
    best = 0;
    for (size_t c = 0; c < e.size(); ++c) if (e[c] > e[best]) best = c;
    CHECK (best == 11);
    // turning the scene: yaw 90 moves a source from the front to the left side
    auto o = p.spatialOptions();
    o.yaw = 90.0;
    p.setSpatialOptions (o);
    src.az = 0.0;
    src.el = 0.0;
    e = energy (p, b, src, 3, 60);
    best = 0;
    for (size_t c = 0; c < e.size(); ++c) if (e[c] > e[best]) best = c;
    CHECK (best == 4);
    // FuMa input: the same speakers as AmbiX
    o.yaw = 0.0;
    o.format = 2;
    p.setSpatialOptions (o);
    Source fuma { -30.0, 0.0, 0.1, Norm::FuMa };
    e = energy (p, b, fuma, 3, 60);
    best = 0;
    for (size_t c = 0; c < e.size(); ++c) if (e[c] > e[best]) best = c;
    CHECK (best == 1);
    // another layout: 5.1, the rest of the bus silent
    o.format = 0;
    o.layout = "5.1";
    p.setSpatialOptions (o);
    CHECK (p.plannedDecoder()->layoutId == "5.1");
    Source back { 110.0, 0.0, 0.1 };
    e = energy (p, b, back, 3, 60);
    best = 0;
    for (size_t c = 0; c < e.size(); ++c) if (e[c] > e[best]) best = c;
    double rest = 0.0;
    for (size_t c = 6; c < e.size(); ++c) rest += e[c];
    CHECK (best == 4 && rest == 0.0);
}

MTEST (P9_HeadphonesBinauralWithLatency)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    ambisonicInstance (p, 3);
    p.monitorState.mode = 1;
    p.monitorState.headphones = true;
    juce::AudioBuffer<float> b (16, 512);
    Source src { 90.0, 0.0, 0.05 };
    auto e = energy (p, b, src, 3, 40);
    const int part = mateo::monitor::AmbisonicStage::partition (48000.0);
    CHECK (waitFor ([&] { return p.getLatencySamples() == part; }, 3000));
    mtest::report ("headphones: latency reported [samples]", p.getLatencySamples());
    e = energy (p, b, src, 3, 60);
    mtest::report ("binaural, source at 90 deg: L / P energy [dB]", 10.0 * std::log10 (e[0] / e[1]));
    CHECK (e[0] > 2.0 * e[1] && p.spatialTargetNow() == 1);         // the head shadow of the model at 1 kHz: ~5 dB
    double rest = 0.0;
    for (size_t c = 2; c < e.size(); ++c) rest += e[c];
    CHECK (rest == 0.0);
    // an offline export: nothing of the listening, the scene delayed by the reported latency
    p.setNonRealtime (true);
    juce::AudioBuffer<float> x (16, 512);
    juce::MidiBuffer midi;
    std::vector<float> in, out;
    for (int blk = 0; blk < 12; ++blk)
    {
        src.fill (x, 3);
        for (int i = 0; i < 512; ++i) in.push_back (x.getSample (5, i));
        p.processBlock (x, midi);
        for (int i = 0; i < 512; ++i) out.push_back (x.getSample (5, i));
    }
    bool delayed = true;
    for (size_t i = 4 * 512; i < out.size(); ++i) delayed = delayed && out[i] == in[i - static_cast<size_t> (part)];
    CHECK (delayed && ! p.ambisonicStage().running() && p.getLatencySamples() == part);
    p.setNonRealtime (false);
}

MTEST (P9_TestSceneOnlyWhereListeningIsAllowed)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    ambisonicInstance (p, 3);
    p.monitorState.mode = 0;
    auto o = p.spatialOptions();
    o.sceneKind = 0;
    o.sceneAz = -90.0;
    o.sceneEl = 0.0;
    p.setSpatialOptions (o);
    p.sceneAudition = true;
    juce::AudioBuffer<float> b (16, 512);
    juce::MidiBuffer midi;
    double peak = 0.0;
    for (int blk = 0; blk < 20; ++blk)
    {
        b.clear();
        p.processBlock (b, midi);
        for (int c = 0; c < 16; ++c) peak = std::max (peak, static_cast<double> (b.getMagnitude (c, 0, 512)));
    }
    CHECK (peak == 0.0);                   // MIX: the input (silence) stays
    p.monitorState.mode = 1;
    std::vector<double> e (16, 0.0);
    for (int blk = 0; blk < 60; ++blk)
    {
        b.clear();
        p.processBlock (b, midi);
        if (blk > 30) for (int c = 0; c < 16; ++c) for (int i = 0; i < 512; ++i) e[static_cast<size_t> (c)] += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
    }
    size_t best = 0;
    for (size_t c = 0; c < e.size(); ++c) if (e[c] > e[best]) best = c;
    CHECK (best == 5);                     // Pss, -90 deg
    p.sceneAudition = false;
}

MTEST (P9_StandaloneProgramPlaysTheScene)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setSpeakerRoutingForTesting (channels (8));
    p.setInputsForTesting (channels (2));
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::discreteChannels (2));
    l.outputBuses.add (juce::AudioChannelSet::discreteChannels (8));
    CHECK (p.setBusesLayout (l));
    auto& s = p.acousticSession();
    s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, false, true } };
    s.micChannel = -1;
    s.phonesOut = 4;
    p.monitorState.mode = 1;
    p.setRateAndBufferSizeDetails (48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    p.refreshSpeakerRouting();
    p.rebuildSpatial();
    auto o = p.spatialOptions();
    o.sceneKind = 0;
    o.sceneAz = 90.0;
    o.sceneOrder = 1;
    p.setSpatialOptions (o);
    CHECK (p.spatialOrder() == 1 && p.plannedDecoder()->order == 1 && p.binauralDecoder()->order == 1);
    p.sceneAudition = true;
    juce::AudioBuffer<float> b (8, 256);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks)
    {
        std::vector<double> e (8, 0.0);
        for (int blk = 0; blk < blocks; ++blk)
        {
            b.clear();
            p.processBlock (b, midi);
            if (blk > blocks / 2) for (int c = 0; c < 8; ++c) for (int i = 0; i < 256; ++i) e[static_cast<size_t> (c)] += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
        }
        return e;
    };
    // speakers: stereo of two cardioids, the left one louder for a source at the left
    auto e = run (120);
    mtest::report ("Standalone, scene at 90 deg on speakers: L / P [dB]", 10.0 * std::log10 (e[0] / std::max (1e-30, e[1])));
    CHECK (e[0] > 10.0 * e[1] && e[0] > 0.0 && p.spatialTargetNow() == 2);
    // headphones (outputs 5 / 6): binaurally
    p.monitorState.headphones = true;
    p.refreshSpeakerRouting();
    e = run (120);
    mtest::report ("Standalone, scene at 90 deg on headphones: L / P [dB]", 10.0 * std::log10 (e[4] / std::max (1e-30, e[5])));
    CHECK (e[4] > 2.0 * e[5] && e[0] == 0.0 && p.spatialTargetNow() == 1);
    // the scene off: the program is the input again (silence here)
    p.sceneAudition = false;
    e = run (40);
    CHECK (e[4] == 0.0 && e[5] == 0.0);
    p.monitorState.headphones = false;
}

MTEST (P9_AmbisonicsFileAndState)
{
    // a first-order AmbiX file at 44.1 kHz with a source at -90 degrees (right)
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_m9_test");
    dir.createDirectory();
    const auto wav = dir.getChildFile ("scena_ambix.wav");
    {
        wav.deleteFile();
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::OutputStream> os (wav.createOutputStream().release());
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 44100.0, 4, 24, {}, 0));
        CHECK (w != nullptr);
        if (w != nullptr)
        {
            os.release();
            juce::AudioBuffer<float> b (4, 44100);
            double y[4];
            mateo::ambi::sh (1, -90.0, 0.0, Norm::SN3D, y);
            for (int i = 0; i < 44100; ++i)
                for (int k = 0; k < 4; ++k) b.setSample (k, i, static_cast<float> (0.2 * std::sin (2.0 * kPi * 500.0 * i / 44100.0) * y[k]));
            w->writeFromAudioSampleBuffer (b, 0, 44100);
        }
    }
    const auto bad = dir.getChildFile ("trzy_kanaly.wav");
    {
        bad.deleteFile();
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::OutputStream> os (bad.createOutputStream().release());
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 48000.0, 3, 16, {}, 0));
        if (w != nullptr)
        {
            os.release();
            juce::AudioBuffer<float> b (3, 4800);
            b.clear();
            w->writeFromAudioSampleBuffer (b, 0, 4800);
        }
    }
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    CHECK (p.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    p.rebuildSpatial();
    p.loadSceneFile (bad);
    p.waitForSceneFile();
    mtest::report ("refused file: " + p.sceneFileStatus().toStdString(), 0.0);
    CHECK (p.sceneFileInfo() == nullptr && p.sceneFileStatus().contains ("3"));
    auto o = p.spatialOptions();
    o.sceneSource = 1;
    o.sceneOrder = 3;
    p.setSpatialOptions (o);
    p.loadSceneFile (wav);
    p.waitForSceneFile();
    const auto* f = p.sceneFileInfo();
    CHECK (f != nullptr);
    if (f == nullptr) return;
    mtest::report ("file read: " + p.sceneFileStatus().toStdString(), f->seconds());
    CHECK (f->order == 1 && f->ch.size() == 4 && std::abs (static_cast<double> (f->ch[0].size()) - 48000.0) < 2.0);
    CHECK (p.spatialOrder() == 1 && p.binauralDecoder()->order == 1);     // the decoders follow the file
    // a stereo instance in MONITOR plays it: the source is at the right
    p.monitorState.mode = 1;
    p.sceneAudition = true;
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer midi;
    double el = 0.0, er = 0.0;
    for (int blk = 0; blk < 80; ++blk)
    {
        b.clear();
        p.processBlock (b, midi);
        if (blk > 20) for (int i = 0; i < 512; ++i) { el += b.getSample (0, i) * b.getSample (0, i); er += b.getSample (1, i) * b.getSample (1, i); }
    }
    mtest::report ("file at -90 deg, stereo instance: P / L [dB]", 10.0 * std::log10 (er / std::max (1e-30, el)));
    CHECK (er > 10.0 * el && p.sceneFilePosition() > 0.0);
    p.sceneAudition = false;

    // the project remembers every setting of SPATIAL LAB and the file
    o = p.spatialOptions();
    o.format = 2;
    o.layout = "9.1.6";
    o.method = 1;
    o.maxRe = false;
    o.magLs = false;
    o.yaw = 33.0;
    o.pitch = -12.0;
    o.roll = 7.0;
    o.sceneKind = 2;
    o.sceneAz = -45.0;
    o.sceneEl = 15.0;
    o.sceneLevelDb = -26.0;
    o.fileFormat = 0;
    p.setSpatialOptions (o);
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& q = *qHeap;
    CHECK (q.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
    q.setRateAndBufferSizeDetails (48000.0, 512);
    q.prepareToPlay (48000.0, 512);
    q.setStateInformation (mb.getData(), static_cast<int> (mb.getSize()));
    q.waitForSceneFile();
    const auto r = q.spatialOptions();
    CHECK (r.format == 2 && r.layout == "9.1.6" && r.method == 1 && ! r.maxRe && ! r.magLs);
    CHECK (r.yaw == 33.0 && r.pitch == -12.0 && r.roll == 7.0 && r.sceneKind == 2 && r.sceneAz == -45.0 && r.sceneEl == 15.0 && r.sceneLevelDb == -26.0);
    CHECK (r.sceneSource == 1 && q.sceneFilePath() == wav && q.sceneFileInfo() != nullptr);
    CHECK (q.plannedDecoder() != nullptr && q.plannedDecoder()->layoutId == "9.1.6" && q.plannedDecoder()->method == mateo::ambi::Method::ModeMatching);
    CHECK (! q.sceneAudition.load());       // listening to a scene is never restored by itself
    q.clearSceneFile();
    CHECK (q.sceneFileInfo() == nullptr && q.spatialOrder() == 3);
    dir.deleteRecursively();
}
