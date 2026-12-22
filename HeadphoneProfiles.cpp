// M∞ Mateo Infinity Pro - headphone profiles on disk
#include "HeadphoneProfiles.h"
#include "CorrectionProfiles.h"

namespace mateo
{

namespace
{
    juce::File& testFolder() { static juce::File f; return f; }
    juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
    juce::Array<juce::var> arr (const std::vector<double>& v)
    {
        juce::Array<juce::var> a;
        for (double x : v) a.add (x);
        return a;
    }
    std::vector<double> vec (const juce::var& v)
    {
        std::vector<double> out;
        if (auto* a = v.getArray()) for (const auto& x : *a) out.push_back (static_cast<double> (x));
        return out;
    }
}

juce::File HeadphoneProfiles::folder()
{
    if (testFolder() != juce::File()) return testFolder();
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Mateo").getChildFile ("Sluchawki");
}

void HeadphoneProfiles::useFolderForTesting (const juce::File& f) { testFolder() = f; }

juce::StringArray HeadphoneProfiles::list()
{
    juce::StringArray names;
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.mhp"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

juce::var HeadphoneProfiles::toVar (const headphone::HeadphoneProfile& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "Mateo Infinity Pro headphones 1");
    o->setProperty ("name", str (p.name));
    o->setProperty ("source", str (p.source));
    o->setProperty ("preampDb", p.preampDb);
    o->setProperty ("rmsBeforeDb", p.rmsBeforeDb);
    o->setProperty ("rmsAfterDb", p.rmsAfterDb);
    juce::Array<juce::var> bands;
    for (const auto& b : p.bands)
    {
        auto* y = new juce::DynamicObject();
        y->setProperty ("type", b.type);
        y->setProperty ("hz", b.hz);
        y->setProperty ("q", b.q);
        y->setProperty ("gainDb", b.gainDb);
        bands.add (juce::var (y));
    }
    o->setProperty ("bands", bands);
    if (! p.hz.empty())
    {
        o->setProperty ("hz", arr (p.hz));
        o->setProperty ("rawDb", arr (p.rawDb));
        o->setProperty ("targetDb", arr (p.targetDb));
    }
    return juce::var (o);
}

bool HeadphoneProfiles::fromVar (const juce::var& v, headphone::HeadphoneProfile& out, juce::String& error)
{
    if (! v.isObject() || ! v["format"].toString().startsWith ("Mateo Infinity Pro headphones"))
    {
        error = juce::String::fromUTF8 ("To nie jest profil słuchawek Mateo.");
        return false;
    }
    headphone::HeadphoneProfile p;
    p.name = v["name"].toString().toStdString();
    p.source = v["source"].toString().toStdString();
    p.preampDb = static_cast<double> (v.getProperty ("preampDb", 0.0));
    p.rmsBeforeDb = static_cast<double> (v.getProperty ("rmsBeforeDb", 0.0));
    p.rmsAfterDb = static_cast<double> (v.getProperty ("rmsAfterDb", 0.0));
    if (auto* a = v["bands"].getArray())
        for (const auto& y : *a)
        {
            dsp::EqBand b;
            b.type = static_cast<int> (y.getProperty ("type", 0));
            b.hz = static_cast<double> (y.getProperty ("hz", 1000.0));
            b.q = static_cast<double> (y.getProperty ("q", 1.0));
            b.gainDb = static_cast<double> (y.getProperty ("gainDb", 0.0));
            p.bands.push_back (b);
        }
    p.hz = vec (v["hz"]);
    p.rawDb = vec (v["rawDb"]);
    p.targetDb = vec (v["targetDb"]);
    if (p.rawDb.size() != p.hz.size() || p.targetDb.size() != p.hz.size()) { p.hz.clear(); p.rawDb.clear(); p.targetDb.clear(); }
    std::string e;
    if (! p.validate (e))
    {
        error = str (e);
        return false;
    }
    out = std::move (p);
    return true;
}

juce::String HeadphoneProfiles::save (const headphone::HeadphoneProfile& p)
{
    std::string e;
    if (! p.validate (e)) return str (e);
    const auto dir = folder();
    dir.createDirectory();
    const auto f = dir.getChildFile (CorrectionProfiles::safeName (str (p.name)) + ".mhp");
    if (! f.replaceWithText (juce::JSON::toString (toVar (p), false)))
        return juce::String::fromUTF8 ("Nie udało się zapisać pliku: ") + f.getFullPathName();
    return {};
}

bool HeadphoneProfiles::load (const juce::String& name, headphone::HeadphoneProfile& out, juce::String& error)
{
    const auto f = folder().getChildFile (CorrectionProfiles::safeName (name) + ".mhp");
    if (! f.existsAsFile())
    {
        error = juce::String::fromUTF8 ("Nie ma profilu słuchawek: ") + name;
        return false;
    }
    return fromVar (juce::JSON::parse (f.loadFileAsString()), out, error);
}

bool HeadphoneProfiles::importFile (const juce::File& f, headphone::HeadphoneProfile& out, juce::String& error)
{
    if (! f.existsAsFile() || f.getSize() > 4 * 1024 * 1024)
    {
        error = juce::String::fromUTF8 ("Nie można odczytać pliku.");
        return false;
    }
    const auto text = f.loadFileAsString().toStdString();
    // AutoEQ names its files "<model> ParametricEQ.txt" / "<model>.csv"
    auto name = f.getFileNameWithoutExtension().replace (" ParametricEQ", "").replace (" FixedBandEQ", "").trim();
    std::string e;
    headphone::HeadphoneProfile p;
    if (f.hasFileExtension (".csv"))
    {
        std::vector<double> hz, raw, target;
        if (! headphone::parseAutoEqCsv (text, hz, raw, target, e)) { error = str (e); return false; }
        p = headphone::designFromResponse (name.toStdString(), hz, raw, target);
    }
    else
    {
        if (! headphone::parseEqualizerApo (text, p, e)) { error = str (e); return false; }
    }
    p.name = name.toStdString();
    if (! p.validate (e)) { error = str (e); return false; }
    out = std::move (p);
    return true;
}

} // namespace mateo
