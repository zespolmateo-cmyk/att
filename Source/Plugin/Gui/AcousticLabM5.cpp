// M∞ Mateo Infinity Pro - ACOUSTIC LAB (etap M5): the container of the four subpages and
// ANALIZA (room, background noise, decay, reflections, resonances), OCENA EBU / ITU, KOREKCJA
#include "Pages.h"
#include "../PluginProcessor.h"

#include <algorithm>
#include <cmath>

namespace mateo::gui
{

using namespace juce;
namespace ac = mateo::acoustic;
namespace mon = mateo::monitor;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a), kPink (0xffff6aa8), kGrey (0xff9aa0a8);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }

    void lines (Graphics& g, Rectangle<float> r, const StringArray& ls, Colour c, float size = 10.5f)
    {
        const float lh = size + 5.5f;
        for (const auto& l : ls)
        {
            if (r.getHeight() < lh * 0.8f) break;
            render::drawGlowText (g, l, r.removeFromTop (lh), mfont (size, true), c, Justification::centredLeft, 0.45f);
        }
    }

    String n2 (double v, int d) { return d <= 0 ? String (roundToInt (v)) : String (v, d).replaceCharacter ('.', ','); }
    String sgn (double v, int d) { return (v > 0.0 ? "+" : "") + n2 (v, d); }
    String hzText (double hz) { return hz >= 1000.0 ? n2 (hz / 1000.0, hz >= 10000.0 ? 0 : 1) + " kHz" : n2 (hz, 0) + " Hz"; }
    String u8 (const std::string& s) { return String::fromUTF8 (s.c_str()); }
    Colour speakerColour (int i) { return i == 0 ? kBlue : (i == 1 ? kPink : kGreen); }
    Colour verdictColour (ac::Verdict v) { return v == ac::Verdict::Pass ? kGreen : (v == ac::Verdict::Warn ? kAmber : (v == ac::Verdict::Fail ? kRed : kGrey)); }
    double parseNum (const String& t) { return t.trim().replaceCharacter (',', '.').getDoubleValue(); }

    // log-frequency plot frame; returns the inner plot rectangle
    Rectangle<float> frame (Graphics& g, Rectangle<float> inner, const Theme& th, double fLo, double fHi, double y0, double y1, double yStep, const String& yUnit)
    {
        auto plot = inner.reduced (40.0f, 22.0f).withTrimmedTop (6.0f).withTrimmedRight (-22.0f);
        auto X = [&] (double f) { return plot.getX() + plot.getWidth() * static_cast<float> (std::log (f / fLo) / std::log (fHi / fLo)); };
        auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((v - y0) / (y1 - y0)); };
        g.setFont (mfont (9.0f, true));
        for (double v = y0; v <= y1 + 1e-9; v += yStep)
        {
            g.setColour (th.screenGrid);
            g.drawHorizontalLine (roundToInt (Y (v)), plot.getX(), plot.getRight());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (n2 (v, std::abs (yStep) < 1.0 ? 1 : 0) + yUnit, Rectangle<float> (plot.getX() - 40.0f, Y (v) - 6.0f, 37.0f, 12.0f), Justification::centredRight);
        }
        for (double f : { 20.0, 31.5, 50.0, 63.0, 100.0, 125.0, 200.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 5000.0, 8000.0, 10000.0, 16000.0, 20000.0 })
        {
            if (f < fLo * 0.99 || f > fHi * 1.01) continue;
            const bool major = f == 20.0 || f == 50.0 || f == 100.0 || f == 200.0 || f == 500.0 || f == 1000.0 || f == 2000.0 || f == 5000.0 || f == 10000.0 || f == 20000.0
                               || (fHi < 1000.0 && (f == 31.5 || f == 63.0 || f == 125.0 || f == 250.0));
            if (! major) continue;
            g.setColour (th.screenGrid.withAlpha (0.8f));
            g.drawVerticalLine (roundToInt (X (f)), plot.getY(), plot.getBottom());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (f >= 1000.0 ? n2 (f / 1000.0, 0) + "k" : n2 (f, f < 40.0 ? 1 : 0), Rectangle<float> (X (f) - 18.0f, plot.getBottom() + 2.0f, 36.0f, 11.0f), Justification::centred);
        }
        return plot;
    }

    void curve (Graphics& g, Rectangle<float> plot, const std::vector<double>& hz, const std::vector<double>& db, double fLo, double fHi, double y0, double y1,
                Colour c, float width, bool dashed = false)
    {
        if (hz.empty() || hz.size() != db.size()) return;
        Path p;
        bool started = false;
        for (size_t i = 0; i < hz.size(); ++i)
        {
            if (hz[i] < fLo || hz[i] > fHi) continue;
            const float x = plot.getX() + plot.getWidth() * static_cast<float> (std::log (hz[i] / fLo) / std::log (fHi / fLo));
            const float y = plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (y0, y1, db[i]) - y0) / (y1 - y0));
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        }
        if (dashed)
        {
            const float d[] = { 5.0f, 4.0f };
            PathStrokeType (width).createDashedStroke (p, p, d, 2);
            g.setColour (c);
            g.fillPath (p);
            return;
        }
        if (width > 1.5f)
        {
            g.setColour (c.withAlpha (0.22f));
            g.strokePath (p, PathStrokeType (width * 2.6f));
        }
        g.setColour (c);
        g.strokePath (p, PathStrokeType (width));
    }

    void legend (Graphics& g, Rectangle<float> plot, const std::vector<std::pair<String, Colour>>& items)
    {
        float lx = plot.getRight() - 4.0f;
        for (int i = static_cast<int> (items.size()) - 1; i >= 0; --i)
        {
            const auto& it = items[static_cast<size_t> (i)];
            const float w = 18.0f + GlyphArrangement::getStringWidth (mfont (9.5f, true), it.first);
            auto box = Rectangle<float> (lx - w, plot.getY() + 2.0f, w, 13.0f);
            g.setColour (it.second);
            g.fillRect (box.removeFromLeft (12.0f).reduced (1.0f, 5.0f));
            g.setFont (mfont (9.5f, true));
            g.drawText (it.first, box.withTrimmedLeft (4.0f), Justification::centredLeft);
            lx -= w + 8.0f;
        }
    }

    void noData (Graphics& g, Rectangle<float> r, const String& text, Colour c)
    {
        g.setColour (c.withAlpha (0.75f));
        g.setFont (mfont (11.0f, true));
        g.drawFittedText (text, r.reduced (20.0f).toNearestInt(), Justification::centred, 4, 0.85f);
    }

    void speakerButtons (TextButton* b, const AcousticSession& s, int selected)
    {
        for (int i = 0; i < 3; ++i)
        {
            b[i].setButtonText (i < static_cast<int> (s.speakers.size()) ? s.speakers[static_cast<size_t> (i)].name : String ("-"));
            b[i].setToggleState (i == selected, dontSendNotification);
        }
    }
}

//==============================================================================
// container
AcousticLabPage::AcousticLabPage (MateoProcessor& p) : proc (p), measure (p), analysis (p), assessment (p), correction (p)
{
    tabs.addTab ("POMIAR", Colours::transparentBlack, &measure, false);
    tabs.addTab ("ANALIZA", Colours::transparentBlack, &analysis, false);
    tabs.addTab (pl ("OCENA EBU / ITU"), Colours::transparentBlack, &assessment, false);
    tabs.addTab ("KOREKCJA", Colours::transparentBlack, &correction, false);
    tabs.setTabBarDepth (28);
    tabs.getTabbedButtonBar().getProperties().set ("wide", true);
    tabs.setCurrentTabIndex (jlimit (0, 3, static_cast<int> (proc.uiState.getProperty ("acSub", 0))));
    listener.onChange = [this] { proc.uiState.setProperty ("acSub", tabs.getCurrentTabIndex(), nullptr); };
    tabs.getTabbedButtonBar().addChangeListener (&listener);
    addAndMakeVisible (tabs);
}

AcousticLabPage::~AcousticLabPage() { tabs.getTabbedButtonBar().removeChangeListener (&listener); }

void AcousticLabPage::refresh (engine::AnalogEngine& e)
{
    if (auto* pg = dynamic_cast<Page*> (tabs.getCurrentContentComponent())) pg->refresh (e);
}

void AcousticLabPage::themeChanged()
{
    for (auto* pg : std::initializer_list<Page*> { &measure, &analysis, &assessment, &correction }) pg->setTheme (th);
}

void AcousticLabPage::resized() { tabs.setBounds (getLocalBounds()); }

//==============================================================================
// ANALIZA
RoomAnalysisPage::RoomAnalysisPage (MateoProcessor& p) : proc (p)
{
    dimLabel.setText (pl ("WYMIARY POMIESZCZENIA [m]:  DŁUGOŚĆ (od głośników) × SZEROKOŚĆ × WYSOKOŚĆ"), dontSendNotification);
    dimLabel.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (dimLabel);
    auto& s = proc.acousticSession();
    for (auto* e : { &lenEd, &widEd, &heiEd })
    {
        e->setInputRestrictions (6, "0123456789,.");
        e->setJustification (Justification::centred);
        e->onReturnKey = [this] { commitDims(); };
        e->onFocusLost = [this] { commitDims(); };
        addAndMakeVisible (e);
    }
    lenEd.setText (s.dims.length > 0.0 ? n2 (s.dims.length, 2) : String(), false);
    widEd.setText (s.dims.width > 0.0 ? n2 (s.dims.width, 2) : String(), false);
    heiEd.setText (s.dims.height > 0.0 ? n2 (s.dims.height, 2) : String(), false);
    lenEd.setTextToShowWhenEmpty (pl ("długość"), kGrey);
    widEd.setTextToShowWhenEmpty (pl ("szerokość"), kGrey);
    heiEd.setTextToShowWhenEmpty (pl ("wysokość"), kGrey);

    noiseBtn.onClick = [this]
    {
        String err;
        if (proc.deviceManager() == nullptr) { noiseMsg = pl ("Pomiar szumu działa w programie Standalone."); return; }
        if (! proc.acoustic().attached()) { noiseMsg = pl ("Najpierw wybierz wejście mikrofonu (POMIAR)."); return; }
        if (! proc.startNoiseMeasurement (err)) noiseMsg = err;
        else noiseMsg = pl ("Cisza w pomieszczeniu: mierzę 10 s ...");
    };
    noiseBtn.setTooltip (pl ("10 sekund ciszy: mikrofon mierzy szum tła w pasmach oktawowych (krzywe NR)."));
    addAndMakeVisible (noiseBtn);
    for (int i = 0; i < 3; ++i)
    {
        spkBtns[i].setClickingTogglesState (true);
        spkBtns[i].setRadioGroupId (6301);
        spkBtns[i].onClick = [this, i] { if (spkBtns[i].getToggleState()) { speaker = i; repaint(); } };
        addAndMakeVisible (spkBtns[i]);
    }
}

void RoomAnalysisPage::themeChanged()
{
    dimLabel.setFont (mfont (10.5f, true));
    dimLabel.setColour (Label::textColourId, th.text);
    for (auto& b : spkBtns) b.setColour (TextButton::buttonOnColourId, kBlue);
}

void RoomAnalysisPage::commitDims()
{
    auto& s = proc.acousticSession();
    const ac::RoomDimensions d { parseNum (lenEd.getText()), parseNum (widEd.getText()), parseNum (heiEd.getText()) };
    if (std::abs (d.length - s.dims.length) < 1e-9 && std::abs (d.width - s.dims.width) < 1e-9 && std::abs (d.height - s.dims.height) < 1e-9) return;
    s.dims = d;
    proc.acousticSessionChanged();
}

void RoomAnalysisPage::update()
{
    data = proc.acousticSession().assessmentInput();
    assessment = ac::assessRoom (data);
    shownRevision = proc.acousticRevision();
    speakerButtons (spkBtns, proc.acousticSession(), speaker);
}

void RoomAnalysisPage::refresh (engine::AnalogEngine&)
{
    if (proc.collectNoiseMeasurement())
    {
        const auto& s = proc.acousticSession();
        noiseMsg = pl ("Szum tła zmierzony: NR ") + n2 (std::ceil (ac::noiseRating (s.noiseOctaves)), 0) + (s.noiseCalibrated ? String() : pl (" (bez kalibracji - wartości względne)"));
    }
    if (proc.acousticRevision() != shownRevision) update();
    noiseBtn.setEnabled (proc.deviceManager() != nullptr && ! proc.noiseMeasurementRunning() && ! proc.acoustic().busy());
    repaint();
}

void RoomAnalysisPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 30 / 100);
    r.removeFromLeft (8);
    col2 = r.removeFromLeft (r.getWidth() * 48 / 100);
    r.removeFromLeft (8);
    col3 = r;
    auto a = col1.reduced (16, 30);
    dimLabel.setBounds (a.removeFromTop (16));
    {
        auto x = a.removeFromTop (26);
        const int w = (x.getWidth() - 12) / 3;
        lenEd.setBounds (x.removeFromLeft (w));
        x.removeFromLeft (6);
        widEd.setBounds (x.removeFromLeft (w));
        x.removeFromLeft (6);
        heiEd.setBounds (x);
    }
    a.removeFromTop (6);
    roomArea = a.removeFromTop (a.getHeight() * 46 / 100);
    a.removeFromTop (8);
    noiseBtn.setBounds (a.removeFromTop (28));
    a.removeFromTop (6);
    noiseArea = a;
    auto b = col2.reduced (16, 30);
    decayArea = b.removeFromTop (b.getHeight() * 58 / 100);
    b.removeFromTop (8);
    tableArea = b;
    auto c = col3.reduced (16, 30);
    {
        auto x = c.removeFromTop (26);
        for (int i = 0; i < 3; ++i) { spkBtns[i].setBounds (x.removeFromLeft (64)); x.removeFromLeft (4); }
    }
    c.removeFromTop (6);
    etcArea = c.removeFromTop (c.getHeight() * 52 / 100);
    c.removeFromTop (8);
    resArea = c;
}

void RoomAnalysisPage::drawRoom (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    auto a = inner.reduced (12.0f, 8.0f);
    const auto& d = data.dims;
    StringArray ls;
    if (! d.valid())
    {
        ls.add (pl ("Wpisz wymiary: policzę objętość, nominalny"));
        ls.add (pl ("czas pogłosu (BS.1116), częstotliwość Schroedera"));
        ls.add (pl ("i mody pomieszczenia do 200 Hz."));
        lines (g, a, ls, kAmber);
        return;
    }
    const double tNom = 0.25 * std::cbrt (d.volume() / 100.0);
    ls.add (pl ("objętość ") + n2 (d.volume(), 1) + pl (" m³,  podłoga ") + n2 (d.floorArea(), 1) + pl (" m²"));
    ls.add (pl ("nominalne Tm (BS.1116): ") + n2 (tNom, 2) + " s" + (assessment.tmMeasured > 0.0 ? pl (",  zmierzone ") + n2 (assessment.tmMeasured, 2) + " s" : String()));
    const double fsch = ac::schroederFrequency (assessment.tmMeasured > 0.0 ? assessment.tmMeasured : tNom, d.volume());
    ls.add (pl ("częstotliwość Schroedera: ") + n2 (fsch, 0) + pl (" Hz (poniżej: mody)"));
    lines (g, a.removeFromTop (3 * 16.0f), ls, kAmber);
    a.removeFromTop (4.0f);
    g.setFont (mfont (9.5f, true));
    g.setColour (kAmber.withAlpha (0.8f));
    g.drawText (pl ("MODY DO 200 Hz  (o = osiowy, s = styczny, u = ukośny)"), a.removeFromTop (14.0f), Justification::centredLeft);
    const auto modes = ac::roomModes (d, 200.0);
    const float lh = 13.5f;
    const int perCol = jmax (1, static_cast<int> (a.getHeight() / lh));
    const float cw = a.getWidth() / 3.0f;
    int shown = 0;
    for (const auto& m : modes)
    {
        if (shown >= perCol * 3) break;
        const int c = shown / perCol, row = shown % perCol;
        const char* kind = m.kind == 1 ? "o" : (m.kind == 2 ? "s" : "u");
        g.setColour (m.kind == 1 ? kAmber : kAmber.withAlpha (0.6f));
        g.drawText (n2 (m.hz, 1) + " Hz " + kind + " (" + String (m.nx) + "," + String (m.ny) + "," + String (m.nz) + ")",
                    Rectangle<float> (a.getX() + c * cw, a.getY() + row * lh, cw, lh), Justification::centredLeft);
        ++shown;
    }
}

void RoomAnalysisPage::drawNoise (Graphics& g, Rectangle<float> r)
{
    const auto& s = proc.acousticSession();
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    render::drawGlowText (g, pl ("SZUM TŁA W PASMACH OKTAWOWYCH") + (s.noiseOctaves.empty() ? String() : (s.noiseCalibrated ? pl ("  [dB SPL]") : pl ("  [dB względne]"))),
                          inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kGreen, Justification::topLeft, 0.6f);
    if (noiseMsg.isNotEmpty() || s.noiseOctaves.empty())
    {
        auto msgR = inner.reduced (10.0f, 6.0f).withTrimmedTop (16.0f).withHeight (28.0f);
        g.setFont (mfont (9.5f, true));
        g.setColour (kGreen.withAlpha (0.85f));
        g.drawFittedText (noiseMsg.isNotEmpty() ? noiseMsg : pl ("Nie zmierzono. W ciszy kliknij ZMIERZ SZUM TŁA (wyłącz wentylatory, jeśli możesz)."),
                          msgR.toNearestInt(), Justification::topLeft, 2, 0.85f);
    }
    if (s.noiseOctaves.size() != 9) return;
    auto plot = inner.reduced (36.0f, 20.0f).withTrimmedTop (30.0f);
    const double y0 = -10.0, y1 = 70.0;
    auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (y0, y1, v) - y0) / (y1 - y0)); };
    g.setFont (mfont (9.0f, true));
    for (double v = 0.0; v <= 60.0; v += 20.0)
    {
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (roundToInt (Y (v)), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (n2 (v, 0), Rectangle<float> (plot.getX() - 34.0f, Y (v) - 6.0f, 30.0f, 12.0f), Justification::centredRight);
    }
    const auto centres = ac::noiseOctaveCentres();
    const float bw = plot.getWidth() / 9.0f;
    for (int nr : { 10, 15, 25 })
    {
        Path p;
        for (int b = 0; b < 9; ++b)
        {
            const float x = plot.getX() + (b + 0.5f) * bw, y = Y (ac::nrCurveLevel (b, nr));
            if (b == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        const Colour c = nr == 10 ? kGreen : (nr == 15 ? kAmber : kRed);
        g.setColour (c.withAlpha (0.8f));
        g.strokePath (p, PathStrokeType (1.2f));
        g.drawText ("NR " + String (nr), Rectangle<float> (plot.getRight() - 40.0f, Y (ac::nrCurveLevel (8, nr)) - 12.0f, 40.0f, 11.0f), Justification::centredRight);
    }
    for (int b = 0; b < 9; ++b)
    {
        const double v = s.noiseOctaves[static_cast<size_t> (b)];
        const double nr = ac::nrOfBand (b, v);
        const Colour c = nr <= 10.0 ? kGreen : (nr <= 15.0 ? kAmber : kRed);
        auto bar = Rectangle<float> (plot.getX() + b * bw + bw * 0.22f, Y (v), bw * 0.56f, plot.getBottom() - Y (v));
        g.setColour (c.withAlpha (0.55f));
        g.fillRect (bar);
        g.setColour (Colours::white.withAlpha (0.55f));
        g.drawText (centres[static_cast<size_t> (b)] >= 1000.0 ? n2 (centres[static_cast<size_t> (b)] / 1000.0, 0) + "k" : n2 (centres[static_cast<size_t> (b)], centres[static_cast<size_t> (b)] < 40.0 ? 1 : 0),
                    Rectangle<float> (plot.getX() + b * bw, plot.getBottom() + 2.0f, bw, 11.0f), Justification::centred);
    }
}

void RoomAnalysisPage::drawDecay (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    render::drawGlowText (g, pl ("CZAS POGŁOSU T20 W OKTAWACH  (pole: tolerancja BS.1116 wokół Tm)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kBlue, Justification::topLeft, 0.6f);
    std::vector<const ac::AssessedSpeaker*> mains;
    for (const auto& s : data.speakers) if (! s.isSub && ! s.decay.empty()) mains.push_back (&s);
    if (mains.empty()) { noData (g, inner, pl ("Brak pomiarów. Zmierz głośniki w zakładce POMIAR."), kBlue); return; }
    const auto centres = ac::decayOctaveCentres();
    double top = 0.6;
    for (const auto* s : mains) for (const auto& d : s->decay) if (d.reliable) top = std::max (top, d.t60());
    top = std::ceil (top * 1.25 * 10.0) / 10.0;
    auto plot = inner.reduced (40.0f, 22.0f).withTrimmedTop (8.0f);
    auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> (jlimit (0.0, top, v) / top); };
    g.setFont (mfont (9.0f, true));
    const double step = top > 1.2 ? 0.4 : 0.2;
    for (double v = 0.0; v <= top + 1e-9; v += step)
    {
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (roundToInt (Y (v)), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (n2 (v, 1) + " s", Rectangle<float> (plot.getX() - 40.0f, Y (v) - 6.0f, 36.0f, 12.0f), Justification::centredRight);
    }
    const float bw = plot.getWidth() / static_cast<float> (centres.size());
    const double ref = assessment.tmNominal > 0.0 ? assessment.tmNominal : assessment.tmMeasured;
    if (ref > 0.0)
    {
        Path band;
        for (size_t b = 0; b < centres.size(); ++b) { const float x = plot.getX() + (b + 0.5f) * bw; const float y = Y (ref + ac::rtUpperS (centres[b])); if (b == 0) band.startNewSubPath (x, y); else band.lineTo (x, y); }
        for (size_t b = centres.size(); b-- > 0;) band.lineTo (plot.getX() + (b + 0.5f) * bw, Y (ref + ac::rtLowerS (centres[b])));
        band.closeSubPath();
        g.setColour (kGreen.withAlpha (0.16f));
        g.fillPath (band);
        g.setColour (kGreen.withAlpha (0.6f));
        g.drawHorizontalLine (roundToInt (Y (ref)), plot.getX(), plot.getRight());
    }
    const float each = bw * 0.7f / static_cast<float> (mains.size());
    for (size_t b = 0; b < centres.size(); ++b)
    {
        for (size_t k = 0; k < mains.size(); ++k)
        {
            const auto& d = mains[k]->decay[b];
            auto x = plot.getX() + b * bw + bw * 0.15f + k * each;
            if (! d.reliable)
            {
                g.setColour (Colours::white.withAlpha (0.3f));
                g.drawText ("-", Rectangle<float> (x, plot.getBottom() - 14.0f, each, 12.0f), Justification::centred);
                continue;
            }
            g.setColour (speakerColour (static_cast<int> (k)).withAlpha (0.75f));
            g.fillRect (Rectangle<float> (x + 1.0f, Y (d.t60()), each - 2.0f, plot.getBottom() - Y (d.t60())));
        }
        g.setColour (Colours::white.withAlpha (0.55f));
        g.drawText (centres[b] >= 1000.0 ? n2 (centres[b] / 1000.0, 0) + "k" : n2 (centres[b], 0), Rectangle<float> (plot.getX() + b * bw, plot.getBottom() + 2.0f, bw, 11.0f), Justification::centred);
    }
    std::vector<std::pair<String, Colour>> lg;
    for (size_t k = 0; k < mains.size(); ++k) lg.push_back ({ u8 (mains[k]->name), speakerColour (static_cast<int> (k)) });
    legend (g, plot, lg);
    if (ref > 0.0)
        render::drawGlowText (g, (assessment.tmNominal > 0.0 ? pl ("linia: Tm nominalne ") : pl ("linia: Tm zmierzone ")) + n2 (ref, 2) + " s",
                              Rectangle<float> (plot.getX() + 4.0f, plot.getY() + 2.0f, 200.0f, 13.0f), mfont (9.5f, true), kGreen, Justification::centredLeft, 0.5f);
}

void RoomAnalysisPage::drawDecayTable (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    auto a = inner.reduced (12.0f, 8.0f);
    const ac::AssessedSpeaker* s = nullptr;
    for (const auto& x : data.speakers) if (! x.isSub && ! x.decay.empty()) { s = &x; break; }
    if (s == nullptr) return;
    const auto centres = ac::decayOctaveCentres();
    const float cols[] = { 0.0f, 0.16f, 0.32f, 0.48f, 0.64f, 0.82f };
    const char* heads[] = { "PASMO", "EDT", "T20", "T30", "ZAKRES", "" };
    g.setFont (mfont (9.5f, true));
    g.setColour (kBlue.withAlpha (0.85f));
    auto head = a.removeFromTop (14.0f);
    g.drawText (pl ("GŁOŚNIK ") + u8 (s->name) + pl (" - średnia pozycji (ISO 3382, Schroeder)"), head, Justification::centredLeft);
    head = a.removeFromTop (14.0f);
    for (int i = 0; i < 5; ++i) g.drawText (pl (heads[i]), Rectangle<float> (head.getX() + head.getWidth() * cols[i], head.getY(), head.getWidth() * 0.16f, 14.0f), Justification::centredLeft);
    const float lh = jmin (15.0f, a.getHeight() / static_cast<float> (centres.size()));
    for (size_t b = 0; b < centres.size() && b < s->decay.size(); ++b)
    {
        const auto& d = s->decay[b];
        auto row = a.removeFromTop (lh);
        const String cells[] = { hzText (centres[b]), d.edt > 0 ? n2 (d.edt, 2) + " s" : String ("-"), d.t20 > 0 ? n2 (d.t20, 2) + " s" : String ("-"),
                                 d.t30 > 0 ? n2 (d.t30, 2) + " s" : String ("-"), n2 (d.dynamicRangeDb, 0) + " dB" };
        for (int i = 0; i < 5; ++i)
            render::drawGlowText (g, cells[i], Rectangle<float> (row.getX() + row.getWidth() * cols[i], row.getY(), row.getWidth() * 0.16f, row.getHeight()), mfont (10.0f, true),
                                  i == 2 && ! d.reliable ? kAmber : kBlue, Justification::centredLeft, 0.4f);
        if (! d.reliable) render::drawGlowText (g, pl ("za mały odstęp"), Rectangle<float> (row.getX() + row.getWidth() * cols[5], row.getY(), row.getWidth() * 0.18f, row.getHeight()), mfont (9.0f, true), kAmber, Justification::centredLeft, 0.3f);
    }
}

void RoomAnalysisPage::drawEtc (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    render::drawGlowText (g, pl ("ODBICIA 1-8 kHz WZGLĘDEM DŹWIĘKU BEZPOŚREDNIEGO  (do 15 ms: co najmniej -10 dB)"),
                          inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (9.5f, true), kAmber, Justification::topLeft, 0.6f);
    if (speaker >= static_cast<int> (data.speakers.size()) || ! data.speakers[static_cast<size_t> (speaker)].reflections.valid)
    {
        noData (g, inner, pl ("Brak odpowiedzi impulsowej tego głośnika."), kAmber);
        return;
    }
    const auto& R = data.speakers[static_cast<size_t> (speaker)].reflections;
    auto plot = inner.reduced (40.0f, 22.0f).withTrimmedTop (8.0f).withTrimmedRight (-20.0f);
    const double t0 = -2.0, t1 = 50.0, y0 = -50.0, y1 = 0.0;
    auto X = [&] (double t) { return plot.getX() + plot.getWidth() * static_cast<float> ((t - t0) / (t1 - t0)); };
    auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (y0, y1, v) - y0) / (y1 - y0)); };
    g.setColour (kRed.withAlpha (0.08f));
    g.fillRect (Rectangle<float> (X (1.0), Y (0.0), X (15.0) - X (1.0), Y (-10.0) - Y (0.0)));
    g.setFont (mfont (9.0f, true));
    for (double v = y0; v <= y1; v += 10.0)
    {
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (roundToInt (Y (v)), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (n2 (v, 0), Rectangle<float> (plot.getX() - 36.0f, Y (v) - 6.0f, 32.0f, 12.0f), Justification::centredRight);
    }
    for (double t = 0.0; t <= t1; t += 10.0)
    {
        g.setColour (th.screenGrid);
        g.drawVerticalLine (roundToInt (X (t)), plot.getY(), plot.getBottom());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (n2 (t, 0) + " ms", Rectangle<float> (X (t) - 22.0f, plot.getBottom() + 2.0f, 44.0f, 11.0f), Justification::centred);
    }
    g.setColour (kRed.withAlpha (0.8f));
    g.drawLine (X (1.0), Y (-10.0), X (15.0), Y (-10.0), 1.4f);
    g.drawVerticalLine (roundToInt (X (15.0)), Y (0.0), Y (-10.0));
    Path p;
    for (size_t i = 0; i < R.etcDb.size(); ++i)
    {
        const double t = R.etcStartMs + i * R.etcStepMs;
        if (t > t1) break;
        const float x = X (t), y = Y (R.etcDb[i]);
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (kAmber.withAlpha (0.85f));
    g.strokePath (p, PathStrokeType (1.0f));
    // labels: every reflection inside 15 ms (up to three) and the strongest later one; labels never overlap
    std::vector<ac::Reflection> early, late;
    for (const auto& x : R.reflections) (x.delayMs <= 15.0 ? early : late).push_back (x);
    auto louder = [] (const ac::Reflection& a, const ac::Reflection& b) { return a.levelDb > b.levelDb; };
    std::sort (early.begin(), early.end(), louder);
    std::sort (late.begin(), late.end(), louder);
    if (early.size() > 3) early.resize (3);
    if (late.size() > 1) late.resize (1);
    early.insert (early.end(), late.begin(), late.end());
    std::vector<Rectangle<float>> used;
    for (const auto& x : early)
    {
        if (x.delayMs > t1) continue;
        const Colour c = x.delayMs <= 15.0 && x.levelDb > -10.0 ? kRed : Colours::white;
        g.setColour (c);
        g.fillEllipse (X (x.delayMs) - 3.0f, Y (x.levelDb) - 3.0f, 6.0f, 6.0f);
        auto box = Rectangle<float> (jmin (X (x.delayMs) + 5.0f, plot.getRight() - 150.0f), Y (x.levelDb) - 14.0f, 150.0f, 11.0f);
        for (int guard = 0; guard < 6; ++guard)
        {
            bool hit = false;
            for (const auto& u : used) if (u.intersects (box)) hit = true;
            if (! hit) break;
            box = box.translated (0.0f, 12.0f);
        }
        used.push_back (box);
        g.drawText (n2 (x.delayMs, 1) + " ms  " + n2 (x.levelDb, 1) + " dB  (+" + n2 (x.extraPathM, 2) + " m)", box, Justification::centredLeft);
    }
}

void RoomAnalysisPage::drawResonances (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kPink);
    auto a = inner.reduced (12.0f, 8.0f);
    render::drawGlowText (g, pl ("REZONANSE I WCIĘCIA PONIŻEJ 300 Hz (średnia pozycji)"), a.removeFromTop (14.0f), mfont (10.0f, true), kPink, Justification::centredLeft, 0.6f);
    if (speaker >= static_cast<int> (data.speakers.size())) return;
    const auto& s = data.speakers[static_cast<size_t> (speaker)];
    const auto res = ac::findResonances (s.hz, s.db, 25.0, 300.0, 3.0, 6.0);
    const auto modes = ac::roomModes (data.dims, 320.0);
    if (res.empty()) { lines (g, a, { pl ("brak wyraźnych rezonansów i wcięć") }, kPink); return; }
    const float lh = 15.0f;
    for (const auto& x : res)
    {
        if (a.getHeight() < lh) break;
        String t = (x.peak ? pl ("REZONANS ") : pl ("WCIĘCIE  ")) + n2 (x.hz, 1) + " Hz  " + sgn (x.gainDb, 1) + " dB  Q " + n2 (x.q, 1);
        const ac::RoomMode* best = nullptr;
        for (const auto& m : modes) if (std::abs (m.hz / x.hz - 1.0) < 0.04 && (best == nullptr || std::abs (m.hz - x.hz) < std::abs (best->hz - x.hz))) best = &m;
        if (x.peak && best != nullptr) t += pl ("   mod (") + String (best->nx) + "," + String (best->ny) + "," + String (best->nz) + ") " + n2 (best->hz, 1) + " Hz";
        if (! x.peak && x.gainDb < -10.0) t += pl ("   wygaszanie - korekcja nie pomoże");
        render::drawGlowText (g, t, a.removeFromTop (lh), mfont (10.0f, true), x.peak ? kPink : kAmber, Justification::centredLeft, 0.4f);
    }
}

void RoomAnalysisPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("POMIESZCZENIE I SZUM TŁA"), kAmber, 301);
    plate (g, col2, th, pl ("POGŁOS"), kBlue, 303);
    plate (g, col3, th, pl ("ODBICIA I REZONANSE"), kPink, 305);
    drawRoom (g, roomArea.toFloat());
    drawNoise (g, noiseArea.toFloat());
    drawDecay (g, decayArea.toFloat());
    drawDecayTable (g, tableArea.toFloat());
    drawEtc (g, etcArea.toFloat());
    drawResonances (g, resArea.toFloat());
}

//==============================================================================
// OCENA EBU / ITU
struct RoomAssessmentPage::List : public Component
{
    const ac::RoomAssessment* a = nullptr;
    Theme th;
    static constexpr int kRow = 58;
    void paint (Graphics& g) override
    {
        if (a == nullptr) return;
        std::string group;
        float y = 0.0f;
        const float w = static_cast<float> (getWidth());
        for (const auto& c : a->items)
        {
            if (c.group != group)
            {
                group = c.group;
                g.setColour (kBlue.withAlpha (0.9f));
                g.setFont (mfont (10.5f, true));
                g.drawText (u8 (group), Rectangle<float> (6.0f, y + 2.0f, w - 12.0f, 16.0f), Justification::centredLeft);
                y += 20.0f;
            }
            auto row = Rectangle<float> (0.0f, y, w, static_cast<float> (kRow - 4));
            g.setColour (Colours::white.withAlpha (0.04f));
            g.fillRoundedRectangle (row, 4.0f);
            const Colour vc = verdictColour (c.verdict);
            render::drawLed (g, { row.getX() + 12.0f, row.getY() + 12.0f }, 5.0f, vc, 1.0f);
            const char* vt = c.verdict == ac::Verdict::Pass ? "SPEŁNIONE" : (c.verdict == ac::Verdict::Warn ? "UWAGA" : (c.verdict == ac::Verdict::Fail ? "NIESPEŁNIONE" : "BRAK DANYCH"));
            auto line1 = Rectangle<float> (row.getX() + 26.0f, row.getY() + 3.0f, row.getWidth() - 32.0f, 16.0f);
            g.setFont (mfont (11.0f, true));
            g.setColour (Colours::white.withAlpha (0.92f));
            g.drawText (u8 (c.name), line1.withTrimmedRight (240.0f), Justification::centredLeft, true);
            g.setFont (mfont (9.5f, true));
            g.setColour (vc);
            g.drawText (pl (vt), line1.removeFromRight (100.0f), Justification::centredRight);
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (u8 (c.standard), line1.removeFromRight (140.0f), Justification::centredRight, true);
            g.setFont (mfont (10.0f, true));
            g.setColour (vc.interpolatedWith (Colours::white, 0.35f));
            g.drawText (pl ("zmierzono: ") + u8 (c.measured), Rectangle<float> (line1.getX(), row.getY() + 19.0f, row.getWidth() - 32.0f, 15.0f), Justification::centredLeft, true);
            g.setColour (Colours::white.withAlpha (0.6f));
            g.setFont (mfont (9.5f, true));
            g.drawText (pl ("wymagane: ") + u8 (c.required) + (c.advice.empty() || c.advice == "Bez uwag." ? String() : String::fromUTF8 ("   →  ") + u8 (c.advice)),
                        Rectangle<float> (line1.getX(), row.getY() + 35.0f, row.getWidth() - 32.0f, 15.0f), Justification::centredLeft, true);
            y += static_cast<float> (kRow);
        }
    }
    int contentHeight() const
    {
        if (a == nullptr) return 100;
        int groups = 0;
        std::string group;
        for (const auto& c : a->items) if (c.group != group) { group = c.group; ++groups; }
        return static_cast<int> (a->items.size()) * kRow + groups * 20 + 10;
    }
};

RoomAssessmentPage::RoomAssessmentPage (MateoProcessor& p) : proc (p), list (std::make_unique<List>())
{
    view.setViewedComponent (list.get(), false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
}

RoomAssessmentPage::~RoomAssessmentPage() { view.setViewedComponent (nullptr, false); }

void RoomAssessmentPage::themeChanged() { list->th = th; }

void RoomAssessmentPage::update()
{
    data = proc.acousticSession().assessmentInput();
    assessment = ac::assessRoom (data);
    shownRevision = proc.acousticRevision();
    list->a = &assessment;
    list->setSize (view.getWidth() - view.getScrollBarThickness() - 4, list->contentHeight());
    list->repaint();
}

void RoomAssessmentPage::refresh (engine::AnalogEngine&)
{
    if (proc.acousticRevision() != shownRevision) update();
    repaint();
}

void RoomAssessmentPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 40 / 100);
    r.removeFromLeft (8);
    col2 = r;
    auto a = col1.reduced (16, 30);
    sumArea = a.removeFromBottom (150);
    a.removeFromBottom (8);
    orrArea = a;
    listArea = col2.reduced (16, 30);
    view.setBounds (listArea.reduced (8));
    list->setSize (view.getWidth() - view.getScrollBarThickness() - 4, list->contentHeight());
}

void RoomAssessmentPage::drawOrr (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    render::drawGlowText (g, pl ("CHARAKTERYSTYKA W PASMACH 1/3 OKT. WZGLĘDEM Lm  (pole: EBU, kreski: ITU)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (9.5f, true), kBlue, Justification::topLeft, 0.6f);
    std::vector<const ac::AssessedSpeaker*> mains;
    for (const auto& s : data.speakers) if (! s.isSub && ! s.hz.empty()) mains.push_back (&s);
    if (mains.empty()) { noData (g, inner, pl ("Brak pomiarów. Zmierz głośniki w zakładce POMIAR."), kBlue); return; }
    const double fLo = 40.0, fHi = 20000.0, y0 = -15.0, y1 = 10.0;
    auto plot = frame (g, inner, th, fLo, fHi, y0, y1, 5.0, "");
    auto X = [&] (double f) { return plot.getX() + plot.getWidth() * static_cast<float> (std::log (f / fLo) / std::log (fHi / fLo)); };
    auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (y0, y1, v) - y0) / (y1 - y0)); };
    Path mask;
    for (double f = 50.0; f <= 16000.0 * 1.001; f *= std::pow (2.0, 1.0 / 12.0)) { if (f == 50.0) mask.startNewSubPath (X (f), Y (ac::orrUpperDb (f))); else mask.lineTo (X (f), Y (ac::orrUpperDb (f))); }
    for (double f = 16000.0; f >= 50.0 / 1.001; f /= std::pow (2.0, 1.0 / 12.0)) mask.lineTo (X (f), Y (ac::orrLowerEbuDb (f)));
    mask.closeSubPath();
    g.setColour (kGreen.withAlpha (0.14f));
    g.fillPath (mask);
    {
        Path itu;
        for (double f = 2000.0; f <= 16000.0 * 1.001; f *= std::pow (2.0, 1.0 / 12.0)) { if (f == 2000.0) itu.startNewSubPath (X (f), Y (ac::orrLowerItuDb (f))); else itu.lineTo (X (f), Y (ac::orrLowerItuDb (f))); }
        const float d[] = { 4.0f, 3.0f };
        PathStrokeType (1.0f).createDashedStroke (itu, itu, d, 2);
        g.setColour (kGreen.withAlpha (0.7f));
        g.fillPath (itu);
    }
    std::vector<std::pair<String, Colour>> lg;
    for (size_t k = 0; k < mains.size(); ++k)
    {
        const auto o = ac::operationalResponse (mains[k]->hz, mains[k]->db);
        Path p;
        for (size_t i = 0; i < o.centres.size(); ++i)
        {
            const float x = X (o.centres[i]), y = Y (o.relative[i]);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        const Colour c = speakerColour (static_cast<int> (k));
        g.setColour (c);
        g.strokePath (p, PathStrokeType (1.6f));
        for (size_t i = 0; i < o.centres.size(); ++i)
        {
            const bool in = o.relative[i] <= ac::orrUpperDb (o.centres[i]) && o.relative[i] >= ac::orrLowerEbuDb (o.centres[i]);
            g.setColour (in ? c : kRed);
            g.fillEllipse (X (o.centres[i]) - 2.5f, Y (o.relative[i]) - 2.5f, 5.0f, 5.0f);
        }
        lg.push_back ({ u8 (mains[k]->name), c });
    }
    legend (g, plot, lg);
}

void RoomAssessmentPage::drawSummary (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    auto a = inner.reduced (14.0f, 10.0f);
    const auto& s = assessment;
    const int total = s.passed + s.warned + s.failed + s.missing;
    struct C { const char* name; int n; Colour c; };
    const C cs[] = { { "SPEŁNIONE", s.passed, kGreen }, { "UWAGI", s.warned, kAmber }, { "NIESPEŁNIONE", s.failed, kRed }, { "BRAK DANYCH", s.missing, kGrey } };
    auto top = a.removeFromTop (54.0f);
    const float w = top.getWidth() / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        auto box = Rectangle<float> (top.getX() + i * w, top.getY(), w, top.getHeight());
        render::drawGlowText (g, String (cs[i].n), box.removeFromTop (32.0f), mfont (26.0f, true), cs[i].c, Justification::centred, 0.8f);
        render::drawGlowText (g, pl (cs[i].name), box, mfont (9.5f, true), cs[i].c, Justification::centred, 0.4f);
    }
    a.removeFromTop (6.0f);
    g.setFont (mfont (9.5f, true));
    g.setColour (Colours::white.withAlpha (0.7f));
    g.drawFittedText (pl ("Kryteriów: ") + String (total) + pl (". Wymagania: EBU Tech 3276 i ITU-R BS.1116-3 (pokoje odsłuchowe do krytycznej oceny). "
                                                             "Maski tolerancji odczytane z rysunków tych dokumentów. Wartości bez kalibracji, wymiarów lub pomiaru szumu: BRAK DANYCH, "
                                                             "niczego nie zgaduję. Bas: dobra praktyka studyjna, nie norma."),
                      a.toNearestInt(), Justification::topLeft, 5, 0.85f);
}

void RoomAssessmentPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("CHARAKTERYSTYKA I PODSUMOWANIE"), kGreen, 311);
    plate (g, col2, th, pl ("OCENA POMIESZCZENIA  EBU TECH 3276 / ITU-R BS.1116-3"), kBlue, 313);
    drawOrr (g, orrArea.toFloat());
    drawSummary (g, sumArea.toFloat());
    render::drawDisplayWindow (g, listArea.toFloat(), th, kBlue);
}

//==============================================================================
// KOREKCJA
RoomCorrectionPage::RoomCorrectionPage (MateoProcessor& p) : proc (p)
{
    auto label = [this] (Label& l, const String& t) { l.setText (t, dontSendNotification); l.setMinimumHorizontalScale (0.7f); addAndMakeVisible (l); };
    label (targetLabel, pl ("KRZYWA DOCELOWA"));
    label (rangeLabel, pl ("ZAKRES KOREKCJI"));
    label (boostLabel, pl ("NAJWIĘKSZE PODBICIE"));
    label (bandsLabel, pl ("NAJWIĘCEJ FILTRÓW NA GŁOŚNIK"));
    label (tiltLabel, pl ("NACHYLENIE (dB/okt.)"));
    label (hfLabel, pl ("SPADEK GÓRY (dB/okt.)"));
    label (hfFromLabel, pl ("SPADEK GÓRY OD"));
    label (bassLabel, pl ("BAS (dB)"));
    label (bassHzLabel, pl ("BAS PONIŻEJ"));
    label (nameLabel, pl ("NAZWA PROFILU"));
    int id = 1;
    for (const auto& t : ac::targetPresets()) targetBox.addItem (u8 (t.name), id++);
    targetBox.addItem (pl ("WŁASNA"), id);
    targetBox.onChange = [this] { if (! updating) storeSettings(); };
    addAndMakeVisible (targetBox);
    rangeBox.addItemList ({ pl ("TYLKO BAS 20-500 Hz (zalecane)"), pl ("BAS I ŚRODEK 20 Hz-2 kHz"), pl ("CAŁE PASMO 20 Hz-16 kHz") }, 1);
    rangeBox.onChange = [this] { if (! updating) storeSettings(); };
    addAndMakeVisible (rangeBox);
    struct S { Slider* s; double lo, hi, step; const char* suffix; };
    const S ss[] = { { &tilt, -3.0, 1.0, 0.1, " dB/okt." }, { &hfSlope, -4.0, 1.0, 0.1, " dB/okt." }, { &hfFrom, 500.0, 10000.0, 100.0, " Hz" },
                     { &bassDb, -3.0, 10.0, 0.5, " dB" }, { &bassHz, 40.0, 300.0, 5.0, " Hz" }, { &boost, 0.0, 6.0, 0.5, " dB" }, { &bands, 2.0, 16.0, 1.0, "" } };
    for (const auto& x : ss)
    {
        x.s->setRange (x.lo, x.hi, x.step);
        x.s->setTextValueSuffix (x.suffix);
        x.s->setTextBoxStyle (Slider::TextBoxRight, false, 86, 20);
        x.s->onValueChange = [this] { if (! updating) storeSettings(); };
        addAndMakeVisible (x.s);
    }
    hfFrom.setSkewFactorFromMidPoint (2000.0);
    for (auto* b : { &levelsBtn, &timeBtn })
    {
        b->onClick = [this] { if (! updating) storeSettings(); };
        addAndMakeVisible (b);
    }
    levelsBtn.setTooltip (pl ("Głośniki główne do poziomu najcichszego, subwoofer do poziomu krzywej."));
    timeBtn.setTooltip (pl ("Opóźnia bliższe głośniki, żeby dźwięk wszystkich dochodził razem."));
    nameEd.setText (pl ("Moja reżyserka"), false);
    addAndMakeVisible (nameEd);
    computeBtn.onClick = [this] { compute(); };
    saveBtn.onClick = [this]
    {
        if (! proc.acousticSession().hasProfile) { status = pl ("Najpierw oblicz korekcję."); statusColour = kRed; return; }
        auto& s = proc.acousticSession();
        s.profile.name = CorrectionProfiles::safeName (nameEd.getText()).toStdString();
        proc.acousticSessionChanged();
        const auto err = proc.saveRoomCorrection();
        if (err.isNotEmpty()) { status = err; statusColour = kRed; }
        else { status = pl ("Zapisano profil „") + u8 (s.profile.name) + pl ("”. Wtyczka w Cubase wybierze go w MONITORING."); statusColour = kGreen; }
    };
    useBtn.onClick = [this]
    {
        auto& s = proc.acousticSession();
        if (! s.hasProfile) { status = pl ("Najpierw oblicz korekcję."); statusColour = kRed; return; }
        proc.useCorrectionProfile (s.profile);
        proc.monitorState.roomCorrection = true;
        status = pl ("Ta instancja słucha teraz z korekcją „") + u8 (s.profile.name) + pl ("” (MONITORING: przełącznik i A/B).");
        statusColour = kGreen;
    };
    verifyBtn.onClick = [this]
    {
        String err;
        if (proc.deviceManager() == nullptr) { status = pl ("Pomiar weryfikacyjny działa w programie Standalone."); statusColour = kAmber; return; }
        if (! proc.acoustic().attached()) { status = pl ("Najpierw wybierz wejście mikrofonu (POMIAR)."); statusColour = kRed; return; }
        if (! proc.startAcousticMeasurement (err, true)) { status = err; statusColour = kRed; return; }
        verifying = true;
        status = pl ("Pomiar weryfikacyjny: głośniki grają przez korekcję ...");
        statusColour = kBlue;
    };
    computeBtn.setTooltip (pl ("Liczy filtry z pomiarów (średnia pozycji) i krzywej docelowej. Nic nie gra."));
    verifyBtn.setTooltip (pl ("Mierzy głośniki jeszcze raz, grając przez obliczoną korekcję (bez opóźnień)."));
    for (auto* b : { &computeBtn, &saveBtn, &useBtn, &verifyBtn }) addAndMakeVisible (b);
    for (int i = 0; i < 3; ++i)
    {
        spkBtns[i].setClickingTogglesState (true);
        spkBtns[i].setRadioGroupId (6401);
        spkBtns[i].onClick = [this, i] { if (spkBtns[i].getToggleState()) { speaker = i; repaint(); } };
        addAndMakeVisible (spkBtns[i]);
    }
    // etap M6: the subwoofer and the mains at the crossover
    xoverBtn.setClickingTogglesState (true);
    xoverBtn.setRadioGroupId (6401);
    xoverBtn.onClick = [this] { if (xoverBtn.getToggleState()) { speaker = 3; repaint(); } };
    xoverBtn.setTooltip (pl ("Jak subwoofer i monitory sumują się na podziale: bez zgrania i po zgraniu fazy z pomiaru (podział i tryb jak w MONITORING)."));
    addAndMakeVisible (xoverBtn);
    for (auto* s : { &tilt, &hfSlope, &hfFrom, &bassDb, &bassHz, &boost, &bands }) s->sendLookAndFeelChange();
    syncFromSession();
}

RoomCorrectionPage::~RoomCorrectionPage() = default;

void RoomCorrectionPage::themeChanged()
{
    for (auto* l : { &targetLabel, &rangeLabel, &boostLabel, &bandsLabel, &tiltLabel, &hfLabel, &hfFromLabel, &bassLabel, &bassHzLabel, &nameLabel })
    {
        l->setFont (mfont (10.0f, true));
        l->setColour (Label::textColourId, th.text);
    }
    for (auto* b : { &levelsBtn, &timeBtn })
    {
        b->setColour (ToggleButton::tickColourId, kGreen);
        b->setColour (ToggleButton::textColourId, th.text);
    }
    computeBtn.setColour (TextButton::buttonColourId, Colour (0xff1d5fa8));
    computeBtn.setColour (TextButton::textColourOffId, Colours::white);
    for (auto& b : spkBtns) b.setColour (TextButton::buttonOnColourId, kBlue);
    xoverBtn.setColour (TextButton::buttonOnColourId, kBlue);
}

void RoomCorrectionPage::syncFromSession()
{
    updating = true;
    const auto& s = proc.acousticSession();
    int idx = static_cast<int> (ac::targetPresets().size());
    for (size_t i = 0; i < ac::targetPresets().size(); ++i) if (u8 (ac::targetPresets()[i].id) == s.targetId) idx = static_cast<int> (i);
    targetBox.setSelectedItemIndex (idx, dontSendNotification);
    rangeBox.setSelectedItemIndex (s.rangeMode, dontSendNotification);
    tilt.setValue (s.customTilt, dontSendNotification);
    hfSlope.setValue (s.customHfSlope, dontSendNotification);
    hfFrom.setValue (s.customHfFrom, dontSendNotification);
    bassDb.setValue (s.customBassDb, dontSendNotification);
    bassHz.setValue (s.customBassHz, dontSendNotification);
    boost.setValue (s.maxBoostDb, dontSendNotification);
    bands.setValue (s.maxBands, dontSendNotification);
    levelsBtn.setToggleState (s.alignLevels, dontSendNotification);
    timeBtn.setToggleState (s.alignTime, dontSendNotification);
    if (s.hasProfile) nameEd.setText (u8 (s.profile.name), false);
    const bool custom = s.targetId == "custom";
    for (Component* c : std::initializer_list<Component*> { &tilt, &hfSlope, &hfFrom, &bassDb, &bassHz, &tiltLabel, &hfLabel, &hfFromLabel, &bassLabel, &bassHzLabel })
        c->setVisible (custom);
    updating = false;
    resized();
}

void RoomCorrectionPage::storeSettings()
{
    auto& s = proc.acousticSession();
    const int t = targetBox.getSelectedItemIndex();
    s.targetId = t >= 0 && t < static_cast<int> (ac::targetPresets().size()) ? u8 (ac::targetPresets()[static_cast<size_t> (t)].id) : String ("custom");
    s.rangeMode = jlimit (0, 2, rangeBox.getSelectedItemIndex());
    s.customTilt = tilt.getValue();
    s.customHfSlope = hfSlope.getValue();
    s.customHfFrom = hfFrom.getValue();
    s.customBassDb = bassDb.getValue();
    s.customBassHz = bassHz.getValue();
    s.maxBoostDb = boost.getValue();
    s.maxBands = roundToInt (bands.getValue());
    s.alignLevels = levelsBtn.getToggleState();
    s.alignTime = timeBtn.getToggleState();
    proc.acousticSessionChanged();
    syncFromSession();
    if (set != nullptr) { status = pl ("Ustawienia zmienione - kliknij OBLICZ KOREKCJĘ."); statusColour = kAmber; }
    repaint();
}

void RoomCorrectionPage::compute()
{
    bool any = false;
    for (const auto& m : proc.acousticSession().measurements) if (m.result.ok && ! m.withCorrection) any = true;
    if (! any) { status = pl ("Brak pomiarów - zmierz głośniki w zakładce POMIAR."); statusColour = kRed; return; }
    const auto t0 = Time::getMillisecondCounterHiRes();
    set = std::make_unique<ac::CorrectionSet> (proc.designRoomCorrection (nameEd.getText()));
    const double ms = Time::getMillisecondCounterHiRes() - t0;
    if (! set->ok) { status = u8 (set->message); statusColour = kRed; return; }
    String txt = pl ("Korekcja obliczona (") + n2 (ms / 1000.0, 1) + " s): ";
    for (const auto& c : set->speakers)
        if (! c.hz.empty()) txt << u8 (c.name) << " " << String (static_cast<int> (c.bands.size())) << pl (" filtr., ") << n2 (c.rmsBeforeDb, 1) << String::fromUTF8 (" → ") << n2 (c.rmsAfterDb, 1) << " dB;  ";
    status = txt + pl ("zapas ") + n2 (set->headroomDb, 1) + " dB.";
    if (const auto* a = proc.acousticSession().profile.alignmentFor (80.0, 0))
        status << pl ("  SUB na podziale 80 Hz: strata sumy ") << n2 (a->lossBeforeDb, 1) << String::fromUTF8 (" → ") << n2 (a->lossAfterDb, 1) << " dB.";
    statusColour = kGreen;
    shownRevision = proc.acousticRevision();
    updateBass();
}

void RoomCorrectionPage::updateBass()
{
    const auto& s = proc.acousticSession();
    bassIn = s.hasProfile ? s.bassChannels (s.profile) : std::vector<ac::BassChannel> {};
}

void RoomCorrectionPage::visibilityChanged() {}

void RoomCorrectionPage::refresh (engine::AnalogEngine&)
{
    // after a restart (or in a new window) the profile is in the session: its curves are recomputed once
    if (set == nullptr && ! triedRestore && proc.acousticSession().hasProfile)
    {
        triedRestore = true;
        auto& s = proc.acousticSession();
        double fs = 48000.0;
        for (const auto& m : s.measurements) if (m.result.ok) { fs = m.result.fs; break; }
        set = std::make_unique<ac::CorrectionSet> (ac::designCorrection (s.correctionInputs(), s.target(), s.correctionOptions (fs)));
        if (! set->ok) set.reset();
        updateBass();
    }
    const bool sa = proc.deviceManager() != nullptr;
    const bool busy = proc.acoustic().busy();
    verifyBtn.setEnabled (sa && ! busy && proc.acousticSession().hasProfile);
    computeBtn.setEnabled (! busy);
    saveBtn.setEnabled (proc.acousticSession().hasProfile);
    useBtn.setEnabled (proc.acousticSession().hasProfile);
    speakerButtons (spkBtns, proc.acousticSession(), speaker);
    xoverBtn.setToggleState (speaker == 3, dontSendNotification);
    if (verifying && ! busy)
    {
        verifying = false;
        const auto ph = proc.acoustic().phase();
        if (ph == AcousticRunner::Phase::Done) { status = pl ("Weryfikacja zakończona: pomarańczowa krzywa to pomiar z korekcją."); statusColour = kGreen; }
        else { status = proc.acoustic().statusText(); statusColour = kRed; }
    }
    else if (verifying) status = pl ("Weryfikacja: ") + proc.acoustic().statusText();
    repaint();
}

void RoomCorrectionPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 30 / 100);
    r.removeFromLeft (8);
    col2 = r;
    auto a = col1.reduced (16, 30);
    auto row = [] (Rectangle<int>& b, int h) { auto x = b.removeFromTop (h); b.removeFromTop (3); return x; };
    targetLabel.setBounds (row (a, 14));
    targetBox.setBounds (row (a, 26));
    descArea = row (a, 44);
    if (tilt.isVisible())
    {
        for (auto [l, s] : { std::pair<Label*, Slider*> { &tiltLabel, &tilt }, { &hfLabel, &hfSlope }, { &hfFromLabel, &hfFrom }, { &bassLabel, &bassDb }, { &bassHzLabel, &bassHz } })
        {
            auto x = row (a, 22);
            l->setBounds (x.removeFromLeft (x.getWidth() * 42 / 100));
            s->setBounds (x);
        }
    }
    a.removeFromTop (4);
    rangeLabel.setBounds (row (a, 14));
    rangeBox.setBounds (row (a, 26));
    {
        auto x = row (a, 22);
        boostLabel.setBounds (x.removeFromLeft (x.getWidth() * 42 / 100));
        boost.setBounds (x);
    }
    {
        auto x = row (a, 22);
        bandsLabel.setBounds (x.removeFromLeft (x.getWidth() * 42 / 100));
        bands.setBounds (x);
    }
    {
        auto x = row (a, 24);
        levelsBtn.setBounds (x.removeFromLeft (x.getWidth() / 2));
        timeBtn.setBounds (x);
    }
    a.removeFromTop (4);
    computeBtn.setBounds (row (a, 40));
    a.removeFromTop (4);
    nameLabel.setBounds (row (a, 14));
    nameEd.setBounds (row (a, 26));
    {
        auto x = row (a, 30);
        saveBtn.setBounds (x.removeFromLeft (x.getWidth() / 2).reduced (1, 0));
        useBtn.setBounds (x.reduced (1, 0));
    }
    verifyBtn.setBounds (row (a, 30));
    a.removeFromTop (4);
    statusArea = a;

    auto c = col2.reduced (16, 30);
    {
        auto x = c.removeFromTop (26);
        for (int i = 0; i < 3; ++i) { spkBtns[i].setBounds (x.removeFromLeft (64)); x.removeFromLeft (4); }
        x.removeFromLeft (10);
        xoverBtn.setBounds (x.removeFromLeft (120));
    }
    c.removeFromTop (6);
    tableArea = c.removeFromBottom (150);
    c.removeFromBottom (8);
    eqArea = c.removeFromBottom (c.getHeight() * 30 / 100);
    c.removeFromBottom (8);
    curveArea = c;
}

namespace
{
    double sessionRate (const AcousticSession& s)
    {
        for (const auto& m : s.measurements) if (m.result.ok) return m.result.fs;
        return 48000.0;
    }
    String modeName (int mode) { return mode == 0 ? pl ("NAGRANIE") : (mode == 1 ? pl ("MIKS · MIESZANA") : pl ("MIKS · LINIOWA")); }
}

void RoomCorrectionPage::drawCrossover (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    const auto& s = proc.acousticSession();
    const double fc = static_cast<double> (proc.monitorState.crossoverHz.load());
    const int mode = proc.monitorState.mixingWork.load() ? proc.phaseMode() : 0;
    render::drawGlowText (g, pl ("PODZIAŁ ") + String (roundToInt (fc)) + " Hz (" + modeName (mode) + pl ("): MONITORY + SUB W PUNKCIE ODSŁUCHU, przewidywane z pomiaru fazy"),
                          inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (9.5f, true), kBlue, Justification::topLeft, 0.6f);
    bool sub = false, mains = false;
    for (const auto& c : bassIn) (c.isSub ? sub : mains) = true;
    if (! s.hasProfile || ! sub || ! mains)
    {
        noData (g, inner, pl ("Potrzebne pomiary L, P i SUB (z kablem pętli - wspólny zegar) i obliczona korekcja. Zgranie liczy się razem z nią."), kBlue);
        return;
    }
    const auto* a = s.profile.alignmentFor (fc, mode);
    const auto c = ac::crossoverCurves (bassIn, fc, mode, a, sessionRate (s));
    if (c.hz.empty()) { noData (g, inner, pl ("Brak danych w zakresie podziału."), kBlue); return; }
    const double fLo = 20.0, fHi = 400.0;
    // relative scale: 0 dB = the aligned sum around the crossover
    std::vector<double> ref;
    for (size_t k = 0; k < c.hz.size(); ++k) if (c.hz[k] >= fc * 0.5 && c.hz[k] <= fc * 2.0) ref.push_back (c.alignedDb[k]);
    std::sort (ref.begin(), ref.end());
    const double off = ref.empty() ? 0.0 : ref[ref.size() / 2];
    auto rel = [off] (std::vector<double> v) { for (auto& x : v) x -= off; return v; };
    const double y0 = -30.0, y1 = 10.0;
    auto plot = frame (g, inner, th, fLo, fHi, y0, y1, 5.0, "");
    const float xa = plot.getX() + plot.getWidth() * static_cast<float> (std::log (fc * 0.5 / fLo) / std::log (fHi / fLo));
    const float xb = plot.getX() + plot.getWidth() * static_cast<float> (std::log (fc * 2.0 / fLo) / std::log (fHi / fLo));
    g.setColour (kBlue.withAlpha (0.07f));
    g.fillRect (Rectangle<float> (xa, plot.getY(), xb - xa, plot.getHeight()));
    curve (g, plot, c.hz, rel (c.mainsDb), fLo, fHi, y0, y1, Colour (0xff7ad0ff).withAlpha (0.85f), 1.2f);
    curve (g, plot, c.hz, rel (c.subDb), fLo, fHi, y0, y1, kAmber.withAlpha (0.85f), 1.2f);
    curve (g, plot, c.hz, rel (c.plainDb), fLo, fHi, y0, y1, Colours::white.withAlpha (0.7f), 1.3f, true);
    curve (g, plot, c.hz, rel (c.alignedDb), fLo, fHi, y0, y1, kGreen, 2.0f);
    legend (g, plot, { { pl ("monitory (górnoprzepustowo)"), Colour (0xff7ad0ff) }, { "SUB", kAmber }, { pl ("suma bez zgrania"), Colours::white.withAlpha (0.7f) }, { pl ("suma po zgraniu"), kGreen } });
    if (a != nullptr)
        render::drawGlowText (g, pl ("monitory +") + n2 (a->mainsDelayMs, 2) + pl (" ms   SUB +") + n2 (a->subDelayMs, 2) + pl (" ms   biegunowość ") + (a->invert ? pl ("ODWRÓCONA") : pl ("normalna")),
                              plot.reduced (6.0f).withTrimmedTop (16.0f).withHeight (13.0f), mfont (9.5f, true), kGreen, Justification::topRight, 0.4f);
}

void RoomCorrectionPage::drawCrossoverLoss (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    const int mode = proc.monitorState.mixingWork.load() ? proc.phaseMode() : 0;
    render::drawGlowText (g, pl ("STRATA SUMY NA PODZIALE (średnia od fc/2 do 2 fc, ") + modeName (mode) + pl ("): bez zgrania / po zgraniu"),
                          inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (9.5f, true), kAmber, Justification::topLeft, 0.6f);
    const auto& s = proc.acousticSession();
    const auto choices = ac::crossoverChoices();
    std::vector<const mon::BassAlignment*> al;
    double top = 3.0;
    for (double fc : choices)
    {
        al.push_back (s.hasProfile ? s.profile.alignmentFor (fc, mode) : nullptr);
        if (al.back() != nullptr) top = std::max (top, al.back()->lossBeforeDb);
    }
    if (std::all_of (al.begin(), al.end(), [] (const auto* a) { return a == nullptr; }))
    {
        noData (g, inner, pl ("Zgranie pojawi się po obliczeniu korekcji z pomiarami L, P i SUB."), kAmber);
        return;
    }
    top = std::ceil (top + 0.5);
    auto plot = inner.reduced (40.0f, 22.0f).withTrimmedTop (8.0f);
    g.setFont (mfont (9.0f, true));
    for (double v = 0.0; v <= top + 1e-9; v += top > 6.0 ? 2.0 : 1.0)
    {
        const float y = plot.getBottom() - plot.getHeight() * static_cast<float> (v / top);
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (n2 (v, 0) + " dB", Rectangle<float> (plot.getX() - 40.0f, y - 6.0f, 37.0f, 12.0f), Justification::centredRight);
    }
    const float slot = plot.getWidth() / static_cast<float> (choices.size());
    const int sel = proc.monitorState.crossoverHz.load();
    for (size_t i = 0; i < choices.size(); ++i)
    {
        const float x = plot.getX() + slot * static_cast<float> (i);
        const bool chosen = roundToInt (choices[i]) == sel;
        g.setColour (Colours::white.withAlpha (chosen ? 0.9f : 0.55f));
        g.drawText (String (roundToInt (choices[i])) + " Hz", Rectangle<float> (x, plot.getBottom() + 3.0f, slot, 12.0f), Justification::centred);
        if (al[i] == nullptr) continue;
        auto bar = [&] (double v, float x0, Colour c)
        {
            const float h = plot.getHeight() * static_cast<float> (jlimit (0.0, top, v) / top);
            g.setColour (c);
            g.fillRect (Rectangle<float> (x0, plot.getBottom() - h, slot * 0.28f, h));
        };
        bar (al[i]->lossBeforeDb, x + slot * 0.18f, Colours::white.withAlpha (chosen ? 0.55f : 0.3f));
        bar (al[i]->lossAfterDb, x + slot * 0.52f, kGreen.withAlpha (chosen ? 1.0f : 0.6f));
        auto label = [&] (double v, float x0, Colour c)
        {
            const float h = plot.getHeight() * static_cast<float> (jlimit (0.0, top, v) / top);
            g.setColour (c);
            g.setFont (mfont (9.0f, true));
            g.drawText (n2 (v, 1), Rectangle<float> (x0 - 6.0f, plot.getBottom() - h - 13.0f, slot * 0.28f + 12.0f, 12.0f), Justification::centred);
        };
        label (al[i]->lossBeforeDb, x + slot * 0.18f, Colours::white.withAlpha (0.75f));
        label (al[i]->lossAfterDb, x + slot * 0.52f, kGreen);
        if (chosen)
        {
            g.setColour (kAmber.withAlpha (0.5f));
            g.drawRect (Rectangle<float> (x + 2.0f, plot.getY(), slot - 4.0f, plot.getHeight()), 1.0f);
        }
    }
}

void RoomCorrectionPage::drawCrossoverTable (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    auto a = inner.reduced (12.0f, 8.0f);
    const auto& s = proc.acousticSession();
    const int mode = proc.monitorState.mixingWork.load() ? proc.phaseMode() : 0;
    if (! s.hasProfile || s.profile.bass.empty())
    {
        lines (g, a, { pl ("Zgranie subwoofera: z fazy pomiarów (L, P i SUB z kablem pętli) przewiduje sumę na podziale"),
                       pl ("i dobiera opóźnienie oraz biegunowość - dla każdego podziału 60-120 Hz i każdego trybu fazy."),
                       pl ("Działa w MONITORING razem z korekcją; w Cubase wymaga szyny odsłuchu 3.1 lub większej.") }, kGreen, 10.0f);
        return;
    }
    // fixed columns
    const float cols[] = { 0.0f, 0.10f, 0.22f, 0.33f, 0.47f, 0.64f, 0.81f };
    auto cell = [&] (const Rectangle<float>& row, int c, const String& t, Colour col, bool glow)
    {
        const float x0 = row.getX() + row.getWidth() * cols[c], x1 = c + 1 < 7 ? row.getX() + row.getWidth() * cols[c + 1] : row.getRight();
        const Rectangle<float> b (x0, row.getY(), x1 - x0, row.getHeight());
        if (glow) render::drawGlowText (g, t, b, mfont (9.5f, true), col, Justification::centredLeft, 0.3f);
        else { g.setColour (col); g.setFont (mfont (9.5f, true)); g.drawText (t, b, Justification::centredLeft); }
    };
    {
        const auto head = a.removeFromTop (15.0f);
        const String h[] = { pl ("PODZIAŁ"), pl ("MONITORY"), "SUB", pl ("BIEGUNOWOŚĆ"), pl ("STRATA ŚREDNIA"), pl ("NAJGŁĘBSZY DOŁEK"), "" };
        for (int c = 0; c < 6; ++c) cell (head, c, h[c], kGreen.withAlpha (0.85f), false);
    }
    const int sel = proc.monitorState.crossoverHz.load();
    for (double fc : ac::crossoverChoices())
    {
        const auto* x = s.profile.alignmentFor (fc, mode);
        if (x == nullptr) continue;
        const bool chosen = roundToInt (fc) == sel;
        const auto row = a.removeFromTop (13.0f);
        const Colour col = chosen ? kAmber : kGreen;
        cell (row, 0, String (roundToInt (fc)) + " Hz", col, true);
        cell (row, 1, "+" + n2 (x->mainsDelayMs, 2) + " ms", col, true);
        cell (row, 2, "+" + n2 (x->subDelayMs, 2) + " ms", col, true);
        cell (row, 3, x->invert ? pl ("odwrócona") : pl ("normalna"), col, true);
        cell (row, 4, n2 (x->lossBeforeDb, 1) + String::fromUTF8 (" → ") + n2 (x->lossAfterDb, 1) + " dB", col, true);
        cell (row, 5, n2 (x->worstBeforeDb, 1) + String::fromUTF8 (" → ") + n2 (x->worstAfterDb, 1) + " dB", col, true);
        if (chosen) cell (row, 6, pl ("◀ w MONITORING"), col, true);
    }
}

void RoomCorrectionPage::drawCurves (Graphics& g, Rectangle<float> r)
{
    if (speaker == 3) { drawCrossover (g, r); return; }
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    const auto& s = proc.acousticSession();
    render::drawGlowText (g, pl ("W PUNKCIE ODSŁUCHU: ZMIERZONO, CEL, PO KOREKCJI (przewidywane i zmierzone)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (9.5f, true), kBlue, Justification::topLeft, 0.6f);
    if (set == nullptr || speaker >= static_cast<int> (set->speakers.size()) || set->speakers[static_cast<size_t> (speaker)].hz.empty())
    {
        noData (g, inner, s.measurements.empty() ? pl ("Brak pomiarów. Zmierz głośniki w zakładce POMIAR.") : pl ("Wybierz krzywą docelową i kliknij OBLICZ KOREKCJĘ."), kBlue);
        return;
    }
    const auto& c = set->speakers[static_cast<size_t> (speaker)];
    const double fLo = 20.0, fHi = 20000.0;
    double top = -300.0;
    for (size_t i = 0; i < c.hz.size(); ++i) if (c.hz[i] > 25.0 && c.hz[i] < 16000.0) top = std::max ({ top, c.smoothed[i], c.target[i] });
    const double y1 = std::ceil ((top + 4.0) / 5.0) * 5.0, y0 = y1 - 40.0;
    auto plot = frame (g, inner, th, fLo, fHi, y0, y1, 10.0, "");
    // corrected range
    const float xa = plot.getX() + plot.getWidth() * static_cast<float> (std::log (c.fLow / fLo) / std::log (fHi / fLo));
    const float xb = plot.getX() + plot.getWidth() * static_cast<float> (std::log (c.fHigh / fLo) / std::log (fHi / fLo));
    g.setColour (kBlue.withAlpha (0.06f));
    g.fillRect (Rectangle<float> (xa, plot.getY(), xb - xa, plot.getHeight()));
    curve (g, plot, c.hz, c.smoothed, fLo, fHi, y0, y1, Colours::white.withAlpha (0.55f), 1.0f);
    std::vector<double> tgt (c.target);
    if (! c.isSub) for (auto& v : tgt) v += c.trimDb;
    curve (g, plot, c.hz, tgt, fLo, fHi, y0, y1, kGreen.withAlpha (0.9f), 1.2f, true);
    curve (g, plot, c.hz, ac::smoothFractional (c.hz, c.predicted, 6.0), fLo, fHi, y0, y1, kBlue, 2.0f);
    std::vector<std::pair<String, Colour>> lg { { pl ("zmierzono"), Colours::white.withAlpha (0.6f) }, { pl ("cel"), kGreen }, { pl ("przewidywane"), kBlue } };
    std::vector<double> vhz;
    auto ver = s.averagedResponse (u8 (c.name), vhz, true);
    if (! ver.empty())
    {
        auto vs = ac::smoothFractional (vhz, ver, 6.0);
        for (auto& v : vs) v -= set->headroomDb;           // the common headroom is turned back up for the comparison
        curve (g, plot, vhz, vs, fLo, fHi, y0, y1, kAmber, 1.6f);
        lg.push_back ({ pl ("zmierzono z korekcją"), kAmber });
    }
    legend (g, plot, lg);
}

void RoomCorrectionPage::drawEq (Graphics& g, Rectangle<float> r)
{
    if (speaker == 3) { drawCrossoverLoss (g, r); return; }
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    render::drawGlowText (g, pl ("FILTRY KOREKCJI (bez poziomu i zapasu)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (9.5f, true), kAmber, Justification::topLeft, 0.6f);
    if (set == nullptr || speaker >= static_cast<int> (set->speakers.size()) || set->speakers[static_cast<size_t> (speaker)].hz.empty()) return;
    const auto& c = set->speakers[static_cast<size_t> (speaker)];
    const double fLo = 20.0, fHi = 20000.0, y0 = -15.0, y1 = 10.0;
    auto plot = frame (g, inner, th, fLo, fHi, y0, y1, 5.0, "");
    curve (g, plot, c.hz, c.correctionDb, fLo, fHi, y0, y1, kAmber, 1.8f);
    g.setColour (kRed.withAlpha (0.5f));
    const float yb = plot.getBottom() - plot.getHeight() * static_cast<float> ((set->options.maxBoostDb - y0) / (y1 - y0));
    g.drawHorizontalLine (roundToInt (yb), plot.getX(), plot.getRight());
    g.setFont (mfont (9.0f, true));
    g.drawText (pl ("limit podbicia"), Rectangle<float> (plot.getX() + 4.0f, yb - 12.0f, 100.0f, 11.0f), Justification::centredLeft);
}

void RoomCorrectionPage::drawTable (Graphics& g, Rectangle<float> r)
{
    if (speaker == 3) { drawCrossoverTable (g, r); return; }
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    auto a = inner.reduced (12.0f, 8.0f);
    if (set == nullptr || speaker >= static_cast<int> (set->speakers.size()) || set->speakers[static_cast<size_t> (speaker)].hz.empty())
    {
        lines (g, a, { pl ("Korekcja: filtry parametryczne (cięcia dokładne, podbicia szerokie i ograniczone),"),
                       pl ("poziomy, opóźnienia i wspólny zapas - nic nie może przesterować."),
                       pl ("Wąskich wcięć (wygaszanie fal) nie wypełnia - tam pomaga tylko ustawienie.") }, kGreen, 10.0f);
        return;
    }
    const auto& c = set->speakers[static_cast<size_t> (speaker)];
    auto left = a.removeFromLeft (a.getWidth() * 55 / 100);
    g.setFont (mfont (9.5f, true));
    g.setColour (kGreen.withAlpha (0.85f));
    g.drawText (pl ("NR   CZĘSTOTLIWOŚĆ     Q      ZMIANA"), left.removeFromTop (14.0f), Justification::centredLeft);
    const float lh = 13.0f;
    const int perCol = jmax (1, static_cast<int> (left.getHeight() / lh));
    const float cw = left.getWidth() / 2.0f;
    for (size_t i = 0; i < c.bands.size(); ++i)
    {
        const int col = static_cast<int> (i) / perCol, row = static_cast<int> (i) % perCol;
        if (col > 1) break;
        const auto& b = c.bands[i];
        render::drawGlowText (g, String (static_cast<int> (i) + 1).paddedLeft (' ', 2) + "   " + hzText (b.hz) + "   " + n2 (b.q, 1) + "   " + sgn (b.gainDb, 1) + " dB",
                              Rectangle<float> (left.getX() + col * cw, left.getY() + row * lh, cw, lh), mfont (9.5f, true), b.gainDb > 0.0 ? kAmber : kGreen, Justification::centredLeft, 0.3f);
    }
    a.removeFromLeft (10.0f);
    StringArray ls { pl ("GŁOŚNIK ") + u8 (c.name) + "  (" + hzText (c.fLow) + " - " + hzText (c.fHigh) + ")",
                     pl ("poziom: ") + sgn (c.trimDb, 1) + pl (" dB    opóźnienie: ") + n2 (c.delayMs, 2) + " ms",
                     pl ("wspólny zapas: ") + n2 (set->headroomDb, 1) + pl (" dB (podgłośnij monitory)"),
                     pl ("odchyłka od celu: ") + n2 (c.rmsBeforeDb, 1) + String::fromUTF8 (" → ") + n2 (c.rmsAfterDb, 1) + " dB RMS",
                     pl ("A/B bez korekcji: ") + sgn (set->bypassMatchDb, 1) + pl (" dB (ta sama głośność)") };
    lines (g, a, ls, kGreen, 9.5f);
}

void RoomCorrectionPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("CEL I USTAWIENIA"), kGreen, 321);
    plate (g, col2, th, pl ("AUTOMATYCZNA KOREKCJA POMIESZCZENIA"), kBlue, 323);
    const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
    const auto t = proc.acousticSession().target();
    g.setFont (mfont (9.5f, true));
    g.setColour (darkPlate ? th.text.withAlpha (0.8f) : th.textDim);
    g.drawFittedText (u8 (t.description), descArea, Justification::topLeft, 3, 0.85f);
    {
        auto inner = render::drawDisplayWindow (g, statusArea.toFloat(), th, statusColour);
        g.setFont (mfont (10.0f, true));
        g.setColour (statusColour);
        String txt = status;
        if (txt.isEmpty())
            txt = proc.deviceManager() != nullptr ? pl ("1) wybierz cel  2) OBLICZ KOREKCJĘ  3) POMIAR WERYFIKACYJNY  4) ZAPISZ PROFIL - wtyczka w Cubase wybierze go w MONITORING.")
                                                  : pl ("W DAW: obliczanie i zapis działają; pomiar weryfikacyjny tylko w programie Standalone.");
        g.drawFittedText (txt, inner.reduced (10.0f, 6.0f).toNearestInt(), Justification::topLeft, 8, 0.85f);
    }
    drawCurves (g, curveArea.toFloat());
    drawEq (g, eqArea.toFloat());
    drawTable (g, tableArea.toFloat());
}

} // namespace mateo::gui
