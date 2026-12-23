// Etap M5 plugin-level tests: session and profile files, background noise on the (simulated) interface,
// the whole path measure -> analyse -> assess -> design -> verify in a simulated room with reverberation,
// the profile heard in MONITOR (and never in MIX), the project remembering its profile.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "SimulatedDevice.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/Settings.h"

namespace
{
    using mateo::testing::Room;

    bool waitFor (const std::function<bool()>& done, int ms)
    {
        const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (ms);
        while (! done() && juce::Time::getMillisecondCounter() < end)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        return done();
    }

    struct RoomReset
    {
        RoomReset() { reset(); }
        ~RoomReset() { reset(); }
        static void reset() { Room::get().calibrator = false; Room::get().extraGainDb = 0.0f; Room::get().micPosition = 0; Room::get().reverb = false; }
    };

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

    double rmsDeviation (const std::vector<double>& hz, const std::vector<double>& db, const mateo::acoustic::TargetCurve& t, double lo, double hi)
    {
        const auto sm = mateo::acoustic::smoothFractional (hz, db, 6.0);
        double mean = 0.0;
        int n = 0;
        for (size_t i = 0; i < hz.size(); ++i) if (hz[i] >= 300.0 && hz[i] <= 3000.0) { mean += sm[i] - t.valueDb (hz[i]); ++n; }
        mean /= std::max (1, n);
        double e = 0.0;
        int m = 0;
        for (size_t i = 0; i < hz.size(); ++i)
            if (hz[i] >= lo && hz[i] <= hi) { const double d = sm[i] - t.valueDb (hz[i]) - mean; e += d * d; ++m; }
        return std::sqrt (e / std::max (1, m));
    }

    double midLevel (const std::vector<double>& hz, const std::vector<double>& db)
    {
        double s = 0.0;
        int n = 0;
        for (size_t i = 0; i < hz.size(); ++i) if (hz[i] >= 300.0 && hz[i] <= 3000.0) { s += db[i]; ++n; }
        return s / std::max (1, n);
    }
}

MTEST (P5_SessionAndProfileFiles)
{
    mateo::AcousticSession s;
    s.dims = { 6.1, 4.3, 2.7 };
    s.noiseOctaves = { 40, 30, 25, 20, 15, 12, 9, 8, 7 };
    s.noiseCalibrated = true;
    s.noiseWhen = "2026-12-16 10:00";
    s.targetId = "custom";
    s.customTilt = -0.5;
    s.customBassDb = 3.0;
    s.rangeMode = 2;
    s.maxBoostDb = 3.0;
    s.maxBands = 12;
    s.alignTime = false;
    s.profile = simpleProfile ("Moja reżyserka");
    s.hasProfile = true;
    mateo::StoredMeasurement m;
    m.speaker = "L";
    m.withCorrection = true;
    m.result.hz = { 100.0, 1000.0, 10000.0 };
    m.result.levelDb = { 80.0, 80.0, 80.0 };
    m.result.ok = true;
    s.measurements.push_back (m);
    CHECK (s.save());
    mateo::AcousticSession t;
    CHECK (t.load());
    CHECK_NEAR (t.dims.length, 6.1, 1e-9);
    CHECK_NEAR (t.dims.height, 2.7, 1e-9);
    CHECK (t.noiseOctaves.size() == 9 && t.noiseCalibrated && t.noiseWhen == "2026-12-16 10:00");
    CHECK (t.targetId == "custom" && t.rangeMode == 2 && t.maxBands == 12 && ! t.alignTime);
    CHECK_NEAR (t.target().valueDb (40.0), s.target().valueDb (40.0), 1e-9);
    CHECK (t.hasProfile && t.profile.channels.size() == 1 && t.profile.channels[0].bands.size() == 1);
    CHECK_NEAR (t.profile.channels[0].gainDb, -2.0, 1e-9);
    CHECK (t.measurementsOf ("L").empty() && t.measurementsOf ("L", true).size() == 1);
    CHECK_NEAR (t.correctionOptions (48000.0).fHigh, 16000.0, 1e-9);

    // profile files
    CHECK (mateo::CorrectionProfiles::save (simpleProfile ("Moja reżyserka")).isEmpty());
    CHECK (mateo::CorrectionProfiles::save (simpleProfile ("Druga")).isEmpty());
    const auto names = mateo::CorrectionProfiles::list();
    CHECK (names.contains (juce::String::fromUTF8 ("Moja reżyserka")) && names.contains ("Druga"));
    mateo::monitor::CorrectionProfile back;
    juce::String err;
    CHECK (mateo::CorrectionProfiles::load (juce::String::fromUTF8 ("Moja reżyserka"), back, err));
    CHECK (back.channels.size() == 1 && std::abs (back.channels[0].bands[0].hz - 50.0) < 1e-9);
    // a damaged or dangerous file never gets through
    mateo::CorrectionProfiles::folder().getChildFile ("Zepsuty.mcorr").replaceWithText ("{ to nie jest json");
    CHECK (! mateo::CorrectionProfiles::load ("Zepsuty", back, err));
    auto loud = simpleProfile ("Za glosny");
    loud.channels[0].bands = { { 0, 60.0, 1.0, 9.0 } };
    loud.channels[0].gainDb = 0.0;
    CHECK (mateo::CorrectionProfiles::save (loud).isNotEmpty());
    auto v = mateo::CorrectionProfiles::toVar (loud);
    mateo::CorrectionProfiles::folder().getChildFile ("Recznie.mcorr").replaceWithText (juce::JSON::toString (v));
    CHECK (! mateo::CorrectionProfiles::load ("Recznie", back, err));
    mtest::report ("hand-edited profile refused: " + err.toStdString(), 0.0);
    CHECK (err.contains ("+6 dB"));
    mateo::AcousticSession fresh;
    fresh.save();
}

MTEST (P5_BackgroundNoiseOnTheInterface)
{
    RoomReset rr;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    auto& s = p.acousticSession();
    s.micChannel = Room::kMicInput;
    s.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (std::pow (10.0, (94.0 - Room::kMicK) / 20.0), 94.0), p.currentDeviceName(), "test");
    s.mic = {};
    juce::String err;
    CHECK (! p.startNoiseMeasurement (err));                    // microphone not chosen yet
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));
    CHECK (p.startNoiseMeasurement (err, 6.0));
    bool got = false;
    CHECK (waitFor ([&] { if (! got) got = p.collectNoiseMeasurement(); return got; }, 30000));
    CHECK (s.noiseOctaves.size() == 9 && s.noiseCalibrated);
    // the simulated microphone hiss: white, 1.6e-5 RMS -> each octave carries 0.707 fc / 24 kHz of it
    double worst = 0.0;
    const auto centres = mateo::acoustic::noiseOctaveCentres();
    for (size_t b = 0; b < centres.size(); ++b)
    {
        const double fc = 1000.0 * std::pow (2.0, std::round (std::log2 (centres[b] / 1000.0)));
        const double want = 20.0 * std::log10 (1.6e-5) + 10.0 * std::log10 (0.7071 * fc / 24000.0) + Room::kMicK;
        worst = std::max (worst, std::abs (s.noiseOctaves[b] - want));
        mtest::report ("  noise " + std::to_string (static_cast<int> (centres[b])) + " Hz: measured / expected [dB SPL]", s.noiseOctaves[b]);
        mtest::report ("", want);
    }
    CHECK (worst < 1.0);
    const double nr = mateo::acoustic::noiseRating (s.noiseOctaves);
    mtest::report ("NR of the simulated hiss", nr);
    CHECK (nr > 26.0 && nr < 32.0);
    // the assessment reads it
    const auto a = mateo::acoustic::assessRoom (s.assessmentInput());
    bool found = false;
    for (const auto& c : a.items)
        if (c.name.find ("Szum") != std::string::npos) { found = true; CHECK (c.verdict == mateo::acoustic::Verdict::Fail); }
    CHECK (found);
    p.acoustic().detach();
}

MTEST (P5_MeasureAnalyseCorrectVerify)
{
    RoomReset rr;
    Room::get().reverb = true;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    mateo::GlobalSettings::get().setLoopbackChoice (mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -30.0);
    auto& s = p.acousticSession();
    s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, true, true } };
    s.micChannel = Room::kMicInput;
    s.measurements.clear();
    s.hasProfile = false;
    s.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (std::pow (10.0, (94.0 - Room::kMicK) / 20.0), 94.0), p.currentDeviceName(), "test");
    s.dims = { 5.6, 4.2, 2.7 };
    s.targetId = "flat";
    s.rangeMode = 0;
    s.maxBoostDb = 4.0;
    juce::String err;
    CHECK (! p.startAcousticMeasurement (err, true));            // nothing to verify yet
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));
    auto measure = [&] (bool verify)
    {
        const int rev = p.acousticRevision();
        int expect = 0;
        for (const auto& sp : s.speakers) expect += sp.enabled ? 1 : 0;
        if (! p.startAcousticMeasurement (err, verify)) { mtest::report ("start failed: " + err.toStdString(), 0.0); return false; }
        if (! waitFor ([&] { return ! p.acoustic().busy(); }, 120000)) return false;
        return waitFor ([&] { return p.acousticRevision() >= rev + expect; }, 10000) && p.acoustic().phase() == mateo::AcousticRunner::Phase::Done;
    };
    // two microphone positions
    s.position = 1;
    CHECK (measure (false));
    s.position = 2;
    Room::get().micPosition = 1;
    waitFor ([] { return false; }, 30);
    s.speakers[2].enabled = false;
    CHECK (measure (false));
    Room::get().micPosition = 0;
    s.speakers[2].enabled = true;
    s.position = 1;
    CHECK (s.measurementsOf ("L").size() == 2 && s.measurementsOf ("SUB").size() == 1);

    // analysis and assessment of the simulated room
    const auto in = s.assessmentInput();
    CHECK (in.speakers.size() == 3);
    const auto& L = in.speakers[0];
    const auto centres = mateo::acoustic::decayOctaveCentres();
    for (size_t b = 3; b < 7; ++b)
    {
        mtest::report ("  L decay " + std::to_string (static_cast<int> (centres[b])) + " Hz: T20 [s]", L.decay[b].t20);
        mtest::report ("    EDT / range / truncation", L.decay[b].edt);
        mtest::report ("", L.decay[b].dynamicRangeDb);
        mtest::report ("", L.decay[b].truncationMs);
        CHECK (L.decay[b].reliable);
        // a four-line delay network is not a perfectly diffuse room: its octave decays come out up to
        // about 20 % longer than its design value (the decay analysis itself is checked in M5_DecayTimes)
        CHECK (L.decay[b].t20 > 0.9 * Room::kReverbT60 && L.decay[b].t20 < 1.25 * Room::kReverbT60);
    }
    mtest::report ("  L decay 125 Hz: T20 [s] (room 0.5 s below 150 Hz)", L.decay[1].t20);
    CHECK (L.decay[1].t20 > L.decay[4].t20);
    mtest::report ("L strongest early reflection [dB]", L.reflections.strongestEarlyDb);
    mtest::report ("L its delay [ms] (simulated desk: 3.0 ms, -10.5 dB)", L.reflections.strongestEarlyMs);
    CHECK_NEAR (L.reflections.strongestEarlyMs, 3.0, 0.1);
    CHECK_NEAR (L.reflections.strongestEarlyDb, -10.5, 1.5);
    const auto a = mateo::acoustic::assessRoom (in);
    mtest::report ("assessment: passed / warnings / failed / missing", static_cast<double> (a.passed));
    mtest::report ("", static_cast<double> (a.warned));
    mtest::report ("", static_cast<double> (a.failed));
    mtest::report ("", static_cast<double> (a.missing));
    mtest::report ("assessment: Tm [s]", a.tmMeasured);
    CHECK (a.tmMeasured > 0.9 * Room::kReverbT60 && a.tmMeasured < 1.25 * Room::kReverbT60);
    CHECK (a.items.size() > 15);

    // the correction
    const auto set = p.designRoomCorrection (juce::String::fromUTF8 ("Symulowany pokój"));
    CHECK (set.ok && s.hasProfile);
    CHECK (s.profile.channels.size() == 3);
    for (const auto& c : set.speakers)
    {
        mtest::report (c.name + ": bands / headroom-free gain [dB] / delay [ms]", static_cast<double> (c.bands.size()));
        mtest::report ("", c.gainDb);
        mtest::report ("", c.delayMs);
    }
    CHECK (set.speakers[0].delayMs > set.speakers[1].delayMs - 1e-9 || set.speakers[1].delayMs > 0.0);
    const auto saveErr = p.saveRoomCorrection();
    if (saveErr.isNotEmpty()) mtest::report ("save: " + saveErr.toStdString(), 0.0);
    CHECK (saveErr.isEmpty());
    if (! mateo::CorrectionProfiles::list().contains (juce::String::fromUTF8 ("Symulowany pokój")))
        mtest::report ("profiles: " + mateo::CorrectionProfiles::list().joinIntoString (" | ").toStdString() + " in " + mateo::CorrectionProfiles::folder().getFullPathName().toStdString(), 0.0);
    CHECK (mateo::CorrectionProfiles::list().contains (juce::String::fromUTF8 ("Symulowany pokój")));

    // verification: the speakers play through their correction
    mtest::report ("profile ready for verification", s.hasProfile ? 1.0 : 0.0);
    const bool verified = measure (true);
    if (! verified) mtest::report ("verification failed: " + err.toStdString() + " / " + p.acoustic().statusText().toStdString(), 0.0);
    CHECK (verified);
    if (! verified || s.measurementsOf ("L", true).empty() || s.measurementsOf ("P", true).empty()) { p.acoustic().detach(); return; }
    const auto target = s.target();
    for (const char* name : { "L", "P" })
    {
        std::vector<double> hz0, hz1;
        const auto before = s.averagedResponse (name, hz0);
        const auto after = s.averagedResponse (name, hz1, true);
        CHECK (! after.empty());
        if (after.empty()) continue;
        // compare the same (primary) position
        const auto* m0 = s.measurementsOf (name)[0];
        const auto* m1 = s.measurementsOf (name, true)[0];
        const double e0 = rmsDeviation (m0->result.hz, m0->result.levelDb, target, 35.0, 450.0);
        const double e1 = rmsDeviation (m1->result.hz, m1->result.levelDb, target, 35.0, 450.0);
        mtest::report (std::string (name) + ": deviation 35-450 Hz before / after [dB RMS]", e0);
        mtest::report ("", e1);
        CHECK (e1 < 0.7 * e0);
        const double at50 = mateo::acoustic::valueAt (m0->result.hz, mateo::acoustic::smoothFractional (m0->result.hz, m0->result.levelDb, 6.0), 50.0)
                            - mateo::acoustic::valueAt (m1->result.hz, mateo::acoustic::smoothFractional (m1->result.hz, m1->result.levelDb, 6.0), 50.0);
        mtest::report (std::string (name) + ": the 50 Hz room mode lowered by [dB]", at50);
        CHECK (at50 > 3.0);
    }
    {
        const auto* l1 = s.measurementsOf ("L", true)[0];
        const auto* p1 = s.measurementsOf ("P", true)[0];
        // every sweep has its own level (level check): compare at the same electrical level (etap M6)
        const double raw = midLevel (l1->result.hz, l1->result.levelDb) - midLevel (p1->result.hz, p1->result.levelDb);
        const double d = raw - (l1->result.levelDbfs - p1->result.levelDbfs);
        mtest::report ("after correction: sweep level L / P [dBFS]", l1->result.levelDbfs);
        mtest::report ("", p1->result.levelDbfs);
        mtest::report ("after correction: level L - P at the same sweep level, 300 Hz - 3 kHz [dB]", d);
        CHECK (std::abs (d) < 0.5);
    }
    // the plain measurements are still there and still used for the next design
    CHECK (s.measurementsOf ("L").size() == 2);
    p.acoustic().detach();

    // the profile in MONITOR: what the design predicts is what the plugin does
    auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& q = *qHeap;
    CHECK (q.useCorrectionProfile (juce::String::fromUTF8 ("Symulowany pokój"), err));
    if (q.correctionProfile() == nullptr) return;
    q.monitorState.mode = 1;
    q.monitorState.roomCorrection = true;
    q.prepareToPlay (48000.0, 512);
    const auto& ch = q.correctionProfile()->channels[0];
    const double want = mateo::dsp::eqDb (ch.bands, 50.0, 48000.0) + ch.gainDb;
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer midi;
    double peak = 0.0;
    for (int blk = 0; blk < 300; ++blk)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double t = (blk * 512 + i) / 48000.0;
            b.setSample (0, i, static_cast<float> (0.25 * std::sin (2.0 * 3.141592653589793 * 50.0 * t)));
            b.setSample (1, i, 0.0f);
        }
        q.processBlock (b, midi);
        if (blk > 200) peak = std::max (peak, static_cast<double> (b.getMagnitude (0, 0, 512)));
    }
    mtest::report ("50 Hz through the plugin: measured / designed [dB]", 20.0 * std::log10 (peak / 0.25));
    mtest::report ("", want);
    CHECK_NEAR (20.0 * std::log10 (peak / 0.25), want, 0.3);
    CHECK (q.chain().roomCorrection().running());

    // MIX: the same instance with the correction switched on is bit for bit the one without a profile
    auto mixAHeap = std::make_unique<MateoProcessor>();
    auto& mixA = *mixAHeap;
    auto mixBHeap = std::make_unique<MateoProcessor>();
    auto& mixB = *mixBHeap;
    CHECK (mixA.useCorrectionProfile (juce::String::fromUTF8 ("Symulowany pokój"), err));
    mixA.monitorState.roomCorrection = true;
    mixA.prepareToPlay (48000.0, 512);
    mixB.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> x (2, 512), y (2, 512);
    juce::Random rnd (9);
    bool same = true;
    for (int blk = 0; blk < 60; ++blk)
    {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = rnd.nextFloat() - 0.5f; x.setSample (c, i, v); y.setSample (c, i, v); }
        mixA.processBlock (x, midi);
        mixB.processBlock (y, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) same = same && x.getSample (c, i) == y.getSample (c, i);
    }
    CHECK (same);
    CHECK (! mixA.chain().roomCorrection().running());

    // the project remembers the profile by its name and reads it again
    juce::MemoryBlock st;
    q.getStateInformation (st);
    auto rHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& r = *rHeap;
    r.setStateInformation (st.getData(), static_cast<int> (st.getSize()));
    CHECK (r.correctionProfileName() == juce::String::fromUTF8 ("Symulowany pokój"));
    CHECK (r.correctionProfile() != nullptr);
    CHECK (r.monitorState.roomCorrection.load());
    CHECK (! r.monitorState.correctionCompare.load());
    // a project whose profile file is gone: the name stays, the correction stays off, the reason is given
    juce::ValueTree tree = juce::ValueTree::fromXml (*juce::AudioProcessor::getXmlFromBinary (st.getData(), static_cast<int> (st.getSize())));
    tree.getChildWithName ("Monitor").setProperty ("correctionProfile", "Nie istnieje", nullptr);
    juce::MemoryBlock st2;
    juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), st2);
    auto uHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& u = *uHeap;
    u.setStateInformation (st2.getData(), static_cast<int> (st2.getSize()));
    CHECK (u.correctionProfile() == nullptr);
    CHECK (u.correctionProfileName() == "Nie istnieje");
    CHECK (u.correctionProfileError().isNotEmpty());
}
