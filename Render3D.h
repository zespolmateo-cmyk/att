// Mateo Engineering Studio Pro - Etap 5: photo-real rendering of hardware parts
// * 3D knobs ray-shaded per pixel (machined aluminium, bakelite with a skirt, black glass, anodised),
//   with knurling / flutes, spun-metal anisotropic highlights, studio environment reflections and a
//   soft contact shadow; every knob caches its last image, so a knob is shaded only when it turns
// * procedural textures: brushed metal, painted steel, walnut, meter paper
// * hardware details: screws, recessed wells, glass covers, LEDs with bloom, engraved lettering
#pragma once

#include "Theme.h"

namespace mateo::gui::render
{

enum class KnobStyle { Bakelite = 0, Machined, BlackGlass, Anodized };

struct KnobLook
{
    KnobStyle style = KnobStyle::Machined;
    juce::Colour body { 0xffc8cacd }, cap { 0xffd8dade }, accent { 0xffff8a1f };
    bool operator== (const KnobLook& o) const noexcept { return style == o.style && body == o.body && cap == o.cap && accent == o.accent; }
};

KnobLook knobLookFor (const Theme& t, juce::Colour accent);

// knob image (ARGB, premultiplied) of px x px pixels; angle in radians, 0 = 12 o'clock, clockwise
juce::Image renderKnob (const KnobLook& look, int px, float angle);

// textures (cached by size / colour / seed)
juce::Image brushedMetal (int w, int h, juce::Colour base, int seed, bool vertical = false);
juce::Image paintedSteel (int w, int h, juce::Colour base, int seed);
juce::Image walnut (int w, int h, juce::Colour light, juce::Colour dark, int seed);
juce::Image meterPaper (int w, int h, juce::Colour base, int seed);

// faceplate: textured plate with bevelled edges, optional screws in the corners
void drawFaceplate (juce::Graphics& g, juce::Rectangle<float> r, const Theme& t, int seed, bool screws = true, float radius = 5.0f, bool metalOverride = false);
void drawScrew (juce::Graphics& g, juce::Point<float> c, float radius, float slotAngle, bool phillips = true);
void drawRecess (juce::Graphics& g, juce::Rectangle<float> r, float radius, float depth = 6.0f);   // dark well with inner shadow
void drawBezel (juce::Graphics& g, juce::Rectangle<float> r, float radius, float width, juce::Colour metal);
void drawGlass (juce::Graphics& g, juce::Rectangle<float> r, float radius, float strength = 1.0f);
void drawLed (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour colour, float level);   // level 0 = off
void drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, juce::Font f, juce::Colour ink,
                   bool darkPlate, juce::Justification j = juce::Justification::centred);
void drawGlowText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, juce::Font f, juce::Colour c,
                   juce::Justification j = juce::Justification::centredLeft, float glow = 1.0f);
// complete display window: bezel + recessed dark glass + reflection; returns the inner area
juce::Rectangle<float> drawDisplayWindow (juce::Graphics& g, juce::Rectangle<float> r, const Theme& t, juce::Colour tint);
void finishDisplayWindow (juce::Graphics& g, juce::Rectangle<float> inner);   // glass reflection on top

} // namespace mateo::gui::render
