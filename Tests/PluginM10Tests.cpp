// Etap M10 plugin-level tests: IMMERSIVE LAB on the simulated interface in a simulated 7.1.4 room whose
// truth is known (the 3D position, the sensitivity and the response of every speaker, the exact time of
// flight to each of the four microphone points). Measured: every speaker at the four points; checked:
// distances, positions (trilateration), the alignment of time and level, the check of the system
// against BS.2051, a verification measured through the calibration, the profile in a DAW 7.1.4 bus
// (every speaker its own delay and gain by name), the session saved and read.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "SimulatedDevice.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/Settings.h"
#include "../Source/Plugin/CorrectionProfiles.h"

#include "../Source/Core/Spatial/Ambisonics.h"

#include <cmath>
#include <random>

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

    struct ImmersiveRoom
    {
        ImmersiveRoom() { Room::get().immersive = true; Room::get().micSlot = 0; Room::get().calibrator = false; Room::get().extraGainDb = 0.0f; }
        ~ImmersiveRoom() { Room::get().immersive = false; Room::get().micSlot = 0; }
    };

    double angleBetween (double az1, double el1, double az2, double el2)
    {
        const auto a = mateo::ambi::direction (az1, el1), b = mateo::ambi::direction (az2, el2);
        return std::acos (std::clamp (a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0)) * 180.0 / 3.141592653589793;
    }

    // a profile of the 7.1.4 system with the given places, delays (k * 0.4 ms) and levels (-0.5 dB * k)
    mateo::monitor::CorrectionProfile systemProfile (const std::function<std::pair<double, double> (const std::string&)>& place)
    {
        mateo::monitor::CorrectionProfile p;
        p.name = "System testowy";
        const auto* l = mateo::ambi::findLayout ("7.1.4");
        for (size_t k = 0; k < l->speakers.size(); ++k)
        {
            mateo::monitor::CorrectionProfile::Channel c;
            c.speaker = l->speakers[k].name;
            c.role = mateo::monitor::roleForSpeaker (c.speaker, l->speakers[k].lfe);
            c.delayMs = 0.4 * static_cast<double> (k);
            c.gainDb = -0.5 * static_cast<double> (k);
            if (! l->speakers[k].lfe)
            {
                const auto pl = place (c.speaker);
                c.placed = true;
                c.az = pl.first;
                c.el = pl.second;
            }
            p.channels.push_back (c);
        }
        std::string err;
        CHECK (p.validate (err));
        return p;
    }

    std::pair<double, double> nominalPlace (const std::string& name)
    {
        for (const auto& sp : mateo::ambi::findLayout ("7.1.4")->speakers) if (sp.name == name) return { sp.az, sp.el };
        return { 0.0, 0.0 };
    }

    // measure every connected speaker of the system at the current point
    bool measureAll (MateoProcessor& p, bool verify = false)
    {
        juce::String err;
        const int rev = p.acousticRevision();
        if (! p.startImmersiveMeasurement (err, verify)) { mtest::report ("start refused: " + err.toStdString(), 0.0); return false; }
        if (! waitFor ([&] { return ! p.acoustic().busy(); }, 300000)) return false;
        const int n = p.acousticSession().immersive.connected();
        return waitFor ([&] { return p.acousticRevision() >= rev + n; }, 10000) && p.acoustic().phase() == mateo::AcousticRunner::Phase::Done;
    }
}

MTEST (P10_ImmersiveSystemSession)
{
    mateo::AcousticSession s;
    CHECK (s.immersive.layoutId == "2.0" && s.immersive.speakers.size() == 2 && s.immersive.speakers[1].outChannel == 1);
    s.immersive.setLayout ("7.1.4", false);
    CHECK (s.immersive.speakers.size() == 12 && s.immersive.speakers[3].isSub && s.immersive.speakers[3].name == "LFE");
    s.immersive.find ("Ltf")->outChannel = 9;
    s.immersive.find ("Ltf")->manual = true;
    s.immersive.find ("Ltf")->manAz = 41.0;
    s.immersive.find ("Ltf")->manEl = 39.0;
    s.immersive.find ("Ptr")->enabled = false;
    s.immersive.spacingM = 0.3;
    s.immersive.slot = 2;
    s.immersive.playThrough = true;
    mateo::StoredMeasurement m;
    m.speaker = "C";
    m.position = 3;
    m.result.ok = true;
    m.result.hz = { 100.0, 1000.0 };
    m.result.levelDb = { 80.0, 81.0 };
    m.result.arrivalMs = 28.123456789;
    m.result.ir = { 0.0f, 1.0f };
    s.immersive.measurements.push_back (m);
    CHECK (s.save());
    mateo::AcousticSession t;
    CHECK (t.load());
    const auto& im = t.immersive;
    CHECK (im.layoutId == "7.1.4" && im.speakers.size() == 12 && im.find ("Ltf")->outChannel == 9 && im.find ("Ltf")->manual);
    CHECK (std::abs (im.find ("Ltf")->manAz - 41.0) < 1e-9 && ! im.find ("Ptr")->enabled && std::abs (im.spacingM - 0.3) < 1e-9 && im.slot == 2 && im.playThrough);
    CHECK (im.measurements.size() == 1 && im.measurement ("C", 2) != nullptr && std::abs (im.measurement ("C", 2)->result.arrivalMs - 28.123456789) < 1e-9);
    CHECK (im.connected() == 11);
    // a smaller layout keeps what was set for the same speakers
    t.immersive.setLayout ("5.1", false);
    CHECK (t.immersive.speakers.size() == 6 && t.immersive.find ("C") != nullptr && t.immersive.find ("Ltf") == nullptr);
    t.immersive.setLayout ("2.0", true);
    CHECK (t.immersive.speakers.size() == 3 && t.immersive.find ("SUB") != nullptr && t.immersive.find ("SUB")->isSub);
    mateo::AcousticSession fresh;
    fresh.save();
}

MTEST (P10_MeasureLocateAndCalibrate714)
{
    ImmersiveRoom room;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    auto& g = mateo::GlobalSettings::get();
    g.setLoopbackChoice (mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -30.0);
    auto& s = p.acousticSession();
    s.micChannel = Room::kMicInput;
    s.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (std::pow (10.0, (94.0 - 124.0) / 20.0), 94.0), p.currentDeviceName(), "test");
    s.targetSpl = 72.0;
    s.maxSpl = 95.0;
    s.maxOutputDbfs = -20.0;
    s.rangeMode = 2;                       // correct 20 Hz - 16 kHz
    s.immersive = mateo::ImmersiveSystem {};
    s.immersive.setLayout ("7.1.4", false);
    s.immersive.spacingM = Room::kSpacing;
    juce::String err;
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int slot = 0; slot < mateo::acoustic::kLocateSlots; ++slot)
    {
        s.immersive.slot = slot;
        Room::get().micSlot = slot;
        waitFor ([] { return false; }, 50);
        CHECK (measureAll (p));
    }
    mtest::report ("12 speakers x 4 points measured in [s] (simulated, faster than real time)", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
    CHECK (s.immersive.measurements.size() == 48);
    const auto a = p.immersiveAnalysis();         // a copy: the cache is replaced after the next measurement
    CHECK (a.timing && a.calibrated && a.correction.ok);
    // distances and positions against the room
    double worstDist = 0.0, worstDir = 0.0, sumDir = 0.0, worstUnc = 0.0;
    int n = 0;
    for (int k = 0; k < Room::kImmersiveSpeakers; ++k)
    {
        const auto& truth = Room::immersiveSpeaker (k);
        const auto* r = a.find (truth.name);
        CHECK (r != nullptr && r->measured && r->slotsMeasured == 4);
        if (r == nullptr) continue;
        if (k == 3)
        {
            // a subwoofer: its onset is smeared by its own low-pass, so it is neither localised nor ranged precisely
            mtest::report ("   LFE: distance from its onset, error [mm] (informative)", 1000.0 * (r->distanceM - Room::immersiveDistance (k, 0)));
            CHECK (! r->located);
            continue;
        }
        worstDist = std::max (worstDist, std::abs (r->distanceM - Room::immersiveDistance (k, 0)));
        CHECK (r->located && r->placeFrom == 2);
        const double e = angleBetween (r->az, r->el, truth.az, truth.el);
        worstDir = std::max (worstDir, e);
        worstUnc = std::max (worstUnc, r->loc.uncertaintyDeg);
        sumDir += e;
        ++n;
    }
    mtest::report ("distance at the centre: largest error [mm] (11 speakers)", 1000.0 * worstDist);
    mtest::report ("position: mean / largest direction error [deg] (11 speakers)", sumDir / std::max (1, n));
    mtest::report ("", worstDir);
    mtest::report ("   largest stated uncertainty [deg]", worstUnc);
    CHECK (worstDist < 0.01 && worstDir < 1.0 && a.located == 11);
    // the alignment: arrivals together, levels matched
    double latest = -1e9, earliest = 1e9;
    for (const auto& r : a.speakers) if (! r.isSub) { latest = std::max (latest, r.arrivalAfterMs); earliest = std::min (earliest, r.arrivalAfterMs); }
    mtest::report ("arrival spread before / after the alignment [us]", a.rawSpreadUs);
    mtest::report ("", 1000.0 * (latest - earliest));
    CHECK (a.rawSpreadUs > 1000.0 && 1000.0 * (latest - earliest) <= 21.0);        // whole samples at 48 kHz
    // the gains of the alignment follow the sensitivities and distances of the room (quietest = 0)
    {
        double worst = 0.0;
        // what the room gives at 500 Hz - 2 kHz: sensitivity, 1 / r, the speaker's own peak / dip
        auto expectedLevel = [] (int k)
        {
            const auto& t = Room::immersiveSpeaker (k);
            double p2 = 0.0;
            int c = 0;
            for (double hz = 500.0; hz <= 2000.0; hz *= std::pow (2.0, 1.0 / 48.0))
            {
                double m2 = 1.0;
                for (const auto& f : Room::immersiveFilters (k, 48000.0)) m2 *= f.magnitudeSquared (hz, 48000.0);
                p2 += m2;
                ++c;
            }
            return t.sensDb + 20.0 * std::log10 (2.0 / Room::immersiveDistance (k, 0)) + 10.0 * std::log10 (p2 / c);
        };
        for (int k = 0; k < Room::kImmersiveSpeakers; ++k)
        {
            if (k == 3) continue;
            const auto* r = a.find (Room::immersiveSpeaker (k).name);
            const auto* q = a.find (Room::immersiveSpeaker (0).name);
            if (r == nullptr || q == nullptr) continue;
            // relative to L: the measured difference of levels against the room's truth
            const double measured = r->levelDb - q->levelDb, truth = expectedLevel (k) - expectedLevel (0);
            worst = std::max (worst, std::abs (measured - truth));
        }
        mtest::report ("level at the centre relative to L, against the room: largest error [dB]", worst);
        CHECK (worst < 0.5);
    }
    // the check against BS.2051 system J: L (28 deg) and Ptf (47 deg) stand outside their ranges
    {
        int azBad = 0;
        bool lBad = false, ptfBad = false;
        for (const auto& c : a.check.speakers)
        {
            if (! c.azOk || ! c.elOk) mtest::report ("   outside: " + c.name, c.azOffBy + 1000.0 * c.elOffBy);
            if (! c.azOk) ++azBad;
            if (c.name == "L") lBad = ! c.azOk;
            if (c.name == "Ptf") ptfBad = ! c.azOk;
        }
        mtest::report ("check of the system: problems found (expected 2: L and Ptf)", a.check.problems);
        for (const auto& sp : a.check.spacings) if (! sp.ok) mtest::report ("   spacing: " + sp.front + "-" + sp.back, sp.deg);
        for (const auto& pr : a.check.pairs) if (! pr.ok) mtest::report ("   pair: " + pr.left, pr.azDiff + 1000.0 * pr.elDiff);
        CHECK (azBad == 2 && lBad && ptfBad && a.check.problems == 2 && a.check.arrivalOk);
        CHECK (a.check.system.find ("system J") != std::string::npos);
        CHECK (a.placed.id == "zmierzony" && a.placed.channels() == 12);
    }
    // a verification through the calibration at the centre
    s.immersive.slot = 0;
    Room::get().micSlot = 0;
    waitFor ([] { return false; }, 50);
    CHECK (measureAll (p, true));
    const auto v = p.immersiveAnalysis();
    mtest::report ("verification through the calibration: arrival spread [us], level spread 500 Hz - 2 kHz [dB]", v.verifySpreadUs);
    mtest::report ("", v.verifyLevelSpreadDb);
    CHECK (v.verifySpreadUs >= 0.0 && v.verifySpreadUs <= 50.0 && v.verifyLevelSpreadDb >= 0.0 && v.verifyLevelSpreadDb < 1.0);
    // the profile: saved, used here, and a DAW 7.1.4 bus gives every speaker its own delay and gain
    CHECK (p.makeImmersiveProfile ("Studio 7.1.4").isEmpty());
    CHECK (p.correctionProfileName() == "Studio 7.1.4" && p.immersiveProfileName() == "Studio 7.1.4");
    mateo::monitor::CorrectionProfile prof;
    CHECK (mateo::CorrectionProfiles::load ("Studio 7.1.4", prof, err));
    CHECK (prof.channels.size() == 12);
    // the measured places go with the profile (a Cubase instance decodes to them)
    {
        CHECK (prof.hasPlacedSystem());
        double worst = 0.0;
        for (const auto& c : prof.channels)
            for (int k = 0; k < Room::kImmersiveSpeakers; ++k)
                if (c.speaker == Room::immersiveSpeaker (k).name && k != 3)
                    worst = std::max (worst, angleBetween (c.az, c.el, Room::immersiveSpeaker (k).az, Room::immersiveSpeaker (k).el));
        mtest::report ("profile: the places of the speakers, largest error [deg]", worst);
        CHECK (worst < 0.01);
    }
    auto dawHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& daw = *dawHeap;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::create7point1point4());
    l.outputBuses.add (juce::AudioChannelSet::create7point1point4());
    CHECK (daw.setBusesLayout (l));
    daw.setRateAndBufferSizeDetails (48000.0, 256);
    daw.prepareToPlay (48000.0, 256);
    CHECK (daw.useCorrectionProfile ("Studio 7.1.4", err));
    daw.monitorState.mode = 1;
    daw.monitorState.roomCorrection = true;
    CHECK (daw.chain().roomCorrection().correctedChannels() == 12);
    // an impulse on every channel: each comes out after the delay of its own speaker
    juce::AudioBuffer<float> b (12, 256);
    juce::MidiBuffer midi;
    std::vector<int> at (12, -1);
    for (int blk = 0; blk < 60; ++blk)
    {
        b.clear();
        if (blk == 30) for (int c = 0; c < 12; ++c) b.setSample (c, 0, 0.1f);
        daw.processBlock (b, midi);
        if (blk >= 30)
            for (int c = 0; c < 12; ++c)
                for (int i = 0; i < 256; ++i)
                    if (at[static_cast<size_t> (c)] < 0 && std::abs (b.getSample (c, i)) > 0.002f) at[static_cast<size_t> (c)] = (blk - 30) * 256 + i;
    }
    bool delaysOk = true;
    int checkedDelays = 0;
    for (int c = 0; c < 12; ++c)
    {
        // the bus order is JUCE's (L P C LFE Lss Pss Ltf Ptf Ltr Ptr Lrs Prs): the speaker by its channel type
        const auto name = juce::String (MateoProcessor::speakerNameOf (daw.getBus (false, 0)->getCurrentLayout().getTypeOfChannel (c)));
        const auto* r = v.find (name);
        if (r == nullptr || name == "LFE") continue;     // the LFE goes through its low-pass: no clean onset
        const int expect = static_cast<int> (std::lround (r->delayMs * 48.0));
        if (std::abs (at[static_cast<size_t> (c)] - expect) > 2)
        {
            mtest::report ("   channel " + name.toStdString() + ": impulse at [samples], expected", at[static_cast<size_t> (c)]);
            mtest::report ("", expect);
        }
        delaysOk = delaysOk && std::abs (at[static_cast<size_t> (c)] - expect) <= 2;
        ++checkedDelays;
    }
    CHECK (delaysOk && checkedDelays == 11);
    // the session keeps it all
    mateo::AcousticSession reread;
    CHECK (reread.load());
    CHECK (reread.immersive.layoutId == "7.1.4" && reread.immersive.measurements.size() == 48 + 12);
    const auto again = reread.immersiveAnalysis (48000.0);
    CHECK (again.located == 11 && std::abs (again.find ("Ltr")->az - a.find ("Ltr")->az) < 1e-6);
    mateo::AcousticSession fresh;
    fresh.save();
}

// Standalone: "graj przez cały system" - the program on L / P, the scene decoded to every speaker of the
// system (the nominal layout, then the measured places of the profile), the correction by name
MTEST (P10_StandalonePlaysTheWholeSystem)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    juce::BigInteger outs;
    outs.setRange (0, 16, true);
    p.setSpeakerRoutingForTesting (outs);
    auto& s = p.acousticSession();
    s.immersive = mateo::ImmersiveSystem {};
    s.immersive.setLayout ("7.1.4", false);
    for (size_t k = 0; k < s.immersive.speakers.size(); ++k) s.immersive.speakers[k].outChannel = static_cast<int> (k) + 2;
    s.immersive.playThrough = true;
    s.phonesOut = 14;
    s.micChannel = 2;                         // the measurement microphone (never played); the program on inputs 1-2
    p.setProgramChoice ({ 0, 0, {}, {} });
    p.monitorState.mode = 1;
    p.setRateAndBufferSizeDetails (48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    p.refreshSpeakerRouting();
    p.rebuildSpatial();
    CHECK (p.immersiveRouting() && p.systemChannels() == 12);
    CHECK (p.systemChannelName (0) == "L" && p.systemChannelName (1) == "P" && p.systemChannelName (3) == "LFE");
    CHECK (p.routedOutput (MateoProcessor::kRouteL) == 2 && p.routedOutput (MateoProcessor::kRouteP) == 3 && p.routedOutput (MateoProcessor::kRouteSub) == 5 && p.subwooferRouted());
    mtest::report ("Standalone, whole system: " + p.busLayoutName().toStdString(), 0.0);
    juce::AudioBuffer<float> b (16, 256);
    juce::MidiBuffer midi;
    std::array<double, 16> e {};
    auto run = [&] (int blocks, bool program)
    {
        e.fill (0.0);
        for (int blk = 0; blk < blocks; ++blk)
        {
            b.clear();
            if (program)
                for (int i = 0; i < 256; ++i)
                {
                    const double t = (blk * 256 + i) / 48000.0;
                    b.setSample (0, i, static_cast<float> (0.2 * std::sin (2.0 * 3.141592653589793 * 1000.0 * t)));
                    b.setSample (1, i, static_cast<float> (0.1 * std::sin (2.0 * 3.141592653589793 * 1000.0 * t)));
                }
            p.processBlock (b, midi);
            if (blk >= blocks / 2)
                for (int c = 0; c < 16; ++c)
                    for (int i = 0; i < 256; ++i) e[static_cast<size_t> (c)] += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
        }
    };
    // the program: on L and P only
    run (80, true);
    double others = 0.0;
    for (int c = 0; c < 16; ++c) if (c != 2 && c != 3) others = std::max (others, e[static_cast<size_t> (c)]);
    mtest::report ("program: rms L / P outputs", std::sqrt (e[2] / (40 * 256)));
    mtest::report ("", std::sqrt (e[3] / (40 * 256)));
    CHECK (std::abs (std::sqrt (e[2] / (40 * 256)) - 0.2 / std::sqrt (2.0)) < 0.002 && std::abs (std::sqrt (e[3] / (40 * 256)) - 0.1 / std::sqrt (2.0)) < 0.002 && others == 0.0);
    // the scene: a source at 90 deg plays from Lss (output 7), a source at -135 / 45 from Ptr (output 14)
    auto o = p.spatialOptions();
    o.sceneKind = 0;
    o.sceneAz = 90.0;
    o.sceneEl = 0.0;
    p.setSpatialOptions (o);
    p.sceneAudition = true;
    run (80, false);
    auto best = [&e]
    {
        size_t m = 0;
        double total = 0.0;
        for (size_t c = 0; c < e.size(); ++c) { total += e[c]; if (e[c] > e[m]) m = c; }
        return std::make_pair (static_cast<int> (m), total > 0.0 ? e[m] / total : 0.0);
    };
    auto [b1, share1] = best();
    mtest::report ("scene at 90 deg, nominal 7.1.4: energy share of Lss", share1);
    CHECK (b1 == 6 && share1 > 0.5 && e[0] == 0.0 && e[1] == 0.0 && e[15] == 0.0);
    o.sceneAz = -135.0;
    o.sceneEl = 45.0;
    p.setSpatialOptions (o);
    run (80, false);
    CHECK (best().first == 13);
    // a profile with the measured places: Lss stands at 70 deg; a source at 70 deg now plays from it
    o.sceneAz = 70.0;
    o.sceneEl = 0.0;
    p.setSpatialOptions (o);
    run (80, false);
    const double nominalShare = e[6] / std::max (1e-30, [&e] { double t = 0.0; for (auto x : e) t += x; return t; }());
    p.useCorrectionProfile (systemProfile ([] (const std::string& n) { return n == "Lss" ? std::make_pair (70.0, 0.0) : nominalPlace (n); }));
    CHECK (p.hasSystemLayout() && p.systemLayoutObject()->speakers[4].az == 70.0);
    run (80, false);
    auto [b2, share2] = best();
    mtest::report ("scene at 70 deg: share of Lss, nominal place (90) / measured place (70)", nominalShare);
    mtest::report ("", share2);
    CHECK (b2 == 6 && share2 > nominalShare + 0.1);
    // the correction by name: with it on, the program on L is delayed by 0 ms and P by 0.4 ms
    p.sceneAudition = false;
    p.monitorState.roomCorrection = true;
    {
        std::array<int, 2> at { -1, -1 };
        for (int blk = 0; blk < 40; ++blk)
        {
            b.clear();
            if (blk == 20) { b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); }
            p.processBlock (b, midi);
            if (blk >= 20)
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 256; ++i)
                        if (at[static_cast<size_t> (c)] < 0 && std::abs (b.getSample (c + 2, i)) > 0.01f) at[static_cast<size_t> (c)] = (blk - 20) * 256 + i;
        }
        mtest::report ("correction by name: impulse on L / P outputs after [samples]", at[0]);
        mtest::report ("", at[1]);
        CHECK (at[0] == 0 && std::abs (at[1] - 19) <= 1);
    }
    CHECK (p.chain().roomCorrection().correctedChannels() == 12);
    // headphones: the ears on the headphone outputs, the rest silent
    p.monitorState.headphones = true;
    p.refreshSpeakerRouting();
    CHECK (p.routedOutput (MateoProcessor::kRouteL) == 14 && p.routedOutput (MateoProcessor::kRouteP) == 15 && p.systemRoutedOutput (2) == -1 && ! p.subwooferRouted());
    p.monitorState.headphones = false;
    p.refreshSpeakerRouting();
    // "graj przez cały system" off: back to L / P / SUB of ACOUSTIC LAB
    p.setImmersivePlayThrough (false);
    CHECK (! p.immersiveRouting() && p.systemChannels() == 0 && p.numMonitorChannels() == 3);
    p.setImmersivePlayThrough (true);
    CHECK (p.immersiveRouting() && p.systemChannels() == 12 && p.routedOutput (MateoProcessor::kRouteL) == 2);
    // a system without L / P connected cannot play this way
    s.immersive.find ("P")->outChannel = -1;
    p.refreshImmersiveRouting();
    CHECK (! p.immersiveRouting());
    p.clearCorrectionProfile();
    mateo::AcousticSession fresh;
    fresh.save();
}

// a DAW Ambisonics bus in MONITOR decodes to "Twój system": the measured places of the profile, and every
// output gets the delay and level of its own speaker; MIX stays bit for bit
MTEST (P10_DawDecodesToYourSystem)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::ambisonic (3));
    l.outputBuses.add (juce::AudioChannelSet::ambisonic (3));
    CHECK (p.setBusesLayout (l));
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    auto o = p.spatialOptions();
    o.layout = "zmierzony";
    p.setSpatialOptions (o);
    // no profile with places yet: 7.1.4, said in the status
    CHECK (p.spatialLayout() == mateo::ambi::findLayout ("7.1.4") && ! p.systemCorrectionActive());
    CHECK (p.spatialStatus().contains ("IMMERSIVE LAB"));
    p.useCorrectionProfile (systemProfile ([] (const std::string& n) { return n == "Lss" ? std::make_pair (70.0, 0.0) : nominalPlace (n); }));
    CHECK (p.spatialLayout() == p.systemLayoutObject() && p.systemCorrectionActive());
    CHECK (p.spatialOptions().layout == "zmierzony");
    juce::AudioBuffer<float> b (16, 512);
    juce::MidiBuffer midi;
    // MIX: untouched
    {
        p.monitorState.mode = 0;
        juce::Random rnd (3);
        bool same = true;
        for (int blk = 0; blk < 10; ++blk)
        {
            for (int c = 0; c < 16; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, rnd.nextFloat() - 0.5f);
            juce::AudioBuffer<float> copy (b);
            p.processBlock (b, midi);
            for (int c = 0; c < 16; ++c) same = same && std::memcmp (b.getReadPointer (c), copy.getReadPointer (c), 512 * sizeof (float)) == 0;
        }
        CHECK (same);
    }
    // MONITOR: an omnidirectional impulse (W only) reaches every speaker; each comes after its own delay
    p.monitorState.mode = 1;
    auto impulse = [&] (std::array<int, 16>& at, std::array<double, 16>& peak)
    {
        at.fill (-1);
        peak.fill (0.0);
        for (int blk = 0; blk < 30; ++blk)
        {
            b.clear();
            if (blk == 15) b.setSample (0, 0, 0.25f);
            p.processBlock (b, midi);
            if (blk >= 15)
                for (int c = 0; c < 16; ++c)
                    for (int i = 0; i < 512; ++i)
                    {
                        const double v = std::abs (b.getSample (c, i));
                        if (v > peak[static_cast<size_t> (c)]) { peak[static_cast<size_t> (c)] = v; at[static_cast<size_t> (c)] = (blk - 15) * 512 + i; }
                    }
        }
    };
    std::array<int, 16> at0 {}, at1 {};
    std::array<double, 16> pk0 {}, pk1 {};
    p.monitorState.roomCorrection = false;
    impulse (at0, pk0);
    p.monitorState.roomCorrection = true;
    impulse (at1, pk1);
    bool delaysOk = true, gainsOk = true;
    double worstGain = 0.0;
    for (int k = 0; k < 12; ++k)
    {
        if (k == 3) continue;                          // LFE: the decoder gives it nothing
        const int expect = static_cast<int> (std::lround (0.4 * k * 48.0));
        delaysOk = delaysOk && at0[static_cast<size_t> (k)] == 0 && at1[static_cast<size_t> (k)] == expect;
        const double g = 20.0 * std::log10 (pk1[static_cast<size_t> (k)] / std::max (1e-30, pk0[static_cast<size_t> (k)]));
        worstGain = std::max (worstGain, std::abs (g - (-0.5 * k)));
        gainsOk = gainsOk && pk0[static_cast<size_t> (k)] > 1e-4;
    }
    mtest::report ("Twój system in a DAW bus: largest level error of the outputs [dB]", worstGain);
    CHECK (delaysOk && gainsOk && worstGain < 0.01);
    CHECK (p.systemCorrection().correctedChannels() == 12 && p.getLatencySamples() == 0);
    CHECK (pk1[12] == 0.0 && pk1[15] == 0.0);
    // the decoder follows the measured places: a source at 70 deg plays from Lss (channel 5)
    {
        p.monitorState.roomCorrection = false;
        double y[mateo::ambi::kMaxChannels];
        mateo::ambi::sh (3, 70.0, 0.0, mateo::ambi::Norm::SN3D, y);
        std::array<double, 16> e {};
        std::mt19937 g (4);
        std::normal_distribution<double> nd (0.0, 0.05);
        for (int blk = 0; blk < 40; ++blk)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double v = nd (g);
                for (int c = 0; c < 16; ++c) b.setSample (c, i, static_cast<float> (v * y[c]));
            }
            p.processBlock (b, midi);
            if (blk >= 20) for (int c = 0; c < 16; ++c) for (int i = 0; i < 512; ++i) e[static_cast<size_t> (c)] += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
        }
        size_t m = 0;
        double total = 0.0;
        for (size_t c = 0; c < 16; ++c) { total += e[c]; if (e[c] > e[m]) m = c; }
        mtest::report ("source at 70 deg: energy share of Lss (measured at 70)", e[4] / total);
        CHECK (m == 4 && e[4] / total > 0.5);
    }
    // the cost: 10 s of a 3rd-order scene decoded to "Twój system", every output corrected (MIKS: FIR, mixed phase)
    {
        p.monitorState.roomCorrection = true;
        p.monitorState.mixingWork = true;
        p.monitorState.bassManagement = true;
        p.setPhaseMode (1);
        for (int blk = 0; blk < 20; ++blk) p.processBlock (b, midi);
        juce::Random rnd (5);
        for (int c = 0; c < 16; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.05f * (rnd.nextFloat() - 0.5f));
        juce::AudioBuffer<float> in (b);
        const int blocks = static_cast<int> (10.0 * 48000.0 / 512.0);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int blk = 0; blk < blocks; ++blk) { b.makeCopyOf (in, true); p.processBlock (b, midi); }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        mtest::report ("cost: 3rd order -> Twój system 12 outputs, FIR correction + bass management [% of one core]", 100.0 * ms / 10000.0);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);      // the latency goes to the DAW from the message thread
        CHECK (p.getLatencySamples() == p.systemCorrection().firLatency() && p.getLatencySamples() > 0);
        mtest::report ("   latency reported to the DAW in MIKS [samples]", p.getLatencySamples());
        p.monitorState.mixingWork = false;
        p.monitorState.bassManagement = false;
        p.monitorState.roomCorrection = false;
    }
    // another layout: no correction of the outputs
    o.layout = "7.1.4";
    p.setSpatialOptions (o);
    CHECK (! p.systemCorrectionActive());
    // the profile removed: back to 7.1.4 for "zmierzony"
    o.layout = "zmierzony";
    p.setSpatialOptions (o);
    CHECK (p.systemCorrectionActive());
    p.clearCorrectionProfile();
    CHECK (! p.hasSystemLayout() && ! p.systemCorrectionActive() && p.spatialLayout() == mateo::ambi::findLayout ("7.1.4"));
}
