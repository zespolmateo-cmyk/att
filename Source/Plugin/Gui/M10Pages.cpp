// M∞ Mateo Infinity Pro - MASZYNA POMIAROWA, etap M10: SPATIAL LAB → IMMERSIVE LAB
// The speaker system (layout up to 9.1.6, outputs), the measurement at four microphone points, where every
// speaker stands (trilateration) against the ranges of ITU-R BS.2051, the alignment of time and level,
// the verification, the profile of the system and "graj przez cały system" in the Standalone program.
#include "Pages.h"
#include "../PluginProcessor.h"

#include <algorithm>
#include <cmath>

namespace mateo::gui
{

using namespace juce;
using mateo::AcousticRunner;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a), kPink (0xffff6aa8), kGrey (0xff9aa0a8), kCyan (0xff3ee6e0);
    const char* const kLayouts[] = { "2.0", "4.0", "5.1", "7.1", "5.1.2", "7.1.2", "5.1.4", "7.1.4", "9.1.6" };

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
        if (r.isEmpty()) return;
        g.setColour (th.text.withAlpha (0.85f));
        g.setFont (mfont (10.5f, true));
        g.drawText (t, r, Justification::centredLeft);
    }
    String n2 (double v, int d) { return d <= 0 ? String (roundToInt (v)) : String (v, d).replaceCharacter ('.', ','); }
    String sgn (double v, int d) { return (v > 0.0 ? "+" : "") + n2 (v, d); }
    String deg (double v) { return n2 (v, 0) + String::fromUTF8 ("°"); }
    String u8 (const std::string& s) { return String::fromUTF8 (s.c_str()); }

    // lines of status text, each wrapped at word boundaries to the width of the window
    void lines (Graphics& g, Rectangle<float> r, const StringArray& ls, const std::vector<Colour>& cs, float size = 10.5f)
    {
        const float lh = size + 5.0f;
        const auto f = mfont (size, true);
        for (int i = 0; i < ls.size(); ++i)
        {
            const auto c = cs[static_cast<size_t> (jmin (i, static_cast<int> (cs.size()) - 1))];
            String line;
            auto flush = [&]
            {
                if (r.getHeight() >= lh * 0.8f && line.isNotEmpty()) render::drawGlowText (g, line, r.removeFromTop (lh), f, c, Justification::centredLeft, 0.4f);
                line.clear();
            };
            for (const auto& w : StringArray::fromTokens (ls[i], " ", ""))
            {
                const String next = line.isEmpty() ? w : line + " " + w;
                if (line.isNotEmpty() && GlyphArrangement::getStringWidth (f, next) > r.getWidth()) { flush(); line = "   " + w; }
                else line = next;
            }
            flush();
            if (r.getHeight() < lh * 0.8f) break;
        }
    }

    bool rightSide (const String& n) { return n.startsWithChar ('P'); }
    String slotName (int s) { return u8 (acoustic::slotName (s)); }
}

bool ImmersiveLabPage::standalone() const { return proc.deviceManager() != nullptr; }

ImmersiveLabPage::ImmersiveLabPage (MateoProcessor& p) : proc (p)
{
    for (int i = 0; i < 9; ++i) layoutBox.addItem (kLayouts[i], i + 1);
    layoutBox.onChange = [this]
    {
        if (updating) return;
        auto& im = proc.acousticSession().immersive;
        const String id = kLayouts[jlimit (0, 8, layoutBox.getSelectedId() - 1)];
        im.setLayout (id, im.extraSub && (id == "2.0" || id == "4.0"));
        changed (true);
    };
    addAndMakeVisible (layoutBox);
    subBtn.setTooltip (pl ("Subwoofer dodany do układu bez kanału LFE (2.0, 4.0)"));
    subBtn.onClick = [this]
    {
        if (updating) return;
        auto& im = proc.acousticSession().immersive;
        im.setLayout (im.layoutId, subBtn.getToggleState());
        changed (true);
    };
    addAndMakeVisible (subBtn);
    for (int i = 0; i < kRows; ++i)
    {
        rowOn[i].onClick = [this, i]
        {
            if (updating) return;
            auto& im = proc.acousticSession().immersive;
            if (i < static_cast<int> (im.speakers.size())) im.speakers[static_cast<size_t> (i)].enabled = rowOn[i].getToggleState();
            changed (true);
        };
        rowOut[i].onChange = [this, i]
        {
            if (updating) return;
            auto& im = proc.acousticSession().immersive;
            if (i < static_cast<int> (im.speakers.size())) im.speakers[static_cast<size_t> (i)].outChannel = rowOut[i].getSelectedId() - 2;
            changed (true);
        };
        addChildComponent (rowOn[i]);
        addChildComponent (rowOut[i]);
    }
    const char* slots[] = { "ŚRODEK", "W LEWO", "DO PRZODU", "W GÓRĘ" };
    for (int s = 0; s < 4; ++s)
    {
        slotBtn[s].setButtonText (pl (slots[s]));
        slotBtn[s].setClickingTogglesState (false);
        slotBtn[s].onClick = [this, s] { setSlot (s); };
        addAndMakeVisible (slotBtn[s]);
    }
    spacing.setSliderStyle (Slider::LinearHorizontal);
    spacing.setTextBoxStyle (Slider::TextBoxRight, false, 70, 20);
    spacing.setRange (0.10, 0.50, 0.01);
    spacing.setTextValueSuffix (" m");
    spacing.onValueChange = [this]
    {
        if (updating) return;
        proc.acousticSession().immersive.spacingM = spacing.getValue();
        dirty = true;
    };
    spacing.setTooltip (pl ("Odległość punktów W LEWO / DO PRZODU / W GÓRĘ od środka (zmierz miarką; 0,25 m daje ok. 0,7° niepewności)"));
    addAndMakeVisible (spacing);
    measureBtn.onClick = [this] { startMeasure (false); };
    verifyBtn.onClick = [this] { startMeasure (true); };
    verifyBtn.setTooltip (pl ("Pomiar w środku przez kalibrację systemu (EQ, poziom, opóźnienie): sprawdza, czy wszystko przychodzi razem i równo"));
    stopBtn.onClick = [this] { proc.acoustic().emergencyStop(); runMsg = pl ("STOP - sygnał wyciszony w 10 ms."); runColour = kAmber; };
    stopBtn.setTooltip (pl ("Natychmiastowe wyciszenie sygnału testowego."));
    clearBtn.onClick = [this]
    {
        if (clearArmed == 0) { clearArmed = 12; clearBtn.setButtonText (pl ("NA PEWNO?")); return; }
        clearArmed = 0;
        clearBtn.setButtonText (pl ("USUŃ POMIARY"));
        proc.acousticSession().immersive.measurements.clear();
        proc.acousticSessionChanged();
        runMsg = pl ("Pomiary systemu usunięte.");
        runColour = kAmber;
    };
    for (auto* b : { &measureBtn, &verifyBtn, &stopBtn, &clearBtn }) addAndMakeVisible (b);
    addAndMakeVisible (bar);
    // the speaker of the editor: a place entered by hand (tape measure) when it cannot be localised
    editBox.onChange = [this] { syncEditor(); };
    addAndMakeVisible (editBox);
    manualBtn.onClick = [this]
    {
        if (updating) return;
        if (auto* sp = editedSpeaker()) { sp->manual = manualBtn.getToggleState(); dirty = true; }
    };
    addAndMakeVisible (manualBtn);
    for (auto* s : { &manAz, &manEl, &manDist })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::TextBoxRight, false, 64, 20);
        s->onValueChange = [this]
        {
            if (updating) return;
            if (auto* sp = editedSpeaker())
            {
                sp->manAz = manAz.getValue();
                sp->manEl = manEl.getValue();
                sp->manDistM = manDist.getValue();
                dirty = true;
            }
        };
        addAndMakeVisible (s);
    }
    manAz.setRange (-180.0, 180.0, 1.0);
    manAz.setTextValueSuffix (String::fromUTF8 ("°"));
    manEl.setRange (-30.0, 90.0, 1.0);
    manEl.setTextValueSuffix (String::fromUTF8 ("°"));
    manDist.setRange (0.5, 10.0, 0.01);
    manDist.setTextValueSuffix (" m");
    profileName.setText (pl ("System immersyjny"), false);
    profileName.setFont (mfont (12.0f, true));
    addAndMakeVisible (profileName);
    profileBtn.onClick = [this]
    {
        const auto err = proc.makeImmersiveProfile (profileName.getText().trim());
        if (err.isNotEmpty()) { profileMsg = err; profileColour = kRed; }
        else { profileMsg = pl ("Profil „") + proc.immersiveProfileName() + pl ("” zapisany i włączony (wtyczka w Cubase może go wczytać: dekoder „Twój system”)."); profileColour = kGreen; }
        repaint();
    };
    addAndMakeVisible (profileBtn);
    playBtn.onClick = [this]
    {
        if (updating) return;
        proc.setImmersivePlayThrough (playBtn.getToggleState());
    };
    playBtn.setTooltip (pl ("Standalone: program na L / P, scena SPATIAL LAB zdekodowana na wszystkie głośniki systemu, korekcja każdego głośnika po nazwie"));
    addAndMakeVisible (playBtn);
    syncFromSession();
}

ImmersiveLabPage::~ImmersiveLabPage() = default;

void ImmersiveLabPage::themeChanged()
{
    for (auto* b : { &subBtn, &manualBtn, &playBtn })
    {
        b->setColour (ToggleButton::tickColourId, kGreen);
        b->setColour (ToggleButton::textColourId, th.text);
    }
    for (auto& b : rowOn)
    {
        b.setColour (ToggleButton::tickColourId, kGreen);
        b.setColour (ToggleButton::textColourId, th.text);
    }
    measureBtn.setColour (TextButton::buttonColourId, Colour (0xff1d5fa8));
    measureBtn.setColour (TextButton::textColourOffId, Colours::white);
    verifyBtn.setColour (TextButton::buttonColourId, Colour (0xff1f7a3e));
    verifyBtn.setColour (TextButton::textColourOffId, Colours::white);
    stopBtn.setColour (TextButton::buttonColourId, Colour (0xffc0261c));
    stopBtn.setColour (TextButton::textColourOffId, Colours::white);
    profileBtn.setColour (TextButton::buttonColourId, Colour (0xff6a3fb0));
    profileBtn.setColour (TextButton::textColourOffId, Colours::white);
    for (auto& b : slotBtn) b.setColour (TextButton::buttonOnColourId, kBlue);
}

ImmersiveSpeaker* ImmersiveLabPage::editedSpeaker()
{
    auto& im = proc.acousticSession().immersive;
    const int i = editBox.getSelectedId() - 1;
    return i >= 0 && i < static_cast<int> (im.speakers.size()) ? &im.speakers[static_cast<size_t> (i)] : nullptr;
}

void ImmersiveLabPage::changed (bool rows)
{
    proc.acousticSessionChanged();
    if (proc.acousticSession().immersive.playThrough) proc.refreshImmersiveRouting();
    if (rows) syncFromSession();
    repaint();
}

void ImmersiveLabPage::syncFromSession()
{
    const ScopedValueSetter<bool> sv (updating, true);
    auto& im = proc.acousticSession().immersive;
    for (int i = 0; i < 9; ++i) if (im.layoutId == kLayouts[i]) layoutBox.setSelectedId (i + 1, dontSendNotification);
    const bool noLfe = im.layoutId == "2.0" || im.layoutId == "4.0";
    subBtn.setEnabled (noLfe);
    subBtn.setToggleState (noLfe && im.extraSub, dontSendNotification);
    shownRows = jmin (kRows, static_cast<int> (im.speakers.size()));
    const int keep = editBox.getSelectedId();
    editBox.clear (dontSendNotification);
    for (int i = 0; i < kRows; ++i)
    {
        const bool on = i < shownRows;
        rowOn[i].setVisible (on);
        rowOut[i].setVisible (on);
        if (! on) continue;
        const auto& sp = im.speakers[static_cast<size_t> (i)];
        rowOn[i].setButtonText (sp.name);
        rowOn[i].setToggleState (sp.enabled, dontSendNotification);
        if (! sp.isSub) editBox.addItem (sp.name, i + 1);
    }
    editBox.setSelectedId (keep > 0 && keep <= shownRows ? keep : 1, dontSendNotification);
    spacing.setValue (im.spacingM, dontSendNotification);
    playBtn.setToggleState (im.playThrough, dontSendNotification);
    fillOutputs();
    syncEditor();
    shownLayout = im.layoutId + (im.extraSub ? "+" : "");
    resized();
}

void ImmersiveLabPage::fillOutputs()
{
    const ScopedValueSetter<bool> sv (updating, true);
    auto* dm = proc.deviceManager();
    auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
    shownDevice = dev;
    const auto outs = dev != nullptr ? dev->getOutputChannelNames() : StringArray();
    const auto active = dev != nullptr ? dev->getActiveOutputChannels() : BigInteger();
    shownOuts = outs;
    auto& im = proc.acousticSession().immersive;
    for (int i = 0; i < shownRows; ++i)
    {
        auto& b = rowOut[i];
        const int want = im.speakers[static_cast<size_t> (i)].outChannel;
        b.clear (dontSendNotification);
        b.addItem (pl ("nie podłączony"), 1);
        if (outs.isEmpty() && want >= 0) b.addItem (pl ("wyjście ") + String (want + 1), want + 2);
        for (int k = 0; k < outs.size(); ++k) b.addItem (String (k + 1) + ": " + outs[k] + (active[k] ? String() : pl ("  (wyłączone)")), k + 2);
        b.setSelectedId (want >= 0 ? want + 2 : 1, dontSendNotification);
    }
}

void ImmersiveLabPage::syncEditor()
{
    const ScopedValueSetter<bool> sv (updating, true);
    const auto* sp = editedSpeaker();
    for (Component* c : std::initializer_list<Component*> { &manualBtn, &manAz, &manEl, &manDist }) c->setEnabled (sp != nullptr);
    if (sp == nullptr) return;
    manualBtn.setButtonText (pl ("WPISANE RĘCZNIE (gdy nie zlokalizowany)"));
    manualBtn.setToggleState (sp->manual, dontSendNotification);
    manAz.setValue (sp->manual || sp->manAz != 0.0 ? sp->manAz : sp->nomAz, dontSendNotification);
    manEl.setValue (sp->manual || sp->manEl != 0.0 ? sp->manEl : sp->nomEl, dontSendNotification);
    manDist.setValue (sp->manDistM > 0.0 ? sp->manDistM : 2.0, dontSendNotification);
}

void ImmersiveLabPage::setSlot (int s)
{
    if (proc.acoustic().busy()) return;
    proc.acousticSession().immersive.slot = jlimit (0, 3, s);
    dirty = true;
    repaint();
}

void ImmersiveLabPage::startMeasure (bool verify)
{
    if (! standalone()) { runMsg = pl ("Pomiar działa w programie Standalone (wtyczka w Cubase wczytuje gotowy profil)."); runColour = kAmber; return; }
    auto& s = proc.acousticSession();
    if (! proc.acoustic().attached())
        if (auto* dm = proc.deviceManager())
        {
            String err;
            if (s.micChannel >= 0) proc.acoustic().attach (*dm, s.micChannel, err);
        }
    if (dirty) { dirty = false; proc.acousticSessionChanged(); }
    String err;
    if (! proc.startImmersiveMeasurement (err, verify)) { runMsg = err; runColour = kRed; return; }
    measuringVerify = verify;
    runMsg = verify ? pl ("Weryfikacja przez kalibrację (mikrofon w środku) ...")
                    : pl ("Pomiar w punkcie ") + slotName (s.immersive.slot) + ": " + String (s.immersive.connected()) + pl (" głośników po kolei ...");
    runColour = kBlue;
}

void ImmersiveLabPage::refresh (engine::AnalogEngine&)
{
    auto* dm = proc.deviceManager();
    auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
    auto& run = proc.acoustic();
    auto& im = proc.acousticSession().immersive;
    if (dev != shownDevice || (dev != nullptr && dev->getOutputChannelNames() != shownOuts)) fillOutputs();
    if (shownLayout != im.layoutId + (im.extraSub ? "+" : "") || shownRows != jmin (kRows, static_cast<int> (im.speakers.size()))) syncFromSession();
    if (dirty && ! ModifierKeys::currentModifiers.isAnyMouseButtonDown()) { dirty = false; proc.acousticSessionChanged(); }
    if (clearArmed > 0 && --clearArmed == 0) clearBtn.setButtonText (pl ("USUŃ POMIARY"));
    if (playBtn.getToggleState() != im.playThrough) { const ScopedValueSetter<bool> sv (updating, true); playBtn.setToggleState (im.playThrough, dontSendNotification); }
    const auto ph = run.phase();
    if (ph != shownPhase)
    {
        if (ph == AcousticRunner::Phase::Done && shownPhase != AcousticRunner::Phase::Idle && measuringVerify)
        {
            runMsg = pl ("Weryfikacja zakończona - wynik poniżej i w tabeli.");
            runColour = kGreen;
        }
        else if (ph == AcousticRunner::Phase::Done && shownPhase != AcousticRunner::Phase::Idle)
        {
            const int next = im.slot + 1;
            runMsg = pl ("Punkt ") + slotName (im.slot) + pl (" zmierzony.")
                     + (next < 4 ? pl (" Przestaw mikrofon: ") + slotName (next) + pl (" (") + n2 (im.spacingM, 2) + pl (" m) i zmierz.") : String());
            runColour = kGreen;
            if (next < 4 && ! run.busy()) { im.slot = next; dirty = true; }
        }
        else if (ph == AcousticRunner::Phase::Failed) { runMsg = run.failMessage(); runColour = kRed; }
        else if (ph == AcousticRunner::Phase::Aborted) { runMsg = pl ("STOP - sygnał wyciszony w 10 ms."); runColour = kAmber; }
        shownPhase = ph;
    }
    const bool busy = run.busy();
    const bool sa = dm != nullptr;
    progress = busy ? run.progress() : (ph == AcousticRunner::Phase::Done ? 1.0 : 0.0);
    for (Component* c : std::initializer_list<Component*> { &layoutBox, &subBtn, &spacing, &clearBtn })
        c->setEnabled (! busy && (c != &subBtn || im.layoutId == "2.0" || im.layoutId == "4.0"));
    for (int i = 0; i < shownRows; ++i) { rowOn[i].setEnabled (! busy); rowOut[i].setEnabled (! busy && sa); }
    for (int s = 0; s < 4; ++s) { slotBtn[s].setToggleState (im.slot == s, dontSendNotification); slotBtn[s].setEnabled (! busy); }
    measureBtn.setEnabled (sa && ! busy);
    verifyBtn.setEnabled (sa && ! busy && proc.immersiveAnalysis().calibrated);
    stopBtn.setEnabled (busy);
    profileBtn.setEnabled (! busy && proc.immersiveAnalysis().calibrated);
    playBtn.setEnabled (proc.speakerRouting());
    measureBtn.setButtonText (pl ("ZMIERZ: ") + slotName (im.slot));
    repaint();
}

void ImmersiveLabPage::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    col1 = r.removeFromLeft (roundToInt (r.getWidth() * 0.25f));
    r.removeFromLeft (10);
    col2 = r.removeFromLeft (roundToInt (r.getWidth() * 0.29f));
    r.removeFromLeft (10);
    col3 = r;
    {
        auto b = col1.reduced (18, 28);
        auto l = b.removeFromTop (24);
        layoutLabel = l.removeFromLeft (56);
        subBtn.setBounds (l.removeFromRight (78));
        l.removeFromRight (6);
        layoutBox.setBounds (l);
        b.removeFromTop (8);
        rowsHead = b.removeFromTop (14);
        const int h = jlimit (18, 26, shownRows > 0 ? (b.getHeight() - 150) / shownRows : 24);
        for (int i = 0; i < kRows; ++i)
        {
            auto x = b.withTrimmedTop (i * h).withHeight (h - 2);
            rowStatus[i] = x.removeFromRight (62);
            rowOn[i].setBounds (x.removeFromLeft (68));
            rowOut[i].setBounds (x.withTrimmedRight (4));
        }
        b.removeFromTop (shownRows * h + 6);
        systemArea = b;
    }
    {
        auto b = col2.reduced (16, 28);
        pointsArea = b.removeFromTop (jmin (230, b.getHeight() * 36 / 100));
        b.removeFromTop (6);
        auto sr = b.removeFromTop (26);
        const int w = sr.getWidth() / 4;
        for (int s = 0; s < 4; ++s) slotBtn[s].setBounds (sr.removeFromLeft (s == 3 ? sr.getWidth() : w).reduced (1, 0));
        b.removeFromTop (6);
        auto sp = b.removeFromTop (22);
        spacingLabel = sp.removeFromLeft (70);
        spacing.setBounds (sp);
        b.removeFromTop (8);
        auto m = b.removeFromTop (44);
        measureBtn.setBounds (m.removeFromLeft (m.getWidth() * 58 / 100).reduced (1));
        m.removeFromLeft (6);
        stopBtn.setBounds (m.reduced (1));
        b.removeFromTop (4);
        auto v = b.removeFromTop (26);
        clearBtn.setBounds (v.removeFromRight (118));
        v.removeFromRight (6);
        verifyBtn.setBounds (v);
        b.removeFromTop (4);
        bar.setBounds (b.removeFromTop (14));
        b.removeFromTop (6);
        runArea = b;
    }
    {
        auto b = col3.reduced (16, 28);
        mapArea = b.removeFromTop (roundToInt (b.getHeight() * 0.40f));
        b.removeFromTop (6);
        auto bottom = b.removeFromBottom (182);
        b.removeFromBottom (6);
        tableArea = b;
        auto left = bottom.removeFromLeft (bottom.getWidth() * 52 / 100);
        bottom.removeFromLeft (10);
        checkArea = left;
        auto e = bottom;
        auto x = e.removeFromTop (24);
        editLabel = x.removeFromLeft (64);
        editBox.setBounds (x);
        e.removeFromTop (3);
        manualBtn.setBounds (e.removeFromTop (20));
        e.removeFromTop (2);
        auto row = [&e] (Slider& s, Rectangle<int>& lab) { auto y = e.removeFromTop (20); lab = y.removeFromLeft (40); s.setBounds (y); e.removeFromTop (2); };
        row (manAz, azLabel);
        row (manEl, elLabel);
        row (manDist, distLabel);
        e.removeFromTop (4);
        auto pn = e.removeFromTop (24);
        profileBtn.setBounds (pn.removeFromRight (pn.getWidth() * 48 / 100));
        pn.removeFromRight (6);
        profileName.setBounds (pn);
        e.removeFromTop (3);
        playBtn.setBounds (e.removeFromTop (22));
    }
}

void ImmersiveLabPage::paint (Graphics& g)
{
    const auto& a = proc.immersiveAnalysis();
    plate (g, col1, th, pl ("SYSTEM GŁOŚNIKÓW"), proc.acousticSession().immersive.connected() > 0 ? kGreen : kGrey, 41);
    plate (g, col2, th, pl ("POMIAR  ·  4 PUNKTY MIKROFONU"), proc.acoustic().busy() ? kAmber : (a.located > 0 ? kGreen : kBlue), 42);
    plate (g, col3, th, pl ("GDZIE STOJĄ GŁOŚNIKI  ·  ITU-R BS.2051  ·  KALIBRACJA"), a.calibrated ? (a.check.problems == 0 ? kGreen : kAmber) : kGrey, 43);
    label (g, layoutLabel, th, pl ("UKŁAD"));
    label (g, spacingLabel, th, pl ("ODSTĘP"));
    label (g, editLabel, th, pl ("RĘCZNIE"));
    label (g, azLabel, th, "AZ");
    label (g, elLabel, th, "EL");
    label (g, distLabel, th, pl ("ODL."));
    drawRows (g);
    drawSystem (g, systemArea.toFloat());
    drawPoints (g, pointsArea.toFloat());
    drawRun (g, runArea.toFloat());
    drawMap (g, mapArea.toFloat());
    drawTable (g, tableArea.toFloat());
    drawCheck (g, checkArea.toFloat());
}

// the four columns of every row: the microphone points measured (centre, left, front, up)
void ImmersiveLabPage::drawRows (Graphics& g)
{
    auto& im = proc.acousticSession().immersive;
    g.setFont (mfont (9.5f, true));
    g.setColour (th.text.withAlpha (0.75f));
    g.drawText (pl ("GŁOŚNIK"), rowsHead.withWidth (68), Justification::centredLeft);
    g.drawText (pl ("WYJŚCIE"), rowsHead.withTrimmedLeft (72).withTrimmedRight (62), Justification::centredLeft);
    g.drawText (pl ("Ś  L  P  G"), rowsHead.removeFromRight (62), Justification::centred);
    for (int i = 0; i < shownRows; ++i)
    {
        const auto& sp = im.speakers[static_cast<size_t> (i)];
        auto r = rowStatus[i].toFloat();
        const float step = r.getWidth() / 4.0f;
        for (int s = 0; s < 4; ++s)
        {
            const auto* m = im.measurement (sp.name, s);
            const bool on = m != nullptr && m->result.ok;
            const bool failed = m != nullptr && ! m->result.ok;
            const bool next = s == im.slot && sp.enabled && sp.outChannel >= 0;
            const auto c = failed ? kRed : (on ? kGreen : (next ? kAmber : kGrey));
            render::drawLed (g, { r.getX() + step * (static_cast<float> (s) + 0.5f), r.getCentreY() }, 3.4f, c, on || failed ? 1.0f : (next ? 0.55f : 0.12f));
        }
    }
}

// the system: what is connected, what the measurement knows, the next step
void ImmersiveLabPage::drawSystem (Graphics& g, Rectangle<float> r)
{
    if (r.getHeight() < 30.0f) return;
    auto inner = render::drawDisplayWindow (g, r, th, kBlue).reduced (10.0f, 6.0f);
    auto& s = proc.acousticSession();
    const auto& im = s.immersive;
    const auto& a = proc.immersiveAnalysis();
    StringArray ls;
    std::vector<Colour> cs;
    ls.add (pl ("Podłączonych: ") + String (im.connected()) + " / " + String (static_cast<int> (im.speakers.size())) + pl ("  ·  mikrofon: wejście ")
            + (s.micChannel >= 0 ? String (s.micChannel + 1) : String ("-")));
    cs.push_back (kBlue);
    ls.add (a.timing ? pl ("Opóźnienie interfejsu znane (loopback): odległości i położenia")
                     : pl ("Brak testu loopback: bez odległości i położeń (tylko wyrównanie względne)"));
    cs.push_back (a.timing ? kGreen : kAmber);
    ls.add (s.spl.valid() ? pl ("Kalibracja dB SPL: tak") : pl ("Kalibracja dB SPL: brak (poziomy względne)"));
    cs.push_back (s.spl.valid() ? kGreen : kAmber);
    if (proc.immersiveRouting()) { ls.add (pl ("Standalone gra przez cały system (") + String (proc.systemChannels()) + pl (" wyjść)")); cs.push_back (kCyan); }
    else if (im.playThrough) { ls.add (pl ("Graj przez cały system: podłącz L i P")); cs.push_back (kAmber); }
    if (! standalone()) { ls.add (pl ("W Cubase: tylko profil (pomiar w Standalone)")); cs.push_back (kGrey); }
    lines (g, inner, ls, cs, 10.0f);
}

// the microphone points from above (centre, left, front) and from the side (up), the current one lit
void ImmersiveLabPage::drawPoints (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kCyan);
    const auto& im = proc.acousticSession().immersive;
    auto top = inner.reduced (10.0f, 8.0f);
    auto side = top.removeFromRight (top.getWidth() * 0.36f);
    g.setFont (mfont (9.5f, true));
    g.setColour (kCyan.withAlpha (0.8f));
    g.drawText (pl ("Z GÓRY (przód u góry)"), top.removeFromTop (14.0f), Justification::centredLeft);
    g.drawText (pl ("Z BOKU"), side.removeFromTop (14.0f), Justification::centredLeft);
    // the plan: the listening seat, the speakers of the layout around it
    const auto c = top.getCentre().translated (0.0f, 6.0f);
    const float R = jmin (top.getWidth(), top.getHeight()) * 0.42f;
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawEllipse (c.x - R, c.y - R, 2.0f * R, 2.0f * R, 1.0f);
    const auto& a = proc.immersiveAnalysis();
    for (const auto& sp : im.speakers)
    {
        if (sp.isSub) continue;
        const auto* r2 = a.find (sp.name);
        const double az = r2 != nullptr ? r2->az : sp.nomAz;
        const float x = c.x - R * static_cast<float> (std::sin (az * MathConstants<double>::pi / 180.0));
        const float y = c.y - R * static_cast<float> (std::cos (az * MathConstants<double>::pi / 180.0));
        const bool up = (r2 != nullptr ? r2->el : sp.nomEl) > 20.0;
        g.setColour ((sp.enabled && sp.outChannel >= 0 ? (up ? kPink : kBlue) : kGrey).withAlpha (0.9f));
        if (up) g.drawRect (x - 4.0f, y - 4.0f, 8.0f, 8.0f, 1.5f);
        else g.fillRect (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
    }
    // the microphone points: 0.25 m drawn larger than scale so they can be seen
    const float d = R * 0.32f;
    const Point<float> pts[3] = { c, c.translated (-d, 0.0f), c.translated (0.0f, -d) };   // centre, left, front
    for (int s = 0; s < 3; ++s)
    {
        const bool cur = im.slot == s;
        bool done = false;
        for (const auto& m : im.measurements) if (m.position == s + 1 && ! m.withCorrection && m.result.ok) { done = true; break; }
        const auto col = cur ? kAmber : (done ? kGreen : kGrey);
        g.setColour (col);
        g.fillEllipse (pts[s].x - (cur ? 6.0f : 4.5f), pts[s].y - (cur ? 6.0f : 4.5f), cur ? 12.0f : 9.0f, cur ? 12.0f : 9.0f);
        if (s > 0)
        {
            g.setColour (col.withAlpha (0.5f));
            g.drawLine (Line<float> (c, pts[s]), 1.0f);
        }
    }
    g.setColour (Colours::white.withAlpha (0.7f));
    g.drawText (n2 (im.spacingM, 2) + " m", Rectangle<float> (c.x - d - 40.0f, c.y + 6.0f, 80.0f, 12.0f), Justification::centred);
    // the side: centre and up
    const auto b = Point<float> (side.getCentreX(), side.getBottom() - 30.0f);
    g.setColour (Colours::white.withAlpha (0.2f));
    g.drawLine (side.getX() + 6.0f, b.y + 8.0f, side.getRight() - 6.0f, b.y + 8.0f, 1.0f);
    g.drawLine (b.x, b.y + 8.0f, b.x, b.y + 24.0f, 2.0f);
    const auto u = b.translated (0.0f, -jmin (side.getHeight() * 0.45f, 70.0f));
    for (int k = 0; k < 2; ++k)
    {
        const int s = k == 0 ? 0 : 3;
        const auto p = k == 0 ? b : u;
        bool done = false;
        for (const auto& m : im.measurements) if (m.position == s + 1 && ! m.withCorrection && m.result.ok) { done = true; break; }
        const bool cur = im.slot == s;
        g.setColour (cur ? kAmber : (done ? kGreen : kGrey));
        g.fillEllipse (p.x - (cur ? 6.0f : 4.5f), p.y - (cur ? 6.0f : 4.5f), cur ? 12.0f : 9.0f, cur ? 12.0f : 9.0f);
    }
    g.setColour (Colours::white.withAlpha (0.4f));
    g.drawLine (Line<float> (b, u), 1.0f);
    g.setColour (kAmber);
    g.setFont (mfont (10.5f, true));
    g.drawText (pl ("TERAZ: ") + slotName (im.slot), inner.reduced (10.0f, 6.0f).removeFromBottom (14.0f), Justification::centredLeft);
}

void ImmersiveLabPage::drawRun (Graphics& g, Rectangle<float> r)
{
    if (r.getHeight() < 30.0f) return;
    auto inner = render::drawDisplayWindow (g, r, th, kAmber).reduced (10.0f, 6.0f);
    const auto& im = proc.acousticSession().immersive;
    const auto& a = proc.immersiveAnalysis();
    StringArray ls;
    std::vector<Colour> cs;
    if (runMsg.isNotEmpty()) { ls.add (runMsg); cs.push_back (runColour); }
    ls.add (pl ("Kolejno: ŚRODEK → W LEWO → DO PRZODU → W GÓRĘ. Mikrofon pionowo, na wysokości uszu; W GÓRĘ = nad środkiem."));
    cs.push_back (kGrey);
    ls.add (pl ("Zlokalizowane: ") + String (a.located) + " / " + String (a.locatable) + (a.calibrated ? pl ("  ·  wyrównanie: gotowe") : pl ("  ·  wyrównanie: zmierz ŚRODEK")));
    cs.push_back (a.located > 0 ? kGreen : kAmber);
    if (a.message.isNotEmpty()) { ls.add (a.message); cs.push_back (kAmber); }
    if (a.verifySpreadUs >= 0.0)
    {
        ls.add (pl ("Weryfikacja: rozrzut przyjścia ") + n2 (a.verifySpreadUs, 1) + pl (" µs, poziomu ") + n2 (a.verifyLevelSpreadDb, 2) + " dB");
        cs.push_back (a.verifySpreadUs <= 100.0 && a.verifyLevelSpreadDb <= 1.0 ? kGreen : kRed);
    }
    ignoreUnused (im);
    lines (g, inner, ls, cs, 10.0f);
}

// where the speakers stand: azimuth (left +, right -) and elevation, the ranges of BS.2051 as boxes
void ImmersiveLabPage::drawMap (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    auto plot = inner.reduced (40.0f, 16.0f).withTrimmedBottom (10.0f).withTrimmedTop (4.0f);
    const double elLo = -30.0, elHi = 90.0;
    auto X = [&plot] (double az) { return plot.getCentreX() - plot.getWidth() * static_cast<float> (az / 360.0); };
    auto Y = [&plot, elLo, elHi] (double el) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((el - elLo) / (elHi - elLo)); };
    g.setFont (mfont (9.0f, true));
    for (int az = -180; az <= 180; az += 45)
    {
        g.setColour (Colours::white.withAlpha (az == 0 ? 0.3f : 0.12f));
        g.drawVerticalLine (roundToInt (X (az)), plot.getY(), plot.getBottom());
    }
    for (int el = -30; el <= 90; el += 30)
    {
        g.setColour (Colours::white.withAlpha (el == 0 ? 0.3f : 0.12f));
        g.drawHorizontalLine (roundToInt (Y (el)), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.55f));
        g.drawText (deg (el), Rectangle<float> (plot.getX() - 38.0f, Y (el) - 6.0f, 34.0f, 12.0f), Justification::centredRight);
    }
    const std::pair<int, const char*> names[] = { { 180, "TYŁ" }, { 90, "LEWO" }, { 0, "PRZÓD" }, { -90, "PRAWO" }, { -180, "TYŁ" } };
    for (const auto& n : names)
    {
        g.setColour (Colours::white.withAlpha (0.6f));
        g.drawText (String::fromUTF8 (n.second) + " " + deg (n.first), Rectangle<float> (X (n.first) - 40.0f, plot.getBottom() + 2.0f, 80.0f, 12.0f), Justification::centred);
    }
    const auto& im = proc.acousticSession().immersive;
    const auto& a = proc.immersiveAnalysis();
    const std::string layout = im.layoutId.toStdString();
    // the recommended ranges
    for (const auto& sp : im.speakers)
    {
        acoustic::PositionRange pr;
        if (sp.isSub || ! acoustic::recommendedRange (layout, sp.name.toStdString(), pr)) continue;
        const bool right = rightSide (sp.name);
        const double a0 = right ? -pr.azMax : pr.azMin, a1 = right ? -pr.azMin : pr.azMax;
        auto box = Rectangle<float>::leftTopRightBottom (std::min (X (a0), X (a1)), Y (pr.elMax), std::max (X (a0), X (a1)), Y (pr.elMin));
        if (box.getWidth() < 3.0f) box = box.withSizeKeepingCentre (3.0f, box.getHeight());
        g.setColour ((pr.azStandard ? kGreen : kAmber).withAlpha (0.10f));
        g.fillRect (box);
        g.setColour ((pr.azStandard ? kGreen : kAmber).withAlpha (0.35f));
        g.drawRect (box, 1.0f);
    }
    // the nominal places (hollow) and where the speakers are (filled: measured, square: entered by hand)
    for (const auto& sp : im.speakers)
    {
        if (sp.isSub) continue;
        const float nx = X (sp.nomAz), ny = Y (sp.nomEl);
        g.setColour (Colours::white.withAlpha (0.45f));
        g.drawEllipse (nx - 4.0f, ny - 4.0f, 8.0f, 8.0f, 1.0f);
        const auto* r2 = a.find (sp.name);
        if (r2 == nullptr || r2->placeFrom == 0) continue;
        bool ok = true;
        for (const auto& c : a.check.speakers) if (u8 (c.name) == sp.name) ok = c.azOk && c.elOk;
        const auto col = ok ? kGreen : kRed;
        const float x = X (r2->az), y = Y (r2->el);
        if (r2->placeFrom == 2 && r2->loc.uncertaintyDeg > 0.0)
        {
            const float ru = jmax (5.0f, plot.getWidth() * static_cast<float> (r2->loc.uncertaintyDeg / 360.0) * 2.0f);
            g.setColour (col.withAlpha (0.25f));
            g.drawEllipse (x - ru, y - ru, 2.0f * ru, 2.0f * ru, 1.0f);
        }
        g.setColour (col);
        if (r2->placeFrom == 2) g.fillEllipse (x - 4.5f, y - 4.5f, 9.0f, 9.0f);
        else g.fillRect (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
        g.setColour (Colours::white.withAlpha (0.25f));
        g.drawLine (nx, ny, x, y, 1.0f);
        render::drawGlowText (g, sp.name, Rectangle<float> (x + 6.0f, y - 13.0f, 40.0f, 12.0f), mfont (9.5f, true), col, Justification::centredLeft, 0.4f);
    }
    g.setColour (Colours::white.withAlpha (0.6f));
    g.setFont (mfont (9.0f, true));
    g.drawText (pl ("○ nominał   ● zmierzone (okrąg: niepewność ×2)   ■ wpisane   ramki: zakres ") + u8 (a.check.system.empty() ? std::string ("BS.2051") : a.check.system),
                inner.reduced (10.0f, 3.0f).removeFromTop (12.0f), Justification::centredLeft);
}

void ImmersiveLabPage::drawTable (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    auto a2 = inner.reduced (12.0f, 6.0f);
    const float cols[] = { 0.0f, 0.09f, 0.21f, 0.31f, 0.41f, 0.51f, 0.64f, 0.76f, 0.88f };
    const char* heads[] = { "GŁOŚNIK", "ODLEGŁOŚĆ", "AZYMUT", "WYSOKOŚĆ", "ŹRÓDŁO", "POZIOM", "OPÓŹNIENIE", "WZMOCN.", "NORMA" };
    auto head = a2.removeFromTop (15.0f);
    g.setFont (mfont (9.5f, true));
    g.setColour (kAmber.withAlpha (0.8f));
    auto cell = [&cols] (Rectangle<float> line, int i) { return Rectangle<float> (line.getX() + line.getWidth() * cols[i], line.getY(), line.getWidth() * ((i < 8 ? cols[i + 1] : 1.0f) - cols[i]), line.getHeight()); };
    for (int i = 0; i < 9; ++i) g.drawText (pl (heads[i]), cell (head, i), Justification::centredLeft);
    const auto& a = proc.immersiveAnalysis();
    double ref = -200.0;
    for (const auto& s : a.speakers) if (s.measured && ! s.isSub) ref = std::max (ref, s.levelDb);
    const float lh = jlimit (12.0f, 16.0f, a2.getHeight() / static_cast<float> (jmax (1, static_cast<int> (a.speakers.size()))));
    for (const auto& s : a.speakers)
    {
        if (a2.getHeight() < lh) break;
        auto line = a2.removeFromTop (lh);
        String c[9];
        c[0] = s.name;
        c[1] = s.distanceM > 0.0 ? n2 (s.distanceM, 3) + " m" + (s.isSub ? pl (" ak.") : String()) : String ("---");
        const bool placed = ! s.isSub && s.placeFrom > 0;
        c[2] = s.isSub ? String ("---") : deg (s.az) + (s.placeFrom == 2 ? pl (" ±") + n2 (s.loc.uncertaintyDeg, 1) : String());
        c[3] = s.isSub ? String ("---") : deg (s.el);
        c[4] = s.isSub ? pl ("sub") : (s.placeFrom == 2 ? pl ("pomiar") : (s.placeFrom == 1 ? pl ("ręcznie") : pl ("nominał")));
        c[5] = s.measured ? sgn (s.levelDb - ref, 1) + " dB" : String ("---");
        c[6] = a.calibrated && s.measured ? n2 (s.delayMs, 2) + " ms" : String ("---");
        c[7] = a.calibrated && s.measured ? sgn (s.gainDb, 1) + " dB" : String ("---");
        Colour norm = kGrey;
        c[8] = "---";
        for (const auto& pc : a.check.speakers)
            if (u8 (pc.name) == s.name && pc.hasRange)
            {
                if (pc.azOk && pc.elOk) { c[8] = "OK"; norm = kGreen; }
                else { c[8] = (pc.azOk ? String() : "AZ " + sgn (pc.azOffBy, 0)) + (pc.elOk ? String() : " EL " + sgn (pc.elOffBy, 0)); norm = kRed; }
            }
        for (int i = 0; i < 9; ++i)
            render::drawGlowText (g, c[i], cell (line, i), mfont (10.0f, true), i == 0 ? (s.isSub ? kGreen : kBlue) : (i == 8 ? norm : (i == 4 && ! placed ? kGrey : kAmber)),
                                  Justification::centredLeft, 0.4f);
    }
}

void ImmersiveLabPage::drawCheck (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen).reduced (10.0f, 6.0f);
    const auto& a = proc.immersiveAnalysis();
    StringArray ls;
    std::vector<Colour> cs;
    if (! a.calibrated)
    {
        ls.add (pl ("Zmierz wszystkie głośniki w punkcie ŚRODEK:"));
        ls.add (pl ("powstanie wyrównanie czasu i poziomu i korekcja."));
        ls.add (pl ("Pozostałe 3 punkty dają położenia (trilateracja)."));
        cs = { kAmber, kGrey, kGrey };
    }
    else
    {
        ls.add (u8 (a.check.system));
        cs.push_back (kBlue);
        ls.add (pl ("Problemy z ustawieniem: ") + String (a.check.problems));
        cs.push_back (a.check.problems == 0 ? kGreen : kAmber);
        for (const auto& pr : a.check.pairs)
            if (! pr.ok) { ls.add (pl ("para ") + u8 (pr.left) + "/" + u8 (pr.right) + pl (": różnica ") + deg (pr.azDiff) + pl (" (limit ") + deg (pr.limit) + ")"); cs.push_back (kRed); }
        for (const auto& sp : a.check.spacings)
            if (! sp.ok) { ls.add (u8 (sp.front) + "-" + u8 (sp.back) + pl (": odstęp ") + deg (sp.deg) + pl (" (zalecane 30-60°)")); cs.push_back (kRed); }
        ls.add (pl ("Przyjście: rozrzut ") + n2 (a.rawSpreadUs, 0) + pl (" µs → po wyrównaniu ") + n2 (a.check.arrivalSpreadUs, 1) + pl (" µs (≤ 100)"));
        cs.push_back (a.check.arrivalOk ? kGreen : kRed);
        if (a.verifySpreadUs >= 0.0)
        {
            ls.add (pl ("Zweryfikowane przez kalibrację: ") + n2 (a.verifySpreadUs, 1) + pl (" µs, ") + n2 (a.verifyLevelSpreadDb, 2) + " dB");
            cs.push_back (a.verifySpreadUs <= 100.0 ? kGreen : kRed);
        }
    }
    if (profileMsg.isNotEmpty()) { ls.add (profileMsg); cs.push_back (profileColour); }
    else if (proc.immersiveProfileName().isNotEmpty()) { ls.add (pl ("Profil systemu: ") + proc.immersiveProfileName()); cs.push_back (kGreen); }
    lines (g, inner, ls, cs, 10.0f);
}

} // namespace mateo::gui
