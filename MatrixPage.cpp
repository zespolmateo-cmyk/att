// Mateo Engineering Studio Pro - MATRYCA page: the Analog Matrix editor (Etap 3)
#include "Pages.h"
#include "../PluginProcessor.h"

namespace mateo::gui
{

using namespace juce;

namespace
{
    File userChainFolder()
    {
        auto f = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Mateo Engineering Studio Pro").getChildFile ("Tory");
        f.createDirectory();
        return f;
    }

    String ohms (float z)
    {
        if (z >= 1e6f) return String (z / 1e6f, 2) + String::fromUTF8 (" MΩ");
        if (z >= 1e4f) return String (roundToInt (z / 1e3f)) + String::fromUTF8 (" kΩ");
        if (z >= 1e3f) return String (z / 1e3f, 1) + String::fromUTF8 (" kΩ");
        return String (roundToInt (z)) + String::fromUTF8 (" Ω");
    }

    // bridging ratio of an interface: load / source impedance
    Colour interfaceColour (float ratio)
    {
        if (ratio >= 10.0f) return Colour (0xff3ddc6a);
        if (ratio >= 3.0f) return Colour (0xffffc23a);
        return Colour (0xffff4a3a);
    }

    void drawWire (Graphics& g, const Path& p, Colour c)
    {
        g.setColour (c.withAlpha (0.25f));
        g.strokePath (p, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (c);
        g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    void drawJack (Graphics& g, Point<float> c, const String& label)
    {
        auto r = Rectangle<float> (26.0f, 26.0f).withCentre (c);
        ColourGradient ring (Colour (0xffe8e8e8), r.getX(), r.getY(), Colour (0xff55585c), r.getRight(), r.getBottom(), false);
        g.setGradientFill (ring);
        g.fillEllipse (r);
        g.setColour (Colour (0xff111111));
        g.fillEllipse (r.reduced (7.0f));
        g.setColour (Colours::white.withAlpha (0.75f));
        g.setFont (mfont (9.5f, true));
        g.drawText (label, Rectangle<float> (c.x - 40.0f, r.getBottom() + 3.0f, 80.0f, 12.0f), Justification::centred);
    }
}

//==============================================================================
MatrixPage::MatrixPage (MateoProcessor& p) : proc (p)
{
    for (int k = 0; k < engine::kMatrixSlots; ++k)
    {
        auto& s = slots[k];
        s.type.addItemList (params::namesOf (params::matrixSlotTypes()), 1);
        s.type.setTooltip (pl ("Urządzenie w tym miejscu matrycy. „Układ z Circuit Lab” = netlista przetłumaczona przyciskiem TŁUMACZ NA AUDIO."));
        s.on.setButtonText (pl ("PRZEKAŹNIK"));
        s.on.setTooltip (pl ("Wyłączony przekaźnik wyjmuje urządzenie z obwodu (sąsiednie urządzenia łączą się bezpośrednio)"));
        s.trim = std::make_unique<MacroKnob> (proc.apvts, params::mxTrimId (k), pl ("WYSTEROWANIE"),
                                              pl ("Poziom podawany na to urządzenie (dB); za urządzeniem poziom wraca, zmienia się charakter"));
        addAndMakeVisible (s.type);
        addAndMakeVisible (s.on);
        addAndMakeVisible (*s.trim);
        s.typeAttach = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, params::mxTypeId (k), s.type);
        s.onAttach = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, params::mxOnId (k), s.on);
    }
    topology.addItemList ({ pl ("SZEREGOWO: 1 → 8"), pl ("RÓWNOLEGLE: TOR A ‖ TOR B") }, 1);
    topologyAttach = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, params::kMxParallel, topology);
    blend.setTextBoxStyle (Slider::TextBoxRight, false, 62, 20);
    blendAttach = std::make_unique<APVTS::SliderAttachment> (proc.apvts, params::kMxBlend, blend);
    blendLabel.setText (pl ("UDZIAŁ TORU B"), dontSendNotification);
    blendLabel.setFont (mfont (10.5f, true));
    blend.setTooltip (pl ("Równolegle: 0 % = tylko tor A (miejsca 1-4), 100 % = tylko tor B (miejsca 5-8). Pusty tor B = czysty sygnał (kompresja / saturacja równoległa)."));

    refreshLibrary();
    library.onChange = [this]
    {
        const int idx = library.getSelectedItemIndex();
        const int nf = static_cast<int> (presets::matrixChains().size());
        if (idx < 0) return;
        if (idx < nf) proc.applyMatrixChain (presets::matrixChains()[static_cast<size_t> (idx)]);
        else if (idx - nf < userChains.size()) proc.loadMatrixChain (userChains[idx - nf]);
        library.setSelectedItemIndex (-1, dontSendNotification);
    };
    enableBtn.onClick = [this] { proc.setParam (params::kMode, 2.0f); };
    copyBtn.onClick = [this] { proc.copyCurrentChainToMatrix(); };
    copyBtn.setTooltip (pl ("Przenosi urządzenia z obecnego trybu (pojedyncze urządzenie / pełny tor) do matrycy i włącza matrycę"));
    saveBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Zapisz tor", userChainFolder().getChildFile (pl ("Mój tor.mtor")), "*.mtor");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                              [this] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == File()) return;
            proc.saveMatrixChain (f.withFileExtension ("mtor"));
            refreshLibrary();
        });
    };
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Wczytaj tor", userChainFolder(), "*.mtor");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile()) proc.loadMatrixChain (f);
        });
    };
    for (auto* c : std::initializer_list<Component*> { &topology, &library, &blend, &blendLabel, &enableBtn, &saveBtn, &loadBtn, &copyBtn })
        addAndMakeVisible (c);
    startTimerHz (4);
    themeChanged();
}

MatrixPage::~MatrixPage() { stopTimer(); }

void MatrixPage::refreshLibrary()
{
    library.clear (dontSendNotification);
    int id = 1;
    for (const auto& c : presets::matrixChains()) library.addItem (pl ("Fabryczne  |  ") + pl (c.name), id++);
    userChains = userChainFolder().findChildFiles (File::findFiles, false, "*.mtor");
    if (! userChains.isEmpty()) library.addSeparator();
    for (const auto& f : userChains) library.addItem (pl ("Moje  |  ") + f.getFileNameWithoutExtension(), id++);
    library.setTextWhenNothingSelected (pl ("BIBLIOTEKA TORÓW..."));
}

void MatrixPage::timerCallback()
{
    netStatus = proc.netlistStatus();
}

void MatrixPage::themeChanged()
{
    for (int k = 0; k < engine::kMatrixSlots; ++k)
    {
        auto& s = slots[k];
        s.trim->setOnFaceplate (true);
        s.trim->setRingColour (ledColour (proc.uiState, k + 1, th));
        s.trim->setTheme (th);
        s.on.setColour (ToggleButton::textColourId, th.text.withAlpha (0.85f));
        s.on.setColour (ToggleButton::tickColourId, ledColour (proc.uiState, k + 1, th));
    }
    const auto caseText = (th.neon || ! th.woodCase) ? th.text.withAlpha (0.85f) : Colours::white.withAlpha (0.9f);
    blendLabel.setColour (Label::textColourId, caseText);
    blend.setColour (Slider::textBoxTextColourId, caseText);
    blend.setColour (Slider::trackColourId, th.accent);
    library.setColour (ComboBox::textColourId, th.accent);
    repaint();
}

Rectangle<int> MatrixPage::cardBounds (int k) const
{
    auto r = getLocalBounds().reduced (12, 8);
    r.removeFromTop (48);
    const int x0 = r.getX() + 86, x1 = r.getRight() - 118;
    const int gap = 40;
    const int w = (x1 - x0 - 3 * gap) / 4;
    const int h = 236;
    const int row = k / 4, col = k % 4;
    return { x0 + col * (w + gap), r.getY() + 8 + row * (h + 44), w, h };
}

void MatrixPage::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    auto top = r.removeFromTop (40).reduced (0, 4);
    enableBtn.setBounds (top.removeFromLeft (170).reduced (2, 0));
    topology.setBounds (top.removeFromLeft (250).reduced (4, 0));
    blendLabel.setBounds (top.removeFromLeft (104));
    blend.setBounds (top.removeFromLeft (220).reduced (2, 2));
    top.removeFromLeft (8);
    copyBtn.setBounds (top.removeFromRight (170).reduced (2, 0));
    loadBtn.setBounds (top.removeFromRight (110).reduced (2, 0));
    saveBtn.setBounds (top.removeFromRight (110).reduced (2, 0));
    library.setBounds (top.reduced (4, 0));

    for (int k = 0; k < engine::kMatrixSlots; ++k)
    {
        auto c = cardBounds (k).reduced (8, 6);
        auto head = c.removeFromTop (26);
        head.removeFromLeft (30);
        slots[k].type.setBounds (head);
        c.removeFromTop (4);
        slots[k].on.setBounds (c.removeFromTop (22).removeFromLeft (120));
        slots[k].trim->setBounds (c.getX() - 4, c.getY() + 2, 96, 112);
    }
}

void MatrixPage::refresh (engine::AnalogEngine& e)
{
    auto& d = e.diagnostics();
    const auto prm = proc.currentEngineParams();
    matrixMode = prm.mode == engine::EngineMode::Matrix;
    parallel = prm.matrixParallel;
    for (int i = 0; i < engine::kChainPositions; ++i)
    {
        stageTypes[i] = d.stageType[i].load();
        activity[i] = d.stageActivity[i].load();
        zOut[i] = d.zOutOhms[i].load();
        zLoad[i] = d.zLoadOhms[i].load();
        cpuUs[i] = 0.8f * cpuUs[i] + 0.2f * d.stageCpuUs[i].load();
    }
    for (int k = 0; k < 3; ++k) railV[k] = d.railV[k].load();
    grDb = d.compGainReductionDb.load();
    netFailures = d.netlistFailures.load();
    enableBtn.setVisible (! matrixMode);
    blend.setEnabled (parallel);
    blend.setAlpha (parallel ? 1.0f : 0.4f);
    for (auto& s : slots)
    {
        s.type.setAlpha (matrixMode ? 1.0f : 0.55f);
        s.trim->setAlpha (matrixMode ? 1.0f : 0.55f);
    }
    repaint();
}

void MatrixPage::paint (Graphics& g)
{
    const bool lightFace = th.faceplate.getPerceivedBrightness() > 0.55f;
    auto area = getLocalBounds().reduced (12, 8);
    area.removeFromTop (48);
    const auto wireCol = th.accent;

    // ---- wiring
    const auto cA0 = cardBounds (0).toFloat(), cA3 = cardBounds (3).toFloat(), cB0 = cardBounds (4).toFloat(), cB3 = cardBounds (7).toFloat();
    const float midY = 0.5f * (cA0.getBottom() + cB0.getY());
    const Point<float> inJack (static_cast<float> (area.getX()) + 26.0f, parallel ? midY : cA0.getCentreY());
    const Point<float> outJack (static_cast<float> (area.getRight()) - 26.0f, parallel ? midY : cB3.getCentreY());
    auto between = [&] (int k)   // wire from card k to card k+1 in the same row
    {
        const auto a = cardBounds (k).toFloat(), b = cardBounds (k + 1).toFloat();
        Path p;
        p.startNewSubPath (a.getRight(), a.getCentreY());
        p.lineTo (b.getX(), b.getCentreY());
        drawWire (g, p, wireCol);
        Path arrow;
        arrow.addTriangle (b.getX(), b.getCentreY(), b.getX() - 9.0f, b.getCentreY() - 5.0f, b.getX() - 9.0f, b.getCentreY() + 5.0f);
        g.setColour (wireCol);
        g.fillPath (arrow);
    };
    for (int k : { 0, 1, 2, 4, 5, 6 }) between (k);
    if (! parallel)
    {
        Path p;
        p.startNewSubPath (inJack.x + 13.0f, inJack.y);
        p.lineTo (cA0.getX(), cA0.getCentreY());
        p.startNewSubPath (cA3.getRight(), cA3.getCentreY());
        p.lineTo (cA3.getRight() + 30.0f, cA3.getCentreY());
        p.lineTo (cA3.getRight() + 30.0f, midY);
        p.lineTo (cB0.getX() - 30.0f, midY);
        p.lineTo (cB0.getX() - 30.0f, cB0.getCentreY());
        p.lineTo (cB0.getX(), cB0.getCentreY());
        p.startNewSubPath (cB3.getRight(), cB3.getCentreY());
        p.lineTo (outJack.x - 13.0f, outJack.y);
        drawWire (g, p, wireCol);
    }
    else
    {
        const Point<float> split (inJack.x + 40.0f, midY), sum (outJack.x - 58.0f, midY);
        Path p;
        p.startNewSubPath (inJack.x + 13.0f, inJack.y); p.lineTo (split);
        p.startNewSubPath (split); p.lineTo (split.x, cA0.getCentreY()); p.lineTo (cA0.getX(), cA0.getCentreY());
        p.startNewSubPath (split); p.lineTo (split.x, cB0.getCentreY()); p.lineTo (cB0.getX(), cB0.getCentreY());
        p.startNewSubPath (cA3.getRight(), cA3.getCentreY()); p.lineTo (sum.x, cA3.getCentreY()); p.lineTo (sum);
        p.startNewSubPath (cB3.getRight(), cB3.getCentreY()); p.lineTo (sum.x, cB3.getCentreY()); p.lineTo (sum);
        p.startNewSubPath (sum); p.lineTo (outJack.x - 13.0f, outJack.y);
        drawWire (g, p, wireCol);
        g.setColour (wireCol);
        g.fillEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (split));
        auto sumBox = Rectangle<float> (40.0f, 40.0f).withCentre (sum);
        g.setColour (th.faceplate);
        g.fillEllipse (sumBox);
        g.setColour (wireCol);
        g.drawEllipse (sumBox, 2.0f);
        g.setFont (mfont (18.0f, true));
        g.drawText (String::fromUTF8 ("Σ"), sumBox, Justification::centred);
        g.setFont (mfont (9.5f, true));
        g.setColour (Colours::white.withAlpha (0.75f));
        g.drawText (pl ("SUMA (op-amp)"), Rectangle<float> (sum.x - 50.0f, sumBox.getY() - 15.0f, 100.0f, 12.0f), Justification::centred);
        g.setFont (mfont (11.0f, true));
        g.setColour (th.accent2);
        g.drawText ("TOR A", Rectangle<float> (cA0.getX(), cA0.getY() - 18.0f, 120.0f, 14.0f), Justification::centredLeft);
        g.drawText ("TOR B", Rectangle<float> (cB0.getX(), cB0.getY() - 18.0f, 120.0f, 14.0f), Justification::centredLeft);
    }
    drawJack (g, inJack, pl ("WEJŚCIE"));
    drawJack (g, outJack, pl ("WYJŚCIE"));

    // ---- slot cards
    for (int k = 0; k < engine::kMatrixSlots; ++k)
    {
        const int pos = k + 1;
        const auto r = cardBounds (k).toFloat();
        const auto led = ledColour (proc.uiState, pos, th);
        const auto type = static_cast<engine::StageType> (stageTypes[pos]);
        const bool active = matrixMode && type != engine::StageType::None;
        render::drawFaceplate (g, r, th, 31 + k * 5, false, 6.0f);
        if (active)
        {
            g.setColour (led.withAlpha (0.25f));
            g.drawRoundedRectangle (r.expanded (1.5f), 7.5f, 3.0f);
            g.setColour (led.withAlpha (0.9f));
            g.drawRoundedRectangle (r, 6.0f, 1.2f);
        }
        // slot number badge
        auto badge = Rectangle<float> (22.0f, 22.0f).withPosition (r.getX() + 8.0f, r.getY() + 8.0f);
        render::drawLed (g, badge.getCentre(), 10.0f, active ? led : th.text, active ? 0.9f : 0.0f);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.setFont (mfont (12.0f, true));
        g.drawText (String (pos), badge, Justification::centred);

        auto info = r.reduced (8.0f, 6.0f).withTrimmedTop (56.0f).withTrimmedLeft (98.0f);
        const auto ink = th.text;
        if (! active)
        {
            g.setColour (ink.withAlpha (0.45f));
            g.setFont (mfont (11.0f, true));
            g.drawFittedText (matrixMode ? pl ("puste miejsce:\nsygnał przechodzi\nbez zmian") : pl ("matryca nieaktywna"),
                              info.toNearestInt(), Justification::topLeft, 3, 0.8f);
            continue;
        }
        // activity ladder
        auto ladder = info.removeFromTop (12.0f);
        const float act = engine::isCompressorType (type) ? jlimit (0.0f, 1.0f, grDb / 15.0f) : jlimit (0.0f, 1.0f, activity[pos]);
        for (int i = 0; i < 10; ++i)
        {
            auto cell = Rectangle<float> (ladder.getX() + i * ladder.getWidth() / 10.0f + 1.0f, ladder.getY(), ladder.getWidth() / 10.0f - 2.0f, ladder.getHeight());
            const bool on = act * 10.0f > i + 0.15f;
            const Colour c = i < 7 ? led : (i < 9 ? Colour (0xffffd23a) : Colour (0xffff3a2a));
            g.setColour (on ? c : c.withAlpha (0.15f));
            g.fillRoundedRectangle (cell, 1.5f);
        }
        info.removeFromTop (6.0f);
        g.setFont (mfont (10.5f, true));
        g.setColour (ink.withAlpha (0.9f));
        g.drawFittedText (stageSubtitlePl (type), info.removeFromTop (14.0f).toNearestInt(), Justification::centredLeft, 1, 0.6f);
        g.setColour (ink.withAlpha (0.8f));
        g.drawText ("Zwy  " + ohms (zOut[pos]), info.removeFromTop (15.0f), Justification::centredLeft);
        g.drawText (pl ("obciąża go  ") + ohms (zLoad[pos]), info.removeFromTop (15.0f), Justification::centredLeft);
        if (engine::isCompressorType (type))
            g.drawText ("redukcja  " + String (grDb, 1) + " dB", info.removeFromTop (15.0f), Justification::centredLeft);
        g.drawText ("DSP  " + String (roundToInt (cpuUs[pos])) + String::fromUTF8 (" µs"), info.removeFromTop (15.0f), Justification::centredLeft);
        if (type == engine::StageType::CustomNetlist)
        {
            g.setColour (proc.netlistReady() ? Colour (lightFace ? 0xff1f8a3a : 0xff3ddc6a) : Colour (0xffff4a3a));
            g.drawFittedText (proc.netlistReady() ? pl ("netlista aktywna") + (netFailures > 0 ? pl (", błędy Newtona ") + String (netFailures) : String())
                                                  : pl ("brak netlisty: CIRCUIT LAB → TŁUMACZ NA AUDIO"),
                              info.removeFromTop (26.0f).toNearestInt(), Justification::topLeft, 2, 0.7f);
        }

        // interface to the next device: the load it drives vs its own output impedance
        auto strip = r.reduced (8.0f, 6.0f).removeFromBottom (44.0f);
        g.setColour (Colours::black.withAlpha (lightFace ? 0.12f : 0.3f));
        g.fillRoundedRectangle (strip, 4.0f);
        const float ratio = zOut[pos] > 0.0f ? zLoad[pos] / zOut[pos] : 100.0f;
        const float lossDb = 20.0f * std::log10 (zLoad[pos] / (zLoad[pos] + zOut[pos] + 1e-9f) + 1e-9f);
        // classic 600 ohm matched interface (transformer-coupled units): a design choice, not overload
        const bool matched600 = ratio > 0.6f && ratio < 1.7f && zOut[pos] <= 1300.0f && zLoad[pos] <= 1300.0f;
        const auto ic = matched600 ? Colour (0xff5aa8ff) : interfaceColour (ratio);
        g.setColour (ic);
        g.fillEllipse (Rectangle<float> (10.0f, 10.0f).withCentre ({ strip.getX() + 11.0f, strip.getY() + 12.0f }));
        g.setColour (lightFace ? ic.darker (0.6f) : ic);
        g.setFont (mfont (10.5f, true));
        const String verdict = matched600 ? pl ("dopasowanie 600 Ω (klasyczne)")
                             : ratio >= 10.0f ? pl ("mostkowanie (czysto)") : (ratio >= 3.0f ? pl ("lekko obciążony") : pl ("mocno obciążony"));
        g.drawText (verdict, strip.withTrimmedLeft (22.0f).withHeight (22.0f), Justification::centredLeft);
        g.setColour (ink.withAlpha (0.75f));
        g.setFont (mfont (9.5f, true));
        g.drawFittedText (pl ("stosunek ") + (ratio < 10.0f ? String (ratio, 1) : String (roundToInt (ratio))) + pl (":1, strata obwodu ") + String (lossDb, 1) + pl (" dB (poziom wyrównany)"),
                          strip.withTrimmedLeft (8.0f).withTrimmedTop (22.0f).toNearestInt(), Justification::centredLeft, 1, 0.7f);
    }

    // ---- information strip
    auto infoArea = area;
    infoArea.removeFromTop (2 * 236 + 44 + 16);
    auto box = infoArea.toFloat().reduced (0.0f, 4.0f);
    render::drawDisplayWindow (g, box, th, th.accent);
    auto t = box.reduced (14.0f, 8.0f);
    g.setColour (th.accent);
    g.setFont (mfont (12.0f, true));
    g.drawText (matrixMode ? pl ("MATRYCA ANALOGOWA AKTYWNA") + (parallel ? pl ("  -  dwa tory równoległe, suma na wzmacniaczu operacyjnym") : pl ("  -  8 miejsc szeregowo"))
                           : pl ("MATRYCA NIEAKTYWNA - naciśnij WŁĄCZ MATRYCĘ (lub wybierz tryb „Matryca analogowa”)"),
                t.removeFromTop (18.0f), Justification::centredLeft);
    g.setColour (Colours::white.withAlpha (0.75f));
    g.setFont (mfont (11.0f));
    g.drawFittedText (pl ("Każde urządzenie obciąża poprzednie swoją impedancją wejściową i jest zasilane z jego impedancji wyjściowej - jak przy łączeniu "
                          "prawdziwego sprzętu kablem. Zielony = mostkowanie (obciążenie ≥ 10 × Zwy), żółty = 3-10 ×, niebieski = klasyczne dopasowanie 600 Ω, czerwony = mocne obciążenie "
                          "(więcej zniekształceń, utrata basu lub góry, np. lampa prosto w transformator 600 Ω). Ustawienia korektorów i kompresorów "
                          "regulujesz w zakładce TOR (są wspólne dla wszystkich takich urządzeń)."),
                      t.removeFromTop (48.0f).toNearestInt(), Justification::topLeft, 4);
    if (netStatus.isNotEmpty())
    {
        g.setColour (proc.netlistReady() ? Colour (0xff3ddc6a) : th.accent2);
        g.setFont (mfont (11.0f, true));
        g.drawFittedText (netStatus, t.removeFromTop (30.0f).toNearestInt(), Justification::topLeft, 2, 0.8f);
    }
}

} // namespace mateo::gui
