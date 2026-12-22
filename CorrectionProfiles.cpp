// M∞ Mateo Infinity Pro - correction profiles on disk
#include "CorrectionProfiles.h"

namespace mateo
{

namespace
{
    juce::File& testFolder() { static juce::File f; return f; }
    juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
}

juce::File CorrectionProfiles::folder()
{
    if (testFolder() != juce::File()) return testFolder();
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Mateo").getChildFile ("Profile");
}

void CorrectionProfiles::useFolderForTesting (const juce::File& f) { testFolder() = f; }

juce::String CorrectionProfiles::safeName (const juce::String& name)
{
    auto s = name.trim().removeCharacters ("\\/:*?\"<>|");
    if (s.isEmpty()) s = "Profil";
    return s.substring (0, 60);
}

juce::StringArray CorrectionProfiles::list()
{
    juce::StringArray names;
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.mcorr"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

juce::var CorrectionProfiles::toVar (const monitor::CorrectionProfile& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "Mateo Infinity Pro correction 1");
    o->setProperty ("name", str (p.name));
    o->setProperty ("target", str (p.target));
    o->setProperty ("created", str (p.created));
    o->setProperty ("bypassMatchDb", p.bypassMatchDb);
    juce::Array<juce::var> chs;
    for (const auto& c : p.channels)
    {
        auto* x = new juce::DynamicObject();
        x->setProperty ("speaker", str (c.speaker));
        x->setProperty ("role", static_cast<int> (c.role));
        x->setProperty ("gainDb", c.gainDb);
        x->setProperty ("delayMs", c.delayMs);
        if (c.placed) { x->setProperty ("az", c.az); x->setProperty ("el", c.el); }      // etap M10
        juce::Array<juce::var> bands;
        for (const auto& b : c.bands)
        {
            auto* y = new juce::DynamicObject();
            y->setProperty ("type", b.type);
            y->setProperty ("hz", b.hz);
            y->setProperty ("q", b.q);
            y->setProperty ("gainDb", b.gainDb);
            bands.add (juce::var (y));
        }
        x->setProperty ("bands", bands);
        chs.add (juce::var (x));
    }
    o->setProperty ("channels", chs);
    // etap M6: subwoofer alignment for every crossover and phase mode (older readers ignore it)
    juce::Array<juce::var> bass;
    for (const auto& b : p.bass)
    {
        auto* y = new juce::DynamicObject();
        y->setProperty ("hz", b.hz);
        y->setProperty ("phaseMode", b.phaseMode);
        y->setProperty ("subDelayMs", b.subDelayMs);
        y->setProperty ("mainsDelayMs", b.mainsDelayMs);
        y->setProperty ("invert", b.invert);
        y->setProperty ("lossBeforeDb", b.lossBeforeDb);
        y->setProperty ("lossAfterDb", b.lossAfterDb);
        y->setProperty ("worstBeforeDb", b.worstBeforeDb);
        y->setProperty ("worstAfterDb", b.worstAfterDb);
        bass.add (juce::var (y));
    }
    if (! bass.isEmpty()) o->setProperty ("bass", bass);
    return juce::var (o);
}

bool CorrectionProfiles::fromVar (const juce::var& v, monitor::CorrectionProfile& out, juce::String& error)
{
    if (! v.isObject() || ! v["format"].toString().startsWith ("Mateo Infinity Pro correction"))
    {
        error = juce::String::fromUTF8 ("To nie jest profil korekcji Mateo Infinity Pro.");
        return false;
    }
    monitor::CorrectionProfile p;
    p.name = v["name"].toString().toStdString();
    p.target = v["target"].toString().toStdString();
    p.created = v["created"].toString().toStdString();
    p.bypassMatchDb = static_cast<double> (v.getProperty ("bypassMatchDb", 0.0));
    if (auto* a = v["channels"].getArray())
        for (const auto& x : *a)
        {
            monitor::CorrectionProfile::Channel c;
            c.speaker = x["speaker"].toString().toStdString();
            c.role = static_cast<monitor::ChannelRole> (juce::jlimit (0, static_cast<int> (monitor::ChannelRole::Other), static_cast<int> (x.getProperty ("role", 0))));
            c.gainDb = static_cast<double> (x.getProperty ("gainDb", 0.0));
            c.delayMs = static_cast<double> (x.getProperty ("delayMs", 0.0));
            if (x.hasProperty ("az") && x.hasProperty ("el"))
            {
                c.placed = true;
                c.az = static_cast<double> (x["az"]);
                c.el = static_cast<double> (x["el"]);
            }
            if (auto* bs = x["bands"].getArray())
                for (const auto& y : *bs)
                    c.bands.push_back ({ static_cast<int> (y.getProperty ("type", 0)), static_cast<double> (y.getProperty ("hz", 1000.0)),
                                         static_cast<double> (y.getProperty ("q", 1.0)), static_cast<double> (y.getProperty ("gainDb", 0.0)) });
            p.channels.push_back (std::move (c));
        }
    if (auto* a = v["bass"].getArray())
        for (const auto& y : *a)
        {
            monitor::BassAlignment b;
            b.hz = static_cast<double> (y.getProperty ("hz", 80.0));
            b.phaseMode = static_cast<int> (y.getProperty ("phaseMode", 0));
            b.subDelayMs = static_cast<double> (y.getProperty ("subDelayMs", 0.0));
            b.mainsDelayMs = static_cast<double> (y.getProperty ("mainsDelayMs", 0.0));
            b.invert = static_cast<bool> (y.getProperty ("invert", false));
            b.lossBeforeDb = static_cast<double> (y.getProperty ("lossBeforeDb", 0.0));
            b.lossAfterDb = static_cast<double> (y.getProperty ("lossAfterDb", 0.0));
            b.worstBeforeDb = static_cast<double> (y.getProperty ("worstBeforeDb", 0.0));
            b.worstAfterDb = static_cast<double> (y.getProperty ("worstAfterDb", 0.0));
            p.bass.push_back (b);
        }
    std::string e;
    if (! p.validate (e))
    {
        error = juce::String::fromUTF8 (e.c_str());
        return false;
    }
    out = std::move (p);
    return true;
}

juce::String CorrectionProfiles::save (const monitor::CorrectionProfile& p)
{
    std::string e;
    if (! p.validate (e)) return juce::String::fromUTF8 (e.c_str());
    const auto dir = folder();
    dir.createDirectory();
    const auto f = dir.getChildFile (safeName (juce::String::fromUTF8 (p.name.c_str())) + ".mcorr");
    if (! f.replaceWithText (juce::JSON::toString (toVar (p), false)))
        return juce::String::fromUTF8 ("Nie udało się zapisać pliku: ") + f.getFullPathName();
    return {};
}

bool CorrectionProfiles::load (const juce::String& name, monitor::CorrectionProfile& out, juce::String& error)
{
    const auto f = folder().getChildFile (safeName (name) + ".mcorr");
    if (! f.existsAsFile())
    {
        error = juce::String::fromUTF8 ("Nie ma profilu: ") + name;
        return false;
    }
    return fromVar (juce::JSON::parse (f.loadFileAsString()), out, error);
}

} // namespace mateo
