// M∞ Mateo Infinity Pro - MASZYNA POMIAROWA: MONITORING and REFERENCE MATCH
#include <algorithm>   // GCC 15: no longer included indirectly
#include "Pages.h"
#include "../PluginProcessor.h"
#include "../../Core/Monitor/TranslationPresets.h"
#include "../Settings.h"

#include <cmath>

namespace mateo::gui
{

using namespace juce;
namespace an = mateo::analysis;
namespace mon = mateo::monitor;

namespace
{
    const Colour kInfinityBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }

    String lufsText (double v, int decimals = 1)
    {
        if (v <= -69.95) return pl ("- - -");
        return String (v, decimals);
    }

    void styleToggle (ToggleButton& b, const Theme& th, Colour led)
    {
        b.setColour (ToggleButton::tickColourId, led);
        b.setColour (ToggleButton::textColourId, th.text);
    }

    // text lines on a display window
    void screenLines (Graphics& g, Rectangle<float> r, const StringArray& lines, Colour c, float size = 12.0f)
    {
        const float lh = size + 6.0f;
        for (const auto& l : lines)
        {
            render::drawGlowText (g, l, r.removeFromTop (lh), mfont (size, true), c, Justification::centredLeft, 0.45f);
        }
    }
}

//==============================================================================
MonitoringPage::MonitoringPage (MateoProcessor& p) : proc (p)
{
    analogBtn.setToggleState (proc.monitorState.analogInMonitor.load(), dontSendNotification);
    analogBtn.onClick = [this] { proc.monitorState.analogInMonitor = analogBtn.getToggleState(); repaint(); };
    analogBtn.setTooltip (pl ("W trybie MONITOR: brzmienie ANALOG MACHINE słychać w odsłuchu, ale nie trafia ono do eksportu."));
    addAndMakeVisible (analogBtn);

    const auto& specs = mon::translationPresets();
    for (int i = 0; i < 8; ++i)
    {
        auto& b = presetBtns[i];
        b.setButtonText (i == 0 ? pl ("WYŁĄCZONY") : pl (specs[static_cast<size_t> (i - 1)].name));
        b.setClickingTogglesState (true);
        b.setRadioGroupId (4711);
        b.onClick = [this, i] { if (presetBtns[i].getToggleState()) { proc.monitorState.translation = i; repaint(); } };
        addAndMakeVisible (b);
    }
    presetBtns[juce::jlimit (0, 7, proc.monitorState.translation.load())].setToggleState (true, dontSendNotification);

    // etap M5: room correction of this instance
    corrBtn.setToggleState (proc.monitorState.roomCorrection.load(), dontSendNotification);
    corrBtn.onClick = [this] { proc.monitorState.roomCorrection = corrBtn.getToggleState(); repaint(); };
    corrBtn.setTooltip (pl ("Korekcja pomieszczenia z profilu ACOUSTIC LAB. Słychać ją w MONITOR i w Standalone, nigdy w eksporcie."));
    addAndMakeVisible (corrBtn);
    compareBtn.onClick = [this] { proc.monitorState.correctionCompare = compareBtn.getToggleState(); repaint(); };
    compareBtn.setTooltip (pl ("Porównanie: ten sam sygnał bez korekcji, z wyrównaną głośnością."));
    addAndMakeVisible (compareBtn);
    profileBox.setTextWhenNothingSelected (pl ("wybierz profil korekcji"));
    profileBox.setTextWhenNoChoicesAvailable (pl ("brak profili - zmierz w ACOUSTIC LAB"));
    profileBox.onChange = [this]
    {
        const int id = profileBox.getSelectedId();
        if (id <= 0) return;
        if (id == 1) { proc.clearCorrectionProfile(); repaint(); return; }
        String err;
        proc.useCorrectionProfile (profileBox.getText(), err);
        repaint();
    };
    addAndMakeVisible (profileBox);
    fillProfiles();

    // etap M6: NAGRANIE / MIKS, phase mode, bass management
    for (auto* b : { &recBtn, &mixWorkBtn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (4713);
        addAndMakeVisible (*b);
    }
    recBtn.onClick = [this] { if (recBtn.getToggleState()) { proc.monitorState.mixingWork = false; repaint(); } };
    mixWorkBtn.onClick = [this] { if (mixWorkBtn.getToggleState()) { proc.monitorState.mixingWork = true; repaint(); } };
    recBtn.setTooltip (pl ("NAGRANIE: korekcja jako filtry minimalnofazowe, zero opóźnienia - do nagrań i grania na żywo."));
    mixWorkBtn.setTooltip (pl ("MIKS: ta sama korekcja jako filtry FIR (faza mieszana albo liniowa). Opóźnienie zgłaszane do DAW."));
    (proc.monitorState.mixingWork.load() ? mixWorkBtn : recBtn).setToggleState (true, dontSendNotification);
    phaseBox.onChange = [this] { proc.setPhaseMode (phaseBox.getSelectedId()); repaint(); };
    phaseBox.setTooltip (pl ("MIESZANA: poniżej 250 Hz minimalna faza (mody pomieszczenia bez przedzwonienia), wyżej liniowa. LINIOWA: cała korekcja bez przesunięcia fazy, większe opóźnienie."));
    addAndMakeVisible (phaseBox);
    bassBtn.setToggleState (proc.monitorState.bassManagement.load(), dontSendNotification);
    bassBtn.onClick = [this] { proc.monitorState.bassManagement = bassBtn.getToggleState(); repaint(); };
    bassBtn.setTooltip (pl ("Bas monitorów poniżej podziału trafia do subwoofera (kanał LFE szyny 3.1 lub większej, w Standalone wyjście SUB)."));
    addAndMakeVisible (bassBtn);
    for (int hz = 60; hz <= 120; hz += 10) xoverBox.addItem (String (hz) + " Hz", hz);
    xoverBox.setSelectedId (proc.monitorState.crossoverHz.load(), dontSendNotification);
    xoverBox.onChange = [this] { if (xoverBox.getSelectedId() > 0) proc.monitorState.crossoverHz = xoverBox.getSelectedId(); repaint(); };
    xoverBox.setTooltip (pl ("Częstotliwość podziału (Linkwitz-Riley 24 dB/okt.). Zgranie fazy z pomiaru jest policzone dla każdej."));
    addAndMakeVisible (xoverBox);
    lfeBtn.setToggleState (proc.monitorState.lfePlus10.load(), dontSendNotification);
    lfeBtn.onClick = [this] { proc.monitorState.lfePlus10 = lfeBtn.getToggleState(); repaint(); };
    lfeBtn.setTooltip (pl ("Kanał LFE miksu +10 dB (konwencja filmowa). W muzyce zwykle wyłączone."));
    addAndMakeVisible (lfeBtn);

    resetBtn.onClick = [this]
    {
        proc.chain().mixMeter().requestReset();
        proc.chain().outputMeter().requestReset();
    };
    resetBtn.setTooltip (pl ("Zeruje pomiar zintegrowany (I), LRA i maksymalny True Peak"));
    addAndMakeVisible (resetBtn);
    // etap M8: a listening profile in one click
    listenBox.setTextWhenNothingSelected (pl ("PROFIL ODSŁUCHU…"));
    listenBox.setTooltip (pl ("Cały odsłuch pod jedną nazwą (USTAWIENIA → PROFILE ODSŁUCHU). Tryb instancji się nie zmienia."));
    listenBox.onChange = [this]
    {
        const int id = listenBox.getSelectedId();
        if (! isPositiveAndBelow (id - 1, listenNames.size())) return;
        ListeningProfile prof;
        String err;
        if (ListeningProfiles::load (listenNames[id - 1], prof, err)) proc.applyListeningProfile (prof);
        listenShown.clear();
        repaint();
    };
    addAndMakeVisible (listenBox);
    fillListenBox();
}

void MonitoringPage::fillProfiles()
{
    const auto names = CorrectionProfiles::list();
    shownProfiles = names;
    shownName = proc.correctionProfileName();
    profileBox.clear (dontSendNotification);
    profileBox.addItem (pl ("(bez profilu)"), 1);
    int sel = 1;
    for (int i = 0; i < names.size(); ++i)
    {
        profileBox.addItem (names[i], i + 2);
        if (names[i] == proc.correctionProfileName()) sel = i + 2;
    }
    if (proc.correctionProfileName().isNotEmpty() && sel == 1)
    {
        profileBox.addItem (proc.correctionProfileName() + pl ("  (brak pliku)"), names.size() + 2);
        sel = names.size() + 2;
    }
    profileBox.setSelectedId (sel, dontSendNotification);
}

void MonitoringPage::themeChanged()
{
    styleToggle (analogBtn, th, kAmber);
    styleToggle (corrBtn, th, kInfinityBlue);
    styleToggle (compareBtn, th, kAmber);
    styleToggle (bassBtn, th, kInfinityBlue);
    styleToggle (lfeBtn, th, kAmber);
    // these two sit on a dark display window in every theme
    bassBtn.setColour (ToggleButton::textColourId, Colours::white.withAlpha (0.88f));
    lfeBtn.setColour (ToggleButton::textColourId, Colours::white.withAlpha (0.88f));
    for (auto& b : presetBtns) b.setColour (TextButton::buttonOnColourId, kInfinityBlue);
    recBtn.setColour (TextButton::buttonOnColourId, kGreen.darker (0.2f));
    mixWorkBtn.setColour (TextButton::buttonOnColourId, kInfinityBlue);
    resetBtn.setColour (TextButton::buttonOnColourId, th.accent2);
}

void MonitoringPage::refresh (engine::AnalogEngine&)
{
    // etap M8: the list of listening profiles and the one in use
    if (! listenBox.isPopupActive() && (listenShown != proc.listeningProfileName() || ++listenTick >= 90))
    {
        listenTick = 0;
        if (listenShown != proc.listeningProfileName() || ListeningProfiles::list().size() + static_cast<int> (ListeningProfiles::factory().size()) != listenNames.size())
            fillListenBox();
    }
    auto read = [] (an::LoudnessMeter& m)
    {
        LoudRead v;
        v.m = m.momentary(); v.s = m.shortTerm(); v.i = m.integrated(); v.lra = m.loudnessRange();
        v.tp = m.truePeakDb(); v.tpNow = m.truePeakRecentDb(); v.secs = m.measuredSeconds();
        return v;
    };
    mix = read (proc.chain().mixMeter());
    out = read (proc.chain().outputMeter());
    const int t = proc.monitorState.translation.load();
    if (t != shownPreset)
    {
        shownPreset = t;
        presetBtns[jlimit (0, 7, t)].setToggleState (true, dontSendNotification);
    }
    analogBtn.setToggleState (proc.monitorState.analogInMonitor.load(), dontSendNotification);
    corrBtn.setToggleState (proc.monitorState.roomCorrection.load(), dontSendNotification);
    compareBtn.setToggleState (proc.monitorState.correctionCompare.load(), dontSendNotification);
    // the profile folder is read again every two seconds (the Standalone program may have saved a new one)
    if (! profileBox.isPopupActive() && (proc.correctionProfileName() != shownName || (++profileTick >= 60 && CorrectionProfiles::list() != shownProfiles)))
        fillProfiles();
    if (profileTick >= 60) profileTick = 0;
    // etap M6 controls follow the state (another window, a restored project)
    const double fs = jmax (44100.0, proc.currentSampleRate());
    if (std::abs (fs - phaseBoxRate) > 0.5 || phaseBox.getNumItems() == 0)
    {
        phaseBoxRate = fs;
        phaseBox.clear (dontSendNotification);
        auto ms = [fs] (mon::PhaseMode m) { return String (roundToInt (1000.0 * mon::RoomCorrection::firLatencyFor (m, fs) / fs)); };
        phaseBox.addItem (pl ("FAZA MIESZANA  (") + ms (mon::PhaseMode::Mixed) + " ms)", 1);
        phaseBox.addItem (pl ("FAZA LINIOWA  (") + ms (mon::PhaseMode::Linear) + " ms)", 2);
    }
    if (! phaseBox.isPopupActive()) phaseBox.setSelectedId (proc.phaseMode() == 2 ? 2 : 1, dontSendNotification);
    (proc.monitorState.mixingWork.load() ? mixWorkBtn : recBtn).setToggleState (true, dontSendNotification);
    bassBtn.setToggleState (proc.monitorState.bassManagement.load(), dontSendNotification);
    lfeBtn.setToggleState (proc.monitorState.lfePlus10.load(), dontSendNotification);
    if (! xoverBox.isPopupActive()) xoverBox.setSelectedId (proc.monitorState.crossoverHz.load(), dontSendNotification);
    phaseBox.setEnabled (proc.monitorState.mixingWork.load());
    xoverBox.setEnabled (proc.monitorState.bassManagement.load());
    lfeBtn.setEnabled (proc.monitorState.bassManagement.load());
    if (proc.speakerRouting()) proc.refreshSpeakerRouting();      // Standalone: the device may have changed

    const bool listening = mon::InfinityChain::listeningAllowed (proc.chainSettings());
    compareBtn.setEnabled (proc.correctionProfile() != nullptr && proc.monitorState.roomCorrection.load());
    for (auto& b : presetBtns) b.setEnabled (listening);
    analogBtn.setEnabled (proc.monitorState.mode.load() == 1);
    repaint();
}

void MonitoringPage::fillListenBox()
{
    listenNames.clear();
    listenBox.clear (dontSendNotification);
    int id = 1;
    for (const auto& f : ListeningProfiles::factory()) { listenNames.add (f.name); listenBox.addItem (f.name, id++); }
    const auto user = ListeningProfiles::list();
    if (! user.isEmpty()) listenBox.addSeparator();
    for (const auto& n : user) { listenNames.add (n); listenBox.addItem (n, id++); }
    const int k = listenNames.indexOf (proc.listeningProfileName());
    listenBox.setSelectedId (k >= 0 ? k + 1 : 0, dontSendNotification);
    listenShown = proc.listeningProfileName();
}

void MonitoringPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 31 / 100);
    r.removeFromLeft (8);
    col2 = r.removeFromLeft (r.getWidth() * 50 / 100);
    r.removeFromLeft (8);
    col3 = r;

    auto a = col1.reduced (16, 30);
    stateArea = a.removeFromTop (124);
    a.removeFromTop (10);
    analogBtn.setBounds (a.removeFromTop (26));
    descArea = a.removeFromTop (44);
    a.removeFromTop (4);
    {
        auto x = a.removeFromTop (26);
        corrBtn.setBounds (x.removeFromLeft (x.getWidth() * 56 / 100));
        compareBtn.setBounds (x);
    }
    a.removeFromTop (4);
    profileBox.setBounds (a.removeFromTop (26));
    corrArea = a.removeFromTop (28);
    a.removeFromTop (4);
    infoArea = a.removeFromTop (126);
    a.removeFromTop (8);
    flowArea = a;

    auto b = col2.reduced (16, 30);
    auto grid = b.removeFromTop (84);
    const int bw = grid.getWidth() / 4;
    for (int i = 0; i < 8; ++i)
        presetBtns[i].setBounds (juce::Rectangle<int> (grid.getX() + (i % 4) * bw, grid.getY() + (i / 4) * 42, bw, 42).reduced (3));
    b.removeFromTop (8);
    // etap M6: the speakers panel at the bottom of the column
    spkArea = b.removeFromBottom (222);
    b.removeFromBottom (8);
    presetDesc = b.removeFromBottom (58);
    b.removeFromBottom (4);
    respArea = b;
    {
        auto in = spkArea.reduced (12, 8);
        in.removeFromTop (20);
        auto r1 = in.removeFromTop (28);
        modeLabel = r1.removeFromLeft (92);
        recBtn.setBounds (r1.removeFromLeft (104).reduced (2, 1));
        mixWorkBtn.setBounds (r1.removeFromLeft (104).reduced (2, 1));
        in.removeFromTop (5);
        auto r2 = in.removeFromTop (26);
        phaseLabel = r2.removeFromLeft (92);
        phaseBox.setBounds (r2.removeFromLeft (jmin (r2.getWidth(), 240)));
        in.removeFromTop (5);
        auto r3 = in.removeFromTop (26);
        bassBtn.setBounds (r3.removeFromLeft (150));
        xoverLabel = r3.removeFromLeft (54);
        xoverBox.setBounds (r3.removeFromLeft (80));
        r3.removeFromLeft (6);
        lfeBtn.setBounds (r3);
        in.removeFromTop (6);
        spkStatus = in;
    }

    auto c = col3.reduced (16, 30);
    {
        auto row = c.removeFromBottom (32);
        resetBtn.setBounds (row.removeFromRight (160).reduced (2));
        row.removeFromRight (6);
        listenBox.setBounds (row.reduced (2, 3));
    }
    c.removeFromBottom (6);
    mixArea = c.removeFromTop (c.getHeight() / 2 - 4);
    c.removeFromTop (8);
    outArea = c;
}

void MonitoringPage::drawResponse (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kInfinityBlue);
    auto plot = inner.reduced (40.0f, 26.0f).withTrimmedTop (18.0f).withTrimmedBottom (4.0f);
    const float lo = std::log (20.0f), hi = std::log (20000.0f);
    auto X = [&] (double hz) { return plot.getX() + plot.getWidth() * static_cast<float> ((std::log (hz) - lo) / (hi - lo)); };
    auto Y = [&] (double db) { return plot.getCentreY() - plot.getHeight() * 0.5f * static_cast<float> (jlimit (-24.0, 24.0, db) / 24.0); };
    g.setFont (mfont (9.5f, true));
    for (double db : { -24.0, -12.0, 0.0, 12.0, 24.0 })
    {
        g.setColour (th.screenGrid.withAlpha (db == 0.0 ? 1.0f : 0.6f));
        g.drawHorizontalLine (roundToInt (Y (db)), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText ((db > 0 ? "+" : "") + String (roundToInt (db)), Rectangle<float> (inner.getX() + 4.0f, Y (db) - 7.0f, 32.0f, 14.0f), Justification::centredRight);
    }
    for (double hz : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        g.setColour (th.screenGrid.withAlpha (0.6f));
        g.drawVerticalLine (roundToInt (X (hz)), plot.getY(), plot.getBottom());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (hz >= 1000.0 ? String (roundToInt (hz / 1000.0)) + "k" : String (roundToInt (hz)), Rectangle<float> (X (hz) - 18.0f, plot.getBottom() + 3.0f, 36.0f, 12.0f), Justification::centred);
    }
    const int t = proc.monitorState.translation.load();
    render::drawGlowText (g, pl ("CHARAKTERYSTYKA PRESETU (z wyrównaniem głośności)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (11.0f, true), kInfinityBlue, Justification::topLeft, 0.7f);
    if (t <= 0)
    {
        render::drawGlowText (g, pl ("preset wyłączony - odsłuch bez zmian"), plot, mfont (12.0f, true), kInfinityBlue, Justification::centred, 0.4f);
        return;
    }
    const auto& spec = mon::translationPresets()[static_cast<size_t> (t - 1)];
    const double fs = jmax (44100.0, proc.currentSampleRate());
    std::vector<dsp::BiquadCoeffs> f;
    for (const auto& s : spec.filters) f.push_back (dsp::rbj::design (s.type, s.hz, s.q, s.gainDb, fs));
    const double makeup = mon::translationMakeupDb (spec, fs);
    Path path;
    for (int i = 0; i <= 300; ++i)
    {
        const double hz = std::exp (lo + (hi - lo) * i / 300.0);
        double h = 1.0;
        for (const auto& c : f) h *= c.magnitudeSquared (hz, fs);
        const double db = 10.0 * std::log10 (std::max (h, 1e-12)) + makeup;
        const Point<float> pt (X (hz), Y (db));
        if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
    }
    g.setColour (kInfinityBlue.withAlpha (0.25f));
    g.strokePath (path, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (kInfinityBlue.brighter (0.3f));
    g.strokePath (path, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    String tag = (makeup >= 0.0 ? "+" : "") + String (makeup, 1) + pl (" dB wyrównania");
    if (spec.width <= 0.0) tag << "  |  MONO";
    else if (spec.width < 1.0) tag << pl ("  |  szerokość stereo ") << String (roundToInt (spec.width * 100.0)) << " %";
    render::drawGlowText (g, tag, inner.reduced (10.0f, 6.0f).withTrimmedTop (16.0f).withHeight (14.0f), mfont (11.0f, true), Colours::white, Justification::topLeft, 0.4f);
}

void MonitoringPage::drawFlow (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kInfinityBlue);
    render::drawGlowText (g, pl ("ŚCIEŻKA SYGNAŁU TEJ INSTANCJI (NA ŻYWO)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (11.0f, true), kInfinityBlue, Justification::topLeft, 0.7f);
    const auto s = proc.chainSettings();
    const bool listening = mon::InfinityChain::listeningAllowed (s);
    const bool analogOn = proc.chain().analogRunning.load();
    const bool refOn = proc.chain().referenceAudible.load();
    const int t = s.translation;
    const auto& rc = proc.chain().roomCorrection();
    const bool correctionOn = rc.running() || rc.comparing();
    String correctionState;
    if (proc.correctionProfile() == nullptr) correctionState = pl ("BRAK PROFILU");
    else if (! listening) correctionState = pl ("ZABLOKOWANA (MIX)");
    else if (rc.comparing()) correctionState = pl ("A/B: BEZ KOREKCJI");
    else if (rc.running()) correctionState = proc.correctionProfileName();
    else correctionState = pl ("WYŁĄCZONA");
    String bassState;
    if (! s.bassManagement && ! proc.monitorState.bassManagement.load()) bassState = pl ("WYŁĄCZONY");
    else if (! rc.bassRoutable()) bassState = pl ("SZYNA BEZ LFE");
    else if (proc.speakerRouting() && ! proc.subwooferRouted()) bassState = pl ("BRAK WYJŚCIA SUB");
    else if (! listening) bassState = pl ("ZABLOKOWANY (MIX)");
    else bassState = pl ("PODZIAŁ ") + String (proc.monitorState.crossoverHz.load()) + " Hz" + (rc.bassAligned() ? pl (" · ZGRANY") : String());
    if (rc.firRunning()) correctionState = pl ("MIKS · ") + correctionState;
    // etap M7: an instance on headphones has no speaker stage
    const auto& hp = proc.chain().headphoneStage();
    if (s.headphones)
    {
        bassState = pl ("SŁUCHAWKI: NIE DOTYCZY");
        correctionState = hp.roomRunning() ? pl ("WIRTUALNA REŻYSERKA") : (hp.eqRunning() ? pl ("KOREKCJA SŁUCHAWEK") : pl ("SŁUCHAWKI"));
        if (hp.roomRunning() && hp.eqRunning()) correctionState << pl (" + EQ");
    }
    struct Box { String name, state; bool active, future; };
    std::vector<Box> boxes {
        { pl ("WEJŚCIE"), ! proc.speakerRouting() ? proc.busLayoutName()
                                : (proc.programChoice().source == 1 ? pl ("DŹWIĘK WINDOWS")
                                                                    : pl ("WEJŚCIA ") + String (proc.programChoice().inputChannel + 1) + "/" + String (proc.programChoice().inputChannel + 2)),
          true, false },
        { "ANALOG MACHINE", analogOn ? pl ("PRACUJE") : pl ("POMINIĘTA"), analogOn, false },
        { pl ("MIKS / WZORZEC"), refOn ? pl ("SŁYCHAĆ WZORZEC") : pl ("SŁYCHAĆ MIKS"), refOn, false },
        { pl ("JAK ZABRZMI GDZIE INDZIEJ"), (listening && t > 0) ? pl (mon::translationPresets()[static_cast<size_t> (t - 1)].name) : pl ("WYŁĄCZONY"), listening && t > 0, false },
        { "BASS MANAGEMENT", bassState, rc.bassRunning(), false },
        { s.headphones ? pl ("SŁUCHAWKI") : pl ("KOREKCJA POMIESZCZENIA"), correctionState, s.headphones ? (hp.roomRunning() || hp.eqRunning()) : correctionOn, false },
        { pl ("WYJŚCIE"), s.mode == mon::ListenMode::Monitor ? (s.headphones ? pl ("SŁUCHAWKI") : pl ("ODSŁUCH")) : pl ("EKSPORT"), true, false } };
    if (proc.ambisonicBusOrder() > 0)
    {
        // etap M9: an Ambisonics bus has its own path (SPATIAL LAB); the stereo stages do not apply
        const auto o = proc.spatialOptions();
        const auto& st = proc.ambisonicStage();
        const int target = proc.spatialTargetNow();
        const bool audition = listening && proc.sceneAudition.load();
        const bool turned = o.yaw != 0.0 || o.pitch != 0.0 || o.roll != 0.0;
        const String fmt = o.format == 2 ? "FuMa" : (o.format == 1 ? "N3D" : "AmbiX");
        String dec = ! listening ? pl ("ZABLOKOWANY (MIX)") : (target == 1 ? pl ("SŁUCHAWKI (BINAURALNIE)")
                                                                           : (target == 0 && proc.plannedDecoder() != nullptr ? pl ("GŁOŚNIKI ") + String::fromUTF8 (proc.plannedDecoder()->layoutId.c_str()) : pl ("NIE GRA")));
        const bool eqOn = target == 1 && s.headphoneEq && proc.headphoneProfile() != nullptr;
        boxes = {
            { pl ("WEJŚCIE"), proc.busLayoutName(), true, false },
            { pl ("FORMAT SCENY"), audition ? String ("AmbiX") : (o.format == 0 ? String ("AmbiX") : fmt + String::fromUTF8 (" → AmbiX")), listening && o.format != 0 && ! audition, false },
            { pl ("SCENA TESTOWA"), audition ? pl ("ZAMIAST WEJŚCIA") : pl ("WYŁĄCZONA"), audition, false },
            { pl ("OBRÓT SCENY"), turned ? String (roundToInt (o.yaw)) + " / " + String (roundToInt (o.pitch)) + " / " + String (roundToInt (o.roll)) + String::fromUTF8 ("°") : pl ("BEZ OBROTU"), listening && turned, false },
            { pl ("DEKODER"), dec, st.running(), false },
            { pl ("KOREKCJA I OGRANICZNIK"), eqOn ? pl ("PROFIL SŁUCHAWEK + -0,2 dBFS") : pl ("OGRANICZNIK -0,2 dBFS"), st.running(), false },
            { pl ("WYJŚCIE"), s.mode == mon::ListenMode::Monitor ? (target == 1 ? pl ("L / P SŁUCHAWEK") : pl ("KANAŁY UKŁADU")) : pl ("EKSPORT BIT W BIT"), true, false } };
    }
    auto area = inner.reduced (16.0f, 10.0f).withTrimmedTop (18.0f);
    const int n = 7;
    const float gap = 7.0f, bh = jmin (32.0f, (area.getHeight() - gap * (n - 1)) / n);
    float y = area.getY();
    for (int i = 0; i < n; ++i)
    {
        const auto& b = boxes[static_cast<size_t> (i)];
        auto box = Rectangle<float> (area.getX(), y, area.getWidth(), bh);
        const Colour c = b.future ? Colours::white.withAlpha (0.25f) : (b.active ? kInfinityBlue : Colours::white.withAlpha (0.55f));
        g.setColour (c.withAlpha (b.active ? 0.14f : 0.05f));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (c.withAlpha (b.future ? 0.3f : 0.8f));
        if (b.future)
        {
            Path p;
            p.addRoundedRectangle (box, 5.0f);
            const float dashes[] = { 4.0f, 4.0f };
            PathStrokeType (1.0f).createDashedStroke (p, p, dashes, 2);
            g.fillPath (p);
        }
        else g.drawRoundedRectangle (box, 5.0f, 1.2f);
        render::drawLed (g, { box.getX() + 12.0f, box.getCentreY() }, 3.6f, kInfinityBlue, b.active ? 1.0f : 0.0f);
        render::drawGlowText (g, b.name, box.withTrimmedLeft (24.0f), mfont (11.5f, true), b.future ? c : Colours::white, Justification::centredLeft, 0.3f);
        render::drawGlowText (g, b.state, box.withTrimmedRight (10.0f), mfont (11.0f, true), c, Justification::centredRight, 0.5f);
        y += bh;
        if (i < n - 1)
        {
            const float cx = box.getCentreX();
            g.setColour (Colours::white.withAlpha (0.45f));
            g.drawLine (cx, y + 1.0f, cx, y + gap - 2.0f, 1.2f);
            Path a;
            a.addTriangle (cx - 3.5f, y + gap - 5.0f, cx + 3.5f, y + gap - 5.0f, cx, y + gap - 1.0f);
            g.fillPath (a);
        }
        y += gap;
    }
}

void MonitoringPage::drawLoudness (Graphics& g, Rectangle<float> r, const LoudRead& v, const String& title, const String& note, Colour c)
{
    auto inner = render::drawDisplayWindow (g, r, th, c);
    auto a = inner.reduced (14.0f, 8.0f);
    render::drawGlowText (g, title, a.removeFromTop (16.0f), mfont (12.0f, true), c, Justification::centredLeft, 0.8f);
    render::drawGlowText (g, note, a.removeFromTop (14.0f), mfont (10.0f, true), Colours::white.withAlpha (0.6f), Justification::centredLeft, 0.2f);
    a.removeFromTop (6.0f);

    // big numbers: integrated + true peak
    auto big = a.removeFromTop (52.0f);
    auto bi = big.removeFromLeft (big.getWidth() * 0.5f);
    render::drawGlowText (g, lufsText (v.i), bi.removeFromTop (34.0f), mfont (30.0f, true), Colours::white, Justification::centredLeft, 0.5f);
    render::drawGlowText (g, pl ("LUFS ZINTEGROWANA (I)"), bi, mfont (9.5f, true), c, Justification::centredLeft, 0.3f);
    const double ceiling = GlobalSettings::get().truePeakCeiling();
    const double target = GlobalSettings::get().loudnessTargetLufs();
    const Colour tpc = v.tp > ceiling ? kRed : (v.tp > ceiling - 2.0 ? kAmber : kGreen);
    render::drawGlowText (g, v.tp <= -99.0 ? String ("- - -") : String (v.tp, 1), big.removeFromTop (34.0f), mfont (30.0f, true), v.tp <= -99.0 ? Colours::white : tpc, Justification::centredLeft, 0.5f);
    render::drawGlowText (g, pl ("dBTP MAKS. (TRUE PEAK)"), big, mfont (9.5f, true), c, Justification::centredLeft, 0.3f);
    a.removeFromTop (6.0f);

    // M and S bars on a -60 .. 0 LUFS scale with R128 (-23) and streaming (-14) marks
    auto bar = [&] (Rectangle<float> row, const String& name, double val)
    {
        auto lab = row.removeFromLeft (26.0f);
        render::drawGlowText (g, name, lab, mfont (11.0f, true), c, Justification::centredLeft, 0.5f);
        auto num = row.removeFromRight (58.0f);
        render::drawGlowText (g, lufsText (val), num, mfont (12.0f, true), Colours::white, Justification::centredRight, 0.4f);
        auto track = row.reduced (4.0f, 4.0f);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (track, 2.0f);
        const float f = static_cast<float> (jlimit (0.0, 1.0, (val + 60.0) / 60.0));
        const int segs = 40;
        const float sw = track.getWidth() / segs;
        for (int k = 0; k < segs; ++k)
        {
            const float pos = (k + 0.5f) / segs;
            const double lv = -60.0 + 60.0 * pos;
            const Colour sc = lv > -9.0 ? kRed : (lv > -14.0 ? kAmber : kGreen);
            const bool lit = pos <= f;
            g.setColour (lit ? sc : sc.withAlpha (0.10f));
            g.fillRect (track.getX() + k * sw + 0.8f, track.getY() + 1.0f, sw - 1.6f, track.getHeight() - 2.0f);
        }
        // the loudness target chosen in USTAWIENIA: a bright mark
        const float xt = track.getX() + track.getWidth() * static_cast<float> ((jlimit (-60.0, 0.0, target) + 60.0) / 60.0);
        g.setColour (Colours::white.withAlpha (0.35f));
        g.fillRect (Rectangle<float> (xt - 2.5f, track.getY() - 4.0f, 5.0f, track.getHeight() + 8.0f));
        g.setColour (Colours::white);
        g.fillRect (Rectangle<float> (xt - 1.0f, track.getY() - 4.0f, 2.0f, track.getHeight() + 8.0f));
    };
    bar (a.removeFromTop (24.0f), "M", v.m);
    bar (a.removeFromTop (24.0f), "S", v.s);
    auto scale = a.removeFromTop (14.0f).withTrimmedLeft (30.0f).withTrimmedRight (62.0f);
    g.setFont (mfont (9.0f, true));
    g.setColour (Colours::white.withAlpha (0.55f));
    for (double mark : { -60.0, -45.0, -30.0, -15.0, 0.0 })
    {
        const float x = scale.getX() + scale.getWidth() * static_cast<float> ((mark + 60.0) / 60.0);
        if (std::abs (mark - target) < 3.5) continue;
        g.drawText (String (roundToInt (mark)), Rectangle<float> (x - 16.0f, scale.getY(), 32.0f, 12.0f), Justification::centred);
    }
    {
        const float x = scale.getX() + scale.getWidth() * static_cast<float> ((jlimit (-60.0, 0.0, target) + 60.0) / 60.0);
        g.setColour (Colours::white);
        g.drawText (pl ("CEL ") + String (target, target == std::round (target) ? 0 : 1), Rectangle<float> (x - 30.0f, scale.getY(), 60.0f, 12.0f), Justification::centred);
    }
    a.removeFromTop (4.0f);
    screenLines (g, a, { pl ("LRA (zakres głośności): ") + String (v.lra, 1) + pl (" LU    do celu: ") + (v.i > -69.0 ? String (target - v.i, 1) + " LU" : String ("- - -")),
                         pl ("True Peak teraz: ") + (v.tpNow <= -99.0 ? String ("- - -") : String (v.tpNow, 1) + " dBTP"),
                         pl ("zmierzono: ") + String (roundToInt (v.secs)) + pl (" s sygnału powyżej -70 LUFS") },
                 Colours::white.withAlpha (0.85f), 11.0f);
}

void MonitoringPage::drawSpeakers (Graphics& g, Rectangle<float> r)
{
    const auto s = proc.chainSettings();
    const auto& rc = proc.chain().roomCorrection();
    const bool listening = mon::InfinityChain::listeningAllowed (s);
    auto inner = render::drawDisplayWindow (g, r, th, kInfinityBlue);
    render::drawGlowText (g, pl ("GŁOŚNIKI: TRYB PRACY, FAZA, SUBWOOFER  (etap M6)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (11.0f, true), kInfinityBlue, Justification::topLeft, 0.7f);
    g.setFont (mfont (10.5f, true));
    g.setColour (Colours::white.withAlpha (0.75f));
    g.drawText (pl ("TRYB PRACY"), modeLabel.toFloat(), Justification::centredLeft);
    g.drawText (pl ("FAZA (MIKS)"), phaseLabel.toFloat(), Justification::centredLeft);
    g.drawText (pl ("PODZIAŁ"), xoverLabel.toFloat().withTrimmedLeft (4.0f), Justification::centredLeft);

    const double fs = jmax (1.0, proc.currentSampleRate());
    auto msTxt = [fs] (int samples) { return String (1000.0 * samples / fs, 1).replaceCharacter ('.', ',') + " ms"; };
    const auto* prof = proc.correctionProfile();
    StringArray ls;
    std::vector<Colour> cs;
    if (s.headphones)
    {
        // etap M7: this instance feeds headphones - the speaker stage is not in its path
        ls.add (pl ("Ta instancja gra na SŁUCHAWKACH: korekcja pomieszczenia, faza FIR i bass management nie działają."));
        cs.push_back (Colour (0xffffb02a));
        ls.add (pl ("Korekcja słuchawek i wirtualna reżyserka: zakładka HEADPHONE LAB."));
        cs.push_back (Colours::white.withAlpha (0.7f));
        auto a = spkStatus.toFloat();
        for (int i = 0; i < ls.size(); ++i)
        {
            g.setColour (cs[static_cast<size_t> (i)]);
            g.setFont (mfont (10.0f, true));
            g.drawFittedText (ls[i], a.removeFromTop (27.0f).toNearestInt(), Justification::topLeft, 2, 0.85f);
        }
        return;
    }
    // work mode
    if (! s.mixingWork)
    {
        ls.add (pl ("NAGRANIE: korekcja minimalnofazowa (filtry IIR), opóźnienie 0 ms - do nagrań i grania na żywo."));
        cs.push_back (kGreen);
    }
    else
    {
        const int fl = rc.firLatency();
        const String phase = proc.phaseMode() == 2 ? pl ("LINIOWA") : pl ("MIESZANA");
        if (prof == nullptr) { ls.add (pl ("MIKS · ") + phase + pl (": brak profilu korekcji - nic do opóźniania (0 ms).")); cs.push_back (Colours::white.withAlpha (0.7f)); }
        else if (! s.roomCorrection) { ls.add (pl ("MIKS · ") + phase + pl (": korekcja wyłączona - bez filtrów FIR i bez opóźnienia.")); cs.push_back (Colours::white.withAlpha (0.7f)); }
        else
        {
            ls.add (pl ("MIKS · ") + phase + pl (": filtry FIR, opóźnienie ") + msTxt (fl) + " (" + samplesPl (fl) + pl (") zgłoszone do DAW, dokładność ±")
                    + String (rc.firErrorDb(), 2).replaceCharacter ('.', ',') + " dB");
            cs.push_back (kInfinityBlue.brighter (0.4f));
        }
    }
    // bass management
    if (! proc.monitorState.bassManagement.load())
    {
        ls.add (pl ("Bass management wyłączony: monitory grają pełnym pasmem, SUB tylko kanał LFE miksu."));
        cs.push_back (Colours::white.withAlpha (0.7f));
    }
    else if (proc.speakerRouting() && ! proc.subwooferRouted())
    {
        ls.add (pl ("Standalone: SUB wyłączony w ACOUSTIC LAB albo jego wyjście nie jest aktywne w urządzeniu - bas zostaje w monitorach."));
        cs.push_back (Colour (0xffffb02a));
    }
    else if (! rc.bassRoutable())
    {
        ls.add (pl ("Szyna bez kanału LFE (") + proc.busLayoutName() + pl ("): w Cubase wstaw wtyczkę na wyjście odsłuchu 3.1 lub większe (Control Room)."));
        cs.push_back (Colour (0xffffb02a));
    }
    else if (! listening)
    {
        ls.add (pl ("Bass management zablokowany w MIX - działa w MONITOR i w Standalone."));
        cs.push_back (Colour (0xffffb02a));
    }
    else
    {
        ls.add (pl ("Podział ") + String (proc.monitorState.crossoverHz.load()) + pl (" Hz (Linkwitz-Riley 24 dB/okt.): monitory górą, suma basu do SUB")
                + (proc.monitorState.lfePlus10.load() ? pl (", LFE +10 dB") : String()) + ".");
        cs.push_back (kInfinityBlue.brighter (0.4f));
        if (rc.bassAligned() && prof != nullptr)
        {
            const int mode = rc.firRunning() ? proc.phaseMode() : 0;
            const auto* a = prof->alignmentFor (static_cast<double> (proc.monitorState.crossoverHz.load()), mode);
            String t = pl ("Zgranie z pomiaru: monitory +") + String (rc.bassMainsDelayMs(), 2).replaceCharacter ('.', ',') + pl (" ms, SUB +")
                       + String (rc.bassSubDelayMs(), 2).replaceCharacter ('.', ',') + pl (" ms, biegunowość ") + (rc.bassInverted() ? pl ("ODWRÓCONA") : pl ("normalna"));
            if (a != nullptr) t << pl ("; strata sumy na podziale ") << String (a->lossBeforeDb, 1).replaceCharacter ('.', ',') << String::fromUTF8 (" → ") << String (a->lossAfterDb, 1).replaceCharacter ('.', ',') << " dB";
            ls.add (t);
            cs.push_back (kGreen);
        }
        else
        {
            ls.add (prof == nullptr || ! s.roomCorrection ? pl ("Bez zgrania fazy: zgranie z pomiaru działa razem z korekcją pomieszczenia.")
                                                         : pl ("Profil bez zgrania subwoofera - oblicz korekcję ponownie w ACOUSTIC LAB (wersja 3.4)."));
            cs.push_back (Colours::white.withAlpha (0.7f));
        }
    }
    auto a = spkStatus.toFloat();
    const float lh = jmin (27.0f, a.getHeight() / jmax (1, ls.size()));
    for (int i = 0; i < ls.size(); ++i)
    {
        g.setColour (cs[static_cast<size_t> (i)]);
        g.setFont (mfont (10.0f, true));
        g.drawFittedText (ls[i], a.removeFromTop (lh).toNearestInt(), Justification::topLeft, 2, 0.85f);
    }
}

void MonitoringPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("TRYB PRACY I ODSŁUCH"), kAmber, 81);
    plate (g, col2, th, pl ("JAK ZABRZMI GDZIE INDZIEJ"), kInfinityBlue, 83);
    plate (g, col3, th, pl ("GŁOŚNOŚĆ  ITU-R BS.1770 / EBU R128"), kGreen, 85);

    const auto s = proc.chainSettings();
    const bool monitorMode = s.mode == mon::ListenMode::Monitor;
    const bool analogOn = proc.chain().analogRunning.load();
    const Colour mc = monitorMode ? kInfinityBlue : kAmber;

    // mode display
    auto inner = render::drawDisplayWindow (g, stateArea.toFloat(), th, mc);
    auto a = inner.reduced (14.0f, 10.0f);
    render::drawGlowText (g, pl ("TRYB TEJ INSTANCJI"), a.removeFromTop (14.0f), mfont (10.5f, true), mc, Justification::centredLeft, 0.6f);
    render::drawGlowText (g, monitorMode ? "MONITOR" : "MIX", a.removeFromTop (44.0f), mfont (38.0f, true), mc, Justification::centredLeft, 1.0f);
    screenLines (g, a, monitorMode
                     ? StringArray { pl ("tylko odsłuch (Control Room)"), pl ("nic z tej instancji nie trafia do eksportu") }
                     : StringArray { pl ("brzmienie ANALOG MACHINE trafia do eksportu"), pl ("funkcje odsłuchowe są zablokowane") },
                 Colours::white.withAlpha (0.85f), 11.5f);

    const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
    g.setColour (darkPlate ? th.text.withAlpha (0.8f) : th.text.withAlpha (0.85f));
    g.setFont (mfont (11.5f));
    g.drawFittedText (monitorMode
                          ? pl ("Włączony: słyszysz brzmienie ANALOG MACHINE także w odsłuchu. Nie trafia ono do eksportu, a nagłówek świeci ostrzeżeniem.")
                          : pl ("Dostępne tylko w trybie MONITOR. W MIX analog zawsze pracuje i trafia do eksportu."),
                      descArea.reduced (4, 0), Justification::topLeft, 3, 0.85f);

    // room correction status (etap M5)
    {
        String txt;
        Colour c = darkPlate ? th.text.withAlpha (0.8f) : th.text.withAlpha (0.85f);
        const auto* prof = proc.correctionProfile();
        const auto& rc = proc.chain().roomCorrection();
        if (proc.correctionProfileError().isNotEmpty()) { txt = proc.correctionProfileError(); c = Colour (0xffff4a3a); }
        else if (prof == nullptr) txt = pl ("Profil powstaje w ACOUSTIC LAB → KOREKCJA (Standalone). Każda instancja może go wczytać.");
        else
        {
            txt = pl ("cel: ") + String::fromUTF8 (prof->target.c_str()) + pl ("  |  ") + String::fromUTF8 (prof->created.c_str())
                  + pl ("  |  kanały: ") + String (rc.correctedChannels()) + pl (" z ") + String (static_cast<int> (prof->channels.size()));
            if (rc.correctedChannels() < static_cast<int> (prof->channels.size())) txt << pl (" (SUB wymaga szyny z LFE)");
            if (! mon::InfinityChain::listeningAllowed (s)) { txt << pl ("  |  w MIX nieaktywna"); c = Colour (0xffffb02a); }
            if (rc.limiterDb() > 0.1) { txt << pl ("  |  ogranicznik ochronny: -") << String (rc.limiterDb(), 1).replaceCharacter ('.', ',') << " dB"; c = Colour (0xffff4a3a); }
        }
        g.setColour (c);
        g.setFont (mfont (10.0f));
        g.drawFittedText (txt, corrArea.reduced (4, 2), Justification::topLeft, 2, 0.8f);
    }

    // info window
    auto info = render::drawDisplayWindow (g, infoArea.toFloat(), th, th.accent2);
    const int lat = proc.chain().totalLatency (proc.engine(), s);
    const double ms = 1000.0 * lat / jmax (1.0, proc.currentSampleRate());
    screenLines (g, info.reduced (14.0f, 10.0f),
                 { pl ("ANALOG MACHINE: ") + (analogOn ? pl ("PRACUJE") : pl ("WYŁĄCZONA")) + pl ("   |   TRYB PRACY: ") + (s.mixingWork ? "MIKS" : "NAGRANIE"),
                   pl ("opóźnienie zgłaszane do DAW: ") + samplesPl (lat) + " (" + String (ms, 1).replaceCharacter ('.', ',') + " ms)",
                   pl ("układ kanałów: ") + proc.busLayoutName(),
                   pl ("częstotliwość: ") + String (roundToInt (proc.currentSampleRate())) + " Hz",
                   pl ("eksport offline: funkcje odsłuchowe wyłączone"),
                   proc.isStandaloneApp() ? pl ("Standalone: zawsze kontekst odsłuchu") : pl ("wtyczka VST3: tryb wybierasz w nagłówku") },
                 th.accent2, 10.0f);

    drawFlow (g, flowArea.toFloat());

    // presets
    drawResponse (g, respArea.toFloat());
    auto desc = presetDesc;
    g.setColour (th.text.withAlpha (0.9f));
    g.setFont (mfont (11.0f));
    const int t = proc.monitorState.translation.load();
    String d = t > 0 ? pl (mon::translationPresets()[static_cast<size_t> (t - 1)].description)
                     : pl ("Wybierz urządzenie, żeby usłyszeć, jak miks zabrzmi poza studiem.");
    d << "\n" << pl ("Ogólne krzywe (nie pomiar konkretnego modelu), dopasowane głośnością na szumie różowym. ");
    d << (mon::InfinityChain::listeningAllowed (s) ? pl ("Działają w tej instancji.") : pl ("Zablokowane w trybie MIX - działają w MONITOR i w Standalone."));
    g.drawFittedText (d, desc, Justification::topLeft, 4, 0.85f);
    drawSpeakers (g, spkArea.toFloat());

    // loudness
    drawLoudness (g, mixArea.toFloat(), mix, pl ("MIKS (to, co trafia do eksportu)"), pl ("pomiar po ANALOG MACHINE, przed odsłuchem"), kGreen);
    drawLoudness (g, outArea.toFloat(), out, pl ("WYJŚCIE (to, co słyszysz)"), pl ("po porównaniu z wzorcem i presecie"), kInfinityBlue);
}

//==============================================================================
ReferencePage::ReferencePage (MateoProcessor& p) : proc (p)
{
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Wczytaj utwór wzorcowy"), File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile()) proc.loadReference (f);
        });
    };
    clearBtn.onClick = [this] { proc.clearReference(); shownTrack = nullptr; overMin.clear(); overMax.clear(); repaint(); };
    for (auto* b : { &mixBtn, &refBtn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (4712);
    }
    mixBtn.onClick = [this] { if (mixBtn.getToggleState()) proc.monitorState.listenReference = false; };
    refBtn.onClick = [this] { if (refBtn.getToggleState()) proc.monitorState.listenReference = true; };
    mixBtn.setToggleState (true, dontSendNotification);
    mixBtn.setTooltip (pl ("Słuchasz miksu"));
    refBtn.setTooltip (pl ("Słuchasz wzorca, wyrównanego do głośności miksu (płynne przejście 20 ms)"));

    auto& rp = proc.chain().reference();
    matchBtn.setToggleState (rp.levelMatch.load(), dontSendNotification);
    matchBtn.onClick = [this] { proc.chain().reference().levelMatch = matchBtn.getToggleState(); };
    syncBtn.setToggleState (rp.syncToHost.load(), dontSendNotification);
    syncBtn.onClick = [this] { proc.chain().reference().syncToHost = syncBtn.getToggleState(); };
    syncBtn.setTooltip (pl ("Pozycja wzorca = pozycja projektu w DAW (np. gdy wzorcem jest poprzednia wersja tego samego utworu)"));
    loopBtn.onClick = [this]
    {
        const auto& r = proc.chain().reference();
        double a = r.loopFrom(), b = r.loopTo();
        if (b - a < 0.2 && shownTrack != nullptr) { a = 0.0; b = shownTrack->seconds(); }
        proc.setReferenceLoop (loopBtn.getToggleState(), a, b);
    };
    loopBtn.setTooltip (pl ("Przeciągnij po przebiegu, żeby zaznaczyć pętlę; kliknięcie przewija"));
    offset.setRange (-12.0, 12.0, 0.1);
    offset.setValue (rp.manualOffsetDb.load(), dontSendNotification);
    offset.setTextValueSuffix (" dB");
    offset.setTextBoxStyle (Slider::TextBoxRight, false, 70, 22);
    offset.onValueChange = [this] { proc.chain().reference().manualOffsetDb = offset.getValue(); };
    offsetLabel.setText (pl ("KOREKTA POZIOMU WZORCA"), dontSendNotification);

    for (auto* c : std::initializer_list<Component*> { &loadBtn, &clearBtn, &mixBtn, &refBtn, &resetSpecBtn, &matchBtn, &syncBtn, &loopBtn, &offset, &offsetLabel, &bar })
        addAndMakeVisible (c);
    resetSpecBtn.onClick = [this] { mixSpec.reset(); };
    offset.sendLookAndFeelChange();
}

void ReferencePage::themeChanged()
{
    for (auto* t : { &matchBtn, &syncBtn, &loopBtn }) styleToggle (*t, th, kInfinityBlue);
    mixBtn.setColour (TextButton::buttonOnColourId, kGreen);
    refBtn.setColour (TextButton::buttonOnColourId, kInfinityBlue);
    offsetLabel.setFont (mfont (11.0f, true));
    offsetLabel.setColour (Label::textColourId, th.text);
}

void ReferencePage::updateOverview()
{
    const auto* t = proc.chain().reference().uiTrack();
    if (t == shownTrack) return;
    shownTrack = t;
    overMin.clear();
    overMax.clear();
    if (t == nullptr || t->l.empty()) return;
    const int cols = 900;
    overMin.assign (cols, 0.0f);
    overMax.assign (cols, 0.0f);
    const size_t n = t->l.size();
    for (int c = 0; c < cols; ++c)
    {
        const size_t a = n * static_cast<size_t> (c) / cols, b = std::max (a + 1, n * static_cast<size_t> (c + 1) / cols);
        float lo = 0.0f, hi = 0.0f;
        for (size_t i = a; i < b && i < n; i += 4)
        {
            const float m = 0.5f * (t->l[i] + t->r[i]);
            lo = std::min (lo, m);
            hi = std::max (hi, m);
        }
        overMin[static_cast<size_t> (c)] = lo;
        overMax[static_cast<size_t> (c)] = hi;
    }
    loopBtn.setToggleState (false, dontSendNotification);
}

void ReferencePage::refresh (engine::AnalogEngine&)
{
    updateOverview();
    progress = proc.referenceBusy() ? proc.referenceProgress() : (shownTrack != nullptr ? 1.0 : 0.0);
    bar.setVisible (proc.referenceBusy());
    status = proc.referenceStatus();
    const bool allowed = mon::InfinityChain::listeningAllowed (proc.chainSettings());
    refBtn.setEnabled (allowed && shownTrack != nullptr);
    if (! allowed && proc.monitorState.listenReference.load()) proc.monitorState.listenReference = false;
    const bool listening = proc.monitorState.listenReference.load();
    if (refBtn.getToggleState() != listening)
        (listening ? refBtn : mixBtn).setToggleState (true, dontSendNotification);
    loopBtn.setToggleState (proc.chain().reference().loopEnabled(), dontSendNotification);

    // long-term spectrum of the mix (6 frames per second)
    if (specFs != proc.currentSampleRate()) { specFs = proc.currentSampleRate(); mixSpec.prepare (specFs > 0.0 ? specFs : 48000.0); }
    if (++frameTick >= 5)
    {
        frameTick = 0;
        proc.chain().mixMid.readLatest (frame.data(), analysis::SpectrumAverager::kFft);
        double e = 0.0;
        for (float v : frame) e += static_cast<double> (v) * v;
        if (e / frame.size() > 1e-10) mixSpec.addFrame (frame.data());
    }
    repaint();
}

void ReferencePage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    top = r.removeFromTop (r.getHeight() * 44 / 100);
    r.removeFromTop (8);
    loudArea = r.removeFromLeft (r.getWidth() * 30 / 100);
    r.removeFromLeft (8);
    widthArea = r.removeFromRight (r.getWidth() * 30 / 100);
    r.removeFromRight (8);
    specArea = r;

    auto a = top.reduced (16, 30);
    ctrlArea = a.removeFromLeft (360);
    auto c = ctrlArea;
    auto row = c.removeFromTop (34);
    loadBtn.setBounds (row.removeFromLeft (220).reduced (2));
    clearBtn.setBounds (row.removeFromLeft (90).reduced (2));
    c.removeFromTop (6);
    row = c.removeFromTop (54);
    mixBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (3));
    refBtn.setBounds (row.reduced (3));
    c.removeFromTop (8);
    matchBtn.setBounds (c.removeFromTop (26));
    syncBtn.setBounds (c.removeFromTop (26));
    loopBtn.setBounds (c.removeFromTop (26));
    c.removeFromTop (6);
    offsetLabel.setBounds (c.removeFromTop (18));
    offset.setBounds (c.removeFromTop (26));
    c.removeFromTop (6);
    bar.setBounds (c.removeFromTop (20));
    a.removeFromLeft (12);
    waveArea = a;
    resetSpecBtn.setBounds (specArea.reduced (16, 30).removeFromBottom (28).removeFromRight (190).reduced (2));
}

double ReferencePage::xToSeconds (float x) const
{
    if (shownTrack == nullptr) return 0.0;
    const auto inner = waveArea.toFloat().reduced (12.0f, 30.0f);
    return jlimit (0.0, shownTrack->seconds(), shownTrack->seconds() * static_cast<double> ((x - inner.getX()) / inner.getWidth()));
}

float ReferencePage::secondsToX (double s) const
{
    const auto inner = waveArea.toFloat().reduced (12.0f, 30.0f);
    if (shownTrack == nullptr || shownTrack->seconds() <= 0.0) return inner.getX();
    return inner.getX() + inner.getWidth() * static_cast<float> (s / shownTrack->seconds());
}

void ReferencePage::mouseDown (const MouseEvent& e)
{
    dragging = false;
    dragX0 = waveArea.contains (e.getPosition()) && shownTrack != nullptr ? static_cast<float> (e.x) : -1.0f;
}

void ReferencePage::mouseDrag (const MouseEvent& e)
{
    if (dragX0 < 0.0f || std::abs (e.x - dragX0) < 4.0f) return;
    dragging = true;
    proc.setReferenceLoop (true, xToSeconds (std::min (dragX0, static_cast<float> (e.x))), xToSeconds (std::max (dragX0, static_cast<float> (e.x))));
    repaint();
}

void ReferencePage::mouseUp (const MouseEvent& e)
{
    if (dragX0 >= 0.0f && ! dragging) proc.chain().reference().seek (xToSeconds (static_cast<float> (e.x)));
    dragX0 = -1.0f;
    dragging = false;
}

void ReferencePage::paint (Graphics& g)
{
    plate (g, top, th, pl ("REFERENCE MATCH  -  PORÓWNANIE Z UTWOREM WZORCOWYM"), kInfinityBlue, 91);
    plate (g, loudArea, th, pl ("GŁOŚNOŚĆ: MIKS / WZORZEC"), kGreen, 93);
    plate (g, specArea, th, pl ("WIDMO DŁUGOTERMINOWE (1/6 OKTAWY)"), kInfinityBlue, 95);
    plate (g, widthArea, th, pl ("SZEROKOŚĆ STEREO"), kAmber, 97);

    const auto* t = shownTrack;
    const auto& rp = proc.chain().reference();
    const auto settings = proc.chainSettings();
    const bool allowed = mon::InfinityChain::listeningAllowed (settings);

    // status under the controls
    const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
    g.setColour (darkPlate ? th.text.withAlpha (0.85f) : th.text);
    g.setFont (mfont (11.0f));
    auto st = ctrlArea.withTop (bar.getBottom() + 4);
    String s2 = status.isNotEmpty() ? status : pl ("Wczytaj utwór wzorcowy (WAV, AIFF, FLAC, OGG, MP3).");
    if (! allowed) s2 << "\n" << pl ("Odsłuch wzorca jest zablokowany w trybie MIX (żeby wzorzec nie trafił do eksportu). Przełącz instancję na MONITOR.");
    g.drawFittedText (s2, st, Justification::topLeft, 4);

    // waveform overview
    auto inner = render::drawDisplayWindow (g, waveArea.toFloat(), th, kInfinityBlue);
    auto w = waveArea.toFloat().reduced (12.0f, 30.0f);
    render::drawGlowText (g, t != nullptr ? pl (t->name.c_str()) : pl ("brak wzorca"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (11.0f, true), kInfinityBlue, Justification::topLeft, 0.7f);
    if (t != nullptr && ! overMin.empty())
    {
        if (rp.loopEnabled())
        {
            const float x0 = secondsToX (rp.loopFrom()), x1 = secondsToX (rp.loopTo());
            g.setColour (kAmber.withAlpha (0.16f));
            g.fillRect (Rectangle<float> (x0, w.getY(), x1 - x0, w.getHeight()));
            g.setColour (kAmber);
            g.drawVerticalLine (roundToInt (x0), w.getY(), w.getBottom());
            g.drawVerticalLine (roundToInt (x1), w.getY(), w.getBottom());
        }
        float peak = 1e-6f;
        for (size_t i = 0; i < overMax.size(); ++i) peak = std::max ({ peak, overMax[i], -overMin[i] });
        const float cols = static_cast<float> (overMin.size());
        g.setColour (kInfinityBlue.withAlpha (0.85f));
        for (size_t i = 0; i < overMin.size(); ++i)
        {
            const float x = w.getX() + w.getWidth() * static_cast<float> (i) / cols;
            const float y0 = w.getCentreY() - overMax[i] / peak * w.getHeight() * 0.47f;
            const float y1 = w.getCentreY() - overMin[i] / peak * w.getHeight() * 0.47f;
            g.drawVerticalLine (roundToInt (x), y0, std::max (y0 + 1.0f, y1));
        }
        const float px = secondsToX (rp.positionSeconds());
        g.setColour (Colours::white);
        g.drawVerticalLine (roundToInt (px), w.getY() - 4.0f, w.getBottom() + 4.0f);
        auto foot = inner.reduced (10.0f, 4.0f).removeFromBottom (14.0f);
        auto tsec = [] (double s) { const int m = static_cast<int> (s / 60.0); const double r = s - 60.0 * m; return String (m) + ":" + String (r, 1).paddedLeft ('0', 4); };
        render::drawGlowText (g, tsec (rp.positionSeconds()) + " / " + tsec (t->seconds()), foot, mfont (10.5f, true), Colours::white, Justification::centredLeft, 0.3f);
        String right = rp.loopEnabled() ? pl ("pętla ") + tsec (rp.loopFrom()) + " - " + tsec (rp.loopTo()) : pl ("przeciągnij, żeby zaznaczyć pętlę");
        render::drawGlowText (g, right, foot, mfont (10.5f, true), kAmber, Justification::centredRight, 0.3f);
    }
    else
    {
        render::drawGlowText (g, pl ("tu pojawi się przebieg wzorca"), w, mfont (12.0f, true), kInfinityBlue, Justification::centred, 0.4f);
    }

    // loudness comparison table
    {
        auto li = render::drawDisplayWindow (g, loudArea.reduced (16, 30).toFloat(), th, kGreen);
        auto a = li.reduced (12.0f, 10.0f);
        auto& mm = proc.chain().mixMeter();
        const double mixI = mm.measuredSeconds() >= 3.0 ? mm.integrated() : mm.shortTerm();
        auto row = [&] (const String& name, const String& m, const String& r, Colour c)
        {
            auto rr = a.removeFromTop (24.0f);
            render::drawGlowText (g, name, rr.removeFromLeft (rr.getWidth() * 0.42f), mfont (11.0f, true), c, Justification::centredLeft, 0.4f);
            render::drawGlowText (g, m, rr.removeFromLeft (rr.getWidth() * 0.5f), mfont (13.0f, true), Colours::white, Justification::centredRight, 0.4f);
            render::drawGlowText (g, r, rr, mfont (13.0f, true), Colours::white, Justification::centredRight, 0.4f);
        };
        row ("", "MIKS", "WZORZEC", kGreen);
        row ("LUFS (I)", lufsText (mixI), t != nullptr ? lufsText (rp.referenceLoudness()) : String ("- - -"), kGreen);
        row ("LRA [LU]", String (mm.loudnessRange(), 1), t != nullptr ? String (t->lra, 1) : String ("- - -"), kGreen);
        row ("TRUE PEAK [dBTP]", mm.truePeakDb() <= -99.0 ? String ("- - -") : String (mm.truePeakDb(), 1), t != nullptr ? String (t->truePeakDb, 1) : String ("- - -"), kGreen);
        a.removeFromTop (10.0f);
        const String gain = t != nullptr ? ((rp.appliedGainDb() >= 0.0 ? "+" : "") + String (rp.appliedGainDb(), 1) + " dB") : String ("- - -");
        screenLines (g, a, { pl ("wzmocnienie wzorca: ") + gain,
                             rp.levelMatch.load() ? pl ("dopasowanie do LUFS miksu: WŁ.") : pl ("dopasowanie do LUFS miksu: WYŁ."),
                             proc.chain().referenceAudible.load() ? pl ("SŁYCHAĆ: WZORZEC") : pl ("SŁYCHAĆ: MIKS") },
                     proc.chain().referenceAudible.load() ? kInfinityBlue : kGreen, 11.5f);
    }

    // spectra
    {
        auto si = render::drawDisplayWindow (g, specArea.reduced (16, 30).withTrimmedBottom (34).toFloat(), th, kInfinityBlue);
        auto plot = si.reduced (38.0f, 22.0f).withTrimmedBottom (6.0f);
        const auto& centres = an::compareBandCentres();
        const float lo = std::log (20.0f), hi = std::log (20000.0f);
        auto X = [&] (double hz) { return plot.getX() + plot.getWidth() * static_cast<float> ((std::log (hz) - lo) / (hi - lo)); };
        auto Y = [&] (double db) { return plot.getCentreY() - plot.getHeight() * 0.5f * static_cast<float> (jlimit (-30.0, 30.0, db) / 30.0); };
        g.setFont (mfont (9.5f, true));
        for (double db : { -30.0, -15.0, 0.0, 15.0, 30.0 })
        {
            g.setColour (th.screenGrid.withAlpha (db == 0.0 ? 1.0f : 0.6f));
            g.drawHorizontalLine (roundToInt (Y (db)), plot.getX(), plot.getRight());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText ((db > 0 ? "+" : "") + String (roundToInt (db)), Rectangle<float> (si.getX() + 2.0f, Y (db) - 7.0f, 32.0f, 14.0f), Justification::centredRight);
        }
        for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (th.screenGrid.withAlpha (0.6f));
            g.drawVerticalLine (roundToInt (X (hz)), plot.getY(), plot.getBottom());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (hz >= 1000.0 ? String (roundToInt (hz / 1000.0)) + "k" : String (roundToInt (hz)), Rectangle<float> (X (hz) - 18.0f, plot.getBottom() + 3.0f, 36.0f, 12.0f), Justification::centred);
        }
        // curves normalised to their mean level between 100 Hz and 10 kHz (the shape is compared, not the level)
        auto normalised = [&] (const std::vector<double>& v)
        {
            std::vector<double> o (v);
            double s = 0.0;
            int n = 0;
            for (size_t k = 0; k < v.size() && k < centres.size(); ++k)
                if (centres[k] >= 100.0 && centres[k] <= 10000.0 && v[k] > -190.0) { s += v[k]; ++n; }
            const double mean = n > 0 ? s / n : 0.0;
            for (auto& x : o) x = x > -190.0 ? x - mean : -200.0;
            return o;
        };
        auto curve = [&] (const std::vector<double>& v, Colour c, float width)
        {
            Path p;
            bool started = false;
            for (size_t k = 0; k < v.size() && k < centres.size(); ++k)
            {
                if (v[k] < -190.0) continue;
                const Point<float> pt (X (centres[k]), Y (v[k]));
                if (! started) { p.startNewSubPath (pt); started = true; } else p.lineTo (pt);
            }
            g.setColour (c.withAlpha (0.22f));
            g.strokePath (p, PathStrokeType (width + 4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (c);
            g.strokePath (p, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
        };
        const auto mixDb = mixSpec.frames() > 0 ? normalised (mixSpec.bandsDb()) : std::vector<double>();
        const auto refDb = t != nullptr ? normalised (t->spectrumDb) : std::vector<double>();
        if (! mixDb.empty() && ! refDb.empty())
        {
            std::vector<double> diff (mixDb.size(), -200.0);
            for (size_t k = 0; k < diff.size() && k < refDb.size(); ++k)
                if (mixDb[k] > -190.0 && refDb[k] > -190.0) diff[k] = mixDb[k] - refDb[k];
            curve (diff, kAmber, 1.5f);
        }
        if (! refDb.empty()) curve (refDb, kInfinityBlue, 2.0f);
        if (! mixDb.empty()) curve (mixDb, kGreen, 2.0f);
        auto key = si.reduced (10.0f, 5.0f).withHeight (14.0f);
        render::drawGlowText (g, pl ("MIKS"), key.removeFromLeft (50.0f), mfont (10.5f, true), kGreen, Justification::centredLeft, 0.6f);
        render::drawGlowText (g, pl ("WZORZEC"), key.removeFromLeft (76.0f), mfont (10.5f, true), kInfinityBlue, Justification::centredLeft, 0.6f);
        render::drawGlowText (g, pl ("RÓŻNICA (MIKS - WZORZEC)"), key.removeFromLeft (190.0f), mfont (10.5f, true), kAmber, Justification::centredLeft, 0.6f);
        if (mixDb.empty())
            render::drawGlowText (g, pl ("widmo miksu zbiera się podczas odtwarzania"), plot, mfont (11.5f, true), kGreen, Justification::centred, 0.4f);
    }

    // stereo width
    {
        auto wi = render::drawDisplayWindow (g, widthArea.reduced (16, 30).toFloat(), th, kAmber);
        auto a = wi.reduced (14.0f, 10.0f);
        const float mixCorr = proc.chain().mixCorrelation.load();
        const float mixSide = proc.chain().mixSideToMidDb.load();
        auto meter = [&] (const String& name, double corr, double sideDb, bool valid, Colour c)
        {
            render::drawGlowText (g, name, a.removeFromTop (18.0f), mfont (12.0f, true), c, Justification::centredLeft, 0.6f);
            auto strip = a.removeFromTop (18.0f).reduced (0.0f, 3.0f);
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (strip, 2.0f);
            g.setColour (Colours::white.withAlpha (0.4f));
            g.drawVerticalLine (roundToInt (strip.getCentreX()), strip.getY() - 2.0f, strip.getBottom() + 2.0f);
            if (valid)
            {
                const float x = strip.getCentreX() + strip.getWidth() * 0.5f * static_cast<float> (jlimit (-1.0, 1.0, corr));
                g.setColour (c);
                g.fillRect (Rectangle<float> (std::min (x, strip.getCentreX()), strip.getY(), std::abs (x - strip.getCentreX()), strip.getHeight()));
            }
            screenLines (g, a.removeFromTop (40.0f), { pl ("korelacja: ") + (valid ? String (corr, 2) : String ("- - -")),
                                                       pl ("strona / środek: ") + (valid && sideDb > -150.0 ? String (sideDb, 1) + " dB" : String ("- - -")) },
                         Colours::white.withAlpha (0.85f), 11.0f);
            a.removeFromTop (6.0f);
        };
        meter (pl ("MIKS (ostatnie 3 s)"), mixCorr, mixSide, proc.chain().mixMeter().momentary() > -70.0, kGreen);
        meter (pl ("WZORZEC (cały utwór)"), t != nullptr ? t->correlation : 0.0, t != nullptr ? t->sideToMidDb : -200.0, t != nullptr, kInfinityBlue);
        g.setFont (mfont (9.5f, true));
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (pl ("-1 (przeciwfaza)        0        +1 (mono)"), a.removeFromTop (14.0f), Justification::centred);
    }
}

} // namespace mateo::gui
