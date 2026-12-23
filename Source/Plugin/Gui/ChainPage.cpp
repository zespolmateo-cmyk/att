// Mateo Engineering Studio Pro - TOR page: chain diagram, equaliser, compressor, power network
#include "Pages.h"
#include "../PluginProcessor.h"

namespace mateo::gui
{

using namespace juce;

namespace
{
    // which supply rail a device draws from (-1 = passive device, no supply)
    int railOf (engine::StageType t)
    {
        using S = engine::StageType;
        switch (t)
        {
            case S::Tube12AX7: case S::Tube12AU7: case S::PentodeEF86: case S::EqPassive: case S::CompOpto: case S::CompVariMu: return 0;
            case S::BjtClassA: case S::BjtModern: return 1;
            case S::OpAmpConsole: case S::OpAmpDiscrete: case S::OpAmpModern: case S::OpAmpVintage:
            case S::EqConsole: case S::CompVca: case S::CompFet: return 2;
            default: break;
        }
        return -1;
    }

    const char* railShort (int r) { return r == 0 ? "HT" : (r == 1 ? "KL.A" : "OP"); }

    String volts (float v) { return (v >= 100.0f ? String (roundToInt (v)) : String (v, 1)) + " V"; }

    void panelFrame (Graphics& g, Rectangle<float> r, const Theme& th, const String& title, Colour led)
    {
        render::drawFaceplate (g, r, th, static_cast<int> (r.getX() * 3 + r.getY()), true, 6.0f);
        auto t = r.reduced (20.0f, 6.0f).removeFromTop (16.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (12.5f, true), th.text, darkPlate, Justification::centredLeft);
    }
}

//==============================================================================
void GainReductionMeter::tick (engine::AnalogEngine& e)
{
    const float target = active ? jmax (0.0f, e.diagnostics().compGainReductionDb.load()) : 0.0f;
    needle += (target - needle) * (target > needle ? 0.45f : 0.2f);
    const float v = jmax (needle, target);
    if (v > peak || hold <= 0) { peak = v; hold = 30; }
    else --hold;
    repaint();
}

void GainReductionMeter::paint (Graphics& g)
{
    // the same recessed glass needle meter as the VU, with a gain-reduction scale (0 dB on the right)
    static const MeterScale grScale = []
    {
        MeterScale m;
        m.majors = { 20, 15, 10, 7, 5, 3, 2, 1, 0 };
        m.minors = { 12, 8.5f, 6, 4, 2.5f, 1.5f, 0.5f };
        m.pos = [] (float gr) { return 1.0f - std::log1p (jlimit (0.0f, 20.0f, gr)) / std::log1p (20.0f); };
        m.label = [] (float v) { return String (roundToInt (v)); };
        m.redFrom = 0.0f; m.redTo = m.pos (10.0f);
        m.big = "GR";
        m.brand = "MATEO  -  dB";
        return m;
    }();
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    drawAnalogMeter (g, r, th, led, grScale.pos (needle), peak > 12.0f, grScale, {});
    auto face = r.reduced (12.0f, 10.0f);
    g.setFont (mfont (10.0f, true));
    g.setColour (th.meterScale.withAlpha (0.8f));
    g.drawText (active ? String (needle, 1) + " dB  (szczyt " + String (peak, 1) + ")" : pl ("KOMPRESOR WYŁĄCZONY"),
                face.withTrimmedTop (face.getHeight() - 14.0f), Justification::centredRight);
}

//==============================================================================
void ChainPage::addBox (LabeledBox& b, const char* paramId, const String& caption, const StringArray& items)
{
    b.box.addItemList (items, 1);
    b.label.setText (caption, dontSendNotification);
    b.label.setFont (mfont (10.5f, true));
    b.label.setMinimumHorizontalScale (0.65f);
    b.label.setJustificationType (Justification::centredLeft);
    addAndMakeVisible (b.box);
    addAndMakeVisible (b.label);
    b.attach = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, paramId, b.box);
}

MacroKnob& ChainPage::addKnob (std::vector<std::unique_ptr<MacroKnob>>& set, const char* id, const char* caption, const char* tip)
{
    set.push_back (std::make_unique<MacroKnob> (proc.apvts, id, pl (caption), pl (tip)));
    addAndMakeVisible (*set.back());
    return *set.back();
}

void ChainPage::layoutBox (LabeledBox& b, Rectangle<int> cell)
{
    auto c = cell.withSizeKeepingCentre (cell.getWidth(), jmin (cell.getHeight(), 46));
    b.label.setBounds (c.removeFromTop (17));
    b.box.setBounds (c.withHeight (26));
}

ChainPage::ChainPage (MateoProcessor& p) : proc (p)
{
    using namespace params;
    const char* slotIds[4] = { kSlotIn, kSlotA, kSlotB, kSlotOut };
    const char* slotNames[4] = { "TRANSFORMATOR WEJŚCIOWY", "WZMACNIACZ A", "WZMACNIACZ B", "TRANSFORMATOR WYJŚCIOWY" };
    for (int i = 0; i < 4; ++i)
        addBox (slots[i], slotIds[i], pl (slotNames[i]), (i == 0 || i == 3) ? namesOf (transformerSlotTypes()) : namesOf (amplifierSlotTypes()));
    addBox (eqBox, kEqType, "KOREKTOR", namesOf (eqTypes()));
    addBox (compBox, kCompType, "KOMPRESOR", namesOf (compTypes()));
    addBox (orderBox, kCompOrder, pl ("KOLEJNOŚĆ W TORZE"), { pl ("Korektor → kompresor"), pl ("Kompresor → korektor") });

    addBox (pqLowFreq, kPqLowFreq, pl ("BAS - CZĘST."), { "20 Hz", "30 Hz", "60 Hz", "100 Hz" });
    addBox (pqHighFreq, kPqHighFreq, pl ("GÓRA - PODB."), { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" });
    addBox (pqAttenFreq, kPqAttenFreq, pl ("GÓRA - TŁUM."), { "5 kHz", "10 kHz", "20 kHz" });
    addBox (busBox, kPowerBus, "MAGISTRALA ZASILANIA", { pl ("Własny zasilacz"), "Magistrala A", "Magistrala B", "Magistrala C", "Magistrala D" });
    addBox (mainsBox, kMains, pl ("CZĘSTOTLIWOŚĆ SIECI"), { "50 Hz", "60 Hz" });

    addKnob (passiveKnobs, kPqLowBoost, "PODBICIE BASU", "Podbicie niskich: kondensator w gałęzi szeregowej sieci RLC");
    addKnob (passiveKnobs, kPqLowAtten, "TŁUMIENIE BASU", "Tłumienie niskich: razem z podbiciem tworzy charakterystyczne „wcięcie” nad częstotliwością basu");
    addKnob (passiveKnobs, kPqBandwidth, "SZEROKOŚĆ", "Szerokość podbicia góry: impedancja obwodu rezonansowego LC");
    addKnob (passiveKnobs, kPqHighBoost, "PODBICIE GÓRY", "Podbicie wysokich: rezonans cewki z kondensatorem (cewka nasyca się przy dużym poziomie)");
    addKnob (passiveKnobs, kPqHighAtten, "TŁUMIENIE GÓRY", "Tłumienie wysokich: filtr półkowy RC");

    addKnob (consoleKnobs, kCqHpf, "FILTR HPF", "Filtr górnoprzepustowy 12 dB/okt. (lewo = wyłączony)");
    addKnob (consoleKnobs, kCqLowFreq, "BAS HZ", "Częstotliwość półki basowej");
    addKnob (consoleKnobs, kCqLowGain, "BAS DB", "Wzmocnienie półki basowej");
    addKnob (consoleKnobs, kCqLmfFreq, "N.ŚR. HZ", "Częstotliwość dzwonu niskich średnich");
    addKnob (consoleKnobs, kCqLmfGain, "N.ŚR. DB", "Wzmocnienie dzwonu niskich średnich");
    addKnob (consoleKnobs, kCqLmfQ, "N.ŚR. Q", "Dobroć Q (proporcjonalna: rośnie z wzmocnieniem)");
    addKnob (consoleKnobs, kCqHmfFreq, "W.ŚR. HZ", "Częstotliwość dzwonu wysokich średnich");
    addKnob (consoleKnobs, kCqHmfGain, "W.ŚR. DB", "Wzmocnienie dzwonu wysokich średnich");
    addKnob (consoleKnobs, kCqHmfQ, "W.ŚR. Q", "Dobroć Q (proporcjonalna: rośnie z wzmocnieniem)");
    addKnob (consoleKnobs, kCqHighFreq, "GÓRA HZ", "Częstotliwość półki wysokiej");
    addKnob (consoleKnobs, kCqHighGain, "GÓRA DB", "Wzmocnienie półki wysokiej");

    addKnob (compKnobs, kCompThreshold, "PRÓG", "Próg kompresji (dBFS)");
    addKnob (compKnobs, kCompRatio, "RATIO", "Stopień kompresji; w FET powyżej 20:1 = tryb „wszystkie przyciski”");
    addKnob (compKnobs, kCompAttack, "ATAK", "Czas ataku detektora (w opto i vari-mu zależny od układu)");
    addKnob (compKnobs, kCompRelease, "POWRÓT", "Czas powrotu; maksimum = AUTO (zależny od programu)");
    addKnob (compKnobs, kCompMakeup, "WZMOCNIENIE", "Wzmocnienie wyjściowe (stopień wzmacniacza kompresora)");
    addKnob (compKnobs, kCompScHpf, "HPF BOCZNY", "Filtr górnoprzepustowy w torze bocznym detektora");
    addKnob (compKnobs, kCompMix, "MIKS RÓWNOL.", "Kompresja równoległa: miks sygnału skompresowanego i nieskompresowanego");
    addAndMakeVisible (linkBtn);
    linkAttach = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, kCompLink, linkBtn);

    addKnob (powerKnobs, kMainsVoltage, "NAPIĘCIE SIECI", "Odchyłka napięcia sieci ±10 %: szyny stabilizowane trzymają napięcie, niestabilizowane HT idzie za siecią");
    addKnob (powerKnobs, kGroundLoop, "PĘTLA MASY", "Przydźwięk z pętli masy: 50/60 Hz, harmoniczne i impulsy prostownika (0 = wyłączony)");
    addKnob (powerKnobs, kBusCrosstalk, "PRZESŁUCH ŚCIEŻEK", "Przesłuch sygnału między instancjami na tej samej magistrali zasilania");

    addAndMakeVisible (grMeter);
    guiPassive.prepare (96000.0);
    guiConsole.prepare (96000.0);
    responseDb.assign (240, 0.0f);
    themeChanged();
}

ChainPage::~ChainPage() = default;

void ChainPage::themeChanged()
{
    // text on the device faceplates uses the theme ink; text on the wooden case is light
    const auto faceText = th.text.withAlpha (0.9f);
    const auto caseText = (th.neon || ! th.woodCase) ? th.text.withAlpha (0.85f) : Colours::white.withAlpha (0.9f);
    for (auto* b : { &slots[0], &slots[1], &slots[2], &slots[3], &eqBox, &compBox, &orderBox })
        b->label.setColour (Label::textColourId, caseText);
    for (auto* b : { &pqLowFreq, &pqHighFreq, &pqAttenFreq, &busBox, &mainsBox })
        b->label.setColour (Label::textColourId, faceText);
    int ci = 0;
    for (auto* set : { &passiveKnobs, &consoleKnobs, &compKnobs, &powerKnobs })
        for (auto& k : *set)
        {
            k->setOnFaceplate (true);
            k->setRingColour (knobRingColour (ci++, th));
            k->setTheme (th);
        }
    const auto faceText2 = faceText;
    linkBtn.setColour (ToggleButton::textColourId, faceText2);
    linkBtn.setColour (ToggleButton::tickColourId, th.accent2);
    grMeter.setTheme (th);
    repaint();
}

void ChainPage::updateResponse (const engine::EngineParams& p)
{
    if (p.eqType == lastEqType && p.peq == lastPeq && p.ceq == lastCeq) return;
    lastEqType = p.eqType; lastPeq = p.peq; lastCeq = p.ceq;
    engine::StageControls c;
    c.peq = p.peq; c.ceq = p.ceq; c.load = p.load; c.transformer = p.transformer; c.harmonics = p.harmonics;
    const int n = static_cast<int> (responseDb.size());
    if (p.eqType == engine::StageType::EqPassive) guiPassive.configure (c);
    else if (p.eqType == engine::StageType::EqConsole) guiConsole.configure (c);
    for (int i = 0; i < n; ++i)
    {
        const double f = 20.0 * std::pow (1000.0, static_cast<double> (i) / (n - 1));
        double db = 0.0;
        if (p.eqType == engine::StageType::EqPassive) db = guiPassive.networkResponseDb (f);
        else if (p.eqType == engine::StageType::EqConsole) db = guiConsole.designResponseDb (f);
        responseDb[static_cast<size_t> (i)] = static_cast<float> (db);
    }
}

void ChainPage::refresh (engine::AnalogEngine& e)
{
    params = proc.currentEngineParams();
    auto& d = e.diagnostics();
    if (params.mode == engine::EngineMode::Matrix)
    {
        // the matrix may hold equalisers / compressors in any slot: the panels follow the first ones
        params.eqType = engine::StageType::None;
        params.compType = engine::StageType::None;
        for (int i = 1; i <= engine::kMatrixSlots; ++i)
        {
            const auto t = static_cast<engine::StageType> (d.stageType[i].load());
            if (params.eqType == engine::StageType::None && engine::isEqType (t)) params.eqType = t;
            if (params.compType == engine::StageType::None && engine::isCompressorType (t)) params.compType = t;
        }
    }
    int compPos = -1;
    for (int i = 0; i < engine::kChainPositions; ++i)
    {
        stageTypes[i] = d.stageType[i].load();
        activity[i] = d.stageActivity[i].load();
        if (engine::isCompressorType (static_cast<engine::StageType> (stageTypes[i]))) compPos = i;
    }
    for (int k = 0; k < 3; ++k)
    {
        railV[k] = d.railV[k].load(); railNom[k] = jmax (0.1f, d.railNom[k].load());
        railRipple[k] = d.railRipple[k].load(); railUsed[k] = d.railUsed[k].load() != 0;
    }
    mainsLoad = d.mainsLoad.load();
    humDb = d.humDbfs.load();
    grDb = compPos >= 0 ? d.compGainReductionDb.load() : 0.0f;
    grHistory.push_back (grDb);
    while (grHistory.size() > 240) grHistory.pop_front();

    const bool passive = params.eqType == engine::StageType::EqPassive;
    const bool console = params.eqType == engine::StageType::EqConsole;
    const bool comp = params.compType != engine::StageType::None;
    for (auto& k : passiveKnobs) k->setVisible (passive);
    for (auto* b : { &pqLowFreq, &pqHighFreq, &pqAttenFreq }) { b->box.setVisible (passive); b->label.setVisible (passive); }
    for (auto& k : consoleKnobs) k->setVisible (console);
    for (auto& k : compKnobs) { k->setEnabled (comp); k->setAlpha (comp ? 1.0f : 0.35f); }
    linkBtn.setEnabled (comp);
    linkBtn.setAlpha (comp ? 1.0f : 0.35f);
    const bool chain = params.mode == engine::EngineMode::FullChain;
    for (auto& s : slots) { s.box.setEnabled (chain); s.box.setAlpha (chain ? 1.0f : 0.45f); }
    const bool notMatrix = params.mode != engine::EngineMode::Matrix;
    for (auto* b : { &eqBox, &compBox }) { b->box.setEnabled (notMatrix); b->box.setAlpha (notMatrix ? 1.0f : 0.45f); }
    const bool both = notMatrix && comp && params.eqType != engine::StageType::None;
    orderBox.box.setEnabled (both);
    orderBox.box.setAlpha (both ? 1.0f : 0.45f);

    grMeter.setActive (comp);
    grMeter.setLed (ledColour (proc.uiState, compPos >= 0 ? compPos : engine::PosProc1, th));
    grMeter.tick (e);
    updateResponse (params);

    if (++frame % 2 == 0)
    {
        repaint (diagramArea);
        repaint (eqArea);
        repaint (powerArea);
        repaint (grHistoryArea.expanded (4));
    }
}

void ChainPage::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    diagramArea = r.removeFromTop (150);
    r.removeFromTop (6);
    auto row = r.removeFromTop (48);
    const int w = row.getWidth() / 7;
    for (int i = 0; i < 4; ++i) layoutBox (slots[i], row.removeFromLeft (w).reduced (5, 0));
    layoutBox (eqBox, row.removeFromLeft (w).reduced (5, 0));
    layoutBox (compBox, row.removeFromLeft (w).reduced (5, 0));
    layoutBox (orderBox, row.reduced (5, 0));
    r.removeFromTop (10);

    eqArea = r.removeFromLeft (560);
    r.removeFromLeft (10);
    compArea = r.removeFromLeft (400);
    r.removeFromLeft (10);
    powerArea = r;

    // equaliser controls
    {
        auto e = eqArea.reduced (10).withTrimmedTop (24);
        auto controls = e.removeFromTop (220);
        eqCurveArea = e.withTrimmedTop (6);
        const int cw = controls.getWidth() / 6, ch = controls.getHeight() / 2;
        auto cell = [&] (int col, int rowIdx) { return Rectangle<int> (controls.getX() + col * cw, controls.getY() + rowIdx * ch, cw, ch); };
        // passive: two frequency selectors per row + knobs
        layoutBox (pqLowFreq, cell (0, 0).reduced (4, 0));
        passiveKnobs[0]->setBounds (cell (1, 0));
        passiveKnobs[1]->setBounds (cell (2, 0));
        layoutBox (pqAttenFreq, cell (4, 0).reduced (4, 0));
        passiveKnobs[4]->setBounds (cell (5, 0));
        layoutBox (pqHighFreq, cell (0, 1).reduced (4, 0));
        passiveKnobs[2]->setBounds (cell (1, 1));
        passiveKnobs[3]->setBounds (cell (2, 1));
        // console: 11 knobs in two rows
        for (size_t i = 0; i < consoleKnobs.size(); ++i)
            consoleKnobs[i]->setBounds (cell (static_cast<int> (i % 6), static_cast<int> (i / 6)));
    }
    // compressor
    {
        auto c = compArea.reduced (10).withTrimmedTop (24);
        grMeter.setBounds (c.removeFromTop (156));
        c.removeFromTop (6);
        grHistoryArea = c.removeFromTop (64);
        c.removeFromTop (6);
        const int cw = c.getWidth() / 4, ch = jmin (106, c.getHeight() / 2);
        for (size_t i = 0; i < compKnobs.size(); ++i)
            compKnobs[i]->setBounds (c.getX() + static_cast<int> (i % 4) * cw, c.getY() + static_cast<int> (i / 4) * ch, cw, ch);
        linkBtn.setBounds (Rectangle<int> (c.getX() + 3 * cw, c.getY() + ch, cw, ch).withSizeKeepingCentre (cw, 40));
    }
    // power network
    {
        auto pa = powerArea.reduced (10).withTrimmedTop (24);
        pa.removeFromTop (250);   // rail meters, mains load and hum are painted here
        const int kw = pa.getWidth() / 3;
        auto krow = pa.removeFromTop (106);
        for (size_t i = 0; i < powerKnobs.size(); ++i) powerKnobs[i]->setBounds (krow.removeFromLeft (kw));
        pa.removeFromTop (4);
        auto brow = pa.removeFromTop (48);
        layoutBox (busBox, brow.removeFromLeft (brow.getWidth() * 3 / 5).reduced (4, 0));
        layoutBox (mainsBox, brow.reduced (4, 0));
    }
}

void ChainPage::paint (Graphics& g)
{
    drawDiagram (g, diagramArea.toFloat());
    drawEqPanel (g, eqArea.toFloat());
    drawCompPanel (g, compArea.toFloat());
    drawPowerPanel (g, powerArea.toFloat());
}

void ChainPage::drawDiagram (Graphics& g, Rectangle<float> r)
{
    render::drawDisplayWindow (g, r, th, th.accent);
    auto head = r.reduced (12.0f, 6.0f).removeFromTop (16.0f);
    g.setColour (th.accent);
    g.setFont (mfont (12.0f, true));
    g.drawText (pl ("TOR SYGNAŁOWY  -  kolejność urządzeń, przez które przechodzi dźwięk"), head, Justification::centredLeft);
    g.setColour (Colours::white.withAlpha (0.6f));
    g.setFont (mfont (10.5f, true));
    const bool chain = params.mode == engine::EngineMode::FullChain;
    g.drawText (params.mode == engine::EngineMode::Matrix ? pl ("TRYB: MATRYCA ANALOGOWA (urządzenia wybierasz w zakładce MATRYCA)")
              : chain ? pl ("TRYB: PEŁNY TOR ANALOGOWY (miejsca A/B wybierasz poniżej)")
                      : pl ("TRYB: POJEDYNCZE URZĄDZENIE - ") + modelTitlePl (params.model) + pl (" + korektor / kompresor"),
                head, Justification::centredRight);

    std::vector<int> active;
    for (int i = 0; i < engine::kChainPositions; ++i) if (stageTypes[i] != 0) active.push_back (i);
    auto area = r.reduced (14.0f, 0.0f).withTrimmedTop (30.0f).withTrimmedBottom (12.0f);
    const float jack = 46.0f;
    auto inJ = area.removeFromLeft (jack), outJ = area.removeFromRight (jack);
    auto drawJack = [&] (Rectangle<float> j, const String& txt)
    {
        auto c = Rectangle<float> (26.0f, 26.0f).withCentre ({ j.getCentreX(), j.getCentreY() - 6.0f });
        ColourGradient ring (Colour (0xffe8e8e8), c.getX(), c.getY(), Colour (0xff55585c), c.getRight(), c.getBottom(), false);
        g.setGradientFill (ring);
        g.fillEllipse (c);
        g.setColour (Colour (0xff111111));
        g.fillEllipse (c.reduced (7.0f));
        g.setColour (Colours::white.withAlpha (0.7f));
        g.setFont (mfont (9.5f, true));
        g.drawText (txt, Rectangle<float> (j.getX() - 6.0f, c.getBottom() + 4.0f, j.getWidth() + 12.0f, 12.0f), Justification::centred);
    };
    drawJack (inJ, pl ("WEJŚCIE"));
    drawJack (outJ, pl ("WYJŚCIE"));

    const int n = static_cast<int> (active.size());
    const float gap = 22.0f;
    const float bw = n > 0 ? jmin (176.0f, (area.getWidth() - gap * (n + 1)) / n) : 0.0f;
    float x = area.getX() + (area.getWidth() - (bw * n + gap * (n - 1))) * 0.5f;
    const float midY = inJ.getCentreY() - 6.0f;
    auto arrow = [&] (float x0, float x1)
    {
        g.setColour (th.accent.withAlpha (0.85f));
        g.drawLine (x0 + 2.0f, midY, x1 - 6.0f, midY, 2.0f);
        Path a;
        a.addTriangle (x1 - 1.0f, midY, x1 - 8.0f, midY - 4.5f, x1 - 8.0f, midY + 4.5f);
        g.fillPath (a);
    };
    float prevRight = inJ.getCentreX() + 13.0f;
    for (int k = 0; k < n; ++k)
    {
        const int pos = active[static_cast<size_t> (k)];
        const auto type = static_cast<engine::StageType> (stageTypes[pos]);
        auto box = Rectangle<float> (x, area.getY(), bw, area.getHeight());
        arrow (prevRight, box.getX());
        const auto led = ledColour (proc.uiState, pos, th);
        render::drawFaceplate (g, box, th, 71 + pos * 3, false, 5.0f);
        const bool proc2 = engine::isCompressorType (type) || engine::isEqType (type);
        g.setColour (proc2 ? th.accent2 : Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (box, 5.0f, proc2 ? 1.6f : 1.0f);
        // LED stripe glows with the device activity
        const float act = engine::isCompressorType (type) ? jlimit (0.0f, 1.0f, grDb / 12.0f) : jlimit (0.0f, 1.0f, activity[pos]);
        auto stripe = box.reduced (8.0f, 0.0f).withHeight (4.0f).translated (0.0f, 6.0f);
        g.setColour (led.withAlpha (0.25f + 0.75f * jmax (0.25f, act)));
        g.fillRoundedRectangle (stripe, 2.0f);
        if (act > 0.05f) { g.setColour (led.withAlpha (0.25f * act)); g.fillRoundedRectangle (stripe.expanded (3.0f), 3.0f); }

        auto inner = box.reduced (8.0f, 4.0f).withTrimmedTop (10.0f);
        g.setColour (th.text.withAlpha (0.5f));
        g.setFont (mfont (9.5f, true));
        g.drawText (String (k + 1), inner.removeFromTop (12.0f), Justification::topRight);
        g.setColour (th.text);
        g.setFont (mfont (12.0f, true));
        g.drawFittedText (plUpper (stageNamePl (type)), inner.removeFromTop (32.0f).translated (0.0f, -10.0f).toNearestInt(), Justification::centredLeft, 2, 0.75f);
        g.setColour (th.text.withAlpha (0.6f));
        g.setFont (mfont (9.0f, true));
        g.drawFittedText (stageSubtitlePl (type), inner.removeFromTop (24.0f).translated (0.0f, -8.0f).toNearestInt(), Justification::topLeft, 2, 0.7f);
        const int rail = railOf (type);
        g.setFont (mfont (10.0f, true));
        const bool lightFace = th.faceplate.getPerceivedBrightness() > 0.55f;
        g.setColour (rail >= 0 ? (lightFace ? led.darker (0.65f) : led) : th.text.withAlpha (0.5f));
        String tag = rail >= 0 ? String (railShort (rail)) + "  " + volts (railV[rail]) : pl ("PASYWNY - bez zasilania");
        if (engine::isCompressorType (type)) tag << "   GR " << String (grDb, 1) << " dB";
        g.drawFittedText (tag, inner.removeFromBottom (14.0f).toNearestInt(), Justification::centredLeft, 1, 0.7f);
        prevRight = box.getRight();
        x += bw + gap;
    }
    arrow (prevRight, outJ.getCentreX() - 13.0f);
    if (n == 0)
    {
        g.setColour (Colours::white.withAlpha (0.5f));
        g.setFont (mfont (12.0f, true));
        g.drawText (pl ("tor jest pusty - wybierz urządzenia"), area, Justification::centred);
    }
}

void ChainPage::drawEqPanel (Graphics& g, Rectangle<float> r)
{
    int eqPos = -1;
    for (int i = 0; i < engine::kChainPositions; ++i) if (engine::isEqType (static_cast<engine::StageType> (stageTypes[i]))) eqPos = i;
    const auto led = ledColour (proc.uiState, eqPos >= 0 ? eqPos : engine::PosProc1, th);
    panelFrame (g, r, th, "KOREKTOR: " + plUpper (stageNamePl (params.eqType)), led);
    if (params.eqType == engine::StageType::None)
    {
        g.setColour (th.text.withAlpha (0.55f));
        g.setFont (mfont (12.5f, true));
        g.drawFittedText (pl ("Korektor wyłączony.\n\nWybierz powyżej:\n• PASYWNY LC - sieć RLC z cewkami (z nasyceniem) i lampowym stopniem 12AU7,\n"
                              "• KONSOLOWY - filtry aktywne na op-ampach konsolowych z proporcjonalnym Q."),
                          r.reduced (30.0f).toNearestInt(), Justification::centred, 8);
        return;
    }
    auto a = eqCurveArea.toFloat();
    render::drawDisplayWindow (g, a, th, th.accent);
    auto plot = a.reduced (34.0f, 18.0f).withTrimmedBottom (-4.0f);
    const float range = 20.0f;
    auto xOf = [&] (double f) { return plot.getX() + plot.getWidth() * static_cast<float> (std::log (f / 20.0) / std::log (1000.0)); };
    auto yOf = [&] (float db) { return plot.getCentreY() - jlimit (-range, range, db) * plot.getHeight() / (2.0f * range); };
    g.setFont (mfont (9.5f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        g.setColour (th.screenGrid);
        g.drawVerticalLine (static_cast<int> (xOf (f)), plot.getY(), plot.getBottom());
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawText (f >= 1000.0 ? String (roundToInt (f / 1000.0)) + "k" : String (roundToInt (f)), Rectangle<float> (30.0f, 10.0f).withCentre ({ xOf (f), plot.getBottom() + 8.0f }), Justification::centred);
    }
    for (float db : { -20.0f, -10.0f, 0.0f, 10.0f, 20.0f })
    {
        g.setColour (db == 0.0f ? th.screenGrid.brighter (0.4f) : th.screenGrid);
        g.drawHorizontalLine (static_cast<int> (yOf (db)), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawText ((db > 0 ? "+" : "") + String (roundToInt (db)), Rectangle<float> (plot.getX() - 32.0f, yOf (db) - 6.0f, 28.0f, 12.0f), Justification::centredRight);
    }
    Path line, fill;
    const int n = static_cast<int> (responseDb.size());
    for (int i = 0; i < n; ++i)
    {
        const float x = plot.getX() + plot.getWidth() * i / (n - 1.0f);
        const float y = yOf (responseDb[static_cast<size_t> (i)]);
        if (i == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, yOf (0.0f)); }
        else line.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (plot.getRight(), yOf (0.0f));
    fill.closeSubPath();
    g.setColour (led.withAlpha (0.18f));
    g.fillPath (fill);
    g.setColour (led.withAlpha (0.3f));
    g.strokePath (line, PathStrokeType (5.0f));
    g.setColour (led);
    g.strokePath (line, PathStrokeType (1.8f));
    g.setColour (Colours::white.withAlpha (0.55f));
    g.setFont (mfont (9.5f, true));
    g.drawText (params.eqType == engine::StageType::EqPassive ? pl ("charakterystyka sieci RLC (model obwodu, mały poziom)")
                                                               : pl ("charakterystyka filtrów aktywnych (Q proporcjonalne)"),
                a.reduced (8.0f, 4.0f), Justification::topRight);
}

void ChainPage::drawCompPanel (Graphics& g, Rectangle<float> r)
{
    int compPos = -1;
    for (int i = 0; i < engine::kChainPositions; ++i) if (engine::isCompressorType (static_cast<engine::StageType> (stageTypes[i]))) compPos = i;
    const auto led = ledColour (proc.uiState, compPos >= 0 ? compPos : engine::PosProc1, th);
    panelFrame (g, r, th, "KOMPRESOR: " + plUpper (stageNamePl (params.compType)), led);
    auto h = grHistoryArea.toFloat();
    render::drawDisplayWindow (g, h, th, th.accent);
    g.setColour (th.screenGrid);
    for (float db : { 3.0f, 6.0f, 10.0f })
    {
        const float y = h.getY() + 4.0f + (h.getHeight() - 8.0f) * db / 20.0f;
        g.drawHorizontalLine (static_cast<int> (y), h.getX() + 4.0f, h.getRight() - 4.0f);
    }
    if (! grHistory.empty())
    {
        Path p, f;
        const size_t len = 240;
        for (size_t i = 0; i < grHistory.size(); ++i)
        {
            const float x = h.getRight() - 4.0f - (h.getWidth() - 8.0f) * (grHistory.size() - 1 - i) / (len - 1.0f);
            const float y = h.getY() + 4.0f + (h.getHeight() - 8.0f) * jlimit (0.0f, 1.0f, grHistory[i] / 20.0f);
            if (i == 0) { p.startNewSubPath (x, y); f.startNewSubPath (x, h.getY() + 4.0f); }
            else p.lineTo (x, y);
            f.lineTo (x, y);
        }
        f.lineTo (h.getRight() - 4.0f, h.getY() + 4.0f);
        f.closeSubPath();
        g.setColour (Colour (0xffff7a2a).withAlpha (0.25f));
        g.fillPath (f);
        g.setColour (Colour (0xffffb02e));
        g.strokePath (p, PathStrokeType (1.4f));
    }
    g.setColour (Colours::white.withAlpha (0.55f));
    g.setFont (mfont (9.5f, true));
    g.drawText (pl ("HISTORIA REDUKCJI (8 s, skala 0..20 dB)"), h.reduced (8.0f, 3.0f), Justification::bottomLeft);
}

void ChainPage::drawPowerPanel (Graphics& g, Rectangle<float> r)
{
    panelFrame (g, r, th, pl ("SIEĆ ZASILANIA"), ledColour (proc.uiState, DevicePanel::kSupplyIndex, th));
    auto a = r.reduced (12.0f).withTrimmedTop (22.0f);
    auto block = a.removeFromTop (250.0f);
    for (int k = 0; k < 3; ++k)
    {
        auto row = block.removeFromTop (64.0f).reduced (0.0f, 3.0f);
        render::drawDisplayWindow (g, row, th, th.accent);
        auto in = row.reduced (8.0f, 4.0f);
        const bool used = railUsed[k];
        const auto col = used ? knobRingColour (k * 4 + 1, th) : Colours::white.withAlpha (0.25f);
        g.setColour (used ? Colours::white.withAlpha (0.85f) : Colours::white.withAlpha (0.35f));
        g.setFont (mfont (10.0f, true));
        g.drawText (railNamePl (k), in.removeFromTop (13.0f), Justification::centredLeft);
        if (! used)
        {
            g.setFont (mfont (10.0f));
            g.drawText (pl ("nieużywana w tym torze"), in, Justification::centredLeft);
            continue;
        }
        auto top = in.removeFromTop (20.0f);
        g.setColour (col);
        g.setFont (mfont (17.0f, true));
        g.drawText (String (railV[k], railV[k] > 100.0f ? 1 : 2) + " V", top.removeFromLeft (100.0f), Justification::centredLeft);
        g.setColour (Colours::white.withAlpha (0.7f));
        g.setFont (mfont (10.0f, true));
        const float dev = (railV[k] / railNom[k] - 1.0f) * 100.0f;
        const float ripMv = railRipple[k] * 1000.0f;
        g.drawFittedText ((dev >= 0.0f ? "+" : "") + String (dev, 2) + pl (" %   tętn. ") + (ripMv < 10.0f ? String (ripMv, 2) : String (roundToInt (ripMv))) + " mV",
                          top.toNearestInt(), Justification::centredRight, 1, 0.7f);
        auto bar = in.removeFromTop (12.0f).reduced (0.0f, 2.0f);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (bar, 3.0f);
        const float frac = jlimit (0.0f, 1.0f, (railV[k] / railNom[k] - 0.85f) / 0.2f);
        g.setColour (col);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * frac), 3.0f);
        g.setColour (Colours::white.withAlpha (0.8f));
        const float nomX = bar.getX() + bar.getWidth() * 0.75f;   // nominal = 100 %
        g.drawVerticalLine (static_cast<int> (nomX), bar.getY() - 2.0f, bar.getBottom() + 2.0f);
    }
    block.removeFromTop (4.0f);
    g.setColour (th.text.withAlpha (0.9f));
    g.setFont (mfont (10.5f, true));
    g.drawFittedText (pl ("OBCIĄŻENIE TRANSF. SIECIOWEGO  ") + String (roundToInt (mainsLoad * 100.0f)) + pl (" % (spoczynek = 100 %)"),
                      block.removeFromTop (16.0f).toNearestInt(), Justification::centredLeft, 1, 0.7f);
    auto lb = block.removeFromTop (10.0f).reduced (0.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (lb, 3.0f);
    g.setColour (Colour (0xffffb02e));
    g.fillRoundedRectangle (lb.withWidth (lb.getWidth() * jlimit (0.0f, 1.0f, (mainsLoad - 0.9f) / 0.7f)), 3.0f);
    block.removeFromTop (6.0f);
    g.setColour (humDb > -190.0f ? Colour (0xffff5a1a) : th.text.withAlpha (0.7f));
    g.setFont (mfont (10.5f, true));
    g.drawText (humDb > -190.0f ? pl ("PRZYDŹWIĘK PĘTLI MASY  ") + String (humDb, 1) + " dBFS" : pl ("PRZYDŹWIĘK PĘTLI MASY  brak"),
                block.removeFromTop (16.0f), Justification::centredLeft);
}

} // namespace mateo::gui
