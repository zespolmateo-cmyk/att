// M∞ Mateo Infinity Pro - correction profiles on disk (etap M5): %APPDATA%\Mateo\Profile\<name>.mcorr
// (JSON). The Standalone program writes them after a measurement; every instance (also inside a DAW)
// lists and reads them. A file is checked completely before it can reach the audio thread.
#pragma once

#include "../Core/Monitor/RoomCorrection.h"

#include <juce_core/juce_core.h>

namespace mateo
{

class CorrectionProfiles
{
public:
    static juce::File folder();
    static void useFolderForTesting (const juce::File& f);
    static juce::StringArray list();                                     // names, sorted
    static juce::String save (const monitor::CorrectionProfile& p);     // error, empty when fine
    static bool load (const juce::String& name, monitor::CorrectionProfile& out, juce::String& error);
    static juce::var toVar (const monitor::CorrectionProfile& p);
    static bool fromVar (const juce::var& v, monitor::CorrectionProfile& out, juce::String& error);
    static juce::String safeName (const juce::String& name);            // usable as a file name
};

} // namespace mateo
