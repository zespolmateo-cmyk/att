// M∞ Mateo Infinity Pro - ACOUSTIC LAB session (JSON)
#include <algorithm>   // GCC 15: no longer included indirectly
#include "AcousticSession.h"
#include "CorrectionProfiles.h"

#include <cmath>
#include <cstring>

namespace mateo
{

namespace
{
    juce::File& testFile() { static juce::File f; return f; }

    juce::var doubles (const std::vector<double>& v)
    {
        juce::Array<juce::var> a;
        for (double x : v) a.add (juce::roundToInt (x * 1000.0) / 1000.0);
        return a;
    }
    std::vector<double> doublesOf (const juce::var& v)
    {
        std::vector<double> out;
        if (auto* a = v.getArray())
            for (const auto& x : *a) out.push_back (static_cast<double> (x));
        return out;
    }
    juce::String floatsToBase64 (const std::vector<float>& v)
    {
        juce::MemoryBlock mb (v.data(), v.size() * sizeof (float));
        return mb.toBase64Encoding();
    }
    std::vector<float> floatsFromBase64 (const juce::String& s)
    {
        juce::MemoryBlock mb;
        if (! mb.fromBase64Encoding (s)) return {};
        std::vector<float> v (mb.getSize() / sizeof (float));
        std::memcpy (v.data(), mb.getData(), v.size() * sizeof (float));
        return v;
    }
}

namespace
{
    juce::var measurementToVar (const StoredMeasurement& m)
    {
        const auto& r = m.result;
        auto* x = new juce::DynamicObject();
        x->setProperty ("speaker", m.speaker);
        x->setProperty ("position", m.position);
        x->setProperty ("when", m.when);
        x->setProperty ("withCorrection", m.withCorrection);
        x->setProperty ("ok", r.ok);
        x->setProperty ("message", juce::String::fromUTF8 (r.message.c_str()));
        x->setProperty ("fs", r.fs);
        x->setProperty ("f1", r.f1);
        x->setProperty ("f2", r.f2);
        x->setProperty ("level", r.levelDbfs);
        x->setProperty ("hz", doubles (r.hz));
        x->setProperty ("db", doubles (r.levelDb));
        x->setProperty ("phase", doubles (r.phaseDeg));
        x->setProperty ("calibrated", r.calibrated);
        x->setProperty ("micCorrected", r.micCorrected);
        x->setProperty ("calMethod", r.calMethod);
        x->setProperty ("uncertainty", r.uncertaintyDb);
        x->setProperty ("ir", floatsToBase64 (r.ir));
        x->setProperty ("irStartMs", r.irStartMs);
        x->setProperty ("arrivalMs", r.arrivalMs);
        x->setProperty ("latency", r.systemLatencySamples);
        x->setProperty ("timingLoop", r.timingFromLoopback);
        x->setProperty ("flightMs", r.timeOfFlightMs);
        x->setProperty ("distance", r.distanceM);
        x->setProperty ("snr", r.snrDb);
        x->setProperty ("noise", r.noiseDbfs);
        x->setProperty ("peak", r.micPeakDbfs);
        x->setProperty ("clipped", r.clipped);
        x->setProperty ("at1k", r.levelAt1k);
        return juce::var (x);
    }

    bool measurementFromVar (const juce::var& x, StoredMeasurement& m)
    {
        m.speaker = x["speaker"].toString();
        m.position = static_cast<int> (x["position"]);
        m.when = x["when"].toString();
        m.withCorrection = static_cast<bool> (x.getProperty ("withCorrection", false));
        auto& r = m.result;
        r.ok = x["ok"];
        r.message = x["message"].toString().toStdString();
        r.fs = x["fs"]; r.f1 = x["f1"]; r.f2 = x["f2"]; r.levelDbfs = x["level"];
        r.hz = doublesOf (x["hz"]); r.levelDb = doublesOf (x["db"]); r.phaseDeg = doublesOf (x["phase"]);
        r.calibrated = x["calibrated"]; r.micCorrected = x["micCorrected"];
        r.calMethod = x["calMethod"]; r.uncertaintyDb = x["uncertainty"];
        r.ir = floatsFromBase64 (x["ir"].toString());
        r.irStartMs = x["irStartMs"]; r.arrivalMs = x["arrivalMs"];
        r.systemLatencySamples = x["latency"]; r.timingFromLoopback = x["timingLoop"];
        r.timeOfFlightMs = x["flightMs"]; r.distanceM = x["distance"];
        r.snrDb = x["snr"]; r.noiseDbfs = x["noise"]; r.micPeakDbfs = x["peak"]; r.clipped = x["clipped"];
        r.levelAt1k = x["at1k"];
        return r.hz.size() == r.levelDb.size() && ! r.hz.empty();
    }
}

void AcousticSession::useFileForTesting (const juce::File& f) { testFile() = f; }

AcousticSession::AcousticSession()
{
    speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, false, true } };
    immersive.setLayout ("2.0", false);
}

juce::File AcousticSession::file() const
{
    if (testFile() != juce::File()) return testFile();
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Mateo").getChildFile ("Pomiary").getChildFile ("ostatnia sesja.json");
}

juce::var AcousticSession::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "Mateo Infinity Pro ACOUSTIC LAB 1");
    juce::Array<juce::var> spk;
    for (const auto& s : speakers)
    {
        auto* x = new juce::DynamicObject();
        x->setProperty ("name", s.name);
        x->setProperty ("out", s.outChannel);
        x->setProperty ("enabled", s.enabled);
        x->setProperty ("sub", s.isSub);
        spk.add (juce::var (x));
    }
    o->setProperty ("speakers", spk);
    o->setProperty ("phonesOut", phonesOut);
    o->setProperty ("micChannel", micChannel);
    o->setProperty ("micFile", micFile);
    o->setProperty ("splMethod", static_cast<int> (spl.method));
    o->setProperty ("splOffset", spl.offsetDb);
    o->setProperty ("splUncertainty", spl.uncertaintyDb);
    o->setProperty ("splWhen", juce::String (spl.when));
    o->setProperty ("splNote", juce::String::fromUTF8 (spl.note.c_str()));
    o->setProperty ("calDevice", calDevice);
    o->setProperty ("calMicChannel", calMicChannel);
    o->setProperty ("maxOutput", maxOutputDbfs);
    o->setProperty ("maxSpl", maxSpl);
    o->setProperty ("targetSpl", targetSpl);
    o->setProperty ("targetUncal", targetUncalDbfs);
    o->setProperty ("position", position);
    juce::Array<juce::var> ms;
    for (const auto& m : measurements) ms.add (measurementToVar (m));
    o->setProperty ("measurements", ms);
    o->setProperty ("roomL", dims.length);
    o->setProperty ("roomW", dims.width);
    o->setProperty ("roomH", dims.height);
    o->setProperty ("noise", doubles (noiseOctaves));
    o->setProperty ("noiseWhen", noiseWhen);
    o->setProperty ("noiseCal", noiseCalibrated);
    o->setProperty ("targetId", targetId);
    o->setProperty ("customTilt", customTilt);
    o->setProperty ("customHfSlope", customHfSlope);
    o->setProperty ("customHfFrom", customHfFrom);
    o->setProperty ("customBassDb", customBassDb);
    o->setProperty ("customBassHz", customBassHz);
    o->setProperty ("rangeMode", rangeMode);
    o->setProperty ("maxBoost", maxBoostDb);
    o->setProperty ("maxBands", maxBands);
    o->setProperty ("alignLevels", alignLevels);
    o->setProperty ("alignTime", alignTime);
    if (hasProfile) o->setProperty ("profile", CorrectionProfiles::toVar (profile));
    {
        // etap M10
        auto* im = new juce::DynamicObject();
        im->setProperty ("layout", immersive.layoutId);
        im->setProperty ("extraSub", immersive.extraSub);
        im->setProperty ("spacing", immersive.spacingM);
        im->setProperty ("slot", immersive.slot);
        im->setProperty ("playThrough", immersive.playThrough);
        juce::Array<juce::var> sp;
        for (const auto& x : immersive.speakers)
        {
            auto* y = new juce::DynamicObject();
            y->setProperty ("name", x.name);
            y->setProperty ("out", x.outChannel);
            y->setProperty ("enabled", x.enabled);
            y->setProperty ("manual", x.manual);
            y->setProperty ("manAz", x.manAz);
            y->setProperty ("manEl", x.manEl);
            y->setProperty ("manDist", x.manDistM);
            sp.add (juce::var (y));
        }
        im->setProperty ("speakers", sp);
        juce::Array<juce::var> ims;
        for (const auto& m : immersive.measurements) ims.add (measurementToVar (m));
        im->setProperty ("measurements", ims);
        o->setProperty ("immersive", juce::var (im));
    }
    return juce::var (o);
}

void AcousticSession::fromVar (const juce::var& v)
{
    if (! v.isObject()) return;
    if (auto* a = v["speakers"].getArray())
    {
        speakers.clear();
        for (const auto& s : *a)
            speakers.push_back ({ s["name"].toString(), static_cast<int> (s["out"]), static_cast<bool> (s["enabled"]), static_cast<bool> (s["sub"]) });
    }
    phonesOut = static_cast<int> (v.getProperty ("phonesOut", -1));
    micChannel = static_cast<int> (v.getProperty ("micChannel", 0));
    micFile = v["micFile"].toString();
    if (micFile.isNotEmpty())
    {
        const auto err = loadMicFile (juce::File (micFile));
        juce::ignoreUnused (err);
    }
    spl.method = static_cast<acoustic::SplCalibration::Method> (juce::jlimit (0, 3, static_cast<int> (v.getProperty ("splMethod", 0))));
    spl.offsetDb = static_cast<double> (v.getProperty ("splOffset", 0.0));
    spl.uncertaintyDb = static_cast<double> (v.getProperty ("splUncertainty", 0.0));
    spl.when = v["splWhen"].toString().toStdString();
    spl.note = v["splNote"].toString().toStdString();
    calDevice = v["calDevice"].toString();
    calMicChannel = static_cast<int> (v.getProperty ("calMicChannel", -1));
    maxOutputDbfs = juce::jlimit (-60.0, -6.0, static_cast<double> (v.getProperty ("maxOutput", -20.0)));
    maxSpl = juce::jlimit (60.0, 110.0, static_cast<double> (v.getProperty ("maxSpl", 90.0)));
    targetSpl = juce::jlimit (50.0, 95.0, static_cast<double> (v.getProperty ("targetSpl", 75.0)));
    targetUncalDbfs = juce::jlimit (-60.0, -12.0, static_cast<double> (v.getProperty ("targetUncal", -30.0)));
    position = juce::jmax (1, static_cast<int> (v.getProperty ("position", 1)));
    measurements.clear();
    if (auto* a = v["measurements"].getArray())
        for (const auto& x : *a)
        {
            StoredMeasurement m;
            if (measurementFromVar (x, m)) measurements.push_back (std::move (m));
        }
    dims = { static_cast<double> (v.getProperty ("roomL", 0.0)), static_cast<double> (v.getProperty ("roomW", 0.0)), static_cast<double> (v.getProperty ("roomH", 0.0)) };
    noiseOctaves = doublesOf (v["noise"]);
    if (noiseOctaves.size() != 9) noiseOctaves.clear();
    noiseWhen = v["noiseWhen"].toString();
    noiseCalibrated = static_cast<bool> (v.getProperty ("noiseCal", false));
    targetId = v.getProperty ("targetId", "flat").toString();
    if (targetId != "custom" && acoustic::findTarget (targetId.toStdString()) == nullptr) targetId = "flat";
    customTilt = static_cast<double> (v.getProperty ("customTilt", 0.0));
    customHfSlope = static_cast<double> (v.getProperty ("customHfSlope", -1.0));
    customHfFrom = static_cast<double> (v.getProperty ("customHfFrom", 2000.0));
    customBassDb = static_cast<double> (v.getProperty ("customBassDb", 0.0));
    customBassHz = static_cast<double> (v.getProperty ("customBassHz", 100.0));
    rangeMode = juce::jlimit (0, 2, static_cast<int> (v.getProperty ("rangeMode", 0)));
    maxBoostDb = juce::jlimit (0.0, 6.0, static_cast<double> (v.getProperty ("maxBoost", 4.0)));
    maxBands = juce::jlimit (2, 16, static_cast<int> (v.getProperty ("maxBands", 10)));
    alignLevels = static_cast<bool> (v.getProperty ("alignLevels", true));
    alignTime = static_cast<bool> (v.getProperty ("alignTime", true));
    hasProfile = false;
    if (v.hasProperty ("profile"))
    {
        juce::String err;
        hasProfile = CorrectionProfiles::fromVar (v["profile"], profile, err);
    }
    // etap M10 (a session of an older version: a stereo system on outputs 1 / 2)
    immersive = ImmersiveSystem {};
    if (const auto im = v["immersive"]; im.isObject())
    {
        immersive.setLayout (im.getProperty ("layout", "2.0").toString(), static_cast<bool> (im.getProperty ("extraSub", false)));
        immersive.spacingM = juce::jlimit (0.1, 0.5, static_cast<double> (im.getProperty ("spacing", 0.25)));
        immersive.slot = juce::jlimit (0, acoustic::kLocateSlots - 1, static_cast<int> (im.getProperty ("slot", 0)));
        immersive.playThrough = static_cast<bool> (im.getProperty ("playThrough", false));
        if (auto* a = im["speakers"].getArray())
            for (const auto& y : *a)
                if (auto* x = immersive.find (y["name"].toString()))
                {
                    x->outChannel = juce::jlimit (-1, 255, static_cast<int> (y.getProperty ("out", -1)));
                    x->enabled = static_cast<bool> (y.getProperty ("enabled", true));
                    x->manual = static_cast<bool> (y.getProperty ("manual", false));
                    x->manAz = juce::jlimit (-180.0, 180.0, static_cast<double> (y.getProperty ("manAz", 0.0)));
                    x->manEl = juce::jlimit (-90.0, 90.0, static_cast<double> (y.getProperty ("manEl", 0.0)));
                    x->manDistM = juce::jlimit (0.0, 20.0, static_cast<double> (y.getProperty ("manDist", 0.0)));
                }
        if (auto* a = im["measurements"].getArray())
            for (const auto& x : *a)
            {
                StoredMeasurement m;
                if (measurementFromVar (x, m) && m.position >= 1 && m.position <= acoustic::kLocateSlots) immersive.measurements.push_back (std::move (m));
            }
    }
    else
        immersive.setLayout ("2.0", false);
}

bool AcousticSession::save() const
{
    const auto f = file();
    f.getParentDirectory().createDirectory();
    return f.replaceWithText (juce::JSON::toString (toVar(), false));
}

bool AcousticSession::load()
{
    const auto f = file();
    if (! f.existsAsFile()) return false;
    const auto v = juce::JSON::parse (f.loadFileAsString());
    if (! v.isObject()) return false;
    fromVar (v);
    return true;
}

juce::String AcousticSession::loadMicFile (const juce::File& f)
{
    if (! f.existsAsFile()) return juce::String::fromUTF8 ("Nie znaleziono pliku kalibracji mikrofonu: ") + f.getFullPathName();
    std::string err;
    auto c = acoustic::MicCalibration::parse (f.loadFileAsString().toStdString(), f.getFileName().toStdString(), err);
    if (! c.loaded()) return juce::String::fromUTF8 (err.c_str());
    mic = std::move (c);
    micFile = f.getFullPathName();
    return {};
}

void AcousticSession::setCalibration (acoustic::SplCalibration c, const juce::String& device, const juce::String& note)
{
    c.when = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M").toStdString();
    c.note = note.toStdString();
    spl = c;
    calDevice = device;
    calMicChannel = micChannel;
}

bool AcousticSession::calibrationMismatch (const juce::String& currentDevice) const
{
    if (! spl.valid()) return false;
    if (calMicChannel >= 0 && calMicChannel != micChannel) return true;
    return calDevice.isNotEmpty() && currentDevice.isNotEmpty() && calDevice != currentDevice;
}

std::vector<const StoredMeasurement*> AcousticSession::measurementsOf (const juce::String& speaker, bool withCorrection) const
{
    std::vector<const StoredMeasurement*> out;
    for (const auto& m : measurements)
        if (m.speaker == speaker && m.withCorrection == withCorrection) out.push_back (&m);
    std::sort (out.begin(), out.end(), [] (const StoredMeasurement* a, const StoredMeasurement* b) { return a->position < b->position; });
    return out;
}

acoustic::TargetCurve AcousticSession::target() const
{
    if (targetId == "custom") return acoustic::customTarget (customTilt, customHfSlope, customHfFrom, customBassDb, customBassHz);
    if (const auto* t = acoustic::findTarget (targetId.toStdString())) return *t;
    return acoustic::targetPresets().front();
}

acoustic::CorrectionOptions AcousticSession::correctionOptions (double fs) const
{
    acoustic::CorrectionOptions o;
    o.fLow = 20.0;
    o.fHigh = rangeMode == 0 ? 500.0 : (rangeMode == 1 ? 2000.0 : 16000.0);
    o.maxBoostDb = maxBoostDb;
    o.maxBands = maxBands;
    o.alignLevels = alignLevels;
    o.alignTime = alignTime;
    o.designFs = fs > 0.0 ? fs : 48000.0;
    return o;
}

std::vector<double> AcousticSession::averagedResponse (const juce::String& speaker, std::vector<double>& hz, bool withCorrection) const
{
    std::vector<std::vector<double>> curves;
    hz.clear();
    for (const auto* m : measurementsOf (speaker, withCorrection))
    {
        if (! m->result.ok || m->result.hz.empty()) continue;
        if (hz.empty()) hz = m->result.hz;
        if (m->result.hz.size() == hz.size())
        {
            auto c = m->result.levelDb;
            for (auto& v : c) v -= m->result.levelDbfs - kReferenceDbfs;
            curves.push_back (std::move (c));
        }
    }
    return acoustic::powerAverage (curves);
}

std::vector<acoustic::SpeakerInput> AcousticSession::correctionInputs() const
{
    std::vector<acoustic::SpeakerInput> in;
    for (const auto& s : speakers)
    {
        acoustic::SpeakerInput x;
        x.name = s.name.toStdString();
        x.isSub = s.isSub;
        x.db = averagedResponse (s.name, x.hz);
        if (x.db.empty()) continue;
        const auto ms = measurementsOf (s.name);
        for (const auto* m : ms)
            if (m->result.ok && m->result.timeOfFlightMs > 0.0) { x.flightMs = m->result.timeOfFlightMs; break; }   // primary position
        in.push_back (std::move (x));
    }
    return in;
}

acoustic::AssessmentInput AcousticSession::assessmentInput() const
{
    acoustic::AssessmentInput a;
    a.dims = dims;
    a.noiseOctaves = noiseOctaves;
    a.calibrated = noiseCalibrated && spl.valid();
    for (const auto& s : speakers)
    {
        acoustic::AssessedSpeaker x;
        x.name = s.name.toStdString();
        x.isSub = s.isSub;
        x.db = averagedResponse (s.name, x.hz);
        if (x.db.empty()) continue;
        const auto centres = acoustic::decayOctaveCentres();
        std::vector<acoustic::DecayBand> sum (centres.size());
        std::vector<int> count (centres.size(), 0);
        bool first = true;
        for (const auto* m : measurementsOf (s.name))
        {
            if (! m->result.ok || m->result.ir.empty()) continue;
            const auto d = acoustic::decayTimes (m->result.ir, m->result.fs, centres);
            for (size_t b = 0; b < d.size(); ++b)
            {
                if (! d[b].reliable)
                {
                    if (count[b] == 0 && first) sum[b] = d[b];          // shows why it is not measurable
                    continue;
                }
                if (count[b] == 0) sum[b] = d[b];
                else
                {
                    // mean of the positions
                    const double k = count[b];
                    sum[b].t20 = (sum[b].t20 * k + d[b].t20) / (k + 1.0);
                    sum[b].edt = (sum[b].edt * k + d[b].edt) / (k + 1.0);
                    sum[b].t30 = sum[b].t30 > 0.0 && d[b].t30 > 0.0 ? (sum[b].t30 * k + d[b].t30) / (k + 1.0) : -1.0;
                }
                ++count[b];
            }
            if (first)
            {
                x.reflections = acoustic::analyseReflections (m->result.ir, m->result.fs, m->result.irStartMs);
                x.distanceM = m->result.distanceM;
                first = false;
            }
        }
        x.decay = sum;
        a.speakers.push_back (std::move (x));
    }
    return a;
}

monitor::CorrectionProfile AcousticSession::makeProfile (const acoustic::CorrectionSet& set, const juce::String& name) const
{
    monitor::CorrectionProfile p;
    p.name = name.toStdString();
    p.target = target().name;
    p.created = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M").toStdString();
    p.bypassMatchDb = set.bypassMatchDb;
    for (const auto& c : set.speakers)
    {
        if (c.hz.empty()) continue;
        monitor::CorrectionProfile::Channel ch;
        ch.speaker = c.name;
        ch.role = monitor::roleForSpeaker (c.name, c.isSub);
        ch.bands = c.bands;
        ch.gainDb = c.gainDb;
        ch.delayMs = c.delayMs;
        p.channels.push_back (std::move (ch));
    }
    // etap M6: subwoofer alignment for every crossover and phase mode, from the measured phase
    double fs = 48000.0;
    for (const auto& m : measurements) if (m.result.ok) { fs = m.result.fs; break; }
    p.bass = acoustic::designBassAlignment (bassChannels (p), fs);
    return p;
}

std::vector<acoustic::BassChannel> AcousticSession::bassChannels (const monitor::CorrectionProfile& p, const std::vector<StoredMeasurement>* from) const
{
    std::vector<acoustic::BassChannel> out;
    const auto grid = acoustic::logGrid (20.0, 400.0, 48);
    for (const auto& c : p.channels)
    {
        const StoredMeasurement* primary = nullptr;
        if (from == nullptr)
        {
            for (const auto* m : measurementsOf (juce::String::fromUTF8 (c.speaker.c_str())))
                if (m->result.ok && ! m->result.ir.empty()) { primary = m; break; }
        }
        else
            for (const auto& m : *from)     // the centre of IMMERSIVE LAB
                if (m.position == 1 && ! m.withCorrection && m.speaker == juce::String::fromUTF8 (c.speaker.c_str()) && m.result.ok && ! m.result.ir.empty()) { primary = &m; break; }
        if (primary == nullptr) continue;
        acoustic::BassChannel b;
        b.name = c.speaker;
        b.isSub = c.role == monitor::ChannelRole::Lfe;
        b.front = c.role == monitor::ChannelRole::Left || c.role == monitor::ChannelRole::Right;
        b.resp = acoustic::complexResponse (primary->result, grid);
        b.bands = c.bands;
        b.gainDb = c.gainDb;
        b.delayMs = c.delayMs;
        if (b.resp.ok()) out.push_back (std::move (b));
    }
    return out;
}

//==============================================================================
// etap M10: IMMERSIVE LAB
void ImmersiveSystem::setLayout (const juce::String& id, bool sub)
{
    const auto* L = ambi::findLayout (id.toStdString());
    if (L == nullptr) L = ambi::findLayout ("2.0");
    const auto old = speakers;
    layoutId = juce::String::fromUTF8 (L->id.c_str());
    bool hasLfe = false;
    for (const auto& s : L->speakers) hasLfe = hasLfe || s.lfe;
    extraSub = sub && ! hasLfe;
    speakers.clear();
    for (size_t i = 0; i < L->speakers.size(); ++i)
    {
        const auto& s = L->speakers[i];
        ImmersiveSpeaker x;
        x.name = juce::String::fromUTF8 (s.name.c_str());
        x.isSub = s.lfe;
        x.nomAz = s.az;
        x.nomEl = s.el;
        x.outChannel = static_cast<int> (i);
        speakers.push_back (x);
    }
    if (extraSub)
    {
        ImmersiveSpeaker x;
        x.name = "SUB";
        x.isSub = true;
        x.outChannel = static_cast<int> (speakers.size());
        speakers.push_back (x);
    }
    // what was set for the same speakers stays
    for (auto& x : speakers)
        for (const auto& o : old)
            if (o.name == x.name || (x.isSub && o.isSub))
            {
                x.outChannel = o.outChannel;
                x.enabled = o.enabled;
                x.manual = o.manual;
                x.manAz = o.manAz;
                x.manEl = o.manEl;
                x.manDistM = o.manDistM;
            }
}

ImmersiveSpeaker* ImmersiveSystem::find (const juce::String& name)
{
    for (auto& s : speakers) if (s.name == name) return &s;
    return nullptr;
}

const ImmersiveSpeaker* ImmersiveSystem::find (const juce::String& name) const
{
    for (const auto& s : speakers) if (s.name == name) return &s;
    return nullptr;
}

const StoredMeasurement* ImmersiveSystem::measurement (const juce::String& speaker, int slot, bool verify) const
{
    for (const auto& m : measurements)
        if (m.speaker == speaker && m.position == slot + 1 && m.withCorrection == verify && m.result.ok) return &m;
    return nullptr;
}

int ImmersiveSystem::connected() const
{
    int n = 0;
    for (const auto& s : speakers) if (s.enabled && s.outChannel >= 0) ++n;
    return n;
}

const ImmersiveAnalysis::Speaker* ImmersiveAnalysis::find (const juce::String& n) const
{
    for (const auto& s : speakers) if (s.name == n) return &s;
    return nullptr;
}

namespace
{
    // level of a measurement normalised to a sweep of the reference level: power mean of the band
    double bandLevel (const acoustic::AcousticResult& r, double f1, double f2)
    {
        double p = 0.0;
        int n = 0;
        for (size_t i = 0; i < r.hz.size(); ++i)
            if (r.hz[i] >= f1 && r.hz[i] <= f2) { p += std::pow (10.0, (r.levelDb[i] - (r.levelDbfs - AcousticSession::kReferenceDbfs)) / 10.0); ++n; }
        return n > 0 ? 10.0 * std::log10 (p / n) : -200.0;
    }
    double startSample (const acoustic::AcousticResult& r)
    {
        return static_cast<double> (std::lround (r.arrivalMs * 1e-3 * r.fs) + std::lround (r.irStartMs * 1e-3 * r.fs));
    }
}

ImmersiveAnalysis AcousticSession::immersiveAnalysis (double fs) const
{
    ImmersiveAnalysis a;
    const auto& im = immersive;
    const auto* L = ambi::findLayout (im.layoutId.toStdString());
    if (L == nullptr) L = ambi::findLayout ("2.0");
    const double c = kSpeedOfSound;
    bool allTiming = true;
    int needed = 0, have = 0;
    for (const auto& sp : im.speakers)
    {
        ImmersiveAnalysis::Speaker r;
        r.name = sp.name;
        r.isSub = sp.isSub;
        r.connected = sp.enabled && sp.outChannel >= 0;
        r.az = sp.nomAz;
        r.el = sp.nomEl;
        if (sp.manual) { r.az = sp.manAz; r.el = sp.manEl; r.placeFrom = 1; }
        for (int k = 0; k < acoustic::kLocateSlots; ++k) if (im.measurement (sp.name, k) != nullptr) ++r.slotsMeasured;
        if (const auto* m = im.measurement (sp.name, 0))
        {
            r.measured = true;
            r.arrivalMs = m->result.arrivalMs;
            r.flightMs = m->result.timeOfFlightMs;
            r.distanceM = m->result.distanceM;
            r.levelDb = sp.isSub ? bandLevel (m->result, 40.0, 100.0) : bandLevel (m->result, 500.0, 2000.0);
            if (r.flightMs <= 0.0) allTiming = false;
        }
        if (const auto* v = im.measurement (sp.name, 0, true))
        {
            r.verified = true;
            r.verifyArrivalMs = v->result.arrivalMs;
            r.verifyLevelDb = sp.isSub ? bandLevel (v->result, 40.0, 100.0) : bandLevel (v->result, 500.0, 2000.0);
        }
        if (r.connected) { ++needed; if (r.measured) ++have; }
        a.speakers.push_back (r);
    }
    a.timing = have > 0 && allTiming;
    a.calibrated = needed > 0 && have == needed;

    // localisation: four points, the time of flight at the centre and the differences by correlation
    for (auto& r : a.speakers)
    {
        if (r.isSub || ! r.measured) continue;
        ++a.locatable;
        if (! a.timing || r.slotsMeasured < acoustic::kLocateSlots) continue;
        const auto* m0 = im.measurement (r.name, 0);
        std::array<double, acoustic::kLocateSlots> dist {};
        dist[0] = c * r.flightMs * 1e-3;
        const double centre = r.arrivalMs * 1e-3 * m0->result.fs;
        for (int k = 1; k < acoustic::kLocateSlots; ++k)
        {
            const auto* mk = im.measurement (r.name, k);
            const double tdoa = acoustic::relativeDelaySamples (m0->result.ir, startSample (m0->result), mk->result.ir, startSample (mk->result), centre, m0->result.fs);
            dist[static_cast<size_t> (k)] = dist[0] + c * tdoa / m0->result.fs;
        }
        r.loc = acoustic::locateSpeaker (dist, im.spacingM);
        if (r.loc.ok)
        {
            r.located = true;
            r.az = r.loc.az;
            r.el = r.loc.el;
            r.placeFrom = 2;
            ++a.located;
        }
    }

    // the calibration: EQ (power average of the microphone points), level and time with the settings
    // of ACOUSTIC LAB (target curve, range, limits)
    double minArrival = 1e9;
    for (const auto& r : a.speakers) if (r.measured) minArrival = std::min (minArrival, r.arrivalMs);
    if (a.calibrated)
    {
        std::vector<acoustic::SpeakerInput> in;
        for (const auto& r : a.speakers)
        {
            if (! r.connected || ! r.measured) continue;
            acoustic::SpeakerInput x;
            x.name = r.name.toStdString();
            x.isSub = r.isSub;
            std::vector<std::vector<double>> curves;
            for (int k = 0; k < acoustic::kLocateSlots; ++k)
                if (const auto* m = im.measurement (r.name, k))
                {
                    if (x.hz.empty()) x.hz = m->result.hz;
                    if (m->result.hz.size() != x.hz.size()) continue;
                    auto cv = m->result.levelDb;
                    for (auto& v : cv) v -= m->result.levelDbfs - kReferenceDbfs;
                    curves.push_back (std::move (cv));
                }
            x.db = acoustic::powerAverage (curves);
            // the time: of flight when the latency is known, otherwise the arrival (the interface delays
            // every output alike)
            x.flightMs = a.timing ? r.flightMs : r.arrivalMs - minArrival + 1.0;
            in.push_back (std::move (x));
        }
        a.correction = acoustic::designCorrection (in, target(), correctionOptions (fs));
        for (auto& r : a.speakers)
            for (const auto& sc : a.correction.speakers)
                if (r.name.toStdString() == sc.name) { r.delayMs = sc.delayMs; r.gainDb = sc.gainDb; }
    }
    // arrival at the centre after the alignment, the delays in whole samples as the stage plays them
    double latest = -1e9, earliest = 1e9, rawMin = 1e9, rawMax = -1e9;
    for (auto& r : a.speakers)
    {
        if (! r.measured) continue;
        r.arrivalAfterMs = r.arrivalMs + 1000.0 * std::lround (r.delayMs * 1e-3 * fs) / fs;
        if (r.isSub) continue;
        latest = std::max (latest, r.arrivalAfterMs);
        earliest = std::min (earliest, r.arrivalAfterMs);
        rawMin = std::min (rawMin, r.arrivalMs);
        rawMax = std::max (rawMax, r.arrivalMs);
    }
    a.rawSpreadUs = rawMax > rawMin ? 1000.0 * (rawMax - rawMin) : 0.0;
    for (auto& r : a.speakers) if (r.measured) r.arrivalAfterMs -= (a.calibrated ? latest : rawMax);
    // verification through the calibration
    {
        double vMin = 1e9, vMax = -1e9, lMin = 1e9, lMax = -1e9;
        int n = 0, nConnected = 0;
        for (const auto& r : a.speakers)
        {
            if (r.isSub || ! r.connected) continue;
            ++nConnected;
            if (! r.verified) continue;
            ++n;
            vMin = std::min (vMin, r.verifyArrivalMs);
            vMax = std::max (vMax, r.verifyArrivalMs);
            lMin = std::min (lMin, r.verifyLevelDb);
            lMax = std::max (lMax, r.verifyLevelDb);
        }
        if (n > 1 && n == nConnected)
        {
            a.verifySpreadUs = 1000.0 * (vMax - vMin);
            a.verifyLevelSpreadDb = lMax - lMin;
        }
    }
    // the system against the recommendation, and the layout as it stands
    std::vector<acoustic::SpeakerPlace> places;
    for (const auto& r : a.speakers)
    {
        acoustic::SpeakerPlace p;
        p.name = r.name.toStdString();
        p.lfe = r.isSub;
        p.az = r.az;
        p.el = r.el;
        p.measured = r.located;
        p.arrivalAfterMs = r.measured && ! r.isSub ? r.arrivalAfterMs : 0.0;
        if (r.isSub && r.name == "SUB") continue;        // not part of the layout
        places.push_back (p);
    }
    a.check = acoustic::checkSystem (L->id, places);
    if (! a.calibrated) { a.check.arrivalOk = true; a.check.arrivalSpreadUs = 0.0; }   // no alignment yet: not judged
    a.placed = acoustic::placedLayout (*L, places);
    if (needed == 0) a.message = juce::String::fromUTF8 ("Żaden głośnik nie ma wyjścia.");
    else if (have == 0) a.message = juce::String::fromUTF8 ("Zmierz głośniki w punkcie ŚRODEK.");
    else if (! a.calibrated) a.message = juce::String::fromUTF8 ("Zmierzone ") + juce::String (have) + " z " + juce::String (needed) + juce::String::fromUTF8 (" głośników w punkcie ŚRODEK.");
    else if (! a.timing) a.message = juce::String::fromUTF8 ("Bez czasu interfejsu (kabel pętli albo test pętli): wyrównanie jest, odległości i położenia nie.");
    return a;
}

monitor::CorrectionProfile AcousticSession::makeImmersiveProfile (const ImmersiveAnalysis& a, const juce::String& name) const
{
    monitor::CorrectionProfile p;
    p.name = name.toStdString();
    p.target = target().name;
    p.created = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M").toStdString();
    p.bypassMatchDb = a.correction.bypassMatchDb;
    for (const auto& c : a.correction.speakers)
    {
        if (c.hz.empty()) continue;
        monitor::CorrectionProfile::Channel ch;
        ch.speaker = c.name;
        ch.role = monitor::roleForSpeaker (c.name, c.isSub);
        ch.bands = c.bands;
        ch.gainDb = c.gainDb;
        ch.delayMs = c.delayMs;
        // etap M10: the position (measured, or entered by hand) goes with the profile: a Cubase instance
        // decodes to these places
        if (const auto* r = a.find (juce::String::fromUTF8 (c.name.c_str())); r != nullptr && ! c.isSub && r->placeFrom > 0)
        {
            ch.placed = true;
            ch.az = r->az;
            ch.el = r->el;
        }
        p.channels.push_back (std::move (ch));
    }
    double fs = 48000.0;
    for (const auto& m : immersive.measurements) if (m.result.ok) { fs = m.result.fs; break; }
    p.bass = acoustic::designBassAlignment (bassChannels (p, &immersive.measurements), fs);
    return p;
}

} // namespace mateo
