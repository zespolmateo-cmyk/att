// Mateo Engineering Studio Pro - Etap 5 pages: SCHEMAT, WARSZTAT, KALIBRACJA
#include <algorithm>   // GCC 15: no longer included indirectly
#include "Pages.h"
#include "../PluginProcessor.h"
#include "../../Core/Circuit/SpiceParser.h"
#include "../../Core/Circuit/ModelLibrary.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

namespace mateo::gui
{

using namespace juce;
namespace sch = mateo::circuit::schematic;
namespace ctools = mateo::circuit::tools;

namespace
{
    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }

    void styleLabel (Label& l, const Theme& th, float size = 11.0f, bool bold = true)
    {
        l.setFont (mfont (size, bold));
        l.setColour (Label::textColourId, th.text);
    }

    String num (double v, int decimals) { return decimals <= 0 ? String (roundToInt (v)) : String (v, decimals); }

    String fmtSi (double v, const char* unit)
    {
        return String (ctools::formatValue (v)) + unit;
    }

    // a job running on a worker thread; the page polls it with its timer
    struct Progress
    {
        std::atomic<float> value { 0.0f };
        std::atomic<bool> done { false }, cancel { false };
        std::mutex lock;
        String message;
    };
}

//==============================================================================
void PlotView::paint (Graphics& g)
{
    auto r0 = getLocalBounds().toFloat().reduced (2.0f);
    drawScreen (g, r0, title);
    auto r = r0.reduced (46.0f, 26.0f).withTrimmedBottom (-6.0f).withTrimmedRight (-30.0f);
    if (series.empty())
    {
        render::drawGlowText (g, message.isNotEmpty() ? message : pl ("brak danych - uruchom analizę"), r, mfont (12.0f, true), led.withAlpha (0.8f), Justification::centred, 0.5f);
        return;
    }
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for (const auto& s : series)
        for (size_t i = 0; i < s.x.size() && i < s.y.size(); ++i)
        {
            const double xv = logX ? std::log10 (std::max (1e-12, s.x[i])) : s.x[i];
            const double yv = logY ? std::log10 (std::max (1e-15, std::abs (s.y[i]))) : s.y[i];
            if (! std::isfinite (xv) || ! std::isfinite (yv)) continue;
            x0 = std::min (x0, xv); x1 = std::max (x1, xv); y0 = std::min (y0, yv); y1 = std::max (y1, yv);
        }
    if (x1 <= x0) x1 = x0 + 1.0;
    if (y1 - y0 < 1e-9) { y0 -= 1.0; y1 += 1.0; }
    const double pad = (y1 - y0) * 0.08;
    y0 -= pad; y1 += pad;
    auto X = [&] (double v) { const double xv = logX ? std::log10 (std::max (1e-12, v)) : v; return r.getX() + static_cast<float> ((xv - x0) / (x1 - x0)) * r.getWidth(); };
    auto Y = [&] (double v) { const double yv = logY ? std::log10 (std::max (1e-15, std::abs (v))) : v; return r.getBottom() - static_cast<float> ((yv - y0) / (y1 - y0)) * r.getHeight(); };

    g.setFont (mfont (9.5f));
    // grid
    for (int i = 0; i <= 5; ++i)
    {
        const double yv = y0 + (y1 - y0) * i / 5.0;
        const float yy = r.getBottom() - r.getHeight() * i / 5.0f;
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (static_cast<int> (yy), r.getX(), r.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        const double shown = logY ? std::pow (10.0, yv) : yv;
        g.drawText (logY ? String (ctools::formatValue (shown)) : num (shown, std::abs (y1 - y0) < 5.0 ? 2 : (std::abs (y1 - y0) < 50.0 ? 1 : 0)),
                    Rectangle<float> (r.getX() - 46.0f, yy - 6.0f, 42.0f, 12.0f), Justification::centredRight);
    }
    if (logX)
    {
        for (double dec = std::floor (x0); dec <= x1; dec += 1.0)
            for (int m = 1; m < 10; ++m)
            {
                const double xv = dec + std::log10 (static_cast<double> (m));
                if (xv < x0 || xv > x1) continue;
                const float xx = r.getX() + static_cast<float> ((xv - x0) / (x1 - x0)) * r.getWidth();
                g.setColour (m == 1 ? th.screenGrid.brighter (0.3f) : th.screenGrid.withAlpha (0.5f));
                g.drawVerticalLine (static_cast<int> (xx), r.getY(), r.getBottom());
                if (m == 1 || m == 2 || m == 5)
                {
                    g.setColour (Colours::white.withAlpha (0.5f));
                    g.drawText (String (ctools::formatValue (std::pow (10.0, xv))), Rectangle<float> (xx - 20.0f, r.getBottom() + 2.0f, 40.0f, 11.0f), Justification::centred);
                }
            }
    }
    else
        for (int i = 0; i <= 8; ++i)
        {
            const float xx = r.getX() + r.getWidth() * i / 8.0f;
            g.setColour (th.screenGrid);
            g.drawVerticalLine (static_cast<int> (xx), r.getY(), r.getBottom());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (String (ctools::formatValue (x0 + (x1 - x0) * i / 8.0)), Rectangle<float> (xx - 22.0f, r.getBottom() + 2.0f, 44.0f, 11.0f), Justification::centred);
        }
    g.setColour (Colours::white.withAlpha (0.55f));
    g.drawText (xLabel, r.withTrimmedTop (r.getHeight() + 12.0f).withHeight (12.0f), Justification::centredRight);
    g.drawText (yLabel, Rectangle<float> (r.getX() + 4.0f, r.getY() - 2.0f, 200.0f, 12.0f), Justification::topLeft);

    int legend = 0;
    for (const auto& s : series)
    {
        Path p;
        bool started = false;
        for (size_t i = 0; i < s.x.size() && i < s.y.size(); ++i)
        {
            if (! std::isfinite (s.y[i])) continue;
            const float xx = X (s.x[i]), yy = jlimit (r.getY() - 2.0f, r.getBottom() + 2.0f, Y (s.y[i]));
            if (! started) { p.startNewSubPath (xx, yy); started = true; } else p.lineTo (xx, yy);
        }
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.expanded (2.0f).toNearestInt());
        if (s.dashed)
        {
            Path d;
            const float dashes[] = { 5.0f, 4.0f };
            PathStrokeType (1.4f).createDashedStroke (d, p, dashes, 2);
            g.setColour (s.colour.withAlpha (0.85f));
            g.fillPath (d);
        }
        else
        {
            g.setColour (s.colour.withAlpha (0.22f));
            g.strokePath (p, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (s.colour);
            g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        if (s.name.isNotEmpty())
        {
            auto lr = Rectangle<float> (r.getRight() - 230.0f, r.getY() + 4.0f + legend * 13.0f, 226.0f, 12.0f);
            g.setColour (s.colour);
            g.fillRect (lr.withWidth (12.0f).withSizeKeepingCentre (12.0f, 2.5f));
            g.setFont (mfont (10.0f, true));
            g.drawText (s.name, lr.withTrimmedLeft (16.0f), Justification::centredLeft);
            ++legend;
        }
    }
}

//==============================================================================
// SCHEMATIC CANVAS
SchematicCanvas::SchematicCanvas()
{
    setWantsKeyboardFocus (true);
    sch = sch::Schematic::example (2);
    startTimerHz (30);
}

Point<float> SchematicCanvas::toScreen (sch::GridPoint p) const { return { origin.x + p.x * kGrid, origin.y + p.y * kGrid }; }

sch::GridPoint SchematicCanvas::toGrid (Point<float> p) const
{
    return { roundToInt ((p.x - origin.x) / kGrid), roundToInt ((p.y - origin.y) / kGrid) };
}

int SchematicCanvas::wireAt (Point<float> p) const
{
    for (int i = static_cast<int> (sch.wires.size()) - 1; i >= 0; --i)
    {
        const auto& w = sch.wires[static_cast<size_t> (i)];
        const Line<float> l (toScreen (w.a), toScreen (w.b));
        Point<float> nearest;
        if (l.getDistanceFromPoint (p, nearest) < 5.0f) return i;
    }
    return -1;
}

void SchematicCanvas::timerCallback()
{
    if (hasOp && ! partI.empty())
    {
        phase += 1.0f / 30.0f;
        repaint();
    }
}

void SchematicCanvas::drawPart (Graphics& g, const sch::Part& p, bool selected)
{
    using K = sch::PartKind;
    const float u = kGrid;
    const auto c = toScreen ({ p.x, p.y });
    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::rotation (p.rot * MathConstants<float>::halfPi).translated (c.x, c.y));
    const Colour ink = selected ? th.accent.brighter (0.3f) : Colour (0xffe9e4d6);
    const float lw = 1.7f;
    auto L = [&] (float x0, float y0, float x1, float y1) { g.drawLine (x0 * u, y0 * u, x1 * u, y1 * u, lw); };
    g.setColour (ink);
    switch (p.kind)
    {
        case K::Resistor:
            L (0, -2, 0, -1.2f); L (0, 1.2f, 0, 2);
            g.drawRect (Rectangle<float> (-0.45f * u, -1.2f * u, 0.9f * u, 2.4f * u), lw);
            break;
        case K::Capacitor: case K::Electrolytic:
            L (0, -2, 0, -0.28f); L (0, 0.28f, 0, 2);
            g.drawLine (-0.9f * u, -0.28f * u, 0.9f * u, -0.28f * u, 2.6f);
            if (p.kind == K::Electrolytic)
            {
                g.fillRect (Rectangle<float> (-0.9f * u, 0.22f * u, 1.8f * u, 0.22f * u));
                g.setFont (mfont (10.0f, true));
                g.drawText ("+", Rectangle<float> (0.3f * u, -1.2f * u, 0.8f * u, 0.8f * u), Justification::centred);
            }
            else g.drawLine (-0.9f * u, 0.28f * u, 0.9f * u, 0.28f * u, 2.6f);
            break;
        case K::Inductor:
        {
            L (0, -2, 0, -1.2f); L (0, 1.2f, 0, 2);
            Path coil;
            coil.startNewSubPath (0, -1.2f * u);
            for (int k = 0; k < 4; ++k)
                coil.addCentredArc (0, (-0.9f + k * 0.6f) * u, 0.3f * u, 0.3f * u, 0.0f, MathConstants<float>::pi, 0.0f, k == 0);
            g.strokePath (coil, PathStrokeType (lw));
            break;
        }
        case K::Diode:
        {
            L (0, -2, 0, -0.6f); L (0, 0.6f, 0, 2);
            Path tri;
            tri.addTriangle (-0.7f * u, -0.6f * u, 0.7f * u, -0.6f * u, 0, 0.6f * u);
            g.fillPath (tri);
            L (-0.7f, 0.6f, 0.7f, 0.6f);
            break;
        }
        case K::Npn: case K::Pnp:
        {
            g.drawEllipse (Rectangle<float> (-1.0f * u, -1.45f * u, 2.6f * u, 2.9f * u), 1.2f);
            L (-2, 0, -0.45f, 0);
            g.drawLine (-0.45f * u, -0.8f * u, -0.45f * u, 0.8f * u, 2.6f);
            L (-0.45f, -0.35f, 1, -1.1f); L (1, -1.1f, 1, -2);
            L (-0.45f, 0.35f, 1, 1.1f); L (1, 1.1f, 1, 2);
            Path arrow;
            const bool npn = p.kind == K::Npn;
            const Point<float> a0 (-0.45f * u, 0.35f * u), a1 (1.0f * u, 1.1f * u);
            const Point<float> tip = npn ? a0 + (a1 - a0) * 0.85f : a0 + (a1 - a0) * 0.25f;
            const Point<float> dir = (npn ? (a1 - a0) : (a0 - a1)) / a0.getDistanceFrom (a1);
            const Point<float> nrm (-dir.y, dir.x);
            arrow.addTriangle (tip, tip - dir * 0.55f * u + nrm * 0.3f * u, tip - dir * 0.55f * u - nrm * 0.3f * u);
            g.fillPath (arrow);
            break;
        }
        case K::Njf: case K::Nmos:
        {
            g.drawEllipse (Rectangle<float> (-1.0f * u, -1.45f * u, 2.6f * u, 2.9f * u), 1.2f);
            const bool mos = p.kind == K::Nmos;
            if (mos)
            {
                L (-2, 0, -0.7f, 0);
                g.drawLine (-0.7f * u, -0.8f * u, -0.7f * u, 0.8f * u, 2.0f);
                for (float y : { -0.7f, 0.0f, 0.7f }) g.drawLine (-0.3f * u, (y - 0.22f) * u, -0.3f * u, (y + 0.22f) * u, 2.2f);
            }
            else
            {
                L (-2, 0, -0.3f, 0);
                g.drawLine (-0.3f * u, -0.9f * u, -0.3f * u, 0.9f * u, 2.4f);
                Path arrow;
                arrow.addTriangle (-0.3f * u, 0.0f, -0.85f * u, -0.3f * u, -0.85f * u, 0.3f * u);
                g.fillPath (arrow);
            }
            L (-0.3f, -0.7f, 1, -0.7f); L (1, -0.7f, 1, -2);
            L (-0.3f, 0.7f, 1, 0.7f); L (1, 0.7f, 1, 2);
            if (mos) { L (-0.3f, 0, 1, 0); L (1, 0, 1, 0.7f); }
            break;
        }
        case K::Triode:
        {
            g.drawEllipse (Rectangle<float> (-2.0f * u, -2.0f * u, 4.0f * u, 4.0f * u), 1.4f);
            L (0, -3, 0, -1.2f);
            g.drawLine (-0.9f * u, -1.2f * u, 0.9f * u, -1.2f * u, 2.6f);
            L (-3, 0, -2.0f, 0);
            for (float x = -1.9f; x < 1.0f; x += 0.4f) g.drawLine (x * u, 0, (x + 0.22f) * u, 0, 1.6f);
            Path cath;
            cath.startNewSubPath (-0.8f * u, 1.45f * u);
            cath.lineTo (-0.8f * u, 1.2f * u);
            cath.lineTo (0.8f * u, 1.2f * u);
            g.strokePath (cath, PathStrokeType (lw));
            L (0, 1.2f, 0, 3);
            break;
        }
        case K::OpAmp:
        {
            Path tri;
            tri.addTriangle (-2.2f * u, -1.8f * u, -2.2f * u, 1.8f * u, 2.4f * u, 0);
            g.setColour (ink.withAlpha (0.08f));
            g.fillPath (tri);
            g.setColour (ink);
            g.strokePath (tri, PathStrokeType (lw));
            L (-3, -1, -2.2f, -1); L (-3, 1, -2.2f, 1); L (2.4f, 0, 3, 0);
            L (0, -2, 0, -0.94f); L (0, 2, 0, 0.94f);
            g.setFont (mfont (12.0f, true));
            g.drawText ("-", Rectangle<float> (-2.1f * u, -1.5f * u, 0.9f * u, 1.0f * u), Justification::centred);
            g.drawText ("+", Rectangle<float> (-2.1f * u, 0.5f * u, 0.9f * u, 1.0f * u), Justification::centred);
            break;
        }
        case K::VSupply:
            L (0, -2, 0, -0.3f); L (0, 0.3f, 0, 2);
            g.drawLine (-0.9f * u, -0.3f * u, 0.9f * u, -0.3f * u, 2.0f);
            g.drawLine (-0.5f * u, 0.3f * u, 0.5f * u, 0.3f * u, 3.4f);
            g.setFont (mfont (10.0f, true));
            g.drawText ("+", Rectangle<float> (0.4f * u, -1.3f * u, 0.8f * u, 0.8f * u), Justification::centred);
            break;
        case K::VSignal:
        {
            L (0, -2, 0, -1); L (0, 1, 0, 2);
            g.drawEllipse (Rectangle<float> (-1.0f * u, -1.0f * u, 2.0f * u, 2.0f * u), lw);
            Path sine;
            for (int k = 0; k <= 20; ++k)
            {
                const float x = (-0.6f + 1.2f * k / 20.0f) * u, y = -0.35f * u * std::sin (MathConstants<float>::twoPi * k / 20.0f);
                if (k == 0) sine.startNewSubPath (x, y); else sine.lineTo (x, y);
            }
            g.strokePath (sine, PathStrokeType (1.4f));
            break;
        }
        case K::Ground:
            L (0, 0, 0, 0.6f);
            g.drawLine (-0.8f * u, 0.6f * u, 0.8f * u, 0.6f * u, 2.0f);
            g.drawLine (-0.5f * u, 0.85f * u, 0.5f * u, 0.85f * u, 1.8f);
            g.drawLine (-0.2f * u, 1.1f * u, 0.2f * u, 1.1f * u, 1.6f);
            break;
        case K::Output:
        {
            Path flag;
            flag.startNewSubPath (0, 0);
            flag.lineTo (0.4f * u, -0.45f * u);
            flag.lineTo (1.9f * u, -0.45f * u);
            flag.lineTo (1.9f * u, 0.45f * u);
            flag.lineTo (0.4f * u, 0.45f * u);
            flag.closeSubPath();
            g.setColour (th.accent2.withAlpha (0.3f));
            g.fillPath (flag);
            g.setColour (th.accent2);
            g.strokePath (flag, PathStrokeType (1.4f));
            break;
        }
        case K::Count: break;
    }
}

void SchematicCanvas::paint (Graphics& g)
{
    auto r0 = getLocalBounds().toFloat();
    drawScreen (g, r0, {});
    auto area = r0.reduced (6.0f);
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());
    // blueprint grid
    g.setColour (th.screenGrid.brighter (0.2f).withAlpha (0.55f));
    for (float x = origin.x; x < area.getRight(); x += kGrid)
        for (float y = origin.y; y < area.getBottom(); y += kGrid)
            g.fillRect (x - 0.5f, y - 0.5f, 1.2f, 1.2f);

    // wires
    const Colour wireCol = th.neon ? th.accent2 : Colour (0xff5fd7ff);
    std::map<sch::GridPoint, int> ends;
    for (const auto& w : sch.wires) { ++ends[w.a]; ++ends[w.b]; }
    for (size_t i = 0; i < sch.parts.size(); ++i) for (auto p : sch::pinsOf (sch.parts[i])) ++ends[p];
    for (size_t i = 0; i < sch.wires.size(); ++i)
    {
        const auto& w = sch.wires[i];
        const bool sel = static_cast<int> (i) == selWire;
        g.setColour (wireCol.withAlpha (0.25f));
        g.drawLine ({ toScreen (w.a), toScreen (w.b) }, sel ? 6.0f : 4.0f);
        g.setColour (sel ? th.accent : wireCol);
        g.drawLine ({ toScreen (w.a), toScreen (w.b) }, 1.8f);
    }
    // T junctions get a dot
    for (const auto& w : sch.wires)
        for (const auto& [pt, n] : ends)
            if (sch.onWire (w, pt, false)) { g.setColour (wireCol); g.fillEllipse (Rectangle<float> (6.5f, 6.5f).withCentre (toScreen (pt))); }
    for (const auto& [pt, n] : ends)
        if (n >= 3) { g.setColour (wireCol); g.fillEllipse (Rectangle<float> (6.5f, 6.5f).withCentre (toScreen (pt))); }

    // parts with their labels
    for (size_t i = 0; i < sch.parts.size(); ++i)
    {
        const auto& p = sch.parts[i];
        drawPart (g, p, static_cast<int> (i) == selPart);
        for (auto pin : sch::pinsOf (p))
        {
            const bool lone = ends[pin] < 2 && p.kind != sch::PartKind::Ground && p.kind != sch::PartKind::Output;
            g.setColour (lone ? Colour (0xffff5a3a) : Colour (0xffe9e4d6));
            if (lone) g.drawEllipse (Rectangle<float> (6.0f, 6.0f).withCentre (toScreen (pin)), 1.3f);
            else g.fillEllipse (Rectangle<float> (3.6f, 3.6f).withCentre (toScreen (pin)));
        }
        if (p.kind == sch::PartKind::Ground) continue;
        const auto c = toScreen ({ p.x, p.y });
        String txt;
        if (p.kind == sch::PartKind::Output) txt = pl ("WYJ");
        else
        {
            txt = p.name + " ";
            const auto& ki = sch::kindInfo (p.kind);
            if (String (ki.modelKind).isNotEmpty()) txt << p.model;
            else if (p.kind == sch::PartKind::VSignal) txt << p.value << " V " << p.model << "Hz";
            else if (p.kind == sch::PartKind::VSupply) txt << p.value << " V";
            else txt << p.value;
        }
        const bool vertical = p.rot % 2 == 0;
        auto lr = vertical ? Rectangle<float> (c.x + 1.5f * kGrid, c.y - 0.9f * kGrid, 120.0f, 13.0f)
                           : Rectangle<float> (c.x - 60.0f, c.y - 2.3f * kGrid, 120.0f, 13.0f);
        if (p.kind == sch::PartKind::Output) lr = Rectangle<float> (c.x + 0.4f * kGrid, c.y - 6.5f, 40.0f, 13.0f);
        g.setColour (Colour (0xfff3e7c8).withAlpha (0.9f));
        g.setFont (mfont (10.5f, true));
        g.drawText (txt, lr, vertical || p.kind == sch::PartKind::Output ? Justification::centredLeft : Justification::centred);
    }

    // animated current through every part (direction and speed from the solved operating point)
    if (hasOp)
    {
        for (const auto& p : sch.parts)
        {
            auto it = partI.find (p.name);
            if (it == partI.end()) continue;
            const double i = it->second;
            if (std::abs (i) < 1e-7) continue;
            const auto pins = sch::pinsOf (p);
            if (pins.size() < 2) continue;
            Point<float> a = toScreen (pins[0]), b = toScreen (pins.size() == 3 ? pins[2] : pins[1]);
            if (p.kind == sch::PartKind::OpAmp) { a = toScreen (pins[4]); b = a + Point<float> (kGrid * 1.5f, 0.0f); }
            if (i < 0.0) std::swap (a, b);
            const float len = a.getDistanceFrom (b);
            const float speed = 18.0f + 9.0f * static_cast<float> (std::log10 (std::abs (i) / 1e-6) + 1.0);
            const Colour dotCol = Colour (0xffffd84a);
            for (float s = std::fmod (phase * speed, 9.0f); s < len; s += 9.0f)
            {
                const auto pt = a + (b - a) * (s / len);
                g.setColour (dotCol.withAlpha (0.3f));
                g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre (pt));
                g.setColour (dotCol);
                g.fillEllipse (Rectangle<float> (3.2f, 3.2f).withCentre (pt));
            }
            const auto mid = (a + b) * 0.5f;
            const String it2 = String (ctools::formatValue (std::abs (i))) + "A";
            g.setFont (mfont (9.5f, true));
            auto tag = Rectangle<float> (static_cast<float> (it2.length()) * 6.0f + 8.0f, 13.0f).withPosition (mid.x - 46.0f - it2.length() * 3.0f, mid.y + 2.0f);
            g.setColour (Colours::black.withAlpha (0.7f));
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (dotCol);
            g.drawText (it2, tag, Justification::centred);
        }
        // node voltages
        for (const auto& [name, pt] : nodeTagAt)
        {
            auto v = nodeV.find (name.toStdString());
            if (v == nodeV.end()) continue;
            const auto c = toScreen ({ pt.first, pt.second });
            const String t = String (v->second, std::abs (v->second) >= 100.0 ? 1 : 2) + " V";
            auto tag = Rectangle<float> (static_cast<float> (t.length()) * 6.2f + 10.0f, 14.0f).withPosition (c.x + 4.0f, c.y - 17.0f);
            g.setColour (Colours::black.withAlpha (0.75f));
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (th.accent2);
            g.drawRoundedRectangle (tag, 3.0f, 0.8f);
            g.setFont (mfont (10.0f, true));
            g.drawText (t, tag, Justification::centred);
        }
    }

    // wire being drawn
    if (wiring)
    {
        const auto a = toScreen (dragStart), b = toScreen (wireEnd);
        const Point<float> corner (b.x, a.y);
        const float dashes[] = { 5.0f, 3.0f };
        Path p;
        p.startNewSubPath (a); p.lineTo (corner); p.lineTo (b);
        Path d;
        PathStrokeType (1.6f).createDashedStroke (d, p, dashes, 2);
        g.setColour (th.accent);
        g.fillPath (d);
    }
    // cursor cross
    if (tool != Tool::Select)
    {
        const auto h = toScreen (hover);
        g.setColour (th.accent.withAlpha (0.6f));
        g.drawLine (h.x - 6, h.y, h.x + 6, h.y, 1.0f);
        g.drawLine (h.x, h.y - 6, h.x, h.y + 6, 1.0f);
    }
}

void SchematicCanvas::mouseMove (const MouseEvent& e)
{
    hover = toGrid (e.position);
    if (tool != Tool::Select) repaint();
}

void SchematicCanvas::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    const auto gp = toGrid (e.position);
    if (e.mods.isPopupMenu())
    {
        const int hit = sch.partAt (gp);
        if (hit >= 0) { selPart = hit; rotateSelected(); }
        else { tool = Tool::Select; if (onSelection) onSelection(); }
        return;
    }
    if (tool == Tool::Place)
    {
        sch.add (placeKind, gp.x, gp.y, 0);
        selPart = static_cast<int> (sch.parts.size()) - 1;
        selWire = -1;
        clearResults();
        if (onEdited) onEdited();
        if (onSelection) onSelection();
        return;
    }
    if (tool == Tool::Wire)
    {
        wiring = true;
        dragStart = wireEnd = gp;
        repaint();
        return;
    }
    selPart = sch.partAt (gp);
    selWire = selPart < 0 ? wireAt (e.position) : -1;
    dragging = selPart >= 0;
    dragStart = gp;
    if (onSelection) onSelection();
    repaint();
}

void SchematicCanvas::mouseDrag (const MouseEvent& e)
{
    const auto gp = toGrid (e.position);
    if (wiring) { wireEnd = gp; repaint(); return; }
    if (dragging && selPart >= 0 && ! (gp == dragStart))
    {
        auto& p = sch.parts[static_cast<size_t> (selPart)];
        p.x += gp.x - dragStart.x;
        p.y += gp.y - dragStart.y;
        dragStart = gp;
        clearResults();
        repaint();
    }
}

void SchematicCanvas::mouseUp (const MouseEvent&)
{
    if (wiring)
    {
        wiring = false;
        if (! (dragStart == wireEnd))
        {
            sch.route (dragStart, wireEnd, true);
            clearResults();
            if (onEdited) onEdited();
        }
        repaint();
    }
    if (dragging) { dragging = false; if (onEdited) onEdited(); }
}

bool SchematicCanvas::keyPressed (const KeyPress& k)
{
    if (k.getTextCharacter() == 'r' || k.getTextCharacter() == 'R') { rotateSelected(); return true; }
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { deleteSelected(); return true; }
    if (k == KeyPress::escapeKey) { tool = Tool::Select; wiring = false; if (onSelection) onSelection(); repaint(); return true; }
    return false;
}

void SchematicCanvas::rotateSelected()
{
    if (selPart < 0) return;
    auto& p = sch.parts[static_cast<size_t> (selPart)];
    p.rot = (p.rot + 1) % 4;
    clearResults();
    if (onEdited) onEdited();
}

void SchematicCanvas::deleteSelected()
{
    if (selPart >= 0) { sch.removePart (selPart); selPart = -1; }
    else if (selWire >= 0 && selWire < static_cast<int> (sch.wires.size())) { sch.wires.erase (sch.wires.begin() + selWire); selWire = -1; }
    else return;
    clearResults();
    if (onEdited) onEdited();
    if (onSelection) onSelection();
}

//==============================================================================
// SCHEMATIC PAGE
SchematicPage::SchematicPage (MateoProcessor& p) : proc (p)
{
    const String saved = proc.uiState.getProperty ("schematic", String()).toString();
    if (saved.isNotEmpty()) canvas.sch.deserialise (saved.toStdString());
    addAndMakeVisible (canvas);
    addAndMakeVisible (plot);
    plot.setMessage (pl ("OSCYLOSKOP PRĄDU I NAPIĘCIA"), pl ("LICZ .TRAN - przebiegi V(out) i prądu wybranej sondy;  LICZ .AC - charakterystyka"));

    const char* names[] = { "WSKAŹNIK", "PRZEWÓD", "REZYSTOR", "KONDENSATOR", "ELEKTROLIT", "CEWKA", "DIODA", "NPN", "PNP", "JFET N", "MOSFET N",
                            "TRIODA", "OP-AMP", "ZASILACZ DC", "SYGNAŁ VIN", "MASA", "WYJŚCIE" };
    for (int i = 0; i < 17; ++i)
    {
        auto* b = tools.add (new TextButton (pl (names[i])));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (501);
        b->onClick = [this, i] { if (tools[i]->getToggleState()) selectTool (i); };
        addAndMakeVisible (b);
    }
    tools[0]->setToggleState (true, dontSendNotification);

    for (int i = 0; i < sch::Schematic::exampleCount(); ++i) examples.addItem (pl (sch::Schematic::exampleName (i).c_str()), i + 1);
    examples.setTextWhenNothingSelected (pl ("PRZYKŁADOWE SCHEMATY..."));
    examples.onChange = [this]
    {
        const int i = examples.getSelectedItemIndex();
        if (i < 0) return;
        canvas.sch = sch::Schematic::example (i);
        canvas.selPart = canvas.selWire = -1;
        canvas.probePart.clear();
        canvas.clearResults();
        edited();
        updateProperties();
        runOp();
    };
    newBtn.onClick = [this] { canvas.sch = {}; canvas.selPart = canvas.selWire = -1; canvas.clearResults(); edited(); updateProperties(); };
    opBtn.onClick = [this] { runOp(); };
    acBtn.onClick = [this] { runAc(); };
    tranBtn.onClick = [this] { runTran(); };
    probeBtn.onClick = [this]
    {
        if (canvas.selPart < 0) { status.setText (pl ("Najpierw zaznacz element, przez który ma płynąć mierzony prąd."), dontSendNotification); return; }
        canvas.probePart = canvas.sch.parts[static_cast<size_t> (canvas.selPart)].name;
        status.setText (pl ("Sonda prądowa: ") + String (canvas.probePart) + pl (" (amperomierz 0 V w szeregu)"), dontSendNotification);
        runTran();
    };
    toLabBtn.onClick = [this]
    {
        const auto nl = canvas.sch.toNetlist();
        proc.uiState.setProperty ("netlist", String (nl.text), nullptr);
        status.setText (pl ("Netlista przekazana do zakładki CIRCUIT LAB."), dontSendNotification);
    };
    audioBtn.onClick = [this]
    {
        const auto nl = canvas.sch.toNetlist();
        if (! nl.errors.empty()) { status.setText (pl (nl.errors.front().c_str()), dontSendNotification); return; }
        proc.translateNetlist (String (nl.text), true);
        status.setText (pl ("Tłumaczę schemat na audio - pojawi się jako urządzenie w MATRYCY."), dontSendNotification);
    };
    rotateBtn.onClick = [this] { canvas.rotateSelected(); };
    deleteBtn.onClick = [this] { canvas.deleteSelected(); };

    valueEd.onReturnKey = valueEd.onFocusLost = [this]
    {
        if (canvas.selPart < 0) return;
        auto& part = canvas.sch.parts[static_cast<size_t> (canvas.selPart)];
        part.value = valueEd.getText().trim().removeCharacters (" ").toStdString();
        canvas.clearResults();
        edited();
    };
    freqEd.onReturnKey = freqEd.onFocusLost = [this]
    {
        if (canvas.selPart < 0) return;
        auto& part = canvas.sch.parts[static_cast<size_t> (canvas.selPart)];
        part.model = freqEd.getText().trim().removeCharacters (" ").toStdString();
        canvas.clearResults();
        edited();
    };
    modelBox.onChange = [this]
    {
        if (canvas.selPart < 0 || modelBox.getSelectedId() <= 0) return;
        auto& part = canvas.sch.parts[static_cast<size_t> (canvas.selPart)];
        part.model = modelBox.getText().toStdString();
        if (auto* e = mateo::circuit::findLibraryEntry (modelBox.getText().toUpperCase().toStdString()))
            descLabel.setText (pl (e->maker) + "\n" + pl (e->description), dontSendNotification);
        canvas.clearResults();
        edited();
    };
    canvas.onEdited = [this] { edited(); };
    canvas.onSelection = [this] { updateProperties(); };

    for (auto* c : std::initializer_list<Component*> { &examples, &newBtn, &opBtn, &acBtn, &tranBtn, &probeBtn, &toLabBtn, &audioBtn, &rotateBtn, &deleteBtn,
                                                       &valueEd, &freqEd, &modelBox, &partTitle, &valueLabel, &freqLabel, &modelLabel, &descLabel, &status })
        addAndMakeVisible (c);
    valueLabel.setText (pl ("WARTOŚĆ"), dontSendNotification);
    freqLabel.setText (pl ("CZĘSTOTLIWOŚĆ [Hz]"), dontSendNotification);
    modelLabel.setText ("MODEL PRODUCENTA", dontSendNotification);
    descLabel.setJustificationType (Justification::topLeft);
    status.setJustificationType (Justification::centredLeft);
    status.setText (pl ("Wybierz narzędzie po lewej. R = obrót, Delete = usuń, prawy klik = obrót, Esc = wskaźnik. Przewód: przeciągnij od punktu do punktu."), dontSendNotification);
    updateProperties();
    themeChanged();
    runOp();
}

void SchematicPage::themeChanged()
{
    canvas.setTheme (th);
    plot.setTheme (th);
    canvas.setLed (th.accent2);
    plot.setLed (th.accent2);
    for (auto* l : { &partTitle, &valueLabel, &freqLabel, &modelLabel, &descLabel }) styleLabel (*l, th);
    partTitle.setFont (mfont (13.0f, true));
    descLabel.setFont (mfont (10.5f));
    status.setColour (Label::textColourId, Colours::white.withAlpha (0.85f));
    status.setFont (mfont (11.0f, true));
    for (auto* b : tools) b->setColour (TextButton::buttonOnColourId, th.accent);
}

void SchematicPage::selectTool (int index)
{
    using K = sch::PartKind;
    static const K kinds[] = { K::Resistor, K::Capacitor, K::Electrolytic, K::Inductor, K::Diode, K::Npn, K::Pnp, K::Njf, K::Nmos, K::Triode, K::OpAmp,
                               K::VSupply, K::VSignal, K::Ground, K::Output };
    if (index == 0) canvas.tool = SchematicCanvas::Tool::Select;
    else if (index == 1) canvas.tool = SchematicCanvas::Tool::Wire;
    else { canvas.tool = SchematicCanvas::Tool::Place; canvas.placeKind = kinds[index - 2]; }
    canvas.grabKeyboardFocus();
    canvas.repaint();
}

void SchematicPage::updateProperties()
{
    if (canvas.tool == SchematicCanvas::Tool::Select) tools[0]->setToggleState (true, dontSendNotification);
    const bool has = canvas.selPart >= 0 && canvas.selPart < static_cast<int> (canvas.sch.parts.size());
    valueEd.setVisible (false); valueLabel.setVisible (false); freqEd.setVisible (false); freqLabel.setVisible (false);
    modelBox.setVisible (false); modelLabel.setVisible (false);
    descLabel.setText ({}, dontSendNotification);
    if (! has)
    {
        partTitle.setText (pl ("Nic nie zaznaczono"), dontSendNotification);
        descLabel.setText (pl ("Kliknij element na schemacie, aby zmienić jego wartość albo model producenta."), dontSendNotification);
        return;
    }
    const auto& p = canvas.sch.parts[static_cast<size_t> (canvas.selPart)];
    const auto& ki = sch::kindInfo (p.kind);
    partTitle.setText ((p.name.empty() ? String() : String (p.name) + "  -  ") + pl (ki.namePl), dontSendNotification);
    const String mk (ki.modelKind);
    if (mk.isNotEmpty())
    {
        modelBox.clear (dontSendNotification);
        int id = 1;
        for (const auto& e : mateo::circuit::libraryEntries())
            if (mk == e.kind || (mk == "NPN" && String (e.kind) == "NPN") || (mk == "PNP" && String (e.kind) == "PNP"))
                modelBox.addItem (e.name, id++);
        // the user's own parts (Component Designer)
        const auto user = StringArray::fromLines (proc.uiState.getProperty ("userLibrary", String()).toString());
        for (const auto& l : user)
        {
            auto t = StringArray::fromTokens (l, " ", "");
            if (t.size() >= 3 && t[0].equalsIgnoreCase (".model") && (t[2].equalsIgnoreCase (mk) || (mk == "D" && t[2].equalsIgnoreCase ("D")))) modelBox.addItem (t[1], id++);
            if (t.size() >= 2 && t[0].equalsIgnoreCase (".subckt"))
            {
                const bool opa = t.size() >= 7 || (t.size() >= 6 && ! t[5].containsChar ('='));
                if ((mk == "OPAMP") == opa) modelBox.addItem (t[1], id++);
            }
        }
        modelBox.setText (String (p.model), dontSendNotification);
        modelBox.setVisible (true); modelLabel.setVisible (true);
        if (auto* e = mateo::circuit::findLibraryEntry (String (p.model).toUpperCase().toStdString()))
            descLabel.setText (pl (e->maker) + "\n" + pl (e->description), dontSendNotification);
        else descLabel.setText (pl ("model z biblioteki użytkownika"), dontSendNotification);
    }
    else if (p.kind != sch::PartKind::Ground && p.kind != sch::PartKind::Output)
    {
        valueEd.setText (String (p.value), false);
        valueEd.setVisible (true); valueLabel.setVisible (true);
        valueLabel.setText (p.kind == sch::PartKind::VSignal ? pl ("AMPLITUDA [V]") : (p.kind == sch::PartKind::VSupply ? pl ("NAPIĘCIE [V]") : pl ("WARTOŚĆ (np. 4.7k, 100n, 10u)")), dontSendNotification);
        if (p.kind == sch::PartKind::VSignal) { freqEd.setText (String (p.model), false); freqEd.setVisible (true); freqLabel.setVisible (true); }
    }
    resized();
}

void SchematicPage::edited()
{
    proc.uiState.setProperty ("schematic", String (canvas.sch.serialise()), nullptr);
    canvas.repaint();
}

void SchematicPage::runOp()
{
    sch::NetlistOptions o;
    o.ammeters = true;
    o.analyses = ".op\n";
    const auto nl = canvas.sch.toNetlist (o);
    canvas.clearResults();
    if (! nl.errors.empty()) { status.setText (pl ("Błąd: ") + pl (nl.errors.front().c_str()), dontSendNotification); return; }
    mateo::circuit::Circuit c;
    const auto pr = mateo::circuit::SpiceParser::parse (nl.text, c);
    if (! pr.ok) { status.setText (pl ("Błąd netlisty: ") + pl (pr.errors.front().c_str()), dontSendNotification); return; }
    c.finalize();
    const auto op = c.operatingPoint();
    if (! op.ok) { status.setText (pl ("Punkt pracy nie zbiegł się: ") + pl (op.message.c_str()), dontSendNotification); return; }
    canvas.nodeTagAt.clear();
    for (const auto& [pt, name] : nl.nodeAt)
    {
        if (name == "0") continue;
        canvas.nodeV[name] = c.evalProbe ("V(" + name + ")", op.x);
        const String key (name);
        // the tag goes to the left-most top point of the node (stable position)
        auto it = canvas.nodeTagAt.find (key);
        if (it == canvas.nodeTagAt.end() || pt.y < it->second.second || (pt.y == it->second.second && pt.x < it->second.first))
            canvas.nodeTagAt[key] = { pt.x, pt.y };
    }
    for (const auto& [part, probe] : nl.currentProbe) canvas.partI[part] = c.evalProbe (probe, op.x);
    canvas.hasOp = true;
    String warn;
    if (! nl.warnings.empty()) warn = "   " + pl (nl.warnings.front().c_str());
    status.setText (pl ("Punkt pracy: ") + String (op.iterations) + pl (" iteracji Newtona. Kropki pokazują kierunek i natężenie prądu.") + warn, dontSendNotification);
    canvas.repaint();
}

void SchematicPage::runAc()
{
    const auto nl = canvas.sch.toNetlist();
    if (! nl.errors.empty()) { status.setText (pl (nl.errors.front().c_str()), dontSendNotification); return; }
    if (nl.text.find ("V(out)") == std::string::npos) { status.setText (pl ("Dodaj symbol WYJŚCIE - .AC mierzy V(out)."), dontSendNotification); return; }
    mateo::circuit::Circuit c;
    if (! mateo::circuit::SpiceParser::parse (nl.text, c).ok) return;
    c.finalize();
    const auto r = c.ac (30, 10.0, 100000.0, { "V(out)" });
    if (! r.ok) { status.setText (pl ("Analiza .AC nie powiodła się"), dontSendNotification); return; }
    PlotView::Series mag { pl ("wzmocnienie V(out) / VIN [dB]"), r.freq, {}, th.accent2 };
    PlotView::Series ph { pl ("faza [stopnie / 10]"), r.freq, {}, th.accent, true };
    double prev = 0.0, offset = 0.0;
    for (const auto& z : r.data[0])
    {
        mag.y.push_back (20.0 * std::log10 (std::abs (z) + 1e-30));
        double a = std::arg (z) * 180.0 / MathConstants<double>::pi;
        if (! ph.y.empty()) { while (a + offset - prev > 180.0) offset -= 360.0; while (a + offset - prev < -180.0) offset += 360.0; }
        prev = a + offset;
        ph.y.push_back (prev / 10.0);
    }
    plot.setData ({ mag, ph }, true, false, "Hz", "dB", pl ("CHARAKTERYSTYKA CZĘSTOTLIWOŚCIOWA (.AC)"));
    status.setText (pl ("Charakterystyka .AC: 10 Hz - 100 kHz, 30 punktów na dekadę."), dontSendNotification);
}

void SchematicPage::runTran()
{
    double f = 1000.0;
    for (const auto& p : canvas.sch.parts)
        if (p.kind == sch::PartKind::VSignal) { double v = 0; if (mateo::circuit::SpiceParser::parseValue (p.model, v) && v > 0) f = v; }
    const double period = 1.0 / f;
    sch::NetlistOptions o;
    o.probePart = canvas.probePart;
    o.analyses.clear();
    const auto nl = canvas.sch.toNetlist (o);
    if (! nl.errors.empty()) { status.setText (pl (nl.errors.front().c_str()), dontSendNotification); return; }
    mateo::circuit::Circuit c;
    if (! mateo::circuit::SpiceParser::parse (nl.text, c).ok) return;
    c.finalize();
    std::vector<std::string> probes;
    const bool hasOut = nl.text.find ("V(out)") != std::string::npos;
    if (hasOut) probes.push_back ("V(out)");
    probes.push_back ("V(in)");
    std::string iprobe;
    if (! canvas.probePart.empty() && nl.currentProbe.count (canvas.probePart)) { iprobe = nl.currentProbe.at (canvas.probePart); probes.push_back (iprobe); }
    const auto r = c.transient (period / 200.0, period * 8.0, period * 5.0, probes);
    if (! r.ok) { status.setText (pl ("Analiza .TRAN nie powiodła się: ") + pl (r.message.c_str()), dontSendNotification); return; }
    std::vector<PlotView::Series> s;
    std::vector<double> tms;
    for (double t : r.time) tms.push_back (t * 1000.0);
    size_t k = 0;
    if (hasOut) s.push_back ({ "V(out) [V]", tms, r.data[k++], th.accent2 });
    s.push_back ({ "V(in) [V]", tms, r.data[k++], Colours::white.withAlpha (0.6f), true });
    if (! iprobe.empty())
    {
        std::vector<double> ma;
        double mx = 0.0, vx = 0.0;
        for (double v : r.data[k]) { ma.push_back (v * 1000.0); mx = std::max (mx, std::abs (v * 1000.0)); }
        for (const auto& d : r.data[0]) vx = std::max (vx, std::abs (d));
        // current scaled into the voltage window, the legend says by how much
        const double scale = mx > 1e-12 ? vx / mx : 1.0;
        for (auto& v : ma) v *= scale;
        s.push_back ({ "I(" + String (canvas.probePart) + ") [mA] x" + String (scale, 3), tms, ma, Colour (0xffffd84a) });
    }
    plot.setData (s, false, false, "ms", "V", pl ("OSCYLOSKOP: NAPIĘCIE I PRĄD (.TRAN)"));
    status.setText (pl ("Przebieg czasowy: 3 okresy po ustaleniu (5 okresów). Sonda prądu: zaznacz element i kliknij SONDA PRĄDU."), dontSendNotification);
}

void SchematicPage::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    auto top = r.removeFromTop (34);
    examples.setBounds (top.removeFromLeft (290).reduced (2, 3));
    newBtn.setBounds (top.removeFromLeft (70).reduced (2, 2));
    top.removeFromLeft (10);
    for (auto* b : { &opBtn, &acBtn, &tranBtn }) b->setBounds (top.removeFromLeft (98).reduced (2, 2));
    probeBtn.setBounds (top.removeFromLeft (120).reduced (2, 2));
    top.removeFromLeft (10);
    toLabBtn.setBounds (top.removeFromLeft (130).reduced (2, 2));
    audioBtn.setBounds (top.removeFromLeft (150).reduced (2, 2));
    r.removeFromTop (6);
    status.setBounds (r.removeFromBottom (22));
    auto bottom = r.removeFromBottom (220);
    plot.setBounds (bottom.reduced (2));
    r.removeFromBottom (6);
    toolArea = r.removeFromLeft (132);
    propArea = r.removeFromRight (262);
    canvas.setBounds (r.reduced (6, 0));

    auto ta = toolArea.reduced (12, 30);
    const int bh = jmin (26, ta.getHeight() / 17);
    for (auto* b : tools) b->setBounds (ta.removeFromTop (bh).reduced (0, 1));

    auto pa = propArea.reduced (16, 30);
    partTitle.setBounds (pa.removeFromTop (22));
    pa.removeFromTop (6);
    if (valueEd.isVisible())
    {
        valueLabel.setBounds (pa.removeFromTop (16));
        valueEd.setBounds (pa.removeFromTop (26));
        pa.removeFromTop (6);
    }
    if (freqEd.isVisible())
    {
        freqLabel.setBounds (pa.removeFromTop (16));
        freqEd.setBounds (pa.removeFromTop (26));
        pa.removeFromTop (6);
    }
    if (modelBox.isVisible())
    {
        modelLabel.setBounds (pa.removeFromTop (16));
        modelBox.setBounds (pa.removeFromTop (28));
        pa.removeFromTop (6);
    }
    descLabel.setBounds (pa.removeFromTop (74));
    pa.removeFromTop (6);
    auto row = pa.removeFromTop (30);
    rotateBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
    deleteBtn.setBounds (row.reduced (2));
}

void SchematicPage::paint (Graphics& g)
{
    plate (g, toolArea, th, pl ("ELEMENTY"), th.accent, 41);
    plate (g, propArea, th, pl ("WŁAŚCIWOŚCI"), th.accent2, 43);
}

//==============================================================================
// WORKSHOP PAGE
struct WorkshopPage::OptJob
{
    Progress p;
    ctools::OptResult result;
};

WorkshopPage::WorkshopPage (MateoProcessor& p) : proc (p)
{
    // ---- designer
    int id = 1;
    String lastKind;
    for (const auto& e : mateo::circuit::libraryEntries())
    {
        if (lastKind != e.kind) { partBox.addSectionHeading (String (e.kind)); lastKind = e.kind; }
        partBox.addItem (String (e.name) + "  -  " + pl (e.maker), id++);
    }
    partBox.onChange = [this] { loadPart (partBox.getSelectedItemIndex()); };
    saveBtn.onClick = [this] { saveUserPart(); };
    nameEd.setText ("MOJ_ELEMENT", false);
    nameLabel.setText (pl ("NAZWA NOWEGO ELEMENTU"), dontSendNotification);
    partDesc.setJustificationType (Justification::topLeft);
    for (auto* c : std::initializer_list<Component*> { &partBox, &partDesc, &curves, &nameEd, &nameLabel, &saveBtn }) addAndMakeVisible (c);

    // ---- failure lab
    for (int t = 0; t < static_cast<int> (ctools::FaultType::Count); ++t) faultBox.addItem (pl (ctools::faultNamePl (static_cast<ctools::FaultType> (t))), t + 1);
    faultBox.setSelectedId (1, dontSendNotification);
    faultBox.onChange = [this] { faultDesc.setText (pl (ctools::faultDescriptionPl (static_cast<ctools::FaultType> (jmax (0, faultBox.getSelectedId() - 1)))), dontSendNotification); };
    faultDesc.setJustificationType (Justification::topLeft);
    severity.setRange (0.0, 100.0, 1.0);
    severity.setValue (70.0, dontSendNotification);
    severity.setTextValueSuffix (" %");
    sevLabel.setText (pl ("STOPIEŃ ZUŻYCIA"), dontSendNotification);
    fromSchBtn.onClick = [this]
    {
        sch::Schematic s;
        const String saved = proc.uiState.getProperty ("schematic", String()).toString();
        if (saved.isEmpty() || ! s.deserialise (saved.toStdString())) s = sch::Schematic::example (2);
        setSource (String (s.toNetlist().text), pl ("schemat"));
    };
    fromLabBtn.onClick = [this] { setSource (proc.uiState.getProperty ("netlist", String()).toString(), "Circuit Lab"); };
    addFaultBtn.onClick = [this]
    {
        if (elementBox.getSelectedItemIndex() < 0) return;
        ctools::Fault f;
        f.type = static_cast<ctools::FaultType> (jmax (0, faultBox.getSelectedId() - 1));
        f.element = elementBox.getSelectedItemIndex() == 0 ? "*" : elementBox.getText().upToFirstOccurrenceOf (" ", false, false).toStdString();
        f.severity = severity.getValue() / 100.0;
        faults.push_back (f);
        std::vector<std::string> log;
        ctools::applyFaults (source.toStdString(), faults, &log);
        String t;
        for (const auto& l : log) t << pl (l.c_str()) << "\n";
        if (log.empty()) t = pl ("Ta usterka nie pasuje do wybranego elementu (np. wyschnięty elektrolit dotyczy kondensatorów od 1 µF).");
        faultList.setText (t, false);
        compare();
    };
    clearBtn.onClick = [this] { faults.clear(); faultList.clear(); compare(); };
    compareBtn.onClick = [this] { compare(); };
    audioBtn.onClick = [this]
    {
        proc.translateNetlist (faultyNetlist (true, pcbToggle.getToggleState()), true);
        sourceLabel.setText (pl ("Układ z usterkami tłumaczony na audio - posłuchaj w MATRYCY."), dontSendNotification);
    };
    pcbToggle.onClick = [this] { compare(); };
    for (auto* s : { &nodeCap, &padCap, &traceL }) s->onDragEnd = [this] { compare(); };
    nodeCap.setRange (0.0, 20.0, 0.1); nodeCap.setValue (3.0, dontSendNotification); nodeCap.setTextValueSuffix (" pF");
    padCap.setRange (0.0, 2.0, 0.05); padCap.setValue (0.3, dontSendNotification); padCap.setTextValueSuffix (" pF");
    traceL.setRange (0.0, 200.0, 1.0); traceL.setValue (20.0, dontSendNotification); traceL.setTextValueSuffix (" nH");
    nodeCapLabel.setText (pl ("WĘZEŁ - MASA"), dontSendNotification);
    padCapLabel.setText (pl ("MIĘDZY PADAMI"), dontSendNotification);
    traceLabel.setText (pl ("ŚCIEŻKA ZASIL."), dontSendNotification);
    faultList.setMultiLine (true); faultList.setReadOnly (true);
    for (auto* c : std::initializer_list<Component*> { &fromSchBtn, &fromLabBtn, &elementBox, &faultBox, &severity, &sevLabel, &faultDesc, &addFaultBtn, &clearBtn,
                                                       &faultList, &pcbToggle, &nodeCap, &padCap, &traceL, &nodeCapLabel, &padCapLabel, &traceLabel, &compareBtn,
                                                       &audioBtn, &comparePlot, &sourceLabel })
        addAndMakeVisible (c);

    // ---- optimizer
    targetType.addItem (pl ("Wzmocnienie [dB] przy częstotliwości"), 1);
    targetType.addItem (pl ("Napięcie DC w węźle [V]"), 2);
    targetType.addItem (pl ("Dolna częstotliwość graniczna [Hz]"), 3);
    targetType.addItem (pl ("Górna częstotliwość graniczna [Hz]"), 4);
    targetType.setSelectedId (1, dontSendNotification);
    seriesBox.addItem (pl ("Szereg E12"), 1); seriesBox.addItem (pl ("Szereg E24"), 2); seriesBox.addItem (pl ("Szereg E96 (1%)"), 3); seriesBox.addItem (pl ("Bez zaokrąglania"), 4);
    seriesBox.setSelectedId (2, dontSendNotification);
    varMin.setText ("100", false); varMax.setText ("1Meg", false);
    targetNode.setText ("out", false); targetValue.setText ("40", false); targetFreq.setText ("1k", false);
    varBox.onChange = [this]
    {
        const auto t = varBox.getText().trim();
        if (t.startsWithIgnoreCase ("C")) { varMin.setText ("100p", false); varMax.setText ("100u", false); }
        else if (t.startsWithIgnoreCase ("L")) { varMin.setText ("1u", false); varMax.setText ("1", false); }
        else { varMin.setText ("100", false); varMax.setText ("1Meg", false); }
    };
    for (auto* e : { &varMin, &varMax, &targetNode, &targetValue, &targetFreq }) e->setJustification (Justification::centred);
    optList.setMultiLine (true); optList.setReadOnly (true);
    optResult.setMultiLine (true); optResult.setReadOnly (true);
    addVarBtn.onClick = [this]
    {
        if (varBox.getSelectedItemIndex() < 0) return;
        double lo = 0, hi = 0;
        mateo::circuit::SpiceParser::parseValue (varMin.getText().toStdString(), lo);
        mateo::circuit::SpiceParser::parseValue (varMax.getText().toStdString(), hi);
        if (lo <= 0 || hi <= lo) { optResult.setText (pl ("Zakres: minimum musi być dodatnie i mniejsze od maksimum."), false); return; }
        vars.push_back ({ varBox.getText().upToFirstOccurrenceOf (" ", false, false).toStdString(), lo, hi });
        String t;
        for (const auto& v : vars) t << pl ("zmieniaj ") << String (v.element) << ": " << ctools::formatValue (v.lo) << " ... " << ctools::formatValue (v.hi) << "\n";
        for (const auto& tg : targets)
        {
            static const char* kinds[] = { "wzmocnienie", "napięcie DC", "dolna fg", "górna fg" };
            t << pl ("cel: ") << pl (kinds[static_cast<int> (tg.kind)]) << " V(" << String (tg.node) << ") = " << String (tg.value, 3)
              << (tg.kind == ctools::OptTarget::Kind::GainDb ? " @ " + String (ctools::formatValue (tg.freq)) + "Hz" : String()) << "\n";
        }
        optList.setText (t, false);
    };
    addTargetBtn.onClick = [this]
    {
        ctools::OptTarget t;
        t.kind = static_cast<ctools::OptTarget::Kind> (jmax (0, targetType.getSelectedId() - 1));
        t.node = targetNode.getText().trim().toStdString();
        mateo::circuit::SpiceParser::parseValue (targetValue.getText().toStdString(), t.value);
        mateo::circuit::SpiceParser::parseValue (targetFreq.getText().toStdString(), t.freq);
        targets.push_back (t);
        // refresh the list
        String txt;
        for (const auto& v : vars) txt << pl ("zmieniaj ") << String (v.element) << ": " << ctools::formatValue (v.lo) << " ... " << ctools::formatValue (v.hi) << "\n";
        for (const auto& tg : targets)
        {
            static const char* kinds[] = { "wzmocnienie", "napięcie DC", "dolna fg", "górna fg" };
            txt << pl ("cel: ") << pl (kinds[static_cast<int> (tg.kind)]) << " V(" << String (tg.node) << ") = " << String (tg.value, 3)
                << (tg.kind == ctools::OptTarget::Kind::GainDb ? " @ " + String (ctools::formatValue (tg.freq)) + "Hz" : String()) << "\n";
        }
        optList.setText (txt, false);
    };
    clearOptBtn.onClick = [this] { vars.clear(); targets.clear(); optList.clear(); optResult.clear(); };
    optBtn.onClick = [this] { startOptimise(); };
    applyBtn.onClick = [this]
    {
        if (optimisedNetlist.isEmpty()) return;
        proc.uiState.setProperty ("netlist", optimisedNetlist, nullptr);
        // values back into the schematic as well, if the circuit came from there
        if (sourceFrom == pl ("schemat"))
        {
            sch::Schematic s;
            if (s.deserialise (proc.uiState.getProperty ("schematic", String()).toString().toStdString()))
            {
                for (const auto& e : ctools::listElements (optimisedNetlist.toStdString()))
                    for (auto& part : s.parts)
                        if (String (part.name).equalsIgnoreCase (String (e.name)) && (e.kind == 'r' || e.kind == 'c' || e.kind == 'l'))
                        {
                            double v = 0;
                            if (mateo::circuit::SpiceParser::parseValue (e.value, v)) part.value = ctools::formatValue (v);
                        }
                proc.uiState.setProperty ("schematic", String (s.serialise()), nullptr);
            }
        }
        setSource (optimisedNetlist, sourceFrom);
        optResult.setText (optResult.getText() + pl ("\nZastosowano - netlista w CIRCUIT LAB") + (sourceFrom == pl ("schemat") ? pl (" i wartości na SCHEMACIE") : String()) + ".", false);
    };
    for (auto* c : std::initializer_list<Component*> { &varBox, &varMin, &varMax, &addVarBtn, &targetType, &targetNode, &targetValue, &targetFreq, &addTargetBtn,
                                                       &optList, &seriesBox, &optBtn, &applyBtn, &clearOptBtn, &bar, &optResult })
        addAndMakeVisible (c);

    partBox.setSelectedItemIndex (0, sendNotification);
    const String lab = proc.uiState.getProperty ("netlist", String()).toString();
    if (lab.isNotEmpty()) setSource (lab, "Circuit Lab"); else fromSchBtn.onClick();
    faultBox.onChange();
    themeChanged();
}

WorkshopPage::~WorkshopPage()
{
    stopTimer();
    if (job) job->p.cancel = true;
    if (worker.joinable()) worker.join();
}

void WorkshopPage::themeChanged()
{
    for (auto* pv : { &curves, &comparePlot }) { pv->setTheme (th); pv->setLed (th.accent2); }
    for (auto* l : { &partDesc, &nameLabel, &sevLabel, &nodeCapLabel, &padCapLabel, &traceLabel, &sourceLabel, &faultDesc }) styleLabel (*l, th, 10.5f);
    partDesc.setFont (mfont (10.5f));
    faultDesc.setFont (mfont (10.0f));
    for (auto& pu : paramUI) if (pu.label) styleLabel (*pu.label, th, 10.5f);
    pcbToggle.setColour (ToggleButton::textColourId, th.text);
}

void WorkshopPage::visibilityChanged()
{
    if (isShowing()) refreshElements();
}

void WorkshopPage::loadPart (int index)
{
    const auto& lib = mateo::circuit::libraryEntries();
    if (index < 0 || index >= static_cast<int> (lib.size())) return;
    const auto& e = lib[static_cast<size_t> (index)];
    partDesc.setText (pl (e.maker) + "  -  " + pl (e.description), dontSendNotification);
    std::string kind;
    const auto prm = ctools::modelParameters (e.name, kind);
    partKind = kind;
    nameEd.setText (String (e.name) + "_MOJ", false);
    struct Def { const char* key; const char* label; double lo, hi; bool log; };
    std::vector<Def> defs;
    if (kind == "D") defs = { { "IS", "PRĄD NASYCENIA IS [A]", 1e-18, 1e-5, true }, { "N", "WSPÓŁCZYNNIK N", 0.8, 2.5, false }, { "RS", "REZYSTANCJA RS [Ω]", 0.0, 50.0, false } };
    else if (kind == "NPN" || kind == "PNP") defs = { { "IS", "PRĄD NASYCENIA IS [A]", 1e-17, 1e-6, true }, { "BF", "WZMOCNIENIE β (BF)", 10.0, 2000.0, true }, { "VAF", "NAPIĘCIE EARLY'EGO [V]", 5.0, 300.0, true } };
    else if (kind == "NJF") defs = { { "VTO", "NAPIĘCIE PROGOWE [V]", -6.0, -0.2, false }, { "BETA", "BETA [A/V²]", 1e-4, 1e-2, true }, { "LAMBDA", "LAMBDA [1/V]", 0.0, 0.05, false } };
    else if (kind == "NMOS") defs = { { "VTO", "NAPIĘCIE PROGOWE [V]", 0.5, 5.0, false }, { "KP", "KP [A/V²]", 1e-5, 0.1, true }, { "LAMBDA", "LAMBDA [1/V]", 0.0, 0.05, false } };
    else if (kind == "TRIODE") defs = { { "MU", "WZMOCNIENIE μ", 5.0, 120.0, false }, { "EX", "WYKŁADNIK EX", 1.1, 1.6, false }, { "KG1", "KG1", 100.0, 3000.0, true }, { "KP", "KP", 50.0, 1000.0, true } };
    else defs = { { "GBW", "GBW [Hz]", 1e5, 1e8, true }, { "SR", "SLEW RATE [V/s]", 1e5, 1e8, true }, { "AOL", "AOL [dB]", 60.0, 140.0, false }, { "HEADROOM", "ZAPAS DO SZYNY [V]", 0.3, 3.0, false } };
    for (auto& pu : paramUI) { removeChildComponent (pu.slider.get()); removeChildComponent (pu.label.get()); }
    paramUI.clear();
    for (const auto& d : defs)
    {
        ParamUI pu;
        pu.key = d.key;
        pu.logScale = d.log;
        pu.slider = std::make_unique<Slider> (Slider::LinearHorizontal, Slider::TextBoxRight);
        pu.slider->setTextBoxStyle (Slider::TextBoxRight, false, 78, 20);
        double v = prm.count (d.key) ? prm.at (d.key) : (d.log ? std::sqrt (d.lo * d.hi) : 0.5 * (d.lo + d.hi));
        if (d.log)
        {
            pu.slider->setRange (std::log10 (d.lo), std::log10 (d.hi), 0.001);
            pu.slider->textFromValueFunction = [] (double x) { return String (ctools::formatValue (std::pow (10.0, x))); };
            pu.slider->valueFromTextFunction = [] (const String& t) { double y = 1; mateo::circuit::SpiceParser::parseValue (t.toStdString(), y); return std::log10 (std::max (1e-30, y)); };
            pu.slider->setValue (std::log10 (std::max (1e-30, v)), dontSendNotification);
        }
        else
        {
            pu.slider->setRange (d.lo, d.hi, (d.hi - d.lo) / 1000.0);
            pu.slider->setValue (v, dontSendNotification);
        }
        pu.slider->onValueChange = [this] { updateCurves(); };
        pu.label = std::make_unique<Label> ("", pl (d.label));
        styleLabel (*pu.label, th, 10.5f);
        addAndMakeVisible (*pu.slider);
        addAndMakeVisible (*pu.label);
        pu.slider->sendLookAndFeelChange();
        paramUI.push_back (std::move (pu));
    }
    resized();
    updateCurves();
}

void WorkshopPage::updateCurves()
{
    auto val = [this] (const char* key, double def)
    {
        for (const auto& pu : paramUI)
            if (pu.key == key) return pu.logScale ? std::pow (10.0, pu.slider->getValue()) : pu.slider->getValue();
        return def;
    };
    ctools::CurveFamily cf;
    if (partKind == "D") cf = ctools::diodeCurves (val ("IS", 1e-14), val ("N", 1.0), val ("RS", 0.0));
    else if (partKind == "NPN" || partKind == "PNP")
    {
        mateo::models::BjtParams b;
        b.is = val ("IS", 1e-14); b.bf = val ("BF", 100); b.vaf = val ("VAF", 100);
        cf = ctools::bjtCurves (b);
    }
    else if (partKind == "NJF")
    {
        mateo::models::JfetParams j;
        j.vto = val ("VTO", -2); j.beta = val ("BETA", 1e-3); j.lambda = val ("LAMBDA", 0.01);
        cf = ctools::jfetCurves (j);
    }
    else if (partKind == "NMOS") cf = ctools::mosfetCurves (val ("VTO", 2), val ("KP", 1e-3), val ("LAMBDA", 0.01));
    else if (partKind == "TRIODE")
    {
        auto t = mateo::models::triode12AX7();
        t.mu = val ("MU", 100); t.ex = val ("EX", 1.4); t.kg1 = val ("KG1", 1060); t.kp = val ("KP", 600);
        cf = ctools::triodeCurves (t);
    }
    else
    {
        // op-amp: open-loop gain against frequency (single pole) and the slew-limited full-power bandwidth
        const double gbw = val ("GBW", 3e6), aol = val ("AOL", 100), sr = val ("SR", 13e6), head = val ("HEADROOM", 1.5);
        cf.title = "Wzmocnienie w otwartej pętli i pasmo mocy (szyny ±15 V)";
        cf.xLabel = "Hz"; cf.yLabel = "dB";
        cf.names = { "Aol(f) [dB]", "pasmo mocy: max amplituda [dBV]" };
        cf.x.resize (2); cf.y.resize (2);
        const double fp = gbw / std::pow (10.0, aol / 20.0);
        for (int k = 0; k <= 80; ++k)
        {
            const double f = std::pow (10.0, 0.0 + 8.0 * k / 80.0);
            cf.x[0].push_back (f);
            cf.y[0].push_back (aol - 10.0 * std::log10 (1.0 + (f / fp) * (f / fp)));
            cf.x[1].push_back (f);
            cf.y[1].push_back (20.0 * std::log10 (std::min (15.0 - head, sr / (2.0 * MathConstants<double>::pi * f))));
        }
    }
    std::vector<PlotView::Series> s;
    for (size_t i = 0; i < cf.x.size(); ++i)
        s.push_back ({ pl (cf.names[i].c_str()), cf.x[i], cf.y[i], knobRingColour (static_cast<int> (i) * 2 + 1, th) });
    const bool opa = partKind == "OPAMP";
    curves.setData (s, opa, cf.logY, pl (cf.xLabel.c_str()), pl (cf.yLabel.c_str()), pl (cf.title.c_str()));
}

void WorkshopPage::saveUserPart()
{
    const String name = nameEd.getText().trim().toUpperCase().replaceCharacters (" -", "__");
    if (name.isEmpty()) return;
    std::map<std::string, double> prm;
    std::string kind;
    const auto& lib = mateo::circuit::libraryEntries();
    const int idx = partBox.getSelectedItemIndex();
    if (idx >= 0 && idx < static_cast<int> (lib.size())) prm = ctools::modelParameters (lib[static_cast<size_t> (idx)].name, kind);
    prm.erase ("EMISSION");
    for (const auto& pu : paramUI) prm[pu.key.toStdString()] = pu.logScale ? std::pow (10.0, pu.slider->getValue()) : pu.slider->getValue();
    const String card (ctools::modelCard (partKind.toStdString(), name.toStdString(), prm));
    // replace an older part of the same name
    String libText = proc.uiState.getProperty ("userLibrary", String()).toString();
    StringArray lines = StringArray::fromLines (libText);
    StringArray kept;
    bool skipping = false;
    for (const auto& l : lines)
    {
        auto t = StringArray::fromTokens (l, " ", "");
        if (t.size() >= 2 && (t[0].equalsIgnoreCase (".model") || t[0].equalsIgnoreCase (".subckt")) && t[1].equalsIgnoreCase (name)) { skipping = t[0].equalsIgnoreCase (".subckt"); continue; }
        if (skipping) { if (l.trim().equalsIgnoreCase (".ends")) skipping = false; continue; }
        if (l.trim().isNotEmpty()) kept.add (l);
    }
    kept.addLines (card);
    libText = kept.joinIntoString ("\n");
    proc.uiState.setProperty ("userLibrary", libText, nullptr);
    mateo::circuit::SpiceParser::setUserLibrary (libText.toStdString());
    partDesc.setText (pl ("Zapisano ") + name + pl (" - dostępny w netlistach i na SCHEMACIE (lista modeli).\n") + card.replace ("\n", "  "), dontSendNotification);
}

void WorkshopPage::setSource (const String& text, const String& from)
{
    source = text;
    sourceFrom = from;
    faults.clear();
    faultList.clear();
    refreshElements();
    sourceLabel.setText (pl ("Źródło: ") + from + "  (" + String (static_cast<int> (elements.size())) + pl (" elementów)"), dontSendNotification);
    compare();
}

void WorkshopPage::refreshElements()
{
    elements = ctools::listElements (source.toStdString());
    const String sel = elementBox.getText();
    elementBox.clear (dontSendNotification);
    varBox.clear (dontSendNotification);
    elementBox.addItem (pl ("* wszystkie pasujące"), 1);
    int id = 2, vid = 1;
    for (const auto& e : elements)
    {
        if (e.kind == 'v' && String (e.name).startsWithIgnoreCase ("VAM_")) continue;
        const String item = String (e.name) + "  " + String (e.value);
        elementBox.addItem (item, id++);
        if (e.kind == 'r' || e.kind == 'c' || e.kind == 'l') varBox.addItem (item, vid++);
    }
    elementBox.setText (sel.isNotEmpty() ? sel : elementBox.getItemText (0), dontSendNotification);
    // resistors first: the usual thing to optimise
    int pick = 0;
    for (int i = 0; i < varBox.getNumItems(); ++i) if (varBox.getItemText (i).startsWithIgnoreCase ("R")) { pick = i; break; }
    if (varBox.getNumItems() > 0) varBox.setSelectedItemIndex (pick, sendNotification);
}

String WorkshopPage::faultyNetlist (bool withFaults, bool withPcb) const
{
    std::string s = source.toStdString();
    if (withFaults && ! faults.empty()) s = ctools::applyFaults (s, faults);
    if (withPcb)
    {
        ctools::PcbOptions o;
        o.nodeCapPf = nodeCap.getValue(); o.padCapPf = padCap.getValue(); o.traceNh = traceL.getValue();
        s = ctools::addParasitics (s, o);
    }
    return s;
}

void WorkshopPage::compare()
{
    auto acOf = [] (const String& net, std::vector<double>& f, std::vector<double>& db) -> bool
    {
        mateo::circuit::Circuit c;
        if (! mateo::circuit::SpiceParser::parse (net.toStdString(), c).ok) return false;
        c.finalize();
        const auto r = c.ac (20, 10.0, 200000.0, { "V(out)" });
        if (! r.ok) return false;
        f = r.freq;
        db.clear();
        for (const auto& z : r.data[0]) db.push_back (20.0 * std::log10 (std::abs (z) + 1e-30));
        return true;
    };
    std::vector<double> f0, g0, f1, g1;
    if (! acOf (source, f0, g0)) { comparePlot.setMessage (pl ("PORÓWNANIE .AC"), pl ("układ musi mieć źródło z AC 1 i węzeł out")); return; }
    std::vector<PlotView::Series> s { { pl ("sprawny układ"), f0, g0, th.accent2 } };
    const bool pcb = pcbToggle.getToggleState();
    if (! faults.empty() || pcb)
        if (acOf (faultyNetlist (true, pcb), f1, g1))
            s.push_back ({ faults.empty() ? pl ("z pasożytami PCB") : (pcb ? pl ("z usterkami i pasożytami PCB") : pl ("z usterkami")), f1, g1, Colour (0xffff5a3a) });
    comparePlot.setData (s, true, false, "Hz", "dB", pl ("PORÓWNANIE: WZMOCNIENIE V(out)"));
}

void WorkshopPage::startOptimise()
{
    if (job != nullptr && ! job->p.done) return;
    if (worker.joinable()) worker.join();
    if (vars.empty() || targets.empty()) { optResult.setText (pl ("Dodaj co najmniej jeden element do zmiany i jeden cel."), false); return; }
    job = std::make_shared<OptJob>();
    auto j = job;
    const auto net = source.toStdString();
    const auto v = vars;
    const auto t = targets;
    const int series = seriesBox.getSelectedId() == 1 ? 12 : (seriesBox.getSelectedId() == 2 ? 24 : (seriesBox.getSelectedId() == 3 ? 96 : 0));
    worker = std::thread ([j, net, v, t, series]
    {
        j->result = ctools::optimise (net, v, t, series, [j] (float p) { j->p.value = p; return ! j->p.cancel.load(); });
        j->p.done = true;
    });
    optResult.setText (pl ("Optymalizuję... (symulacja układu dla każdego kroku)"), false);
    startTimerHz (15);
}

void WorkshopPage::timerCallback()
{
    if (job == nullptr) { stopTimer(); return; }
    progress = job->p.value.load();
    if (! job->p.done) return;
    stopTimer();
    if (worker.joinable()) worker.join();
    const auto& r = job->result;
    String txt;
    if (! r.ok) txt = pl ("Nie udało się: ") + pl (r.message.c_str());
    else
    {
        txt << pl ("Wynik (") << r.evaluations << pl (" symulacji):\n");
        for (size_t i = 0; i < vars.size() && i < r.snapped.size(); ++i)
            txt << String (vars[i].element) << " = " << ctools::formatValue (r.snapped[i]) << pl ("  (ciągłe ") << ctools::formatValue (r.continuous[i]) << ")\n";
        static const char* kinds[] = { "wzmocnienie", "napięcie DC", "dolna fg", "górna fg" };
        for (size_t i = 0; i < targets.size() && i < r.achieved.size(); ++i)
            txt << pl (kinds[static_cast<int> (targets[i].kind)]) << ": " << pl ("cel ") << String (targets[i].value, 3) << pl (", osiągnięto ") << String (r.achieved[i], 3) << "\n";
        optimisedNetlist = String (r.netlist);
    }
    optResult.setText (txt, false);
    progress = 1.0;
}

void WorkshopPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    const int w = (r.getWidth() - 16) / 3;
    col1 = r.removeFromLeft (w); r.removeFromLeft (8);
    col2 = r.removeFromLeft (w); r.removeFromLeft (8);
    col3 = r;

    auto a = col1.reduced (16, 30);
    partBox.setBounds (a.removeFromTop (28));
    a.removeFromTop (4);
    partDesc.setBounds (a.removeFromTop (40));
    for (auto& pu : paramUI)
    {
        pu.label->setBounds (a.removeFromTop (15));
        pu.slider->setBounds (a.removeFromTop (24));
        a.removeFromTop (2);
    }
    auto save = a.removeFromBottom (30);
    nameLabel.setBounds (a.removeFromBottom (16));
    a.removeFromBottom (4);
    saveBtn.setBounds (save.removeFromRight (180).reduced (2));
    nameEd.setBounds (save.reduced (2, 3));
    curves.setBounds (a.reduced (0, 4));

    auto b = col2.reduced (16, 30);
    sourceLabel.setBounds (b.removeFromTop (18));
    auto srcRow = b.removeFromTop (30);
    fromSchBtn.setBounds (srcRow.removeFromLeft (srcRow.getWidth() / 2).reduced (2));
    fromLabBtn.setBounds (srcRow.reduced (2));
    b.removeFromTop (4);
    auto row = b.removeFromTop (28);
    elementBox.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 1));
    faultBox.setBounds (row.reduced (2, 1));
    faultDesc.setBounds (b.removeFromTop (30));
    auto sev = b.removeFromTop (24);
    sevLabel.setBounds (sev.removeFromLeft (120));
    severity.setBounds (sev);
    auto btns = b.removeFromTop (30);
    addFaultBtn.setBounds (btns.removeFromLeft (btns.getWidth() * 2 / 3).reduced (2));
    clearBtn.setBounds (btns.reduced (2));
    faultList.setBounds (b.removeFromTop (54).reduced (2));
    b.removeFromTop (4);
    pcbToggle.setBounds (b.removeFromTop (24));
    for (auto [s, l] : { std::pair<Slider*, Label*> { &nodeCap, &nodeCapLabel }, { &padCap, &padCapLabel }, { &traceL, &traceLabel } })
    {
        auto rr = b.removeFromTop (22);
        l->setBounds (rr.removeFromLeft (120));
        s->setBounds (rr);
    }
    b.removeFromTop (4);
    auto cmp = b.removeFromTop (30);
    compareBtn.setBounds (cmp.removeFromLeft (cmp.getWidth() / 2).reduced (2));
    audioBtn.setBounds (cmp.reduced (2));
    comparePlot.setBounds (b.reduced (0, 4));

    auto c = col3.reduced (16, 30);
    varBox.setBounds (c.removeFromTop (28).reduced (0, 1));
    auto mm = c.removeFromTop (28);
    varMin.setBounds (mm.removeFromLeft (80).reduced (2));
    varMax.setBounds (mm.removeFromLeft (80).reduced (2));
    addVarBtn.setBounds (mm.reduced (2));
    c.removeFromTop (6);
    targetType.setBounds (c.removeFromTop (28).reduced (0, 1));
    auto tr = c.removeFromTop (28);
    targetNode.setBounds (tr.removeFromLeft (70).reduced (2));
    targetValue.setBounds (tr.removeFromLeft (70).reduced (2));
    targetFreq.setBounds (tr.removeFromLeft (70).reduced (2));
    addTargetBtn.setBounds (tr.reduced (2));
    c.removeFromTop (4);
    optList.setBounds (c.removeFromTop (90).reduced (2));
    auto opt = c.removeFromTop (30);
    seriesBox.setBounds (opt.removeFromLeft (150).reduced (2, 2));
    optBtn.setBounds (opt.removeFromLeft (opt.getWidth() / 2).reduced (2));
    clearOptBtn.setBounds (opt.reduced (2));
    bar.setBounds (c.removeFromTop (22).reduced (2));
    applyBtn.setBounds (c.removeFromBottom (32).reduced (2));
    optResult.setBounds (c.reduced (2, 4));
}

void WorkshopPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("PROJEKTANT KOMPONENTÓW"), th.accent, 51);
    plate (g, col2, th, pl ("LABORATORIUM USTEREK + PCB"), Colour (0xffff5a3a), 53);
    plate (g, col3, th, pl ("OPTYMALIZATOR WARTOŚCI"), th.accent2, 57);
}

//==============================================================================
// CALIBRATION PAGE
struct CalibrationPage::Job
{
    enum Kind { Fit, Identify, Bench } kind = Fit;
    Progress p;
    mateo::engine::lab::FitResult fit;
    mateo::engine::lab::HwFeatures before;
    std::vector<mateo::engine::lab::IdMatch> ranks;
    std::vector<mateo::engine::lab::BenchRow> bench;
};

CalibrationPage::CalibrationPage (MateoProcessor& p) : proc (p)
{
    saveSigBtn.onClick = [this] { saveSignal(); };
    loadBtn.onClick = [this] { loadRecording(); };
    demoBtn.onClick = [this] { demoRecording(); };
    fitBtn.onClick = [this] { startFit(); };
    applyBtn.onClick = [this] { applyFit(); };
    idBtn.onClick = [this] { startIdentify(); };
    useBestBtn.onClick = [this]
    {
        if (ranks.empty()) return;
        proc.setParam (params::kMode, 0.0f);
        proc.setParam (params::kModel, static_cast<float> (static_cast<int> (ranks.front().model)));
        status.setText (pl ("Ustawiono model: ") + modelTitlePl (ranks.front().model) + pl (". Teraz możesz uczyć się urządzenia (krok 3)."), dontSendNotification);
    };
    benchBtn.onClick = [this] { startBenchmark(); };
    for (auto* c : std::initializer_list<Component*> { &saveSigBtn, &loadBtn, &demoBtn, &fitBtn, &applyBtn, &idBtn, &useBestBtn, &benchBtn, &status, &fitText, &respPlot, &thdPlot, &bar })
        addAndMakeVisible (c);
    status.setJustificationType (Justification::topLeft);
    fitText.setJustificationType (Justification::topLeft);
    status.setText (pl ("1. Zapisz sygnał testowy i odtwórz go przez prawdziwe urządzenie (bez innych efektów).\n2. Nagraj wyjście urządzenia i wczytaj plik WAV.\n"
                        "3. Rozpoznaj obwód, potem ucz się - wtyczka znajdzie ustawienia, które dają te same pomiary."), dontSendNotification);
    respPlot.setMessage (pl ("CHARAKTERYSTYKA CZĘSTOTLIWOŚCIOWA"), pl ("wczytaj nagranie albo użyj nagrania demonstracyjnego"));
    thdPlot.setMessage (pl ("ZNIEKSZTAŁCENIA I KOMPRESJA W FUNKCJI POZIOMU"), {});
    themeChanged();
}

CalibrationPage::~CalibrationPage()
{
    stopTimer();
    if (job) job->p.cancel = true;
    if (worker.joinable()) worker.join();
}

void CalibrationPage::themeChanged()
{
    for (auto* pv : { &respPlot, &thdPlot }) { pv->setTheme (th); pv->setLed (th.accent2); }
    styleLabel (status, th, 11.0f, false);
    styleLabel (fitText, th, 11.0f, true);
}

void CalibrationPage::saveSignal()
{
    const double fs = proc.currentSampleRate() > 0 ? proc.currentSampleRate() : 48000.0;
    chooser = std::make_unique<FileChooser> (pl ("Zapisz sygnał testowy"), File::getSpecialLocation (File::userDocumentsDirectory)
                                             .getChildFile ("Mateo sygnal testowy " + String (roundToInt (fs)) + " Hz.wav"), "*.wav");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this, fs] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        f = f.withFileExtension ("wav");
        f.deleteFile();
        const auto sig = mateo::engine::lab::makeCalibrationSignal (fs);
        AudioBuffer<float> b (1, static_cast<int> (sig.size()));
        for (size_t i = 0; i < sig.size(); ++i) b.setSample (0, static_cast<int> (i), static_cast<float> (sig[i]));
        WavAudioFormat wav;
        std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
        auto w = wav.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (fs).withNumChannels (1).withBitsPerSample (24));
        if (w == nullptr) { status.setText (pl ("Nie można zapisać pliku."), dontSendNotification); return; }
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        status.setText (pl ("Zapisano: ") + f.getFullPathName() + pl ("\nOdtwórz go przez urządzenie i nagraj wyjście (ta sama częstotliwość próbkowania, bez normalizacji)."), dontSendNotification);
    });
}

void CalibrationPage::loadRecording()
{
    chooser = std::make_unique<FileChooser> (pl ("Wczytaj nagranie ze sprzętu"), File::getSpecialLocation (File::userDocumentsDirectory), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) { status.setText (pl ("Nie rozpoznano formatu pliku."), dontSendNotification); return; }
        const int n = static_cast<int> (jmin<int64> (rd->lengthInSamples, static_cast<int64> (rd->sampleRate * 60.0)));
        AudioBuffer<float> b (static_cast<int> (rd->numChannels), n);
        rd->read (&b, 0, n, 0, true, true);
        std::vector<double> mono (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
        {
            double s = 0.0;
            for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i);
            mono[static_cast<size_t> (i)] = s / jmax (1, b.getNumChannels());
        }
        setRecording (mono, rd->sampleRate, f.getFileName());
    });
}

void CalibrationPage::demoRecording()
{
    // a hidden "real device": pushed tube preamp, 4 dB hotter output, interface latency and hiss
    const double fs = 48000.0;
    mateo::engine::EngineParams dev;
    dev.model = mateo::engine::ModelId::TubePreampAX7;
    dev.drive = 0.78; dev.harmonics = 0.7; dev.outputTrimDb = 4.0; dev.noise = 0.3; dev.oversampling = 2;
    const auto sig = mateo::engine::lab::makeCalibrationSignal (fs);
    std::vector<double> l, r;
    mateo::engine::lab::render (dev, fs, sig, sig, l, r);
    std::vector<double> rec (l.size() + 4000, 0.0);
    Random rnd (5);
    for (size_t i = 0; i < rec.size(); ++i)
    {
        rec[i] = 2e-5 * (rnd.nextFloat() - 0.5f);
        if (i >= 1537 && i - 1537 < l.size()) rec[i] += l[i - 1537];
    }
    setRecording (rec, fs, pl ("nagranie demonstracyjne (ukryte urządzenie)"));
}

void CalibrationPage::setRecording (const std::vector<double>& rec, double fs, const String& name)
{
    target = mateo::engine::lab::analyseCalibration (rec, fs);
    targetFs = fs;
    recordingName = name;
    hasTarget = target.ok;
    hasFit = false;
    ranks.clear();
    if (! target.ok) { status.setText (pl ("Analiza nagrania nie powiodła się: ") + pl (target.message.c_str()), dontSendNotification); return; }
    status.setText (pl ("Wczytano: ") + name + "\n" + pl ("opóźnienie ") + samplesPl (target.delay) + " (" + String (1000.0 * target.delay / fs, 1)
                    + " ms), " + (target.inverted ? pl ("odwrócona faza, ") : String()) + pl ("szum ") + String (target.noiseDbfs, 1) + " dBFS, "
                    + pl ("wzmocnienie ") + String (target.gainDb.front(), 1) + " dB", dontSendNotification);
    showFeatures();
    repaint();
}

void CalibrationPage::showFeatures()
{
    std::vector<PlotView::Series> rs { { pl ("urządzenie"), target.freqs, target.respDb, Colour (0xffff7a3a) } };
    std::vector<PlotView::Series> ts { { pl ("urządzenie: THD [%]"), target.levelsDb, target.thdPct, Colour (0xffff7a3a) } };
    if (hasFit)
    {
        rs.push_back ({ pl ("wtyczka przed uczeniem"), before.freqs, before.respDb, Colours::white.withAlpha (0.55f), true });
        rs.push_back ({ pl ("wtyczka po uczeniu"), fit.fitted.freqs, fit.fitted.respDb, th.accent2 });
        ts.push_back ({ pl ("przed uczeniem"), before.levelsDb, before.thdPct, Colours::white.withAlpha (0.55f), true });
        ts.push_back ({ pl ("po uczeniu"), fit.fitted.levelsDb, fit.fitted.thdPct, th.accent2 });
    }
    respPlot.setData (rs, true, false, "Hz", pl ("dB względem 1 kHz"), pl ("CHARAKTERYSTYKA CZĘSTOTLIWOŚCIOWA"));
    thdPlot.setData (ts, false, true, pl ("poziom wejścia [dBFS]"), "THD [%]", pl ("ZNIEKSZTAŁCENIA W FUNKCJI POZIOMU (1 kHz)"));
}

void CalibrationPage::startFit()
{
    if (! hasTarget) { status.setText (pl ("Najpierw wczytaj nagranie (albo nagranie demonstracyjne)."), dontSendNotification); return; }
    if (job != nullptr && ! job->p.done) return;
    if (worker.joinable()) worker.join();
    job = std::make_shared<Job>();
    job->kind = Job::Fit;
    auto j = job;
    const auto t = target;
    const double fs = targetFs;
    const auto start = proc.currentEngineParams();
    worker = std::thread ([j, t, fs, start]
    {
        auto p0 = start;
        p0.noise = 0; p0.drift = 0; p0.randomization = 0; p0.oversampling = 2; p0.highQuality = false; p0.stereoRealism = 0; p0.matching = true;
        if (p0.autoGain == 2) p0.autoGain = 1;
        j->before = mateo::engine::lab::measureEngineFeatures (p0, fs);
        j->fit = mateo::engine::lab::fitToHardware (t, start, fs, [j] (float v, const std::string& m)
        {
            j->p.value = v;
            { std::lock_guard<std::mutex> lk (j->p.lock); j->p.message = pl (m.c_str()); }
            return ! j->p.cancel.load();
        }, 60);
        j->p.done = true;
    });
    status.setText (pl ("Uczenie: wtyczka odtwarza sygnał testowy z różnymi ustawieniami i porównuje pomiary z urządzeniem..."), dontSendNotification);
    startTimerHz (10);
}

void CalibrationPage::startIdentify()
{
    if (! hasTarget) { status.setText (pl ("Najpierw wczytaj nagranie (albo nagranie demonstracyjne)."), dontSendNotification); return; }
    if (job != nullptr && ! job->p.done) return;
    if (worker.joinable()) worker.join();
    job = std::make_shared<Job>();
    job->kind = Job::Identify;
    auto j = job;
    const auto t = target;
    const double fs = targetFs;
    worker = std::thread ([j, t, fs]
    {
        j->ranks = mateo::engine::lab::identifyCircuit (t, fs, [j] (float v, const std::string& m)
        {
            j->p.value = v;
            { std::lock_guard<std::mutex> lk (j->p.lock); j->p.message = String::fromUTF8 (m.c_str()); }
            return ! j->p.cancel.load();
        });
        j->p.done = true;
    });
    startTimerHz (10);
}

void CalibrationPage::startBenchmark()
{
    if (job != nullptr && ! job->p.done) return;
    if (worker.joinable()) worker.join();
    job = std::make_shared<Job>();
    job->kind = Job::Bench;
    auto j = job;
    const double fs = proc.currentSampleRate() > 0 ? proc.currentSampleRate() : 48000.0;
    worker = std::thread ([j, fs]
    {
        j->bench = mateo::engine::lab::benchmark (fs, 0.25, [j] (float v, const std::string& m)
        {
            j->p.value = v;
            { std::lock_guard<std::mutex> lk (j->p.lock); j->p.message = String::fromUTF8 (m.c_str()); }
            return ! j->p.cancel.load();
        });
        j->p.done = true;
    });
    startTimerHz (10);
}

void CalibrationPage::timerCallback()
{
    if (job == nullptr) { stopTimer(); return; }
    progress = job->p.value.load();
    {
        std::lock_guard<std::mutex> lk (job->p.lock);
        if (job->p.message.isNotEmpty() && ! job->p.done) status.setText (job->p.message, dontSendNotification);
    }
    if (! job->p.done) return;
    stopTimer();
    if (worker.joinable()) worker.join();
    progress = 1.0;
    if (job->kind == Job::Fit)
    {
        fit = job->fit;
        before = job->before;
        hasFit = fit.ok;
        String t;
        for (const auto& l : fit.log) t << pl (l.c_str()) << "\n";
        fitText.setText (t, dontSendNotification);
        status.setText (pl (fit.message.c_str()) + pl (". Kliknij ZASTOSUJ DO WTYCZKI, aby przenieść ustawienia na pokrętła."), dontSendNotification);
        showFeatures();
    }
    else if (job->kind == Job::Identify)
    {
        ranks = job->ranks;
        status.setText (ranks.empty() ? pl ("przerwano") : pl ("Najbardziej podobny obwód: ") + modelTitlePl (ranks.front().model) + " (" + num (ranks.front().similarity, 0) + " %)",
                        dontSendNotification);
    }
    else
    {
        bench = job->bench;
        status.setText (pl ("Benchmark zakończony: procent jednego rdzenia procesora dla stereo w czasie rzeczywistym."), dontSendNotification);
    }
    repaint();
}

void CalibrationPage::applyFit()
{
    if (! hasFit) return;
    const auto& p = fit.params;
    proc.setParam (params::kDrive, static_cast<float> (p.drive * 100.0));
    proc.setParam (params::kHarmonics, static_cast<float> (p.harmonics * 100.0));
    proc.setParam (params::kLoad, static_cast<float> (p.load * 100.0));
    proc.setParam (params::kTransformer, static_cast<float> (p.transformer * 100.0));
    proc.setParam (params::kSag, static_cast<float> (p.sag * 100.0));
    proc.setParam (params::kOutTrim, static_cast<float> (p.outputTrimDb));
    status.setText (pl ("Ustawienia przeniesione na pokrętła - porównaj z urządzeniem (A/B)."), dontSendNotification);
}

void CalibrationPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 52 / 100);
    r.removeFromLeft (8);
    col2 = r.removeFromTop (r.getHeight() / 2 + 20);
    r.removeFromTop (8);
    col3 = r;

    auto a = col1.reduced (16, 30);
    auto row = a.removeFromTop (30);
    saveSigBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
    loadBtn.setBounds (row.reduced (2));
    row = a.removeFromTop (30);
    demoBtn.setBounds (row.removeFromLeft (row.getWidth() / 3).reduced (2));
    fitBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
    applyBtn.setBounds (row.reduced (2));
    bar.setBounds (a.removeFromTop (22).reduced (2));
    status.setBounds (a.removeFromTop (48));
    auto bottom = a.removeFromBottom (92);
    fitText.setBounds (bottom);
    respPlot.setBounds (a.removeFromTop (a.getHeight() / 2).reduced (0, 3));
    thdPlot.setBounds (a.reduced (0, 3));

    auto b = col2.reduced (16, 30);
    auto br = b.removeFromTop (30);
    idBtn.setBounds (br.removeFromLeft (br.getWidth() / 2).reduced (2));
    useBestBtn.setBounds (br.reduced (2));
    rankArea = b.reduced (0, 6);

    auto c = col3.reduced (16, 30);
    benchBtn.setBounds (c.removeFromTop (30).removeFromLeft (240).reduced (2));
    benchArea = c.reduced (0, 6);
}

void CalibrationPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("DOPASOWANIE DO SPRZĘTU (UCZENIE)"), th.accent, 61);
    plate (g, col2, th, pl ("IDENTYFIKACJA OBWODU"), th.accent2, 63);
    plate (g, col3, th, pl ("BENCHMARK SILNIKA (CPU)"), Colour (0xffffc12a), 67);

    // ranking
    auto inner = render::drawDisplayWindow (g, rankArea.toFloat(), th, th.accent2);
    auto rr = inner.reduced (12.0f, 10.0f);
    if (ranks.empty())
        render::drawGlowText (g, hasTarget ? pl ("kliknij ROZPOZNAJ OBWÓD - nagranie porównywane z każdym modelem") : pl ("najpierw wczytaj nagranie"),
                              rr, mfont (11.5f, true), th.accent2, Justification::centred, 0.5f);
    else
    {
        const float rh = jmin (24.0f, rr.getHeight() / static_cast<float> (jmin<size_t> (8, ranks.size())));
        for (size_t i = 0; i < ranks.size() && i < 8; ++i)
        {
            auto row = rr.removeFromTop (rh).reduced (0.0f, 2.0f);
            const auto col = i == 0 ? th.accent2 : knobRingColour (static_cast<int> (i) + 3, th);
            g.setColour (Colours::white.withAlpha (0.85f));
            g.setFont (mfont (11.0f, true));
            g.drawText (String (static_cast<int> (i) + 1) + ". " + modelTitlePl (ranks[i].model), row.removeFromLeft (rr.getWidth() * 0.45f), Justification::centredLeft);
            auto barR = row.reduced (4.0f, 3.0f);
            g.setColour (col.withAlpha (0.12f));
            g.fillRoundedRectangle (barR, 3.0f);
            const float f = static_cast<float> (ranks[i].similarity / 100.0);
            g.setColour (col.withAlpha (0.3f));
            g.fillRoundedRectangle (barR.withWidth (barR.getWidth() * f).expanded (2.0f), 4.0f);
            g.setColour (col);
            g.fillRoundedRectangle (barR.withWidth (barR.getWidth() * f), 3.0f);
            g.setFont (mfont (10.0f, true));
            g.setColour (Colours::black.withAlpha (0.8f));
            g.drawText (num (ranks[i].similarity, 0) + " %  (wyst. " + String (roundToInt (ranks[i].drive * 100)) + " %)", barR.reduced (6.0f, 0.0f).translated (0.8f, 0.8f), Justification::centredLeft);
            g.setColour (Colours::white);
            g.drawText (num (ranks[i].similarity, 0) + " %  (wyst. " + String (roundToInt (ranks[i].drive * 100)) + " %)", barR.reduced (6.0f, 0.0f), Justification::centredLeft);
        }
    }
    render::drawGlass (g, inner, 4.0f, 0.6f);

    // benchmark table
    auto bi = render::drawDisplayWindow (g, benchArea.toFloat(), th, Colour (0xffffc12a));
    auto br = bi.reduced (12.0f, 8.0f);
    if (bench.empty())
        render::drawGlowText (g, pl ("procent rdzenia CPU dla stereo 48 kHz przy nadpróbkowaniu x1 / x2 / x4 / x8"), br, mfont (11.5f, true), Colour (0xffffc12a), Justification::centred, 0.5f);
    else
    {
        const float rh = br.getHeight() / static_cast<float> (bench.size() + 1);
        auto head = br.removeFromTop (rh);
        g.setColour (Colours::white.withAlpha (0.7f));
        g.setFont (mfont (10.0f, true));
        auto hn = head.removeFromLeft (br.getWidth() * 0.40f);
        g.drawText ("MODEL", hn, Justification::centredLeft);
        const float cw = head.getWidth() / 4.0f;
        for (int k = 0; k < 4; ++k) g.drawText ("x" + String (1 << k), head.removeFromLeft (cw), Justification::centred);
        double mx = 1.0;
        for (const auto& b : bench) mx = std::max (mx, b.cpu[3]);
        for (const auto& b : bench)
        {
            auto row = br.removeFromTop (rh);
            g.setColour (Colours::white.withAlpha (0.85f));
            g.setFont (mfont (9.5f, true));
            g.drawFittedText (String::fromUTF8 (b.name.c_str()), row.removeFromLeft (br.getWidth() * 0.40f).toNearestInt(), Justification::centredLeft, 1, 0.7f);
            for (int k = 0; k < 4; ++k)
            {
                auto cell = row.removeFromLeft (cw).reduced (3.0f, 2.0f);
                const float f = static_cast<float> (std::min (1.0, b.cpu[k] / std::max (1.0, mx)));
                const Colour c = b.cpu[k] < 25.0 ? Colour (0xff2ee860) : (b.cpu[k] < 60.0 ? Colour (0xffffc12a) : Colour (0xffff4a3a));
                g.setColour (c.withAlpha (0.15f));
                g.fillRoundedRectangle (cell, 2.0f);
                g.setColour (c.withAlpha (0.8f));
                g.fillRoundedRectangle (cell.withWidth (cell.getWidth() * f), 2.0f);
                g.setColour (Colours::white);
                g.setFont (mfont (9.0f, true));
                g.drawText (num (b.cpu[k], b.cpu[k] < 10.0 ? 1 : 0) + "%", cell, Justification::centred);
            }
        }
    }
    render::drawGlass (g, bi, 4.0f, 0.6f);
}

} // namespace mateo::gui
