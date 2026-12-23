// M∞ Mateo Infinity Pro - headphone profiles on disk (etap M7): %APPDATA%\Mateo\Sluchawki\<name>.mhp (JSON).
// Imported from an Equalizer APO / AutoEQ "ParametricEQ.txt" or an AutoEQ results CSV; every instance
// lists and reads them. A profile is checked completely before it reaches the audio thread.
#pragma once

#include "../Core/Headphone/HeadphoneProfile.h"

#include <juce_core/juce_core.h>

namespace mateo
{

class HeadphoneProfiles
{
public:
    static juce::File folder();
    static void useFolderForTesting (const juce::File& f);
    static juce::StringArray list();
    static juce::String save (const headphone::HeadphoneProfile& p);            // error, empty when fine
    static bool load (const juce::String& name, headphone::HeadphoneProfile& out, juce::String& error);
    // .txt: Equalizer APO / AutoEQ ParametricEQ; .csv: AutoEQ results (fitted here). Name from the file.
    static bool importFile (const juce::File& f, headphone::HeadphoneProfile& out, juce::String& error);
    static juce::var toVar (const headphone::HeadphoneProfile& p);
    static bool fromVar (const juce::var& v, headphone::HeadphoneProfile& out, juce::String& error);
};

} // namespace mateo
