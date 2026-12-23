// M∞ Mateo Infinity Pro - access to the audio device of the Standalone program (nullptr in a DAW)
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_data_structures/juce_data_structures.h>

namespace mateo::standalone
{
juce::AudioDeviceManager* deviceManager();
juce::Value* muteInputValue();     // the Standalone's "mute audio input" switch (feedback protection)
}
