// Mateo Engineering Studio Pro - hardware look (Etap 5: photo-real knobs, keycaps, toggles, LCDs)
#include "MateoLookAndFeel.h"

namespace mateo::gui
{

using namespace juce;

namespace
{
    Colour keycapColour (const Theme& t)
    {
        if (t.neon) return Colour (0xff1d1a33);
        if (t.name == "Modern") return Colour (0xffd5d8dc);
        if (t.name == "Dark") return Colour (0xff2a2c31);
        if (t.name == "Custom") return t.panel.darker (0.35f);
        return Colour (0xff2e2925);
    }

    Colour lcdColour (const Theme& t)
    {
        if (t.neon) return Colour (0xff35f6ff);
        if (t.name == "Modern") return Colour (0xff7fd3ff);
        if (t.name == "Dark") return Colour (0xffffa53d);
        if (t.name == "Custom") return t.accent.brighter (0.4f);
        return Colour (0xffffc46a);
    }

    float physicalScale (Graphics& g)
    {
        return jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    }
}

MateoLookAndFeel::MateoLookAndFeel()
{
    setTheme (makeTheme (0, {}));
}

void MateoLookAndFeel::setTheme (const Theme& t)
{
    th = t;
    const auto lcd = lcdColour (t);
    setColour (ResizableWindow::backgroundColourId, t.background);
    setColour (Label::textColourId, t.text);
    setColour (ComboBox::backgroundColourId, t.screen);
    setColour (ComboBox::textColourId, lcd);
    setColour (ComboBox::outlineColourId, t.panelEdge);
    setColour (ComboBox::arrowColourId, lcd);
    setColour (PopupMenu::backgroundColourId, Colour (0xff15161a));
    setColour (PopupMenu::textColourId, Colours::white.withAlpha (0.9f));
    setColour (PopupMenu::highlightedBackgroundColourId, t.accent.withAlpha (0.7f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, lcd);
    setColour (TextButton::buttonColourId, keycapColour (t));
    setColour (TextButton::buttonOnColourId, t.accent);
    setColour (TextButton::textColourOffId, t.text);
    setColour (TextButton::textColourOnId, Colours::black);
    setColour (TextEditor::backgroundColourId, t.screen);
    setColour (TextEditor::textColourId, Colour (0xffd2f5d6));
    setColour (TextEditor::highlightColourId, t.accent.withAlpha (0.4f));
    setColour (TextEditor::outlineColourId, t.panelEdge);
    setColour (TextEditor::focusedOutlineColourId, t.accent);
    setColour (CaretComponent::caretColourId, t.accent);
    setColour (ScrollBar::thumbColourId, t.accent.withAlpha (0.6f));
    setColour (ToggleButton::textColourId, t.text);
    setColour (ToggleButton::tickColourId, t.accent2);
    setColour (Slider::textBoxTextColourId, lcd);
    setColour (Slider::textBoxBackgroundColourId, t.screen);
    setColour (Slider::textBoxOutlineColourId, Colours::black.withAlpha (0.6f));
    setColour (TabbedComponent::backgroundColourId, Colours::transparentBlack);
    setColour (TabbedComponent::outlineColourId, Colours::transparentBlack);
    setColour (ProgressBar::foregroundColourId, t.accent);
    setColour (ProgressBar::backgroundColourId, t.screen);
    setColour (TooltipWindow::backgroundColourId, Colour (0xf0141518));
    setColour (TooltipWindow::textColourId, Colours::white);
    setColour (TooltipWindow::outlineColourId, t.accent.withAlpha (0.6f));
}

//==============================================================================
void MateoLookAndFeel::drawKnob (Graphics& g, Rectangle<float> r, float pos, float start, float end, Colour ring, const Theme& t, bool enabled)
{
    const float size = jmin (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const bool collar = size >= 46.0f;
    const float angle = start + jlimit (0.0f, 1.0f, pos) * (end - start);

    if (collar)
    {
        // dark well with the LED collar
        const float rc = size * 0.455f;
        const float ledR = jmax (1.25f, size * 0.021f);
        Path well;
        well.addCentredArc (c.x, c.y, rc, rc, 0.0f, start - 0.12f, end + 0.12f, true);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.strokePath (well, PathStrokeType (ledR * 3.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white.withAlpha (t.neon ? 0.05f : 0.10f));
        Path lip;
        lip.addCentredArc (c.x, c.y + 0.8f, rc + ledR * 1.8f, rc + ledR * 1.8f, 0.0f, start - 0.12f, end + 0.12f, true);
        g.strokePath (lip, PathStrokeType (0.8f));
        const int n = 25;
        for (int i = 0; i < n; ++i)
        {
            const float f = static_cast<float> (i) / (n - 1);
            const float a = start + f * (end - start);
            const Point<float> p (c.x + rc * std::sin (a), c.y - rc * std::cos (a));
            float lvl = 0.0f;
            if (enabled)
            {
                const float edge = pos * (n - 1) - i;
                lvl = edge >= 0.0f ? 1.0f : jmax (0.0f, 1.0f + edge);
            }
            const Colour col = ring.withRotatedHue (-0.04f * (1.0f - f));
            render::drawLed (g, p, ledR, col, lvl * (0.55f + 0.45f * f));
        }
    }
    else
    {
        Path arc;
        const float rc = size * 0.47f;
        arc.addCentredArc (c.x, c.y, rc, rc, 0.0f, start, end, true);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.strokePath (arc, PathStrokeType (2.2f));
        if (enabled)
        {
            Path v;
            v.addCentredArc (c.x, c.y, rc, rc, 0.0f, start, angle, true);
            g.setColour (ring);
            g.strokePath (v, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

    const float kd = size * (collar ? 0.73f : 0.86f);
    const float imgSize = kd / 0.8f;
    const float sc = physicalScale (g);
    float a = std::fmod (angle, MathConstants<float>::twoPi);
    if (a < 0.0f) a += MathConstants<float>::twoPi;
    const auto img = render::renderKnob (render::knobLookFor (t, ring), roundToInt (imgSize * sc), a);
    Graphics::ScopedSaveState ss (g);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.setOpacity (enabled ? 1.0f : 0.55f);
    g.drawImage (img, Rectangle<float> (imgSize, imgSize).withCentre (c));
}

void MateoLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s)
{
    drawKnob (g, Rectangle<float> (static_cast<float> (x), static_cast<float> (y), static_cast<float> (w), static_cast<float> (h)),
              pos, start, end, s.findColour (Slider::rotarySliderFillColourId), th, s.isEnabled());
}

void MateoLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle style, Slider& s)
{
    const bool horiz = style == Slider::LinearHorizontal || style == Slider::LinearBar;
    auto r = Rectangle<float> (static_cast<float> (x), static_cast<float> (y), static_cast<float> (w), static_cast<float> (h));
    auto col = s.findColour (Slider::rotarySliderFillColourId);
    if (col == Colour()) col = th.accent;
    const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;

    // scale ticks
    g.setColour ((darkPlate ? Colours::white : Colours::black).withAlpha (0.35f));
    for (int i = 0; i <= 10; ++i)
    {
        const float f = i / 10.0f;
        if (horiz)
        {
            const float xx = r.getX() + 7.0f + f * (r.getWidth() - 14.0f);
            g.drawLine (xx, r.getY() + 1.0f, xx, r.getY() + (i % 5 == 0 ? 5.0f : 3.0f), 1.0f);
        }
        else
        {
            const float yy = r.getY() + 7.0f + f * (r.getHeight() - 14.0f);
            g.drawLine (r.getX() + 1.0f, yy, r.getX() + (i % 5 == 0 ? 6.0f : 4.0f), yy, 1.0f);
        }
    }
    // groove
    auto slot = horiz ? r.withSizeKeepingCentre (r.getWidth() - 6.0f, 6.0f) : r.withSizeKeepingCentre (6.0f, r.getHeight() - 6.0f);
    g.setColour (Colour (0xff050506));
    g.fillRoundedRectangle (slot, 3.0f);
    render::drawRecess (g, slot, 3.0f, 3.0f);
    auto lit = horiz ? slot.withRight (pos).reduced (1.0f, 1.5f) : slot.withTop (pos).reduced (1.5f, 1.0f);
    if (s.isEnabled() && lit.getWidth() > 0 && lit.getHeight() > 0)
    {
        g.setColour (col.withAlpha (0.25f));
        g.fillRoundedRectangle (lit.expanded (2.0f), 3.0f);
        ColourGradient lg (col.darker (0.3f), slot.getX(), slot.getY(), col.brighter (0.5f), horiz ? pos : slot.getX(), horiz ? slot.getY() : pos, false);
        g.setGradientFill (lg);
        g.fillRoundedRectangle (lit, 2.0f);
    }
    // fader cap
    const float capLong = 14.0f, capShort = (horiz ? r.getHeight() : r.getWidth()) * 0.86f;
    auto cap = horiz ? Rectangle<float> (capLong, capShort).withCentre ({ pos, r.getCentreY() })
                     : Rectangle<float> (capShort, capLong).withCentre ({ r.getCentreX(), pos });
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (cap.translated (1.5f, 2.5f).expanded (1.0f), 3.0f);
    const Colour metal = th.neon ? Colour (0xff3a3650) : Colour (0xffb9bec4);
    ColourGradient cg (metal.brighter (0.5f), cap.getX(), cap.getY(), metal.darker (0.6f), horiz ? cap.getRight() : cap.getX(), horiz ? cap.getY() : cap.getBottom(), false);
    cg.addColour (0.5, metal.brighter (0.1f));
    g.setGradientFill (cg);
    g.fillRoundedRectangle (cap, 2.5f);
    g.setColour (Colours::black.withAlpha (0.35f));
    for (int k = -2; k <= 2; ++k)
    {
        if (k == 0) continue;
        if (horiz) g.drawLine (cap.getCentreX() + k * 2.6f, cap.getY() + 3.0f, cap.getCentreX() + k * 2.6f, cap.getBottom() - 3.0f, 0.8f);
        else       g.drawLine (cap.getX() + 3.0f, cap.getCentreY() + k * 2.6f, cap.getRight() - 3.0f, cap.getCentreY() + k * 2.6f, 0.8f);
    }
    g.setColour (col.brighter (0.3f));
    if (horiz) g.fillRect (cap.withSizeKeepingCentre (1.8f, cap.getHeight() - 5.0f));
    else       g.fillRect (cap.withSizeKeepingCentre (cap.getWidth() - 5.0f, 1.8f));
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (cap, 2.5f, 0.8f);
}

//==============================================================================
void MateoLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f, 2.0f);
    const bool on = b.getToggleState();
    const bool toggles = b.getClickingTogglesState() || on;
    const auto led = b.findColour (TextButton::buttonOnColourId);
    const Colour capCol = b.findColour (TextButton::buttonColourId);
    const float rad = jmin (5.0f, r.getHeight() * 0.25f);

    // hole in the panel
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.expanded (1.5f), rad + 1.5f);
    g.setColour (Colours::white.withAlpha (th.neon ? 0.04f : 0.14f));
    g.drawLine (r.getX() + rad, r.getBottom() + 1.4f, r.getRight() - rad, r.getBottom() + 1.4f, 0.8f);

    const bool pressed = down || on;
    const float thick = pressed ? 1.0f : 3.0f;
    auto side = r;
    auto face = r.withTrimmedBottom (thick);
    if (pressed) { side = side.withTrimmedTop (2.0f); face = face.translated (0.0f, 2.0f); }

    if (on)
    {
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (led.withAlpha (0.07f * (5 - i)));
            g.fillRoundedRectangle (face.expanded (i * 2.2f), rad + i * 2.2f);
        }
    }
    g.setColour (on ? led.darker (0.7f) : capCol.darker (0.75f));
    g.fillRoundedRectangle (side, rad);

    if (on)
    {
        ColourGradient lit (led.brighter (0.7f), face.getCentreX(), face.getCentreY() - face.getHeight() * 0.1f, led.darker (0.25f), face.getX(), face.getBottom(), true);
        g.setGradientFill (lit);
    }
    else if (toggles)
    {
        const Colour lens = capCol.interpolatedWith (led, 0.18f);
        ColourGradient grad (lens.brighter (0.25f), face.getX(), face.getY(), lens.darker (0.35f), face.getX(), face.getBottom(), false);
        g.setGradientFill (grad);
    }
    else
    {
        ColourGradient grad (capCol.brighter (0.3f), face.getX(), face.getY(), capCol.darker (0.25f), face.getX(), face.getBottom(), false);
        g.setGradientFill (grad);
    }
    g.fillRoundedRectangle (face, rad);
    if (highlighted && ! on)
    {
        g.setColour (Colours::white.withAlpha (0.07f));
        g.fillRoundedRectangle (face, rad);
    }
    // top highlight and edge
    g.setColour (Colours::white.withAlpha (on ? 0.55f : 0.28f));
    g.drawLine (face.getX() + rad, face.getY() + 1.0f, face.getRight() - rad, face.getY() + 1.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawRoundedRectangle (side, rad, 0.9f);
}

void MateoLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (5.0f, 2.0f);
    const bool on = b.getToggleState();
    if (down || on) r = r.translated (0.0f, 1.5f);
    r = r.withTrimmedBottom (2.0f);
    const Colour capCol = b.findColour (TextButton::buttonColourId);
    const bool lightCap = capCol.getPerceivedBrightness() > 0.55f;
    const auto f = getTextButtonFont (b, b.getHeight());
    if (on)
    {
        g.setFont (f);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawFittedText (b.getButtonText(), r.translated (0.0f, 0.8f).toNearestInt(), Justification::centred, 1, 0.7f);
        g.setColour (Colours::white);
        g.drawFittedText (b.getButtonText(), r.toNearestInt(), Justification::centred, 1, 0.7f);
        return;
    }
    g.setFont (f);
    g.setColour (lightCap ? Colours::white.withAlpha (0.6f) : Colours::black.withAlpha (0.8f));
    g.drawFittedText (b.getButtonText(), r.translated (0.0f, lightCap ? 0.8f : -0.8f).toNearestInt(), Justification::centred, 1, 0.7f);
    g.setColour (lightCap ? Colour (0xff1c1f24) : Colours::white.withAlpha (b.isEnabled() ? 0.88f : 0.4f));
    g.drawFittedText (b.getButtonText(), r.toNearestInt(), Justification::centred, 1, 0.7f);
}

void MateoLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const auto led = b.findColour (ToggleButton::tickColourId);
    render::drawLed (g, { r.getX() + 6.0f, r.getCentreY() }, 3.2f, led, on ? 1.0f : 0.0f);

    // chrome bat toggle in a hex nut
    const Point<float> c (r.getX() + 23.0f, r.getCentreY());
    Path nut;
    for (int i = 0; i < 6; ++i)
    {
        const float a = MathConstants<float>::pi / 6.0f + i * MathConstants<float>::pi / 3.0f;
        const Point<float> p (c.x + 7.5f * std::cos (a), c.y + 7.5f * std::sin (a));
        if (i == 0) nut.startNewSubPath (p); else nut.lineTo (p);
    }
    nut.closeSubPath();
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillPath (nut, AffineTransform::translation (0.8f, 1.5f));
    ColourGradient ng (Colour (0xfff4f5f6), c.x - 6.0f, c.y - 6.0f, Colour (0xff60656c), c.x + 6.0f, c.y + 7.0f, false);
    g.setGradientFill (ng);
    g.fillPath (nut);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.strokePath (nut, PathStrokeType (0.7f));
    g.setColour (Colour (0xff17181a));
    g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre (c));

    const float dir = on ? -1.0f : 1.0f;
    const Point<float> tip (c.x + 1.5f, c.y + dir * 10.0f);
    Path lever;
    lever.startNewSubPath (c.x - 2.3f, c.y);
    lever.lineTo (c.x + 2.3f, c.y);
    lever.lineTo (tip.x + 1.3f, tip.y);
    lever.lineTo (tip.x - 1.3f, tip.y);
    lever.closeSubPath();
    g.setColour (Colours::black.withAlpha (0.4f));
    g.fillPath (lever, AffineTransform::translation (2.0f, 2.5f));
    ColourGradient lg (Colour (0xff6d737a), c.x - 2.5f, c.y, Colour (0xff5b6067), c.x + 2.5f, c.y, false);
    lg.addColour (0.35, Colours::white);
    g.setGradientFill (lg);
    g.fillPath (lever);
    ColourGradient ball (Colours::white, tip.x - 1.2f, tip.y - 1.5f, Colour (0xff50555b), tip.x + 2.5f, tip.y + 2.5f, true);
    g.setGradientFill (ball);
    g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre (tip));

    g.setColour (b.findColour (ToggleButton::textColourId).withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.setFont (mfont (11.5f, true));
    g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedLeft (36), Justification::centredLeft, 2, 0.8f);
}

//==============================================================================
void MateoLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, static_cast<float> (w), static_cast<float> (h)).reduced (1.0f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r, 4.0f);
    auto glass = r.reduced (2.0f);
    const auto lcd = box.findColour (ComboBox::textColourId);
    ColourGradient gg (th.screen.interpolatedWith (lcd, 0.07f).brighter (0.05f), glass.getX(), glass.getY(), th.screen.darker (0.5f), glass.getX(), glass.getBottom(), false);
    g.setGradientFill (gg);
    g.fillRoundedRectangle (glass, 3.0f);
    render::drawRecess (g, glass, 3.0f, 4.0f);
    // arrow key on the right
    auto key = glass.removeFromRight (18.0f);
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawLine (key.getX(), key.getY() + 3.0f, key.getX(), key.getBottom() - 3.0f, 1.0f);
    Path arrow;
    const float ax = key.getCentreX(), ay = key.getCentreY();
    arrow.addTriangle (ax - 3.5f, ay - 1.5f, ax + 3.5f, ay - 1.5f, ax, ay + 3.0f);
    g.setColour (lcd.withAlpha (0.25f));
    g.fillPath (arrow, AffineTransform::translation (0.0f, 0.0f).scaled (1.0f));
    g.setColour (lcd.withAlpha (0.85f));
    g.fillPath (arrow);
    render::drawGlass (g, r.reduced (2.0f), 3.0f, 0.6f);
    g.setColour (Colours::white.withAlpha (th.neon ? 0.06f : 0.12f));
    g.drawRoundedRectangle (r.expanded (0.5f), 4.5f, 0.7f);
}

void MateoLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

//==============================================================================
void MateoLookAndFeel::drawTabbedButtonBarBackground (TabbedButtonBar& bar, Graphics& g)
{
    auto r = bar.getLocalBounds().toFloat().reduced (0.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r, 5.0f);
    render::drawRecess (g, r, 5.0f, 4.0f);
}

int MateoLookAndFeel::getTabButtonBestWidth (TabBarButton& b, int)
{
    // the measurement machine has longer names (and the stage of the parts still to come)
    if (static_cast<bool> (b.getTabbedButtonBar().getProperties().getWithDefault ("wide", false)))
        return b.getButtonText().contains (String::fromUTF8 ("·")) ? 172 : 150;
    return 112;
}

void MateoLookAndFeel::drawTabButton (TabBarButton& b, Graphics& g, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.5f, 3.5f);
    const bool front = b.isFrontTab();
    if (! b.isEnabled())
    {
        // a part of a later stage: a dark, unlit key with the stage number
        g.setColour (Colour (0xff141518));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        g.setFont (mfont (11.0f, true));
        g.setColour (Colours::white.withAlpha (0.3f));
        g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (6.0f).toNearestInt(), Justification::centred, 1, 0.7f);
        return;
    }
    const Colour cap = front ? th.accent : Colour (0xff24262b);
    if (front)
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (th.accent.withAlpha (0.08f * (4 - i)));
            g.fillRoundedRectangle (r.expanded (i * 2.0f), 5.0f + i * 2.0f);
        }
    auto face = r.withTrimmedBottom (front ? 1.0f : 2.5f);
    g.setColour (cap.darker (0.8f));
    g.fillRoundedRectangle (r, 4.0f);
    if (front)
    {
        ColourGradient lit (cap.brighter (0.6f), face.getCentreX(), face.getY() + 2.0f, cap.darker (0.35f), face.getX(), face.getBottom(), true);
        g.setGradientFill (lit);
    }
    else
    {
        ColourGradient grad (cap.brighter (over ? 0.5f : 0.3f), face.getX(), face.getY(), cap.darker (0.35f), face.getX(), face.getBottom(), false);
        g.setGradientFill (grad);
    }
    g.fillRoundedRectangle (face, 4.0f);
    g.setColour (Colours::white.withAlpha (front ? 0.5f : 0.18f));
    g.drawLine (face.getX() + 4.0f, face.getY() + 1.0f, face.getRight() - 4.0f, face.getY() + 1.0f, 1.0f);
    // small indicator LED
    render::drawLed (g, { face.getX() + 9.0f, face.getCentreY() }, 2.4f, front ? Colours::white : th.accent, front ? 0.9f : 0.0f);
    g.setFont (mfont (12.0f, true));
    auto tr = face.withTrimmedLeft (14.0f);
    if (front)
    {
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawFittedText (b.getButtonText(), tr.translated (0.0f, 0.8f).toNearestInt(), Justification::centred, 1, 0.7f);
        g.setColour (Colours::white);
    }
    else
    {
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawFittedText (b.getButtonText(), tr.translated (0.0f, -0.8f).toNearestInt(), Justification::centred, 1, 0.7f);
        g.setColour (over ? Colours::white : Colours::white.withAlpha (0.78f));
    }
    g.drawFittedText (b.getButtonText(), tr.toNearestInt(), Justification::centred, 1, 0.7f);
}

//==============================================================================
void MateoLookAndFeel::drawProgressBar (Graphics& g, ProgressBar&, int w, int h, double progress, const String& text)
{
    auto r = Rectangle<float> (0, 0, static_cast<float> (w), static_cast<float> (h));
    g.setColour (Colour (0xff050506));
    g.fillRoundedRectangle (r, 4.0f);
    render::drawRecess (g, r, 4.0f, 4.0f);
    const float seg = 7.0f, gap = 2.0f;
    const int n = jmax (1, static_cast<int> ((r.getWidth() - 8.0f) / (seg + gap)));
    const int lit = progress >= 0.0 && progress <= 1.0 ? static_cast<int> (std::round (progress * n)) : 0;
    for (int i = 0; i < n; ++i)
    {
        auto s = Rectangle<float> (r.getX() + 4.0f + i * (seg + gap), r.getY() + 4.0f, seg, r.getHeight() - 8.0f);
        const float f = static_cast<float> (i) / n;
        const Colour c = f < 0.6f ? th.accent2.interpolatedWith (th.accent, f / 0.6f) : th.accent.interpolatedWith (Colour (0xffff4a3a), (f - 0.6f) / 0.4f);
        if (i < lit)
        {
            g.setColour (c.withAlpha (0.3f));
            g.fillRoundedRectangle (s.expanded (1.5f), 2.0f);
            g.setColour (c.brighter (0.3f));
        }
        else g.setColour (c.withMultipliedBrightness (0.18f));
        g.fillRoundedRectangle (s, 1.5f);
    }
    render::drawGlass (g, r, 4.0f, 0.5f);
    if (text.isNotEmpty())
    {
        g.setFont (mfont (12.0f, true));
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawText (text, r.translated (0.0f, 1.0f), Justification::centred);
        g.setColour (Colours::white);
        g.drawText (text, r, Justification::centred);
    }
}

void MateoLookAndFeel::fillTextEditorBackground (Graphics& g, int w, int h, TextEditor& ed)
{
    auto r = Rectangle<float> (0, 0, static_cast<float> (w), static_cast<float> (h));
    const auto bg = ed.findColour (TextEditor::backgroundColourId);
    ColourGradient gg (bg.brighter (0.08f), r.getCentreX(), r.getY(), bg.darker (0.5f), r.getX(), r.getBottom(), false);
    g.setGradientFill (gg);
    g.fillRoundedRectangle (r, 4.0f);
}

void MateoLookAndFeel::drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& ed)
{
    auto r = Rectangle<float> (0, 0, static_cast<float> (w), static_cast<float> (h));
    render::drawRecess (g, r, 4.0f, 5.0f);
    g.setColour (ed.hasKeyboardFocus (true) ? th.accent.withAlpha (0.7f) : Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
}

void MateoLookAndFeel::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool)
{
    auto r = Rectangle<float> (static_cast<float> (x), static_cast<float> (y), static_cast<float> (w), static_cast<float> (h)).reduced (2.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r, 3.0f);
    auto t = vertical ? Rectangle<float> (r.getX(), static_cast<float> (thumbStart), r.getWidth(), static_cast<float> (thumbSize))
                      : Rectangle<float> (static_cast<float> (thumbStart), r.getY(), static_cast<float> (thumbSize), r.getHeight());
    g.setColour (th.accent.withAlpha (over ? 0.85f : 0.55f));
    g.fillRoundedRectangle (t.reduced (1.0f), 3.0f);
}

void MateoLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    ColourGradient gg (Colour (0xff22242a), 0, 0, Colour (0xff0f1013), 0, static_cast<float> (h), false);
    g.setGradientFill (gg);
    g.fillAll();
    g.setColour (th.accent.withAlpha (0.5f));
    g.drawRect (0, 0, w, h, 1);
}

} // namespace mateo::gui
