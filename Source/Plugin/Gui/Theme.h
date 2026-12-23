// Mateo Engineering Studio Pro - visual themes (Vintage, Modern, Neon, Dark, Custom)
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace mateo::gui
{

inline juce::Font mfont (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

struct Theme
{
    juce::String name;
    juce::Colour background, panel, panelEdge, faceplate, text, textDim;
    juce::Colour accent, accent2, knobBody, knobCap, meterBg, meterScale, screen, screenGrid;
    juce::Colour sideA, sideB;   // case cheeks (wood or metal)
    bool woodCase = true;
    bool neon = false;
};

inline const juce::StringArray& themeNames()
{
    static const juce::StringArray n { "Vintage", "Nowoczesny", "Neon", "Ciemny", juce::String::fromUTF8 ("Własny") };
    return n;
}

inline Theme makeTheme (int index, const juce::ValueTree& ui)
{
    using juce::Colour;
    Theme t;
    switch (index)
    {
        default:
        case 0: // Vintage: warm cream faceplates, walnut case, amber meters
            t.name = "Vintage";
            t.background = Colour (0xff2a1d14); t.panel = Colour (0xffd9ccb0); t.panelEdge = Colour (0xff8c7a5a);
            t.faceplate = Colour (0xffe8dcc0); t.text = Colour (0xff2b2116); t.textDim = Colour (0xff6d5d45);
            t.accent = Colour (0xffe8a33d); t.accent2 = Colour (0xffc2452d); t.knobBody = Colour (0xff3b3430); t.knobCap = Colour (0xffc9c4bb);
            t.meterBg = Colour (0xfff1dfae); t.meterScale = Colour (0xff3a2a14); t.screen = Colour (0xff15120c); t.screenGrid = Colour (0xff3b3220);
            t.sideA = Colour (0xff6b3f22); t.sideB = Colour (0xff3d2412); t.woodCase = true;
            break;
        case 1: // Modern mastering: brushed silver, blue accents, walnut case
            t.name = "Modern";
            t.background = Colour (0xff1b1e22); t.panel = Colour (0xffc7ccd2); t.panelEdge = Colour (0xff7c848e);
            t.faceplate = Colour (0xffdfe3e8); t.text = Colour (0xff15191e); t.textDim = Colour (0xff59616b);
            t.accent = Colour (0xff2f8cff); t.accent2 = Colour (0xff00d0a0); t.knobBody = Colour (0xff2a2d31); t.knobCap = Colour (0xffe6e8eb);
            t.meterBg = Colour (0xffeaf2ff); t.meterScale = Colour (0xff1c2a3c); t.screen = Colour (0xff0b0f14); t.screenGrid = Colour (0xff1d2a38);
            t.sideA = Colour (0xff70462a); t.sideB = Colour (0xff412616); t.woodCase = true;
            break;
        case 2: // Neon: black glass, saturated glowing colours
            t.name = "Neon";
            t.background = Colour (0xff07060c); t.panel = Colour (0xff121022); t.panelEdge = Colour (0xff3a2f7a);
            t.faceplate = Colour (0xff17142b); t.text = Colour (0xffeae6ff); t.textDim = Colour (0xff8b84b8);
            t.accent = Colour (0xffff2fd0); t.accent2 = Colour (0xff27f5ff); t.knobBody = Colour (0xff0e0c18); t.knobCap = Colour (0xff2a2545);
            t.meterBg = Colour (0xff0b0a16); t.meterScale = Colour (0xff9ef7ff); t.screen = Colour (0xff04030a); t.screenGrid = Colour (0xff1e1940);
            t.sideA = Colour (0xff1a1630); t.sideB = Colour (0xff0b0918); t.woodCase = false; t.neon = true;
            break;
        case 3: // Dark: black anodised panels, brushed metal
            t.name = "Dark";
            t.background = Colour (0xff0d0e10); t.panel = Colour (0xff1c1e22); t.panelEdge = Colour (0xff3a3e45);
            t.faceplate = Colour (0xff23262b); t.text = Colour (0xffe3e6ea); t.textDim = Colour (0xff8a9099);
            t.accent = Colour (0xffff8a1f); t.accent2 = Colour (0xff4ad86b); t.knobBody = Colour (0xff121315); t.knobCap = Colour (0xff9aa0a8);
            t.meterBg = Colour (0xff15171a); t.meterScale = Colour (0xffd8dde3); t.screen = Colour (0xff070809); t.screenGrid = Colour (0xff1e2226);
            t.sideA = Colour (0xff2b2e33); t.sideB = Colour (0xff121315); t.woodCase = false;
            break;
        case 4: // Custom: user colours on the Vintage structure
        {
            t = makeTheme (0, {});
            t.name = "Custom";
            auto col = [&ui] (const char* key, Colour def) { return ui.hasProperty (key) ? Colour::fromString (ui.getProperty (key).toString()) : def; };
            t.panel = col ("customPanel", Colour (0xff3a3f4a));
            t.faceplate = t.panel.brighter (0.15f);
            t.accent = col ("customAccent", Colour (0xff7cf06b));
            t.accent2 = t.accent.withRotatedHue (0.33f);
            t.text = t.panel.getPerceivedBrightness() > 0.5f ? Colour (0xff15151a) : Colour (0xfff0f0f4);
            t.textDim = t.text.withAlpha (0.6f);
            t.background = t.panel.darker (0.8f);
            t.panelEdge = t.panel.darker (0.4f);
            t.meterBg = t.panel.darker (0.6f);
            t.meterScale = t.accent.brighter (0.5f);
            t.woodCase = ! static_cast<bool> (ui.getProperty ("customMetal", false));
            if (! t.woodCase) { t.sideA = t.panel.darker (0.5f); t.sideB = t.panel.darker (0.9f); }
            break;
        }
    }
    return t;
}

// default LED / backlight colour of each device in the rack (user can change each one)
inline juce::Colour defaultLedColour (int device, const Theme& t)
{
    static const juce::uint32 palette[] = { 0xff39ff7a, 0xff38c8ff, 0xffffb02e, 0xffff4fa3, 0xffb07bff,
                                            0xff3dffe2, 0xffffe14a, 0xffff6a3d, 0xff8cff3a, 0xff5aa8ff };
    if (t.neon) return juce::Colour (palette[(device + 3) % 10]);
    return juce::Colour (palette[device % 10]);
}

inline juce::Colour ledColour (const juce::ValueTree& ui, int device, const Theme& t)
{
    const juce::String key = "led" + juce::String (device);
    if (ui.hasProperty (key))
        return juce::Colour::fromString (ui.getProperty (key).toString());
    return defaultLedColour (device, t);
}

// colourful rings for the 12 macro knobs
inline juce::Colour knobRingColour (int index, const Theme& t)
{
    const float hue = std::fmod (0.02f + index * 0.083f, 1.0f);
    const float sat = t.neon ? 1.0f : 0.75f;
    const float bri = t.neon ? 1.0f : 0.92f;
    return juce::Colour::fromHSV (hue, sat, bri, 1.0f);
}

} // namespace mateo::gui
