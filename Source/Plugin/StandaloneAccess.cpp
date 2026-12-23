// M∞ Mateo Infinity Pro - Standalone device access
#include "StandaloneAccess.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_processors/juce_audio_processors.h>
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_gui_basics/juce_gui_basics.h>
 #include <juce_gui_extra/juce_gui_extra.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace mateo::standalone
{

juce::AudioDeviceManager* deviceManager()
{
   #if JucePlugin_Build_Standalone
    if (auto* h = juce::StandalonePluginHolder::getInstance()) return &h->deviceManager;
   #endif
    return nullptr;
}

juce::Value* muteInputValue()
{
   #if JucePlugin_Build_Standalone
    if (auto* h = juce::StandalonePluginHolder::getInstance()) return &h->getMuteInputValue();
   #endif
    return nullptr;
}

} // namespace mateo::standalone
