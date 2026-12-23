// Mateo Engineering Studio Pro - meters implementation
#include "Meters.h"
#include <iterator>
#include "../../Core/DSP/FFT.h"

namespace mateo::gui
{

using namespace juce;

void ThemedComponent::drawScreen (Graphics& g, Rectangle<float> r, const String& title)
{
    glassAreas.clear();
    const auto inner = render::drawDisplayWindow (g, r, th, led);
    glassAreas.push_back (inner);
    if (title.isNotEmpty())
        render::drawGlowText (g, title, inner.reduced (8.0f, 4.0f).withHeight (14.0f), mfont (11.0f, true), led, Justification::topLeft, 0.8f);
}

void ThemedComponent::paintOverChildren (Graphics& g)
{
    for (const auto& a : glassAreas) render::finishDisplayWindow (g, a);
}

//==============================================================================
void NeedlePhysics::step (float target, float dt)
{
    const int n = 12;
    const float h = dt / n;
    for (int i = 0; i < n; ++i)
    {
        const float acc = omega * omega * (target - pos) - 2.0f * zeta * omega * vel;
        vel += acc * h;
        pos += vel * h;
        // mechanical end stops
        if (pos < -0.03f) { pos = -0.03f; vel = std::abs (vel) * 0.2f; }
        if (pos > 1.10f) { pos = 1.10f; vel = -std::abs (vel) * 0.2f; }
    }
}

const MeterScale& vuScale()
{
    static const MeterScale s = []
    {
        MeterScale m;
        m.majors = { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 };
        m.minors = { -15, -9, -8, -6, -4, -0.5f, 0.5f, 1.5f, 2.5f };
        m.pos = [] (float db) { return (std::pow (10.0f, db / 20.0f) - 0.1f) / (std::pow (10.0f, 3.0f / 20.0f) - 0.1f); };
        m.label = [] (float v) { return v > 0.0f ? "+" + String (roundToInt (v)) : String (roundToInt (v)); };
        m.redFrom = m.pos (0.0f); m.redTo = 1.0f;
        m.big = "VU";
        m.brand = "MATEO  -  TYP 5-VU";
        m.percentScale = true;
        return m;
    }();
    return s;
}

void drawAnalogMeter (Graphics& g, Rectangle<float> r, const Theme& th, Colour lamp, float deflection, bool peakLed, const MeterScale& sc, const String& corner)
{
    const Colour bezelCol = th.neon ? Colour (0xff1c1930) : (th.name == "Modern" ? Colour (0xffa5abb2) : Colour (0xff201d1b));
    render::drawBezel (g, r, 8.0f, 6.0f, bezelCol);
    auto face = r.reduced (6.0f);
    {
        Path clip;
        clip.addRoundedRectangle (face, 4.0f);
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (clip);
        g.setOpacity (1.0f);
        g.drawImageAt (render::meterPaper (static_cast<int> (face.getWidth()) + 1, static_cast<int> (face.getHeight()) + 1, th.meterBg, 7),
                       static_cast<int> (face.getX()), static_cast<int> (face.getY()));
        // lamps behind the scale (two bulbs under the hood)
        const float lampAlpha = th.neon ? 0.55f : 0.30f;
        for (float fx : { 0.28f, 0.72f })
        {
            ColourGradient lampG (lamp.withAlpha (lampAlpha), face.getX() + face.getWidth() * fx, face.getBottom(),
                                  lamp.withAlpha (0.0f), face.getX() + face.getWidth() * fx, face.getY() - face.getHeight() * 0.1f, true);
            g.setGradientFill (lampG);
            g.fillRect (face);
        }
        ColourGradient vign (Colours::transparentBlack, face.getCentreX(), face.getCentreY() + face.getHeight() * 0.2f,
                             Colours::black.withAlpha (0.28f), face.getX(), face.getY(), true);
        g.setGradientFill (vign);
        g.fillRect (face);

        // scale geometry: arc apex at 30 % of the face, ends at 60 %, labels above the arc
        const float h = face.getHeight();
        const float halfSpan = jmin (face.getWidth() * 0.37f, h * 0.80f);
        const float sag = h * 0.30f;
        const float rA = (halfSpan * halfSpan + sag * sag) / (2.0f * sag);
        const float amax = std::asin (jlimit (0.1f, 0.99f, halfSpan / rA));
        const Point<float> pivot (face.getCentreX(), face.getY() + h * 0.30f + rA);
        auto ang = [amax] (float d) { return -amax + 2.0f * amax * d; };
        auto at = [&] (float a, float rad) { return Point<float> (pivot.x + rad * std::sin (a), pivot.y - rad * std::cos (a)); };
        const Colour ink = th.meterScale, red (0xffcf2a22);
        if (sc.redTo > sc.redFrom)
        {
            Path band;
            band.addCentredArc (pivot.x, pivot.y, rA * 1.022f, rA * 1.022f, 0.0f, ang (sc.redFrom), ang (sc.redTo), true);
            g.setColour (red);
            g.strokePath (band, PathStrokeType (rA * 0.045f));
        }
        Path arc;
        arc.addCentredArc (pivot.x, pivot.y, rA, rA, 0.0f, ang (0.0f), ang (jmin (1.0f, sc.redFrom)), true);
        g.setColour (ink);
        g.strokePath (arc, PathStrokeType (1.3f));
        if (sc.percentScale)
        {
            Path pa;
            pa.addCentredArc (pivot.x, pivot.y, rA * 0.93f, rA * 0.93f, 0.0f, ang (0.0f), ang (1.0f), true);
            g.setColour (ink.withAlpha (0.5f));
            g.strokePath (pa, PathStrokeType (0.8f));
            g.setFont (mfont (jlimit (6.5f, 8.0f, h * 0.05f), true));
            for (int pc = 20; pc <= 100; pc += 20)
            {
                const float d = (pc / 100.0f - 0.1f) / (1.4125f - 0.1f);
                const float a = ang (d);
                g.drawLine ({ at (a, rA * 0.93f), at (a, rA * 0.905f) }, 0.8f);
                g.drawText (String (pc), Rectangle<float> (20.0f, 9.0f).withCentre (at (a, rA * 0.865f)), Justification::centred);
            }
        }
        g.setFont (mfont (jlimit (8.5f, 12.0f, h * 0.078f), true));
        for (float v : sc.majors)
        {
            const float d = sc.pos (v);
            const float a = ang (d);
            g.setColour (d > sc.redFrom + 1e-3f ? red : ink);
            g.drawLine ({ at (a, rA), at (a, rA * 1.075f) }, 1.5f);
            g.drawText (sc.label (v), Rectangle<float> (30.0f, 13.0f).withCentre (at (a, rA * 1.15f)), Justification::centred);
        }
        for (float v : sc.minors)
        {
            const float d = sc.pos (v);
            const float a = ang (d);
            g.setColour (d > sc.redFrom + 1e-3f ? red : ink);
            g.drawLine ({ at (a, rA), at (a, rA * 1.04f) }, 1.0f);
        }
        g.setColour (ink);
        g.setFont (mfont (jlimit (12.0f, 24.0f, h * 0.17f), true));
        g.drawText (sc.big, face.withTrimmedTop (h * 0.47f).withHeight (h * 0.2f), Justification::centred);
        g.setFont (mfont (jlimit (6.5f, 9.0f, h * 0.055f), true));
        g.setColour (ink.withAlpha (0.6f));
        g.drawText (sc.brand, face.withTrimmedTop (h * 0.66f).withHeight (11.0f), Justification::centred);
        if (sc.unit.isNotEmpty()) g.drawText (sc.unit, face.reduced (8.0f, 5.0f), Justification::topLeft);
        g.setFont (mfont (11.0f, true));
        g.setColour (ink);
        g.drawText (corner, face.reduced (9.0f, 6.0f), Justification::bottomLeft);

        // needle with its shadow on the scale (the needle floats a few mm above the paper)
        const float a = ang (deflection);
        const Point<float> tip = at (a, rA * 1.06f);
        const Point<float> sh (3.0f, 4.5f);
        g.setColour (Colours::black.withAlpha (0.10f));
        g.drawLine ({ pivot + sh, tip + sh }, 4.0f);
        g.setColour (Colours::black.withAlpha (0.18f));
        g.drawLine ({ pivot + sh * 0.8f, tip + sh * 0.8f }, 1.6f);
        if (th.neon)
        {
            g.setColour (lamp.withAlpha (0.35f));
            g.drawLine ({ pivot, tip }, 5.0f);
            g.setColour (lamp.brighter (0.6f));
        }
        else g.setColour (Colour (0xff141210));
        g.drawLine ({ pivot, tip }, 1.7f);
        g.setColour (th.neon ? Colours::white : Colour (0xffb5201a));
        g.drawLine ({ at (a, rA * 0.88f), tip }, 1.7f);

        // hood over the pivot with the zero-adjust screw
        auto hood = Rectangle<float> (face.getWidth() * 0.34f, face.getHeight() * 0.30f).withCentre ({ face.getCentreX(), face.getBottom() + face.getHeight() * 0.03f });
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillEllipse (hood.translated (0.0f, -3.0f).expanded (3.0f));
        ColourGradient hg (Colour (0xff3a3633), hood.getCentreX(), hood.getY(), Colour (0xff0c0b0a), hood.getCentreX(), hood.getCentreY(), false);
        g.setGradientFill (hg);
        g.fillEllipse (hood);
        g.setColour (Colours::white.withAlpha (0.18f));
        Path rim;
        rim.addCentredArc (hood.getCentreX(), hood.getCentreY(), hood.getWidth() * 0.5f - 1.0f, hood.getHeight() * 0.5f - 1.0f, 0.0f, -1.2f, 1.2f, true);
        g.strokePath (rim, PathStrokeType (1.0f));
        render::drawScrew (g, { hood.getCentreX(), hood.getY() + hood.getHeight() * 0.28f }, jmax (2.0f, face.getHeight() * 0.025f), 0.4f, false);
    }
    render::drawLed (g, { face.getRight() - 12.0f, face.getY() + 11.0f }, 3.6f, Colour (0xffff2a1e), peakLed ? 1.0f : 0.0f);
    render::drawRecess (g, face, 4.0f, 12.0f);
    render::drawGlass (g, face, 4.0f, 1.1f);
}

//==============================================================================
void VuMeter::tick (engine::AnalogEngine& e)
{
    auto& d = e.diagnostics();
    const float rms = d.outRms[ch].load();
    const float pk = d.outPeak[ch].load();
    const float db = static_cast<float> (20.0 * std::log10 (rms * 1.41421356 + 1e-9) + calibration - 4.0);
    needle.step (vuScale().pos (jlimit (-40.0f, 6.0f, db)), 1.0f / 30.0f);
    const float pkDb = 20.0f * std::log10 (pk + 1e-9f);
    if (pkDb > peakDb || peakHold <= 0) { peakDb = pkDb; peakHold = 24; }
    else --peakHold;
    repaint();
}

void VuMeter::paint (Graphics& g)
{
    drawAnalogMeter (g, getLocalBounds().toFloat().reduced (3.0f), th, led, needle.pos, peakDb > -1.0f, vuScale(), ch == 0 ? "L" : "P");
}

//==============================================================================
void LedMeter::tick (engine::AnalogEngine& e)
{
    auto& d = e.diagnostics();
    for (int c = 0; c < 2; ++c)
    {
        const float pk = (input ? d.inPeak[c] : d.outPeak[c]).load();
        const float db = 20.0f * std::log10 (pk + 1e-9f);
        level[c] = db > level[c] ? db : jmax (db, level[c] - 1.2f);   // ~36 dB/s fall
        if (level[c] >= hold[c] || holdTicks[c] <= 0) { hold[c] = level[c]; holdTicks[c] = 36; }
        else --holdTicks[c];
        clip[c] = db > -0.3f ? true : (holdTicks[c] > 0 && clip[c]);
    }
    repaint();
}

void LedMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (Colour (0xff060607));
    g.fillRoundedRectangle (r, 4.0f);
    render::drawRecess (g, r, 4.0f, 6.0f);
    static const float marks[] = { 3, 0, -1, -2, -3, -4, -6, -8, -10, -12, -15, -18, -21, -24, -27, -30, -35, -40, -45, -50, -55, -60 };
    const int n = static_cast<int> (std::size (marks));
    auto inner = r.reduced (4.0f, 16.0f).withTrimmedTop (-2.0f);
    const float segH = inner.getHeight() / n;
    const float colW = (inner.getWidth() - 16.0f) / 2.0f;
    for (int c = 0; c < 2; ++c)
    {
        const float x = c == 0 ? inner.getX() : inner.getRight() - colW;
        for (int i = 0; i < n; ++i)
        {
            const float db = marks[i];
            auto seg = Rectangle<float> (x, inner.getY() + i * segH + 0.8f, colW, segH - 1.6f);
            const Colour col = db > -0.5f ? Colour (0xffff2b1f) : (db > -9.5f ? Colour (0xffffc12a) : Colour (0xff2ee860));
            const bool lit = level[c] >= db - 0.01f;
            const bool isHold = ! lit && std::abs (hold[c] - db) < 1.6f && hold[c] > -60.0f;
            if (lit || isHold)
            {
                g.setColour (col.withAlpha (0.28f));
                g.fillRoundedRectangle (seg.expanded (2.0f, 1.0f), 2.0f);
                ColourGradient sg (col.brighter (0.6f), seg.getCentreX(), seg.getY(), col.darker (0.2f), seg.getCentreX(), seg.getBottom(), false);
                g.setGradientFill (sg);
            }
            else g.setColour (col.withMultipliedBrightness (0.16f).withMultipliedSaturation (0.7f));
            g.fillRoundedRectangle (seg, 1.2f);
        }
        render::drawLed (g, { x + colW * 0.5f, r.getY() + 8.0f }, 3.0f, Colour (0xffff2a1e), clip[c] ? 1.0f : 0.0f);
    }
    g.setFont (mfont (7.5f, true));
    g.setColour (Colours::white.withAlpha (0.55f));
    for (int i = 0; i < n; ++i)
        if (i % 2 == 1 || i == 0)
            g.drawText (String (roundToInt (marks[i])), Rectangle<float> (inner.getCentreX() - 8.0f, inner.getY() + i * segH, 16.0f, segH), Justification::centred);
    g.setFont (mfont (9.0f, true));
    g.setColour (Colours::white.withAlpha (0.7f));
    g.drawText (input ? pl ("WEJ") : pl ("WYJ"), r.withTrimmedTop (r.getHeight() - 14.0f), Justification::centred);
    render::drawGlass (g, r, 4.0f, 0.8f);
}

//==============================================================================
void Oscilloscope::tick (engine::AnalogEngine& e)
{
    e.scopeLeft().readLatest (l.data(), 4096);
    e.scopeRight().readLatest (r.data(), 4096);
    const int show = 1024;
    trigger = 4096 - show;
    for (int i = 4096 - show; i > 1; --i)
        if (l[static_cast<size_t> (i - 1)] < 0.0f && l[static_cast<size_t> (i)] >= 0.0f) { trigger = i; break; }
    trigger = jmin (trigger, 4096 - show);
    repaint();
}

void Oscilloscope::paint (Graphics& g)
{
    auto r0 = getLocalBounds().toFloat().reduced (3.0f);
    drawScreen (g, r0, "OSCYLOSKOP");
    auto r = r0.reduced (10.0f, 20.0f).withTrimmedBottom (-10.0f);
    g.setColour (th.screenGrid);
    for (int i = 0; i <= 10; ++i) g.drawVerticalLine (static_cast<int> (r.getX() + r.getWidth() * i / 10.0f), r.getY(), r.getBottom());
    for (int i = 0; i <= 8; ++i) g.drawHorizontalLine (static_cast<int> (r.getY() + r.getHeight() * i / 8.0f), r.getX(), r.getRight());

    const int show = 1024;
    float mx = 0.02f;
    for (int i = 0; i < show; ++i)
        mx = jmax (mx, std::abs (l[static_cast<size_t> (trigger + i)]), std::abs (this->r[static_cast<size_t> (trigger + i)]));
    const float scale = 0.45f * r.getHeight() / mx;

    auto trace = [&] (const std::vector<float>& d, Colour c)
    {
        Path p;
        for (int i = 0; i < show; ++i)
        {
            const float x = r.getX() + r.getWidth() * i / (show - 1.0f);
            const float y = r.getCentreY() - d[static_cast<size_t> (trigger + i)] * scale;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c.withAlpha (0.22f));
        g.strokePath (p, PathStrokeType (5.0f));
        g.setColour (c);
        g.strokePath (p, PathStrokeType (1.4f));
    };
    trace (this->r, Colour (0xff35c8ff));
    trace (l, led.isTransparent() ? Colour (0xff3dff7a) : led);
    g.setColour (Colours::white.withAlpha (0.6f));
    g.setFont (mfont (10.5f));
    g.drawText ("szczyt " + String (20.0f * std::log10 (mx), 1) + " dBFS", r0.reduced (10.0f, 6.0f), Justification::topRight);
}

//==============================================================================
SpectrumAnalyser::SpectrumAnalyser()
{
    window.resize (kSize);
    for (int i = 0; i < kSize; ++i) window[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / kSize);
    smooth.assign (kSize / 2, -140.0f);
    peak.assign (kSize / 2, -140.0f);
}

void SpectrumAnalyser::tick (engine::AnalogEngine& e)
{
    e.scopeLeft().readLatest (tmpL.data(), kSize);
    e.scopeRight().readLatest (tmpR.data(), kSize);
    std::vector<std::complex<double>> buf (kSize);
    double wsum = 0.0;
    for (int i = 0; i < kSize; ++i)
    {
        const double w = window[static_cast<size_t> (i)];
        buf[static_cast<size_t> (i)] = 0.5 * (tmpL[static_cast<size_t> (i)] + tmpR[static_cast<size_t> (i)]) * w;
        wsum += w;
    }
    dsp::fft (buf);
    for (int k = 0; k < kSize / 2; ++k)
    {
        const float db = static_cast<float> (20.0 * std::log10 (std::abs (buf[static_cast<size_t> (k)]) * 2.0 / wsum + 1e-12));
        auto& s = smooth[static_cast<size_t> (k)];
        s = db > s ? db : jmax (db, s - 1.8f);
        auto& p = peak[static_cast<size_t> (k)];
        p = db > p ? db : p - 0.25f;
    }
    repaint();
}

void SpectrumAnalyser::paint (Graphics& g)
{
    auto r0 = getLocalBounds().toFloat().reduced (3.0f);
    drawScreen (g, r0, "WIDMO / HARMONICZNE");
    auto r = r0.reduced (12.0f, 22.0f).withTrimmedBottom (-6.0f);
    const float fMin = 20.0f, fMax = 20000.0f;
    auto xOf = [&] (float f) { return r.getX() + r.getWidth() * std::log (f / fMin) / std::log (fMax / fMin); };
    auto yOf = [&] (float db) { return r.getY() + r.getHeight() * jlimit (0.0f, 1.0f, (6.0f - db) / 126.0f); };

    g.setFont (mfont (9.5f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        g.setColour (th.screenGrid);
        g.drawVerticalLine (static_cast<int> (xOf (f)), r.getY(), r.getBottom());
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawText (f >= 1000.0f ? String (roundToInt (f / 1000.0f)) + "k" : String (roundToInt (f)), Rectangle<float> (30.0f, 10.0f).withCentre ({ xOf (f), r.getBottom() + 7.0f }), Justification::centred);
    }
    for (int db = 0; db >= -120; db -= 20)
    {
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (static_cast<int> (yOf (static_cast<float> (db))), r.getX(), r.getRight());
        g.setColour (Colours::white.withAlpha (0.35f));
        g.drawText (String (db), Rectangle<float> (r.getX() - 2.0f, yOf (static_cast<float> (db)) - 10.0f, 30.0f, 10.0f), Justification::left);
    }

    const int cols = static_cast<int> (r.getWidth());
    Path fill, line, pk;
    for (int c = 0; c <= cols; ++c)
    {
        const float f0 = fMin * std::pow (fMax / fMin, static_cast<float> (c) / cols);
        const float f1 = fMin * std::pow (fMax / fMin, static_cast<float> (c + 1) / cols);
        int b0 = static_cast<int> (f0 * kSize / fs), b1 = static_cast<int> (f1 * kSize / fs);
        b0 = jlimit (1, kSize / 2 - 1, b0); b1 = jlimit (b0, kSize / 2 - 1, b1);
        float v = -200.0f, pv = -200.0f;
        for (int b = b0; b <= b1; ++b) { v = jmax (v, smooth[static_cast<size_t> (b)]); pv = jmax (pv, peak[static_cast<size_t> (b)]); }
        const float x = r.getX() + static_cast<float> (c);
        if (c == 0) { fill.startNewSubPath (x, r.getBottom()); line.startNewSubPath (x, yOf (v)); pk.startNewSubPath (x, yOf (pv)); }
        fill.lineTo (x, yOf (v));
        if (c > 0) { line.lineTo (x, yOf (v)); pk.lineTo (x, yOf (pv)); }
    }
    fill.lineTo (r.getRight(), r.getBottom());
    fill.closeSubPath();

    // colourful bands across the spectrum
    ColourGradient rainbow (Colour::fromHSV (0.75f, 0.9f, 1.0f, 0.55f), r.getX(), 0, Colour::fromHSV (0.0f, 0.9f, 1.0f, 0.55f), r.getRight(), 0, false);
    rainbow.addColour (0.2, Colour::fromHSV (0.6f, 0.9f, 1.0f, 0.55f));
    rainbow.addColour (0.4, Colour::fromHSV (0.45f, 0.9f, 1.0f, 0.55f));
    rainbow.addColour (0.6, Colour::fromHSV (0.3f, 0.9f, 1.0f, 0.55f));
    rainbow.addColour (0.8, Colour::fromHSV (0.12f, 0.9f, 1.0f, 0.55f));
    g.setGradientFill (rainbow);
    g.fillPath (fill);
    g.setColour (Colours::white.withAlpha (0.85f));
    g.strokePath (line, PathStrokeType (1.2f));
    g.setColour (led.withAlpha (0.55f));
    g.strokePath (pk, PathStrokeType (0.8f));
}

//==============================================================================
void Vectorscope::resized()
{
    const int s = jmax (10, jmin (getWidth(), getHeight() - 40) - 16);
    trail = Image (Image::ARGB, s, s, true);
}

void Vectorscope::tick (engine::AnalogEngine& e)
{
    e.scopeLeft().readLatest (l.data(), 2048);
    e.scopeRight().readLatest (r.data(), 2048);
    corr = e.diagnostics().correlation.load();
    monoLoss = e.diagnostics().monoLossDb.load();
    if (trail.isValid())
    {
        Graphics g (trail);
        const int w = trail.getWidth();
        g.setColour (th.screen.withAlpha (0.28f));
        g.fillRect (0, 0, w, w);
        const float c = w * 0.5f;
        for (size_t i = 0; i < l.size(); i += 1)
        {
            const float m = (l[i] + r[i]) * 0.70710678f;
            const float s = (l[i] - r[i]) * 0.70710678f;
            const float rad = std::sqrt (m * m + s * s);
            if (rad < 1e-6f) continue;
            const float comp = std::log1p (30.0f * rad) / std::log1p (30.0f) / rad;
            const float x = c + s * comp * c * 0.92f;
            const float y = c - m * comp * c * 0.92f;
            const float hue = std::fmod (0.55f + std::atan2 (s, m) / MathConstants<float>::twoPi + 1.0f, 1.0f);
            g.setColour (Colour::fromHSV (hue, th.neon ? 1.0f : 0.7f, 1.0f, 0.55f));
            g.fillRect (x, y, 1.6f, 1.6f);
        }
    }
    repaint();
}

void Vectorscope::paint (Graphics& g)
{
    auto r0 = getLocalBounds().toFloat().reduced (3.0f);
    drawScreen (g, r0, "WEKTOROSKOP");
    auto area = r0.reduced (8.0f).withTrimmedBottom (22.0f).withTrimmedTop (14.0f);
    const float s = static_cast<float> (trail.getWidth());
    auto img = Rectangle<float> (s, s).withCentre (area.getCentre());
    g.setColour (th.screenGrid);
    g.drawLine (img.getCentreX(), img.getY(), img.getCentreX(), img.getBottom(), 1.0f);
    g.drawLine (img.getX(), img.getCentreY(), img.getRight(), img.getCentreY(), 1.0f);
    g.drawEllipse (img.reduced (s * 0.04f), 1.0f);
    g.drawImage (trail, img);
    g.setColour (Colours::white.withAlpha (0.45f));
    g.setFont (mfont (9.5f, true));
    g.drawText ("M", img.withHeight (12.0f), Justification::centredTop);
    g.drawText ("L", img.reduced (s * 0.12f), Justification::topLeft);
    g.drawText ("P", img.reduced (s * 0.12f), Justification::topRight);

    auto bar = r0.reduced (12.0f, 6.0f).removeFromBottom (12.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (bar, 3.0f);
    const float cx = bar.getCentreX();
    const float x = cx + corr * bar.getWidth() * 0.5f;
    g.setColour (corr >= 0.0f ? Colour (0xff3ddc6a) : Colour (0xffff4a3a));
    g.fillRoundedRectangle (Rectangle<float> (jmin (cx, x), bar.getY() + 2.0f, std::abs (x - cx), bar.getHeight() - 4.0f), 2.0f);
    g.setColour (Colours::white.withAlpha (0.8f));
    g.setFont (mfont (9.5f, true));
    g.drawText ("-1", bar, Justification::centredLeft);
    g.drawText ("+1", bar, Justification::centredRight);
    g.drawText ("korelacja " + String (corr, 2) + "   mono " + String (monoLoss, 2) + " dB", bar.translated (0.0f, -13.0f), Justification::centred);
}

//==============================================================================
void DevicePanel::tick (engine::AnalogEngine& e)
{
    auto& d = e.diagnostics();
    if (supply)
    {
        active = true;
        title = "ZASILACZ";
        railV = d.railVolts.load(); railNom = jmax (0.1f, d.railNominal.load());
        ripple = d.ripplePP.load(); current = d.supplyCurrent.load(); bus = d.busInstances.load();
        subtitle = bus > 0 ? "MAGISTRALA - " + String (bus) + (bus > 1 ? pl (" URZĄDZEŃ") : pl (" URZĄDZENIE")) : pl ("WŁASNY ZASILACZ");
        activity = jlimit (0.0f, 1.0f, (1.0f - railV / railNom) * 20.0f);
        for (int k = 0; k < 3; ++k)
        {
            rails[k] = d.railV[k].load(); railsNom[k] = jmax (0.1f, d.railNom[k].load()); railsUsed[k] = d.railUsed[k].load() != 0;
        }
    }
    else
    {
        const auto type = static_cast<engine::StageType> (d.stageType[idx].load());
        active = type != engine::StageType::None;
        title = active ? plUpper (stageNamePl (type)) : pl ("PUSTE MIEJSCE");
        subtitle = stageSubtitlePl (type);
        comp = engine::isCompressorType (type);
        grDb = comp ? d.compGainReductionDb.load() : 0.0f;
        activity = comp ? jlimit (0.0f, 1.0f, grDb / 20.0f) : d.stageActivity[idx].load();
        tempC = d.stageTempC[idx].load();
        cpuUs = d.stageCpuUs[idx].load();
        const bool tx = type == engine::StageType::TransformerNickel || type == engine::StageType::TransformerSteel || type == engine::StageType::TransformerVintage;
        flux = tx ? d.transformerFlux.load() : 0.0f;
    }
    blink += 0.15f;
    repaint();
}

void DevicePanel::mouseUp (const MouseEvent& ev)
{
    const Point<float> ledPos (getWidth() - 19.0f, 17.0f);
    if (ev.position.getDistanceFrom (ledPos) < 11.0f && onColourClick)
        onColourClick (supply ? kSupplyIndex : idx);
}

void DevicePanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    render::drawFaceplate (g, r, th, 11 + idx * 7, true, 5.0f);
    const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
    const Colour ink = darkPlate ? th.text : th.text.darker (0.2f);
    const Colour lcd = th.neon ? led : (th.name == "Modern" ? Colour (0xff7fd3ff) : (th.name == "Dark" ? Colour (0xffffa53d) : Colour (0xffffc46a)));

    if (! active)
    {
        render::drawEngraved (g, title, r, mfont (12.0f, true), ink.withAlpha (0.4f), darkPlate);
        return;
    }
    // power / backlight LED (click to change the colour of this device)
    render::drawLed (g, { r.getRight() - 15.0f, r.getY() + 13.0f }, 4.2f, led, 0.55f + 0.45f * activity);

    auto content = r.reduced (15.0f, 7.0f);
    render::drawEngraved (g, title, content.removeFromTop (17.0f).withTrimmedRight (16.0f), mfont (12.5f, true), ink, darkPlate, Justification::centredLeft);
    g.setColour (ink.withAlpha (0.62f));
    g.setFont (mfont (9.0f, true));
    g.drawFittedText (subtitle, content.removeFromTop (12.0f).toNearestInt(), Justification::centredLeft, 1, 0.6f);
    content.removeFromTop (3.0f);

    // activity LED ladder in a recessed strip
    auto ladder = content.removeFromTop (14.0f);
    g.setColour (Colour (0xff060607));
    g.fillRoundedRectangle (ladder, 3.0f);
    render::drawRecess (g, ladder, 3.0f, 4.0f);
    const int n = 14;
    const float w = (ladder.getWidth() - 6.0f) / n;
    for (int i = 0; i < n; ++i)
    {
        const bool on = activity * n > i + 0.15f;
        auto cell = Rectangle<float> (ladder.getX() + 3.0f + i * w + 0.8f, ladder.getY() + 3.5f, w - 1.6f, ladder.getHeight() - 7.0f);
        const Colour c = i < 9 ? led : (i < 12 ? Colour (0xffffc12a) : Colour (0xffff2b1f));
        if (on) { g.setColour (c.withAlpha (0.3f)); g.fillRoundedRectangle (cell.expanded (1.5f), 1.5f); }
        g.setColour (on ? c.brighter (0.3f) : c.withMultipliedBrightness (0.16f));
        g.fillRoundedRectangle (cell, 1.0f);
    }
    content.removeFromTop (5.0f);

    if (supply)
    {
        // mini rail voltmeter (analog needle) + LCD
        auto meterArea = content.removeFromTop (jmin (46.0f, content.getHeight() - 16.0f));
        static const MeterScale railScale = []
        {
            MeterScale m;
            m.majors = { -10, -5, 0, 5, 10 };
            m.minors = { -7.5f, -2.5f, 2.5f, 7.5f };
            m.pos = [] (float pc) { return jlimit (0.0f, 1.0f, (pc + 10.0f) / 20.0f); };
            m.label = [] (float v) { return v > 0 ? "+" + String (roundToInt (v)) : String (roundToInt (v)); };
            m.redFrom = 0.0f; m.redTo = 0.25f;
            m.big = "V"; m.brand = "%";
            return m;
        }();
        const float factor = railV / railNom;
        drawAnalogMeter (g, meterArea.withSizeKeepingCentre (jmin (meterArea.getWidth(), meterArea.getHeight() * 2.1f), meterArea.getHeight()),
                         th, led, railScale.pos ((factor - 1.0f) * 100.0f), false, railScale, {});
        content.removeFromTop (3.0f);
        auto lcdR = content;
        g.setColour (Colour (0xff050506));
        g.fillRoundedRectangle (lcdR, 3.0f);
        render::drawRecess (g, lcdR, 3.0f, 4.0f);
        static const char* shortNames[3] = { "HT", "KL.A", "OP" };
        String others;
        for (int k = 0; k < 3; ++k)
            if (railsUsed[k]) others << shortNames[k] << " " << (rails[k] > 100.0f ? String (roundToInt (rails[k])) : String (rails[k], 1)) << "V ";
        render::drawGlowText (g, String (railV, 2) + " V  I " + String (current * 1000.0f, 1) + " mA  " + others.trimEnd(),
                              lcdR.reduced (5.0f, 0.0f), mfont (9.0f, true), lcd, Justification::centredLeft, 0.6f);
        render::drawGlass (g, lcdR, 3.0f, 0.6f);
        const float hum = jlimit (0.0f, 1.0f, ripple / jmax (0.001f, railNom * 0.002f));
        render::drawLed (g, { r.getX() + 15.0f, r.getY() + 13.0f }, 3.0f, Colour (0xffff7a2a), hum);
        return;
    }

    // LCD with the live readings
    auto lcdR = content;
    g.setColour (Colour (0xff050506));
    g.fillRoundedRectangle (lcdR, 3.0f);
    render::drawRecess (g, lcdR, 3.0f, 4.0f);
    auto line = lcdR.reduced (6.0f, 3.0f);
    const float lh = jmin (13.0f, line.getHeight() / 3.0f);
    const auto f = mfont (10.0f, true);
    if (comp)
    {
        auto gb = line.removeFromTop (lh).reduced (0.0f, 2.5f);
        g.setColour (lcd.withAlpha (0.15f));
        g.fillRoundedRectangle (gb, 2.0f);
        const float fr = jlimit (0.0f, 1.0f, grDb / 20.0f);
        ColourGradient gg (Colour (0xffffd23a), gb.getRight(), 0, Colour (0xffff3a2a), gb.getX(), 0, false);
        g.setGradientFill (gg);
        g.fillRoundedRectangle (gb.withLeft (gb.getRight() - fr * gb.getWidth()), 2.0f);
        render::drawGlowText (g, "GR " + String (grDb, 1) + " dB", line.removeFromTop (lh), f, lcd, Justification::centredLeft, 0.6f);
    }
    else
        render::drawGlowText (g, String (tempC, 1) + String::fromUTF8 (" °C"), line.removeFromTop (lh), f, lcd, Justification::centredLeft, 0.6f);
    render::drawGlowText (g, "DSP " + String (roundToInt (cpuUs)) + String::fromUTF8 (" µs/blok"), line.removeFromTop (lh), f, lcd, Justification::centredLeft, 0.6f);
    if (flux != 0.0f && line.getHeight() > 4.0f)
    {
        auto fb = line.removeFromTop (lh).reduced (0.0f, 3.0f);
        g.setColour (lcd.withAlpha (0.12f));
        g.fillRect (fb);
        const float fl = jlimit (-1.0f, 1.0f, flux / 1.5f);
        g.setColour (lcd);
        g.fillRect (Rectangle<float> (jmin (fb.getCentreX(), fb.getCentreX() + fl * fb.getWidth() * 0.5f), fb.getY(), std::abs (fl) * fb.getWidth() * 0.5f, fb.getHeight()));
        g.setFont (mfont (8.0f, true));
        g.drawText ("B " + String (flux, 2) + " T", fb.withTrimmedLeft (fb.getWidth() * 0.55f).translated (0.0f, -1.0f), Justification::centredRight);
    }
    render::drawGlass (g, lcdR, 3.0f, 0.6f);
}

//==============================================================================
void HistoryPlot::push (int trace, float v)
{
    if (! isPositiveAndBelow (trace, static_cast<int> (traces.size()))) return;
    auto& d = traces[static_cast<size_t> (trace)].data;
    d.push_back (v);
    while (d.size() > kLen) d.pop_front();
}

void HistoryPlot::paint (Graphics& g)
{
    auto r0 = getLocalBounds().toFloat().reduced (3.0f);
    drawScreen (g, r0, pl ("HISTORIA SYGNAŁU (10 s)"));
    auto r = r0.reduced (12.0f, 22.0f).withTrimmedBottom (-8.0f);
    g.setColour (th.screenGrid);
    for (int i = 0; i <= 10; ++i) g.drawVerticalLine (static_cast<int> (r.getX() + r.getWidth() * i / 10.0f), r.getY(), r.getBottom());
    int legend = 0;
    for (const auto& t : traces)
    {
        Path p;
        for (size_t i = 0; i < t.data.size(); ++i)
        {
            const float x = r.getRight() - r.getWidth() * (t.data.size() - 1 - i) / (kLen - 1.0f);
            const float y = r.getBottom() - r.getHeight() * jlimit (0.0f, 1.0f, (t.data[i] - t.lo) / (t.hi - t.lo));
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (t.colour.withAlpha (0.25f));
        g.strokePath (p, PathStrokeType (4.0f));
        g.setColour (t.colour);
        g.strokePath (p, PathStrokeType (1.3f));
        g.setFont (mfont (10.0f, true));
        g.drawText (t.name + (t.data.empty() ? String() : "  " + String (t.data.back(), 2)), Rectangle<float> (r.getX() + 4.0f + legend * 170.0f, r0.getBottom() - 16.0f, 168.0f, 12.0f), Justification::centredLeft);
        ++legend;
    }
}

} // namespace mateo::gui
