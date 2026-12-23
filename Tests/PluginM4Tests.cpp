// Etap M4 plugin-level tests: ACOUSTIC LAB on a (simulated) interface with a simulated listening room.
// The room's truth is known exactly (speaker responses, distances, sensitivity, the microphone's K and
// its high-frequency shelf), so every reading is compared against it.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "SimulatedDevice.h"
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/Settings.h"
#include "../Source/Core/Acoustic/Weighting.h"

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

    double captureLevel (mateo::AcousticRunner& r, mateo::AcousticRunner::CaptureKind kind, double seconds)
    {
        juce::String err;
        if (! r.startCapture (kind, seconds, err)) return -200.0;
        if (! waitFor ([&r] { return r.captureReady(); }, 30000)) return -200.0;
        return r.capturedRms();
    }

    // microphone calibration file of the simulated microphone (its +2 dB shelf), Sonarworks style
    juce::File writeMicFile (double fs)
    {
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_test_mic_30deg.txt");
        juce::String t;
        t << "\"Sens Factor =-0.8dB, SERNO: 10001\"\n";
        const auto shelf = Room::micShelf (fs);
        for (double hz = 5.0; hz < 24000.0; hz *= std::pow (2.0, 1.0 / 12.0))
            t << juce::String (hz, 2) << "\t" << juce::String (10.0 * std::log10 (shelf.magnitudeSquared (hz, fs)), 3) << "\n";
        f.replaceWithText (t);
        return f;
    }

    struct RoomReset
    {
        RoomReset() { Room::get().calibrator = false; Room::get().extraGainDb = 0.0f; Room::get().micPosition = 0; Room::get().reverb = false; }
        ~RoomReset() { Room::get().calibrator = false; Room::get().extraGainDb = 0.0f; Room::get().micPosition = 0; Room::get().reverb = false; }
    };

    double maxCurveError (const mateo::acoustic::AcousticResult& r, int spk, double fLo, double fHi)
    {
        std::vector<double> truth;
        for (double hz : r.hz) truth.push_back (Room::trueLevelDb (spk, hz, r.fs, r.levelDbfs));
        const auto a = mateo::acoustic::smoothFractional (r.hz, r.levelDb, 12.0);
        const auto b = mateo::acoustic::smoothFractional (r.hz, truth, 12.0);
        double worst = 0.0;
        for (size_t i = 0; i < r.hz.size(); ++i)
            if (r.hz[i] >= fLo && r.hz[i] <= fHi) worst = std::max (worst, std::abs (a[i] - b[i]));
        return worst;
    }
}

MTEST (P4_SessionSavedAndRead)
{
    mateo::AcousticSession s;
    s.speakers = { { "L", 4, true, false }, { "P", 5, false, false }, { "SUB", 7, true, true } };
    s.micChannel = 3;
    s.maxOutputDbfs = -24.0;
    s.maxSpl = 85.0;
    s.targetSpl = 72.0;
    s.position = 3;
    s.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (0.0316, 94.0), "RME RayDAT", "test");
    mateo::StoredMeasurement m;
    m.speaker = "L";
    m.position = 2;
    m.result.ok = true;
    m.result.hz = { 100.0, 1000.0, 10000.0 };
    m.result.levelDb = { 80.5, 81.25, 79.0 };
    m.result.phaseDeg = { 10.0, -20.0, 30.0 };
    m.result.ir = { 0.0f, 0.5f, -0.25f, 1.0f };
    m.result.distanceM = 2.401;
    m.result.snrDb = 61.0;
    s.measurements.push_back (m);
    CHECK (s.save());

    mateo::AcousticSession t;
    CHECK (t.load());
    CHECK (t.speakers.size() == 3 && t.speakers[2].isSub && t.speakers[2].outChannel == 7 && ! t.speakers[1].enabled);
    CHECK (t.micChannel == 3 && t.position == 3);
    CHECK_NEAR (t.maxOutputDbfs, -24.0, 1e-9);
    CHECK_NEAR (t.maxSpl, 85.0, 1e-9);
    CHECK (t.spl.method == mateo::acoustic::SplCalibration::Method::Calibrator);
    CHECK_NEAR (t.spl.offsetDb, s.spl.offsetDb, 1e-9);
    CHECK (t.calDevice == "RME RayDAT" && t.calMicChannel == 3);
    CHECK (! t.calibrationMismatch ("RME RayDAT"));
    CHECK (t.calibrationMismatch ("Inne urządzenie"));
    t.micChannel = 4;
    CHECK (t.calibrationMismatch ("RME RayDAT"));
    CHECK (t.measurements.size() == 1);
    const auto& r = t.measurements[0].result;
    CHECK (r.hz.size() == 3 && std::abs (r.levelDb[1] - 81.25) < 1e-6 && r.ir.size() == 4 && r.ir[3] == 1.0f);
    CHECK_NEAR (r.distanceM, 2.401, 1e-9);
    CHECK (t.measurementsOf ("L").size() == 1 && t.measurementsOf ("P").empty());
    // a broken microphone file is refused and the previous one is kept
    auto bad = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_bad_mic.txt");
    bad.replaceWithText ("to nie jest plik kalibracji\n");
    CHECK (t.loadMicFile (bad).isNotEmpty());
    CHECK (! t.mic.loaded());
    CHECK (t.loadMicFile (writeMicFile (48000.0)).isEmpty());
    CHECK (t.mic.loaded());
    CHECK_NEAR (t.mic.deviationDb (12000.0), 10.0 * std::log10 (Room::micShelf (48000.0).magnitudeSquared (12000.0, 48000.0)), 0.1);
    mateo::AcousticSession fresh;
    fresh.save();                                    // leave a clean session for the next tests
}

MTEST (P4_CalibrationOnTheInterface)
{
    RoomReset rr;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    auto& run = p.acoustic();
    juce::String err;
    // no device input for the microphone -> clear message
    CHECK (! run.attach (dm, 40, err));
    CHECK (err.contains (juce::String::fromUTF8 ("Wejście mikrofonu")));
    CHECK (run.attach (dm, Room::kMicInput, err));

    // 1) acoustic calibrator: 94 dB SPL at 1 kHz on the microphone
    Room::get().calibrator = true;
    waitFor ([] { return false; }, 300);
    const double tone = captureLevel (run, mateo::AcousticRunner::CaptureKind::Band1k, 2.0);
    const auto cal = mateo::acoustic::SplCalibration::fromCalibrator (tone, 94.0);
    mtest::report ("calibrator: K [dB] (truth 124)", cal.offsetDb);
    CHECK_NEAR (cal.offsetDb, Room::kMicK, 0.1);
    // the meters show 94 dB SPL with that K
    CHECK_NEAR (run.level1k() + cal.offsetDb, 94.0, 0.3);
    Room::get().calibrator = false;

    // 2) sound level meter + pink noise from the left speaker (C weighting, slow)
    CHECK (run.startNoise (0, -20.0, false, err));
    CHECK (p.isMutedForMeasurement());
    waitFor ([] { return false; }, 1500);
    const double cRms = captureLevel (run, mateo::AcousticRunner::CaptureKind::C, 4.0);
    // what a perfect meter would read: the same pink noise through the speaker and the room, C weighted
    double truthC = 0.0;
    {
        const double fs = 48000.0;
        mateo::acoustic::PinkNoise pn;
        pn.prepare (fs, 77u, 0.0);
        std::vector<mateo::dsp::Biquad> f;
        for (const auto& c : Room::speakerFilters (0, fs)) { mateo::dsp::Biquad b; b.set (c); f.push_back (b); }
        mateo::acoustic::WeightingFilter w;
        w.prepare (mateo::acoustic::Weighting::C, fs);
        const int refl = static_cast<int> (std::lround (Room::reflectionMs (0) * 1e-3 * fs));
        std::vector<double> hist (static_cast<size_t> (refl), 0.0);     // x[i - refl] sits in slot i % refl
        double e = 0.0;
        const int n = static_cast<int> (8.0 * fs);
        for (int i = 0; i < n; ++i)
        {
            double x = pn.next (0.1);
            for (auto& b : f) x = b.process (x);
            const double y = x + Room::reflectionGain (0) * hist[static_cast<size_t> (i % refl)];
            hist[static_cast<size_t> (i % refl)] = x;
            const double z = w.process (y);
            if (i > fs) e += z * z;
        }
        truthC = 10.0 * std::log10 (e / (n - fs)) + Room::kSensitivity;
    }
    const auto meter = mateo::acoustic::SplCalibration::fromSplMeter (cRms, truthC);
    mtest::report ("sound level meter reading [dB C]", truthC);
    mtest::report ("SPL meter method: K [dB] (truth 124)", meter.offsetDb);
    CHECK_NEAR (meter.offsetDb, Room::kMicK, 0.75);              // stated accuracy: about 1.5 dB
    run.stopNoise();
    CHECK (waitFor ([&run] { return run.phase() == mateo::AcousticRunner::Phase::Idle; }, 5000));
    CHECK (! p.isMutedForMeasurement());

    // 3) the calibration is stored with the device and the microphone input
    auto& s = p.acousticSession();
    s.micChannel = Room::kMicInput;
    s.setCalibration (cal, p.currentDeviceName(), "kalibrator 94 dB");
    CHECK (! p.acousticCalibrationMismatch());
    s.micChannel = 5;
    CHECK (p.acousticCalibrationMismatch());
    s.micChannel = Room::kMicInput;
    p.acousticSessionChanged();
    run.detach();
    CHECK (! run.attached());
}

MTEST (P4_MeasurementOfThreeSpeakers)
{
    RoomReset rr;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    auto& g = mateo::GlobalSettings::get();
    g.setLoopbackChoice (mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -30.0);
    auto& s = p.acousticSession();
    s.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, true, true } };
    s.micChannel = Room::kMicInput;
    s.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (std::pow (10.0, (94.0 - 124.0) / 20.0), 94.0), p.currentDeviceName(), "test");
    CHECK (s.loadMicFile (writeMicFile (48000.0)).isEmpty());
    s.measurements.clear();
    s.position = 1;
    s.targetSpl = 75.0;
    s.maxSpl = 90.0;
    s.maxOutputDbfs = -20.0;
    juce::String err;
    // the plugin's own sound is never mixed into a measurement
    CHECK (! p.startAcousticMeasurement (err));                 // microphone input not chosen yet
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));
    int finished = 0;
    p.acoustic().onFinished = [&finished] { ++finished; };
    const int rev0 = p.acousticRevision();
    CHECK (p.startAcousticMeasurement (err));
    CHECK (p.isMutedForMeasurement());
    juce::AudioBuffer<float> b (2, 256);
    p.prepareToPlay (48000.0, 256);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, 0.5f);
    juce::MidiBuffer midi;
    p.processBlock (b, midi);
    CHECK (b.getMagnitude (0, 256) == 0.0f);
    double maxRamp = -200.0;
    CHECK (waitFor ([&] {
        if (p.acoustic().phase() == mateo::AcousticRunner::Phase::LevelCheck) maxRamp = std::max (maxRamp, p.acoustic().rampLevelDbfs());
        return ! p.acoustic().busy(); }, 120000));
    CHECK (p.acoustic().phase() == mateo::AcousticRunner::Phase::Done);
    waitFor ([&finished] { return finished > 0; }, 5000);
    CHECK (finished == 1);
    CHECK (! p.isMutedForMeasurement());
    CHECK (p.acousticRevision() == rev0 + 3);
    CHECK (maxRamp <= -20.0 + 1e-9);                             // never above the output ceiling
    CHECK (s.measurements.size() == 3);

    for (int spk = 0; spk < 3; ++spk)
    {
        const auto ms = s.measurementsOf (s.speakers[static_cast<size_t> (spk)].name);
        CHECK (ms.size() == 1);
        if (ms.empty()) continue;
        const auto& r = ms[0]->result;
        const juce::String nm = s.speakers[static_cast<size_t> (spk)].name;
        CHECK (r.ok);
        CHECK (r.calibrated && r.micCorrected && r.calMethod == 1);
        CHECK_NEAR (r.uncertaintyDb, 0.3, 1e-9);
        CHECK (r.timingFromLoopback);
        CHECK_NEAR (r.systemLatencySamples, 1000.0, 0.5);
        CHECK (r.levelDbfs <= -20.0 + 1e-9);
        mtest::report (("[" + nm + "] sweep peak [dBFS]").toStdString(), r.levelDbfs);
        mtest::report (("[" + nm + "] SNR [dB]").toStdString(), r.snrDb);
        CHECK (r.snrDb > 40.0);
        const double trueDist = Room::flightSamples (spk, 48000.0) / 48000.0 * 343.0;
        mtest::report (("[" + nm + "] distance [m]").toStdString(), r.distanceM);
        if (spk < 2)
        {
            CHECK_NEAR (r.distanceM, trueDist, 0.02);
            const double e = maxCurveError (r, spk, 40.0, 15000.0);
            mtest::report (("[" + nm + "] worst error 40 Hz-15 kHz [dB]").toStdString(), e);
            CHECK (e < 0.75);
            std::vector<double> truth;
            for (double hz : r.hz) truth.push_back (Room::trueLevelDb (spk, hz, r.fs, r.levelDbfs));
            const double t1k = mateo::acoustic::valueAt (r.hz, mateo::acoustic::smoothFractional (r.hz, truth, 3.0), 1000.0);
            mtest::report (("[" + nm + "] SPL at 1 kHz [dB] measured").toStdString(), r.levelAt1k);
            mtest::report (("[" + nm + "] SPL at 1 kHz [dB] truth").toStdString(), t1k);
            CHECK_NEAR (r.levelAt1k, t1k, 0.3);
        }
        else
        {
            // a subwoofer arrives later than its distance: its low-pass adds group delay (that is the
            // time that matters for aligning it)
            CHECK (r.distanceM > trueDist && r.distanceM < trueDist + 4.0);
            const double e = maxCurveError (r, spk, 22.0, 200.0);
            mtest::report ("[SUB] worst error 22-200 Hz [dB]", e);
            CHECK (e < 0.75);
            CHECK (r.f2 <= 300.0);
        }
    }
    // a second microphone position (12 cm further from L) is kept next to the first
    s.speakers[1].enabled = false;
    s.speakers[2].enabled = false;
    s.position = 2;
    Room::get().micPosition = 1;
    waitFor ([] { return false; }, 50);
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 60000));
    waitFor ([&] { return p.acousticRevision() == rev0 + 4; }, 5000);
    CHECK (s.measurementsOf ("L").size() == 2);
    CHECK (s.measurements.size() == 4);
    if (s.measurementsOf ("L").size() == 2)
    {
        const auto& r2 = s.measurementsOf ("L")[1]->result;
        mtest::report ("[L] position 2: distance [m]", r2.distanceM);
        CHECK (s.measurementsOf ("L")[1]->position == 2);
        CHECK_NEAR (r2.distanceM, Room::flightSamples (0, 48000.0, 1) / 48000.0 * 343.0, 0.02);
        // the average of the two positions lies between them
        const auto& r1 = s.measurementsOf ("L")[0]->result;
        if (r1.levelDb.size() == r2.levelDb.size())
        {
            const auto avg = mateo::acoustic::powerAverage ({ r1.levelDb, r2.levelDb });
            bool between = true;
            for (size_t i = 0; i < avg.size(); ++i)
                if (avg[i] < std::min (r1.levelDb[i], r2.levelDb[i]) - 1e-6 || avg[i] > std::max (r1.levelDb[i], r2.levelDb[i]) + 1e-6) between = false;
            CHECK (between);
        }
    }
    // the same position again replaces the old measurement
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 60000));
    waitFor ([&] { return p.acousticRevision() == rev0 + 5; }, 5000);
    CHECK (s.measurements.size() == 4);
    Room::get().micPosition = 0;
    // the saved session holds the measurements for etap M5
    mateo::AcousticSession reread;
    CHECK (reread.load());
    CHECK (reread.measurements.size() == 4);
    CHECK (reread.mic.loaded());
    p.acoustic().detach();
}

MTEST (P4_SafetyStopsTheMeasurement)
{
    RoomReset rr;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    auto& s = p.acousticSession();
    s.speakers = { { "L", 0, true, false }, { "P", 1, false, false }, { "SUB", 2, false, true } };
    s.micChannel = Room::kMicInput;
    s.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (std::pow (10.0, (94.0 - 124.0) / 20.0), 94.0), p.currentDeviceName(), "test");
    s.targetSpl = 75.0;
    s.maxSpl = 85.0;
    const size_t before = s.measurements.size();
    juce::String err;
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));

    // somebody turns the amplifier up by 30 dB during the sweep -> too loud -> stop
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return p.acoustic().phase() == mateo::AcousticRunner::Phase::Sweep; }, 60000));
    Room::get().extraGainDb = 30.0f;
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 30000));
    CHECK (p.acoustic().phase() == mateo::AcousticRunner::Phase::Failed);
    waitFor ([] { return false; }, 100);
    mtest::report ("too loud: " + p.acoustic().failMessage().toStdString(), 0.0);
    CHECK (p.acoustic().failMessage().contains (juce::String::fromUTF8 ("Za głośno")));
    CHECK (! p.isMutedForMeasurement());
    CHECK (s.measurements.size() == before);                      // nothing half-measured is stored

    // a far too loud setup clips the microphone at the first quiet noise -> overload -> stop
    Room::get().extraGainDb = 75.0f;
    s.spl = {};                                                   // not calibrated: limits in dBFS
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 30000));
    CHECK (p.acoustic().phase() == mateo::AcousticRunner::Phase::Failed);
    waitFor ([] { return false; }, 100);
    CHECK (p.acoustic().failMessage().contains ("Przesterowanie"));
    CHECK (! p.isMutedForMeasurement());
    Room::get().extraGainDb = 0.0f;

    // STOP during the level check
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return p.acoustic().phase() == mateo::AcousticRunner::Phase::LevelCheck; }, 10000));
    p.acoustic().emergencyStop();
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 5000));
    CHECK (p.acoustic().phase() == mateo::AcousticRunner::Phase::Aborted);
    CHECK (! p.isMutedForMeasurement());
    CHECK (s.measurements.size() == before);
    p.acoustic().detach();
}

MTEST (P4_EmergencyStopFadesIn10ms)
{
    // the runner driven block by block: a microphone 2 m away hears the speaker at -20 dB
    std::atomic<bool> mute { false };
    mateo::AcousticRunner run (mute);
    const double fs = 48000.0;
    run.attachForTesting (fs, 4, 4, 2);
    CHECK (run.attached());
    mateo::AcousticRunner::Job job;
    job.speakers = { { "L", 0, false } };
    job.targetLevel = -30.0;            // not calibrated: level on the microphone input
    job.maxOutputDbfs = -12.0;
    juce::String err;
    CHECK (run.startMeasurement (job, err));
    CHECK (mute.load());
    const int n = 64;
    std::vector<std::vector<float>> in (4, std::vector<float> (n)), out (4, std::vector<float> (n));
    std::vector<const float*> ip;
    std::vector<float*> op;
    for (auto& v : in) ip.push_back (v.data());
    for (auto& v : out) op.push_back (v.data());
    std::vector<float> delayLine (4096, 0.0f);
    long long t = 0;
    auto block = [&]
    {
        for (int i = 0; i < n; ++i) in[2][static_cast<size_t> (i)] = 0.1f * delayLine[static_cast<size_t> ((t + i - 280 + 4096) % 4096)];
        run.audioDeviceIOCallbackWithContext (ip.data(), 4, op.data(), 4, n, {});
        for (int i = 0; i < n; ++i) delayLine[static_cast<size_t> ((t + i) % 4096)] = out[0][static_cast<size_t> (i)];
        t += n;
    };
    int guard = 0;
    while (run.phase() != mateo::AcousticRunner::Phase::Sweep && ++guard < 20000) block();
    CHECK (run.phase() == mateo::AcousticRunner::Phase::Sweep);
    mtest::report ("level check ended at [dBFS]", run.rampLevelDbfs());
    for (int i = 0; i < 1000; ++i) block();                       // well inside the sweep (about 1.3 s)
    float before = 0.0f;
    for (int i = 0; i < 4; ++i) { block(); for (float v : out[0]) before = std::max (before, std::abs (v)); }
    CHECK (before > 0.01f);
    const float peakAmp = std::pow (10.0f, -12.0f / 20.0f) * 1.0001f;   // the sweep plays at the -12 dBFS ceiling
    CHECK (before <= peakAmp);
    run.emergencyStop();
    std::vector<float> after;
    for (int i = 0; i < 20; ++i) { block(); after.insert (after.end(), out[0].begin(), out[0].end()); }
    // linear fade over 10 ms (480 samples), then silence
    bool envelopeOk = true;
    for (size_t i = 0; i < after.size(); ++i)
    {
        const double env = std::max (0.0, 1.0 - static_cast<double> (i + 1) / 480.0);
        if (std::abs (after[i]) > peakAmp * env + 1e-6) envelopeOk = false;
    }
    CHECK (envelopeOk);
    float tail = 0.0f;
    for (size_t i = 480; i < after.size(); ++i) tail = std::max (tail, std::abs (after[i]));
    CHECK (tail == 0.0f);
    float loopTail = 0.0f;
    for (float v : out[3]) loopTail = std::max (loopTail, std::abs (v));
    CHECK (loopTail == 0.0f);
    CHECK (run.phase() == mateo::AcousticRunner::Phase::Aborted);
    CHECK (! mute.load());
    bool finished = false;
    run.onFinished = [&finished] { finished = true; };
    run.deliverNow();
    CHECK (finished);
    // inactive speaker channels are refused before anything plays
    job.speakers = { { "SUB", 9, true } };
    CHECK (! run.startMeasurement (job, err));
    CHECK (err.contains ("SUB"));
    CHECK (! mute.load());
}

MTEST (P4_InactiveChannelsAndDaw)
{
    RoomReset rr;
    mateo::testing::SimulatedDeviceManager dm (1000, false);
    CHECK (dm.openAll().isEmpty());
    // only outputs 1-2 and inputs 1-3 active
    auto setup = dm.getAudioDeviceSetup();
    setup.outputChannels.clear();
    setup.outputChannels.setRange (0, 2, true);
    setup.inputChannels.clear();
    setup.inputChannels.setRange (0, 3, true);
    CHECK (dm.setAudioDeviceSetup (setup, true).isEmpty());
    auto pHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& p = *pHeap;
    p.setDeviceManagerForTesting (&dm);
    auto& s = p.acousticSession();
    s.speakers = { { "L", 0, true, false }, { "P", 1, false, false }, { "SUB", 2, true, true } };
    s.micChannel = Room::kMicInput;
    s.spl = {};
    s.measurements.clear();
    juce::String err;
    CHECK (p.acoustic().attach (dm, Room::kMicInput, err));
    CHECK (! p.startAcousticMeasurement (err));
    CHECK (err.contains ("SUB"));
    CHECK (! p.isMutedForMeasurement());
    // without the loopback cable the timing comes from the last loopback test
    auto& g = mateo::GlobalSettings::get();
    mateo::GlobalSettings::LoopbackRecord rec;
    rec.valid = true;
    rec.latencySamples = 1000.0;
    rec.sampleRate = 48000.0;
    rec.device = "SYMULATOR";
    g.setLoopback (rec);
    s.speakers[2].enabled = false;
    CHECK (p.startAcousticMeasurement (err));
    CHECK (waitFor ([&] { return ! p.acoustic().busy(); }, 60000));
    CHECK (waitFor ([&] { return s.measurements.size() == 1; }, 5000));
    if (! s.measurements.empty())
    {
        const auto& r = s.measurements[0].result;
        CHECK (r.ok);
        CHECK (! r.timingFromLoopback);
        CHECK_NEAR (r.systemLatencySamples, 1000.0, 1e-9);
        CHECK_NEAR (r.distanceM, Room::flightSamples (0, 48000.0) / 48000.0 * 343.0, 0.02);
        CHECK (! r.calibrated);                                    // relative levels only
        mtest::report ("not calibrated: level at 1 kHz [dB rel.]", r.levelAt1k);
    }
    p.acoustic().detach();

    // inside a DAW: no device, the session can be read, nothing can be measured
    auto dawHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& daw = *dawHeap;
    CHECK (daw.deviceManager() == nullptr);
    CHECK (daw.acousticSession().measurements.size() == 1);
    CHECK (! daw.startAcousticMeasurement (err));
    CHECK (! daw.isMutedForMeasurement());
}
