// M∞ Mateo Infinity Pro - MASZYNA POMIAROWA → USTAWIENIA, etap M8: DŹWIĘK SYSTEMOWY and PROFILE ODSŁUCHU
#include "Pages.h"
#include "../PluginProcessor.h"
#include "../CorrectionProfiles.h"
#include "../HeadphoneProfiles.h"

#include <algorithm>
#include <cmath>

namespace mateo::gui
{

using namespace juce;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a), kGrey (0xff9aa0a8), kPink (0xffff6aa8);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }
    void label (Graphics& g, Rectangle<int> r, const Theme& th, const String& t)
    {
        g.setColour (th.text.withAlpha (0.85f));
        g.setFont (mfont (10.5f, true));
        g.drawText (t, r, Justification::centredLeft);
    }
    String n2 (double v, int d) { return d <= 0 ? String (roundToInt (v)) : String (v, d).replaceCharacter ('.', ','); }
    String sgn (double v, int d) { return (v > 0.0 ? "+" : "") + n2 (v, d); }
    String u8 (const std::string& s) { return String::fromUTF8 (s.c_str()); }

    // lines that wrap: each entry may take two rows
    float wrapped (Graphics& g, Rectangle<float> r, const StringArray& ls, const std::vector<Colour>& cs, float size = 10.0f)
    {
        const float lh = size + 5.0f;
        float y = r.getY();
        for (int i = 0; i < ls.size(); ++i)
        {
            const auto f = mfont (size, true);
            const float w = GlyphArrangement::getStringWidth (f, ls[i]);
            const int rows = jlimit (1, 3, static_cast<int> (std::ceil (w / jmax (1.0f, r.getWidth() - 4.0f))));
            if (y + lh * rows > r.getBottom() + 1.0f) break;
            g.setColour (cs[static_cast<size_t> (jmin (i, static_cast<int> (cs.size()) - 1))]);
            g.setFont (f);
            g.drawFittedText (ls[i], Rectangle<float> (r.getX(), y, r.getWidth(), lh * rows).toNearestInt(), Justification::topLeft, rows, 0.9f);
            y += lh * rows;
        }
        return y;
    }

    void styleRadio (TextButton& b, Colour on)
    {
        b.setClickingTogglesState (true);
        b.setColour (TextButton::buttonOnColourId, on);
    }

    double toDb (double v) { return 20.0 * std::log10 (std::max (1e-6, v)); }
}

//==============================================================================
// DŹWIĘK SYSTEMOWY
ProgramSourcePage::ProgramSourcePage (MateoProcessor& p) : proc (p)
{
    for (auto* b : { &inputsBtn, &systemBtn })
    {
        styleRadio (*b, kBlue);
        b->setRadioGroupId (8801);
        addAndMakeVisible (*b);
    }
    inputsBtn.onClick = [this] { if (inputsBtn.getToggleState()) choose (0); };
    systemBtn.onClick = [this] { if (systemBtn.getToggleState()) choose (1); };
    inputsBtn.setTooltip (pl ("Program gra parę wejść karty - np. kanały, na które TotalMix FX kieruje Loopback z wyjścia Windows."));
    systemBtn.setTooltip (pl ("Program nagrywa wybrane wyjście Windows (WASAPI loopback) i gra je przez korekcję na głośniki."));
    pairBox.onChange = [this]
    {
        if (pairBox.getSelectedId() <= 0) return;
        auto c = proc.programChoice();
        c.inputChannel = pairBox.getSelectedId() - 1;
        proc.setProgramChoice (c);
        repaint();
    };
    endpointBox.onChange = [this]
    {
        const int id = endpointBox.getSelectedId();
        if (id <= 0) return;
        auto c = proc.programChoice();
        if (id == 1) { c.endpointId.clear(); c.endpointName.clear(); }
        else if (isPositiveAndBelow (id - 2, static_cast<int> (endpoints.size())))
        {
            c.endpointId = u8 (endpoints[static_cast<size_t> (id - 2)].id);
            c.endpointName = u8 (endpoints[static_cast<size_t> (id - 2)].name);
        }
        proc.setProgramChoice (c);
        repaint();
    };
    refreshBtn.onClick = [this] { fillEndpoints(); };
    for (auto* c : std::initializer_list<Component*> { &pairBox, &endpointBox, &refreshBtn }) addAndMakeVisible (c);
    const bool standalone = proc.deviceManager() != nullptr;
    for (auto* c : std::initializer_list<Component*> { &inputsBtn, &systemBtn, &pairBox, &endpointBox, &refreshBtn }) c->setEnabled (standalone);
    (proc.programChoice().source == 1 ? systemBtn : inputsBtn).setToggleState (true, dontSendNotification);
    if (standalone)
    {
        fillPairs();
        fillEndpoints();
    }
}

ProgramSourcePage::~ProgramSourcePage() = default;

void ProgramSourcePage::choose (int source)
{
    auto c = proc.programChoice();
    c.source = source;
    proc.setProgramChoice (c);
    ppmHist.clear();
    bufHist.clear();
    targetHist.clear();
    resized();
    repaint();
}

void ProgramSourcePage::fillPairs()
{
    pairBox.clear (dontSendNotification);
    auto* dm = proc.deviceManager();
    auto* d = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
    shownInputs = d != nullptr ? d->getInputChannelNames() : StringArray();
    shownMic = proc.acousticSession().micChannel;
    const auto active = d != nullptr ? d->getActiveInputChannels() : BigInteger();
    for (int c = 0; c + 1 < shownInputs.size(); c += 2)
    {
        const bool mic = shownMic == c || shownMic == c + 1;
        String t = pl ("wejścia ") + String (c + 1) + "/" + String (c + 2) + "  (" + shownInputs[c] + " / " + shownInputs[c + 1] + ")";
        if (mic) t << pl ("  - mikrofon pomiarowy");
        else if (! active[c] || ! active[c + 1]) t << pl ("  - wyłączone w KARTA AUDIO");
        pairBox.addItem (t, c + 1);
        pairBox.setItemEnabled (c + 1, ! mic);
    }
    pairBox.setSelectedId (proc.programChoice().inputChannel + 1, dontSendNotification);
    pairBox.setTextWhenNothingSelected (shownInputs.isEmpty() ? pl ("brak wejść") : pl ("wybierz parę wejść"));
}

void ProgramSourcePage::fillEndpoints()
{
    endpointBox.clear (dontSendNotification);
    endpointBox.addItem (pl ("domyślne wyjście Windows (podąża za zmianą)"), 1);
    listError.clear();
    endpoints = platform::SystemAudioCapture::listOutputs (listError);
    const auto want = proc.programChoice().endpointId;
    int sel = 1;
    for (size_t i = 0; i < endpoints.size(); ++i)
    {
        const auto& e = endpoints[i];
        endpointBox.addItem (u8 (e.name) + (e.isDefault ? pl ("  (teraz domyślne)") : String()), static_cast<int> (i) + 2);
        if (want.isNotEmpty() && u8 (e.id) == want) sel = static_cast<int> (i) + 2;
    }
    if (want.isNotEmpty() && sel == 1)
    {
        // the chosen output is not there now (switched off?) - keep showing it
        endpointBox.addItem (proc.programChoice().endpointName + pl ("  (niedostępne)"), 999);
        sel = 999;
    }
    endpointBox.setSelectedId (sel, dontSendNotification);
}

void ProgramSourcePage::themeChanged()
{
    inputsBtn.setColour (TextButton::buttonOnColourId, kBlue);
    systemBtn.setColour (TextButton::buttonOnColourId, kBlue);
    repaint();
}

void ProgramSourcePage::refresh (engine::AnalogEngine&)
{
    const bool standalone = proc.deviceManager() != nullptr;
    if (standalone)
    {
        auto* dm = proc.deviceManager();
        auto* d = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
        const auto names = d != nullptr ? d->getInputChannelNames() : StringArray();
        if ((names != shownInputs || proc.acousticSession().micChannel != shownMic) && ! pairBox.isPopupActive()) fillPairs();
    }
    const bool sys = proc.programChoice().source == 1;
    inputsBtn.setToggleState (! sys, dontSendNotification);
    systemBtn.setToggleState (sys, dontSendNotification);
    pairBox.setVisible (! sys);
    endpointBox.setVisible (sys);
    refreshBtn.setVisible (sys);
    // levels of the program (peak with a 1,5 s hold, falling 20 dB/s)
    for (int s = 0; s < 2; ++s)
    {
        const double pk = toDb (proc.programPeak (s));
        levelDb[s] = std::max (pk, levelDb[s] - 20.0 / 30.0);
        if (pk >= holdDb[s]) { holdDb[s] = pk; holdTicks[s] = 45; }
        else if (--holdTicks[s] <= 0) holdDb[s] = std::max (levelDb[s], holdDb[s] - 1.0);
    }
    stats = proc.systemAudio().stats();
    if (sys && (++tick % 3) == 0)
    {
        // last 60 s at 10 points per second
        ppmHist.push_back (static_cast<float> (stats.ppm));
        bufHist.push_back (static_cast<float> (stats.bufferMs));
        targetHist.push_back (static_cast<float> (stats.targetMs));
        for (auto* h : { &ppmHist, &bufHist, &targetHist })
            if (h->size() > 600) h->erase (h->begin(), h->begin() + static_cast<long> (h->size() - 600));
    }
    repaint();
}

void ProgramSourcePage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 33 / 100);
    r.removeFromLeft (8);
    col2 = r.removeFromLeft (r.getWidth() * 52 / 100);
    r.removeFromLeft (8);
    col3 = r;
    {
        auto a = col1.reduced (16, 30);
        srcLabel = a.removeFromTop (16);
        auto row = a.removeFromTop (34);
        inputsBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        systemBtn.setBounds (row.reduced (2));
        a.removeFromTop (8);
        pairLabel = endLabel = a.removeFromTop (16);
        auto boxRow = a.removeFromTop (28);
        pairBox.setBounds (boxRow);
        refreshBtn.setBounds (boxRow.removeFromRight (128));
        boxRow.removeFromRight (6);
        endpointBox.setBounds (boxRow);
        a.removeFromTop (10);
        meterArea = a.removeFromTop (118);
        a.removeFromTop (8);
        statusArea = a;
    }
    {
        auto b = col2.reduced (16, 30);
        chartArea = b;
    }
    guideArea = col3.reduced (16, 30);
}

void ProgramSourcePage::drawMeters (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    render::drawGlowText (g, pl ("POZIOM PROGRAMU (przed korekcją)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kGreen, Justification::topLeft, 0.6f);
    auto a = inner.reduced (14.0f, 10.0f).withTrimmedTop (18.0f);
    const char* names[] = { "L", "P" };
    for (int s = 0; s < 2; ++s)
    {
        auto row = a.removeFromTop (24.0f);
        a.removeFromTop (6.0f);
        g.setColour (Colours::white.withAlpha (0.8f));
        g.setFont (mfont (11.0f, true));
        g.drawText (names[s], row.removeFromLeft (18.0f), Justification::centredLeft);
        auto val = row.removeFromRight (70.0f);
        auto bar = row.reduced (0.0f, 5.0f);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (bar, 2.0f);
        auto X = [&] (double db) { return bar.getX() + bar.getWidth() * static_cast<float> (jlimit (0.0, 1.0, (db + 60.0) / 60.0)); };
        const float x = X (levelDb[s]);
        ColourGradient grad (kGreen, bar.getX(), 0.0f, kRed, bar.getRight(), 0.0f, false);
        grad.addColour (0.75, kGreen);
        grad.addColour (0.9, kAmber);
        g.setGradientFill (grad);
        g.fillRect (Rectangle<float> (bar.getX(), bar.getY(), x - bar.getX(), bar.getHeight()));
        g.setColour (Colours::white.withAlpha (0.85f));
        g.fillRect (Rectangle<float> (X (holdDb[s]) - 1.0f, bar.getY(), 2.0f, bar.getHeight()));
        g.setFont (mfont (10.5f, true));
        g.drawText (levelDb[s] <= -59.9 ? String ("- - -") : n2 (holdDb[s], 1) + " dBFS", val, Justification::centredRight);
    }
    g.setColour (Colours::white.withAlpha (0.5f));
    g.setFont (mfont (8.5f, true));
    auto scale = a.removeFromTop (12.0f).withTrimmedLeft (18.0f).withTrimmedRight (70.0f);
    for (int db = -60; db <= 0; db += 12)
    {
        const float x = scale.getX() + scale.getWidth() * (db + 60) / 60.0f;
        g.drawText (String (db), Rectangle<float> (x - 14.0f, scale.getY(), 28.0f, 12.0f), Justification::centred);
    }
}

void ProgramSourcePage::drawStatus (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    StringArray ls;
    std::vector<Colour> cs;
    auto add = [&] (const String& t, Colour c) { ls.add (t); cs.push_back (c); };
    const auto dim = Colours::white.withAlpha (0.75f);
    if (proc.deviceManager() == nullptr)
    {
        add (pl ("W DAW programem jest ścieżka, na której stoi wtyczka."), kBlue);
        add (pl ("Dźwięk Windows i wybór wejść: program Standalone."), dim);
        add (pl ("Cubase: ustaw jako wyjście Windows parę kanałów karty skierowaną do Control Room albo graj dźwięk Windows przez Standalone przy zamkniętym Cubase (sterownik RME obsługuje kilka programów naraz)."), dim);
        wrapped (g, inner.reduced (12.0f, 10.0f), ls, cs);
        return;
    }
    const auto c = proc.programChoice();
    if (c.source == 0)
    {
        add (pl ("ŹRÓDŁO: WEJŚCIA ") + String (c.inputChannel + 1) + "/" + String (c.inputChannel + 2), kGreen);
        if (proc.programInputBlocked())
            add (pl ("ZABLOKOWANE: na tej parze jest mikrofon pomiarowy z ACOUSTIC LAB. Mikrofon nigdy nie trafia na głośniki."), kRed);
        else if (proc.programInputIndex (0) < 0)
            add (pl ("Ta para wejść jest wyłączona w KARTA AUDIO I PĘTLA - włącz oba kanały."), kAmber);
        else
            add (pl ("gra na głośniki przez cały łańcuch: korekcję, bass management, presety"), dim);
        add (pl ("TotalMix FX Loopback: Windows gra na wyjście karty, TotalMix oddaje je na wejście tej samej pary."), dim);
    }
    else
    {
        const auto st = proc.systemCaptureStatus();
        add (pl ("ŹRÓDŁO: DŹWIĘK WINDOWS (WASAPI loopback)"), kGreen);
        if (st.running)
        {
            add (pl ("wyjście: ") + u8 (st.endpointName) + (st.followsDefault ? pl (" (domyślne)") : String()), Colours::white);
            add (pl ("format: ") + u8 (st.format) + (st.eventDriven ? pl (", zdarzenia") : pl (", odpytywanie")) + (st.keepAlive ? pl (", podtrzymane ciszą") : String()), dim);
            add (pl ("pakiety: ") + String (st.packets) + pl (" (cisza: ") + String (st.silentPackets) + pl ("), nieciągłości: ") + String (st.glitches), dim);
        }
        else if (! st.error.empty()) add (u8 (st.error), kRed);
        else add (pl ("łączę z wyjściem Windows…"), kAmber);
        if (stats.inputRate > 0.0)
            add (n2 (stats.inputRate, 0) + " Hz -> " + n2 (stats.outputRate, 0) + pl (" Hz, zegar ") + sgn (stats.ppm, 1) + " ppm", stats.running ? kGreen : kAmber);
        add (pl ("bufor ") + n2 (stats.bufferMs, 1) + pl (" ms (cel ") + n2 (stats.targetMs, 1) + pl (" ms), przerwy: ") + String (stats.underruns)
                 + pl (", przepełnienia: ") + String (stats.overruns) + pl (", restarty: ") + String (stats.resets), dim);
        if (stats.dropped > 0) add (pl ("odrzucone próbki: ") + String (stats.dropped), kAmber);
        if (! listError.empty() && listError != st.error) add (u8 (listError), kAmber);
    }
    wrapped (g, inner.reduced (12.0f, 10.0f), ls, cs);
}

void ProgramSourcePage::drawChart (Graphics& g, Rectangle<float> r)
{
    const bool sys = proc.programChoice().source == 1;
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    render::drawGlowText (g, pl ("ZEGAR DŹWIĘKU WINDOWS WZGLĘDEM KARTY (ostatnie 60 s)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kAmber, Justification::topLeft, 0.6f);
    if (! sys || ppmHist.size() < 2)
    {
        g.setColour (kAmber.withAlpha (0.75f));
        g.setFont (mfont (11.0f, true));
        g.drawFittedText (sys ? pl ("Zbieram dane…")
                              : pl ("Przy wejściach karty zegar jest wspólny (TotalMix Loopback) - nic nie trzeba dopasowywać. Wykresy pokazują się dla dźwięku Windows."),
                          inner.reduced (30.0f).toNearestInt(), Justification::centred, 4);
        return;
    }
    auto area = inner.reduced (46.0f, 26.0f).withTrimmedTop (10.0f);
    auto top = area.removeFromTop (area.getHeight() * 0.5f - 10.0f);
    area.removeFromTop (20.0f);
    auto bottom = area;
    auto draw = [&] (Rectangle<float> plot, const std::vector<float>& v, const std::vector<float>* v2, const String& title, const String& unit, Colour c, double minSpan)
    {
        double lo = 1e9, hi = -1e9;
        for (float x : v) { lo = std::min (lo, static_cast<double> (x)); hi = std::max (hi, static_cast<double> (x)); }
        if (v2 != nullptr) for (float x : *v2) { lo = std::min (lo, static_cast<double> (x)); hi = std::max (hi, static_cast<double> (x)); }
        const double mid = 0.5 * (lo + hi), span = std::max (minSpan, (hi - lo) * 1.3);
        lo = mid - span * 0.5;
        hi = mid + span * 0.5;
        auto Y = [&] (double x) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((x - lo) / (hi - lo)); };
        g.setFont (mfont (9.0f, true));
        for (int k = 0; k <= 4; ++k)
        {
            const double val = lo + (hi - lo) * k / 4.0;
            g.setColour (th.screenGrid);
            g.drawHorizontalLine (roundToInt (Y (val)), plot.getX(), plot.getRight());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (n2 (val, span < 2.0 ? 2 : 1), Rectangle<float> (plot.getX() - 46.0f, Y (val) - 6.0f, 42.0f, 12.0f), Justification::centredRight);
        }
        g.setColour (Colours::white.withAlpha (0.6f));
        g.drawText (title + " [" + unit + "]", plot.withHeight (12.0f).translated (0.0f, -14.0f), Justification::centredLeft);
        auto line = [&] (const std::vector<float>& d, Colour col, float w)
        {
            Path p;
            const size_t n = d.size();
            for (size_t i = 0; i < n; ++i)
            {
                const float x = plot.getRight() - plot.getWidth() * static_cast<float> (n - 1 - i) / 599.0f;
                if (i == 0) p.startNewSubPath (x, Y (d[i])); else p.lineTo (x, Y (d[i]));
            }
            g.setColour (col);
            g.strokePath (p, PathStrokeType (w));
        };
        if (v2 != nullptr) line (*v2, Colours::white.withAlpha (0.45f), 1.0f);
        line (v, c, 1.6f);
    };
    draw (top, ppmHist, nullptr, pl ("korekta zegara: + dźwięk Windows biegnie szybciej"), "ppm", kAmber, 2.0);
    draw (bottom, bufHist, &targetHist, pl ("bufor (biała linia: cel)"), "ms", kGreen, 1.0);
}

void ProgramSourcePage::drawGuide (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    StringArray ls;
    std::vector<Colour> cs;
    auto head = [&] (const String& t) { ls.add (t); cs.push_back (kBlue); };
    auto text = [&] (const String& t) { ls.add (t); cs.push_back (Colours::white.withAlpha (0.72f)); };
    head (pl ("1. TOTALMIX LOOPBACK (RME, zalecane)"));
    text (pl ("W Windows wybierz jako wyjście parę kanałów karty, która nie gra na monitory (np. ostatnią parę ADAT)."));
    text (pl ("W TotalMix FX, w rzędzie Hardware Outputs, włącz Loopback dla tej pary: jej sygnał trafia do nagrywania zamiast wejścia."));
    text (pl ("Tutaj: WEJŚCIA KARTY i ta sama para. Zegar jest wspólny, opóźnienie tylko bufora karty."));
    ls.add (""); cs.push_back (Colours::white);
    head (pl ("2. DŹWIĘK WINDOWS (WASAPI)"));
    text (pl ("Wybierz wyjście Windows, które nie gra bezpośrednio na monitory - inaczej usłyszysz dźwięk dwa razy: bez korekcji i z korekcją."));
    text (pl ("Program sam dopasowuje częstotliwość i dryf zegara (opóźnienie ok. 30 ms). Windows nie oddaje w pętli treści chronionych DRM."));
    ls.add (""); cs.push_back (Colours::white);
    head (pl ("OPÓŹNIENIE"));
    text (pl ("Wejścia karty: tylko bufor karty i korekcji. Dźwięk Windows: dodatkowo bufor pętli (ok. 30 ms, rośnie sam o 10 ms po każdej przerwie) - film i dźwięk zostają zgodne."));
    ls.add (""); cs.push_back (Colours::white);
    head (pl ("BEZPIECZEŃSTWO"));
    text (pl ("Para z mikrofonem pomiarowym jest zablokowana. Ogranicznik korekcji chroni głośniki także przy dźwięku Windows."));
    wrapped (g, inner.reduced (12.0f, 10.0f), ls, cs, 9.8f);
}

void ProgramSourcePage::paint (Graphics& g)
{
    const bool standalone = proc.deviceManager() != nullptr;
    plate (g, col1, th, pl ("ŹRÓDŁO PROGRAMU (STANDALONE)"), standalone ? kGreen : kGrey, 111);
    plate (g, col2, th, pl ("DŹWIĘK WINDOWS: ZEGAR I BUFOR"), proc.programChoice().source == 1 && stats.running ? kAmber : kGrey, 112);
    plate (g, col3, th, pl ("JAK USTAWIĆ"), kBlue, 113);
    label (g, srcLabel, th, pl ("CO GRA PROGRAM"));
    label (g, pairLabel, th, proc.programChoice().source == 1 ? pl ("WYJŚCIE WINDOWS DO NAGRANIA") : pl ("PARA WEJŚĆ KARTY"));
    drawMeters (g, meterArea.toFloat());
    drawStatus (g, statusArea.toFloat());
    drawChart (g, chartArea.toFloat());
    drawGuide (g, guideArea.toFloat());
}

//==============================================================================
// PROFILE ODSŁUCHU
struct ListeningProfilesPage::ListModel : public ListBoxModel
{
    explicit ListModel (ListeningProfilesPage& o) : owner (o) {}
    int getNumRows() override { return static_cast<int> (owner.entries.size()); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool sel) override
    {
        if (! isPositiveAndBelow (row, static_cast<int> (owner.entries.size()))) return;
        const auto& e = owner.entries[static_cast<size_t> (row)];
        if (e.header)
        {
            g.setColour (kBlue.withAlpha (0.9f));
            g.setFont (mfont (10.0f, true));
            g.drawText (e.name, 6, 0, w - 8, h, Justification::bottomLeft);
            return;
        }
        if (sel)
        {
            g.setColour (kBlue.withAlpha (0.28f));
            g.fillRoundedRectangle (Rectangle<float> (2.0f, 1.0f, w - 4.0f, h - 2.0f), 3.0f);
        }
        const bool current = e.name == owner.proc.listeningProfileName();
        g.setColour (current ? kGreen : Colours::white.withAlpha (sel ? 1.0f : 0.8f));
        g.setFont (mfont (11.5f, current || sel));
        g.drawText ((current ? String::fromUTF8 ("● ") : String ("   ")) + e.name, 10, 0, w - 14, h, Justification::centredLeft);
    }
    void selectedRowsChanged (int) override
    {
        if (const auto* e = owner.selected()) owner.proc.uiState.setProperty ("lpSelect", e->name, nullptr);
        owner.repaint();
    }
    void listBoxItemDoubleClicked (int row, const MouseEvent&) override
    {
        if (isPositiveAndBelow (row, static_cast<int> (owner.entries.size())) && ! owner.entries[static_cast<size_t> (row)].header) owner.apply();
    }
    ListeningProfilesPage& owner;
};

ListeningProfilesPage::ListeningProfilesPage (MateoProcessor& p) : proc (p)
{
    model = std::make_unique<ListModel> (*this);
    list.setModel (model.get());
    list.setRowHeight (24);
    list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    list.setOutlineThickness (0);
    addAndMakeVisible (list);
    nameEdit.setTextToShowWhenEmpty (pl ("nazwa nowego profilu"), Colours::white.withAlpha (0.4f));
    nameEdit.setFont (mfont (12.0f));
    addAndMakeVisible (nameEdit);
    applyBtn.onClick = [this] { apply(); };
    saveBtn.onClick = [this] { save (false); };
    overwriteBtn.onClick = [this] { save (true); };
    deleteBtn.onClick = [this]
    {
        const auto* e = selected();
        if (e == nullptr || e->factory) return;
        message = ListeningProfiles::remove (e->name) ? pl ("Usunięto profil: ") + e->name : pl ("Nie udało się usunąć: ") + e->name;
        messageColour = kAmber;
        fillList();
        repaint();
    };
    exportBtn.onClick = [this]
    {
        ListeningProfile prof;
        if (! selectedProfile (prof)) return;
        chooser = std::make_unique<FileChooser> (pl ("Zapisz profil odsłuchu"), File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (CorrectionProfiles::safeName (prof.name) + ".mlp"), "*.mlp");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, prof] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            const auto e = ListeningProfiles::exportTo (prof, f.withFileExtension ("mlp"));
            message = e.isEmpty() ? pl ("Zapisano: ") + f.withFileExtension ("mlp").getFullPathName() : e;
            messageColour = e.isEmpty() ? kGreen : kRed;
            repaint();
        });
    };
    importBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Profil odsłuchu (.mlp)"), File(), "*.mlp");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            ListeningProfile prof;
            String err;
            if (ListeningProfiles::importFrom (f, prof, err)) err = ListeningProfiles::save (prof);
            message = err.isEmpty() ? pl ("Zaimportowano profil: ") + prof.name : err;
            messageColour = err.isEmpty() ? kGreen : kRed;
            fillList();
            repaint();
        });
    };
    // correction and headphone profiles to another computer
    corrExportBtn.onClick = [this]
    {
        const auto* c = proc.correctionProfile();
        if (c == nullptr) return;
        const auto var = CorrectionProfiles::toVar (*c);
        chooser = std::make_unique<FileChooser> (pl ("Zapisz profil korekcji"), File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (CorrectionProfiles::safeName (proc.correctionProfileName()) + ".mcorr"), "*.mcorr");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, var] (const FileChooser& fc)
        {
            const auto f = fc.getResult().withFileExtension ("mcorr");
            if (fc.getResult() == File()) return;
            const bool ok = f.replaceWithText (JSON::toString (var, false));
            message = ok ? pl ("Zapisano profil korekcji: ") + f.getFullPathName() : pl ("Nie udało się zapisać: ") + f.getFullPathName();
            messageColour = ok ? kGreen : kRed;
            repaint();
        });
    };
    corrImportBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Profil korekcji (.mcorr)"), File(), "*.mcorr");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            monitor::CorrectionProfile c;
            String err;
            if (f.getSize() > (8 << 20)) err = pl ("Plik jest za duży.");
            else if (CorrectionProfiles::fromVar (JSON::parse (f.loadFileAsString()), c, err)) err = CorrectionProfiles::save (c);
            message = err.isEmpty() ? pl ("Zaimportowano profil korekcji: ") + u8 (c.name) + pl (" (wybór: MONITORING)") : err;
            messageColour = err.isEmpty() ? kGreen : kRed;
            repaint();
        });
    };
    phonesExportBtn.onClick = [this]
    {
        const auto* h = proc.headphoneProfile();
        if (h == nullptr) return;
        const auto var = HeadphoneProfiles::toVar (*h);
        chooser = std::make_unique<FileChooser> (pl ("Zapisz profil słuchawek"), File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (CorrectionProfiles::safeName (proc.headphoneProfileName()) + ".mhp"), "*.mhp");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, var] (const FileChooser& fc)
        {
            const auto f = fc.getResult().withFileExtension ("mhp");
            if (fc.getResult() == File()) return;
            const bool ok = f.replaceWithText (JSON::toString (var, false));
            message = ok ? pl ("Zapisano profil słuchawek: ") + f.getFullPathName() : pl ("Nie udało się zapisać: ") + f.getFullPathName();
            messageColour = ok ? kGreen : kRed;
            repaint();
        });
    };
    phonesImportBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Profil słuchawek (.mhp)"), File(), "*.mhp");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            headphone::HeadphoneProfile h;
            String err;
            if (f.getSize() > (2 << 20)) err = pl ("Plik jest za duży.");
            else if (HeadphoneProfiles::fromVar (JSON::parse (f.loadFileAsString()), h, err)) err = HeadphoneProfiles::save (h);
            message = err.isEmpty() ? pl ("Zaimportowano profil słuchawek: ") + u8 (h.name) + pl (" (wybór: HEADPHONE LAB)") : err;
            messageColour = err.isEmpty() ? kGreen : kRed;
            repaint();
        });
    };
    applyBtn.setTooltip (pl ("Ustawia MASZYNĘ POMIAROWĄ według profilu (podwójne kliknięcie na liście robi to samo)."));
    saveBtn.setTooltip (pl ("Zapisuje obecne ustawienia odsłuchu pod nazwą wpisaną obok."));
    for (auto* b : { &applyBtn, &saveBtn, &overwriteBtn, &deleteBtn, &exportBtn, &importBtn, &corrExportBtn, &corrImportBtn, &phonesExportBtn, &phonesImportBtn })
        addAndMakeVisible (*b);
    fillList();
    // the row chosen last time, else the profile in use
    const auto want = proc.uiState.getProperty ("lpSelect", proc.listeningProfileName()).toString();
    for (size_t i = 0; i < entries.size(); ++i)
        if (! entries[i].header && entries[i].name == want) list.selectRow (static_cast<int> (i));
}

ListeningProfilesPage::~ListeningProfilesPage() { list.setModel (nullptr); }

void ListeningProfilesPage::fillList()
{
    const auto* sel = selected();
    const String keep = sel != nullptr ? sel->name : String();
    entries.clear();
    entries.push_back ({ pl ("PRESETY FABRYCZNE"), true, true });
    for (const auto& f : ListeningProfiles::factory()) entries.push_back ({ f.name, true, false });
    shownUser = ListeningProfiles::list();
    entries.push_back ({ pl ("TWOJE PROFILE"), false, true });
    for (const auto& n : shownUser) entries.push_back ({ n, false, false });
    list.updateContent();
    for (size_t i = 0; i < entries.size(); ++i)
        if (! entries[i].header && entries[i].name == keep) list.selectRow (static_cast<int> (i), false, true);
    list.repaint();
}

const ListeningProfilesPage::Entry* ListeningProfilesPage::selected() const
{
    const int row = list.getSelectedRow();
    if (! isPositiveAndBelow (row, static_cast<int> (entries.size())) || entries[static_cast<size_t> (row)].header) return nullptr;
    return &entries[static_cast<size_t> (row)];
}

bool ListeningProfilesPage::selectedProfile (ListeningProfile& out) const
{
    const auto* e = selected();
    if (e == nullptr) return false;
    String err;
    return ListeningProfiles::load (e->name, out, err);
}

void ListeningProfilesPage::apply()
{
    ListeningProfile prof;
    if (! selectedProfile (prof)) { message = pl ("Wybierz profil na liście."); messageColour = kAmber; repaint(); return; }
    const auto r = proc.applyListeningProfile (prof);
    showResult (r.changed, r.kept, r.problems, pl ("WCZYTANO: ") + prof.name);
    list.repaint();
}

void ListeningProfilesPage::save (bool overwrite)
{
    String name = nameEdit.getText().trim();
    if (overwrite)
    {
        const auto* e = selected();
        if (e == nullptr || e->factory) { message = pl ("Zaznacz na liście swój profil do nadpisania."); messageColour = kAmber; repaint(); return; }
        name = e->name;
    }
    const auto prof = proc.captureListeningProfile (name);
    const auto err = ListeningProfiles::save (prof);
    message = err.isEmpty() ? (overwrite ? pl ("Nadpisano profil: ") : pl ("Zapisano profil: ")) + name : err;
    messageColour = err.isEmpty() ? kGreen : kRed;
    if (err.isEmpty() && ! overwrite) nameEdit.clear();
    fillList();
    for (size_t i = 0; i < entries.size(); ++i)
        if (! entries[i].header && entries[i].name == name) list.selectRow (static_cast<int> (i));
    repaint();
}

void ListeningProfilesPage::showResult (const StringArray& c, const StringArray& k, const StringArray& p, const String& what)
{
    changed = c;
    kept = k;
    problems = p;
    resultTitle = what;
    message.clear();
    repaint();
}

void ListeningProfilesPage::themeChanged()
{
    nameEdit.setColour (TextEditor::backgroundColourId, Colours::black.withAlpha (0.45f));
    nameEdit.setColour (TextEditor::textColourId, Colours::white);
    nameEdit.setColour (TextEditor::outlineColourId, kBlue.withAlpha (0.4f));
    applyBtn.setColour (TextButton::buttonColourId, kBlue.darker (0.4f));
    saveBtn.setColour (TextButton::buttonColourId, kGreen.darker (0.9f));
    repaint();
}

void ListeningProfilesPage::refresh (engine::AnalogEngine&)
{
    if (++listTick >= 60)
    {
        listTick = 0;
        if (ListeningProfiles::list() != shownUser) fillList();
    }
    const auto* e = selected();
    applyBtn.setEnabled (e != nullptr);
    overwriteBtn.setEnabled (e != nullptr && ! e->factory);
    deleteBtn.setEnabled (e != nullptr && ! e->factory);
    exportBtn.setEnabled (e != nullptr);
    saveBtn.setEnabled (nameEdit.getText().trim().isNotEmpty());
    corrExportBtn.setEnabled (proc.correctionProfile() != nullptr);
    phonesExportBtn.setEnabled (proc.headphoneProfile() != nullptr);
    repaint();
}

void ListeningProfilesPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 30 / 100);
    r.removeFromLeft (8);
    col2 = r.removeFromLeft (r.getWidth() * 55 / 100);
    r.removeFromLeft (8);
    col3 = r;
    {
        auto a = col1.reduced (16, 30);
        auto btns = a.removeFromBottom (32 * 3 + 8);
        listArea = a.withTrimmedBottom (6);
        list.setBounds (listArea.reduced (4));
        auto row = btns.removeFromTop (32);
        applyBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        exportBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        importBtn.setBounds (row.reduced (2));
        btns.removeFromTop (4);
        row = btns.removeFromTop (32);
        nameEdit.setBounds (row.removeFromLeft (row.getWidth() * 60 / 100).reduced (2, 3));
        saveBtn.setBounds (row.reduced (2));
        btns.removeFromTop (4);
        row = btns.removeFromTop (32);
        overwriteBtn.setBounds (row.removeFromLeft (row.getWidth() * 65 / 100).reduced (2));
        deleteBtn.setBounds (row.reduced (2));
    }
    contentsArea = col2.reduced (16, 30);
    {
        auto c = col3.reduced (16, 30);
        auto t = c.removeFromBottom (16 + 4 + 32 * 2 + 4);
        transferLabel = t.removeFromTop (16);
        t.removeFromTop (4);
        auto row = t.removeFromTop (32);
        corrExportBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        corrImportBtn.setBounds (row.reduced (2));
        t.removeFromTop (4);
        row = t.removeFromTop (32);
        phonesExportBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        phonesImportBtn.setBounds (row.reduced (2));
        c.removeFromBottom (8);
        resultArea = c;
    }
}

void ListeningProfilesPage::drawContents (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    ListeningProfile prof;
    if (! selectedProfile (prof))
    {
        g.setColour (kBlue.withAlpha (0.75f));
        g.setFont (mfont (11.5f, true));
        g.drawFittedText (pl ("Wybierz profil na liście, żeby zobaczyć, co ustawia.\n\nProfil odsłuchu zapamiętuje całą MASZYNĘ POMIAROWĄ: korekcję i jej profil, tryb pracy i fazę, bass management, preset brzmienia, analog w odsłuchu, słuchawki i wirtualną reżyserkę. Tryb instancji (MIX / MONITOR) nigdy się nie zmienia."),
                          inner.reduced (30.0f).toNearestInt(), Justification::centred, 10);
        return;
    }
    const auto now = proc.captureListeningProfile ({});
    auto a = inner.reduced (14.0f, 10.0f);
    render::drawGlowText (g, prof.name + (prof.factory ? pl ("   (preset fabryczny)") : String()), a.removeFromTop (18.0f), mfont (12.5f, true), kBlue, Justification::centredLeft, 0.6f);
    if (prof.description.isNotEmpty())
    {
        g.setColour (Colours::white.withAlpha (0.7f));
        g.setFont (mfont (10.0f, true));
        g.drawFittedText (prof.description, a.removeFromTop (30.0f).toNearestInt(), Justification::topLeft, 2, 0.9f);
    }
    a.removeFromTop (6.0f);
    const float c1 = a.getWidth() * 0.40f, c2 = a.getWidth() * 0.33f;
    auto header = a.removeFromTop (16.0f);
    g.setFont (mfont (9.5f, true));
    g.setColour (kBlue.withAlpha (0.85f));
    g.drawText (pl ("USTAWIENIE"), header.removeFromLeft (c1), Justification::centredLeft);
    g.drawText (pl ("W PROFILU"), header.removeFromLeft (c2), Justification::centredLeft);
    g.drawText (pl ("TERAZ"), header, Justification::centredLeft);
    int differ = 0;
    for (const auto& k : ListeningProfiles::keys())
    {
        if (a.getHeight() < 15.0f) break;
        const Identifier key (k);
        auto row = a.removeFromTop (17.0f);
        const bool inProfile = prof.values.contains (key);
        const auto nowText = ListeningProfiles::valueText (key, now.values[key]);
        const auto profText = inProfile ? ListeningProfiles::valueText (key, prof.values[key]) : pl ("bez zmian");
        const bool diff = inProfile && profText != nowText;
        // the headphone switch is kept by an instance in a DAW
        const bool keptHere = key.toString() == "headphones" && diff && ! proc.isStandaloneApp();
        if (diff && ! keptHere) ++differ;
        g.setFont (mfont (10.5f, true));
        g.setColour (Colours::white.withAlpha (inProfile ? 0.85f : 0.4f));
        g.drawText (ListeningProfiles::label (key), row.removeFromLeft (c1).withTrimmedRight (6.0f), Justification::centredLeft, true);
        g.setColour (! inProfile ? Colours::white.withAlpha (0.35f) : (keptHere ? kGrey : (diff ? kAmber : kGreen)));
        g.drawText (profText, row.removeFromLeft (c2).withTrimmedRight (8.0f), Justification::centredLeft, true);
        g.setColour (Colours::white.withAlpha (0.6f));
        g.drawText (nowText + (keptHere ? pl ("  (DAW: zostaje)") : String()), row, Justification::centredLeft, true);
    }
    a.removeFromTop (4.0f);
    g.setColour (differ > 0 ? kAmber : kGreen);
    g.setFont (mfont (10.5f, true));
    g.drawText (differ > 0 ? pl ("Wczytanie zmieni ustawień: ") + String (differ) + pl (" (pomarańczowe)") : pl ("Obecne ustawienia są zgodne z tym profilem."), a.removeFromTop (16.0f), Justification::centredLeft);
}

void ListeningProfilesPage::drawResult (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    StringArray ls;
    std::vector<Colour> cs;
    auto add = [&] (const String& t, Colour c) { ls.add (t); cs.push_back (c); };
    add (pl ("PROFIL W UŻYCIU: ") + (proc.listeningProfileName().isNotEmpty() ? proc.listeningProfileName() : pl ("(żaden)")), kGreen);
    if (message.isNotEmpty()) add (message, messageColour);
    if (resultTitle.isNotEmpty())
    {
        add ("", Colours::white);
        add (resultTitle, kBlue);
        if (changed.isEmpty() && kept.isEmpty() && problems.isEmpty()) add (pl ("nic nie trzeba było zmieniać"), Colours::white.withAlpha (0.7f));
        for (const auto& c : changed) add (pl ("✓ ") + c, Colours::white.withAlpha (0.85f));
        for (const auto& k : kept) add (pl ("= ") + k, kGrey);
        for (const auto& p : problems) add (pl ("! ") + p, kRed);
    }
    wrapped (g, inner.reduced (12.0f, 10.0f), ls, cs);
}

void ListeningProfilesPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("PROFILE ODSŁUCHU"), proc.listeningProfileName().isNotEmpty() ? kGreen : kGrey, 121);
    plate (g, col2, th, pl ("CO USTAWIA PROFIL"), kBlue, 122);
    plate (g, col3, th, pl ("WYNIK I PRZENOSZENIE"), kGreen, 123);
    {
        auto la = listArea.toFloat();
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (la, 4.0f);
        g.setColour (kBlue.withAlpha (0.25f));
        g.drawRoundedRectangle (la, 4.0f, 1.0f);
    }
    drawContents (g, contentsArea.toFloat());
    drawResult (g, resultArea.toFloat());
    label (g, transferLabel, th, pl ("PROFILE KOREKCJI I SŁUCHAWEK NA INNY KOMPUTER (pliki)"));
}

//==============================================================================
// USTAWIENIA: three views
SettingsLabPage::SettingsLabPage (MateoProcessor& p) : proc (p), device (p), source (p), profiles (p)
{
    tabs.addTab (pl ("KARTA AUDIO I PĘTLA"), Colours::transparentBlack, &device, false);
    tabs.addTab (pl ("DŹWIĘK SYSTEMOWY"), Colours::transparentBlack, &source, false);
    tabs.addTab (pl ("PROFILE ODSŁUCHU"), Colours::transparentBlack, &profiles, false);
    tabs.setTabBarDepth (28);
    tabs.getTabbedButtonBar().getProperties().set ("wide", true);
    tabs.setCurrentTabIndex (jlimit (0, 2, static_cast<int> (proc.uiState.getProperty ("setSub", 0))));
    listener.onChange = [this] { proc.uiState.setProperty ("setSub", tabs.getCurrentTabIndex(), nullptr); };
    tabs.getTabbedButtonBar().addChangeListener (&listener);
    addAndMakeVisible (tabs);
}

SettingsLabPage::~SettingsLabPage() { tabs.getTabbedButtonBar().removeChangeListener (&listener); }

void SettingsLabPage::showView (int index) { tabs.setCurrentTabIndex (jlimit (0, 2, index)); }

void SettingsLabPage::refresh (engine::AnalogEngine& e)
{
    if (auto* pg = dynamic_cast<Page*> (tabs.getCurrentContentComponent())) pg->refresh (e);
}

void SettingsLabPage::themeChanged()
{
    for (auto* pg : std::initializer_list<Page*> { &device, &source, &profiles }) pg->setTheme (th);
}

void SettingsLabPage::resized() { tabs.setBounds (getLocalBounds()); }

} // namespace mateo::gui
