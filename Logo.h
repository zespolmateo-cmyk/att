// M∞ Mateo Infinity Pro - the logo: a chrome 3D "M" over an electric-blue infinity sign with an
// audio wave running through it, on a black glass badge. Drawn in code at any size.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace mateo::gui
{

void drawInfinityLogo (juce::Graphics& g, juce::Rectangle<float> r);
juce::Image renderInfinityIcon (int size);   // square PNG-ready image with transparent corners

} // namespace mateo::gui
