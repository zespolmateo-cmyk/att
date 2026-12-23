// M∞ Mateo Infinity Pro - ACOUSTIC LAB on the audio interface
#include "AcousticRunner.h"

#include <algorithm>

namespace mateo
{

namespace
{
    double dbOf (double ms) { return ms > 1e-20 ? 10.0 * std::log10 (ms) : -200.0; }
}

AcousticRunner::~AcousticRunner()
{
    cancelPendingUpdate();
    if (manager != nullptr) manager->removeAudioCallback (this);
    if (outputActive.load()) mute = false;
}

int AcousticRunner::activeIndex (const juce::BigInteger& mask, int channel) const
{
    if (channel < 0 || ! mask[channel]) return -1;
    return mask.getBitRange (0, channel).countNumberOfSetBits();
}

bool AcousticRunner::busy() const noexcept
{
    const auto p = ph.load();
    return p == Phase::Noise || p == Phase::LevelCheck || p == Phase::Pause || p == Phase::Sweep;
}

bool AcousticRunner::setup (double sampleRate, const juce::BigInteger& ins, const juce::BigInteger& outs, int micChannel)
{
    activeIn = ins;
    activeOut = outs;
    micIdx = activeIndex (activeIn, micChannel);
    if (micIdx < 0) return false;
    micCh = micChannel;
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    wA.prepare (acoustic::Weighting::A, fs);
    wC.prepare (acoustic::Weighting::C, fs);
    // one-octave band around 1 kHz (the calibrator tone), 0 dB at 1 kHz
    auto b0 = dsp::rbj::design (dsp::rbj::Type::HighPass, 707.0, 0.7071, 0.0, fs);
    const auto b1 = dsp::rbj::design (dsp::rbj::Type::LowPass, 1414.0, 0.7071, 0.0, fs);
    const double g = 1.0 / std::sqrt (b0.magnitudeSquared (1000.0, fs) * b1.magnitudeSquared (1000.0, fs));
    b0.b0 *= g; b0.b1 *= g; b0.b2 *= g;
    band[0].set (b0);
    band[1].set (b1);
    band[0].reset();
    band[1].reset();
    kFast = std::exp (-1.0 / (0.125 * fs));
    kSlow = std::exp (-1.0 / (1.0 * fs));
    kMid = std::exp (-1.0 / (0.25 * fs));
    msZf = msZs = msA = msC = msB = msMid = 0.0;
    pk = 0.0f;
    return true;
}

bool AcousticRunner::attach (juce::AudioDeviceManager& dm, int micChannel, juce::String& error)
{
    if (busy()) { error = juce::String::fromUTF8 ("Trwa pomiar."); return false; }
    auto* device = dm.getCurrentAudioDevice();
    if (device == nullptr) { error = juce::String::fromUTF8 ("Brak otwartego urządzenia audio - wybierz je w USTAWIENIACH."); return false; }
    if (manager != nullptr) manager->removeAudioCallback (this);
    manager = nullptr;
    ready = false;
    if (! setup (device->getCurrentSampleRate(), device->getActiveInputChannels(), device->getActiveOutputChannels(), micChannel))
    {
        error = juce::String::fromUTF8 ("Wejście mikrofonu nie jest włączone w urządzeniu - włącz je w USTAWIENIACH.");
        return false;
    }
    ph = Phase::Idle;
    manager = &dm;
    ready = true;
    dm.addAudioCallback (this);
    return true;
}

void AcousticRunner::attachForTesting (double sampleRate, int numInputs, int numOutputs, int micChannel)
{
    juce::BigInteger ins, outs;
    ins.setRange (0, numInputs, true);
    outs.setRange (0, numOutputs, true);
    ready = setup (sampleRate, ins, outs, micChannel);
    ph = Phase::Idle;
}

void AcousticRunner::detach()
{
    if (busy()) emergencyStop();
    cancelPendingUpdate();
    if (manager != nullptr) manager->removeAudioCallback (this);
    manager = nullptr;
    ready = false;
    if (outputActive.exchange (false)) mute = false;
    ph = Phase::Idle;
}

bool AcousticRunner::startNoise (int outChannel, double rmsDbfs, bool isSub, juce::String& error)
{
    if (! ready) { error = juce::String::fromUTF8 ("Najpierw wybierz wejście mikrofonu."); return false; }
    if (busy()) { error = juce::String::fromUTF8 ("Trwa inny sygnał testowy."); return false; }
    noiseOutIdx = activeIndex (activeOut, outChannel);
    if (noiseOutIdx < 0) { error = juce::String::fromUTF8 ("Wyjście głośnika nie jest włączone w urządzeniu."); return false; }
    noise.prepare (fs, 4711u, isSub ? 200.0 : 0.0);
    noiseRms = std::pow (10.0, std::min (rmsDbfs, -10.0) / 20.0);
    fadeGain = 0.0;
    stopRequested = false;
    failPending = false;
    mute = true;
    outputActive = true;
    ph = Phase::Noise;
    return true;
}

void AcousticRunner::stopNoise()
{
    if (ph.load() == Phase::Noise) stopRequested = true;
}

bool AcousticRunner::startCapture (CaptureKind kind, double seconds, juce::String& error)
{
    if (! ready) { error = juce::String::fromUTF8 ("Najpierw wybierz wejście mikrofonu."); return false; }
    if (capturing.load()) { error = juce::String::fromUTF8 ("Trwa uśrednianie poziomu - poczekaj."); return false; }
    capKind = kind;
    capLen = std::max (1, static_cast<int> (seconds * fs));
    if (kind == CaptureKind::Raw) rawBuf.assign (static_cast<size_t> (capLen), 0.0f);
    capPos = 0;
    capSum = 0.0;
    captureDone = false;
    capturing = true;
    return true;
}

bool AcousticRunner::startMeasurement (const Job& j, juce::String& error)
{
    if (! ready) { error = juce::String::fromUTF8 ("Najpierw wybierz wejście mikrofonu."); return false; }
    if (busy()) { error = juce::String::fromUTF8 ("Trwa inny sygnał testowy."); return false; }
    if (j.speakers.empty()) { error = juce::String::fromUTF8 ("Zaznacz co najmniej jeden głośnik."); return false; }
    handleUpdateNowIfNeeded();          // results of the previous run are handed over before anything is reused
    std::vector<int> idx;
    for (const auto& t : j.speakers)
    {
        const int i = activeIndex (activeOut, t.outChannel);
        if (i < 0) { error = juce::String::fromUTF8 ("Wyjście głośnika ") + t.name + juce::String::fromUTF8 (" nie jest włączone w urządzeniu."); return false; }
        idx.push_back (i);
    }
    loopOutIdx = j.loopOut >= 0 ? activeIndex (activeOut, j.loopOut) : -1;
    loopInIdx = j.loopIn >= 0 ? activeIndex (activeIn, j.loopIn) : -1;
    if ((j.loopOut >= 0) != (loopOutIdx >= 0) || (j.loopIn >= 0) != (loopInIdx >= 0) || (loopOutIdx >= 0) != (loopInIdx >= 0))
        loopOutIdx = loopInIdx = -1;      // the loopback channels are not both active: time from the loopback test
    job = j;
    job.maxOutputDbfs = std::min (j.maxOutputDbfs, -6.0);
    outIdx = idx;
    planMain = acoustic::makeSweepPlan (fs, 20.0, 20000.0, -6.0);
    planSub = acoustic::makeSweepPlan (fs, 15.0, 300.0, -6.0);
    const auto recLength = static_cast<size_t> (std::max (planMain.total, planSub.total));
    recMic.assign (j.speakers.size(), std::vector<double> (recLength, 0.0));
    recLoop.assign (j.speakers.size(), std::vector<double> (recLength, 0.0));
    sweepLevels.assign (j.speakers.size(), -200.0);
    // verification: the sweep each speaker plays goes through its correction first (the loopback and the
    // analysis keep the plain sweep, so the result is speaker + room + correction)
    play.assign (j.speakers.size(), {});
    hasPlay.assign (j.speakers.size(), 0);
    for (size_t k = 0; k < j.speakers.size(); ++k)
    {
        const auto& t = j.speakers[k];
        if (t.eq.empty() && std::abs (t.eqGain - 1.0) < 1e-12 && t.delayMs <= 0.0) continue;
        const auto& src = t.isSub ? planSub.stimulus : planMain.stimulus;
        auto& dst = play[k];
        dst.assign (recLength, 0.0);
        // the delay of the alignment in whole samples, like the correction stage plays it (the end of
        // the stimulus is silence, so nothing of the sweep is lost)
        const auto shift = static_cast<size_t> (std::clamp (static_cast<long> (std::lround (t.delayMs * 1e-3 * fs)), 0L, static_cast<long> (0.05 * fs)));
        for (size_t i = 0; i + shift < dst.size() && i < src.size(); ++i) dst[i + shift] = src[i];
        for (const auto& c : t.eq)
        {
            dsp::Biquad b;
            b.set (c);
            for (auto& v : dst) v = b.process (v);
        }
        for (auto& v : dst) v *= t.eqGain;
        hasPlay[k] = 1;
    }
    rampNoise.prepare (fs, 99u, 0.0);
    rampNoiseSub.prepare (fs, 99u, 200.0);
    safety.prepare (fs);
    safety.setLimit (j.calibrated, j.offsetDb, j.calibrated ? j.maxSpl + 3.0 : -6.0);
    recordedCount = 0;
    deliveredCount = 0;
    stopRequested = false;
    failPending = false;
    failReason = nullptr;
    failText.clear();
    notified = false;
    fadeGain = 1.0;
    mute = true;
    outputActive = true;
    beginSpeaker (0);
    ph = Phase::LevelCheck;
    return true;
}

void AcousticRunner::beginSpeaker (int i) noexcept
{
    speakerIndex = i;
    ramp.start (-60.0, job.maxOutputDbfs, job.targetLevel);
    rampLevel = ramp.level();
    holdSeconds = 0.0;
    msMid = 0.0;
    safety.reset();
    pos = 0;
}

void AcousticRunner::emergencyStop()
{
    if (busy()) stopRequested = true;
}

void AcousticRunner::fail (const char* utf8) noexcept
{
    failReason = utf8;
    failPending = true;
    stopRequested = true;
}

float AcousticRunner::progress() const noexcept
{
    switch (ph.load())
    {
        case Phase::Sweep: return juce::jlimit (0.0f, 1.0f, static_cast<float> (sweepPos.load()) / static_cast<float> (std::max (1, planMain.total)));
        case Phase::LevelCheck: return juce::jlimit (0.0f, 1.0f, static_cast<float> ((rampLevel.load() + 60.0) / (job.maxOutputDbfs + 60.0)));
        case Phase::Done: return 1.0f;
        default: return 0.0f;
    }
}

juce::String AcousticRunner::statusText() const
{
    const int si = speakerIndex.load();
    const juce::String name = si >= 0 && si < static_cast<int> (job.speakers.size()) ? job.speakers[static_cast<size_t> (si)].name : juce::String();
    switch (ph.load())
    {
        case Phase::Idle: return juce::String::fromUTF8 ("gotowy");
        case Phase::Noise: return juce::String::fromUTF8 ("szum różowy na głośniku");
        case Phase::LevelCheck: return juce::String::fromUTF8 ("sprawdzanie poziomu: ") + name + "  " + juce::String (rampLevel.load(), 1) + " dBFS";
        case Phase::Pause: return juce::String::fromUTF8 ("przerwa przed sweepem: ") + name;
        case Phase::Sweep: return juce::String::fromUTF8 ("sweep: ") + name + "  " + juce::String (juce::roundToInt (100.0f * progress())) + " %";
        case Phase::Done: return juce::String::fromUTF8 ("pomiar zakończony");
        case Phase::Failed: return failText;
        case Phase::Aborted: return juce::String::fromUTF8 ("ZATRZYMANO - sygnał wyciszony");
    }
    return {};
}

void AcousticRunner::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                                       const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c)
        if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
    const float* mic = micIdx >= 0 && micIdx < numIn ? in[micIdx] : nullptr;

    // microphone meters and the calibration capture
    if (mic != nullptr)
    {
        const bool cap = capturing.load();
        for (int i = 0; i < n; ++i)
        {
            const double v = mic[i];
            const double a = wA.process (v), c = wC.process (v), b = band[1].process (band[0].process (v));
            msZf = kFast * msZf + (1.0 - kFast) * v * v;
            msZs = kSlow * msZs + (1.0 - kSlow) * v * v;
            msMid = kMid * msMid + (1.0 - kMid) * v * v;
            msA = kSlow * msA + (1.0 - kSlow) * a * a;
            msC = kSlow * msC + (1.0 - kSlow) * c * c;
            msB = kSlow * msB + (1.0 - kSlow) * b * b;
            pk = std::max (pk * 0.99995f, std::abs (mic[i]));
            if (cap && capPos < capLen)
            {
                const double x = capKind == CaptureKind::Band1k ? b : (capKind == CaptureKind::A ? a : (capKind == CaptureKind::C ? c : v));
                capSum += x * x;
                if (capKind == CaptureKind::Raw) rawBuf[static_cast<size_t> (capPos)] = mic[i];
                if (++capPos == capLen) { captured = std::sqrt (capSum / capLen); captureDone = true; capturing = false; }
            }
        }
        lzf = dbOf (msZf); lzs = dbOf (msZs); la = dbOf (msA); lc = dbOf (msC); lb = dbOf (msB);
        lpk = pk > 0.0f ? 20.0 * std::log10 (pk) : -200.0;
    }

    const auto phase = ph.load();
    if (phase == Phase::Noise)
    {
        const double step = 1.0 / (0.05 * fs);
        const bool stopping = stopRequested.load();
        float* o = noiseOutIdx < numOut ? out[noiseOutIdx] : nullptr;
        for (int i = 0; i < n; ++i)
        {
            fadeGain = stopping ? std::max (0.0, fadeGain - step) : std::min (1.0, fadeGain + step);
            const double s = noise.next (noiseRms) * fadeGain;
            if (o != nullptr) o[i] = static_cast<float> (s);
        }
        if (stopping && fadeGain <= 0.0)
        {
            stopRequested = false;
            outputActive = false;
            mute = false;
            ph = Phase::Idle;
        }
        return;
    }
    if (phase != Phase::LevelCheck && phase != Phase::Pause && phase != Phase::Sweep) return;

    const int si = speakerIndex.load();
    const auto& tgt = job.speakers[static_cast<size_t> (si)];
    float* o = outIdx[static_cast<size_t> (si)] < numOut ? out[outIdx[static_cast<size_t> (si)]] : nullptr;
    float* lo = loopOutIdx >= 0 && loopOutIdx < numOut ? out[loopOutIdx] : nullptr;
    const float* li = loopInIdx >= 0 && loopInIdx < numIn ? in[loopInIdx] : nullptr;
    const bool stopping = stopRequested.load();
    const double stopStep = 1.0 / (0.01 * fs);
    auto fadeAndCheck = [&] (int i)
    {
        if (stopping) fadeGain = std::max (0.0, fadeGain - stopStep);
        juce::ignoreUnused (i);
        return fadeGain;
    };
    const auto& plan = tgt.isSub ? planSub : planMain;
    auto& src = tgt.isSub ? rampNoiseSub : rampNoise;

    if (phase == Phase::LevelCheck)
    {
        const double rms = std::pow (10.0, ramp.level() / 20.0);
        for (int i = 0; i < n; ++i)
        {
            const double s = src.next (rms) * fadeAndCheck (i);
            if (o != nullptr) o[i] = static_cast<float> (s);
        }
        if (! stopping)
        {
            const double measured = dbOf (msMid) + (job.calibrated ? job.offsetDb : 0.0);
            ramp.advance (n / fs, measured);
            rampLevel = ramp.level();
            if (mic != nullptr)
            {
                const auto r = safety.process (mic, n);
                if (r == acoustic::SafetyMonitor::Overload) fail ("Przesterowanie wejścia mikrofonu w czasie sprawdzania poziomu - zatrzymano.");
                else if (r == acoustic::SafetyMonitor::TooLoud) fail ("Za głośno (powyżej limitu SPL) w czasie sprawdzania poziomu - zatrzymano.");
            }
            if (ramp.state() != acoustic::LevelRamp::State::Ramping)
            {
                holdSeconds += n / fs;
                if (holdSeconds >= 0.3)
                {
                    const double level = std::min (ramp.level() + 3.0, job.maxOutputDbfs);
                    sweepLevels[static_cast<size_t> (si)] = level;
                    sweepGain = std::pow (10.0, (level - plan.levelDbfs) / 20.0);
                    pauseLeft = static_cast<int> (0.4 * fs);
                    pauseFade = 1.0;
                    ph = Phase::Pause;
                }
            }
        }
    }
    else if (phase == Phase::Pause)
    {
        const double rms = std::pow (10.0, ramp.level() / 20.0), step = 1.0 / (0.05 * fs);
        for (int i = 0; i < n; ++i)
        {
            pauseFade = std::max (0.0, pauseFade - step);
            const double g = fadeAndCheck (i);
            const double s = pauseFade > 0.0 ? src.next (rms) * pauseFade * g : 0.0;
            if (o != nullptr) o[i] = static_cast<float> (s);
        }
        pauseLeft -= n;
        if (pauseLeft <= 0 && ! stopping)
        {
            pos = 0;
            sweepPos = 0;
            safety.reset();
            ph = Phase::Sweep;
        }
    }
    else
    {
        auto& rm = recMic[static_cast<size_t> (si)];
        auto& rl = recLoop[static_cast<size_t> (si)];
        for (int i = 0; i < n; ++i)
        {
            const double g = fadeAndCheck (i);
            if (pos < plan.total)
            {
                const double s = plan.stimulus[static_cast<size_t> (pos)] * sweepGain * g;
                const double sp = hasPlay[static_cast<size_t> (si)] ? play[static_cast<size_t> (si)][static_cast<size_t> (pos)] * sweepGain * g : s;
                if (o != nullptr) o[i] = static_cast<float> (sp);
                if (lo != nullptr) lo[i] = static_cast<float> (s);
                rm[static_cast<size_t> (pos)] = mic != nullptr ? mic[i] : 0.0;
                rl[static_cast<size_t> (pos)] = li != nullptr ? li[i] : 0.0;
                ++pos;
            }
        }
        sweepPos = pos;
        if (! stopping && mic != nullptr)
        {
            const auto r = safety.process (mic, n);
            if (r == acoustic::SafetyMonitor::Overload) fail ("Przesterowanie wejścia mikrofonu w czasie sweepa - zatrzymano.");
            else if (r == acoustic::SafetyMonitor::TooLoud) fail ("Za głośno (powyżej limitu SPL) w czasie sweepa - zatrzymano.");
        }
        if (! stopRequested.load() && pos >= plan.total)
        {
            recordedCount = si + 1;
            if (si + 1 < static_cast<int> (job.speakers.size()))
            {
                beginSpeaker (si + 1);
                ph = Phase::LevelCheck;
            }
            else
            {
                outputActive = false;
                mute = false;
                ph = Phase::Done;
            }
            triggerAsyncUpdate();
        }
    }

    if (stopRequested.load() && fadeGain <= 0.0)
    {
        outputActive = false;
        mute = false;
        ph = failPending.load() ? Phase::Failed : Phase::Aborted;
        triggerAsyncUpdate();
    }
}

void AcousticRunner::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    // the device was (re)started: the active channels or the sample rate may have changed
    if (device != nullptr && manager != nullptr && micCh >= 0)
        ready = setup (device->getCurrentSampleRate(), device->getActiveInputChannels(), device->getActiveOutputChannels(), micCh);
}

void AcousticRunner::audioDeviceStopped()
{
    if (busy())
    {
        failReason = "Urządzenie audio zostało zatrzymane w trakcie pomiaru - powtórz pomiar.";
        outputActive = false;
        mute = false;
        ph = Phase::Failed;
        triggerAsyncUpdate();
    }
}

void AcousticRunner::handleAsyncUpdate()
{
    while (deliveredCount.load() < recordedCount.load())
    {
        const int i = deliveredCount.load();
        const auto& t = job.speakers[static_cast<size_t> (i)];
        acoustic::SweepPlan p = t.isSub ? planSub : planMain;
        const double level = sweepLevels[static_cast<size_t> (i)];
        const double g = std::pow (10.0, (level - p.levelDbfs) / 20.0);
        for (auto& v : p.stimulus) v *= g;
        p.levelDbfs = level;
        if (onSweepRecorded) onSweepRecorded (t, p, recMic[static_cast<size_t> (i)], loopInIdx >= 0 ? &recLoop[static_cast<size_t> (i)] : nullptr);
        deliveredCount = i + 1;
    }
    const auto p = ph.load();
    if (p == Phase::Failed) failText = juce::String::fromUTF8 (failReason.load() != nullptr ? failReason.load() : "Pomiar nie powiódł się.");
    if (p == Phase::Done || p == Phase::Failed || p == Phase::Aborted)
    {
        stopRequested = false;
        if (! notified.exchange (true) && onFinished) onFinished();
    }
}

} // namespace mateo
