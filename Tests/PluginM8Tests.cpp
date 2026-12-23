// Etap M8 plugin-level tests: the program of the Standalone program - a pair of inputs of the interface
// (TotalMix Loopback) with the microphone input refused, and the sound of Windows through AsyncSource
// (simulated capture with its own clock on the time line of the audio blocks) - the choice remembered
// in the shared settings; listening profiles: capture, save, list, load, export / import, refused files,
// factory presets, applying them (what changes, what an instance in a DAW keeps, missing profiles).
#include "TestFramework.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/ListeningProfiles.h"
#include "../Source/Plugin/Settings.h"
#include "../Source/Plugin/HeadphoneProfiles.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
    constexpr double kPi = 3.141592653589793;

    mateo::monitor::CorrectionProfile simpleProfile (const std::string& name)
    {
        mateo::monitor::CorrectionProfile p;
        p.name = name;
        p.target = "test";
        mateo::monitor::CorrectionProfile::Channel l;
        l.speaker = "L";
        l.role = mateo::monitor::ChannelRole::Left;
        l.bands = { { 0, 50.0, 5.0, -6.0 } };
        l.gainDb = -2.0;
        p.channels.push_back (l);
        p.bypassMatchDb = -2.0;
        return p;
    }

    // the simulated time of the audio blocks of the Standalone
    double gTime = 0.0;
    double testClock() { return gTime; }

    juce::BigInteger channels (int n) { juce::BigInteger b; b.setRange (0, n, true); return b; }

    void standalone (MateoProcessor& p, int outs, int ins, int block)
    {
        p.setSpeakerRoutingForTesting (channels (outs));
        p.setInputsForTesting (channels (ins));
        // like the Standalone player: the processor gets every active channel of the device
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (juce::AudioChannelSet::discreteChannels (ins));
        l.outputBuses.add (juce::AudioChannelSet::discreteChannels (outs));
        CHECK (p.setBusesLayout (l));
        auto& s = p.acousticSession();
        s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, false, true } };
        s.micChannel = 2;
        p.monitorState.mode = 1;
        p.setRateAndBufferSizeDetails (48000.0, block);
        p.prepareToPlay (48000.0, block);
        p.refreshSpeakerRouting();
    }
}

MTEST (P8_ProgramFromAnInputPair)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    standalone (p, 16, 32, 256);
    MateoProcessor::ProgramChoice c;
    c.source = 0;
    c.inputChannel = 30;                 // inputs 31 / 32, e.g. TotalMix Loopback on ADAT 31 / 32
    p.setProgramChoice (c);
    CHECK (p.programInputIndex (0) == 30 && p.programInputIndex (1) == 31 && ! p.programInputBlocked());
    juce::AudioBuffer<float> b (32, 256);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks)
    {
        std::array<double, 32> pk {};
        for (int blk = 0; blk < blocks; ++blk)
        {
            b.clear();
            for (int i = 0; i < 256; ++i)
            {
                const double t = (blk * 256 + i) / 48000.0;
                b.setSample (0, i, 0.7f);                                      // inputs 1 / 2: not the program
                b.setSample (1, i, -0.7f);
                b.setSample (30, i, static_cast<float> (0.2 * std::sin (2.0 * kPi * 1000.0 * t)));
                b.setSample (31, i, static_cast<float> (0.1 * std::sin (2.0 * kPi * 1000.0 * t)));
            }
            p.processBlock (b, midi);
            if (blk > blocks / 2) for (int ch = 0; ch < 32; ++ch) pk[static_cast<size_t> (ch)] = std::max (pk[static_cast<size_t> (ch)], static_cast<double> (b.getMagnitude (ch, 0, 256)));
        }
        return pk;
    };
    auto pk = run (60);
    mtest::report ("inputs 31 / 32 -> speakers L / P: peaks", pk[0]);
    mtest::report ("", pk[1]);
    CHECK_NEAR (pk[0], 0.2, 0.002);
    CHECK_NEAR (pk[1], 0.1, 0.002);
    double others = 0.0;
    for (int ch = 2; ch < 32; ++ch) others = std::max (others, pk[static_cast<size_t> (ch)]);
    CHECK (others == 0.0);
    CHECK (p.programPeak (0) > 0.19f && p.programPeak (1) > 0.09f);
    // the microphone of ACOUSTIC LAB on input 32: the pair is refused, the speakers stay silent
    p.acousticSession().micChannel = 31;
    p.refreshSpeakerRouting();
    CHECK (p.programInputBlocked());
    pk = run (60);
    CHECK (pk[0] == 0.0 && pk[1] == 0.0);
    // inputs switched off in USTAWIENIA: nothing to play
    p.acousticSession().micChannel = 2;
    p.setInputsForTesting (channels (16));
    p.refreshSpeakerRouting();
    CHECK (p.programInputIndex (0) == -1 && ! p.programInputBlocked());
    pk = run (20);
    CHECK (pk[0] == 0.0 && pk[1] == 0.0);
    // only some inputs on: the pair is found among the active ones (buffer channel = its place)
    juce::BigInteger some;
    some.setBit (0); some.setBit (5); some.setBit (30); some.setBit (31);
    p.setInputsForTesting (some);
    p.refreshSpeakerRouting();
    CHECK (p.programInputIndex (0) == 2 && p.programInputIndex (1) == 3);
    // the choice is kept for the next start
    const auto saved = mateo::GlobalSettings::get().programSource();
    CHECK (saved.kind == 0 && saved.inputChannel == 30);
}

MTEST (P8_ProgramFromTheSoundOfWindows)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setClockForTesting (&testClock);
    // on Windows a real capture of the runner's output would feed the same source: the test feeds it alone
    if (mateo::platform::SystemAudioCapture::available()) p.disableSystemCaptureForTesting();
    gTime = 100.0;
    standalone (p, 8, 8, 256);
    MateoProcessor::ProgramChoice c;
    c.source = 1;
    p.setProgramChoice (c);
    const auto st = p.systemCaptureStatus();
    if (! mateo::platform::SystemAudioCapture::available())
    {
        mtest::report ("capture on this system: " + st.error, 0.0);
        CHECK (! st.running && ! st.error.empty());
    }
    // a capture with its own clock (44,1 kHz, +80 ppm, packets of 10 ms) on the time line of the blocks
    auto& src = p.systemAudio();
    src.setInputRate (44100.0);
    const double packetPeriod = 441.0 / (44100.0 * (1.0 + 80e-6));
    double tIn = gTime;
    long long k = 0;
    std::vector<float> l (441), r (441);
    juce::AudioBuffer<float> b (8, 256);
    juce::MidiBuffer midi;
    std::array<double, 8> pk {};
    double rmsL = 0.0;
    long n = 0;
    for (int blk = 0; blk < 48000 * 40 / 256; ++blk)          // 40 s
    {
        const double tBlock = gTime;
        while (tIn <= tBlock)
        {
            for (int i = 0; i < 441; ++i)
            {
                l[static_cast<size_t> (i)] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 997.0 * static_cast<double> (k + i) / 44100.0));
                r[static_cast<size_t> (i)] = 0.5f * l[static_cast<size_t> (i)];
            }
            src.push (l.data(), r.data(), 441, tIn);
            k += 441;
            tIn += packetPeriod;
        }
        b.clear();
        b.setSample (0, 10, 0.9f);                                   // device input 1: ignored with this source
        p.processBlock (b, midi);
        gTime += 256.0 / 48000.0;
        if (gTime > 130.0)
        {
            for (int ch = 0; ch < 8; ++ch) pk[static_cast<size_t> (ch)] = std::max (pk[static_cast<size_t> (ch)], static_cast<double> (b.getMagnitude (ch, 0, 256)));
            for (int i = 0; i < 256; ++i) { rmsL += b.getSample (0, i) * b.getSample (0, i); ++n; }
        }
    }
    const auto s = src.stats();
    mtest::report ("Windows 44,1 kHz +80 ppm -> 48 kHz: clock estimate [ppm] / buffer [ms]", s.ppm);
    mtest::report ("", s.bufferMs);
    mtest::report ("   speakers L / P: peak, RMS of L (sine 0,5: 0,3536)", pk[0]);
    mtest::report ("", pk[1]);
    mtest::report ("", std::sqrt (rmsL / std::max (1L, n)));
    CHECK (s.running && s.underruns == 0 && std::abs (s.ppm - 80.0) < 3.0);
    CHECK_NEAR (pk[0], 0.5, 0.005);
    CHECK_NEAR (pk[1], 0.25, 0.003);
    CHECK_NEAR (std::sqrt (rmsL / std::max (1L, n)), 0.5 / std::sqrt (2.0), 0.002);
    double others = 0.0;
    for (int ch = 2; ch < 8; ++ch) others = std::max (others, pk[static_cast<size_t> (ch)]);
    CHECK (others == 0.0);
    // back to the inputs: the capture stops
    c.source = 0;
    c.inputChannel = 0;
    p.setProgramChoice (c);
    CHECK (! p.systemCaptureRunning());
    const auto saved = mateo::GlobalSettings::get().programSource();
    CHECK (saved.kind == 0);
    c.source = 1;
    c.endpointId = "{0.0.0.00000000}.{test}";
    c.endpointName = "ADAT 31/32 (RME HDSPe RayDAT)";
    p.setProgramChoice (c);
    const auto saved2 = mateo::GlobalSettings::get().programSource();
    CHECK (saved2.kind == 1 && saved2.endpointName == "ADAT 31/32 (RME HDSPe RayDAT)");
    c.source = 0;
    p.setProgramChoice (c);
}

MTEST (P8_ListeningProfiles)
{
    using mateo::ListeningProfiles;
    CHECK (mateo::CorrectionProfiles::save (simpleProfile ("Profil M8")).isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setBusesLayout ([] { juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::stereo()); l.outputBuses.add (juce::AudioChannelSet::stereo()); return l; }());
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    juce::String err;
    CHECK (p.useCorrectionProfile ("Profil M8", err));
    p.monitorState.mode = 1;
    p.monitorState.roomCorrection = true;
    p.monitorState.mixingWork = true;
    p.setPhaseMode (2);
    p.monitorState.translation = 5;
    p.monitorState.crossoverHz = 90;
    // capture what is set now and save it
    auto prof = p.captureListeningProfile (juce::String::fromUTF8 ("Mój miks nocą"));
    CHECK (prof.values.size() == ListeningProfiles::keys().size());
    CHECK (ListeningProfiles::save (prof).isEmpty());
    CHECK (ListeningProfiles::list().contains (juce::String::fromUTF8 ("Mój miks nocą")));
    CHECK (ListeningProfiles::save (*ListeningProfiles::findFactory (juce::String::fromUTF8 ("Miks na monitorach"))).isNotEmpty());   // factory names are taken
    // change everything, then load it back
    p.monitorState.roomCorrection = false;
    p.monitorState.mixingWork = false;
    p.setPhaseMode (1);
    p.monitorState.translation = 0;
    p.monitorState.crossoverHz = 80;
    p.clearCorrectionProfile();
    mateo::ListeningProfile back;
    CHECK (ListeningProfiles::load (juce::String::fromUTF8 ("Mój miks nocą"), back, err));
    auto res = p.applyListeningProfile (back);
    for (const auto& c : res.changed) mtest::report ("   applied: " + c.toStdString(), 0.0);
    CHECK (p.monitorState.roomCorrection.load() && p.monitorState.mixingWork.load() && p.phaseMode() == 2);
    CHECK (p.monitorState.translation.load() == 5 && p.monitorState.crossoverHz.load() == 90);
    CHECK (p.correctionProfile() != nullptr && p.correctionProfileName() == "Profil M8");
    CHECK (res.changed.size() == 6 && res.problems.isEmpty());
    CHECK (p.listeningProfileName() == juce::String::fromUTF8 ("Mój miks nocą"));
    // applying it again changes nothing
    CHECK (p.applyListeningProfile (back).changed.isEmpty());
    // a factory preset sets only its switches: the correction profile stays
    const auto* rec = ListeningProfiles::findFactory (juce::String::fromUTF8 ("Nagrywanie (bez opóźnienia)"));
    CHECK (rec != nullptr);
    res = p.applyListeningProfile (*rec);
    CHECK (! p.monitorState.mixingWork.load() && p.monitorState.translation.load() == 0 && p.correctionProfileName() == "Profil M8");
    CHECK (p.monitorState.mode.load() == 1);                       // the mode of the instance is never changed
    // in a DAW the headphone switch belongs to the place of the instance
    const auto* phones = ListeningProfiles::findFactory (juce::String::fromUTF8 ("Słuchawki: sama korekcja"));
    res = p.applyListeningProfile (*phones);
    CHECK (! p.monitorState.headphones.load() && res.kept.size() == 1);
    mtest::report ("   kept: " + res.kept[0].toStdString(), 0.0);
    CHECK (res.problems.size() == 1);                               // headphone EQ on, no headphone profile
    mtest::report ("   problem: " + res.problems[0].toStdString(), 0.0);
    // a profile naming a correction profile that is gone
    auto gone = prof;
    gone.name = "Stary";
    gone.values.set ("correctionProfile", "Nie ma takiego");
    res = p.applyListeningProfile (gone);
    CHECK (res.problems.size() >= 1 && res.problems[0].contains ("Nie ma takiego"));
    // export / import (a factory name gets " (import)"), refused files
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_m8_export");
    dir.createDirectory();
    const auto file = dir.getChildFile ("profil.mlp");
    CHECK (ListeningProfiles::exportTo (prof, file).isEmpty());
    mateo::ListeningProfile imp;
    CHECK (ListeningProfiles::importFrom (file, imp, err) && imp.name == prof.name && imp.values.size() == prof.values.size());
    CHECK (ListeningProfiles::exportTo (*rec, file).isEmpty());
    CHECK (ListeningProfiles::importFrom (file, imp, err) && imp.name.endsWith (" (import)") && ! imp.factory);
    const auto bad = dir.getChildFile ("zly.mlp");
    bad.replaceWithText ("{\"format\": \"cos innego\"}");
    CHECK (! ListeningProfiles::importFrom (bad, imp, err) && err.isNotEmpty());
    // values out of range are brought into range, unknown keys skipped
    bad.replaceWithText ("{\"format\": \"Mateo Infinity Pro listening profile 1\", \"name\": \"X\", \"values\": {\"translation\": 99, \"phoneAngle\": 3, \"nowy\": 1}}");
    CHECK (ListeningProfiles::importFrom (bad, imp, err));
    CHECK (static_cast<int> (imp.values["translation"]) == 7 && std::abs (static_cast<double> (imp.values["phoneAngle"]) - 15.0) < 1e-9 && imp.values.size() == 2);
    // delete; factory presets cannot be deleted
    CHECK (ListeningProfiles::remove (juce::String::fromUTF8 ("Mój miks nocą")));
    CHECK (! ListeningProfiles::list().contains (juce::String::fromUTF8 ("Mój miks nocą")));
    CHECK (! ListeningProfiles::remove (juce::String::fromUTF8 ("Miks na monitorach")));
    CHECK (ListeningProfiles::factory().size() == 6);
    // the project remembers the last profile
    juce::MemoryBlock mb;
    p.applyListeningProfile (*rec);
    p.getStateInformation (mb);
    auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& q = *qHeap;
    q.setStateInformation (mb.getData(), static_cast<int> (mb.getSize()));
    CHECK (q.listeningProfileName() == rec->name);
}

MTEST (P8_ListeningProfilesInTheStandalone)
{
    // the Standalone program switches the headphones too, and the outputs follow
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    standalone (p, 16, 16, 256);
    p.acousticSession().phonesOut = 8;
    const auto* phones = mateo::ListeningProfiles::findFactory (juce::String::fromUTF8 ("Słuchawki z wirtualną reżyserką"));
    auto res = p.applyListeningProfile (*phones);
    CHECK (p.monitorState.headphones.load() && res.kept.isEmpty());
    CHECK (p.routedOutput (MateoProcessor::kRouteL) == 8 && p.routedOutput (MateoProcessor::kRouteP) == 9);
    CHECK (p.monitorState.virtualRoom.load() && p.virtualRoomSet() != nullptr);
    const auto* mon = mateo::ListeningProfiles::findFactory (juce::String::fromUTF8 ("Miks na monitorach"));
    p.applyListeningProfile (*mon);
    CHECK (! p.monitorState.headphones.load() && p.routedOutput (MateoProcessor::kRouteL) == 0);
    p.acousticSession().phonesOut = -1;
}
