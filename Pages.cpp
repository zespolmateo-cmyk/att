// Mateo Engineering Studio Pro - STUDIO and ŚRODOWISKO pages
#include "Pages.h"
#include "../PluginProcessor.h"

namespace mateo::gui
{

using namespace juce;

//==============================================================================
MacroKnob::MacroKnob (APVTS& s, const String& id, const String& label, const String& tip)
    : state (s), paramId (id), caption (label)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    slider.setTooltip (tip);
    slider.setDoubleClickReturnValue (true, static_cast<double> (s.getParameter (id)->convertFrom0to1 (s.getParameter (id)->getDefaultValue())));
    slider.setVelocityBasedMode (false);
    slider.setMouseDragSensitivity (220);
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    slider.onValueChange = [this] { repaint(); };
}

void MacroKnob::setRingColour (Colour c) { slider.setColour (Slider::rotarySliderFillColourId, c); repaint(); }
void MacroKnob::setTheme (const Theme& t)
{
    lightFace = onFaceplate && t.faceplate.getPerceivedBrightness() > 0.55f;
    textColour = (onFaceplate || t.neon || ! t.woodCase) ? t.text : Colours::white.withAlpha (0.92f);
    repaint();
}

void MacroKnob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (30);
    slider.setBounds (r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight())));
}

void MacroKnob::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().removeFromBottom (30.0f);
    render::drawEngraved (g, caption, r.removeFromTop (15.0f), mfont (11.0f, true), textColour, ! lightFace);
    const auto* p = state.getParameter (paramId);
    const auto ring = slider.findColour (Slider::rotarySliderFillColourId);
    auto v = r.withSizeKeepingCentre (jmin (r.getWidth() - 10.0f, 70.0f), 14.0f);
    g.setColour (Colour (0xff060607));
    g.fillRoundedRectangle (v, 3.0f);
    render::drawRecess (g, v, 3.0f, 3.0f);
    render::drawGlowText (g, p->getCurrentValueAsText(), v, mfont (10.0f, true), ring.brighter (0.35f), Justification::centred, 0.5f);
}

//==============================================================================
StudioPage::StudioPage (MateoProcessor& p) : proc (p)
{
    constexpr int kSupply = engine::kChainPositions;
    for (int i = 0; i <= kSupply; ++i)
    {
        devices[static_cast<size_t> (i)] = std::make_unique<DevicePanel> (i, i == kSupply);
        devices[static_cast<size_t> (i)]->onColourClick = [this, i] (int dev)
        {
            if (onColourRequest) onColourRequest (dev, devices[static_cast<size_t> (i)].get());
        };
        addAndMakeVisible (*devices[static_cast<size_t> (i)]);
    }
    for (size_t i = 0; i < params::macros().size(); ++i)
    {
        const auto& m = params::macros()[i];
        knobs.push_back (std::make_unique<MacroKnob> (proc.apvts, m.id, pl (m.label), pl (m.description)));
        addAndMakeVisible (*knobs.back());
    }
    for (auto* c : std::initializer_list<Component*> { &vuL, &vuR, &ledIn, &ledOut, &scope, &spectrum, &vector })
        addAndMakeVisible (c);
    for (auto* vu : { &vuL, &vuR })
    {
        vu->setTooltip (pl ("Kliknij, aby zmienić kolor podświetlenia mostka mierników"));
        vu->onClick = [this, vu] { if (onColourRequest) onColourRequest (DevicePanel::kMeterIndex, vu); };
    }

    const char* ids[4] = { params::kSlotIn, params::kSlotA, params::kSlotB, params::kSlotOut };
    const char* names[4] = { "TRANSF. WEJ.", "WZMACNIACZ A", "WZMACNIACZ B", "TRANSF. WYJ." };
    for (int i = 0; i < 4; ++i)
    {
        const auto items = (i == 0 || i == 3) ? params::namesOf (params::transformerSlotTypes()) : params::namesOf (params::amplifierSlotTypes());
        slotBoxes[i].addItemList (items, 1);
        slotLabels[i].setText (names[i], dontSendNotification);
        slotLabels[i].setJustificationType (Justification::centredRight);
        slotLabels[i].setFont (mfont (11.0f, true));
        slotLabels[i].setMinimumHorizontalScale (0.7f);
        addChildComponent (slotBoxes[i]);
        addChildComponent (slotLabels[i]);
        slotAttach[i] = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, ids[i], slotBoxes[i]);
    }
    themeChanged();
}

StudioPage::~StudioPage() = default;

void StudioPage::themeChanged()
{
    for (auto& d : devices) d->setTheme (th);
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i]->setRingColour (knobRingColour (static_cast<int> (i), th));
        knobs[i]->setTheme (th);
    }
    for (auto* m : std::initializer_list<ThemedComponent*> { &vuL, &vuR, &ledIn, &ledOut, &scope, &spectrum, &vector })
        m->setTheme (th);
    for (auto& l : slotLabels) l.setColour (Label::textColourId, (th.neon || ! th.woodCase) ? th.text.withAlpha (0.85f) : Colours::white.withAlpha (0.9f));
    updateLedColours();
}

void StudioPage::updateLedColours()
{
    for (int i = 0; i < static_cast<int> (devices.size()); ++i)
        devices[static_cast<size_t> (i)]->setLed (ledColour (proc.uiState, i, th));
    const auto meterLed = ledColour (proc.uiState, DevicePanel::kMeterIndex, th);
    for (auto* m : std::initializer_list<ThemedComponent*> { &vuL, &vuR, &scope, &spectrum, &vector })
        m->setLed (meterLed);
}

void StudioPage::refresh (engine::AnalogEngine& e)
{
    const auto p = proc.currentEngineParams();
    vuL.setCalibration (p.calibrationDbu);
    vuR.setCalibration (p.calibrationDbu);
    spectrum.setSampleRate (proc.currentSampleRate());

    bool layoutChanged = false;
    for (auto& d : devices)
    {
        const bool was = d->isActiveDevice();
        d->tick (e);
        if (was != d->isActiveDevice()) layoutChanged = true;
    }
    for (auto* m : std::initializer_list<ThemedComponent*> { &vuL, &vuR, &ledIn, &ledOut, &scope, &spectrum, &vector })
        m->tick (e);

    const bool chain = p.mode == engine::EngineMode::FullChain;
    if (chain != chainMode)
    {
        chainMode = chain;
        for (int i = 0; i < 4; ++i) { slotBoxes[i].setVisible (chain); slotLabels[i].setVisible (chain); }
        layoutChanged = true;
    }
    modelText = chain ? String()
              : (p.mode == engine::EngineMode::Matrix ? pl ("MATRYCA ANALOGOWA  -  ") + (p.matrixParallel ? pl ("dwa tory równoległe") : pl ("tor szeregowy"))
                                                      + pl ("; urządzenia i impedancje ustawiasz w zakładce MATRYCA")
                                                      : modelTitlePl (p.model) + "  -  " + modelDescriptionPl (p.model));

    auto& d = e.diagnostics();
    const int lat = d.latency.load();
    info = pl ("NADPRÓBKOWANIE x") + String (d.oversampling.load()) + "   LATENCJA " + samplesPl (lat) + " (" + String (1000.0 * lat / proc.currentSampleRate(), 2)
         + " ms)   CPU " + String (d.cpuLoad.load() * 100.0f, 1) + " %   NEWTON " + String (d.newtonIterations.load(), 1) + " it\n"
         + "RESZTA NULL " + String (d.nullResidualDb.load(), 1) + " dB   MONO " + String (d.monoLossDb.load(), 2) + " dB   KORELACJA "
         + String (d.correlation.load(), 2) + pl ("   KOMP. GŁOŚNOŚCI ") + String (d.gainCompDb.load(), 1) + " dB\n"
         + pl ("WĘZŁY GŁĘBI ") + String (d.depthCornerHz[0].load() / 1000.0f, 1) + " / " + String (d.depthCornerHz[1].load() / 1000.0f, 1) + " kHz"
         + (d.compGainReductionDb.load() > 0.05f ? "   REDUKCJA KOMPRESORA " + String (d.compGainReductionDb.load(), 1) + " dB" : String());

    if (layoutChanged) resized();
    repaint (getLocalBounds().withHeight (32));
    repaint (infoArea);
}

void StudioPage::resized()
{
    auto r = getLocalBounds().reduced (10, 4);
    auto top = r.removeFromTop (28);
    if (chainMode)
    {
        const int w = top.getWidth() / 4;
        for (int i = 0; i < 4; ++i)
        {
            auto cell = top.removeFromLeft (w).reduced (4, 2);
            slotLabels[i].setBounds (cell.removeFromLeft (96));
            slotBoxes[i].setBounds (cell);
        }
    }
    r.removeFromTop (4);

    // rack: only the devices present in the circuit, plus the supply
    auto rack = r.removeFromTop (150);
    int count = 0;
    const size_t supplyIdx = devices.size() - 1;
    for (size_t i = 0; i < devices.size(); ++i) if (devices[i]->isActiveDevice() || i == supplyIdx) ++count;
    const int gap = count > 7 ? 5 : 8;
    const int dw = jmin (220, (rack.getWidth() - gap * (count - 1)) / jmax (1, count));
    int x = rack.getX() + (rack.getWidth() - (dw * count + gap * (count - 1))) / 2;
    for (size_t i = 0; i < devices.size(); ++i)
    {
        const bool show = devices[i]->isActiveDevice() || i == supplyIdx;
        devices[i]->setVisible (show);
        if (! show) continue;
        devices[i]->setBounds (x, rack.getY(), dw, rack.getHeight());
        x += dw + gap;
    }
    r.removeFromTop (6);

    auto mid = r.removeFromTop (282);
    auto knobArea = mid.removeFromLeft (690);
    const int kw = knobArea.getWidth() / 6, kh = knobArea.getHeight() / 2;
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (knobArea.getX() + static_cast<int> (i % 6) * kw, knobArea.getY() + static_cast<int> (i / 6) * kh, kw, kh);
    mid.removeFromLeft (10);
    auto vus = mid.removeFromTop (186);
    ledIn.setBounds (vus.removeFromLeft (46).reduced (2, 4));
    ledOut.setBounds (vus.removeFromRight (46).reduced (2, 4));
    vuL.setBounds (vus.removeFromLeft (vus.getWidth() / 2).reduced (3));
    vuR.setBounds (vus.reduced (3));
    infoArea = mid.withTrimmedTop (6).reduced (2, 0);

    r.removeFromTop (6);
    auto bottom = r;
    scope.setBounds (bottom.removeFromLeft (400).reduced (2));
    vector.setBounds (bottom.removeFromRight (300).reduced (2));
    spectrum.setBounds (bottom.reduced (2));
}

void StudioPage::paint (Graphics& g)
{
    const bool darkFace = th.neon || ! th.woodCase;
    if (! chainMode)
    {
        g.setColour (darkFace ? th.text.withAlpha (0.75f) : Colours::white.withAlpha (0.8f));
        g.setFont (mfont (12.0f, true));
        g.drawText (modelText, getLocalBounds().reduced (14, 4).withHeight (28), Justification::centred);
    }
    // info strip under the VU meters
    const auto strip = infoArea.toFloat();
    const auto inner = render::drawDisplayWindow (g, strip, th, th.accent);
    const auto col = ledColour (proc.uiState, DevicePanel::kMeterIndex, th);
    auto lines = StringArray::fromLines (info);
    auto tr = inner.reduced (12.0f, 8.0f);
    const float lh = tr.getHeight() / jmax (3, lines.size());
    for (const auto& l : lines)
        render::drawGlowText (g, l, tr.removeFromTop (lh), mfont (11.0f, true), col, Justification::centredLeft, 0.6f);
    render::drawGlass (g, inner, 4.0f, 0.7f);
}

//==============================================================================
EnvironmentPage::EnvironmentPage (MateoProcessor& p) : proc (p)
{
    struct Def { const char* id; const char* name; };
    const Def defs[] = { { params::kCalibration, "KALIBRACJA ANALOGOWA (0 dBFS =)" }, { params::kTemperature, "TEMPERATURA UKŁADU" },
                         { params::kAging, "STARZENIE ELEMENTÓW" }, { params::kMismatch, "RÓŻNICE ELEMENTÓW (L/P)" },
                         { params::kRandomization, "LOSOWOŚĆ EGZEMPLARZA" }, { params::kSeed, "NUMER SERYJNY (ZIARNO)" },
                         { params::kInTrim, "TRYM WEJŚCIA" }, { params::kOutTrim, "TRYM WYJŚCIA" } };
    for (const auto& d : defs)
    {
        Row row;
        row.id = d.id;
        row.slider = std::make_unique<Slider> (Slider::LinearHorizontal, Slider::TextBoxRight);
        row.slider->setTextBoxStyle (Slider::TextBoxRight, false, 90, 20);
        row.label = std::make_unique<Label> ("", pl (d.name));
        row.label->setFont (mfont (11.5f, true));
        addAndMakeVisible (*row.slider);
        addAndMakeVisible (*row.label);
        row.attach = std::make_unique<APVTS::SliderAttachment> (proc.apvts, d.id, *row.slider);
        rows.push_back (std::move (row));
    }
    for (auto* b : { &matching, &recall, &monoSafe }) addAndMakeVisible (b);
    matchingA = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, params::kMatching, matching);
    recallA = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, params::kRecall, recall);
    monoA = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, params::kMonoSafe, monoSafe);
    busBox.addItemList ({ pl ("Własny zasilacz"), "Magistrala A", "Magistrala B", "Magistrala C", "Magistrala D" }, 1);
    mainsBox.addItemList ({ pl ("Sieć 50 Hz"), pl ("Sieć 60 Hz") }, 1);
    addAndMakeVisible (busBox);
    addAndMakeVisible (mainsBox);
    busA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, params::kPowerBus, busBox);
    mainsA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, params::kMains, mainsBox);

    newUnit.onClick = [this]
    {
        if (auto* prm = proc.apvts.getParameter (params::kSeed))
            prm->setValueNotifyingHost (prm->convertTo0to1 (static_cast<float> (Random::getSystemRandom().nextInt ({ 1, 10000 }))));
    };
    opReport.onClick = [this]
    {
        String s;
        int k = 0;
        for (const auto& line : proc.engine().operatingPointReport())
            s << String (++k) << ". " << String::fromUTF8 (line.c_str()) << "\n";
        if (s.isEmpty()) s = pl ("Brak aktywnych stopni.");
        opText.setText (s, false);
    };
    addAndMakeVisible (newUnit);
    addAndMakeVisible (opReport);

    history.addTrace (pl ("SZYNA (% nominału)"), Colour (0xff3dd8ff), 90.0f, 101.0f);
    history.addTrace (pl ("AKTYWNOŚĆ STOPNI"), Colour (0xffff8a2a), 0.0f, 1.0f);
    history.addTrace (pl ("NAJCIEPLEJSZY STOPIEŃ (°C)"), Colour (0xffff4fa3), 20.0f, 80.0f);
    addAndMakeVisible (history);
    opText.setMultiLine (true);
    opText.setReadOnly (true);
    opText.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain)));
    addAndMakeVisible (opText);
    themeChanged();
}

void EnvironmentPage::themeChanged()
{
    history.setTheme (th);
    for (auto& r : rows)
    {
        r.label->setColour (Label::textColourId, (th.neon || ! th.woodCase) ? th.text : Colours::white.withAlpha (0.9f));
        r.slider->setColour (Slider::rotarySliderFillColourId, th.accent);
        r.slider->setColour (Slider::textBoxTextColourId, (th.neon || ! th.woodCase) ? th.text : Colours::white);
    }
    for (auto* b : { &matching, &recall, &monoSafe })
    {
        b->setColour (ToggleButton::textColourId, (th.neon || ! th.woodCase) ? th.text : Colours::white.withAlpha (0.9f));
        b->setColour (ToggleButton::tickColourId, th.accent2);
    }
    history.setLed (th.accent);
}

void EnvironmentPage::refresh (engine::AnalogEngine& e)
{
    auto& d = e.diagnostics();
    const float nominal = jmax (0.001f, d.railNominal.load());
    history.push (0, 100.0f * d.railVolts.load() / nominal);
    float act = 0.0f, hottest = 0.0f;
    for (int i = 0; i < engine::kChainPositions; ++i)
    {
        stageTypes[i] = d.stageType[i].load();
        if (stageTypes[i] == 0) continue;
        act = jmax (act, d.stageActivity[i].load());
        hottest = jmax (hottest, d.stageTempC[i].load());
        cpuUs[i] = 0.8f * cpuUs[i] + 0.2f * d.stageCpuUs[i].load();
    }
    history.push (1, act);
    history.push (2, hottest);
    newton = d.newtonIterations.load();
    cpu = d.cpuLoad.load();
    nullDb = d.nullResidualDb.load();
    history.repaint();
    if (++frame % 6 == 0) repaint (getLocalBounds().withTrimmedLeft (getWidth() / 2));
}

void EnvironmentPage::resized()
{
    auto r = getLocalBounds().reduced (16, 10);
    auto left = r.removeFromLeft (r.getWidth() / 2 - 10);
    for (auto& row : rows)
    {
        auto line = left.removeFromTop (36);
        row.label->setBounds (line.removeFromLeft (230));
        row.slider->setBounds (line.reduced (0, 6));
    }
    left.removeFromTop (8);
    for (auto* b : { &matching, &recall, &monoSafe })
        b->setBounds (left.removeFromTop (30));
    left.removeFromTop (8);
    auto boxes = left.removeFromTop (30);
    busBox.setBounds (boxes.removeFromLeft (boxes.getWidth() / 2).reduced (2, 0));
    mainsBox.setBounds (boxes.reduced (2, 0));
    left.removeFromTop (10);
    auto btns = left.removeFromTop (34);
    newUnit.setBounds (btns.removeFromLeft (btns.getWidth() / 2).reduced (2, 0));
    opReport.setBounds (btns.reduced (2, 0));
    left.removeFromTop (8);
    opText.setBounds (left);

    r.removeFromLeft (20);
    history.setBounds (r.removeFromTop (250));
}

void EnvironmentPage::paint (Graphics& g)
{
    auto r = getLocalBounds().reduced (16, 10);
    r.removeFromLeft (r.getWidth() / 2 + 10);
    r.removeFromTop (262);
    render::drawDisplayWindow (g, r.toFloat(), th, th.accent);
    auto a = r.reduced (14, 10);
    g.setColour (th.accent);
    g.setFont (mfont (12.0f, true));
    g.drawText (pl ("OBCIĄŻENIE MODUŁÓW (czas DSP na blok)"), a.removeFromTop (18), Justification::centredLeft);
    float maxUs = 1.0f;
    for (int i = 0; i < engine::kChainPositions; ++i) maxUs = jmax (maxUs, cpuUs[i]);
    for (int i = 0; i < engine::kChainPositions; ++i)
    {
        if (stageTypes[i] == 0) continue;
        auto line = a.removeFromTop (20);
        g.setColour (Colours::white.withAlpha (0.8f));
        g.setFont (mfont (11.0f, true));
        g.drawText (stageNamePl (static_cast<engine::StageType> (stageTypes[i])), line.removeFromLeft (190), Justification::centredLeft);
        auto bar = line.reduced (0, 5).toFloat();
        g.setColour (Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (bar, 3.0f);
        const auto col = knobRingColour (i * 2, th);
        g.setColour (col);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * cpuUs[i] / maxUs), 3.0f);
        g.setColour (Colours::white);
        g.drawText (String (roundToInt (cpuUs[i])) + String::fromUTF8 (" µs"), bar.toNearestInt().reduced (6, 0), Justification::centredRight);
    }
    a.removeFromTop (10);
    g.setColour (Colours::white.withAlpha (0.85f));
    g.setFont (mfont (12.0f, true));
    g.drawText (pl ("Iteracje Newtona / próbkę: ") + String (newton, 2), a.removeFromTop (20), Justification::centredLeft);
    g.drawText (pl ("Obciążenie DSP wtyczki: ") + String (cpu * 100.0f, 1) + pl (" % czasu rzeczywistego"), a.removeFromTop (20), Justification::centredLeft);
    g.drawText (pl ("Reszta null (mokry - suchy): ") + String (nullDb, 1) + " dB", a.removeFromTop (20), Justification::centredLeft);
    a.removeFromTop (6);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.setFont (mfont (11.0f));
    g.drawFittedText (pl ("Każda wartość na tej stronie pochodzi z działającego modelu układu: napięcie szyny z symulacji zasilacza, "
                          "temperatury z modelu termicznego, aktywność z odchylenia wzmocnienia przyrostowego każdego elementu "
                          "od jego punktu pracy."), a.removeFromTop (60), Justification::topLeft, 4);
}

} // namespace mateo::gui
