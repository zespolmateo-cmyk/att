// Etap M7 plugin-level tests: headphone profile files (Equalizer APO / AutoEQ text, AutoEQ CSV, refused
// files, save / list / load), an instance on headphones with the virtual control room on stereo and 5.1
// buses (latency reported to the host, the ears on L / P, offline export a pure delay, MIX bit-exact),
// the measured room or the EBU fallback with its note, a SOFA file, the project remembering every M7
// setting, the Standalone headphone outputs and the two analyzer taps (MIKS and WYJŚCIE).
#include "TestFramework.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/HeadphoneProfiles.h"
#include "../Source/Plugin/Settings.h"
#include "SimulatedDevice.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>

namespace
{
    constexpr double kPi = 3.141592653589793;
    using mateo::testing::Room;
    struct RoomReset
    {
        RoomReset() { reset(); }
        ~RoomReset() { reset(); }
        static void reset() { Room::get().calibrator = false; Room::get().extraGainDb = 0.0f; Room::get().micPosition = 0; Room::get().reverb = false; }
    };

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
    juce::File tempFile (const juce::String& name, const juce::String& text)
    {
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_m7").getChildFile (name);
        f.getParentDirectory().createDirectory();
        f.replaceWithText (text);
        return f;
    }
    // an AutoEQ-like results file: a headphone with a bass shelf, a 3 kHz dip and an 8 kHz peak against a flat target
    juce::String autoEqCsv()
    {
        juce::String t ("frequency,raw,error,smoothed,error_smoothed,equalization,parametric_eq,fixed_band_eq,equalized_raw,equalized_smoothed,target\n");
        for (double f = 20.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 24.0))
        {
            const double raw = 4.0 / (1.0 + std::pow (f / 120.0, 2.0)) - 5.0 * std::exp (-std::pow (std::log2 (f / 3000.0) / 0.4, 2.0))
                               + 6.0 * std::exp (-std::pow (std::log2 (f / 8000.0) / 0.25, 2.0));
            t << juce::String (f, 2) << "," << juce::String (raw, 3) << ",0,0,0,0,0,0,0,0,0\n";
        }
        return t;
    }

    double rms (const juce::AudioBuffer<float>& b, int ch) { return b.getRMSLevel (ch, 0, b.getNumSamples()); }
}

MTEST (P7_HeadphoneProfileFiles)
{
    using mateo::HeadphoneProfiles;
    mateo::headphone::HeadphoneProfile hp;
    juce::String err;
    // Equalizer APO / AutoEQ text: the name comes from the file, without " ParametricEQ"
    const auto apo = tempFile ("Testowe HD 600 ParametricEQ.txt",
        "Preamp: -6,4 dB\nFilter 1: ON LSC Fc 105 Hz Gain 5.5 dB Q 0.70\nFilter 2: ON PK Fc 2900 Hz Gain -3.1 dB Q 2.10\n"
        "Filter 3: OFF PK Fc 5000 Hz Gain 9 dB Q 1\nFilter 4: ON HSC Fc 10000 Hz Gain -2.0 dB Q 0.70\n");
    CHECK (HeadphoneProfiles::importFile (apo, hp, err));
    CHECK (hp.name == "Testowe HD 600");
    CHECK (hp.bands.size() == 3);                                          // the OFF filter is skipped
    CHECK_NEAR (hp.preampDb, -6.4, 1e-9);
    CHECK (HeadphoneProfiles::save (hp).isEmpty());
    // AutoEQ results CSV: the filters are fitted here
    const auto csv = tempFile ("Testowe CSV.csv", autoEqCsv());
    mateo::headphone::HeadphoneProfile fit;
    CHECK (HeadphoneProfiles::importFile (csv, fit, err));
    mtest::report ("CSV import: bands", static_cast<double> (fit.bands.size()));
    mtest::report ("CSV import: deviation from target before / after [dB RMS]", fit.rmsBeforeDb);
    mtest::report ("", fit.rmsAfterDb);
    CHECK (fit.source == "CSV" && fit.rmsBeforeDb > 2.0 && fit.rmsAfterDb < 0.6);
    CHECK (fit.maxGainDb() <= 0.5);
    CHECK (HeadphoneProfiles::save (fit).isEmpty());
    // refused: not a profile, a CSV without a target column
    mateo::headphone::HeadphoneProfile bad;
    CHECK (! HeadphoneProfiles::importFile (tempFile ("Zly.txt", "to nie jest profil\n"), bad, err));
    CHECK (err.isNotEmpty());
    CHECK (! HeadphoneProfiles::importFile (tempFile ("Zly.csv", "frequency,raw\n20,1\n"), bad, err));
    // list and load back exactly
    const auto names = HeadphoneProfiles::list();
    CHECK (names.contains ("Testowe HD 600") && names.contains ("Testowe CSV"));
    mateo::headphone::HeadphoneProfile back;
    CHECK (HeadphoneProfiles::load ("Testowe CSV", back, err));
    bool same = back.bands.size() == fit.bands.size() && std::abs (back.preampDb - fit.preampDb) < 1e-9 && back.hz.size() == fit.hz.size();
    for (double f : { 30.0, 300.0, 3000.0, 8000.0, 15000.0 }) same = same && std::abs (back.eqDb (f) - fit.eqDb (f)) < 1e-6;
    CHECK (same);
    CHECK (! HeadphoneProfiles::load ("nie ma takiego", back, err));
}

MTEST (P7_HeadphonesAndTheVirtualRoomOnAStereoBus)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    CHECK (p.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
    juce::String err;
    CHECK (p.useHeadphoneProfile ("Testowe HD 600", err));
    p.monitorState.mode = 1;
    p.monitorState.headphones = true;
    p.monitorState.headphoneEq = true;
    p.setRateAndBufferSizeDetails (48000.0, 480);
    p.prepareToPlay (48000.0, 480);
    juce::AudioBuffer<float> b (2, 480);
    juce::MidiBuffer midi;
    juce::Random rnd (7);
    // pink-ish noise in the middle; returns the ear levels of the second half
    auto run = [&] (int blocks, float l, float r)
    {
        std::array<double, 2> e { 0.0, 0.0 };
        int k = 0;
        for (int blk = 0; blk < blocks; ++blk)
        {
            for (int i = 0; i < 480; ++i) { const float v = 0.1f * (rnd.nextFloat() - 0.5f); b.setSample (0, i, l * v); b.setSample (1, i, r * v); }
            p.processBlock (b, midi);
            if (blk >= blocks / 2) { e[0] += rms (b, 0); e[1] += rms (b, 1); ++k; }
        }
        e[0] /= k; e[1] /= k;
        return e;
    };
    run (40, 1.0f, 1.0f);
    CHECK (p.chain().headphoneStage().running() && p.chain().headphoneStage().eqRunning());
    CHECK (p.getLatencySamples() == 0);                                     // EQ alone: no latency
    // the virtual control room: no measurement here, so the EBU room with a note
    p.monitorState.virtualRoom = true;
    p.rebuildVirtualRoom();
    CHECK (p.virtualRoomSet() != nullptr);
    CHECK (p.virtualRoomFallback());
    mtest::report ("room status: " + p.virtualRoomStatus().toStdString(), 0.0);
    CHECK (p.virtualRoomStatus().contains ("EBU"));
    CHECK (p.virtualRoomSet()->names.size() == 2);                          // L and P of the stereo bus
    run (8, 1.0f, 1.0f);
    CHECK (waitFor ([&] { return p.getLatencySamples() == 128; }, 3000));
    mtest::report ("virtual room latency reported [samples]", p.getLatencySamples());
    run (60, 1.0f, 1.0f);
    CHECK (p.chain().headphoneStage().roomRunning());
    // only the left speaker plays: the left ear is louder, the right ear still hears it (crossfeed)
    const auto left = run (100, 1.0f, 0.0f);
    mtest::report ("only L playing: left / right ear RMS", left[0]);
    mtest::report ("", left[1]);
    CHECK (left[0] > 1.3 * left[1] && left[1] > 0.15 * left[0]);
    const auto right = run (100, 0.0f, 1.0f);
    CHECK (right[1] > 1.3 * right[0] && right[0] > 0.15 * right[1]);
    // MIX: nothing of it - the same latency and bit for bit the same as an instance without headphones
    {
        auto mixAHeap = std::make_unique<MateoProcessor>();
        auto& mixA = *mixAHeap;
        auto mixBHeap = std::make_unique<MateoProcessor>();
        auto& mixB = *mixBHeap;
        for (auto* x : { &mixA, &mixB }) CHECK (x->setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
        CHECK (mixA.useHeadphoneProfile ("Testowe HD 600", err));
        mixA.monitorState.headphones = true;
        mixA.monitorState.headphoneEq = true;
        mixA.monitorState.virtualRoom = true;
        for (auto* x : { &mixA, &mixB }) { x->setRateAndBufferSizeDetails (48000.0, 480); x->prepareToPlay (48000.0, 480); }
        CHECK (waitFor ([&] { return mixA.virtualRoomSet() != nullptr; }, 3000));      // built for the prepared bus
        CHECK (mixA.getLatencySamples() == mixB.getLatencySamples());
        juce::AudioBuffer<float> ba (2, 480), bb (2, 480);
        bool same = true;
        for (int blk = 0; blk < 30; ++blk)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) { const float v = rnd.nextFloat() - 0.5f; ba.setSample (c, i, v); bb.setSample (c, i, v); }
            mixA.processBlock (ba, midi);
            mixB.processBlock (bb, midi);
            for (int c = 0; c < 2; ++c) same = same && std::memcmp (ba.getReadPointer (c), bb.getReadPointer (c), 480 * sizeof (float)) == 0;
        }
        CHECK (same);
        CHECK (! mixA.chain().headphoneStage().running());
        waitFor ([] { return false; }, 50);
        CHECK (mixA.getLatencySamples() == mixB.getLatencySamples());
    }
    // offline export in MONITOR keeps the announced delay and nothing else
    CHECK (p.getLatencySamples() == 128);
    p.setNonRealtime (true);
    run (12, 0.0f, 0.0f);
    juce::AudioBuffer<float> imp (2, 480);
    imp.clear();
    imp.setSample (0, 5, 1.0f);
    imp.setSample (1, 5, -0.5f);
    b.makeCopyOf (imp);
    p.processBlock (b, midi);
    CHECK (std::abs (b.getSample (0, 5 + 128) - 1.0f) < 1e-6f && std::abs (b.getSample (1, 5 + 128) + 0.5f) < 1e-6f);
    CHECK (b.getMagnitude (0, 0, 133) == 0.0f && b.getMagnitude (0, 134, 480 - 134) == 0.0f);
    p.setNonRealtime (false);
    // the project remembers every M7 setting
    auto o = p.phoneOptions();
    o.room = 1;
    o.angleDeg = 35.0;
    p.setPhoneOptions (o);
    CHECK (p.virtualRoomStatus().contains ("EBU") && ! p.virtualRoomFallback());
    juce::MemoryBlock st;
    p.getStateInformation (st);
    auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& q = *qHeap;
    q.setStateInformation (st.getData(), static_cast<int> (st.getSize()));
    CHECK (q.monitorState.headphones.load() && q.monitorState.virtualRoom.load() && q.monitorState.headphoneEq.load());
    CHECK (q.headphoneProfile() != nullptr && q.headphoneProfileName() == "Testowe HD 600");
    CHECK (q.phoneOptions().room == 1 && std::abs (q.phoneOptions().angleDeg - 35.0) < 1e-9);
    // the virtual room is built when the host prepares the bus, and the latency follows
    CHECK (q.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
    q.setRateAndBufferSizeDetails (48000.0, 480);
    q.prepareToPlay (48000.0, 480);
    CHECK (waitFor ([&] { return q.virtualRoomSet() != nullptr; }, 3000));
    CHECK (q.virtualRoomStatus().contains ("EBU Tech 3276"));
    juce::AudioBuffer<float> qb (2, 480);
    for (int blk = 0; blk < 4; ++blk) { qb.clear(); q.processBlock (qb, midi); }
    CHECK (waitFor ([&] { return q.getLatencySamples() == 128; }, 3000));
}

MTEST (P7_VirtualRoomOnA51Bus)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    CHECK (p.setBusesLayout (layoutOf (juce::AudioChannelSet::create5point1())));
    p.monitorState.mode = 1;
    p.monitorState.headphones = true;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> b (6, 512);
    juce::MidiBuffer midi;
    juce::Random rnd (3);
    auto run = [&] (int blocks, int channel)
    {
        std::array<double, 6> e {};
        int k = 0;
        for (int blk = 0; blk < blocks; ++blk)
        {
            b.clear();
            for (int i = 0; i < 512; ++i) b.setSample (channel, i, 0.1f * (rnd.nextFloat() - 0.5f));
            p.processBlock (b, midi);
            if (blk >= blocks / 2) { for (int c = 0; c < 6; ++c) e[static_cast<size_t> (c)] += rms (b, c); ++k; }
        }
        for (auto& v : e) v /= k;
        return e;
    };
    // without the room: ITU downmix, the centre equally in both ears at -3 dB
    const auto cdm = run (20, 2);
    mtest::report ("5.1 downmix, C alone: L / P ear RMS", cdm[0]);
    mtest::report ("", cdm[1]);
    CHECK (std::abs (cdm[0] - cdm[1]) < 1e-6 && cdm[2] == 0.0 && cdm[3] == 0.0 && cdm[4] == 0.0 && cdm[5] == 0.0);
    p.monitorState.virtualRoom = true;
    p.rebuildVirtualRoom();
    CHECK (p.virtualRoomSet() != nullptr && p.virtualRoomSet()->names.size() == 5);     // L, P, C, Ls, Ps (LFE through C)
    run (8, 0);
    CHECK (waitFor ([&] { return p.getLatencySamples() == 128; }, 3000));
    const auto c = run (100, 2);
    CHECK (std::abs (c[0] - c[1]) < 0.12 * c[0]);                         // the centre speaker stays in the middle
    double others = 0.0;
    for (int ch = 2; ch < 6; ++ch) others = std::max (others, c[static_cast<size_t> (ch)]);
    CHECK (others == 0.0);                                                 // the ears only on L / P
    const auto ls = run (100, 4);
    mtest::report ("Ls alone through the room: left / right ear RMS", ls[0]);
    mtest::report ("", ls[1]);
    CHECK (ls[0] > 1.3 * ls[1]);
#ifdef MATEO_TEST_SOFA
    // a measured HRTF set (SOFA, AES69)
    auto o = p.phoneOptions();
    o.hrir = 1;
    o.sofaPath = juce::String::fromUTF8 (MATEO_TEST_SOFA);
    p.setPhoneOptions (o);
    mtest::report ("SOFA: " + p.virtualRoomStatus().toStdString(), 0.0);
    CHECK (p.virtualRoomStatus().contains ("SOFA"));
    CHECK (p.virtualRoomSet() != nullptr && p.virtualRoomSet()->names.size() == 5);
    const auto sofaL = run (100, 0);
    CHECK (sofaL[0] > 1.3 * sofaL[1]);
    // a missing file falls back to the head model with a note
    o.sofaPath = "C:/nie/ma/takiego/pliku.sofa";
    p.setPhoneOptions (o);
    CHECK (p.virtualRoomFallback() && p.virtualRoomSet() != nullptr);
#endif
}

MTEST (P7_MeasuredRoomForTheVirtualRoom)
{
    // the control room measured in ACOUSTIC LAB (simulated: reverberation 0,30 s, 0,50 s at the low end)
    RoomReset rr;
    Room::get().reverb = true;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    mateo::GlobalSettings::get().setLoopbackChoice (mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -30.0);
    auto& s = p.acousticSession();
    const auto savedSpeakers = s.speakers;
    s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, false, true } };
    s.micChannel = Room::kMicInput;
    s.measurements.clear();
    s.hasProfile = false;
    s.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (std::pow (10.0, (94.0 - Room::kMicK) / 20.0), 94.0), p.currentDeviceName(), "test");
    s.position = 1;
    juce::String note;
    double dist = 0.0;
    // nothing measured yet: the EBU room, said in the note
    s.dims = {};
    auto room = p.currentRoomModel (note, dist);
    CHECK (room.name == "EBU Tech 3276" && note.contains ("EBU"));
    juce::String err;
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));
    const int rev = p.acousticRevision();
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 120000));
    CHECK (waitFor ([&] { return p.acousticRevision() >= rev + 2; }, 10000));
    p.acoustic().detach();
    // decay measured, the room size still missing: EBU
    room = p.currentRoomModel (note, dist);
    CHECK (room.name == "EBU Tech 3276");
    s.dims = { 5.6, 4.2, 2.7 };
    room = p.currentRoomModel (note, dist);
    mtest::report ("measured room: " + note.toStdString(), 0.0);
    CHECK (room.name == "Twoja reżyserka (pomiar)");
    CHECK (std::abs (room.lengthM - 5.6) < 1e-9 && std::abs (room.widthM - 4.2) < 1e-9 && std::abs (room.heightM - 2.7) < 1e-9);
    mtest::report ("speaker distance [m] (simulated 2,40 / 2,43)", dist);
    CHECK (dist > 2.2 && dist < 2.6);
    for (int b = 0; b < mateo::spatial::kRtBands; ++b) mtest::report ("RT " + std::to_string (static_cast<int> (mateo::spatial::rtBandHz (b))) + " Hz [s]", room.rtS[static_cast<size_t> (b)]);
    CHECK (std::abs (room.rtS[4] - Room::kReverbT60) < 0.25 * Room::kReverbT60);     // 1 kHz
    CHECK (std::abs (room.rtS[5] - Room::kReverbT60) < 0.25 * Room::kReverbT60);     // 2 kHz
    CHECK (room.rtS[0] > room.rtS[4]);                                                 // longer at the low end
    CHECK (p.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    p.monitorState.virtualRoom = true;
    p.rebuildVirtualRoom();
    CHECK (! p.virtualRoomFallback() && p.virtualRoomStatus().contains (juce::String::fromUTF8 ("Twoja reżyserka")));
    if (p.virtualRoomSet() == nullptr) return;
    CHECK (std::abs (p.virtualRoomSet()->meanAbsorption - room.meanAbsorption()) < 1e-9);
    mtest::report ("virtual copy of the measured room: mean absorption / critical distance [m]", p.virtualRoomSet()->meanAbsorption);
    mtest::report ("", p.virtualRoomSet()->criticalDistanceM);
    s.speakers = savedSpeakers;
    s.dims = {};
    s.measurements.clear();
}

MTEST (P7_StandaloneHeadphoneOutputs)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    juce::BigInteger outs;
    outs.setRange (0, 16, true);
    p.setSpeakerRoutingForTesting (outs);
    auto& s = p.acousticSession();
    s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, true, true } };
    s.phonesOut = 8;
    p.monitorState.mode = 1;
    p.monitorState.headphones = true;
    p.setRateAndBufferSizeDetails (48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    p.refreshSpeakerRouting();
    CHECK (p.routedOutput (MateoProcessor::kRouteL) == 8 && p.routedOutput (MateoProcessor::kRouteP) == 9 && p.routedOutput (MateoProcessor::kRouteSub) == -1);
    mtest::report ("Standalone headphones: " + p.busLayoutName().toStdString(), 0.0);
    juce::AudioBuffer<float> b (16, 256);
    juce::MidiBuffer midi;
    std::array<double, 16> pk {};
    for (int blk = 0; blk < 60; ++blk)
    {
        b.clear();
        for (int i = 0; i < 256; ++i)
        {
            const double t = (blk * 256 + i) / 48000.0;
            b.setSample (0, i, static_cast<float> (0.2 * std::sin (2.0 * kPi * 1000.0 * t)));
            b.setSample (1, i, static_cast<float> (0.1 * std::sin (2.0 * kPi * 1000.0 * t)));
        }
        p.processBlock (b, midi);
        if (blk > 30) for (int c = 0; c < 16; ++c) pk[static_cast<size_t> (c)] = std::max (pk[static_cast<size_t> (c)], static_cast<double> (b.getMagnitude (c, 0, 256)));
    }
    mtest::report ("1 kHz: outputs 9 / 10", pk[8]);
    mtest::report ("", pk[9]);
    CHECK_NEAR (pk[8], 0.2, 0.002);
    CHECK_NEAR (pk[9], 0.1, 0.002);
    double others = 0.0;
    for (int c = 0; c < 16; ++c) if (c != 8 && c != 9) others = std::max (others, pk[static_cast<size_t> (c)]);
    CHECK (others == 0.0);                                                  // the speakers stay silent
    // back to the speakers
    p.monitorState.headphones = false;
    p.refreshSpeakerRouting();
    CHECK (p.routedOutput (MateoProcessor::kRouteL) == 0 && p.routedOutput (MateoProcessor::kRouteSub) == 2);
    s.phonesOut = -1;
}

MTEST (P7_AnalyzerTaps)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    CHECK (p.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo())));
    p.monitorState.mode = 1;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    for (int pt = 0; pt < 2; ++pt)
    {
        std::vector<float> l (1 << 17), r (1 << 17);
        while (p.analyzerRing (pt).pop (l.data(), r.data(), static_cast<int> (l.size())) > 0) {}
    }
    // a -20 dBFS sine in L; the headphone EQ works between the two taps
    juce::String err;
    CHECK (p.useHeadphoneProfile ("Testowe HD 600", err));
    p.monitorState.headphones = true;
    p.monitorState.headphoneEq = true;
    const double eqAt = p.headphoneProfile() != nullptr ? p.headphoneProfile()->eqDb (997.0) : 0.0;
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer midi;
    for (int blk = 0; blk < 94; ++blk)
    {
        for (int i = 0; i < 512; ++i)
        {
            b.setSample (0, i, static_cast<float> (0.1 * std::sin (2.0 * kPi * 997.0 * (blk * 512 + i) / 48000.0)));
            b.setSample (1, i, 0.0f);
        }
        p.processBlock (b, midi);
    }
    mateo::analysis::SpectrumAnalyzer mix, out;
    mix.prepare (48000.0, 16384, mateo::analysis::Window::FlatTop);
    out.prepare (48000.0, 16384, mateo::analysis::Window::FlatTop);
    std::vector<float> l (1 << 17), r (1 << 17);
    const int nm = p.analyzerRing (0).pop (l.data(), r.data(), static_cast<int> (l.size()));
    mix.push (l.data(), nm);
    const int no = p.analyzerRing (1).pop (l.data(), r.data(), static_cast<int> (l.size()));
    out.push (l.data(), no);
    mtest::report ("analyzer taps: samples at MIKS / WYJŚCIE", nm);
    mtest::report ("", no);
    CHECK (nm == 94 * 512 && no == 94 * 512);
    auto top = [] (const mateo::analysis::SpectrumAnalyzer& a)
    {
        const auto db = a.sineDb();
        return *std::max_element (db.begin(), db.end());
    };
    mtest::report ("997 Hz at -20 dBFS: MIKS / WYJŚCIE reads [dBFS]", top (mix));
    mtest::report ("", top (out));
    CHECK_NEAR (top (mix), -20.0, 0.05);
    mtest::report ("headphone EQ at 997 Hz [dB]", eqAt);
    CHECK (eqAt < -3.0);
    CHECK_NEAR (top (out), -20.0 + eqAt, 0.1);                              // the headphone correction is after the mix tap
}
