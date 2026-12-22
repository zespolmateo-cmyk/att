// M∞ Mateo Infinity Pro - listening profiles (etap M8): a whole set-up of MASZYNA POMIAROWA under one
// name - room correction and its profile, NAGRANIE / MIKS and the phase, bass management, the
// "Jak zabrzmi" preset, analog in the monitoring, headphones with their profile and the virtual control
// room. Saved in %APPDATA%\Mateo\Odsluch\<name>.mlp (JSON), shared by every instance and the Standalone
// program, exported and imported as files. Factory presets set only the switches they are about and
// leave the rest (e.g. which correction profile) as it is.
//
// The mode of an instance (MIX / MONITOR) is never part of a profile: it says where the instance sits
// in Cubase. Inside a DAW the headphone switch is kept for the same reason (the Phones instance and the
// speaker instance are different inserts); the Standalone program switches it.
#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace mateo
{

struct ListeningProfile
{
    juce::String name, description;     // description: factory presets (Polish)
    bool factory = false;
    juce::NamedValueSet values;         // only what the profile sets (keys: see ListeningProfiles::keys())
};

class ListeningProfiles
{
public:
    static juce::File folder();
    static void useFolderForTesting (const juce::File& f);
    static juce::StringArray list();                                   // user profiles, sorted
    static const std::vector<ListeningProfile>& factory();
    static const ListeningProfile* findFactory (const juce::String& name);
    static juce::String save (const ListeningProfile& p);             // error, empty when fine
    static bool load (const juce::String& name, ListeningProfile& out, juce::String& error);
    static bool remove (const juce::String& name);
    static juce::String exportTo (const ListeningProfile& p, const juce::File& file);   // error or empty
    static bool importFrom (const juce::File& file, ListeningProfile& out, juce::String& error);
    static juce::var toVar (const ListeningProfile& p);
    static bool fromVar (const juce::var& v, ListeningProfile& out, juce::String& error);

    // every key a profile may hold, with its Polish label
    static const juce::StringArray& keys();
    static juce::String label (const juce::Identifier& key);
    static juce::String valueText (const juce::Identifier& key, const juce::var& v);   // "WŁ.", "MIKS", "±30°" ...
};

} // namespace mateo
