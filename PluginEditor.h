// M∞ Mateo Infinity Pro - editor
#pragma once

#include "PluginProcessor.h"
#include "Gui/MateoLookAndFeel.h"
#include "Gui/Pages.h"

class MateoEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MateoEditor (MateoProcessor&);
    ~MateoEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kBaseWidth = 1360;
    static constexpr int kBaseHeight = 940;

private:
    class Content;
    void timerCallback() override;
    void applyTheme (int index);
    void openColourPicker (int device, juce::Component* anchor);
    void openCustomThemeEditor();

    MateoProcessor& proc;
    mateo::gui::MateoLookAndFeel lnf;
    std::unique_ptr<Content> content;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MateoEditor)
};
