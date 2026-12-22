// M∞ Mateo Infinity Pro - logo drawing
#include "Logo.h"

#include <cmath>

namespace mateo::gui
{

using namespace juce;

namespace
{
    const Colour kBlue (0xff1e9bff), kBlueDeep (0xff0a5cff), kBlueHot (0xffd6f1ff);

    Path letterM()
    {
        Path p;
        p.startNewSubPath (0.17f, 0.60f);
        p.lineTo (0.17f, 0.17f);
        p.lineTo (0.30f, 0.17f);
        p.lineTo (0.50f, 0.40f);
        p.lineTo (0.70f, 0.17f);
        p.lineTo (0.83f, 0.17f);
        p.lineTo (0.83f, 0.60f);
        p.lineTo (0.71f, 0.60f);
        p.lineTo (0.71f, 0.36f);
        p.lineTo (0.50f, 0.58f);
        p.lineTo (0.29f, 0.36f);
        p.lineTo (0.29f, 0.60f);
        p.closeSubPath();
        return p;
    }

    Path infinity (float cx, float cy, float a)
    {
        // lemniscate of Bernoulli
        Path p;
        const int n = 160;
        for (int i = 0; i <= n; ++i)
        {
            const float t = MathConstants<float>::twoPi * static_cast<float> (i) / n;
            const float s = std::sin (t), c = std::cos (t), d = 1.0f + s * s;
            const float x = cx + a * c / d, y = cy + a * s * c / d;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        p.closeSubPath();
        return p;
    }

    Path wave (float x0, float x1, float cy, float amp)
    {
        Path p;
        const int n = 220;
        for (int i = 0; i <= n; ++i)
        {
            const float u = static_cast<float> (i) / n;
            const float x = x0 + (x1 - x0) * u;
            const float env = std::sin (MathConstants<float>::pi * u);
            const float y = cy - amp * env * env * std::sin (MathConstants<float>::twoPi * 7.0f * u) * (0.55f + 0.45f * std::cos (MathConstants<float>::twoPi * 2.0f * u));
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    }
}

void drawInfinityLogo (Graphics& g, Rectangle<float> r)
{
    const float side = jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (side, side);
    const auto toR = AffineTransform::scale (side).translated (r.getX(), r.getY());
    const float px = 1.0f / side;   // one pixel in unit space

    // black glass badge with a chrome rim
    auto badge = r.reduced (side * 0.02f);
    const float rad = side * 0.2f;
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (badge.translated (side * 0.015f, side * 0.03f), rad);
    ColourGradient rim (Colour (0xfff4f6f9), badge.getX(), badge.getY(), Colour (0xff3a3e45), badge.getRight(), badge.getBottom(), false);
    rim.addColour (0.45, Colour (0xffaab0b8));
    rim.addColour (0.55, Colour (0xff6c727b));
    g.setGradientFill (rim);
    g.fillRoundedRectangle (badge, rad);
    auto glass = badge.reduced (side * 0.035f);
    ColourGradient bg (Colour (0xff20242b), glass.getCentreX(), glass.getY(), Colour (0xff040506), glass.getCentreX(), glass.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (glass, rad * 0.8f);
    // blue light from below
    ColourGradient glow (kBlueDeep.withAlpha (0.38f), glass.getCentreX(), glass.getY() + glass.getHeight() * 0.8f,
                         kBlueDeep.withAlpha (0.0f), glass.getCentreX(), glass.getY() + glass.getHeight() * 0.25f, true);
    g.setGradientFill (glow);
    g.fillRoundedRectangle (glass, rad * 0.8f);

    // audio wave through the infinity sign
    auto w = wave (0.10f, 0.90f, 0.77f, 0.075f);
    w.applyTransform (toR);
    g.setColour (kBlue.withAlpha (0.25f));
    g.strokePath (w, PathStrokeType (side * 0.03f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (kBlue.brighter (0.4f).withAlpha (0.85f));
    g.strokePath (w, PathStrokeType (jmax (1.0f, side * 0.011f), PathStrokeType::curved, PathStrokeType::rounded));

    // infinity: glow, body, hot core
    auto inf = infinity (0.5f, 0.77f, 0.30f);
    inf.applyTransform (toR);
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (kBlue.withAlpha (0.12f * (4 - i)));
        g.strokePath (inf, PathStrokeType (side * (0.03f + 0.022f * i), PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (kBlue);
    g.strokePath (inf, PathStrokeType (side * 0.042f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (kBlueHot);
    g.strokePath (inf, PathStrokeType (jmax (1.0f, side * 0.013f), PathStrokeType::curved, PathStrokeType::rounded));

    // chrome M: drop shadow, dark bevel edge, chrome face, top highlight
    auto m = letterM();
    auto shadow = m;
    shadow.applyTransform (AffineTransform::translation (0.012f, 0.02f).followedBy (toR));
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillPath (shadow);
    auto edge = m;
    edge.applyTransform (AffineTransform::translation (0.0f, 0.012f).followedBy (toR));
    g.setColour (Colour (0xff24272d));
    g.fillPath (edge);
    auto face = m;
    face.applyTransform (toR);
    const float y0 = r.getY() + 0.17f * side, y1 = r.getY() + 0.60f * side;
    ColourGradient chrome (Colours::white, 0.0f, y0, Colour (0xff8d949e), 0.0f, y1, false);
    chrome.addColour (0.28, Colour (0xffd3d8df));
    chrome.addColour (0.47, Colour (0xff616873));
    chrome.addColour (0.53, Colour (0xff272b31));
    chrome.addColour (0.64, Colour (0xff9aa3ae));
    chrome.addColour (0.86, Colour (0xffeef1f5));
    g.setGradientFill (chrome);
    g.fillPath (face);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.strokePath (face, PathStrokeType (jmax (0.6f, side * 0.006f)));
    // blue reflection along the bottom edge of the M
    ColourGradient refl (kBlue.withAlpha (0.0f), 0.0f, y1 - side * 0.12f, kBlue.withAlpha (0.45f), 0.0f, y1, false);
    g.setGradientFill (refl);
    g.fillPath (face);
    ignoreUnused (px);

    // glass sheen
    Path sheen;
    sheen.addRoundedRectangle (glass.getX(), glass.getY(), glass.getWidth(), glass.getHeight() * 0.42f, rad * 0.8f);
    ColourGradient gl (Colours::white.withAlpha (0.16f), glass.getCentreX(), glass.getY(), Colours::white.withAlpha (0.0f), glass.getCentreX(), glass.getY() + glass.getHeight() * 0.42f, false);
    g.setGradientFill (gl);
    g.fillPath (sheen);
}

Image renderInfinityIcon (int size)
{
    Image img (Image::ARGB, size, size, true);
    Graphics g (img);
    drawInfinityLogo (g, Rectangle<float> (0.0f, 0.0f, static_cast<float> (size), static_cast<float> (size)));
    return img;
}

} // namespace mateo::gui
