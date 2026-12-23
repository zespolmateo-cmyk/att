// Mateo Engineering Studio Pro - meters that read the real audio signal
// VU (analog needle, backlit), oscilloscope, spectrum analyser, vectorscope + correlation,
// rail voltmeter, device rack panels with activity LEDs.
#pragma once

#include "Theme.h"
#include "Render3D.h"
#include "../Lang.h"
#include "../../Core/Engine/AnalogEngine.h"

#include <array>
#include <deque>
#include <vector>
#include <functional>

namespace mateo::gui
{

class ThemedComponent : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setTheme (const Theme& t) { th = t; themeChanged(); repaint(); }
    void setLed (juce::Colour c) { led = c; repaint(); }
    virtual void themeChanged() {}
    virtual void tick (engine::AnalogEngine&) {}
    void paintOverChildren (juce::Graphics& g) override;   // glass over display windows

protected:
    // display window (bezel, recessed dark glass); the glass reflection is added after paint()
    void drawScreen (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title);
    Theme th = makeTheme (0, {});
    juce::Colour led { 0xff39ff7a };
    std::vector<juce::Rectangle<float>> glassAreas;
};

//==============================================================================
// analog needle meter: recessed face behind glass, lamp backlight, needle shadow, hood, peak LED
struct MeterScale
{
    std::vector<float> majors, minors;
    std::function<float (float)> pos;        // value -> deflection 0..1
    std::function<juce::String (float)> label;
    float redFrom = 2.0f, redTo = 2.0f;      // deflection range of the red band
    juce::String big, brand, unit;
    bool percentScale = false;
};
void drawAnalogMeter (juce::Graphics& g, juce::Rectangle<float> r, const Theme& th, juce::Colour lamp, float deflection, bool peakLed,
                      const MeterScale& sc, const juce::String& corner);
const MeterScale& vuScale();

// needle ballistics: second-order movement (VU: 99 % in 300 ms, ~1 % overshoot)
struct NeedlePhysics
{
    float pos = 0.0f, vel = 0.0f, omega = 13.5f, zeta = 0.78f;
    void step (float target, float dt);
};

//==============================================================================
class VuMeter : public ThemedComponent
{
public:
    explicit VuMeter (int channel) : ch (channel) {}
    void setCalibration (double dbu) { calibration = dbu; }
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
    std::function<void()> onClick;   // click the meter bridge to change its backlight colour
    void tick (engine::AnalogEngine& e) override;
    void paint (juce::Graphics&) override;

private:
    int ch = 0;
    double calibration = 18.0;
    NeedlePhysics needle;
    float peakDb = -60.0f;
    int peakHold = 0;
};

//==============================================================================
// stereo LED peak ladder behind smoked glass (input or output)
class LedMeter : public ThemedComponent
{
public:
    explicit LedMeter (bool inputSide) : input (inputSide) {}
    void tick (engine::AnalogEngine& e) override;
    void paint (juce::Graphics&) override;

private:
    bool input = true;
    float level[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f };
    int holdTicks[2] {};
    bool clip[2] {};
};

//==============================================================================
class Oscilloscope : public ThemedComponent
{
public:
    void tick (engine::AnalogEngine& e) override;
    void paint (juce::Graphics&) override;

private:
    std::vector<float> l = std::vector<float> (4096), r = std::vector<float> (4096);
    int trigger = 0;
};

//==============================================================================
class SpectrumAnalyser : public ThemedComponent
{
public:
    SpectrumAnalyser();
    void setSampleRate (double sr) { fs = sr; }
    void tick (engine::AnalogEngine& e) override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int kSize = 4096;
    double fs = 48000.0;
    std::vector<float> tmpL = std::vector<float> (kSize), tmpR = std::vector<float> (kSize);
    std::vector<double> window;
    std::vector<float> smooth, peak;
};

//==============================================================================
class Vectorscope : public ThemedComponent
{
public:
    void tick (engine::AnalogEngine& e) override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Image trail;
    std::vector<float> l = std::vector<float> (2048), r = std::vector<float> (2048);
    float corr = 1.0f, monoLoss = 0.0f;
};

//==============================================================================
// one rack device: a stage of the analog chain (or the power supply)
class DevicePanel : public ThemedComponent
{
public:
    static constexpr int kSupplyIndex = engine::kChainPositions;   // LED colour slot of the supply
    static constexpr int kMeterIndex = engine::kChainPositions + 1; // LED colour slot of the meter bridge
    DevicePanel (int index, bool isSupply) : idx (index), supply (isSupply) {}
    void tick (engine::AnalogEngine& e) override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onColourClick;
    bool isActiveDevice() const noexcept { return active; }

private:
    int idx = 0;
    bool supply = false;
    bool active = false;
    juce::String title, subtitle;
    float activity = 0.0f, tempC = 25.0f, cpuUs = 0.0f, flux = 0.0f;
    float railV = 0.0f, railNom = 1.0f, ripple = 0.0f, current = 0.0f, grDb = 0.0f;
    float rails[3] {}, railsNom[3] {};
    bool railsUsed[3] {};
    int bus = 0;
    bool comp = false;
    float blink = 0.0f;
};

//==============================================================================
// rolling history plot for the Environment page (Signal History)
class HistoryPlot : public ThemedComponent
{
public:
    struct Trace { juce::String name; juce::Colour colour; float lo, hi; std::deque<float> data; };
    void addTrace (const juce::String& n, juce::Colour c, float lo, float hi) { traces.push_back ({ n, c, lo, hi, {} }); }
    void push (int trace, float v);
    void paint (juce::Graphics&) override;

private:
    std::vector<Trace> traces;
    static constexpr size_t kLen = 300;
};

} // namespace mateo::gui
