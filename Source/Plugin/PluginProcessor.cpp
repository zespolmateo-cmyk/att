// M∞ Mateo Infinity Pro - audio processor implementation
#include <algorithm>   // GCC 15: no longer included indirectly
#include <cstdint>   // GCC 15: no longer included indirectly
#include "PluginProcessor.h"
#include "../Core/Circuit/SpiceParser.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "../Core/Engine/Measurement.h"
#include "../Core/DSP/Resampler.h"
#include "StandaloneAccess.h"
#include "Settings.h"
#include "HeadphoneProfiles.h"
#include "../Core/Spatial/Hrir.h"
#include "../Core/Common/MathUtil.h"

#include <juce_audio_formats/juce_audio_formats.h>

using namespace mateo;

MateoProcessor::MateoProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", params::createLayout())
{
    cache.bind (apvts);
    for (int k = 0; k < kSys; ++k) { sysIdx[static_cast<size_t> (k)] = -1; sysAbs[static_cast<size_t> (k)] = -1; sysFromLayout[static_cast<size_t> (k)] = -1; }
    if (isStandaloneApp())
    {
        const auto ps = GlobalSettings::get().programSource();
        program.source = ps.kind;
        program.inputChannel = ps.inputChannel;
        program.endpointId = ps.endpointId;
        program.endpointName = ps.endpointName;
        programKind = program.source;
    }
    ringMix.prepare (1 << 17);
    ringOut.prepare (1 << 17);
    infinity.setAnalyzerTaps (&ringMix, &ringOut);
    uiState.setProperty ("theme", 0, nullptr);
    uiState.setProperty ("tab", 0, nullptr);
    // a successful loopback test is kept for the acoustic measurements (etap M4)
    loopbackRunner.onFinished = [this]
    {
        if (loopbackRunner.state() != mateo::LoopbackRunner::State::Done) return;
        const auto& r = loopbackRunner.result();
        GlobalSettings::LoopbackRecord rec;
        rec.valid = true;
        rec.latencySamples = r.latencySamples;
        rec.sampleRate = loopbackRunner.sampleRate();
        rec.gainDb = r.gainDb;
        rec.noiseDbfs = r.noiseFloorDbfs;
        rec.inverted = r.inverted;
        rec.device = loopbackRunner.deviceName();
        rec.when = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M");
        rec.outChannel = loopbackRunner.outChannel();
        rec.inChannel = loopbackRunner.inChannel();
        GlobalSettings::get().setLoopback (rec);
    };
    acousticRunner.onSweepRecorded = [this] (const mateo::AcousticRunner::Target& t, const mateo::acoustic::SweepPlan& plan,
                                             const std::vector<double>& mic, const std::vector<double>* loop)
    {
        storeAcousticResult (t, plan, mic, loop);
    };
}

//==============================================================================
// ACOUSTIC LAB
mateo::AcousticSession& MateoProcessor::acousticSession()
{
    if (acousticSess == nullptr)
    {
        acousticSess = std::make_unique<mateo::AcousticSession>();
        acousticSess->load();
    }
    return *acousticSess;
}

void MateoProcessor::acousticSessionChanged()
{
    acousticSession().save();
    ++acousticRev;
    refreshSpeakerRouting();       // the speaker outputs may have changed (Standalone)
}

juce::String MateoProcessor::currentDeviceName() const
{
    if (auto* dm = deviceManager())
        if (auto* d = dm->getCurrentAudioDevice()) return d->getName();
    return {};
}

bool MateoProcessor::acousticCalibrationMismatch()
{
    return acousticSession().calibrationMismatch (currentDeviceName());
}

bool MateoProcessor::startNoiseMeasurement (juce::String& error, double seconds)
{
    if (acousticRunner.busy()) { error = juce::String::fromUTF8 ("Trwa pomiar - poczekaj."); return false; }
    if (! acousticRunner.startCapture (mateo::AcousticRunner::CaptureKind::Raw, seconds, error)) return false;
    noisePending = true;
    return true;
}

bool MateoProcessor::collectNoiseMeasurement()
{
    if (! noisePending || ! acousticRunner.captureReady()) return false;
    noisePending = false;
    auto& s = acousticSession();
    const bool cal = s.spl.valid();
    s.noiseOctaves = mateo::acoustic::octaveBandLevels (acousticRunner.capturedSamples(), acousticRunner.sampleRate(), cal ? s.spl.offsetDb : 0.0,
                                                        s.mic.loaded() ? &s.mic : nullptr);
    s.noiseCalibrated = cal;
    s.noiseWhen = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M");
    acousticSessionChanged();
    return true;
}

mateo::acoustic::CorrectionSet MateoProcessor::designRoomCorrection (const juce::String& profileName)
{
    auto& s = acousticSession();
    double fs = 48000.0;
    for (const auto& m : s.measurements) if (m.result.ok) { fs = m.result.fs; break; }
    auto set = mateo::acoustic::designCorrection (s.correctionInputs(), s.target(), s.correctionOptions (fs));
    if (set.ok)
    {
        auto p = s.makeProfile (set, mateo::CorrectionProfiles::safeName (profileName));
        std::string err;
        s.hasProfile = p.validate (err);
        if (s.hasProfile) s.profile = std::move (p);
        else { set.ok = false; set.message = err; }
    }
    acousticSessionChanged();
    return set;
}

juce::String MateoProcessor::saveRoomCorrection()
{
    auto& s = acousticSession();
    if (! s.hasProfile) return juce::String::fromUTF8 ("Najpierw oblicz korekcję.");
    return mateo::CorrectionProfiles::save (s.profile);
}

bool MateoProcessor::useCorrectionProfile (const juce::String& name, juce::String& error)
{
    mateo::monitor::CorrectionProfile p;
    if (! mateo::CorrectionProfiles::load (name, p, error))
    {
        correctionError = error;
        return false;
    }
    useCorrectionProfile (p);
    return true;
}

void MateoProcessor::useCorrectionProfile (const mateo::monitor::CorrectionProfile& p)
{
    activeCorrection = std::make_unique<mateo::monitor::CorrectionProfile> (p);
    correctionName = juce::String::fromUTF8 (p.name.c_str());
    correctionError.clear();
    infinity.roomCorrection().setProfile (activeCorrection.get());
    rebuildSystemLayout();
}

//==============================================================================
// etap M10: "Twój system" - the measured places of the active profile
void MateoProcessor::rebuildSystemLayout()
{
    std::unique_ptr<mateo::ambi::Layout> l;
    if (activeCorrection != nullptr && activeCorrection->hasPlacedSystem())
    {
        l = std::make_unique<mateo::ambi::Layout>();
        l->id = "zmierzony";
        l->name = (pl ("Twój system (") + juce::String::fromUTF8 (activeCorrection->name.c_str()) + ")").toStdString();
        for (const auto& c : activeCorrection->channels)
        {
            if (static_cast<int> (l->speakers.size()) >= kSys) break;
            mateo::ambi::Speaker s;
            s.name = c.speaker;
            s.lfe = c.role == mateo::monitor::ChannelRole::Lfe;
            s.az = s.lfe ? 0.0 : c.az;
            s.el = s.lfe ? 0.0 : c.el;
            l->speakers.push_back (s);
        }
    }
    systemLayout = std::move (l);
    if (ambiBusOrder > 0) prepareSystemRoom();
    if (spatialOpts.layout == "zmierzony" || immersiveOn) rebuildSpatial();
}

// an Ambisonics bus: its first channels carry the speakers of "Twój system" (in the order of the profile);
// their correction goes by name. Prepared under the callback lock (the audio thread waits a moment).
void MateoProcessor::prepareSystemRoom()
{
    std::array<mateo::monitor::ChannelRole, mateo::monitor::RoomCorrection::kMaxChannels> roles {};
    std::array<std::string, mateo::monitor::RoomCorrection::kMaxChannels> names {};
    roles.fill (mateo::monitor::ChannelRole::Other);
    if (systemLayout != nullptr)
        for (size_t k = 0; k < systemLayout->speakers.size() && k < names.size(); ++k)
        {
            names[k] = systemLayout->speakers[k].name;
            roles[k] = mateo::monitor::roleForSpeaker (names[k], systemLayout->speakers[k].lfe);
        }
    {
        const juce::ScopedLock sl (getCallbackLock());
        systemRoomOn = false;
        systemRoom.prepare (sampleRate, juce::jmax (1, preparedChannels), roles, names);
        systemRoom.setPhaseMode (infinity.roomCorrection().phaseMode());
        systemRoomPrepared = true;
    }
    systemRoom.setProfile (systemLayout != nullptr ? activeCorrection.get() : nullptr);
}

const mateo::ambi::Layout* MateoProcessor::spatialLayout() const noexcept
{
    if (spatialOpts.layout == "zmierzony") return systemLayout != nullptr ? systemLayout.get() : mateo::ambi::findLayout ("7.1.4");
    const auto* l = mateo::ambi::findLayout (spatialOpts.layout.toStdString());
    return l != nullptr ? l : mateo::ambi::findLayout ("7.1.4");
}

const mateo::ambi::Layout* MateoProcessor::immersivePlayLayout() const
{
    if (systemLayout != nullptr) return systemLayout.get();
    const auto* l = mateo::ambi::findLayout (const_cast<MateoProcessor*> (this)->acousticSession().immersive.layoutId.toStdString());
    return l != nullptr ? l : mateo::ambi::findLayout ("2.0");
}

int MateoProcessor::systemLatency (const mateo::monitor::ChainSettings& s) const noexcept
{
    return systemRoomOn.load() && mateo::monitor::InfinityChain::listeningContext (s) && ! s.headphones && s.roomCorrection && s.mixingWork
               ? systemRoom.firLatency() : 0;
}

// the whole system in Standalone: L and P first (the program and the headphones), then the rest
void MateoProcessor::setImmersivePlayThrough (bool on)
{
    auto& s = acousticSession();
    if (s.immersive.playThrough == on) return;
    s.immersive.playThrough = on;
    s.save();
    refreshImmersiveRouting();
}

void MateoProcessor::refreshImmersiveRouting()
{
    if (! routingOn) return;
    reprepareStandalone();
}

void MateoProcessor::reprepareStandalone()
{
    {
        const juce::ScopedLock sl (getCallbackLock());
        prepareToPlay (sampleRate, blockSize);
    }
    refreshSpeakerRouting();
    rebuildSpatial();
    if (activeCorrection != nullptr) infinity.roomCorrection().setProfile (activeCorrection.get());
}

juce::String MateoProcessor::systemChannelName (int k) const
{
    return immersiveOn && k >= 0 && k < preparedChannels ? juce::String::fromUTF8 (sysNames[static_cast<size_t> (k)].c_str()) : juce::String();
}

int MateoProcessor::systemRoutedOutput (int k) const noexcept
{
    return immersiveOn && k >= 0 && k < preparedChannels ? sysAbs[static_cast<size_t> (k)].load() : -1;
}

int MateoProcessor::routedOutput (int which) const noexcept
{
    if (! immersiveOn) return routeAbs[static_cast<size_t> (which)].load();
    for (int k = 0; k < preparedChannels; ++k)
    {
        const auto& n = sysNames[static_cast<size_t> (k)];
        if ((which == kRouteL && n == "L") || (which == kRouteP && n == "P") || (which == kRouteSub && sysSub[static_cast<size_t> (k)]))
            return sysAbs[static_cast<size_t> (k)].load();
    }
    return -1;
}

bool MateoProcessor::subwooferRouted() const noexcept
{
    if (! immersiveOn) return routeIdx[kRouteSub].load() >= 0;
    for (int k = 0; k < preparedChannels; ++k)
        if (sysSub[static_cast<size_t> (k)] && sysIdx[static_cast<size_t> (k)].load() >= 0) return true;
    return false;
}

//==============================================================================
// etap M7: headphones
mateo::spatial::RoomModel MateoProcessor::currentRoomModel (juce::String& note, double& speakerDistM)
{
    speakerDistM = 2.0;
    if (phoneOpts.room == 2) { note = pl ("bez pomieszczenia: sama głowa"); return mateo::spatial::anechoicRoom(); }
    if (phoneOpts.room == 1) { note = pl ("reżyserka wg EBU Tech 3276 (6,0 x 4,6 x 2,8 m, Tm z normy)"); return mateo::spatial::ebuRoom(); }
    // the measured room: dimensions and reverberation time per octave from ACOUSTIC LAB
    const auto& s = acousticSession();
    const auto in = s.assessmentInput();
    std::array<double, mateo::spatial::kRtBands> rt {};
    std::array<int, mateo::spatial::kRtBands> count {};
    double dist = 0.0;
    int nd = 0;
    for (const auto& sp : in.speakers)
    {
        if (sp.isSub) continue;
        for (const auto& d : sp.decay)
            for (int b = 0; b < mateo::spatial::kRtBands; ++b)
                if (std::abs (d.centreHz - mateo::spatial::rtBandHz (b)) < 1.0 && d.reliable && d.t60() > 0.05 && d.t60() < 5.0)
                {
                    rt[static_cast<size_t> (b)] += d.t60();
                    ++count[static_cast<size_t> (b)];
                }
        if (sp.distanceM > 0.3 && sp.distanceM < 10.0) { dist += sp.distanceM; ++nd; }
    }
    int bands = 0;
    for (int c : count) bands += c > 0 ? 1 : 0;
    if (! in.dims.valid() || bands < 4)
    {
        note = pl ("brak pomiaru pomieszczenia (wymiary i pogłos z ACOUSTIC LAB) - użyta reżyserka EBU");
        return mateo::spatial::ebuRoom();
    }
    mateo::spatial::RoomModel r;
    r.name = "Twoja reżyserka (pomiar)";
    r.lengthM = in.dims.length;
    r.widthM = in.dims.width;
    r.heightM = in.dims.height;
    for (int b = 0; b < mateo::spatial::kRtBands; ++b) if (count[static_cast<size_t> (b)] > 0) rt[static_cast<size_t> (b)] /= count[static_cast<size_t> (b)];
    // a band without a reliable value takes its neighbour
    for (int pass = 0; pass < mateo::spatial::kRtBands; ++pass)
        for (int b = 0; b < mateo::spatial::kRtBands; ++b)
            if (count[static_cast<size_t> (b)] == 0)
                for (int nb : { b - 1, b + 1 })
                    if (nb >= 0 && nb < mateo::spatial::kRtBands && count[static_cast<size_t> (nb)] > 0)
                    { rt[static_cast<size_t> (b)] = rt[static_cast<size_t> (nb)]; count[static_cast<size_t> (b)] = 1; break; }
    r.rtS = rt;
    if (nd > 0) speakerDistM = dist / nd;
    // positions in the room are not measured: the speakers half a metre from the front wall
    r.listenerFromFrontM = std::min (r.lengthM - 0.5, speakerDistM * std::cos (phoneOpts.angleDeg * mateo::constants::pi / 180.0) + 0.5);
    r.listenerHeightM = std::min (1.2, r.heightM - 0.3);
    auto dec = [] (double v, int d) { return juce::String (v, d).replaceCharacter ('.', ','); };
    note = pl ("Twoja reżyserka: ") + dec (r.lengthM, 1) + " x " + dec (r.widthM, 1) + " x " + dec (r.heightM, 1)
           + pl (" m, pogłos z pomiaru, głośniki ") + dec (speakerDistM, 2) + " m";
    return r;
}

void MateoProcessor::setPhoneOptions (const PhoneOptions& o)
{
    phoneOpts = o;
    phoneOpts.angleDeg = juce::jlimit (15.0, 45.0, o.angleDeg);
    rebuildVirtualRoom();
}

void MateoProcessor::rebuildVirtualRoom()
{
    ++roomRevision;
    const double fs = sampleRate;
    roomFallback = false;
    std::unique_ptr<mateo::spatial::HrirSource> hrir;
    juce::String hrirNote;
#if MATEO_WITH_SOFA
    if (phoneOpts.hrir == 1)
    {
        std::string err;
        auto sofa = mateo::spatial::SofaHrir::open (phoneOpts.sofaPath.toStdString(), fs, err);
        if (sofa != nullptr) hrir = std::move (sofa);
        else { hrirNote = juce::String::fromUTF8 (err.c_str()) + pl (" Użyty model głowy."); roomFallback = true; }
    }
#else
    if (phoneOpts.hrir == 1) { hrirNote = pl ("Program zbudowany bez obsługi plików SOFA. Użyty model głowy."); roomFallback = true; }
#endif
    if (hrir == nullptr) hrir = std::make_unique<mateo::spatial::SphericalHeadModel> (fs);
    juce::String note;
    double dist = 2.0;
    const auto room = currentRoomModel (note, dist);
    if (phoneOpts.room == 0 && room.name != "Twoja reżyserka (pomiar)") roomFallback = true;
    std::vector<mateo::spatial::VirtualSpeaker> spk;
    for (const auto& n : infinity.headphoneStage().busSpeakers()) spk.push_back (mateo::spatial::standardSpeaker (n, dist, phoneOpts.angleDeg));
    if (spk.empty())
    {
        builtRoom.reset();
        infinity.headphoneStage().setBrirs (nullptr);
        roomStatus = pl ("Szyna bez kanałów L i P - wirtualna reżyserka niedostępna.");
        roomFallback = true;
        return;
    }
    auto set = std::make_unique<mateo::spatial::BrirSet> (mateo::spatial::buildBrirs (room, spk, *hrir, fs));
    infinity.headphoneStage().setBrirs (set.get());
    builtRoom = std::move (set);
    roomStatus = note + "  |  HRTF: " + juce::String::fromUTF8 (hrir->name().c_str()) + (hrirNote.isNotEmpty() ? "  |  " + hrirNote : juce::String());
}

bool MateoProcessor::useHeadphoneProfile (const juce::String& name, juce::String& error)
{
    mateo::headphone::HeadphoneProfile p;
    if (! mateo::HeadphoneProfiles::load (name, p, error)) return false;
    useHeadphoneProfile (p);
    return true;
}

void MateoProcessor::useHeadphoneProfile (const mateo::headphone::HeadphoneProfile& p)
{
    activePhones = std::make_unique<mateo::headphone::HeadphoneProfile> (p);
    phoneProfileName = juce::String::fromUTF8 (p.name.c_str());
    infinity.headphoneStage().setProfile (activePhones.get());
    ambiStage.setProfile (activePhones.get());
}

void MateoProcessor::clearHeadphoneProfile()
{
    activePhones.reset();
    phoneProfileName.clear();
    infinity.headphoneStage().setProfile (nullptr);
    ambiStage.setProfile (nullptr);
}

void MateoProcessor::clearCorrectionProfile()
{
    activeCorrection.reset();
    correctionName.clear();
    correctionError.clear();
    infinity.roomCorrection().setProfile (nullptr);
    rebuildSystemLayout();
}

bool MateoProcessor::startAcousticMeasurement (juce::String& error, bool verifyCorrection)
{
    if (loopbackRunner.state() == mateo::LoopbackRunner::State::Running)
    {
        error = juce::String::fromUTF8 ("Trwa test pętli - poczekaj na jego koniec.");
        return false;
    }
    auto& s = acousticSession();
    mateo::AcousticRunner::Job job;
    if (verifyCorrection && ! s.hasProfile)
    {
        error = juce::String::fromUTF8 ("Najpierw oblicz korekcję (KOREKCJA → OBLICZ KOREKCJĘ).");
        return false;
    }
    for (const auto& spk : s.speakers)
    {
        if (! spk.enabled) continue;
        mateo::AcousticRunner::Target t;
        t.name = spk.name;
        t.outChannel = spk.outChannel;
        t.isSub = spk.isSub;
        if (verifyCorrection)
        {
            // the speaker plays through its correction (EQ and gain; the alignment delay is left out so
            // the distance stays readable)
            const double fs = acousticRunner.sampleRate();
            for (const auto& c : s.profile.channels)
                if (juce::String::fromUTF8 (c.speaker.c_str()) == spk.name)
                {
                    for (const auto& b : c.bands) t.eq.push_back (mateo::dsp::designEqBand (b, fs));
                    t.eqGain = std::pow (10.0, c.gainDb / 20.0);
                }
        }
        job.speakers.push_back (std::move (t));
    }
    auto& g = GlobalSettings::get();
    job.loopOut = g.loopbackOutChannel();
    job.loopIn = g.loopbackInChannel();
    for (const auto& t : job.speakers)
        if (t.outChannel == job.loopOut) job.loopOut = job.loopIn = -1;      // never a sweep into the cable and a speaker at once
    if (job.loopIn == s.micChannel) job.loopOut = job.loopIn = -1;
    job.calibrated = s.spl.valid();
    job.offsetDb = s.spl.offsetDb;
    job.maxOutputDbfs = s.maxOutputDbfs;
    job.maxSpl = s.maxSpl;
    job.targetLevel = job.calibrated ? std::min (s.targetSpl, s.maxSpl - 6.0) : s.targetUncalDbfs;
    if (! acousticRunner.startMeasurement (job, error)) return false;
    acousticVerify = verifyCorrection;
    acousticImmersive = false;
    return true;
}

//==============================================================================
// etap M10: IMMERSIVE LAB
bool MateoProcessor::startImmersiveMeasurement (juce::String& error, bool verify)
{
    if (loopbackRunner.state() == mateo::LoopbackRunner::State::Running)
    {
        error = juce::String::fromUTF8 ("Trwa test pętli - poczekaj na jego koniec.");
        return false;
    }
    auto& s = acousticSession();
    const auto& im = s.immersive;
    mateo::AcousticRunner::Job job;
    const mateo::ImmersiveAnalysis* an = nullptr;
    if (verify)
    {
        an = &immersiveAnalysis();
        if (! an->calibrated)
        {
            error = juce::String::fromUTF8 ("Najpierw zmierz wszystkie głośniki w punkcie ŚRODEK.");
            return false;
        }
    }
    for (const auto& spk : im.speakers)
    {
        if (! spk.enabled || spk.outChannel < 0) continue;
        mateo::AcousticRunner::Target t;
        t.name = spk.name;
        t.outChannel = spk.outChannel;
        t.isSub = spk.isSub;
        if (verify)
            for (const auto& c : an->correction.speakers)
                if (juce::String::fromUTF8 (c.name.c_str()) == spk.name)
                {
                    const double fs = acousticRunner.sampleRate();
                    for (const auto& b : c.bands) t.eq.push_back (mateo::dsp::designEqBand (b, fs));
                    t.eqGain = std::pow (10.0, c.gainDb / 20.0);
                    t.delayMs = c.delayMs;
                }
        job.speakers.push_back (std::move (t));
    }
    if (job.speakers.empty())
    {
        error = juce::String::fromUTF8 ("Żaden głośnik systemu nie ma wyjścia.");
        return false;
    }
    auto& g = GlobalSettings::get();
    job.loopOut = g.loopbackOutChannel();
    job.loopIn = g.loopbackInChannel();
    for (const auto& t : job.speakers)
        if (t.outChannel == job.loopOut) job.loopOut = job.loopIn = -1;
    if (job.loopIn == s.micChannel) job.loopOut = job.loopIn = -1;
    job.calibrated = s.spl.valid();
    job.offsetDb = s.spl.offsetDb;
    job.maxOutputDbfs = s.maxOutputDbfs;
    job.maxSpl = s.maxSpl;
    job.targetLevel = job.calibrated ? std::min (s.targetSpl, s.maxSpl - 6.0) : s.targetUncalDbfs;
    if (! acousticRunner.startMeasurement (job, error)) return false;
    acousticVerify = verify;
    acousticImmersive = true;
    return true;
}

const mateo::ImmersiveAnalysis& MateoProcessor::immersiveAnalysis()
{
    const double fs = acousticRunner.sampleRate() > 0.0 ? acousticRunner.sampleRate() : sampleRate;
    if (immersiveCache == nullptr || immersiveCacheRev != acousticRev.load() || std::abs (immersiveCacheFs - fs) > 0.5)
    {
        immersiveCache = std::make_unique<mateo::ImmersiveAnalysis> (acousticSession().immersiveAnalysis (fs));
        immersiveCacheRev = acousticRev.load();
        immersiveCacheFs = fs;
    }
    return *immersiveCache;
}

juce::String MateoProcessor::makeImmersiveProfile (const juce::String& name)
{
    const auto& a = immersiveAnalysis();
    if (! a.calibrated || ! a.correction.ok) return juce::String::fromUTF8 ("Najpierw zmierz wszystkie głośniki systemu w punkcie ŚRODEK.");
    auto p = acousticSession().makeImmersiveProfile (a, name.trim().isEmpty() ? juce::String::fromUTF8 ("System ") + acousticSession().immersive.layoutId : name.trim());
    std::string err;
    if (! p.validate (err)) return juce::String::fromUTF8 (err.c_str());
    const auto e = mateo::CorrectionProfiles::save (p);
    if (e.isNotEmpty()) return e;
    useCorrectionProfile (p);
    immersiveProfile = juce::String::fromUTF8 (p.name.c_str());
    return {};
}

void MateoProcessor::storeAcousticResult (const mateo::AcousticRunner::Target& t, const mateo::acoustic::SweepPlan& plan,
                                          const std::vector<double>& mic, const std::vector<double>* loop)
{
    auto& s = acousticSession();
    double fallback = -1.0;
    const auto rec = GlobalSettings::get().loopback();
    if (rec.valid && std::abs (rec.sampleRate - plan.fs) < 0.5) fallback = rec.latencySamples;
    if (acousticImmersive)
    {
        // etap M10: a measurement of IMMERSIVE LAB at the current microphone point
        auto& im = s.immersive;
        mateo::StoredMeasurement m;
        m.speaker = t.name;
        m.position = im.slot + 1;
        m.withCorrection = acousticVerify;
        m.when = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M");
        m.result = mateo::acoustic::analyseAcoustic (plan, mic, loop, fallback, s.mic.loaded() ? &s.mic : nullptr, s.spl, mateo::AcousticSession::kSpeedOfSound);
        im.measurements.erase (std::remove_if (im.measurements.begin(), im.measurements.end(),
                                               [&m] (const mateo::StoredMeasurement& x)
                                               { return x.speaker == m.speaker && x.position == m.position && x.withCorrection == m.withCorrection; }),
                               im.measurements.end());
        im.measurements.push_back (std::move (m));
        acousticSessionChanged();
        return;
    }
    mateo::StoredMeasurement m;
    m.speaker = t.name;
    m.position = s.position;
    m.withCorrection = acousticVerify;
    m.when = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M");
    m.result = mateo::acoustic::analyseAcoustic (plan, mic, loop, fallback, s.mic.loaded() ? &s.mic : nullptr, s.spl);
    s.measurements.erase (std::remove_if (s.measurements.begin(), s.measurements.end(),
                                          [&m] (const mateo::StoredMeasurement& x)
                                          { return x.speaker == m.speaker && x.position == m.position && x.withCorrection == m.withCorrection; }),
                          s.measurements.end());
    s.measurements.push_back (std::move (m));
    acousticSessionChanged();
}

MateoProcessor::~MateoProcessor()
{
    if (systemCapture != nullptr) systemCapture->stop();
    refCancel = true;
    if (refWorker != nullptr && refWorker->joinable()) refWorker->join();
    if (netlistWorker != nullptr && netlistWorker->joinable()) netlistWorker->join();
    if (dnaWorker != nullptr && dnaWorker->joinable()) dnaWorker->join();
    sceneCancel = true;
    if (sceneWorker != nullptr && sceneWorker->joinable()) sceneWorker->join();
    if (admWorker != nullptr && admWorker->joinable()) admWorker->join();
    if (admPlanWorker != nullptr && admPlanWorker->joinable()) admPlanWorker->join();
    admPlanNow = nullptr;
    admFileNow = nullptr;
    cancelPendingUpdate();
}

//==============================================================================
// MASZYNA POMIAROWA
monitor::ChainSettings MateoProcessor::chainSettings() const noexcept
{
    monitor::ChainSettings s;
    s.mode = monitorState.mode.load() == 1 ? monitor::ListenMode::Monitor : monitor::ListenMode::Mix;
    s.analogInMonitor = monitorState.analogInMonitor.load();
    s.translation = monitorState.translation.load();
    s.listenReference = monitorState.listenReference.load();
    s.roomCorrection = monitorState.roomCorrection.load();
    s.correctionCompare = monitorState.correctionCompare.load();
    s.standalone = isStandaloneApp();
    s.nonRealtime = isNonRealtime();
    s.mixingWork = monitorState.mixingWork.load();
    // the Standalone program sends the low end to the subwoofer only when it has an output
    s.bassManagement = monitorState.bassManagement.load() && (! routingOn || subwooferRouted());
    s.crossoverHz = static_cast<double> (monitorState.crossoverHz.load());
    s.lfePlus10 = monitorState.lfePlus10.load();
    s.headphones = monitorState.headphones.load();
    s.virtualRoom = monitorState.virtualRoom.load();
    s.headphoneEq = monitorState.headphoneEq.load();
    return s;
}

void MateoProcessor::setPhaseMode (int mode)
{
    infinity.roomCorrection().setPhaseMode (mode == 2 ? monitor::PhaseMode::Linear : monitor::PhaseMode::Mixed);
    if (systemRoomPrepared) systemRoom.setPhaseMode (mode == 2 ? monitor::PhaseMode::Linear : monitor::PhaseMode::Mixed);
}

void MateoProcessor::refreshSpeakerRouting()
{
    if (! isStandaloneApp()) return;
    juce::BigInteger outs;
    if (routingTest) outs = routingTestOuts;
    else if (auto* dm = deviceManager())
    {
        if (auto* d = dm->getCurrentAudioDevice()) outs = d->getActiveOutputChannels();
    }
    else return;
    auto indexOf = [&outs] (int ch)
    {
        if (ch < 0 || ! outs[ch]) return -1;
        int k = 0;
        for (int i = 0; i < ch; ++i) if (outs[i]) ++k;
        return k;
    };
    const auto& s = acousticSession();
    int abs[3] = { 0, 1, -1 };
    for (const auto& spk : s.speakers)
    {
        if (spk.isSub) abs[kRouteSub] = spk.enabled ? spk.outChannel : -1;
        else if (spk.name == "L") abs[kRouteL] = spk.outChannel;
        else if (spk.name == "P") abs[kRouteP] = spk.outChannel;
    }
    // headphones (etap M7): the ears on the headphone outputs, the subwoofer silent
    if (monitorState.headphones.load())
    {
        if (s.phonesOut >= 0) { abs[kRouteL] = s.phonesOut; abs[kRouteP] = s.phonesOut + 1; }
        abs[kRouteSub] = -1;
    }
    for (int r = 0; r < 3; ++r)
    {
        const int idx = indexOf (abs[r]);
        routeIdx[static_cast<size_t> (r)] = idx;
        routeAbs[static_cast<size_t> (r)] = idx >= 0 ? abs[r] : -1;
    }
    // etap M10: the whole system (on headphones: the ears on the headphone outputs, the rest silent)
    for (int k = 0; k < kSys; ++k)
    {
        int a = immersiveOn && k < preparedChannels ? sysOut[static_cast<size_t> (k)] : -1;
        if (immersiveOn && monitorState.headphones.load())
        {
            const auto& nm = sysNames[static_cast<size_t> (k)];
            a = s.phonesOut >= 0 && k < preparedChannels && (nm == "L" || nm == "P") ? s.phonesOut + (nm == "P" ? 1 : 0) : -1;
        }
        const int idx = indexOf (a);
        sysIdx[static_cast<size_t> (k)] = idx;
        sysAbs[static_cast<size_t> (k)] = idx >= 0 ? a : -1;
    }
    // etap M8: the program inputs (a pair of device inputs, e.g. TotalMix Loopback); the microphone
    // input of ACOUSTIC LAB is never played
    juce::BigInteger ins;
    bool known = false;
    if (routingTestInputs) { ins = routingTestIns; known = true; }
    else if (auto* dm = deviceManager())
        if (auto* d = dm->getCurrentAudioDevice()) { ins = d->getActiveInputChannels(); known = true; }
    auto inIndexOf = [&ins, known] (int ch)
    {
        if (! known) return ch;               // no device to ask (tests): the channels in order
        if (ch < 0 || ! ins[ch]) return -1;
        int k = 0;
        for (int i = 0; i < ch; ++i) if (ins[i]) ++k;
        return k;
    };
    const int a = juce::jmax (0, program.inputChannel);
    inIdx[0] = inIndexOf (a);
    inIdx[1] = inIndexOf (a + 1);
    programBlocked = s.micChannel >= 0 && (s.micChannel == a || s.micChannel == a + 1);
}

void MateoProcessor::setProgramChoice (const ProgramChoice& c)
{
    program = c;
    program.source = juce::jlimit (0, 1, c.source);
    program.inputChannel = juce::jmax (0, c.inputChannel);
    GlobalSettings::ProgramSource ps;
    ps.kind = program.source;
    ps.inputChannel = program.inputChannel;
    ps.endpointId = program.endpointId;
    ps.endpointName = program.endpointName;
    GlobalSettings::get().setProgramSource (ps);
    programKind = program.source;
    refreshSpeakerRouting();
    applyProgramCapture();
}

void MateoProcessor::applyProgramCapture()
{
    // the capture of Windows runs only in the Standalone program, only when it is the source
    const bool want = isStandaloneApp() && program.source == 1 && ! captureDisabled;
    if (! want)
    {
        if (systemCapture != nullptr) systemCapture->stop();
        return;
    }
    if (systemCapture == nullptr) systemCapture = std::make_unique<mateo::platform::SystemAudioCapture> (systemSource);
    const auto st = systemCapture->status();
    if (! systemCapture->isStarted() || st.followsDefault != program.endpointId.isEmpty()
        || (! program.endpointId.isEmpty() && juce::String::fromUTF8 (st.endpointId.c_str()) != program.endpointId))
        systemCapture->start (program.endpointId.toStdString());
}

//==============================================================================
// etap M8: listening profiles
mateo::ListeningProfile MateoProcessor::captureListeningProfile (const juce::String& name) const
{
    mateo::ListeningProfile p;
    p.name = name;
    auto& v = p.values;
    v.set ("roomCorrection", monitorState.roomCorrection.load());
    v.set ("correctionProfile", correctionName);
    v.set ("mixingWork", monitorState.mixingWork.load());
    v.set ("phaseMode", phaseMode() == 2 ? 2 : 1);
    v.set ("bassManagement", monitorState.bassManagement.load());
    v.set ("crossoverHz", monitorState.crossoverHz.load());
    v.set ("lfePlus10", monitorState.lfePlus10.load());
    v.set ("translation", monitorState.translation.load());
    v.set ("analogInMonitor", monitorState.analogInMonitor.load());
    v.set ("headphones", monitorState.headphones.load());
    v.set ("headphoneEq", monitorState.headphoneEq.load());
    v.set ("headphoneProfile", phoneProfileName);
    v.set ("virtualRoom", monitorState.virtualRoom.load());
    v.set ("phoneRoom", phoneOpts.room);
    v.set ("phoneHrir", phoneOpts.hrir);
    v.set ("sofaPath", phoneOpts.sofaPath);
    v.set ("phoneAngle", phoneOpts.angleDeg);
    return p;
}

MateoProcessor::ProfileResult MateoProcessor::applyListeningProfile (const mateo::ListeningProfile& p)
{
    using LP = mateo::ListeningProfiles;
    ProfileResult r;
    const auto& v = p.values;
    auto has = [&v] (const char* k) { return v.contains (k); };
    auto note = [&r] (const char* key, const juce::var& value) { r.changed.add (LP::label (key) + ": " + LP::valueText (key, value)); };
    auto setBool = [&] (const char* key, std::atomic<bool>& a)
    {
        if (! has (key)) return;
        const bool b = static_cast<bool> (v[key]);
        if (a.load() != b) { a = b; note (key, b); }
    };
    auto setInt = [&] (const char* key, std::atomic<int>& a)
    {
        if (! has (key)) return;
        const int x = static_cast<int> (v[key]);
        if (a.load() != x) { a = x; note (key, x); }
    };

    setBool ("analogInMonitor", monitorState.analogInMonitor);
    setInt ("translation", monitorState.translation);
    // room correction and its profile
    if (has ("correctionProfile"))
    {
        const auto name = v["correctionProfile"].toString();
        if (name.isEmpty())
        {
            if (correctionProfile() != nullptr) { clearCorrectionProfile(); note ("correctionProfile", name); }
        }
        else if (name != correctionName || correctionProfile() == nullptr)
        {
            juce::String err;
            if (useCorrectionProfile (name, err)) note ("correctionProfile", name);
            else r.problems.add (err);
        }
    }
    setBool ("roomCorrection", monitorState.roomCorrection);
    setBool ("mixingWork", monitorState.mixingWork);
    if (has ("phaseMode"))
    {
        const int pm = static_cast<int> (v["phaseMode"]) == 2 ? 2 : 1;
        if ((phaseMode() == 2 ? 2 : 1) != pm) { setPhaseMode (pm); note ("phaseMode", pm); }
    }
    setBool ("bassManagement", monitorState.bassManagement);
    setInt ("crossoverHz", monitorState.crossoverHz);
    setBool ("lfePlus10", monitorState.lfePlus10);
    // headphones: the Standalone program switches them; in a DAW the place of the instance decides
    if (has ("headphones"))
    {
        const bool b = static_cast<bool> (v["headphones"]);
        if (monitorState.headphones.load() != b)
        {
            if (isStandaloneApp())
            {
                monitorState.headphones = b;
                note ("headphones", b);
                refreshSpeakerRouting();
            }
            else
                r.kept.add (LP::label ("headphones") + juce::String::fromUTF8 (": zostaje ") + LP::valueText ("headphones", monitorState.headphones.load())
                            + juce::String::fromUTF8 (" (w DAW decyduje miejsce tej instancji: Control Room albo Phones)"));
        }
    }
    if (has ("headphoneProfile"))
    {
        const auto name = v["headphoneProfile"].toString();
        if (name.isEmpty())
        {
            if (headphoneProfile() != nullptr) { clearHeadphoneProfile(); note ("headphoneProfile", name); }
        }
        else if (name != phoneProfileName || headphoneProfile() == nullptr)
        {
            juce::String err;
            if (useHeadphoneProfile (name, err)) note ("headphoneProfile", name);
            else r.problems.add (err);
        }
    }
    setBool ("headphoneEq", monitorState.headphoneEq);
    // the virtual room: options first, then the switch
    auto o = phoneOpts;
    if (has ("phoneRoom")) o.room = juce::jlimit (0, 2, static_cast<int> (v["phoneRoom"]));
    if (has ("phoneHrir")) o.hrir = juce::jlimit (0, 1, static_cast<int> (v["phoneHrir"]));
    if (has ("sofaPath")) o.sofaPath = v["sofaPath"].toString();
    if (has ("phoneAngle")) o.angleDeg = juce::jlimit (15.0, 45.0, static_cast<double> (v["phoneAngle"]));
    const bool optsChanged = o.room != phoneOpts.room || o.hrir != phoneOpts.hrir || o.sofaPath != phoneOpts.sofaPath || std::abs (o.angleDeg - phoneOpts.angleDeg) > 1e-9;
    if (o.room != phoneOpts.room) note ("phoneRoom", o.room);
    if (o.hrir != phoneOpts.hrir) note ("phoneHrir", o.hrir);
    if (o.sofaPath != phoneOpts.sofaPath) note ("sofaPath", o.sofaPath);
    if (std::abs (o.angleDeg - phoneOpts.angleDeg) > 1e-9) note ("phoneAngle", o.angleDeg);
    setBool ("virtualRoom", monitorState.virtualRoom);
    if (optsChanged) setPhoneOptions (o);
    else if (monitorState.virtualRoom.load() && builtRoom == nullptr) rebuildVirtualRoom();

    // what the profile switches on but cannot do
    if (monitorState.roomCorrection.load() && correctionProfile() == nullptr)
        r.problems.add (juce::String::fromUTF8 ("Korekcja pomieszczenia jest włączona, ale nie ma profilu korekcji (ACOUSTIC LAB)."));
    if (monitorState.headphoneEq.load() && headphoneProfile() == nullptr)
        r.problems.add (juce::String::fromUTF8 ("Korekcja słuchawek jest włączona, ale nie ma profilu słuchawek (HEADPHONE LAB)."));
    listeningName = p.name;
    return r;
}

mateo::platform::SystemAudioCapture::Status MateoProcessor::systemCaptureStatus() const
{
    if (systemCapture == nullptr) return {};
    return systemCapture->status();
}

juce::String MateoProcessor::busLayoutName() const
{
    if (immersiveOn)
    {
        juce::StringArray parts;
        for (int k = 0; k < preparedChannels; ++k)
        {
            const int a = sysAbs[static_cast<size_t> (k)].load();
            parts.add (systemChannelName (k) + " " + (a >= 0 ? juce::String (a + 1) : juce::String ("-")));
        }
        return pl ("CAŁY SYSTEM → ") + parts.joinIntoString (" · ");
    }
    if (routingOn)
    {
        auto out = [this] (int r) { const int a = routeAbs[static_cast<size_t> (r)].load(); return a >= 0 ? juce::String (a + 1) : juce::String ("-"); };
        return pl ("L / P / SUB → WYJŚCIA ") + out (kRouteL) + " / " + out (kRouteP) + " / " + out (kRouteSub);
    }
    const auto set = getChannelLayoutOfBus (false, 0);
    if (set == juce::AudioChannelSet::stereo()) return "STEREO";
    if (set == juce::AudioChannelSet::mono()) return "MONO";
    if (ambiBusOrder > 0) return "AMBISONICS " + juce::String (ambiBusOrder) + pl (". RZĘDU (") + juce::String (set.size()) + ")";
    // the channels themselves when the host gives no name (Cubase 3.1: L R C LFE)
    juce::StringArray names;
    for (int c = 0; c < set.size(); ++c) names.add (juce::AudioChannelSet::getAbbreviatedChannelTypeName (set.getTypeOfChannel (c)));
    auto desc = set.getDescription();
    if (desc.isEmpty() || desc.containsIgnoreCase ("unknown") || desc.containsIgnoreCase ("discrete"))
    {
        const bool lfe = set.getChannelIndexForType (juce::AudioChannelSet::LFE) >= 0;
        desc = juce::String (set.size() - (lfe ? 1 : 0)) + (lfe ? ".1" : ".0");
    }
    return desc.toUpperCase() + " (" + names.joinIntoString (" ") + ")";
}

void MateoProcessor::loadReference (const juce::File& f)
{
    refCancel = true;
    if (refWorker != nullptr && refWorker->joinable()) refWorker->join();
    refCancel = false;
    refBusy = true;
    refProgress = 0.0f;
    refFile = f;
    {
        std::lock_guard<std::mutex> lk (refLock);
        refStatus = pl ("Wczytuję: ") + f.getFileName();
    }
    const double fs = sampleRate;
    refWorker = std::make_unique<std::thread> ([this, f, fs]
    {
        juce::String message;
        std::unique_ptr<analysis::ReferenceTrack> track;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        if (reader == nullptr)
        {
            message = pl ("Nie da się odczytać pliku (obsługiwane: WAV, AIFF, FLAC, OGG, MP3).");
        }
        else if (reader->lengthInSamples > static_cast<juce::int64> (reader->sampleRate * 60.0 * 20.0))
        {
            message = pl ("Plik jest dłuższy niż 20 minut.");
        }
        else
        {
            const int n = static_cast<int> (reader->lengthInSamples);
            juce::AudioBuffer<float> buf (2, n);
            reader->read (&buf, 0, n, 0, true, reader->numChannels > 1);
            if (reader->numChannels < 2) buf.copyFrom (1, 0, buf, 0, 0, n);
            std::vector<float> l (buf.getReadPointer (0), buf.getReadPointer (0) + n), r (buf.getReadPointer (1), buf.getReadPointer (1) + n);
            refProgress = 0.1f;
            bool ok = true;
            if (std::abs (reader->sampleRate - fs) > 0.5)
            {
                dsp::SincResampler rs (reader->sampleRate, fs);
                auto prog = [this] (float v) { refProgress = 0.1f + 0.4f * v; return ! refCancel.load(); };
                l = rs.process (l.data(), n, prog);
                auto prog2 = [this] (float v) { refProgress = 0.5f + 0.4f * v; return ! refCancel.load(); };
                r = rs.process (r.data(), n, prog2);
                ok = ! refCancel.load() && ! l.empty();
            }
            if (ok)
            {
                track = analysis::analyseReference (std::move (l), std::move (r), fs, f.getFileName().toStdString());
                message = pl ("Wzorzec gotowy: ") + f.getFileName() + "  (" + juce::String (track->seconds(), 1) + " s, "
                        + juce::String (track->integratedLufs, 1) + " LUFS)";
            }
            else message = pl ("Przerwano wczytywanie.");
        }
        {
            std::lock_guard<std::mutex> lk (refLock);
            refStatus = message;
            refReady = std::move (track);
        }
        refProgress = 1.0f;
        refBusy = false;
        triggerAsyncUpdate();
    });
}

void MateoProcessor::installPendingReference()
{
    std::unique_ptr<analysis::ReferenceTrack> t;
    {
        std::lock_guard<std::mutex> lk (refLock);
        t = std::move (refReady);
    }
    if (t == nullptr) return;
    refLoadedFs = t->fs;
    infinity.reference().install (std::move (t));
    if (refLoopOn) infinity.reference().setLoop (true, refLoopA, refLoopB);
}

void MateoProcessor::clearReference()
{
    refCancel = true;
    if (refWorker != nullptr && refWorker->joinable()) refWorker->join();
    refCancel = false;
    infinity.reference().clear();
    monitorState.listenReference = false;
    refFile = juce::File();
    refLoadedFs = 0.0;
    refLoopOn = false;
    std::lock_guard<std::mutex> lk (refLock);
    refStatus = {};
}

void MateoProcessor::setReferenceLoop (bool on, double a, double b)
{
    refLoopOn = on;
    refLoopA = a;
    refLoopB = b;
    infinity.reference().setLoop (on, a, b);
}

juce::String MateoProcessor::referenceStatus() const
{
    std::lock_guard<std::mutex> lk (refLock);
    return refStatus;
}

void MateoProcessor::housekeeping()
{
    infinity.reference().collectRetired();
}

juce::AudioDeviceManager* MateoProcessor::deviceManager() const
{
    return testDeviceManager != nullptr ? testDeviceManager : standalone::deviceManager();
}

juce::Value* MateoProcessor::standaloneMuteInput() const
{
    return standalone::muteInputValue();
}

//==============================================================================
// Analog DNA
dna::Values MateoProcessor::currentValues() const
{
    dna::Values v;
    for (const auto& p : dna::paramTable()) v.push_back ({ p.id, cache.v (p.id) });
    for (const char* id : { "seed", "mode", "model" }) v.push_back ({ id, cache.v (id) });
    return v;
}

dna::Values MateoProcessor::snapshotValues (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    const auto tree = (slot == activeSlot || ! snapshots[slot].isValid()) ? parameterSnapshot() : snapshots[slot];
    dna::Values v;
    auto read = [&tree] (const char* id, double fallback)
    {
        for (int i = 0; i < tree.getNumChildren(); ++i)
        {
            const auto c = tree.getChild (i);
            if (c.getProperty ("id").toString() == id) return static_cast<double> (c.getProperty ("value"));
        }
        return fallback;
    };
    for (const auto& p : dna::paramTable()) v.push_back ({ p.id, read (p.id, p.neutral) });
    for (const char* id : { "seed", "mode", "model" }) v.push_back ({ id, read (id, 0.0) });
    return v;
}

void MateoProcessor::applyDnaChanges (const std::vector<dna::Change>& changes)
{
    for (const auto& c : changes)
        if (! c.locked) setParam (c.id.c_str(), static_cast<float> (c.after));
}

void MateoProcessor::measureDnaAsync()
{
    if (dnaBusy.load()) return;
    if (dnaWorker != nullptr && dnaWorker->joinable()) dnaWorker->join();
    dnaBusy = true;
    dnaProgressValue = 0.0f;
    const auto params = cache.toEngine();
    const double fs = sampleRate;
    dnaWorker = std::make_unique<std::thread> ([this, params, fs]
    {
        const auto f = engine::lab::measureDna (params, fs, [this] (float v, const std::string&) { dnaProgressValue = v; });
        {
            const juce::ScopedLock sl (statusLock);
            dnaLast = f;
        }
        dnaHasResult = true;
        dnaBusy = false;
    });
}

bool MateoProcessor::dnaResult (engine::lab::DnaFingerprint& out) const
{
    if (! dnaHasResult.load()) return false;
    const juce::ScopedLock sl (statusLock);
    out = dnaLast;
    return true;
}

//==============================================================================
void MateoProcessor::translateNetlist (const juce::String& netlistText, bool placeIntoMatrix)
{
    if (netlistWorker != nullptr && netlistWorker->joinable()) netlistWorker->join();
    uiState.setProperty ("audioNetlist", netlistText, nullptr);
    translating = true;
    {
        const juce::ScopedLock sl (statusLock);
        translateStatus = pl ("Tłumaczę netlistę na urządzenie audio...");
    }
    const std::string text = netlistText.toStdString();
    netlistWorker = std::make_unique<std::thread> ([this, text, placeIntoMatrix]
    {
        engine::NetlistInfo info;
        auto bank = engine::NetlistBank::build (text, info);
        juce::String msg;
        if (bank != nullptr)
        {
            analog.installNetlistBank (std::move (bank));
            engine::lab::setLabNetlist (text);
            auto ohms = [] (double z) { return z >= 1e6 ? juce::String (z / 1e6, 2) + pl (" MΩ") : (z >= 1e3 ? juce::String (z / 1e3, 1) + pl (" kΩ") : juce::String (juce::roundToInt (z)) + pl (" Ω")); };
            msg << pl ("Netlista działa jako urządzenie audio: ") << info.unknowns << pl (" niewiadomych, ") << info.nonlinear
                << pl (" elem. nieliniowych, wzmocnienie 1 kHz ") << juce::String (info.gain1kDb, 1) << " dB"
                << (info.normalise ? pl (" (poziom wyrównany)") : pl (" (bez wyrównania)"))
                << ", Zwe " << ohms (info.zin) << ", Zwy " << ohms (info.zout)
                << (info.supplyW > 0.0 ? pl (", zasilanie ") + juce::String (juce::roundToInt (info.supplyVolts)) + " V / " + juce::String (juce::roundToInt (info.supplyW * 1000.0)) + " mW" : juce::String())
                << pl (". Wejście ") << juce::String (info.input) << pl (", wyjście ") << juce::String (info.output) << ".";
            if (placeIntoMatrix) placePending = true;
        }
        else
        {
            msg << pl ("Nie udało się przetłumaczyć: ") << juce::String::fromUTF8 (info.message.c_str());
        }
        {
            const juce::ScopedLock sl (statusLock);
            translateStatus = msg;
        }
        translating = false;
        triggerAsyncUpdate();
    });
}

juce::String MateoProcessor::netlistStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return translateStatus;
}

void MateoProcessor::setParam (const char* id, float realValue)
{
    if (auto* rp = apvts.getParameter (id))
        rp->setValueNotifyingHost (rp->convertTo0to1 (realValue));
}

void MateoProcessor::applyMatrixChain (const presets::MatrixChain& c)
{
    setParam (params::kMode, 2.0f);
    setParam (params::kMxParallel, c.parallel ? 1.0f : 0.0f);
    setParam (params::kMxBlend, c.blend);
    for (int k = 0; k < 8; ++k)
    {
        setParam (params::mxTypeId (k), static_cast<float> (c.types[k]));
        setParam (params::mxOnId (k), 1.0f);
        setParam (params::mxTrimId (k), c.trims[k]);
    }
}

void MateoProcessor::copyCurrentChainToMatrix()
{
    // the devices the current mode actually uses (positions 1..8), in signal order
    engine::StageType types[engine::kChainPositions];
    engine::AnalogEngine::chainFor (cache.toEngine(), types);
    int k = 0;
    for (int pos = 1; pos <= engine::kMatrixSlots; ++pos)
        if (types[pos] != engine::StageType::None && k < 8)
        {
            setParam (params::mxTypeId (k), static_cast<float> (params::matrixIndexOf (types[pos])));
            setParam (params::mxOnId (k), 1.0f);
            setParam (params::mxTrimId (k), 0.0f);
            ++k;
        }
    for (; k < 8; ++k) setParam (params::mxTypeId (k), 0.0f);
    setParam (params::kMxParallel, 0.0f);
    setParam (params::kMode, 2.0f);
}

bool MateoProcessor::saveMatrixChain (const juce::File& f)
{
    juce::XmlElement root ("MateoChain");
    root.setAttribute ("version", "1.0");
    root.setAttribute ("parallel", cache.v (params::kMxParallel) > 0.5f ? 1 : 0);
    root.setAttribute ("blend", static_cast<double> (cache.v (params::kMxBlend)));
    bool usesNetlist = false;
    for (int k = 0; k < 8; ++k)
    {
        auto* e = root.createNewChildElement ("Slot");
        const int t = static_cast<int> (cache.v (params::mxTypeId (k)));
        e->setAttribute ("type", juce::String (engine::stageTypeName (params::matrixSlotTypes()[static_cast<size_t> (juce::jlimit (0, 19, t))])));
        e->setAttribute ("on", cache.v (params::mxOnId (k)) > 0.5f ? 1 : 0);
        e->setAttribute ("trim", static_cast<double> (cache.v (params::mxTrimId (k))));
        usesNetlist = usesNetlist || params::matrixSlotTypes()[static_cast<size_t> (juce::jlimit (0, 19, t))] == engine::StageType::CustomNetlist;
    }
    if (usesNetlist && audioNetlist().isNotEmpty())
        root.createNewChildElement ("Netlist")->addTextElement (audioNetlist());
    return root.writeTo (f);
}

bool MateoProcessor::loadMatrixChain (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("MateoChain")) return false;
    setParam (params::kMode, 2.0f);
    setParam (params::kMxParallel, xml->getIntAttribute ("parallel") != 0 ? 1.0f : 0.0f);
    setParam (params::kMxBlend, static_cast<float> (xml->getDoubleAttribute ("blend", 50.0)));
    int k = 0;
    for (auto* e : xml->getChildWithTagNameIterator ("Slot"))
    {
        if (k >= 8) break;
        const auto name = e->getStringAttribute ("type");
        int idx = 0;
        for (size_t i = 0; i < params::matrixSlotTypes().size(); ++i)
            if (name == engine::stageTypeName (params::matrixSlotTypes()[i])) idx = static_cast<int> (i);
        setParam (params::mxTypeId (k), static_cast<float> (idx));
        setParam (params::mxOnId (k), e->getIntAttribute ("on", 1) != 0 ? 1.0f : 0.0f);
        setParam (params::mxTrimId (k), static_cast<float> (e->getDoubleAttribute ("trim", 0.0)));
        ++k;
    }
    if (auto* n = xml->getChildByName ("Netlist"))
        translateNetlist (n->getAllSubText(), false);
    return true;
}

bool MateoProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    // the Standalone program takes every channel of the device and routes the speakers itself (etap M6)
    if (isStandaloneApp()) return ! out.isDisabled() && out.size() <= 128 && in.size() <= 128;
    if (in != out || out.isDisabled()) return false;
    if (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) return true;
    // etap M9: an Ambisonics bus of order 1, 2 or 3 (4, 9 or 16 channels), in == out
    if (out.getAmbisonicOrder() >= 1) return out.getAmbisonicOrder() <= mateo::ambi::kMaxOrder;
    // MONITOR in a multichannel control room: symmetric layouts up to 9.1.6 (16 channels) with L and R
    return out.size() <= monitor::InfinityChain::kMaxChannels
        && out.getChannelIndexForType (juce::AudioChannelSet::left) >= 0
        && out.getChannelIndexForType (juce::AudioChannelSet::right) >= 0;
}

// etap M10: the name of the speaker a channel of the host feeds (the names of SPATIAL LAB / IMMERSIVE LAB)
std::string MateoProcessor::speakerNameOf (juce::AudioChannelSet::ChannelType t)
{
    using CS = juce::AudioChannelSet;
    switch (t)
    {
        case CS::left: return "L";
        case CS::right: return "P";
        case CS::centre: return "C";
        case CS::LFE: return "LFE";
        case CS::LFE2: return "LFE2";
        case CS::leftSurround: return "Ls";
        case CS::rightSurround: return "Ps";
        case CS::leftSurroundSide: return "Lss";
        case CS::rightSurroundSide: return "Pss";
        case CS::leftSurroundRear: return "Lrs";
        case CS::rightSurroundRear: return "Prs";
        case CS::wideLeft: return "Lw";
        case CS::wideRight: return "Pw";
        case CS::topFrontLeft: return "Ltf";
        case CS::topFrontRight: return "Ptf";
        case CS::topSideLeft: return "Ltm";
        case CS::topSideRight: return "Ptm";
        case CS::topRearLeft: return "Ltr";
        case CS::topRearRight: return "Ptr";
        default: return {};
    }
}

void MateoProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    blockSize = juce::jmax (16, samplesPerBlock);
    const auto set = getChannelLayoutOfBus (false, 0);
    // Standalone: inside, a 2.1 system (L, P, SUB on the LFE channel) routed to the chosen outputs
    routingOn = isStandaloneApp();
    // etap M9: an Ambisonics bus is decoded by its own stage (the analog machine works on L / R only)
    const int ambOrder = routingOn ? -1 : set.getAmbisonicOrder();
    ambiBusOrder = ambOrder >= 1 && ambOrder <= mateo::ambi::kMaxOrder ? ambOrder : 0;
    preparedChannels = routingOn ? 3 : juce::jlimit (1, monitor::InfinityChain::kMaxChannels, juce::jmax (1, set.size()));
    // etap M10: "graj przez cały system" - every connected speaker of IMMERSIVE LAB (L and P first)
    immersiveOn = false;
    if (routingOn && acousticSession().immersive.playThrough)
    {
        std::vector<const ImmersiveSpeaker*> order;
        const auto& im = acousticSession().immersive;
        for (const char* first : { "L", "P" })
            if (const auto* sp = im.find (first); sp != nullptr && sp->enabled && sp->outChannel >= 0 && ! sp->isSub) order.push_back (sp);
        if (order.size() == 2)
        {
            for (const auto& sp : im.speakers)
                if (sp.enabled && sp.outChannel >= 0 && sp.name != "L" && sp.name != "P" && static_cast<int> (order.size()) < kSys) order.push_back (&sp);
            if (order.size() >= 3)
            {
                immersiveOn = true;
                preparedChannels = static_cast<int> (order.size());
                for (size_t k = 0; k < order.size(); ++k)
                {
                    sysNames[k] = order[k]->name.toStdString();
                    sysSub[k] = order[k]->isSub;
                    sysOut[k] = order[k]->outChannel;
                }
            }
        }
    }
    chBuf.assign (static_cast<size_t> (preparedChannels), std::vector<double> (static_cast<size_t> (blockSize), 0.0));
    chPtr.assign (static_cast<size_t> (preparedChannels), nullptr);

    std::vector<monitor::ChannelRole> roles;
    std::vector<std::string> names;          // etap M10: the speaker of every channel
    if (immersiveOn)
    {
        for (int k = 0; k < preparedChannels; ++k)
        {
            roles.push_back (monitor::roleForSpeaker (sysNames[static_cast<size_t> (k)], sysSub[static_cast<size_t> (k)]));
            names.push_back (sysNames[static_cast<size_t> (k)]);
        }
        routingDirty = true;
        triggerAsyncUpdate();
        systemSource.prepare (sr, blockSize);
    }
    else if (routingOn)
    {
        roles = { monitor::ChannelRole::Left, monitor::ChannelRole::Right, monitor::ChannelRole::Lfe };
        names = { "L", "P", "LFE" };
        if (routeIdx[kRouteL].load() < 0 && routeIdx[kRouteP].load() < 0 && routeIdx[kRouteSub].load() < 0)
        {
            routeIdx[kRouteL] = 0; routeIdx[kRouteP] = 1;
            routeAbs[kRouteL] = 0; routeAbs[kRouteP] = 1;
        }
        routingDirty = true;
        triggerAsyncUpdate();
        systemSource.prepare (sr, blockSize);       // etap M8: the sound of Windows at this rate
    }
    phonesDirty = true;
    triggerAsyncUpdate();
    for (int c = 0; c < (routingOn ? 0 : preparedChannels); ++c)
    {
        using CS = juce::AudioChannelSet;
        auto r = monitor::ChannelRole::Other;
        if (preparedChannels == 1) r = monitor::ChannelRole::Left;
        else switch (set.getTypeOfChannel (c))
        {
            case CS::left: r = monitor::ChannelRole::Left; break;
            case CS::right: r = monitor::ChannelRole::Right; break;
            case CS::centre: r = monitor::ChannelRole::Centre; break;
            case CS::LFE: case CS::LFE2: r = monitor::ChannelRole::Lfe; break;
            case CS::leftSurround: case CS::leftSurroundSide: r = monitor::ChannelRole::SurroundLeft; break;
            case CS::rightSurround: case CS::rightSurroundSide: r = monitor::ChannelRole::SurroundRight; break;
            case CS::leftSurroundRear: case CS::topFrontLeft: case CS::topRearLeft: case CS::topSideLeft: case CS::wideLeft: case CS::leftCentre:
                r = monitor::ChannelRole::OtherLeft; break;
            case CS::rightSurroundRear: case CS::topFrontRight: case CS::topRearRight: case CS::topSideRight: case CS::wideRight: case CS::rightCentre:
                r = monitor::ChannelRole::OtherRight; break;
            default: break;
        }
        roles.push_back (r);
        names.push_back (preparedChannels == 1 ? std::string() : speakerNameOf (set.getTypeOfChannel (c)));
    }

    analog.setParams (cache.toEngine());
    analog.prepare (sr, blockSize);
    infinity.prepare (sr, blockSize, preparedChannels, roles, names);
    // etap M9: the decoding stage (the bus order, or order 3 for the scene played in Standalone /
    // a stereo instance), the test scene, the ring of SPATIAL LAB
    ambiStage.prepare (sr, blockSize, ambiBusOrder > 0 ? ambiBusOrder : mateo::ambi::kMaxOrder,
                       ambiBusOrder > 0 ? preparedChannels : (immersiveOn ? mateo::ambi::kMaxChannels : 2));
    // etap M10: the outputs of "Twój system" in an Ambisonics bus
    systemRoomOn = false;
    systemRoomPrepared = false;
    if (ambiBusOrder > 0)
    {
        std::array<monitor::ChannelRole, monitor::RoomCorrection::kMaxChannels> sr2 {};
        std::array<std::string, monitor::RoomCorrection::kMaxChannels> sn {};
        sr2.fill (monitor::ChannelRole::Other);
        if (systemLayout != nullptr)
            for (size_t k = 0; k < systemLayout->speakers.size() && k < sn.size(); ++k)
            {
                sn[k] = systemLayout->speakers[k].name;
                sr2[k] = monitor::roleForSpeaker (sn[k], systemLayout->speakers[k].lfe);
            }
        systemRoom.prepare (sr, preparedChannels, sr2, sn);
        systemRoom.setPhaseMode (infinity.roomCorrection().phaseMode());
        systemRoomPrepared = true;
        systemRoom.setProfile (systemLayout != nullptr ? activeCorrection.get() : nullptr);
    }
    scene.prepare (sr, mateo::ambi::kMaxOrder);
    sceneRingBuf.prepare (mateo::ambi::kMaxChannels, 1 << 16);
    ambiBuf.assign (static_cast<size_t> (mateo::ambi::kMaxChannels), std::vector<double> (static_cast<size_t> (blockSize), 0.0));
    ambiPtr.assign (static_cast<size_t> (mateo::ambi::kMaxChannels), nullptr);
    for (size_t c = 0; c < ambiBuf.size(); ++c) ambiPtr[c] = ambiBuf[c].data();
    // etap M11: the streamed tracks of an ADM programme and its two renderings
    admSlots.assign (static_cast<size_t> (kAdmMaxTracks), std::vector<float> (static_cast<size_t> (blockSize), 0.0f));
    admAmbiOut.assign (static_cast<size_t> (mateo::ambi::kMaxChannels), std::vector<float> (static_cast<size_t> (blockSize), 0.0f));
    admSpkOut.assign (static_cast<size_t> (mateo::obj::kMaxOutputs), std::vector<float> (static_cast<size_t> (blockSize), 0.0f));
    admSlotPtr.assign (static_cast<size_t> (kAdmMaxTracks), nullptr);
    admAmbiPtr.assign (static_cast<size_t> (mateo::ambi::kMaxChannels), nullptr);
    admSpkPtr.assign (static_cast<size_t> (mateo::obj::kMaxOutputs), nullptr);
    admRenderer.prepare (kAdmMaxItems);
    admRendererSpk.prepare (kAdmMaxItems);
    admReset = true;
    if (admFileOwned != nullptr && admFileOwned->stream != nullptr && admFileOwned->stream->length() > 0
        && std::abs (static_cast<double> (admFileOwned->stream->length()) / sr - admFileOwned->info.seconds()) > 1.0 / sr + 1e-6)
        admRateDirty = true;                                // another sample rate: the file is opened again for it
    auditionWasOn = false;
    spatialDirty = true;
    if (stageBinaural == nullptr || std::abs (stageBinaural->fs - sr) > 0.5 || (planDecoder != nullptr && planDecoder->order != spatialOrder()))
        triggerAsyncUpdate();
    reportedLatency = ambiBusOrder > 0 ? ambisonicLatency (chainSettings()) : infinity.totalLatency (analog, chainSettings());
    setLatencySamples (reportedLatency.load());
    if (systemLayout != nullptr && (immersiveOn || ambiBusOrder > 0)) spatialDirty = true;
    wasPlaying = false;
    // a reference converted for another sample rate is converted again
    if (refFile.existsAsFile() && refLoadedFs > 0.0 && std::abs (refLoadedFs - sr) > 0.5 && ! refBusy.load())
        triggerAsyncUpdate();
}

void MateoProcessor::releaseResources() {}

template <typename Sample>
void MateoProcessor::processAny (juce::AudioBuffer<Sample>& buffer)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = routingOn ? (immersiveOn ? preparedChannels : 3) : juce::jmin (preparedChannels, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    if (numCh == 0 || n == 0 || buffer.getNumChannels() == 0) return;
    if (measurementMute.load())
    {
        buffer.clear();        // the loopback test owns the outputs for a moment
        return;
    }

    auto p = cache.toEngine();
    if (blind.load()) p.autoGain = 2; // blind A/B/X is always loudness matched

    monitor::TransportInfo transport;
    transport.playing = true;
    // Analog Recall: deterministic restart of noise, drift and circuit state at each transport start
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            const bool playing = pos->getIsPlaying();
            if (playing && ! wasPlaying && cache.recall->load() > 0.5f)
            {
                const auto samplePos = pos->getTimeInSamples().orFallback (0);
                analog.recall (static_cast<std::uint64_t> (samplePos) * 0x9E3779B97F4A7C15ull + 1);
            }
            wasPlaying = playing;
            if (! isStandaloneApp()) transport.playing = playing;
            if (auto secs = pos->getTimeInSeconds()) { transport.valid = true; transport.seconds = *secs; }
        }
    }
    analog.setParams (p);
    const auto settings = chainSettings();

    const double blockTime = routingOn && programKind.load() == 1 ? (testClock != nullptr ? testClock() : mateo::monitor::AsyncSource::monotonicSeconds()) : -1.0;
    for (int off = 0; off < n; off += blockSize)
    {
        const int len = juce::jmin (blockSize, n - off);
        if (routingOn)
        {
            // Standalone: the program (a pair of inputs or the sound of Windows, etap M8); L, P and SUB
            // go to the outputs of ACOUSTIC LAB, every other output stays silent (the microphone input
            // of ACOUSTIC LAB never reaches a speaker)
            const int bufCh = buffer.getNumChannels();
            const int ins = juce::jmin (bufCh, getTotalNumInputChannels());
            // etap M10: the scene decoded to every speaker of the system (on headphones: binaurally)
            const bool sysScene = immersiveOn && sceneAudition.load() && ! settings.headphones;
            if (sysScene)
                auditionSystem (len, numCh);
            else if (sceneAudition.load())
                auditionScene (chBuf[0].data(), chBuf[1].data(), len, settings);      // etap M9: SPATIAL LAB
            else if (programKind.load() == 1)
                systemSource.pull (chBuf[0].data(), chBuf[1].data(), len, blockTime + off / sampleRate);
            else
            {
                const int il = programBlocked.load() ? -1 : inIdx[0].load(), ir0 = programBlocked.load() ? -1 : inIdx[1].load();
                const int ir = ir0 >= 0 ? ir0 : il;
                for (int i = 0; i < len; ++i)
                {
                    chBuf[0][static_cast<size_t> (i)] = il >= 0 && il < ins ? static_cast<double> (buffer.getSample (il, off + i)) : 0.0;
                    chBuf[1][static_cast<size_t> (i)] = ir >= 0 && ir < ins ? static_cast<double> (buffer.getSample (ir, off + i)) : 0.0;
                }
            }
            double pkL = 0.0, pkR = 0.0;
            for (int i = 0; i < len; ++i)
            {
                pkL = std::max (pkL, std::abs (chBuf[0][static_cast<size_t> (i)]));
                pkR = std::max (pkR, std::abs (chBuf[1][static_cast<size_t> (i)]));
            }
            if (! sysScene)
                for (int c = 2; c < numCh; ++c) std::fill (chBuf[static_cast<size_t> (c)].begin(), chBuf[static_cast<size_t> (c)].begin() + len, 0.0);
            if (pkL > programPk[0].load (std::memory_order_relaxed)) programPk[0].store (static_cast<float> (pkL), std::memory_order_relaxed);
            if (pkR > programPk[1].load (std::memory_order_relaxed)) programPk[1].store (static_cast<float> (pkR), std::memory_order_relaxed);
            for (int c = 0; c < numCh; ++c) chPtr[static_cast<size_t> (c)] = chBuf[static_cast<size_t> (c)].data();
            infinity.process (analog, settings, chPtr.data(), numCh, len, transport);
            for (int c = 0; c < bufCh; ++c) buffer.clear (c, off, len);
            for (int r = 0; r < numCh; ++r)
            {
                const int idx = immersiveOn ? sysIdx[static_cast<size_t> (r)].load() : routeIdx[static_cast<size_t> (r)].load();
                if (idx < 0 || idx >= bufCh) continue;
                Sample* o = buffer.getWritePointer (idx, off);
                const auto& b = chBuf[static_cast<size_t> (r)];
                for (int i = 0; i < len; ++i) o[i] += static_cast<Sample> (b[static_cast<size_t> (i)]);
            }
            transport.seconds += len / sampleRate;
            continue;
        }
        // etap M9: a stereo instance in MONITOR can play the scene of SPATIAL LAB instead of its input
        const bool audition = ambiBusOrder == 0 && sceneAudition.load() && monitor::InfinityChain::listeningAllowed (settings);
        if constexpr (std::is_same_v<Sample, double>)
        {
            for (int c = 0; c < numCh; ++c) chPtr[static_cast<size_t> (c)] = buffer.getWritePointer (c, off);
            if (ambiBusOrder > 0)
            {
                processAmbisonicBlock (chPtr.data(), numCh, len, settings);
                transport.seconds += len / sampleRate;
                continue;
            }
            if (audition)
            {
                for (int c = 2; c < numCh; ++c) std::fill (chPtr[static_cast<size_t> (c)], chPtr[static_cast<size_t> (c)] + len, 0.0);
                auditionScene (chPtr[0], numCh > 1 ? chPtr[1] : nullptr, len, settings);
            }
            infinity.process (analog, settings, chPtr.data(), numCh, len, transport);
        }
        else
        {
            for (int c = 0; c < numCh; ++c)
            {
                const float* in = buffer.getReadPointer (c, off);
                auto& b = chBuf[static_cast<size_t> (c)];
                for (int i = 0; i < len; ++i) b[static_cast<size_t> (i)] = in[i];
                chPtr[static_cast<size_t> (c)] = b.data();
            }
            if (ambiBusOrder > 0)
            {
                // float -> double -> float is exact: an untouched scene (MIX) stays bit for bit
                processAmbisonicBlock (chPtr.data(), numCh, len, settings);
                for (int c = 0; c < numCh; ++c)
                {
                    float* o = buffer.getWritePointer (c, off);
                    const auto& b = chBuf[static_cast<size_t> (c)];
                    for (int i = 0; i < len; ++i) o[i] = static_cast<float> (b[static_cast<size_t> (i)]);
                }
                transport.seconds += len / sampleRate;
                continue;
            }
            if (audition)
            {
                for (int c = 2; c < numCh; ++c) std::fill (chPtr[static_cast<size_t> (c)], chPtr[static_cast<size_t> (c)] + len, 0.0);
                auditionScene (chPtr[0], numCh > 1 ? chPtr[1] : nullptr, len, settings);
            }
            infinity.process (analog, settings, chPtr.data(), numCh, len, transport);
            for (int c = 0; c < numCh; ++c)
            {
                float* o = buffer.getWritePointer (c, off);
                const auto& b = chBuf[static_cast<size_t> (c)];
                for (int i = 0; i < len; ++i) o[i] = static_cast<float> (b[static_cast<size_t> (i)]);
            }
        }
        transport.seconds += len / sampleRate;
    }

    if (! routingOn)
        for (int c = numCh; c < buffer.getNumChannels(); ++c)
            buffer.clear (c, 0, n);

    if (! sceneAudition.load() || (! routingOn && ambiBusOrder == 0 && ! monitor::InfinityChain::listeningAllowed (settings))) auditionWasOn = false;
    const int lat = ambiBusOrder > 0 ? ambisonicLatency (settings) : infinity.totalLatency (analog, settings);
    if (lat != reportedLatency.load())
    {
        reportedLatency = lat;
        triggerAsyncUpdate();
    }
}

void MateoProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)  { processAny (b); }
void MateoProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) { processAny (b); }

void MateoProcessor::handleAsyncUpdate()
{
    setLatencySamples (reportedLatency.load());
    if (routingDirty.exchange (false))
    {
        refreshSpeakerRouting();
        applyProgramCapture();                  // etap M8: the sound of Windows, when it is the source
    }
    // a new sample rate or bus: the virtual room is built again for it (etap M7)
    if (phonesDirty.exchange (false) && (builtRoom != nullptr || monitorState.virtualRoom.load())) rebuildVirtualRoom();
    // etap M9: decoders for a new sample rate, bus or file order; a file read in the background
    installPendingScene();
    // etap M11: an ADM programme read in the background, plans for the speakers, another sample rate
    installPendingAdm();
    if (admRateDirty.exchange (false) && admPath.existsAsFile()) loadAdmFile (admPath);
    if (spatialDirty.exchange (false)) rebuildSpatial();
    scenePlayer.collectRetired();
    analog.collectRetiredNetlist();
    installPendingReference();
    housekeeping();
    if (refFile.existsAsFile() && refLoadedFs > 0.0 && std::abs (refLoadedFs - sampleRate) > 0.5 && ! refBusy.load())
        loadReference (refFile);
    if (placePending.exchange (false))
    {
        // put the translated device into the matrix unless a slot already uses it
        bool used = false;
        int freeSlot = -1;
        for (int k = 0; k < 8; ++k)
        {
            const auto t = params::matrixSlotTypes()[static_cast<size_t> (juce::jlimit (0, 19, static_cast<int> (cache.v (params::mxTypeId (k)))))];
            used = used || t == engine::StageType::CustomNetlist;
            if (freeSlot < 0 && t == engine::StageType::None) freeSlot = k;
        }
        if (! used)
        {
            const int k = freeSlot >= 0 ? freeSlot : 7;
            setParam (params::mxTypeId (k), static_cast<float> (params::matrixIndexOf (engine::StageType::CustomNetlist)));
            setParam (params::mxOnId (k), 1.0f);
        }
        setParam (params::kMode, 2.0f);
    }
}

juce::AudioProcessorEditor* MateoProcessor::createEditor()
{
    return new MateoEditor (*this);
}

//==============================================================================
int MateoProcessor::getNumPrograms() { return static_cast<int> (presets::factory().size()); }

void MateoProcessor::setCurrentProgram (int index)
{
    if (juce::isPositiveAndBelow (index, getNumPrograms()))
    {
        currentProgram = index;
        loadFactoryPreset (index);
    }
}

const juce::String MateoProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, getNumPrograms()))
        return pl (presets::factory()[static_cast<size_t> (index)].name);
    return {};
}

void MateoProcessor::loadFactoryPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    const auto& pr = presets::factory()[static_cast<size_t> (index)];
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() != params::kBypass && rp->getParameterID() != params::kOversampling && rp->getParameterID() != params::kPowerBus
                && rp->getParameterID() != params::kCalibration)
                rp->setValueNotifyingHost (rp->getDefaultValue());
    for (const auto& kv : pr.values)
        if (auto* rp = apvts.getParameter (kv.first))
            rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
    currentProgram = index;
}

bool MateoProcessor::savePresetToFile (const juce::File& f)
{
    auto state = apvts.copyState();
    juce::ValueTree root ("MateoPreset");
    root.setProperty ("name", f.getFileNameWithoutExtension(), nullptr);
    root.setProperty ("version", "1.0", nullptr);
    root.appendChild (state, nullptr);
    if (auto xml = root.createXml())
        return xml->writeTo (f);
    return false;
}

bool MateoProcessor::loadPresetFromFile (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr) return false;
    auto root = juce::ValueTree::fromXml (*xml);
    auto state = root.getChildWithName (apvts.state.getType());
    if (! state.isValid()) return false;
    apvts.replaceState (state);
    return true;
}

//==============================================================================
juce::ValueTree MateoProcessor::parameterSnapshot()
{
    return apvts.copyState();
}

void MateoProcessor::applySnapshot (const juce::ValueTree& t)
{
    if (t.isValid())
        apvts.replaceState (t.createCopy());
}

void MateoProcessor::selectSnapshot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    blind = false;
    if (slot == activeSlot && snapshots[slot].isValid()) return;
    snapshots[activeSlot] = parameterSnapshot();
    activeSlot = slot;
    if (snapshots[slot].isValid())
        applySnapshot (snapshots[slot]);
    else
        snapshots[slot] = parameterSnapshot();
}

void MateoProcessor::copySnapshot (int from, int to)
{
    snapshots[activeSlot] = parameterSnapshot();
    snapshots[juce::jlimit (0, 1, to)] = snapshots[juce::jlimit (0, 1, from)].createCopy();
    if (to == activeSlot) applySnapshot (snapshots[to]);
}

void MateoProcessor::startBlindTest()
{
    snapshots[activeSlot] = parameterSnapshot();
    for (auto& s : snapshots)
        if (! s.isValid()) s = parameterSnapshot();
    blindSlot = juce::Random::getSystemRandom().nextInt (2);
    activeSlot = blindSlot;
    applySnapshot (snapshots[blindSlot]);
    blind = true;
}

juce::String MateoProcessor::revealBlind() const
{
    if (blindSlot < 0) return "X = ?";
    return blindSlot == 0 ? "X = A" : "X = B";
}

//==============================================================================
void MateoProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree root ("MateoEngineeringStudioPro");
    root.setProperty ("version", "1.0", nullptr);
    root.setProperty ("abSlot", activeSlot, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (uiState.createCopy(), nullptr);
    {
        juce::ValueTree m ("Monitor");
        m.setProperty ("mode", monitorState.mode.load(), nullptr);
        m.setProperty ("analogInMonitor", monitorState.analogInMonitor.load(), nullptr);
        m.setProperty ("translation", monitorState.translation.load(), nullptr);
        m.setProperty ("referenceFile", refFile.getFullPathName(), nullptr);
        m.setProperty ("loopOn", refLoopOn, nullptr);
        m.setProperty ("loopA", refLoopA, nullptr);
        m.setProperty ("loopB", refLoopB, nullptr);
        m.setProperty ("levelMatch", infinity.reference().levelMatch.load(), nullptr);
        m.setProperty ("syncToHost", infinity.reference().syncToHost.load(), nullptr);
        m.setProperty ("offsetDb", infinity.reference().manualOffsetDb.load(), nullptr);
        m.setProperty ("roomCorrection", monitorState.roomCorrection.load(), nullptr);
        m.setProperty ("correctionProfile", correctionName, nullptr);
        m.setProperty ("mixingWork", monitorState.mixingWork.load(), nullptr);
        m.setProperty ("phaseMode", phaseMode(), nullptr);
        m.setProperty ("bassManagement", monitorState.bassManagement.load(), nullptr);
        m.setProperty ("crossoverHz", monitorState.crossoverHz.load(), nullptr);
        m.setProperty ("listeningProfile", listeningName, nullptr);
        m.setProperty ("lfePlus10", monitorState.lfePlus10.load(), nullptr);
        m.setProperty ("headphones", monitorState.headphones.load(), nullptr);
        m.setProperty ("virtualRoom", monitorState.virtualRoom.load(), nullptr);
        m.setProperty ("headphoneEq", monitorState.headphoneEq.load(), nullptr);
        m.setProperty ("headphoneProfile", phoneProfileName, nullptr);
        m.setProperty ("phoneRoom", phoneOpts.room, nullptr);
        m.setProperty ("phoneHrir", phoneOpts.hrir, nullptr);
        m.setProperty ("sofaPath", phoneOpts.sofaPath, nullptr);
        m.setProperty ("phoneAngle", phoneOpts.angleDeg, nullptr);
        root.appendChild (m, nullptr);
    }
    {
        // etap M9
        juce::ValueTree sp ("Spatial");
        const auto& o = spatialOpts;
        sp.setProperty ("format", o.format, nullptr);
        sp.setProperty ("layout", o.layout, nullptr);
        sp.setProperty ("method", o.method, nullptr);
        sp.setProperty ("maxRe", o.maxRe, nullptr);
        sp.setProperty ("hrir", o.hrir, nullptr);
        sp.setProperty ("sofaPath", o.sofaPath, nullptr);
        sp.setProperty ("magLs", o.magLs, nullptr);
        sp.setProperty ("yaw", o.yaw, nullptr);
        sp.setProperty ("pitch", o.pitch, nullptr);
        sp.setProperty ("roll", o.roll, nullptr);
        sp.setProperty ("sceneKind", o.sceneKind, nullptr);
        sp.setProperty ("sceneAz", o.sceneAz, nullptr);
        sp.setProperty ("sceneEl", o.sceneEl, nullptr);
        sp.setProperty ("sceneLevel", o.sceneLevelDb, nullptr);
        sp.setProperty ("sceneOrder", o.sceneOrder, nullptr);
        sp.setProperty ("sceneSource", o.sceneSource, nullptr);
        sp.setProperty ("fileFormat", o.fileFormat, nullptr);
        sp.setProperty ("sceneFile", sceneFile.getFullPathName(), nullptr);
        sp.setProperty ("admFile", admPath.getFullPathName(), nullptr);
        sp.setProperty ("admDirect", o.admDirect, nullptr);
        sp.setProperty ("admLoop", o.admLoop, nullptr);
        root.appendChild (sp, nullptr);
    }
    for (int i = 0; i < 2; ++i)
    {
        if (! snapshots[i].isValid()) continue;
        juce::ValueTree s ("Snapshot");
        s.setProperty ("slot", i, nullptr);
        s.appendChild (snapshots[i].createCopy(), nullptr);
        root.appendChild (s, nullptr);
    }
    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void MateoProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = juce::ValueTree::fromXml (*xml);
    auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    auto ui = root.getChildWithName ("UI");
    if (ui.isValid()) uiState.copyPropertiesAndChildrenFrom (ui, nullptr);
    // Etap 5: parts saved in the Component Designer are available to every netlist
    mateo::circuit::SpiceParser::setUserLibrary (uiState.getProperty ("userLibrary", juce::String()).toString().toStdString());
    if (audioNetlist().isNotEmpty())
        translateNetlist (audioNetlist(), false);
    activeSlot = juce::jlimit (0, 1, static_cast<int> (root.getProperty ("abSlot", 0)));
    // MASZYNA POMIAROWA (sessions of version 2.0 have no such node: MIX, nothing for listening)
    const auto m = root.getChildWithName ("Monitor");
    monitorState.mode = juce::jlimit (0, 1, static_cast<int> (m.getProperty ("mode", 0)));
    monitorState.analogInMonitor = static_cast<bool> (m.getProperty ("analogInMonitor", false));
    monitorState.translation = juce::jlimit (0, 7, static_cast<int> (m.getProperty ("translation", 0)));
    monitorState.listenReference = false;
    infinity.reference().levelMatch = static_cast<bool> (m.getProperty ("levelMatch", true));
    infinity.reference().syncToHost = static_cast<bool> (m.getProperty ("syncToHost", false));
    infinity.reference().manualOffsetDb = static_cast<double> (m.getProperty ("offsetDb", 0.0));
    refLoopOn = static_cast<bool> (m.getProperty ("loopOn", false));
    refLoopA = static_cast<double> (m.getProperty ("loopA", 0.0));
    refLoopB = static_cast<double> (m.getProperty ("loopB", 0.0));
    // etap M5: the correction profile is read again from its file (it may have been measured anew)
    monitorState.roomCorrection = static_cast<bool> (m.getProperty ("roomCorrection", false));
    monitorState.correctionCompare = false;
    // etap M6 (older sessions: NAGRANIE, no bass management)
    monitorState.mixingWork = static_cast<bool> (m.getProperty ("mixingWork", false));
    setPhaseMode (static_cast<int> (m.getProperty ("phaseMode", 1)));
    monitorState.bassManagement = static_cast<bool> (m.getProperty ("bassManagement", false));
    monitorState.crossoverHz = juce::jlimit (40, 200, static_cast<int> (m.getProperty ("crossoverHz", 80)));
    listeningName = m.getProperty ("listeningProfile", {}).toString();
    monitorState.lfePlus10 = static_cast<bool> (m.getProperty ("lfePlus10", false));
    // etap M7 (older sessions: speakers)
    monitorState.headphones = static_cast<bool> (m.getProperty ("headphones", false));
    monitorState.virtualRoom = static_cast<bool> (m.getProperty ("virtualRoom", false));
    monitorState.headphoneEq = static_cast<bool> (m.getProperty ("headphoneEq", false));
    phoneOpts.room = juce::jlimit (0, 2, static_cast<int> (m.getProperty ("phoneRoom", 0)));
    phoneOpts.hrir = juce::jlimit (0, 1, static_cast<int> (m.getProperty ("phoneHrir", 0)));
    phoneOpts.sofaPath = m.getProperty ("sofaPath", juce::String()).toString();
    phoneOpts.angleDeg = juce::jlimit (15.0, 45.0, static_cast<double> (m.getProperty ("phoneAngle", 30.0)));
    {
        const auto name = m.getProperty ("headphoneProfile", juce::String()).toString();
        juce::String err;
        if (name.isEmpty() || ! useHeadphoneProfile (name, err)) clearHeadphoneProfile();
        if (name.isNotEmpty() && activePhones == nullptr) phoneProfileName = name;    // shown as missing
    }
    if (monitorState.virtualRoom.load()) rebuildVirtualRoom();
    {
        const auto name = m.getProperty ("correctionProfile", juce::String()).toString();
        if (name.isEmpty()) clearCorrectionProfile();
        else if (name != correctionName || activeCorrection == nullptr)
        {
            juce::String err;
            if (! useCorrectionProfile (name, err)) { clearCorrectionProfile(); correctionName = name; correctionError = err; }
        }
    }
    if (auto sp = root.getChildWithName ("Spatial"); sp.isValid())
    {
        SpatialOptions o;
        o.format = juce::jlimit (0, 2, static_cast<int> (sp.getProperty ("format", 0)));
        o.layout = sp.getProperty ("layout", "7.1.4").toString();
        o.method = juce::jlimit (0, 1, static_cast<int> (sp.getProperty ("method", 0)));
        o.maxRe = static_cast<bool> (sp.getProperty ("maxRe", true));
        o.hrir = juce::jlimit (0, 1, static_cast<int> (sp.getProperty ("hrir", 0)));
        o.sofaPath = sp.getProperty ("sofaPath", juce::String()).toString();
        o.magLs = static_cast<bool> (sp.getProperty ("magLs", true));
        o.yaw = static_cast<double> (sp.getProperty ("yaw", 0.0));
        o.pitch = static_cast<double> (sp.getProperty ("pitch", 0.0));
        o.roll = static_cast<double> (sp.getProperty ("roll", 0.0));
        o.sceneKind = juce::jlimit (0, 3, static_cast<int> (sp.getProperty ("sceneKind", 0)));
        o.sceneAz = static_cast<double> (sp.getProperty ("sceneAz", 30.0));
        o.sceneEl = static_cast<double> (sp.getProperty ("sceneEl", 0.0));
        o.sceneLevelDb = static_cast<double> (sp.getProperty ("sceneLevel", -20.0));
        o.sceneOrder = juce::jlimit (1, 3, static_cast<int> (sp.getProperty ("sceneOrder", 3)));
        o.sceneSource = juce::jlimit (0, 2, static_cast<int> (sp.getProperty ("sceneSource", 0)));
        o.fileFormat = juce::jlimit (0, 2, static_cast<int> (sp.getProperty ("fileFormat", 0)));
        o.admDirect = static_cast<bool> (sp.getProperty ("admDirect", true));
        o.admLoop = static_cast<bool> (sp.getProperty ("admLoop", true));
        setSpatialOptions (o);
        const juce::File sf (sp.getProperty ("sceneFile", juce::String()).toString());
        if (sf.existsAsFile() && sf != sceneFile) loadSceneFile (sf);
        const juce::File af (sp.getProperty ("admFile", juce::String()).toString());
        if (af.existsAsFile() && af != admPath) loadAdmFile (af);
    }
    const juce::File rf (m.getProperty ("referenceFile", juce::String()).toString());
    if (rf.existsAsFile() && rf != refFile) loadReference (rf);
    for (int i = 0; i < root.getNumChildren(); ++i)
    {
        auto c = root.getChild (i);
        if (c.hasType ("Snapshot") && c.getNumChildren() > 0)
            snapshots[juce::jlimit (0, 1, static_cast<int> (c.getProperty ("slot", 0)))] = c.getChild (0).createCopy();
    }
}

//==============================================================================
// etap M9: SPATIAL LAB
int MateoProcessor::spatialOrder() const noexcept
{
    if (ambiBusOrder > 0) return ambiBusOrder;
    if (spatialOpts.sceneSource == 1)
        if (const auto* f = scenePlayer.uiFile()) return juce::jlimit (1, mateo::ambi::kMaxOrder, f->order);
    if (spatialOpts.sceneSource == 2) return mateo::ambi::kMaxOrder;          // an ADM programme: 3rd order
    return juce::jlimit (1, mateo::ambi::kMaxOrder, spatialOpts.sceneOrder);
}

void MateoProcessor::setSpatialOptions (const SpatialOptions& in)
{
    auto o = in;
    o.format = juce::jlimit (0, 2, o.format);
    if (o.layout != "zmierzony" && mateo::ambi::findLayout (o.layout.toStdString()) == nullptr) o.layout = "7.1.4";
    o.method = juce::jlimit (0, 1, o.method);
    o.hrir = juce::jlimit (0, 1, o.hrir);
    o.yaw = juce::jlimit (-180.0, 180.0, o.yaw);
    o.pitch = juce::jlimit (-90.0, 90.0, o.pitch);
    o.roll = juce::jlimit (-180.0, 180.0, o.roll);
    o.sceneKind = juce::jlimit (0, 3, o.sceneKind);
    o.sceneAz = juce::jlimit (-180.0, 180.0, o.sceneAz);
    o.sceneEl = juce::jlimit (-90.0, 90.0, o.sceneEl);
    o.sceneLevelDb = juce::jlimit (-60.0, -6.0, o.sceneLevelDb);
    o.sceneOrder = juce::jlimit (1, mateo::ambi::kMaxOrder, o.sceneOrder);
    o.sceneSource = juce::jlimit (0, 2, o.sceneSource);
    o.fileFormat = juce::jlimit (0, 2, o.fileFormat);
    const auto& p = spatialOpts;
    const bool admChanged = o.admDirect != p.admDirect || o.admLoop != p.admLoop;
    const int orderBefore = spatialOrder();
    const bool redesign = planDecoder == nullptr || o.layout != p.layout || o.method != p.method || o.maxRe != p.maxRe || o.hrir != p.hrir
                          || o.sofaPath != p.sofaPath || o.magLs != p.magLs;
    spatialOpts = o;
    // the audio thread takes these at the next block
    ambiFormat = o.format;
    rotYaw = o.yaw;
    rotPitch = o.pitch;
    rotRoll = o.roll;
    sceneSourceNow = o.sceneSource;
    sceneOrderNow = spatialOrder();
    scene.setKind (static_cast<mateo::ambi::SceneKind> (o.sceneKind));
    scene.setDirection (o.sceneAz, o.sceneEl);
    scene.setLevelDb (o.sceneLevelDb);
    if (redesign || spatialOrder() != orderBefore) rebuildSpatial();
    if (admChanged)
    {
        if (admFileOwned != nullptr && admFileOwned->stream != nullptr) admFileOwned->stream->setLoop (o.admLoop);
        admPlanKey.clear();
        rebuildAdmPlans();
    }
}

void MateoProcessor::rebuildSpatial()
{
    ++spatialRev;
    const int order = spatialOrder();
    sceneOrderNow = order;
    const auto* layout = spatialLayout();
    mateo::ambi::DecoderOptions o;
    o.order = order;
    o.maxRe = spatialOpts.maxRe;
    o.method = spatialOpts.method == 1 ? mateo::ambi::Method::ModeMatching : mateo::ambi::Method::AllRAD;
    // the chosen layout: its quality maps, and the stage of an Ambisonics bus
    planDecoder = std::make_unique<mateo::ambi::SpeakerDecoder> (mateo::ambi::designDecoder (*layout, o));
    planQuality = std::make_unique<mateo::ambi::DecoderQuality> (mateo::ambi::analyse (*planDecoder, *layout));
    if (ambiBusOrder > 0) stageDecoder = std::make_unique<mateo::ambi::SpeakerDecoder> (*planDecoder);
    else if (immersiveOn)
    {
        // etap M10: Standalone through the whole system: the measured places of the active profile, or
        // the nominal layout of IMMERSIVE LAB; every system channel takes the decoder output of its name
        const auto* play = immersivePlayLayout();
        stageDecoder = std::make_unique<mateo::ambi::SpeakerDecoder> (mateo::ambi::designDecoder (*play, o));
        for (int k = 0; k < kSys; ++k)
        {
            int j = -1;
            if (k < preparedChannels)
                for (size_t q = 0; q < play->speakers.size(); ++q)
                    if (mateo::monitor::sameSpeaker (play->speakers[q].name, sysNames[static_cast<size_t> (k)])) { j = static_cast<int> (q); break; }
            sysFromLayout[static_cast<size_t> (k)] = j;
        }
    }
    else stageDecoder = std::make_unique<mateo::ambi::SpeakerDecoder> (mateo::ambi::designDecoder (*mateo::ambi::findLayout ("2.0"), o));
    ambiStage.setDecoder (stageDecoder.get());
    // etap M10: a DAW Ambisonics bus decoding to "Twój system" corrects every output by name
    systemRoomOn = ambiBusOrder > 0 && systemRoomPrepared && systemLayout != nullptr && layout == systemLayout.get();
    rebuildAdmPlans();                     // etap M11: the speakers of the system may have changed
    // headphones: the HRTF of the head model or of a SOFA file
    std::unique_ptr<mateo::spatial::HrirSource> hrir;
    juce::String note;
    spatialHrirFallback = false;
#if MATEO_WITH_SOFA
    if (spatialOpts.hrir == 1)
    {
        std::string err;
        auto sofa = mateo::spatial::SofaHrir::open (spatialOpts.sofaPath.toStdString(), sampleRate, err);
        if (sofa != nullptr) hrir = std::move (sofa);
        else { note = juce::String::fromUTF8 (err.c_str()) + pl (" Użyty model głowy."); spatialHrirFallback = true; }
    }
#else
    if (spatialOpts.hrir == 1) { note = pl ("Program zbudowany bez obsługi plików SOFA. Użyty model głowy."); spatialHrirFallback = true; }
#endif
    if (hrir == nullptr) hrir = std::make_unique<mateo::spatial::SphericalHeadModel> (sampleRate);
    mateo::ambi::BinauralOptions bo;
    bo.order = order;
    bo.magLs = spatialOpts.magLs;
    stageBinaural = std::make_unique<mateo::ambi::BinauralDecoder> (mateo::ambi::designBinaural (*hrir, sampleRate, bo));
    ambiStage.setBinaural (stageBinaural.get());
    ambiStage.setProfile (activePhones.get());
    const auto* d = planDecoder.get();
    spatialStatusText = juce::String (d->method == mateo::ambi::Method::ModeMatching ? "Mode matching" : (d->method == mateo::ambi::Method::Cardioids ? pl ("dwa kardioidy") : "AllRAD"))
                        + " " + juce::String (d->effectiveOrder) + pl (". rzędu, ") + juce::String::fromUTF8 (layout->name.c_str())
                        + (d->maxRe ? ", max-rE" : "") + "  |  HRTF: " + juce::String::fromUTF8 (stageBinaural->hrirName.c_str())
                        + (stageBinaural->magLs ? ", MagLS" : pl (", dopasowanie zespolone + max-rE"))
                        + (note.isNotEmpty() ? "  |  " + note : juce::String())
                        + (spatialOpts.layout == "zmierzony" && systemLayout == nullptr
                               ? pl ("  |  brak profilu z położeniami głośników (IMMERSIVE LAB): użyty 7.1.4") : juce::String());
}

int MateoProcessor::ambisonicLatency (const monitor::ChainSettings& s) const noexcept
{
    return (monitor::InfinityChain::listeningContext (s) && s.headphones && ambiStage.hasBinaural() ? monitor::AmbisonicStage::partition (sampleRate) : 0)
           + systemLatency (s);
}

int MateoProcessor::spatialTargetNow() const noexcept
{
    if (admDirectNow.load() && sceneAudition.load() && sceneSourceNow.load() == 2) return 0;   // etap M11: straight to the speakers
    const int t = ambiStage.appliedTarget();
    if (t < 0) return -1;
    if (ambiBusOrder == 0 && t == 0 && ! immersiveOn) return 2;     // Standalone L / P: two cardioids
    return t;
}

double MateoProcessor::spatialOutputPeak (int ch) const noexcept
{
    if (admDirectNow.load()) return ch >= 0 && ch < mateo::obj::kMaxOutputs ? admPeaks[static_cast<size_t> (ch)].load() : 0.0;
    return ambiStage.outputPeak (ch);
}

void MateoProcessor::resetSpatialPeaks() noexcept
{
    ambiStage.resetPeaks();
    for (auto& p : admPeaks) p = 0.0;
}

void MateoProcessor::renderScene (double* const* ch, int numCh, int n, bool speakersDirect) noexcept
{
    if (sceneSourceNow.load() == 2) { renderAdm (ch, numCh, n, speakersDirect); return; }     // etap M11
    if (sceneSourceNow.load() == 1 && scenePlayer.ready()) { scenePlayer.render (ch, numCh, n); return; }
    if (sceneSourceNow.load() == 1)
    {
        // no file yet: silence (and the player may take a file that has just been read)
        scenePlayer.render (ch, numCh, n);
        return;
    }
    const int K = juce::jmin (numCh, mateo::ambi::channelsFor (juce::jlimit (1, mateo::ambi::kMaxOrder, sceneOrderNow.load())));
    scene.render (ch, K, n);
    for (int c = K; c < numCh; ++c) std::fill (ch[c], ch[c] + n, 0.0);
}

void MateoProcessor::processAmbisonicBlock (double* const* ch, int numCh, int n, const monitor::ChainSettings& s) noexcept
{
    const bool listen = monitor::InfinityChain::listeningAllowed (s);
    const bool audition = listen && sceneAudition.load();
    if (audition && ! auditionWasOn) { scene.reset(); auditionWasOn = true; }
    if (audition) renderScene (ch, numCh, n);
    monitor::AmbiSettings as;
    as.active = listen;
    as.target = s.headphones ? monitor::AmbiTarget::Headphones : monitor::AmbiTarget::Speakers;
    as.format = audition ? mateo::ambi::Norm::SN3D : static_cast<mateo::ambi::Norm> (ambiFormat.load());
    // the analyzer sees AmbiX: a scene in another format is shown after the conversion of the stage;
    // in MIX only the AmbiX scene is analysed as it is (the other formats are converted by SPATIAL LAB)
    sceneRingBuf.push (ch, numCh, n);
    as.rotation = { rotYaw.load(), rotPitch.load(), rotRoll.load() };
    as.eq = s.headphoneEq;
    as.latency = ambisonicLatency (s) - systemLatency (s);
    ambiStage.process (ch, numCh, n, as);
    // etap M10: the outputs of "Twój system": delay, level and EQ of every speaker (+ bass management)
    if (systemRoomPrepared && (systemRoomOn.load() || systemRoom.running()))
    {
        monitor::StageSettings st;
        const bool speakers = systemRoomOn.load() && listen && ! s.headphones;
        st.correction = speakers && s.roomCorrection;
        st.compare = s.correctionCompare;
        st.fir = s.mixingWork;
        st.latency = systemLatency (s);
        st.bass = speakers && s.bassManagement;
        st.crossoverHz = s.crossoverHz;
        st.lfePlus10 = s.lfePlus10;
        systemRoom.process (ch, numCh, n, st);
    }
}

void MateoProcessor::auditionSystem (int n, int numCh) noexcept
{
    if (! auditionWasOn) { scene.reset(); ambiStage.requestReset(); auditionWasOn = true; }
    n = juce::jmin (n, static_cast<int> (ambiBuf.empty() ? 0 : ambiBuf[0].size()));
    renderScene (ambiPtr.data(), mateo::ambi::kMaxChannels, n, true);
    sceneRingBuf.push (ambiPtr.data(), mateo::ambi::channelsFor (juce::jlimit (1, mateo::ambi::kMaxOrder, sceneOrderNow.load())), n);
    if (sceneSourceNow.load() == 2 && admDirectBlock)
    {
        // etap M11: the ADM programme rendered straight to the speakers of the system (no decoder)
        for (size_t j = 0; j < admSpkOut.size(); ++j)
        {
            double pk = 0.0;
            for (int i = 0; i < n; ++i) pk = std::max (pk, static_cast<double> (std::abs (admSpkOut[j][static_cast<size_t> (i)])));
            if (pk > admPeaks[j].load (std::memory_order_relaxed)) admPeaks[j].store (pk, std::memory_order_relaxed);
        }
        for (int k = 0; k < numCh; ++k)
        {
            const int j = sysFromLayout[static_cast<size_t> (k)].load();
            auto& o = chBuf[static_cast<size_t> (k)];
            if (j >= 0 && j < static_cast<int> (admSpkOut.size()))
                for (int i = 0; i < n; ++i) o[static_cast<size_t> (i)] = admSpkOut[static_cast<size_t> (j)][static_cast<size_t> (i)];
            else std::fill (o.begin(), o.begin() + n, 0.0);
        }
        return;
    }
    monitor::AmbiSettings as;
    as.active = true;
    as.target = monitor::AmbiTarget::Speakers;
    as.format = mateo::ambi::Norm::SN3D;
    as.rotation = { rotYaw.load(), rotPitch.load(), rotRoll.load() };
    as.eq = false;
    ambiStage.process (ambiPtr.data(), mateo::ambi::kMaxChannels, n, as);
    for (int k = 0; k < numCh; ++k)
    {
        const int j = sysFromLayout[static_cast<size_t> (k)].load();
        auto& o = chBuf[static_cast<size_t> (k)];
        if (j >= 0 && j < mateo::ambi::kMaxChannels) std::copy (ambiBuf[static_cast<size_t> (j)].begin(), ambiBuf[static_cast<size_t> (j)].begin() + n, o.begin());
        else std::fill (o.begin(), o.begin() + n, 0.0);
    }
}

void MateoProcessor::auditionScene (double* l, double* r, int n, const monitor::ChainSettings& s) noexcept
{
    if (! auditionWasOn) { scene.reset(); ambiStage.requestReset(); auditionWasOn = true; }
    n = juce::jmin (n, static_cast<int> (ambiBuf.empty() ? 0 : ambiBuf[0].size()));
    renderScene (ambiPtr.data(), mateo::ambi::kMaxChannels, n);
    sceneRingBuf.push (ambiPtr.data(), mateo::ambi::channelsFor (juce::jlimit (1, mateo::ambi::kMaxOrder, sceneOrderNow.load())), n);
    monitor::AmbiSettings as;
    as.active = true;
    // headphones with the virtual control room: the scene plays from the two speakers of that room;
    // headphones without it: binaurally; speakers: stereo (two cardioids)
    as.target = s.headphones && ! s.virtualRoom ? monitor::AmbiTarget::Headphones : monitor::AmbiTarget::Speakers;
    as.format = mateo::ambi::Norm::SN3D;
    as.rotation = { rotYaw.load(), rotPitch.load(), rotRoll.load() };
    as.eq = false;                  // the headphone correction of the chain follows
    ambiStage.process (ambiPtr.data(), mateo::ambi::kMaxChannels, n, as);
    if (r == nullptr)
    {
        for (int i = 0; i < n; ++i) l[i] = 0.5 * (ambiBuf[0][static_cast<size_t> (i)] + ambiBuf[1][static_cast<size_t> (i)]);
        return;
    }
    std::copy (ambiBuf[0].begin(), ambiBuf[0].begin() + n, l);
    std::copy (ambiBuf[1].begin(), ambiBuf[1].begin() + n, r);
}

void MateoProcessor::loadSceneFile (const juce::File& f)
{
    if (sceneWorker != nullptr && sceneWorker->joinable())
    {
        sceneCancel = true;
        sceneWorker->join();
    }
    sceneCancel = false;
    sceneBusy = true;
    sceneFile = f;
    {
        std::lock_guard<std::mutex> lk (sceneLock);
        sceneStatusText = pl ("Wczytywanie: ") + f.getFileName();
    }
    const double fs = sampleRate;
    const int fmt = spatialOpts.fileFormat;
    sceneWorker = std::make_unique<std::thread> ([this, f, fs, fmt]
    {
        juce::String status;
        std::unique_ptr<mateo::ambi::SceneFile> out;
        auto kanaly = [] (int n)
        {
            const int t = n % 100, u = n % 10;
            return juce::String (n) + (n == 1 ? pl (" kanał") : (u >= 2 && u <= 4 && (t < 12 || t > 14) ? pl (" kanały") : pl (" kanałów")));
        };
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        if (reader == nullptr) status = pl ("Nie można odczytać pliku: ") + f.getFileName();
        else
        {
            const int ch = static_cast<int> (reader->numChannels);
            const int order = mateo::ambi::orderForChannels (ch);
            const double secs = static_cast<double> (reader->lengthInSamples) / juce::jmax (1.0, reader->sampleRate);
            if (order < 1 || order > mateo::ambi::kMaxOrder)
                status = pl ("Plik ma ") + kanaly (ch) + pl (" - Ambisonics 1., 2. lub 3. rzędu ma 4, 9 albo 16 kanałów.");
            else if (secs > 600.0) status = pl ("Plik dłuższy niż 10 minut.");
            else if (reader->lengthInSamples < 1) status = pl ("Plik jest pusty.");
            else
            {
                const auto len = static_cast<int> (reader->lengthInSamples);
                juce::AudioBuffer<float> buf (ch, len);
                reader->read (&buf, 0, len, 0, true, true);
                // to AmbiX (ACN / SN3D)
                std::vector<std::vector<double>> d (static_cast<size_t> (ch), std::vector<double> (static_cast<size_t> (len)));
                for (int c = 0; c < ch; ++c)
                    for (int i = 0; i < len; ++i) d[static_cast<size_t> (c)][static_cast<size_t> (i)] = buf.getSample (c, i);
                if (fmt != 0)
                {
                    std::vector<double*> ptr;
                    for (auto& v : d) ptr.push_back (v.data());
                    mateo::ambi::toSn3dAcn (ptr.data(), order, fmt == 2 ? mateo::ambi::Norm::FuMa : mateo::ambi::Norm::N3D, len);
                }
                out = std::make_unique<mateo::ambi::SceneFile>();
                out->fs = fs;
                out->order = order;
                out->name = f.getFileName().toStdString();
                const bool resample = std::abs (reader->sampleRate - fs) > 0.5;
                std::unique_ptr<dsp::SincResampler> rs;
                if (resample) rs = std::make_unique<dsp::SincResampler> (reader->sampleRate, fs);
                for (int c = 0; c < ch && ! sceneCancel.load(); ++c)
                {
                    std::vector<float> fx (static_cast<size_t> (len));
                    for (int i = 0; i < len; ++i) fx[static_cast<size_t> (i)] = static_cast<float> (d[static_cast<size_t> (c)][static_cast<size_t> (i)]);
                    if (rs != nullptr) fx = rs->process (fx.data(), len, [this] (float) { return ! sceneCancel.load(); });
                    out->ch.push_back (std::move (fx));
                }
                if (sceneCancel.load()) out.reset();
                else
                    status = f.getFileName() + "  |  " + juce::String (order) + pl (". rząd, ") + kanaly (ch) + ", "
                             + juce::String (secs, 1).replaceCharacter ('.', ',') + " s"
                             + (fmt == 2 ? ", FuMa" : (fmt == 1 ? ", N3D" : ", AmbiX"))
                             + (resample ? pl (", przepróbkowany z ") + juce::String (juce::roundToInt (reader->sampleRate)) + " Hz" : juce::String());
            }
        }
        {
            std::lock_guard<std::mutex> lk (sceneLock);
            sceneReady = std::move (out);
            sceneStatusText = status;
        }
        sceneBusy = false;
        triggerAsyncUpdate();
    });
}

void MateoProcessor::installPendingScene()
{
    std::unique_ptr<mateo::ambi::SceneFile> f;
    {
        std::lock_guard<std::mutex> lk (sceneLock);
        f = std::move (sceneReady);
    }
    if (f == nullptr) return;
    const int before = spatialOrder();
    scenePlayer.install (std::move (f));
    sceneOrderNow = spatialOrder();
    if (spatialOrder() != before) rebuildSpatial();
}

void MateoProcessor::waitForSceneFile()
{
    if (sceneWorker != nullptr && sceneWorker->joinable()) sceneWorker->join();
    installPendingScene();
}

void MateoProcessor::clearSceneFile()
{
    if (sceneWorker != nullptr && sceneWorker->joinable()) { sceneCancel = true; sceneWorker->join(); }
    {
        std::lock_guard<std::mutex> lk (sceneLock);
        sceneReady.reset();
        sceneStatusText.clear();
    }
    const int before = spatialOrder();
    scenePlayer.clear();
    sceneFile = juce::File();
    sceneOrderNow = spatialOrder();
    if (spatialOrder() != before) rebuildSpatial();
}

juce::String MateoProcessor::sceneFileStatus() const
{
    std::lock_guard<std::mutex> lk (sceneLock);
    return sceneStatusText;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MateoProcessor();
}
