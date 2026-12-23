// Mateo Engineering Studio Pro - DNA and PRZESTRZEŃ pages (Etap 4)
#include <cstdint>   // GCC 15: no longer included indirectly
#include "Pages.h"
#include "../PluginProcessor.h"

namespace mateo::gui
{

using namespace juce;

namespace
{
    String valueText (const dna::Change& c, double v)
    {
        if (c.id == "mode")
        {
            static const char* m[] = { "pojedyncze urządzenie", "pełny tor", "matryca" };
            return pl (m[jlimit (0, 2, roundToInt (v))]);
        }
        if (c.id == "model") return modelTitlePl (static_cast<engine::ModelId> (jlimit (0, static_cast<int> (engine::ModelId::Count) - 1, roundToInt (v))));
        if (c.id == "seed") return String (roundToInt (v));
        return String (v, 1) + " " + pl (c.unit.c_str());
    }

    String geneText (int g)
    {
        if (g == -10) return "rodzic A";
        if (g == -11) return "rodzic B";
        return pl (dna::geneName (g));
    }

    // simple RBJ biquad for the band analysis
    struct Bq
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void set (bool high, double f, double fs)
        {
            const double w = MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
            const double a0 = 1.0 + al;
            if (high) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = (1 + c) / 2 / a0; }
            else      { b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0;  b2 = (1 - c) / 2 / a0; }
            a1 = -2 * c / a0; a2 = (1 - al) / a0; z1 = z2 = 0;
        }
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
}

//==============================================================================
void DnaChangeList::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    render::drawDisplayWindow (g, r, th, th.accent);
    auto head = r.reduced (10.0f, 0.0f).removeFromTop (static_cast<float> (kHeadH));
    g.setColour (th.accent);
    g.setFont (mfont (11.0f, true));
    const float c0 = 26.0f, c1 = head.getWidth() * 0.36f, c2 = head.getWidth() * 0.17f, c3 = head.getWidth() * 0.17f, c4 = head.getWidth() * 0.12f;
    float x = head.getX();
    const std::pair<float, const char*> cols[] = { { c0, "" }, { c1, "PARAMETR" }, { c2, "BYŁO" }, { c3, "BĘDZIE" }, { c4, "ZMIANA" },
                                                   { head.getWidth() - (c0 + c1 + c2 + c3 + c4), "GEN" } };
    for (const auto& col : cols)
    {
        g.drawText (pl (col.second), Rectangle<float> (x, head.getY(), col.first, head.getHeight()), Justification::centredLeft);
        x += col.first;
    }
    if (changes.empty())
    {
        g.setColour (Colours::white.withAlpha (0.5f));
        g.setFont (mfont (12.0f));
        g.drawFittedText (emptyText, getLocalBounds().reduced (24), Justification::centred, 6);
        return;
    }
    float y = static_cast<float> (kHeadH);
    for (size_t i = 0; i < changes.size() && y + kRowH <= r.getBottom(); ++i)
    {
        const auto& c = changes[i];
        auto row = Rectangle<float> (r.getX() + 10.0f, y, r.getWidth() - 20.0f, static_cast<float> (kRowH));
        if (i % 2 == 0) { g.setColour (Colours::white.withAlpha (0.035f)); g.fillRect (row); }
        // lock
        auto lk = Rectangle<float> (14.0f, 12.0f).withCentre ({ row.getX() + 10.0f, row.getCentreY() + 1.0f });
        g.setColour (c.locked ? Colour (0xffffc23a) : Colours::white.withAlpha (0.25f));
        g.drawRoundedRectangle (lk.withTrimmedTop (4.0f), 2.0f, 1.4f);
        Path shackle;
        shackle.addCentredArc (lk.getCentreX(), lk.getY() + 4.0f, 4.0f, 4.0f, 0.0f, -MathConstants<float>::halfPi, c.locked ? MathConstants<float>::halfPi : 0.0f, true);
        g.strokePath (shackle, PathStrokeType (1.4f));
        float xx = row.getX() + c0;
        g.setFont (mfont (11.5f, ! c.locked));
        g.setColour (c.locked ? Colours::white.withAlpha (0.45f) : Colours::white.withAlpha (0.9f));
        g.drawFittedText (pl (c.name.c_str()), Rectangle<float> (xx, row.getY(), c1, row.getHeight()).toNearestInt(), Justification::centredLeft, 1, 0.7f); xx += c1;
        g.setColour (Colours::white.withAlpha (0.6f));
        g.drawText (valueText (c, c.before), Rectangle<float> (xx, row.getY(), c2, row.getHeight()), Justification::centredLeft); xx += c2;
        g.setColour (c.locked ? Colours::white.withAlpha (0.45f) : th.accent);
        g.drawText (c.locked ? pl ("zablokowany") : valueText (c, c.after), Rectangle<float> (xx, row.getY(), c3, row.getHeight()), Justification::centredLeft); xx += c3;
        const double d = c.after - c.before;
        const bool numeric = c.id != "mode" && c.id != "model" && c.id != "seed";
        g.setColour (d > 0 ? Colour (0xff3ddc6a) : Colour (0xffff7a4a));
        g.drawText (numeric && ! c.locked ? (d > 0 ? "+" : "") + String (d, 1) : String(), Rectangle<float> (xx, row.getY(), c4, row.getHeight()), Justification::centredLeft); xx += c4;
        g.setColour (c.gene >= 0 ? knobRingColour (c.gene * 2, th) : Colours::white.withAlpha (0.55f));
        g.drawFittedText (geneText (c.gene), Rectangle<float> (xx, row.getY(), row.getRight() - xx, row.getHeight()).toNearestInt(), Justification::centredLeft, 1, 0.7f);
        y += kRowH;
    }
}

void DnaChangeList::mouseUp (const MouseEvent& e)
{
    const int i = (static_cast<int> (e.position.y) - kHeadH) / kRowH;
    if (locks == nullptr || ! isPositiveAndBelow (i, static_cast<int> (changes.size()))) return;
    auto& c = changes[static_cast<size_t> (i)];
    if (locks->count (c.id)) locks->erase (c.id); else locks->insert (c.id);
    if (onLockChanged) onLockChanged();
}

//==============================================================================
DnaPage::DnaPage (MateoProcessor& p) : proc (p)
{
    for (int k = 0; k < dna::kGenes; ++k)
    {
        auto& s = genes[k];
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::TextBoxBelow, false, 60, 18);
        s.setRange (0.0, 100.0, 1.0);
        s.setValue (50.0, dontSendNotification);
        s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        s.setDoubleClickReturnValue (true, 50.0);
        s.setTooltip (pl (dna::geneDescription (k)));
        s.onValueChange = [this] { storeGenome(); };
        addAndMakeVisible (s);
        geneLabels[k].setText (pl (dna::geneName (k)), dontSendNotification);
        geneLabels[k].setJustificationType (Justification::centred);
        geneLabels[k].setFont (mfont (11.5f, true));
        addAndMakeVisible (geneLabels[k]);
    }
    for (int f = 0; f < dna::kFamilies; ++f) family.addItem (pl ("RODZINA: ") + plUpper (pl (dna::familyName (f))), f + 1);
    family.setSelectedItemIndex (0, dontSendNotification);
    family.onChange = [this] { storeGenome(); };
    mutation.setRange (0.0, 100.0, 1.0);
    mutation.setValue (25.0, dontSendNotification);
    mutation.setTextValueSuffix (" %");
    mutation.onValueChange = [this] { storeGenome(); };
    mutationLabel.setText ("MUTACJA", dontSendNotification);
    mutationLabel.setFont (mfont (11.0f, true));
    seedLabel.setFont (mfont (12.0f, true));
    code.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 15.0f, Font::bold)));
    code.setJustification (Justification::centred);

    newSeed.onClick = [this] { seed = static_cast<std::uint32_t> (Random::getSystemRandom().nextInt ({ 1, 65535 })); storeGenome(); propose(); };
    generateBtn.onClick = [this] { proposalIsCross = false; propose(); };
    applyBtn.onClick = [this]
    {
        proc.applyDnaChanges (list.changes);
        list.emptyText = pl ("Zastosowano. Brzmienie ma teraz DNA ") + code.getText() + pl (".\nNaciśnij ZMIERZ DNA BRZMIENIA, aby sprawdzić odcisk zmierzony na obwodzie.");
        list.changes.clear();
        list.repaint();
    };
    crossBtn.onClick = [this]
    {
        proposalIsCross = true;
        list.changes = dna::crossover (proc.snapshotValues (0), proc.snapshotValues (1), seed, 0.0, proc.currentValues(), locks);
        list.repaint();
    };
    crossBtn.setTooltip (pl ("Każdy parametr dziedziczony z migawki A albo B (losowo, z ziarna); struktura toru z jednego rodzica"));
    measureBtn.onClick = [this] { proc.measureDnaAsync(); };
    measureBtn.setTooltip (pl ("Mierzy na obwodzie: parzyste/nieparzyste harmoniczne i nachylenie (CIEPŁO), THD (NASYCENIE), "
                               "sygnał różnicowy dla wejścia mono (PRZESTRZEŃ), szum (WIEK), różnicę dwóch odtworzeń (STABILNOŚĆ), "
                               "zmianę współczynnika szczytu uderzeń (TRANSJENTY)"));
    copyBtn.onClick = [this] { SystemClipboard::copyTextToClipboard (code.getText()); };
    loadBtn.onClick = [this]
    {
        dna::Genome g;
        if (dna::decode (code.getText().toStdString(), g)) { setGenome (g); propose(); }
        else list.emptyText = pl ("Nieprawidłowy kod DNA (zła długość albo suma kontrolna). Przykład: ") + String (dna::encode (dna::Genome()));
        list.repaint();
    };
    unlockBtn.onClick = [this] { locks.clear(); if (! proposalIsCross) propose(); else list.repaint(); };
    list.locks = &locks;
    list.onLockChanged = [this] { if (! proposalIsCross) propose(); else crossBtn.onClick(); };
    list.emptyText = pl ("Ustaw geny i naciśnij GENERUJ PROPOZYCJĘ.\nKażdy parametr na liście pokazuje wartość obecną, proponowaną i gen, który ją zmienia.\n"
                         "Kliknij wiersz, aby zablokować parametr (zostaje bez zmian).");

    for (auto* c : std::initializer_list<Component*> { &family, &mutation, &mutationLabel, &seedLabel, &newSeed, &generateBtn, &applyBtn, &crossBtn,
                                                       &measureBtn, &copyBtn, &loadBtn, &unlockBtn, &code, &list })
        addAndMakeVisible (c);

    // restore the genome of this session
    dna::Genome g;
    if (dna::decode (proc.uiState.getProperty ("dnaCode", String()).toString().toStdString(), g)) setGenome (g);
    else { seed = 1; storeGenome(); }
    startTimerHz (8);
    themeChanged();
}

DnaPage::~DnaPage() { stopTimer(); }

dna::Genome DnaPage::genome() const
{
    dna::Genome g;
    for (int k = 0; k < dna::kGenes; ++k) g.genes[static_cast<size_t> (k)] = genes[k].getValue();
    g.family = jmax (0, family.getSelectedItemIndex());
    g.mutation = mutation.getValue();
    g.seed = seed;
    return g;
}

void DnaPage::setGenome (const dna::Genome& g)
{
    for (int k = 0; k < dna::kGenes; ++k) genes[k].setValue (g.genes[static_cast<size_t> (k)], dontSendNotification);
    family.setSelectedItemIndex (g.family, dontSendNotification);
    mutation.setValue (g.mutation, dontSendNotification);
    seed = g.seed;
    storeGenome();
}

void DnaPage::storeGenome()
{
    const auto c = String (dna::encode (genome()));
    code.setText (c, false);
    proc.uiState.setProperty ("dnaCode", c, nullptr);
    seedLabel.setText ("ZIARNO " + String (seed), dontSendNotification);
    repaint (radarArea);
}

void DnaPage::propose()
{
    list.changes = dna::generate (genome(), proc.currentValues(), locks);
    if (list.changes.empty()) list.emptyText = pl ("Obecne ustawienia mają już to DNA - nic do zmiany.");
    list.repaint();
}

void DnaPage::timerCallback()
{
    const bool busy = proc.dnaMeasuring();
    measureBtn.setEnabled (! busy);
    progress = proc.dnaProgress();
    engine::lab::DnaFingerprint f;
    if (! busy && proc.dnaResult (f)) { measured = f; hasMeasured = true; }
    repaint (radarArea);
}

void DnaPage::themeChanged()
{
    const auto caseText = (th.neon || ! th.woodCase) ? th.text : Colours::white.withAlpha (0.92f);
    for (int k = 0; k < dna::kGenes; ++k)
    {
        genes[k].setColour (Slider::rotarySliderFillColourId, knobRingColour (k * 2, th));
        genes[k].setColour (Slider::textBoxTextColourId, caseText);
        geneLabels[k].setColour (Label::textColourId, caseText);
    }
    mutationLabel.setColour (Label::textColourId, caseText);
    seedLabel.setColour (Label::textColourId, caseText);
    mutation.setColour (Slider::textBoxTextColourId, caseText);
    mutation.setColour (Slider::trackColourId, th.accent);
    code.setColour (TextEditor::textColourId, th.accent);
    code.setColour (TextEditor::backgroundColourId, th.screen);
    applyBtn.setColour (TextButton::buttonColourId, th.accent.withAlpha (0.55f));
    list.th = th;
    list.repaint();
}

void DnaPage::resized()
{
    auto r = getLocalBounds().reduced (14, 8);
    auto left = r.removeFromLeft (430);
    r.removeFromLeft (14);
    // genes 3 x 2
    auto gArea = left.removeFromTop (300);
    const int gw = gArea.getWidth() / 3, gh = gArea.getHeight() / 2;
    for (int k = 0; k < dna::kGenes; ++k)
    {
        auto cell = Rectangle<int> (gArea.getX() + (k % 3) * gw, gArea.getY() + (k / 3) * gh, gw, gh).reduced (6, 2);
        geneLabels[k].setBounds (cell.removeFromTop (18));
        genes[k].setBounds (cell);
    }
    left.removeFromTop (6);
    family.setBounds (left.removeFromTop (28).reduced (2, 0));
    left.removeFromTop (6);
    auto mrow = left.removeFromTop (28);
    mutationLabel.setBounds (mrow.removeFromLeft (80));
    mutation.setBounds (mrow);
    left.removeFromTop (6);
    auto srow = left.removeFromTop (30);
    seedLabel.setBounds (srow.removeFromLeft (130));
    newSeed.setBounds (srow.reduced (2, 0));
    left.removeFromTop (8);
    auto b1 = left.removeFromTop (34);
    generateBtn.setBounds (b1.removeFromLeft (b1.getWidth() / 2).reduced (2, 0));
    applyBtn.setBounds (b1.reduced (2, 0));
    left.removeFromTop (6);
    auto b2 = left.removeFromTop (34);
    crossBtn.setBounds (b2.removeFromLeft (b2.getWidth() / 2).reduced (2, 0));
    measureBtn.setBounds (b2.reduced (2, 0));
    left.removeFromTop (10);
    code.setBounds (left.removeFromTop (34).reduced (2, 0));
    left.removeFromTop (6);
    auto b3 = left.removeFromTop (30);
    copyBtn.setBounds (b3.removeFromLeft (b3.getWidth() / 3).reduced (2, 0));
    loadBtn.setBounds (b3.removeFromLeft (b3.getWidth() / 2).reduced (2, 0));
    unlockBtn.setBounds (b3.reduced (2, 0));

    list.setBounds (r.removeFromTop (r.getHeight() - 300));
    r.removeFromTop (8);
    radarArea = r;
}

void DnaPage::paint (Graphics& g)
{
    // ---- fingerprint radar: target genes vs genes measured on the circuit
    auto a = radarArea.toFloat();
    render::drawDisplayWindow (g, a, th, th.accent);
    g.setColour (th.accent);
    g.setFont (mfont (11.5f, true));
    g.drawText (pl ("ODCISK DNA: CEL (geny) I POMIAR NA OBWODZIE"), a.reduced (12.0f, 6.0f), Justification::topLeft);
    auto plot = a.reduced (14.0f).withTrimmedTop (16.0f);
    auto radar = plot.removeFromLeft (plot.getHeight()).reduced (14.0f);
    const auto c = radar.getCentre();
    const float R = radar.getWidth() * 0.5f;
    auto pt = [&] (int k, double v) { const float ang = MathConstants<float>::twoPi * k / dna::kGenes - MathConstants<float>::halfPi;
                                      const float rr = R * static_cast<float> (jlimit (0.0, 100.0, v) / 100.0);
                                      return Point<float> (c.x + rr * std::cos (ang), c.y + rr * std::sin (ang)); };
    g.setColour (th.screenGrid);
    for (int ring = 1; ring <= 4; ++ring)
    {
        Path p;
        for (int k = 0; k < dna::kGenes; ++k) { const auto q = pt (k, 25.0 * ring); if (k == 0) p.startNewSubPath (q); else p.lineTo (q); }
        p.closeSubPath();
        g.strokePath (p, PathStrokeType (1.0f));
    }
    g.setFont (mfont (10.0f, true));
    for (int k = 0; k < dna::kGenes; ++k)
    {
        g.setColour (th.screenGrid);
        g.drawLine (Line<float> (c, pt (k, 100.0)));
        const auto q = pt (k, 118.0);
        g.setColour (knobRingColour (k * 2, th));
        g.drawText (pl (dna::geneName (k)), Rectangle<float> (90.0f, 14.0f).withCentre (q), Justification::centred);
    }
    auto poly = [&] (const double* v, Colour col, bool fill)
    {
        Path p;
        for (int k = 0; k < dna::kGenes; ++k) { const auto q = pt (k, v[k]); if (k == 0) p.startNewSubPath (q); else p.lineTo (q); }
        p.closeSubPath();
        if (fill) { g.setColour (col.withAlpha (0.18f)); g.fillPath (p); }
        g.setColour (col);
        g.strokePath (p, PathStrokeType (2.0f));
    };
    double target[dna::kGenes];
    for (int k = 0; k < dna::kGenes; ++k) target[k] = genes[k].getValue();
    poly (target, th.accent, true);
    if (hasMeasured) poly (measured.genes, Colour (0xff3ddc6a), false);

    // legend and raw numbers
    auto t = plot.reduced (10.0f, 0.0f);
    g.setFont (mfont (11.0f, true));
    g.setColour (th.accent);
    g.drawText (pl ("— cel (geny po lewej)"), t.removeFromTop (16.0f), Justification::centredLeft);
    g.setColour (Colour (0xff3ddc6a));
    g.drawText (hasMeasured ? pl ("— zmierzone na obwodzie") : pl ("— brak pomiaru: ZMIERZ DNA BRZMIENIA"), t.removeFromTop (16.0f), Justification::centredLeft);
    t.removeFromTop (6.0f);
    g.setColour (Colours::white.withAlpha (0.8f));
    g.setFont (mfont (11.0f));
    if (proc.dnaMeasuring())
    {
        g.drawText (pl ("pomiar w toku: ") + String (roundToInt (progress * 100.0f)) + " %", t.removeFromTop (16.0f), Justification::centredLeft);
    }
    else if (hasMeasured)
    {
        const auto& m = measured;
        const String lines[] = {
            pl ("CIEPŁO ") + String (roundToInt (m.genes[0])) + pl (":  parzyste/nieparzyste ") + String (m.evenOddDb, 1) + " dB, nachylenie " + String (m.tiltDb, 2) + " dB",
            pl ("NASYCENIE ") + String (roundToInt (m.genes[1])) + ":  THD przy -6 dBFS " + String (m.thdHotPercent, 3) + " %",
            pl ("PRZESTRZEŃ ") + String (roundToInt (m.genes[2])) + pl (":  sygnał różnicowy dla mono ") + String (m.sideDb, 1) + " dB",
            pl ("WIEK ") + String (roundToInt (m.genes[3])) + pl (":  szum ") + String (m.noiseDbfs, 1) + " dBFS",
            pl ("STABILNOŚĆ ") + String (roundToInt (m.genes[4])) + pl (":  różnica dwóch odtworzeń ") + String (m.residualDb, 1) + " dB",
            pl ("TRANSJENTY ") + String (roundToInt (m.genes[5])) + pl (":  zmiana współczynnika szczytu ") + String (m.crestChangeDb, 2) + " dB" };
        for (const auto& l : lines) g.drawFittedText (l, t.removeFromTop (17.0f).toNearestInt(), Justification::centredLeft, 1, 0.75f);
    }
    else
    {
        g.drawFittedText (pl ("Odcisk mierzy brzmienie, nie ustawienia: te same geny na różnych układach dają różne odciski. "
                              "Pomiar trwa kilka sekund i nie przerywa odtwarzania."), t.removeFromTop (60.0f).toNearestInt(), Justification::topLeft, 4);
    }
}

//==============================================================================
SpacePage::SpacePage (MateoProcessor& p) : proc (p)
{
    struct K { const char* id; const char* label; const char* tip; };
    const K defs[] = {
        { params::kStereoReal, "REALIZM STEREO", "Różnice prawdziwej pary kanałów: biegun HF (faza), wysterowanie (który kanał wcześniej się nasyca), sprzężenie cieplne kanałów. 0 % = idealne bliźniaki" },
        { params::kDepth, "GŁĘBIA", "Analog Depth Engine: węzeł waraktorowy, różnice elementów L/P" },
        { params::kCrosstalk, "PRZESŁUCH", "Pojemnościowy i masowy przesłuch kanałów" },
        { params::kMismatch, "RÓŻNICE L/P", "Rozrzut elementów między kanałami" } };
    for (const auto& d : defs)
    {
        knobs.push_back (std::make_unique<MacroKnob> (proc.apvts, d.id, pl (d.label), pl (d.tip)));
        addAndMakeVisible (*knobs.back());
    }
    addAndMakeVisible (monoSafe);
    monoAttach = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, params::kMonoSafe, monoSafe);
    addAndMakeVisible (vector);
    themeChanged();
}

void SpacePage::themeChanged()
{
    for (size_t i = 0; i < knobs.size(); ++i) { knobs[i]->setRingColour (knobRingColour (static_cast<int> (i) * 3 + 1, th)); knobs[i]->setTheme (th); }
    monoSafe.setColour (ToggleButton::textColourId, (th.neon || ! th.woodCase) ? th.text : Colours::white.withAlpha (0.9f));
    monoSafe.setColour (ToggleButton::tickColourId, th.accent2);
    vector.setTheme (th);
    vector.setLed (th.accent);
}

void SpacePage::refresh (engine::AnalogEngine& e)
{
    fs = proc.currentSampleRate();
    vector.tick (e);
    // ---- stereo image per band, input (dry) vs output
    e.scopeLeft().readLatest (bufL.data(), 4096);
    e.scopeRight().readLatest (bufR.data(), 4096);
    e.scopeInLeft().readLatest (inL.data(), 4096);
    e.scopeInRight().readLatest (inR.data(), 4096);
    const double edges[3][2] = { { 0.0, 250.0 }, { 250.0, 4000.0 }, { 4000.0, 0.0 } };
    for (int b = 0; b < 3; ++b)
    {
        auto analyse = [&] (const std::vector<float>& l, const std::vector<float>& r, float& corr, float& side, float& mono)
        {
            Bq hl, hr, ll, lr;
            const bool useHp = edges[b][0] > 0.0, useLp = edges[b][1] > 0.0;
            if (useHp) { hl.set (true, edges[b][0], fs); hr.set (true, edges[b][0], fs); }
            if (useLp) { ll.set (false, edges[b][1], fs); lr.set (false, edges[b][1], fs); }
            double sll = 0, srr = 0, slr = 0, sm = 0, ss = 0;
            for (size_t i = 0; i < l.size(); ++i)
            {
                double x = l[i], y = r[i];
                if (useHp) { x = hl.run (x); y = hr.run (y); }
                if (useLp) { x = ll.run (x); y = lr.run (y); }
                if (i < 512) continue;
                sll += x * x; srr += y * y; slr += x * y;
                sm += 0.25 * (x + y) * (x + y); ss += 0.25 * (x - y) * (x - y);
            }
            if (sll + srr < 1e-14) return;
            const float c = static_cast<float> (slr / std::sqrt (sll * srr + 1e-30));
            const float s = static_cast<float> (10.0 * std::log10 ((ss + 1e-30) / (sm + 1e-30)));
            const float m = static_cast<float> (10.0 * std::log10 ((4.0 * sm + 1e-30) / (2.0 * (sll + srr) + 1e-30)));
            corr += 0.25f * (c - corr); side += 0.25f * (jmax (-100.0f, s) - side); mono += 0.25f * (m - mono);
        };
        analyse (inL, inR, bands[b].corrIn, bands[b].sideIn, bands[b].monoIn);
        analyse (bufL, bufR, bands[b].corrOut, bands[b].sideOut, bands[b].monoOut);
    }
    // ---- transient panel (seqlock read)
    auto& d = e.diagnostics();
    const int s1 = d.transSeq.load (std::memory_order_acquire);
    if (s1 != lastSeq && (s1 & 1) == 0)
    {
        decltype (tIn) a {}, b {};
        for (int i = 0; i < engine::Diagnostics::kTransPoints; ++i) { a[static_cast<size_t> (i)] = d.transIn[i].load(); b[static_cast<size_t> (i)] = d.transOut[i].load(); }
        const float pi = d.transPeakInDb.load(), po = d.transPeakOutDb.load(), ci = d.transCrestInDb.load(), co = d.transCrestOutDb.load();
        const float ai = d.transAttackInMs.load(), ao = d.transAttackOutMs.load(), av = d.transAvgCrestChangeDb.load();
        const int cnt = d.transCount.load();
        if (d.transSeq.load (std::memory_order_acquire) == s1)
        {
            tIn = a; tOut = b; tPkIn = pi; tPkOut = po; tCrIn = ci; tCrOut = co; tAtkIn = ai; tAtkOut = ao; tAvg = av; tCount = cnt;
            lastSeq = s1;
        }
    }
    repaint (bandArea);
    repaint (transArea);
}

void SpacePage::resized()
{
    auto r = getLocalBounds().reduced (14, 8);
    auto left = r.removeFromLeft (r.getWidth() / 2 - 7);
    r.removeFromLeft (14);
    auto kRow = left.removeFromTop (118);
    const int kw = kRow.getWidth() / 4;
    for (auto& k : knobs) k->setBounds (kRow.removeFromLeft (kw));
    monoSafe.setBounds (left.removeFromTop (26));
    left.removeFromTop (6);
    bandArea = left.removeFromTop (300);
    left.removeFromTop (8);
    vector.setBounds (left.withSizeKeepingCentre (jmin (left.getWidth(), left.getHeight() + 80), left.getHeight()));
    transArea = r;
}

void SpacePage::paint (Graphics& g)
{
    // ---- stereo image per band
    auto a = bandArea.toFloat();
    render::drawDisplayWindow (g, a, th, th.accent);
    auto t = a.reduced (12.0f, 8.0f);
    g.setColour (th.accent);
    g.setFont (mfont (11.5f, true));
    g.drawText (pl ("OBRAZ STEREO W PASMACH: WEJŚCIE (cienko) / WYJŚCIE (grubo)"), t.removeFromTop (16.0f), Justification::centredLeft);
    static const char* names[3] = { "BAS < 250 Hz", "ŚRODEK 250 Hz - 4 kHz", "GÓRA > 4 kHz" };
    for (int b = 0; b < 3; ++b)
    {
        auto row = t.removeFromTop (t.getHeight() / static_cast<float> (3 - b)).reduced (0.0f, 4.0f);
        const auto& bd = bands[b];
        g.setColour (Colours::white.withAlpha (0.85f));
        g.setFont (mfont (11.0f, true));
        g.drawText (pl (names[b]), row.removeFromTop (15.0f), Justification::centredLeft);
        auto bar = [&] (Rectangle<float> r, const String& label, float valueIn, float valueOut, float lo, float hi, const String& unit)
        {
            g.setColour (Colours::white.withAlpha (0.6f));
            g.setFont (mfont (10.0f, true));
            g.drawText (label, r.removeFromLeft (110.0f), Justification::centredLeft);
            auto txt = r.removeFromRight (150.0f);
            auto track = r.reduced (4.0f, 5.0f);
            g.setColour (Colours::black.withAlpha (0.45f));
            g.fillRoundedRectangle (track, 3.0f);
            auto fx = [&] (float v) { return track.getX() + track.getWidth() * jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); };
            g.setColour (th.accent2.withAlpha (0.55f));
            g.fillRect (Rectangle<float> (track.getX(), track.getCentreY() - 1.0f, fx (valueIn) - track.getX(), 2.0f));
            g.setColour (th.accent);
            g.fillRoundedRectangle (Rectangle<float> (track.getX(), track.getY() + 2.0f, fx (valueOut) - track.getX(), track.getHeight() - 4.0f).withTrimmedTop (3.0f), 2.0f);
            g.setColour (Colours::white.withAlpha (0.85f));
            g.drawText (String (valueIn, unit.isEmpty() ? 3 : 1) + unit + "  ->  " + String (valueOut, unit.isEmpty() ? 3 : 1) + unit, txt, Justification::centredRight);
        };
        const float h = row.getHeight() / 3.0f;
        bar (row.removeFromTop (h), pl ("korelacja"), bd.corrIn, bd.corrOut, -1.0f, 1.0f, {});
        bar (row.removeFromTop (h), pl ("różnicowy S/M"), bd.sideIn, bd.sideOut, -100.0f, 0.0f, " dB");
        bar (row.removeFromTop (h), pl ("suma mono"), bd.monoIn, bd.monoOut, -12.0f, 0.0f, " dB");
    }

    // ---- transient panel
    auto ta = transArea.toFloat();
    render::drawDisplayWindow (g, ta, th, th.accent);
    auto tt = ta.reduced (12.0f, 8.0f);
    g.setColour (th.accent);
    g.setFont (mfont (11.5f, true));
    g.drawText (pl ("PANEL TRANSJENTÓW: OSTATNIE UDERZENIE (43 ms), WEJŚCIE vs WYJŚCIE"), tt.removeFromTop (16.0f), Justification::centredLeft);
    auto plot = tt.removeFromTop (tt.getHeight() * 0.58f).reduced (30.0f, 8.0f);
    g.setColour (th.screenGrid);
    for (int db = 0; db >= -48; db -= 12)
    {
        const float y = plot.getY() + plot.getHeight() * (-db / 48.0f);
        g.drawHorizontalLine (static_cast<int> (y), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.4f));
        g.setFont (mfont (9.5f));
        g.drawText (String (db), Rectangle<float> (plot.getX() - 28.0f, y - 6.0f, 24.0f, 12.0f), Justification::centredRight);
        g.setColour (th.screenGrid);
    }
    for (int ms = 0; ms <= 40; ms += 10)
    {
        const float x = plot.getX() + plot.getWidth() * ms / 42.7f;
        g.drawVerticalLine (static_cast<int> (x), plot.getY(), plot.getBottom());
    }
    auto envPath = [&] (const std::array<float, engine::Diagnostics::kTransPoints>& v, float pkDb)
    {
        Path p;
        const float ref = std::pow (10.0f, pkDb / 20.0f) + 1e-9f;
        for (int i = 0; i < engine::Diagnostics::kTransPoints; ++i)
        {
            const float db = jlimit (-48.0f, 0.0f, 20.0f * std::log10 (v[static_cast<size_t> (i)] / ref + 1e-9f));
            const float x = plot.getX() + plot.getWidth() * i / (engine::Diagnostics::kTransPoints - 1.0f);
            const float y = plot.getY() + plot.getHeight() * (-db / 48.0f);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };
    if (tCount > 0)
    {
        g.setColour (Colours::white.withAlpha (0.55f));
        g.strokePath (envPath (tIn, tPkIn), PathStrokeType (1.4f));
        g.setColour (th.accent.withAlpha (0.3f));
        g.strokePath (envPath (tOut, tPkOut), PathStrokeType (5.0f));
        g.setColour (th.accent);
        g.strokePath (envPath (tOut, tPkOut), PathStrokeType (1.8f));
    }
    else
    {
        g.setColour (Colours::white.withAlpha (0.45f));
        g.setFont (mfont (12.0f));
        g.drawText (pl ("czekam na uderzenie (narastanie o 6 dB w kilka ms)..."), plot, Justification::centred);
    }
    g.setFont (mfont (9.5f, true));
    g.setColour (Colours::white.withAlpha (0.6f));
    g.drawText (pl ("obwiednie znormalizowane do własnego szczytu  |  biała: wejście, kolorowa: wyjście"), plot.withTrimmedTop (plot.getHeight() + 2.0f).withHeight (12.0f), Justification::centredLeft);
    tt.removeFromTop (20.0f);
    g.setFont (mfont (12.0f, true));
    auto line = [&] (const String& l, const String& v, Colour c)
    {
        auto row = tt.removeFromTop (20.0f);
        g.setColour (Colours::white.withAlpha (0.75f));
        g.drawText (l, row.removeFromLeft (row.getWidth() * 0.55f), Justification::centredLeft);
        g.setColour (c);
        g.drawText (v, row, Justification::centredLeft);
    };
    const float dCrest = tCrOut - tCrIn;
    line (pl ("wykryte uderzenia"), String (tCount), th.accent);
    line (pl ("współczynnik szczytu we → wy"), String (tCrIn, 1) + " dB  →  " + String (tCrOut, 1) + " dB", th.accent);
    line (pl ("zmiana (ostatnie / średnio)"), String (dCrest, 1) + " dB  /  " + String (tAvg, 1) + " dB",
          dCrest < -0.5f ? Colour (0xffff7a4a) : (dCrest > 0.5f ? Colour (0xff3ddc6a) : th.accent));
    line (pl ("czas narastania 10-90 % we → wy"), String (tAtkIn, 2) + " ms  →  " + String (tAtkOut, 2) + " ms", th.accent);
    tt.removeFromTop (6.0f);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.setFont (mfont (10.5f));
    g.drawFittedText (pl ("Ujemna zmiana = transjent zaokrąglony (nasycenie, miękki zasilacz, szybki kompresor); dodatnia = uderzenie "
                          "podkreślone (kompresor z wolniejszym atakiem). Na transjenty wpływają: DYNAMIKA, SPADEK ZASIL., WYSTEROWANIE, atak kompresora."),
                      tt.toNearestInt(), Justification::topLeft, 4);
}

} // namespace mateo::gui
