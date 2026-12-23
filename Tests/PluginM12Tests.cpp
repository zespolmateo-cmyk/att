// Etap M12 - the final system tests of the whole plugin.
//   * every configuration (DAW stereo, DAW 7.1.4 with a profile and bass management, DAW Ambisonics 3rd
//     order, Standalone L / P / SUB, Standalone through the whole 7.1.4 system with an ADM programme)
//     x sample rates 44.1 / 48 / 96 kHz x block sizes (32, 480, 2048 and randomly changing sizes), with
//     the modes switched while audio runs: MIX, MONITOR, correction (NAGRANIE / MIKS, both phase
//     modes), headphones with the virtual control room, translation presets, analog in MONITOR,
//     the scene of SPATIAL LAB: every output finite and bounded, no allocation in processBlock;
//   * afterwards MIX is bit for bit the MIX of a fresh instance (nothing of the monitoring stays behind);
//   * random automation of every parameter of the analog machine for 30 s of audio;
//   * the latency told to the host is the latency of the signal;
//   * the whole state of a configured instance survives saving and reading;
//   * a table of the processor cost in the configurations above.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/CorrectionProfiles.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <new>
#include <random>
#include <thread>

// the allocation counter of the plugin test program: counted only on the thread that set gPluginCount
// (the reader threads of the ADM stream and the plan builders allocate freely on their own threads)
std::atomic<long> gPluginAllocs { 0 };
thread_local bool gPluginCount = false;
void* operator new (std::size_t n)
{
    if (gPluginCount) gPluginAllocs.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (n > 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return operator new (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept
{
    if (gPluginCount) gPluginAllocs.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (n > 0 ? n : 1);
}
void* operator new[] (std::size_t n, const std::nothrow_t& t) noexcept { return operator new (n, t); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }

namespace
{
    enum class Kind { DawStereo, Daw714, DawAmbisonics, StandaloneLP, StandaloneSystem };
    const char* kindName (Kind k)
    {
        switch (k)
        {
            case Kind::DawStereo: return "DAW stereo";
            case Kind::Daw714: return "DAW 7.1.4";
            case Kind::DawAmbisonics: return "DAW Ambisonics 3";
            case Kind::StandaloneLP: return "Standalone L/P/SUB";
            default: return "Standalone system 7.1.4 + ADM";
        }
    }

    juce::BigInteger range (int n) { juce::BigInteger b; b.setRange (0, n, true); return b; }

    juce::File admScene()
    {
        static const juce::File f = [] {
            auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_m12_scena_adm.wav");
            auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
            auto& p = *pHeap;
            juce::String err;
            p.writeAdmTestScene (file, err);
            return file;
        }();
        return f;
    }

    mateo::monitor::CorrectionProfile profileFor (const std::vector<std::pair<std::string, bool>>& speakers, bool placed)
    {
        mateo::monitor::CorrectionProfile p;
        p.name = "System M12";
        int k = 0;
        for (const auto& s : speakers)
        {
            mateo::monitor::CorrectionProfile::Channel c;
            c.speaker = s.first;
            c.role = mateo::monitor::roleForSpeaker (s.first, s.second);
            c.gainDb = -0.4 * k;
            c.delayMs = 0.3 * k;
            c.bands = { { 0, 120.0 + 10.0 * k, 4.0, -6.0 }, { 1, 300.0, 0.7, 2.0 }, { 0, 4000.0, 2.0, -3.0 } };
            if (placed && ! s.second)
            {
                const auto* l = mateo::ambi::findLayout ("7.1.4");
                for (const auto& sp : l->speakers) if (sp.name == s.first) { c.placed = true; c.az = sp.az; c.el = sp.el; }
            }
            p.channels.push_back (c);
            ++k;
        }
        std::string err;
        CHECK (p.validate (err));
        return p;
    }

    // one configured instance; the buffer it is fed with
    struct Rig
    {
        Kind kind;
        std::unique_ptr<MateoProcessor> p;
        int channels = 2;
    };

    // a DAW transport that is playing from the start: the analog machine recalls its noise and drift
    struct PlayingFromZero : public juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (true);
            p.setTimeInSamples (0);
            p.setTimeInSeconds (0.0);
            return p;
        }
    };

    Rig makeRig (Kind kind, double fs, int block)
    {
        Rig r;
        r.kind = kind;
        r.p = std::make_unique<MateoProcessor>();
        auto& p = *r.p;
        juce::AudioProcessor::BusesLayout l;
        switch (kind)
        {
            case Kind::DawStereo: r.channels = 2; break;
            case Kind::Daw714:
                l.inputBuses.add (juce::AudioChannelSet::create7point1point4());
                l.outputBuses.add (juce::AudioChannelSet::create7point1point4());
                CHECK (p.setBusesLayout (l));
                r.channels = 12;
                break;
            case Kind::DawAmbisonics:
                l.inputBuses.add (juce::AudioChannelSet::ambisonic (3));
                l.outputBuses.add (juce::AudioChannelSet::ambisonic (3));
                CHECK (p.setBusesLayout (l));
                r.channels = 16;
                break;
            case Kind::StandaloneLP:
            {
                p.setSpeakerRoutingForTesting (range (8));
                p.setInputsForTesting (range (2));
                auto& s = p.acousticSession();
                s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, true, true } };
                s.micChannel = 7;
                s.phonesOut = 4;
                s.immersive.playThrough = false;
                r.channels = 8;
                break;
            }
            case Kind::StandaloneSystem:
            {
                p.setSpeakerRoutingForTesting (range (16));
                p.setInputsForTesting (range (2));
                auto& s = p.acousticSession();
                s.immersive = mateo::ImmersiveSystem {};
                s.immersive.setLayout ("7.1.4", false);
                for (size_t k = 0; k < s.immersive.speakers.size(); ++k) s.immersive.speakers[k].outChannel = static_cast<int> (k) + 2;
                s.immersive.playThrough = true;
                s.micChannel = 15;
                s.phonesOut = 14;
                r.channels = 16;
                break;
            }
        }
        p.setRateAndBufferSizeDetails (fs, block);
        p.prepareToPlay (fs, block);
        if (kind == Kind::StandaloneLP || kind == Kind::StandaloneSystem) p.refreshSpeakerRouting();
        // a correction profile for the speakers of the configuration
        if (kind == Kind::Daw714 || kind == Kind::StandaloneSystem)
        {
            std::vector<std::pair<std::string, bool>> sp;
            for (const auto& s : mateo::ambi::findLayout ("7.1.4")->speakers) sp.emplace_back (s.name, s.lfe);
            p.useCorrectionProfile (profileFor (sp, true));
        }
        else if (kind != Kind::DawAmbisonics) p.useCorrectionProfile (profileFor ({ { "L", false }, { "P", false }, { "SUB", true } }, false));
        if (kind == Kind::StandaloneSystem)
        {
            p.rebuildSpatial();
            p.loadAdmFile (admScene());
            p.waitForAdmFile();
        }
        return r;
    }

    struct RunResult { bool finite = true; double peak = 0.0; long allocs = 0; int blocks = 0; };

    // noise in, modes switched by the message thread between blocks; allocations counted in processBlock only
    RunResult run (Rig& r, double fs, int maxBlock, bool varying, int seconds, uint32_t seed)
    {
        auto& p = *r.p;
        std::mt19937 g (seed);
        std::uniform_real_distribution<float> u (-0.25f, 0.25f);
        std::uniform_int_distribution<int> sizes (1, maxBlock);
        juce::AudioBuffer<float> b (r.channels, maxBlock);
        juce::MidiBuffer midi;
        RunResult res;
        const auto total = static_cast<int64_t> (seconds * fs);
        int64_t done = 0;
        int step = 0;
        while (done < total)
        {
            // every ~0.25 s the next state of the sequence
            if (done >= static_cast<int64_t> (step) * static_cast<int64_t> (fs / 4.0))
            {
                const int s = step++ % 12;
                p.monitorState.mode = s == 0 || s == 11 ? 0 : 1;
                p.monitorState.roomCorrection = s >= 2 && s <= 6;
                p.monitorState.mixingWork = s == 4 || s == 5;
                if (s == 4) p.setPhaseMode (1);
                if (s == 5) p.setPhaseMode (2);
                p.monitorState.bassManagement = s >= 3 && s <= 6;
                p.monitorState.correctionCompare = s == 6;
                p.monitorState.headphones = s == 7 || s == 8;
                p.monitorState.virtualRoom = s == 8;
                p.monitorState.headphoneEq = s == 8;
                p.monitorState.translation = s == 9 ? 3 : 0;
                p.monitorState.analogInMonitor = s == 10;
                if (r.kind == Kind::StandaloneLP || r.kind == Kind::StandaloneSystem) p.refreshSpeakerRouting();
                // the scene of SPATIAL LAB (and the ADM programme) where it can play
                if (r.kind == Kind::DawAmbisonics || r.kind == Kind::StandaloneSystem || r.kind == Kind::StandaloneLP)
                {
                    auto o = p.spatialOptions();
                    o.sceneSource = r.kind == Kind::StandaloneSystem && (s % 2 == 0) ? 2 : 0;
                    p.setSpatialOptions (o);
                    p.sceneAudition = s >= 7 && s <= 10;
                }
                juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            }
            const int n = static_cast<int> (std::min<int64_t> (total - done, varying ? sizes (g) : maxBlock));
            b.setSize (r.channels, n, false, false, true);
            for (int c = 0; c < r.channels; ++c)
                for (int i = 0; i < n; ++i) b.setSample (c, i, c < 2 || r.kind == Kind::Daw714 || r.kind == Kind::DawAmbisonics ? u (g) : 0.0f);
            gPluginCount = true;
            p.processBlock (b, midi);
            gPluginCount = false;
            for (int c = 0; c < r.channels; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float v = b.getSample (c, i);
                    if (! std::isfinite (v)) res.finite = false;
                    res.peak = std::max (res.peak, static_cast<double> (std::abs (v)));
                }
            done += n;
            ++res.blocks;
        }
        res.allocs = gPluginAllocs.exchange (0);
        return res;
    }
}

MTEST (P12_EveryConfigurationRateAndBlockSize)
{
    admScene();
    gPluginAllocs = 0;
    int runs = 0, bad = 0;
    long allocs = 0;
    double worstPeak = 0.0;
    for (Kind k : { Kind::DawStereo, Kind::Daw714, Kind::DawAmbisonics, Kind::StandaloneLP, Kind::StandaloneSystem })
        for (double fs : { 44100.0, 48000.0, 96000.0 })
            for (int block : { 32, 480, 2048, -512 })
            {
                const bool varying = block < 0;
                const int maxBlock = varying ? -block : block;
                auto rig = makeRig (k, fs, maxBlock);
                // warm up: the first blocks after preparing may build caches on the message thread
                run (rig, fs, maxBlock, false, 1, 1);
                const auto r = run (rig, fs, maxBlock, varying, 3, static_cast<uint32_t> (runs + 7));
                ++runs;
                const bool ok = r.finite && r.peak < 8.0 && r.allocs == 0;
                if (! ok)
                {
                    ++bad;
                    mtest::report (std::string ("   FAILED: ") + kindName (k) + " " + std::to_string (static_cast<int> (fs)) + " Hz block " + std::to_string (block)
                                   + (r.finite ? "" : " NaN/Inf") + " peak " + std::to_string (r.peak) + " allocations " + std::to_string (r.allocs), 0.0);
                }
                allocs += r.allocs;
                worstPeak = std::max (worstPeak, r.peak);
                rig.p->clearAdmFile();
            }
    mtest::report ("system: configurations x rates x block sizes run (each 3 s, 12 mode states)", runs);
    mtest::report ("   with NaN/Inf, a peak over +18 dBFS or an allocation in processBlock", bad);
    mtest::report ("   allocations in processBlock, all runs", static_cast<double> (allocs));
    mtest::report ("   largest output peak [dBFS]", 20.0 * std::log10 (std::max (1e-12, worstPeak)));
    CHECK (runs == 60 && bad == 0);
}

MTEST (P12_MixIsTheMixOfAFreshInstance)
{
    // an instance that went through every mode, then MIX again, against a new one: the same samples once
    // the transport starts (Analog Recall restarts noise and drift as in every DAW playback)
    PlayingFromZero transport;
    for (Kind k : { Kind::DawStereo, Kind::Daw714, Kind::StandaloneLP })
    {
        auto used = makeRig (k, 48000.0, 512);
        run (used, 48000.0, 512, true, 3, 99);
        auto fresh = makeRig (k, 48000.0, 512);
        for (auto* p : { used.p.get(), fresh.p.get() })
        {
            p->monitorState.mode = 0;
            p->monitorState.headphones = false;
            p->monitorState.virtualRoom = false;
            p->monitorState.headphoneEq = false;
            p->monitorState.roomCorrection = false;
            p->monitorState.mixingWork = false;
            p->monitorState.bassManagement = false;
            p->monitorState.correctionCompare = false;
            p->monitorState.translation = 0;
            p->monitorState.analogInMonitor = false;
            p->sceneAudition = false;
            if (k == Kind::StandaloneLP) p->refreshSpeakerRouting();
            p->prepareToPlay (48000.0, 512);              // a new transport start: the analog engine from zero
            p->setPlayHead (&transport);
        }
        juce::Random rnd (5);
        juce::AudioBuffer<float> a (used.channels, 512), b (used.channels, 512);
        juce::MidiBuffer midi;
        bool same = true;
        for (int blk = 0; blk < 200; ++blk)
        {
            for (int c = 0; c < used.channels; ++c)
                for (int i = 0; i < 512; ++i) { const float v = (rnd.nextFloat() - 0.5f) * 0.5f; a.setSample (c, i, c < 2 ? v : 0.0f); b.setSample (c, i, c < 2 ? v : 0.0f); }
            used.p->processBlock (a, midi);
            fresh.p->processBlock (b, midi);
            for (int c = 0; c < used.channels; ++c) same = same && std::memcmp (a.getReadPointer (c), b.getReadPointer (c), 512 * sizeof (float)) == 0;
        }
        mtest::report (std::string ("MIX after every mode = MIX of a fresh instance (bit for bit): ") + kindName (k), same ? 1.0 : 0.0);
        CHECK (same);
        used.p->setPlayHead (nullptr);
        fresh.p->setPlayHead (nullptr);
    }
}

MTEST (P12_RandomAutomationOfEveryParameter)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setRateAndBufferSizeDetails (48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    std::mt19937 g (2026);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const auto params = p.getParameters();
    juce::AudioBuffer<float> b (2, 256);
    juce::MidiBuffer midi;
    bool finite = true;
    double peak = 0.0;
    int changes = 0;
    const int blocks = static_cast<int> (30.0 * 48000.0 / 256.0);
    for (int blk = 0; blk < blocks; ++blk)
    {
        for (int k = 0; k < 3; ++k)
        {
            auto* prm = params[static_cast<int> (g() % static_cast<uint32_t> (params.size()))];
            prm->setValueNotifyingHost (u (g));
            ++changes;
        }
        if (blk % 500 == 0) p.monitorState.mode = (blk / 500) % 2;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i) b.setSample (c, i, static_cast<float> (0.3 * std::sin (2.0 * 3.141592653589793 * (110.0 + 300.0 * c) * (blk * 256 + i) / 48000.0)));
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
            {
                const float v = b.getSample (c, i);
                finite = finite && std::isfinite (v);
                peak = std::max (peak, static_cast<double> (std::abs (v)));
            }
        if (blk % 50 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    mtest::report ("random automation: parameters " + std::to_string (params.size()) + ", changes in 30 s", changes);
    mtest::report ("   largest peak [dBFS]", 20.0 * std::log10 (std::max (1e-12, peak)));
    CHECK (finite && peak < 64.0);
}

MTEST (P12_LatencyToldIsTheLatencyHeard)
{
    // MONITOR, flat correction (no EQ, no gain, no delay) in MIKS: an impulse comes out exactly after the
    // latency told to the host, in both phase modes
    for (int phase : { 1, 2 })
    {
        auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
        auto& p = *pHeap;
        p.setRateAndBufferSizeDetails (48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        mateo::monitor::CorrectionProfile flat;
        flat.name = "Płaski";
        for (const char* s : { "L", "P" })
        {
            mateo::monitor::CorrectionProfile::Channel c;
            c.speaker = s;
            c.role = mateo::monitor::roleForSpeaker (s, false);
            flat.channels.push_back (c);
        }
        p.useCorrectionProfile (flat);
        p.setPhaseMode (phase);
        p.monitorState.mode = 1;
        p.monitorState.roomCorrection = true;
        p.monitorState.mixingWork = true;
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        for (int blk = 0; blk < 40; ++blk) { b.clear(); p.processBlock (b, midi); juce::MessageManager::getInstance()->runDispatchLoopUntil (1); }
        const int told = p.getLatencySamples();
        int at = -1;
        double best = 0.0;
        for (int blk = 0; blk < 40; ++blk)
        {
            b.clear();
            if (blk == 0) { b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); }
            p.processBlock (b, midi);
            for (int i = 0; i < 512; ++i)
                if (std::abs (b.getSample (0, i)) > best) { best = std::abs (b.getSample (0, i)); at = blk * 512 + i; }
        }
        mtest::report (std::string ("latency told / impulse peak [samples], ") + (phase == 1 ? "mixed phase" : "linear phase"), told);
        mtest::report ("", at);
        CHECK (told > 0 && std::abs (at - told) <= 1);
    }
}

MTEST (P12_WholeStateSurvives)
{
    juce::MemoryBlock first, second;
    {
        auto rig = makeRig (Kind::StandaloneSystem, 48000.0, 512);
        auto& p = *rig.p;
        // the profile kept in the profile folder: a project refers to it by name
        std::vector<std::pair<std::string, bool>> sp;
        for (const auto& s : mateo::ambi::findLayout ("7.1.4")->speakers) sp.emplace_back (s.name, s.lfe);
        CHECK (mateo::CorrectionProfiles::save (profileFor (sp, true)).isEmpty());
        juce::String err;
        CHECK (p.useCorrectionProfile ("System M12", err));
        p.monitorState.mode = 1;
        p.monitorState.roomCorrection = true;
        p.monitorState.mixingWork = true;
        p.monitorState.bassManagement = true;
        p.monitorState.crossoverHz = 100;
        p.monitorState.lfePlus10 = true;
        p.monitorState.translation = 4;
        p.monitorState.analogInMonitor = true;
        p.monitorState.headphoneEq = true;
        auto o = p.spatialOptions();
        o.layout = "zmierzony";
        o.sceneSource = 2;
        o.sceneAz = 75.0;
        o.sceneEl = 20.0;
        o.admDirect = false;
        o.admLoop = false;
        o.yaw = 30.0;
        p.setSpatialOptions (o);
        for (auto* prm : p.getParameters()) prm->setValueNotifyingHost (0.37f);
        p.getStateInformation (first);
    }
    {
        auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
        auto& q = *qHeap;
        q.prepareToPlay (48000.0, 512);
        q.setStateInformation (first.getData(), static_cast<int> (first.getSize()));
        q.waitForAdmFile();
        q.getStateInformation (second);
        const auto x1 = juce::AudioProcessor::getXmlFromBinary (first.getData(), static_cast<int> (first.getSize()));
        const auto x2 = juce::AudioProcessor::getXmlFromBinary (second.getData(), static_cast<int> (second.getSize()));
        CHECK (x1 != nullptr && x2 != nullptr);
        if (x1 == nullptr || x2 == nullptr) return;
        const bool same = x1->isEquivalentTo (x2.get(), false);
        if (! same)
        {
            // which part differs (for the report)
            for (auto* c : x1->getChildIterator())
            {
                const auto* d = x2->getChildByName (c->getTagName());
                if (d == nullptr || ! c->isEquivalentTo (d, false)) mtest::report ("   differs: <" + c->getTagName().toStdString() + ">", 0.0);
            }
        }
        mtest::report ("whole state: saved, read into a new instance, saved again - identical", same ? 1.0 : 0.0);
        CHECK (same);
        const auto o = q.spatialOptions();
        CHECK (o.layout == "zmierzony" && o.sceneSource == 2 && ! o.admDirect && ! o.admLoop && std::abs (o.yaw - 30.0) < 1e-9);
        CHECK (q.monitorState.crossoverHz.load() == 100 && q.monitorState.translation.load() == 4 && q.monitorState.lfePlus10.load());
        CHECK (q.correctionProfileName() == "System M12" && q.hasSystemLayout());
        CHECK (q.admDocument() != nullptr);
    }
}

MTEST (P12_CostTable)
{
    struct Case { Kind k; const char* what; int mode; bool corr, fir, phones, scene, bass; };
    const Case cases[] = {
        { Kind::DawStereo, "DAW stereo, MIX (analog machine, defaults)", 0, false, false, false, false, false },
        { Kind::DawStereo, "DAW stereo, MONITOR + correction MIKS (FIR)", 1, true, true, false, false, false },
        { Kind::DawStereo, "DAW stereo, MONITOR, headphones + virtual room", 1, false, false, true, false, false },
        { Kind::Daw714, "DAW 7.1.4, MONITOR + correction MIKS + bass management", 1, true, true, false, false, true },
        { Kind::DawAmbisonics, "DAW Ambisonics 3, scene -> headphones (MagLS)", 1, false, false, true, true, false },
        { Kind::StandaloneLP, "Standalone L/P/SUB, correction MIKS + bass management", 1, true, true, false, false, true },
        { Kind::StandaloneSystem, "Standalone 7.1.4 system, ADM straight + correction MIKS", 1, true, true, false, true, true } };
    for (const auto& c : cases)
    {
        auto rig = makeRig (c.k, 48000.0, 512);
        auto& p = *rig.p;
        p.monitorState.mode = c.mode;
        p.monitorState.roomCorrection = c.corr;
        p.monitorState.mixingWork = c.fir;
        p.monitorState.headphones = c.phones;
        p.monitorState.virtualRoom = c.phones && c.k == Kind::DawStereo;
        p.monitorState.bassManagement = c.bass;
        if (c.k == Kind::StandaloneLP || c.k == Kind::StandaloneSystem) p.refreshSpeakerRouting();
        auto o = p.spatialOptions();
        o.sceneSource = c.k == Kind::StandaloneSystem ? 2 : 0;
        p.setSpatialOptions (o);
        p.sceneAudition = c.scene;
        juce::AudioBuffer<float> b (rig.channels, 512);
        juce::MidiBuffer midi;
        juce::Random rnd (1);
        for (int blk = 0; blk < 60; ++blk) { for (int ch = 0; ch < rig.channels; ++ch) for (int i = 0; i < 512; ++i) b.setSample (ch, i, (rnd.nextFloat() - 0.5f) * 0.2f); p.processBlock (b, midi); juce::MessageManager::getInstance()->runDispatchLoopUntil (1); }
        const int blocks = static_cast<int> (10.0 * 48000.0 / 512.0);
        double ms = 0.0;
        for (int blk = 0; blk < blocks; ++blk)
        {
            for (int ch = 0; ch < rig.channels; ++ch) for (int i = 0; i < 512; ++i) b.setSample (ch, i, (rnd.nextFloat() - 0.5f) * 0.2f);
            const auto t0 = std::chrono::steady_clock::now();
            p.processBlock (b, midi);
            ms += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            if (c.k == Kind::StandaloneSystem) std::this_thread::sleep_for (std::chrono::microseconds (200));     // the reader thread keeps up
        }
        mtest::report (std::string ("cost, 48 kHz / 512: ") + c.what + " [% of one core]", 100.0 * ms / 10000.0);
        rig.p->clearAdmFile();
    }
    CHECK (true);
}

