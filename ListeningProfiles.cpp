// M∞ Mateo Infinity Pro - listening profiles (etap M8)
#include "ListeningProfiles.h"
#include "CorrectionProfiles.h"
#include "../Core/Monitor/TranslationPresets.h"

namespace mateo
{

namespace
{
    juce::File& testFolder() { static juce::File f; return f; }
    juce::String pl (const char* s) { return juce::String::fromUTF8 (s); }
    constexpr const char* kFormat = "Mateo Infinity Pro listening profile 1";

    enum class Kind { Bool, Int, Real, Text };
    struct KeyInfo { const char* key; const char* label; Kind kind; double lo, hi; };
    const std::vector<KeyInfo>& infos()
    {
        static const std::vector<KeyInfo> k {
            { "roomCorrection",    "korekcja pomieszczenia",        Kind::Bool, 0, 1 },
            { "correctionProfile", "profil korekcji",               Kind::Text, 0, 0 },
            { "mixingWork",        "tryb pracy",                    Kind::Bool, 0, 1 },
            { "phaseMode",         "faza (MIKS)",                   Kind::Int,  1, 2 },
            { "bassManagement",    "bass management",               Kind::Bool, 0, 1 },
            { "crossoverHz",       "podział SUB",                   Kind::Int,  40, 200 },
            { "lfePlus10",         "LFE +10 dB",                    Kind::Bool, 0, 1 },
            { "translation",       "Jak zabrzmi gdzie indziej",     Kind::Int,  0, 7 },
            { "analogInMonitor",   "analog w odsłuchu",             Kind::Bool, 0, 1 },
            { "headphones",        "odsłuch na słuchawkach",        Kind::Bool, 0, 1 },
            { "headphoneEq",       "korekcja słuchawek",            Kind::Bool, 0, 1 },
            { "headphoneProfile",  "profil słuchawek",              Kind::Text, 0, 0 },
            { "virtualRoom",       "wirtualna reżyserka",           Kind::Bool, 0, 1 },
            { "phoneRoom",         "pomieszczenie (słuchawki)",     Kind::Int,  0, 2 },
            { "phoneHrir",         "HRTF",                          Kind::Int,  0, 1 },
            { "sofaPath",          "plik SOFA",                     Kind::Text, 0, 0 },
            { "phoneAngle",        "kąt głośników (słuchawki)",     Kind::Real, 15, 45 } };
        return k;
    }
    const KeyInfo* info (const juce::String& key)
    {
        for (const auto& k : infos()) if (key == k.key) return &k;
        return nullptr;
    }

    ListeningProfile make (const char* name, const char* description, std::initializer_list<std::pair<const char*, juce::var>> values)
    {
        ListeningProfile p;
        p.name = pl (name);
        p.description = pl (description);
        p.factory = true;
        for (const auto& v : values) p.values.set (v.first, v.second);
        return p;
    }
}

juce::File ListeningProfiles::folder()
{
    if (testFolder() != juce::File()) return testFolder();
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Mateo").getChildFile ("Odsluch");
}

void ListeningProfiles::useFolderForTesting (const juce::File& f) { testFolder() = f; }

const juce::StringArray& ListeningProfiles::keys()
{
    static const juce::StringArray k = []
    {
        juce::StringArray a;
        for (const auto& i : infos()) a.add (i.key);
        return a;
    }();
    return k;
}

juce::String ListeningProfiles::label (const juce::Identifier& key)
{
    if (const auto* i = info (key.toString())) return pl (i->label);
    return key.toString();
}

juce::String ListeningProfiles::valueText (const juce::Identifier& key, const juce::var& v)
{
    const auto k = key.toString();
    const auto* i = info (k);
    if (i == nullptr) return v.toString();
    if (k == "mixingWork") return static_cast<bool> (v) ? pl ("MIKS (FIR)") : pl ("NAGRANIE (bez opóźnienia)");
    if (k == "phaseMode") return static_cast<int> (v) == 2 ? pl ("LINIOWA") : pl ("MIESZANA");
    if (k == "crossoverHz") return juce::String (static_cast<int> (v)) + " Hz";
    if (k == "translation")
    {
        const int t = static_cast<int> (v);
        const auto& p = monitor::translationPresets();
        return t >= 1 && t <= static_cast<int> (p.size()) ? pl (p[static_cast<size_t> (t - 1)].name) : pl ("WYŁĄCZONY");
    }
    if (k == "phoneRoom")
    {
        const int r = static_cast<int> (v);
        return r == 1 ? pl ("reżyserka EBU") : (r == 2 ? pl ("bez pomieszczenia") : pl ("Twoja reżyserka (pomiar)"));
    }
    if (k == "phoneHrir") return static_cast<int> (v) == 1 ? pl ("plik SOFA") : pl ("model głowy");
    if (k == "sofaPath") return v.toString().isEmpty() ? pl ("(brak)") : juce::File::createFileWithoutCheckingPath (v.toString()).getFileName();
    if (k == "phoneAngle") return pl ("±") + juce::String (static_cast<double> (v), 0) + pl ("°");
    if (i->kind == Kind::Bool) return static_cast<bool> (v) ? pl ("WŁ.") : pl ("WYŁ.");
    if (i->kind == Kind::Text) return v.toString().isEmpty() ? pl ("(brak)") : v.toString();
    return v.toString();
}

const std::vector<ListeningProfile>& ListeningProfiles::factory()
{
    static const std::vector<ListeningProfile> f {
        make ("Nagrywanie (bez opóźnienia)",
              "Do nagrywania wokalu: korekcja minimalnofazowa bez opóźnienia, bez analogu w odsłuchu i bez presetów brzmienia.",
              { { "roomCorrection", true }, { "mixingWork", false }, { "translation", 0 }, { "analogInMonitor", false }, { "headphones", false } }),
        make ("Miks na monitorach",
              "Korekcja MIKS z fazą mieszaną (bas IIR, reszta liniowa), bez presetów brzmienia.",
              { { "roomCorrection", true }, { "mixingWork", true }, { "phaseMode", 1 }, { "translation", 0 }, { "analogInMonitor", false }, { "headphones", false } }),
        make ("Miks: faza liniowa",
              "Korekcja MIKS z fazą liniową w całym paśmie - najdokładniejszy odsłuch kosztem większego opóźnienia.",
              { { "roomCorrection", true }, { "mixingWork", true }, { "phaseMode", 2 }, { "translation", 0 }, { "analogInMonitor", false }, { "headphones", false } }),
        make ("Słuchawki z wirtualną reżyserką",
              "Korekcja słuchawek i Twoja zmierzona reżyserka w słuchawkach (w Standalone także przełączenie na słuchawki).",
              { { "headphones", true }, { "headphoneEq", true }, { "virtualRoom", true }, { "phoneRoom", 0 }, { "translation", 0 } }),
        make ("Słuchawki: sama korekcja",
              "Tylko korekcja słuchawek, bez wirtualnej reżyserki - neutralne słuchawki.",
              { { "headphones", true }, { "headphoneEq", true }, { "virtualRoom", false }, { "translation", 0 } }),
        make ("Bez korekcji (porównanie)",
              "Wszystkie korekcje i presety wyłączone: tak grają same monitory albo słuchawki.",
              { { "roomCorrection", false }, { "headphoneEq", false }, { "virtualRoom", false }, { "translation", 0 }, { "analogInMonitor", false } }) };
    return f;
}

const ListeningProfile* ListeningProfiles::findFactory (const juce::String& name)
{
    for (const auto& p : factory()) if (p.name == name) return &p;
    return nullptr;
}

juce::var ListeningProfiles::toVar (const ListeningProfile& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", kFormat);
    o->setProperty ("name", p.name);
    auto* v = new juce::DynamicObject();
    for (const auto& k : keys())
        if (p.values.contains (k)) v->setProperty (k, p.values[k]);
    o->setProperty ("values", juce::var (v));
    return juce::var (o);
}

bool ListeningProfiles::fromVar (const juce::var& v, ListeningProfile& out, juce::String& error)
{
    if (v.getProperty ("format", {}).toString() != kFormat)
    {
        error = pl ("To nie jest profil odsłuchu Mateo Infinity Pro.");
        return false;
    }
    ListeningProfile p;
    p.name = v.getProperty ("name", {}).toString().trim();
    if (p.name.isEmpty())
    {
        error = pl ("Profil odsłuchu bez nazwy.");
        return false;
    }
    if (auto* o = v.getProperty ("values", {}).getDynamicObject())
        for (const auto& prop : o->getProperties())
        {
            const auto* i = info (prop.name.toString());
            if (i == nullptr) continue;                        // a key of a newer version: skipped
            const auto& x = prop.value;
            switch (i->kind)
            {
                case Kind::Bool: p.values.set (prop.name, static_cast<bool> (x)); break;
                case Kind::Int:  p.values.set (prop.name, juce::jlimit (static_cast<int> (i->lo), static_cast<int> (i->hi), static_cast<int> (x))); break;
                case Kind::Real: p.values.set (prop.name, juce::jlimit (i->lo, i->hi, static_cast<double> (x))); break;
                case Kind::Text: p.values.set (prop.name, x.toString()); break;
            }
        }
    out = std::move (p);
    return true;
}

juce::StringArray ListeningProfiles::list()
{
    juce::StringArray names;
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.mlp"))
    {
        ListeningProfile p;
        juce::String e;
        if (fromVar (juce::JSON::parse (f.loadFileAsString()), p, e)) names.add (p.name);
    }
    names.sortNatural();
    return names;
}

juce::String ListeningProfiles::save (const ListeningProfile& p)
{
    if (p.name.trim().isEmpty()) return pl ("Podaj nazwę profilu.");
    if (findFactory (p.name.trim()) != nullptr) return pl ("Ta nazwa należy do presetu fabrycznego - wybierz inną.");
    const auto dir = folder();
    dir.createDirectory();
    auto copy = p;
    copy.name = p.name.trim();
    copy.factory = false;
    const auto f = dir.getChildFile (CorrectionProfiles::safeName (copy.name) + ".mlp");
    if (! f.replaceWithText (juce::JSON::toString (toVar (copy), false)))
        return pl ("Nie udało się zapisać pliku: ") + f.getFullPathName();
    return {};
}

bool ListeningProfiles::load (const juce::String& name, ListeningProfile& out, juce::String& error)
{
    if (const auto* f = findFactory (name)) { out = *f; return true; }
    const auto file = folder().getChildFile (CorrectionProfiles::safeName (name) + ".mlp");
    if (! file.existsAsFile())
    {
        error = pl ("Nie ma profilu odsłuchu: ") + name;
        return false;
    }
    return fromVar (juce::JSON::parse (file.loadFileAsString()), out, error);
}

bool ListeningProfiles::remove (const juce::String& name)
{
    if (findFactory (name) != nullptr) return false;
    return folder().getChildFile (CorrectionProfiles::safeName (name) + ".mlp").deleteFile();
}

juce::String ListeningProfiles::exportTo (const ListeningProfile& p, const juce::File& file)
{
    if (! file.replaceWithText (juce::JSON::toString (toVar (p), false)))
        return pl ("Nie udało się zapisać pliku: ") + file.getFullPathName();
    return {};
}

bool ListeningProfiles::importFrom (const juce::File& file, ListeningProfile& out, juce::String& error)
{
    if (! file.existsAsFile() || file.getSize() > 1 << 20)
    {
        error = pl ("Nie można odczytać pliku: ") + file.getFileName();
        return false;
    }
    if (! fromVar (juce::JSON::parse (file.loadFileAsString()), out, error)) return false;
    if (findFactory (out.name) != nullptr) out.name << pl (" (import)");
    return true;
}

} // namespace mateo
