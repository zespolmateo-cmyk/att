// Etap M6 plugin-level tests: profile files with the subwoofer alignment, responses compared at the same
// electrical level (regression: every speaker is measured at its own sweep level), the whole path
// measure -> design -> align in the simulated room checked against the exact model of that room,
// NAGRANIE / MIKS with the latency reported to the host on a 3.1 bus, bass management in MONITOR and
// never in MIX, the Standalone speaker outputs (L, P, SUB where ACOUSTIC LAB says, nothing else) and
// the project remembering every M6 setting.
#include "TestFramework.h"
#include "SimulatedDevice.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/Settings.h"
#include "../Source/Plugin/CorrectionProfiles.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>

namespace
{
    using mateo::testing::Room;
    using cd = std::complex<double>;
    constexpr double kPi = 3.141592653589793;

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

    juce::AudioProcessor::BusesLayout layoutOf (const juce::AudioChannelSet& s)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (s);
        l.outputBuses.add (s);
        return l;
    }
    juce::AudioChannelSet threePointOne()
    {
        using CS = juce::AudioChannelSet;
        return CS::channelSetWithChannels ({ CS::left, CS::right, CS::centre, CS::LFE });
    }

    cd biq (const mateo::dsp::BiquadCoeffs& k, double f, double fs)
    {
        const cd z1 = std::polar (1.0, -2.0 * kPi * f / fs), z2 = z1 * z1;
        return (k.b0 + k.b1 * z1 + k.b2 * z2) / (1.0 + k.a1 * z1 + k.a2 * z2);
    }
    // the exact response of a simulated speaker at the microphone (common factors left out)
    cd roomTruth (int spk, double f, double fs)
    {
        cd h = std::polar (1.0, -2.0 * kPi * f * Room::flightSamples (spk, fs) / fs);
        for (const auto& k : Room::speakerFilters (spk, fs)) h *= biq (k, f, fs);
        const double tau = std::lround (Room::reflectionMs (spk) * 1e-3 * fs) / fs;
        return h * (1.0 + Room::reflectionGain (spk) * std::polar (1.0, -2.0 * kPi * f * tau));
    }
}

MTEST (P6_ProfileWithBassAlignment)
{
    mateo::monitor::CorrectionProfile p;
    p.name = "M6 profil";
    p.target = "flat";
    for (auto r : { mateo::monitor::ChannelRole::Left, mateo::monitor::ChannelRole::Right, mateo::monitor::ChannelRole::Lfe })
    {
        mateo::monitor::CorrectionProfile::Channel c;
        c.speaker = r == mateo::monitor::ChannelRole::Lfe ? "SUB" : (r == mateo::monitor::ChannelRole::Left ? "L" : "P");
        c.role = r;
        c.bands = { { 0, 50.0, 5.0, -6.0 } };
        p.channels.push_back (c);
    }
    for (int m = 0; m < 3; ++m)
        for (double hz : mateo::acoustic::crossoverChoices())
        {
            mateo::monitor::BassAlignment a;
            a.hz = hz;
            a.phaseMode = m;
            a.subDelayMs = 0.25 * m;
            a.mainsDelayMs = hz / 100.0;
            a.invert = m == 1;
            a.lossBeforeDb = 3.0;
            a.lossAfterDb = 0.2;
            p.bass.push_back (a);
        }
    CHECK (mateo::CorrectionProfiles::save (p).isEmpty());
    mateo::monitor::CorrectionProfile back;
    juce::String err;
    CHECK (mateo::CorrectionProfiles::load ("M6 profil", back, err));
    CHECK (back.bass.size() == 21);
    const auto* a = back.alignmentFor (100.0, 1);
    CHECK (a != nullptr);
    if (a != nullptr)
    {
        CHECK_NEAR (a->mainsDelayMs, 1.0, 1e-12);
        CHECK_NEAR (a->subDelayMs, 0.25, 1e-12);
        CHECK (a->invert);
        CHECK_NEAR (a->lossAfterDb, 0.2, 1e-12);
    }
    // a profile of version 3.3 (no alignment) is read as before
    auto v = mateo::CorrectionProfiles::toVar (p);
    v.getDynamicObject()->removeProperty ("bass");
    CHECK (mateo::CorrectionProfiles::fromVar (v, back, err));
    CHECK (back.bass.empty() && back.channels.size() == 3);
    // an alignment beyond 20 ms is refused
    p.bass[0].mainsDelayMs = 30.0;
    CHECK (! mateo::CorrectionProfiles::fromVar (mateo::CorrectionProfiles::toVar (p), back, err));
    mtest::report ("refused: " + err.toStdString(), 0.0);
}

MTEST (P6_ResponsesAtTheSameElectricalLevel)
{
    // the same speaker measured twice: once with the sweep at -20 dBFS, once 6 dB louder (the level
    // check of a less sensitive speaker). The response the correction designer gets must be the same.
    mateo::AcousticSession s;
    s.speakers = { { "L", 0, true, false }, { "P", 1, true, false } };
    auto mk = [] (const char* name, double sweepDbfs)
    {
        mateo::StoredMeasurement m;
        m.speaker = name;
        m.position = 1;
        m.result.ok = true;
        m.result.levelDbfs = sweepDbfs;
        m.result.hz = mateo::acoustic::logGrid (20.0, 20000.0, 48);
        for (size_t k = 0; k < m.result.hz.size(); ++k) m.result.levelDb.push_back (90.0 + sweepDbfs + 20.0);
        return m;
    };
    s.measurements.push_back (mk ("L", -20.0));
    s.measurements.push_back (mk ("P", -14.0));
    std::vector<double> hzL, hzP;
    const auto l = s.averagedResponse ("L", hzL), r = s.averagedResponse ("P", hzP);
    CHECK (! l.empty() && l.size() == r.size());
    double worst = 0.0;
    for (size_t k = 0; k < l.size(); ++k) worst = std::max (worst, std::abs (l[k] - r[k]));
    mtest::report ("same speaker, sweeps 6 dB apart: response difference [dB]", worst);
    CHECK (worst < 1e-9);
    // and the designer sees two equal speakers: no level trim between them
    const auto set = mateo::acoustic::designCorrection (s.correctionInputs(), *mateo::acoustic::findTarget ("flat"), s.correctionOptions (48000.0));
    CHECK (set.ok);
    if (set.speakers.size() == 2) CHECK_NEAR (set.speakers[0].trimDb - set.speakers[1].trimDb, 0.0, 1e-6);
}

MTEST (P6_MeasureDesignAlignInTheSimulatedRoom)
{
    RoomReset rr;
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
    s.targetId = "flat";
    s.rangeMode = 0;
    s.position = 1;
    juce::String err;
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));
    const int rev = p.acousticRevision();
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 120000));
    CHECK (waitFor ([&] { return p.acousticRevision() >= rev + 3; }, 10000));
    p.acoustic().detach();
    for (const char* n : { "L", "P", "SUB" })
        if (! s.measurementsOf (n).empty()) mtest::report (std::string (n) + ": sweep level [dBFS]", s.measurementsOf (n)[0]->result.levelDbfs);
    const auto set = p.designRoomCorrection (juce::String::fromUTF8 ("Symulacja M6"));
    CHECK (set.ok && s.hasProfile);
    const auto& prof = s.profile;
    CHECK (prof.bass.size() == 21);
    const auto* a = prof.alignmentFor (80.0, 0);
    CHECK (a != nullptr);
    if (a == nullptr) return;
    mtest::report ("80 Hz: loss before / after [dB]", a->lossBeforeDb);
    mtest::report ("", a->lossAfterDb);
    mtest::report ("80 Hz: subwoofer / mains delay [ms], inverted", a->subDelayMs);
    mtest::report ("", a->mainsDelayMs);
    mtest::report ("", a->invert ? 1.0 : 0.0);
    CHECK (a->lossAfterDb <= a->lossBeforeDb);
    // the exact room: the alignment from the measurement is as good as the best one of the true model
    const double fs = 48000.0;
    auto exactLoss = [&] (double rel, bool inv)
    {
        const auto hp = mateo::monitor::BassManager::highPass (80.0, fs), lp = mateo::monitor::BassManager::lowPass (80.0, fs);
        double sum = 0.0;
        int n = 0;
        for (double f : mateo::acoustic::logGrid (25.0, 260.0, 48))
        {
            if (f < 40.0 * 0.999 || f > 160.0 * 1.001) continue;
            cd m {}, sub {};
            for (const auto& c : prof.channels)
            {
                const int spk = c.speaker == "L" ? 0 : (c.speaker == "P" ? 1 : 2);
                const cd h = roomTruth (spk, f, fs) * mateo::acoustic::correctionResponse (c.bands, c.gainDb, c.delayMs, 0, f, fs);
                if (spk == 2) sub = 2.0 * h * biq (lp, f, fs) * biq (lp, f, fs);
                else m += h * biq (hp, f, fs) * biq (hp, f, fs);
            }
            const double om = 2.0 * kPi * f * rel * 0.001;
            const cd t = m * std::polar (1.0, std::min (0.0, om)) + sub * (inv ? -1.0 : 1.0) * std::polar (1.0, -std::max (0.0, om));
            sum += 20.0 * std::log10 ((std::abs (m) + std::abs (sub)) / std::abs (t));
            ++n;
        }
        return sum / n;
    };
    double best = 1e9;
    for (int inv = 0; inv < 2; ++inv)
        for (double r = -20.0; r <= 20.0; r += 0.02) best = std::min (best, exactLoss (r, inv == 1));
    const double got = exactLoss (a->subDelayMs - a->mainsDelayMs, a->invert);
    mtest::report ("exact room: loss with the measured alignment / best possible [dB]", got);
    mtest::report ("", best);
    CHECK (got <= best + 0.1);
    CHECK (std::abs (got - a->lossAfterDb) < 0.3);
    CHECK (p.saveRoomCorrection().isEmpty());
}

MTEST (P6_RecordingMixingAndBassManagementOnA31Bus)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    CHECK (p.checkBusesLayoutSupported (layoutOf (threePointOne())));
    CHECK (p.setBusesLayout (layoutOf (threePointOne())));
    juce::String err;
    CHECK (p.useCorrectionProfile (juce::String::fromUTF8 ("Symulacja M6"), err));
    if (p.correctionProfile() == nullptr) { mtest::report ("profile missing: " + err.toStdString(), 0.0); return; }
    p.monitorState.mode = 1;
    p.monitorState.roomCorrection = true;
    p.monitorState.bassManagement = true;
    p.monitorState.crossoverHz = 80;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    CHECK (p.numMonitorChannels() == 4);
    CHECK (p.getLatencySamples() == 0);                                  // NAGRANIE
    juce::AudioBuffer<float> b (4, 512);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks, double hz)
    {
        double sub = 0.0, left = 0.0;
        for (int blk = 0; blk < blocks; ++blk)
        {
            b.clear();
            for (int i = 0; i < 512; ++i)
            {
                const float v = static_cast<float> (0.2 * std::sin (2.0 * kPi * hz * (blk * 512 + i) / 48000.0));
                b.setSample (0, i, v);
                b.setSample (1, i, v);
            }
            p.processBlock (b, midi);
            if (blk > blocks / 2) { sub = std::max (sub, static_cast<double> (b.getMagnitude (3, 0, 512))); left = std::max (left, static_cast<double> (b.getMagnitude (0, 0, 512))); }
        }
        return std::make_pair (left, sub);
    };
    const auto lo = run (120, 40.0);
    mtest::report ("NAGRANIE, 40 Hz in L+P: L / SUB peak", lo.first);
    mtest::report ("", lo.second);
    CHECK (lo.second > 4.0 * lo.first);                                // the low end went to the subwoofer
    CHECK (p.chain().roomCorrection().bassRunning() && p.chain().roomCorrection().bassAligned());
    const auto hi = run (60, 1000.0);
    CHECK (hi.first > 20.0 * hi.second);
    // MIKS: the FIR latency is reported to the host (asynchronously, like the analog machine)
    p.monitorState.mixingWork = true;
    run (4, 1000.0);
    CHECK (waitFor ([&] { return p.getLatencySamples() == 2304; }, 3000));
    mtest::report ("MIKS (MIESZANA) latency reported [samples]", p.getLatencySamples());
    CHECK (p.reportedLatencySamples() == 2304);
    p.setPhaseMode (2);
    run (4, 1000.0);
    CHECK (waitFor ([&] { return p.getLatencySamples() == 17408; }, 3000));
    mtest::report ("MIKS (LINIOWA) latency reported [samples]", p.getLatencySamples());
    run (60, 1000.0);
    CHECK (p.chain().roomCorrection().firRunning());
    p.monitorState.mixingWork = false;
    run (4, 1000.0);
    CHECK (waitFor ([&] { return p.getLatencySamples() == 0; }, 3000));
    // the project remembers every M6 setting
    p.monitorState.mixingWork = true;
    p.monitorState.crossoverHz = 100;
    p.monitorState.lfePlus10 = true;
    juce::MemoryBlock st;
    p.getStateInformation (st);
    auto qHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& q = *qHeap;
    q.setStateInformation (st.getData(), static_cast<int> (st.getSize()));
    CHECK (q.monitorState.mixingWork.load() && q.monitorState.bassManagement.load() && q.monitorState.lfePlus10.load());
    CHECK (q.monitorState.crossoverHz.load() == 100);
    CHECK (q.phaseMode() == 2);
    // MIX: bit for bit the analog machine, bass management or not
    auto mixAHeap = std::make_unique<MateoProcessor>();
    auto& mixA = *mixAHeap;
    auto mixBHeap = std::make_unique<MateoProcessor>();
    auto& mixB = *mixBHeap;
    mixA.setBusesLayout (layoutOf (threePointOne()));
    mixB.setBusesLayout (layoutOf (threePointOne()));
    CHECK (mixA.useCorrectionProfile (juce::String::fromUTF8 ("Symulacja M6"), err));
    mixA.monitorState.roomCorrection = true;
    mixA.monitorState.bassManagement = true;
    mixA.monitorState.mixingWork = true;
    for (auto* x : { &mixA, &mixB }) { x->setRateAndBufferSizeDetails (48000.0, 512); x->prepareToPlay (48000.0, 512); }
    CHECK (mixA.getLatencySamples() == mixB.getLatencySamples());
    juce::AudioBuffer<float> ba (4, 512), bb (4, 512);
    juce::Random rnd (5);
    bool same = true;
    for (int blk = 0; blk < 30; ++blk)
    {
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < 512; ++i) { const float v = rnd.nextFloat() - 0.5f; ba.setSample (c, i, v); bb.setSample (c, i, v); }
        mixA.processBlock (ba, midi);
        mixB.processBlock (bb, midi);
        for (int c = 0; c < 4; ++c) same = same && std::memcmp (ba.getReadPointer (c), bb.getReadPointer (c), 512 * sizeof (float)) == 0;
    }
    CHECK (same);
}

MTEST (P6_StandaloneSpeakerOutputs)
{
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    juce::BigInteger outs;
    outs.setRange (0, 16, true);
    p.setSpeakerRoutingForTesting (outs);
    auto& s = p.acousticSession();
    s.speakers = { { "L", 4, true, false }, { "P", 5, true, false }, { "SUB", 6, true, true } };
    CHECK (p.checkBusesLayoutSupported (layoutOf (juce::AudioChannelSet::discreteChannels (16))));
    p.monitorState.mode = 1;
    p.setRateAndBufferSizeDetails (48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    p.refreshSpeakerRouting();
    CHECK (p.speakerRouting());
    CHECK (p.routedOutput (MateoProcessor::kRouteL) == 4 && p.routedOutput (MateoProcessor::kRouteP) == 5 && p.routedOutput (MateoProcessor::kRouteSub) == 6);
    mtest::report ("Standalone outputs: " + p.busLayoutName().toStdString(), 0.0);
    juce::AudioBuffer<float> b (16, 256);
    juce::MidiBuffer midi;
    juce::Random rnd (2);
    auto run = [&] (int blocks, double hz, std::array<double, 16>& peak)
    {
        peak.fill (0.0);
        for (int blk = 0; blk < blocks; ++blk)
        {
            b.clear();
            for (int i = 0; i < 256; ++i)
            {
                const double t = (blk * 256 + i) / 48000.0;
                b.setSample (0, i, static_cast<float> (0.2 * std::sin (2.0 * kPi * hz * t)));
                b.setSample (1, i, static_cast<float> (0.1 * std::sin (2.0 * kPi * hz * t)));
                b.setSample (2, i, rnd.nextFloat() - 0.5f);                 // the measurement microphone
            }
            p.processBlock (b, midi);
            if (blk > blocks / 2)
                for (int c = 0; c < 16; ++c) peak[static_cast<size_t> (c)] = std::max (peak[static_cast<size_t> (c)], static_cast<double> (b.getMagnitude (c, 0, 256)));
        }
    };
    std::array<double, 16> pk {};
    run (100, 1000.0, pk);
    mtest::report ("1 kHz: outputs 5 / 6 / 7", pk[4]);
    mtest::report ("", pk[5]);
    mtest::report ("", pk[6]);
    CHECK_NEAR (pk[4], 0.2, 0.002);
    CHECK_NEAR (pk[5], 0.1, 0.002);
    double others = 0.0;
    for (int c = 0; c < 16; ++c) if (c != 4 && c != 5) others = std::max (others, pk[static_cast<size_t> (c)]);
    CHECK (others == 0.0);                                    // the microphone input never reaches a speaker
    // bass management: 40 Hz from L and P goes to the subwoofer output
    p.monitorState.bassManagement = true;
    run (200, 40.0, pk);
    mtest::report ("40 Hz with bass management: L / SUB output", pk[4]);
    mtest::report ("", pk[6]);
    CHECK (pk[6] > 0.2 && pk[4] < 0.02);
    // the subwoofer output switched off in the device: the low end stays in L and P
    juce::BigInteger fewer;
    fewer.setRange (0, 6, true);
    p.setSpeakerRoutingForTesting (fewer);
    p.refreshSpeakerRouting();
    CHECK (! p.subwooferRouted());
    run (200, 40.0, pk);
    CHECK (pk[4] > 0.15);
    CHECK (! p.chain().roomCorrection().bassRunning());
}
