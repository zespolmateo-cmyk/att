// Mateo Engineering Studio Pro - hardware look: 3D knobs with LED collars, illuminated keycaps,
// chrome bat toggles, recessed LCD windows, illuminated selector tabs, studio faders
#pragma once

#include "Theme.h"
#include "Render3D.h"

namespace mateo::gui
{

class MateoLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MateoLookAndFeel();
    void setTheme (const Theme& t);
    const Theme& theme() const noexcept { return th; }

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return mfont (12.5f, true); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return mfont (12.0f, true); }
    juce::Font getLabelFont (juce::Label&) override { return mfont (12.5f); }
    void drawTabButton (juce::TabBarButton&, juce::Graphics&, bool over, bool down) override;
    int getTabButtonBestWidth (juce::TabBarButton&, int) override;
    void drawTabbedButtonBarBackground (juce::TabbedButtonBar&, juce::Graphics&) override;
    void drawProgressBar (juce::Graphics&, juce::ProgressBar&, int w, int h, double progress, const juce::String& text) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;

    // a 3D knob with its LED collar; ring = LED colour
    static void drawKnob (juce::Graphics& g, juce::Rectangle<float> r, float pos, float start, float end, juce::Colour ring, const Theme& t, bool enabled);

private:
    Theme th;
};

} // namespace mateo::gui
