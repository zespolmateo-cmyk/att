// M∞ Mateo Infinity Pro - USTAWIENIA: audio device, loopback test, preferences
#include "Pages.h"
#include "../PluginProcessor.h"
#include "../Settings.h"

#include <cmath>

namespace mateo::gui
{

using namespace juce;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }

    void lines (Graphics& g, Rectangle<float> r, const StringArray& ls, Colour c, float size = 11.5f)
    {
        const float lh = size + 6.0f;
        for (const auto& l : ls)
            render::drawGlowText (g, l, r.removeFromTop (lh), mfont (size, true), c, Justification::centredLeft, 0.45f);
    }

    String n2 (double v, int d) { return String (v, d).replaceCharacter ('.', ','); }

    String formatName (AudioProcessor::WrapperType w)
    {
        if (w == AudioProcessor::wrapperType_Standalone) return "Standalone";
        if (w == AudioProcessor::wrapperType_VST3) return "VST3";
        return pl ("test / podgląd");
    }
}

//==============================================================================
// device channels as a list of switches (36+ channels on an RME RayDAT fit with scrolling)
struct AudioDevicePanel::ChannelList : public ListBox, private ListBoxModel
{
    ChannelList (AudioDevicePanel& o, bool in) : owner (o), input (in)
    {
        setModel (this);
        setRowHeight (22);
        setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        setOutlineThickness (0);
    }
    void set (const StringArray& n, const BigInteger& a)
    {
        names = n;
        active = a;
        updateContent();
        repaint();
    }
    int getNumRows() override { return names.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool) override
    {
        if (! isPositiveAndBelow (row, names.size())) return;
        const bool on = active[row];
        auto box = Rectangle<float> (6.0f, (h - 14) * 0.5f, 14.0f, 14.0f);
        g.setColour (on ? kGreen.withAlpha (0.25f) : Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (on ? kGreen : Colours::white.withAlpha (0.35f));
        g.drawRoundedRectangle (box, 3.0f, 1.2f);
        if (on)
        {
            Path tick;
            tick.startNewSubPath (box.getX() + 3.0f, box.getCentreY());
            tick.lineTo (box.getX() + 6.0f, box.getBottom() - 3.5f);
            tick.lineTo (box.getRight() - 3.0f, box.getY() + 3.0f);
            g.strokePath (tick, PathStrokeType (2.0f));
        }
        g.setFont (mfont (11.5f, on));
        g.setColour (on ? Colours::white : Colours::white.withAlpha (0.55f));
        g.drawText (String (row + 1) + ": " + names[row], 28, 0, w - 30, h, Justification::centredLeft);
    }
    void listBoxItemClicked (int row, const MouseEvent&) override { owner.toggleChannel (input, row); }

    AudioDevicePanel& owner;
    bool input;
    StringArray names;
    BigInteger active;
};

AudioDevicePanel::AudioDevicePanel (AudioDeviceManager& dm) : manager (dm)
{
    outList = std::make_unique<ChannelList> (*this, false);
    inList = std::make_unique<ChannelList> (*this, true);
    for (auto* c : std::initializer_list<Component*> { &typeBox, &outDeviceBox, &inDeviceBox, &rateBox, &bufferBox, &panelBtn, &resetBtn, outList.get(), inList.get() })
        addAndMakeVisible (c);

    typeBox.onChange = [this]
    {
        if (updating) return;
        manager.setCurrentAudioDeviceType (typeBox.getText(), true);
        refreshAll();
    };
    outDeviceBox.onChange = [this]
    {
        if (updating) return;
        apply ([this] (AudioDeviceManager::AudioDeviceSetup& s)
        {
            s.outputDeviceName = outDeviceBox.getText();
            if (! separate) s.inputDeviceName = outDeviceBox.getText();
            s.useDefaultInputChannels = s.useDefaultOutputChannels = true;
        });
    };
    inDeviceBox.onChange = [this]
    {
        if (updating) return;
        apply ([this] (AudioDeviceManager::AudioDeviceSetup& s) { s.inputDeviceName = inDeviceBox.getText() == pl ("(brak)") ? String() : inDeviceBox.getText(); s.useDefaultInputChannels = true; });
    };
    rateBox.onChange = [this]
    {
        if (updating) return;
        apply ([this] (AudioDeviceManager::AudioDeviceSetup& s) { s.sampleRate = rateBox.getSelectedId(); });
    };
    bufferBox.onChange = [this]
    {
        if (updating) return;
        apply ([this] (AudioDeviceManager::AudioDeviceSetup& s) { s.bufferSize = bufferBox.getSelectedId(); });
    };
    panelBtn.onClick = [this]
    {
        if (auto* d = manager.getCurrentAudioDevice())
            if (d->hasControlPanel() && d->showControlPanel())
                manager.restartLastAudioDevice();
    };
    panelBtn.setTooltip (pl ("Otwiera panel sterownika karty (np. ustawienia RME)"));
    resetBtn.onClick = [this] { manager.restartLastAudioDevice(); refreshAll(); };
    resetBtn.setTooltip (pl ("Zamyka i otwiera urządzenie ponownie - czasem potrzebne po zmianach w panelu sterownika"));
    manager.addChangeListener (this);
    refreshAll();
}

AudioDevicePanel::~AudioDevicePanel() { manager.removeChangeListener (this); }

void AudioDevicePanel::changeListenerCallback (ChangeBroadcaster*) { refreshAll(); }

void AudioDevicePanel::apply (const std::function<void (AudioDeviceManager::AudioDeviceSetup&)>& change)
{
    auto setup = manager.getAudioDeviceSetup();
    change (setup);
    error = manager.setAudioDeviceSetup (setup, true);
    refreshAll();
}

void AudioDevicePanel::toggleChannel (bool input, int index)
{
    apply ([input, index] (AudioDeviceManager::AudioDeviceSetup& s)
    {
        auto& bits = input ? s.inputChannels : s.outputChannels;
        if (input) s.useDefaultInputChannels = false; else s.useDefaultOutputChannels = false;
        bits.setBit (index, ! bits[index]);
    });
}

void AudioDevicePanel::refreshAll()
{
    const ScopedValueSetter<bool> guard (updating, true);
    typeBox.clear (dontSendNotification);
    int id = 1;
    for (auto* t : manager.getAvailableDeviceTypes()) typeBox.addItem (t->getTypeName(), id++);
    typeBox.setText (manager.getCurrentAudioDeviceType(), dontSendNotification);

    auto* type = manager.getCurrentDeviceTypeObject();
    separate = type != nullptr && type->hasSeparateInputsAndOutputs();
    const auto setup = manager.getAudioDeviceSetup();
    outDeviceBox.clear (dontSendNotification);
    inDeviceBox.clear (dontSendNotification);
    if (type != nullptr)
    {
        id = 1;
        for (const auto& n : type->getDeviceNames (false)) outDeviceBox.addItem (n, id++);
        id = 1;
        inDeviceBox.addItem (pl ("(brak)"), id++);
        for (const auto& n : type->getDeviceNames (true)) inDeviceBox.addItem (n, id++);
    }
    outDeviceBox.setText (setup.outputDeviceName, dontSendNotification);
    inDeviceBox.setText (setup.inputDeviceName.isEmpty() ? pl ("(brak)") : setup.inputDeviceName, dontSendNotification);
    inDeviceBox.setVisible (separate);

    rateBox.clear (dontSendNotification);
    bufferBox.clear (dontSendNotification);
    if (auto* d = manager.getCurrentAudioDevice())
    {
        for (double r : d->getAvailableSampleRates()) rateBox.addItem (String (roundToInt (r)) + " Hz", roundToInt (r));
        rateBox.setSelectedId (roundToInt (d->getCurrentSampleRate()), dontSendNotification);
        const double fs = jmax (1.0, d->getCurrentSampleRate());
        for (int b : d->getAvailableBufferSizes())
            bufferBox.addItem (samplesPl (b) + " (" + String (1000.0 * b / fs, 1).replaceCharacter ('.', ',') + " ms)", b);
        bufferBox.setSelectedId (d->getCurrentBufferSizeSamples(), dontSendNotification);
        outList->set (d->getOutputChannelNames(), d->getActiveOutputChannels());
        inList->set (d->getInputChannelNames(), d->getActiveInputChannels());
        panelBtn.setEnabled (d->hasControlPanel());
    }
    else
    {
        outList->set ({}, {});
        inList->set ({}, {});
        panelBtn.setEnabled (false);
    }
    resized();
    repaint();
}

void AudioDevicePanel::themeChanged() { repaint(); }

void AudioDevicePanel::resized()
{
    auto r = getLocalBounds().reduced (14, 12);
    const int labelW = 128;
    auto row = [&r] (int h) { auto x = r.removeFromTop (h); r.removeFromTop (5); return x; };
    rowType = row (26);
    typeBox.setBounds (rowType.withTrimmedLeft (labelW));
    rowOut = row (26);
    outDeviceBox.setBounds (rowOut.withTrimmedLeft (labelW));
    if (separate)
    {
        rowIn = row (26);
        inDeviceBox.setBounds (rowIn.withTrimmedLeft (labelW));
    }
    else rowIn = {};
    rowRate = row (26);
    auto rr = rowRate.withTrimmedLeft (labelW);
    rateBox.setBounds (rr.removeFromLeft (rr.getWidth() / 2 - 3));
    rr.removeFromLeft (6);
    bufferBox.setBounds (rr);
    auto btns = row (30);
    panelBtn.setBounds (btns.removeFromLeft (btns.getWidth() / 2).reduced (2, 0));
    resetBtn.setBounds (btns.reduced (2, 0));
    errorArea = r.removeFromBottom (error.isNotEmpty() ? 18 : 0);
    r.removeFromTop (18);
    outListArea = r.removeFromLeft (r.getWidth() / 2 - 4);
    r.removeFromLeft (8);
    inListArea = r;
    outList->setBounds (outListArea.reduced (2));
    inList->setBounds (inListArea.reduced (2));
}

void AudioDevicePanel::paint (Graphics& g)
{
    glassAreas.clear();      // no glass in front of controls that are clicked
    render::drawDisplayWindow (g, getLocalBounds().toFloat(), th, kGreen);
    auto label = [&] (Rectangle<int> r, const String& t)
    {
        if (! r.isEmpty()) render::drawGlowText (g, t, r.withWidth (124).toFloat(), mfont (11.0f, true), kGreen, Justification::centredLeft, 0.5f);
    };
    label (rowType, pl ("STEROWNIK"));
    label (rowOut, separate ? pl ("WYJŚCIE") : pl ("URZĄDZENIE"));
    label (rowIn, pl ("WEJŚCIE"));
    label (rowRate, pl ("CZĘST. / BUFOR"));
    render::drawGlowText (g, pl ("KANAŁY WYJŚCIOWE (klik: wł./wył.)"), Rectangle<float> (static_cast<float> (outListArea.getX()), static_cast<float> (outListArea.getY() - 17), static_cast<float> (outListArea.getWidth()), 14.0f),
                          mfont (10.5f, true), kGreen, Justification::centredLeft, 0.5f);
    render::drawGlowText (g, pl ("KANAŁY WEJŚCIOWE (klik: wł./wył.)"), Rectangle<float> (static_cast<float> (inListArea.getX()), static_cast<float> (inListArea.getY() - 17), static_cast<float> (inListArea.getWidth()), 14.0f),
                          mfont (10.5f, true), kGreen, Justification::centredLeft, 0.5f);
    for (auto a : { outListArea, inListArea })
    {
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (a.toFloat(), 4.0f);
        g.setColour (kGreen.withAlpha (0.25f));
        g.drawRoundedRectangle (a.toFloat(), 4.0f, 1.0f);
    }
    if (error.isNotEmpty())
        render::drawGlowText (g, error, errorArea.toFloat(), mfont (10.5f, true), kRed, Justification::centredLeft, 0.5f);
}

//==============================================================================
SettingsPage::SettingsPage (MateoProcessor& p) : proc (p)
{
    if (auto* dm = proc.deviceManager())
    {
        devicePanel = std::make_unique<AudioDevicePanel> (*dm);
        addAndMakeVisible (*devicePanel);
    }
    if (auto* v = proc.standaloneMuteInput())
    {
        muteInputBtn.getToggleStateValue().referTo (*v);
        addAndMakeVisible (muteInputBtn);
    }
    muteInputBtn.setTooltip (pl ("Gdy włączone, wejście karty nie trafia do wtyczki (chroni przed sprzężeniem mikrofon - głośniki)"));

    auto& gs = GlobalSettings::get();
    for (auto* l : { &outLabel, &inLabel, &levelLabel, &targetLabel, &customLabel, &tpLabel }) addAndMakeVisible (l);
    outLabel.setText (pl ("WYJŚCIE PĘTLI (wolne wyjście A16)"), dontSendNotification);
    inLabel.setText (pl ("WEJŚCIE PĘTLI (wolne wejście A16)"), dontSendNotification);
    levelLabel.setText (pl ("POZIOM SYGNAŁU TESTOWEGO"), dontSendNotification);
    targetLabel.setText (pl ("CEL GŁOŚNOŚCI NA MIERNIKACH"), dontSendNotification);
    customLabel.setText (pl ("WŁASNY CEL"), dontSendNotification);
    tpLabel.setText (pl ("PRÓG TRUE PEAK (ostrzeżenie)"), dontSendNotification);

    for (auto* b : { &outBox, &inBox }) addAndMakeVisible (b);
    outBox.onChange = [this] { GlobalSettings::get().setLoopbackChoice (outBox.getSelectedId() - 1, inBox.getSelectedId() - 1, level.getValue()); };
    inBox.onChange = outBox.onChange;

    level.setRange (-40.0, -12.0, 1.0);
    level.setValue (gs.loopbackLevelDb(), dontSendNotification);
    level.setTextValueSuffix (" dBFS");
    level.setTextBoxStyle (Slider::TextBoxRight, false, 78, 22);
    level.onValueChange = [this] { GlobalSettings::get().setLoopbackChoice (outBox.getSelectedId() - 1, inBox.getSelectedId() - 1, level.getValue()); };
    addAndMakeVisible (level);

    startBtn.onClick = [this] { startTest(); };
    stopBtn.onClick = [this] { proc.loopback().stop(); testMessage = pl ("Test przerwany."); repaint(); };
    startBtn.setTooltip (pl ("Gra sweep na wyjściu pętli i nagrywa go na wejściu pętli. Wtyczka jest w tym czasie wyciszona."));
    addAndMakeVisible (startBtn);
    addAndMakeVisible (stopBtn);
    addAndMakeVisible (bar);

    targetBox.addItemList ({ pl ("EBU R128: -23 LUFS"), pl ("STREAMING: -14 LUFS"), pl ("WŁASNY CEL") }, 1);
    targetBox.setSelectedItemIndex (gs.loudnessTargetMode(), dontSendNotification);
    targetBox.onChange = [this] { GlobalSettings::get().setLoudnessTarget (targetBox.getSelectedItemIndex(), customTarget.getValue()); };
    addAndMakeVisible (targetBox);
    customTarget.setRange (-36.0, -6.0, 0.5);
    customTarget.setValue (gs.customTargetLufs(), dontSendNotification);
    customTarget.setTextValueSuffix (" LUFS");
    customTarget.setTextBoxStyle (Slider::TextBoxRight, false, 88, 22);
    customTarget.onValueChange = [this] { GlobalSettings::get().setLoudnessTarget (targetBox.getSelectedItemIndex(), customTarget.getValue()); };
    addAndMakeVisible (customTarget);
    tpCeiling.setRange (-6.0, 0.0, 0.1);
    tpCeiling.setValue (gs.truePeakCeiling(), dontSendNotification);
    tpCeiling.setTextValueSuffix (" dBTP");
    tpCeiling.setTextBoxStyle (Slider::TextBoxRight, false, 88, 22);
    tpCeiling.onValueChange = [this] { GlobalSettings::get().setTruePeakCeiling (tpCeiling.getValue()); };
    addAndMakeVisible (tpCeiling);

    for (auto* s : { &level, &customTarget, &tpCeiling }) s->sendLookAndFeelChange();
    rebuildChannelLists();
}

SettingsPage::~SettingsPage() = default;

void SettingsPage::themeChanged()
{
    if (devicePanel != nullptr) devicePanel->setTheme (th);
    for (auto* l : { &outLabel, &inLabel, &levelLabel, &targetLabel, &customLabel, &tpLabel })
    {
        l->setFont (mfont (11.0f, true));
        l->setColour (Label::textColourId, th.text);
    }
    muteInputBtn.setColour (ToggleButton::tickColourId, kAmber);
    muteInputBtn.setColour (ToggleButton::textColourId, th.text);
    startBtn.setColour (TextButton::buttonOnColourId, kBlue);
}

void SettingsPage::rebuildChannelLists()
{
    auto* dm = proc.deviceManager();
    auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
    shownDevice = dev;
    const auto outs = dev != nullptr ? dev->getOutputChannelNames() : StringArray();
    const auto ins = dev != nullptr ? dev->getInputChannelNames() : StringArray();
    shownOut = outs;
    shownIn = ins;
    const auto activeOut = dev != nullptr ? dev->getActiveOutputChannels() : BigInteger();
    const auto activeIn = dev != nullptr ? dev->getActiveInputChannels() : BigInteger();
    auto fill = [] (ComboBox& b, const StringArray& names, const BigInteger& active, int want)
    {
        b.clear (dontSendNotification);
        for (int i = 0; i < names.size(); ++i)
            b.addItem (String (i + 1) + ": " + names[i] + (active[i] ? String() : pl ("  (wyłączony)")), i + 1);
        if (want >= 0 && want < names.size()) b.setSelectedId (want + 1, dontSendNotification);
        b.setTextWhenNothingSelected (names.isEmpty() ? pl ("brak urządzenia") : pl ("wybierz kanał"));
    };
    auto& gs = GlobalSettings::get();
    fill (outBox, outs, activeOut, gs.loopbackOutChannel());
    fill (inBox, ins, activeIn, gs.loopbackInChannel());
}

void SettingsPage::startTest()
{
    auto* dm = proc.deviceManager();
    if (dm == nullptr) { testMessage = pl ("Test pętli działa w programie Standalone."); repaint(); return; }
    String err;
    if (outBox.getSelectedId() <= 0 || inBox.getSelectedId() <= 0) { testMessage = pl ("Wybierz wyjście i wejście pętli."); repaint(); return; }
    if (proc.acoustic().busy()) { testMessage = pl ("Trwa pomiar w ACOUSTIC LAB - poczekaj na jego koniec."); repaint(); return; }
    GlobalSettings::get().setLoopbackChoice (outBox.getSelectedId() - 1, inBox.getSelectedId() - 1, level.getValue());
    if (! proc.loopback().start (*dm, outBox.getSelectedId() - 1, inBox.getSelectedId() - 1, level.getValue(), err))
        testMessage = err;
    else
        testMessage = pl ("Trwa test: sweep 20 Hz - 20 kHz, 3 s ...");
    repaint();
}

void SettingsPage::refresh (engine::AnalogEngine&)
{
    auto* dm = proc.deviceManager();
    auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
    if (dev != shownDevice || (dev != nullptr && (dev->getOutputChannelNames() != shownOut || dev->getInputChannelNames() != shownIn)))
        rebuildChannelLists();
    const auto st = proc.loopback().state();
    progress = dm == nullptr ? 0.0 : (st == LoopbackRunner::State::Running ? proc.loopback().progress() : (st == LoopbackRunner::State::Idle ? 0.0 : 1.0));
    startBtn.setEnabled (dm != nullptr && st != LoopbackRunner::State::Running);
    stopBtn.setEnabled (st == LoopbackRunner::State::Running);
    outBox.setEnabled (dm != nullptr && st != LoopbackRunner::State::Running);
    inBox.setEnabled (outBox.isEnabled());
    level.setEnabled (outBox.isEnabled());
    customTarget.setEnabled (targetBox.getSelectedItemIndex() == 2);
    if (dm != nullptr && (st == LoopbackRunner::State::Done || st == LoopbackRunner::State::Failed))
        testMessage = String::fromUTF8 (proc.loopback().result().message.c_str());
    repaint();
}

void SettingsPage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 39 / 100);
    r.removeFromLeft (8);
    col2 = r.removeFromLeft (r.getWidth() * 58 / 100);
    r.removeFromLeft (8);
    col3 = r;

    auto a = col1.reduced (16, 30);
    if (devicePanel != nullptr)
    {
        selectorArea = a.removeFromTop (a.getHeight() * 62 / 100);
        devicePanel->setBounds (selectorArea);
        a.removeFromTop (6);
    }
    else selectorArea = {};
    if (muteInputBtn.isVisible()) { muteInputBtn.setBounds (a.removeFromTop (28)); a.removeFromTop (4); }
    deviceInfo = a;

    auto b = col2.reduced (16, 30);
    auto row = [&b] (int h) { auto x = b.removeFromTop (h); b.removeFromTop (4); return x; };
    outLabel.setBounds (row (16));
    outBox.setBounds (row (28));
    inLabel.setBounds (row (16));
    inBox.setBounds (row (28));
    levelLabel.setBounds (row (16));
    level.setBounds (row (26));
    auto btns = row (36);
    startBtn.setBounds (btns.removeFromLeft (btns.getWidth() * 2 / 3).reduced (2));
    stopBtn.setBounds (btns.reduced (2));
    bar.setBounds (row (18));
    loopInfo = b.removeFromTop (196);
    b.removeFromTop (8);
    impulseArea = b;

    auto c = col3.reduced (16, 30);
    targetLabel.setBounds (c.removeFromTop (16));
    targetBox.setBounds (c.removeFromTop (28));
    c.removeFromTop (6);
    customLabel.setBounds (c.removeFromTop (16));
    customTarget.setBounds (c.removeFromTop (26));
    c.removeFromTop (6);
    tpLabel.setBounds (c.removeFromTop (16));
    tpCeiling.setBounds (c.removeFromTop (26));
    c.removeFromTop (8);
    prefsInfo = c.removeFromTop (110);
    c.removeFromTop (10);
    aboutArea = c;
}

void SettingsPage::drawImpulse (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    render::drawGlowText (g, pl ("ODPOWIEDŹ IMPULSOWA PĘTLI (wokół szczytu)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (11.0f, true), kBlue, Justification::topLeft, 0.7f);
    auto plot = inner.reduced (40.0f, 24.0f).withTrimmedTop (6.0f);
    const auto st = proc.loopback().state();
    const auto& res = proc.loopback().result();
    g.setFont (mfont (9.5f, true));
    for (double db : { 0.0, -30.0, -60.0, -90.0, -120.0 })
    {
        const float y = plot.getY() + plot.getHeight() * static_cast<float> (-db / 120.0);
        g.setColour (th.screenGrid.withAlpha (0.7f));
        g.drawHorizontalLine (roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (String (roundToInt (db)), Rectangle<float> (inner.getX() + 2.0f, y - 7.0f, 34.0f, 14.0f), Justification::centredRight);
    }
    if (proc.deviceManager() == nullptr || (st != LoopbackRunner::State::Done && st != LoopbackRunner::State::Failed) || res.impulseDb.empty())
    {
        render::drawGlowText (g, proc.deviceManager() == nullptr ? pl ("test pętli działa w programie Standalone") : pl ("uruchom test, żeby zobaczyć odpowiedź pętli"),
                              plot, mfont (11.5f, true), kBlue, Justification::centred, 0.4f);
        return;
    }
    const int nPts = static_cast<int> (res.impulseDb.size());
    const double fs = proc.loopback().sampleRate();
    Path p;
    for (int i = 0; i < nPts; ++i)
    {
        const float x = plot.getX() + plot.getWidth() * static_cast<float> (i) / static_cast<float> (nPts - 1);
        const float y = plot.getY() + plot.getHeight() * jlimit (0.0f, 1.0f, -res.impulseDb[static_cast<size_t> (i)] / 120.0f);
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (kBlue.withAlpha (0.25f));
    g.strokePath (p, PathStrokeType (4.0f));
    g.setColour (kBlue.brighter (0.3f));
    g.strokePath (p, PathStrokeType (1.4f));
    const float xp = plot.getX() + plot.getWidth() * static_cast<float> (res.impulsePeakIndex) / static_cast<float> (nPts - 1);
    g.setColour (kAmber);
    g.drawVerticalLine (roundToInt (xp), plot.getY(), plot.getBottom());
    const double halfMs = 1000.0 * (nPts / 2) / jmax (1.0, fs);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.drawText ("-" + n2 (halfMs, 1) + " ms", Rectangle<float> (plot.getX(), plot.getBottom() + 2.0f, 70.0f, 12.0f), Justification::centredLeft);
    g.drawText ("+" + n2 (halfMs, 1) + " ms", Rectangle<float> (plot.getRight() - 70.0f, plot.getBottom() + 2.0f, 70.0f, 12.0f), Justification::centredRight);
    g.drawText (samplesPl (res.latencySamples, 2), Rectangle<float> (xp + 6.0f, plot.getY(), 140.0f, 12.0f), Justification::centredLeft);
}

void SettingsPage::paint (Graphics& g)
{
    auto* dm = proc.deviceManager();
    plate (g, col1, th, dm != nullptr ? pl ("URZĄDZENIE AUDIO (STANDALONE)") : pl ("URZĄDZENIE AUDIO"), kGreen, 101);
    plate (g, col2, th, pl ("TEST PĘTLI ZWROTNEJ (KABEL WYJŚCIE A16 → WEJŚCIE A16)"), kBlue, 103);
    plate (g, col3, th, pl ("PREFERENCJE"), kAmber, 105);


    // device / host information
    {
        auto inner = render::drawDisplayWindow (g, deviceInfo.toFloat(), th, kGreen);
        StringArray ls;
        auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
        if (dm != nullptr && dev != nullptr)
        {
            const double fs = dev->getCurrentSampleRate();
            const int bs = dev->getCurrentBufferSizeSamples();
            const int li = dev->getInputLatencyInSamples(), lo = dev->getOutputLatencyInSamples();
            ls.add (pl ("sterownik: ") + dev->getTypeName() + "   " + dev->getName());
            ls.add (pl ("częstotliwość: ") + String (roundToInt (fs)) + pl (" Hz    bufor: ") + samplesPl (bs) + " (" + n2 (1000.0 * bs / jmax (1.0, fs), 2) + " ms)");
            ls.add (pl ("opóźnienie sterownika: wej. ") + String (li) + pl (" + wyj. ") + String (lo) + " = " + samplesPl (li + lo) + " (" + n2 (1000.0 * (li + lo) / jmax (1.0, fs), 2) + " ms)");
            ls.add (pl ("kanały aktywne: wej. ") + String (dev->getActiveInputChannels().countNumberOfSetBits()) + " / " + String (dev->getInputChannelNames().size())
                    + pl (", wyj. ") + String (dev->getActiveOutputChannels().countNumberOfSetBits()) + " / " + String (dev->getOutputChannelNames().size()));
            ls.add (pl ("obciążenie CPU: ") + n2 (100.0 * dm->getCpuUsage(), 1) + pl (" %    przerwy (dropouts): ") + String (jmax (0, dev->getXRunCount())));
           #if JUCE_ASIO
            ls.add (pl ("ASIO w tej kompilacji: TAK"));
           #else
            ls.add (pl ("ASIO w tej kompilacji: NIE (jak włączyć: README, M3.3)"));
           #endif
        }
        else if (dm != nullptr)
            ls.add (pl ("brak otwartego urządzenia - wybierz je wyżej"));
        else
        {
            ls.add (pl ("urządzeniem audio zarządza DAW (") + PluginHostType().getHostDescription() + ")");
            ls.add (pl ("częstotliwość: ") + String (roundToInt (proc.currentSampleRate())) + pl (" Hz    blok: ") + samplesPl (proc.getBlockSize()));
            ls.add (pl ("układ kanałów: ") + proc.busLayoutName());
            ls.add (pl ("opóźnienie zgłaszane do DAW: ") + samplesPl (proc.getLatencySamples()));
            ls.add (pl ("eksport offline w tej chwili: ") + (proc.isNonRealtime() ? pl ("TAK") : pl ("NIE")));
            ls.add (pl ("karta, ASIO i test pętli: w programie Standalone"));
        }
        lines (g, inner.reduced (14.0f, 10.0f), ls, kGreen);
    }

    // loopback results
    {
        auto inner = render::drawDisplayWindow (g, loopInfo.toFloat(), th, kBlue);
        const auto st = proc.loopback().state();
        StringArray ls;
        const bool fresh = dm != nullptr && (st == LoopbackRunner::State::Done || st == LoopbackRunner::State::Failed);
        if (dm == nullptr) ls.add (pl ("Test pętli działa w programie Standalone (bezpośredni dostęp do karty)."));
        else if (testMessage.isNotEmpty()) ls.add (testMessage);
        else ls.add (pl ("Połącz kablem wolne wyjście A16 z wolnym wejściem A16 i uruchom test."));
        Colour c = kBlue;
        if (fresh)
        {
            const auto& r = proc.loopback().result();
            const double fs = proc.loopback().sampleRate();
            if (r.ok || r.latencySamples > 0.0)
            {
                ls.add (pl ("opóźnienie w obiegu: ") + samplesPl (r.latencySamples, 2) + " = " + n2 (r.latencyMs, 3) + " ms");
                if (auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr)
                {
                    const int rep = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
                    ls.add (pl ("zgłaszane przez sterownik: ") + samplesPl (rep) + pl (", różnica ") + n2 (r.latencySamples - rep, 1));
                }
                ls.add (pl ("wzmocnienie pętli: ") + n2 (r.gainDb, 2) + pl (" dB    polaryzacja: ") + (r.inverted ? pl ("ODWRÓCONA") : pl ("zgodna")));
                ls.add (pl ("szum na wejściu: ") + n2 (r.noiseFloorDbfs, 1) + pl (" dBFS    odstęp S/N: ") + n2 (r.snrDb, 1) + " dB");
                ls.add (pl ("szczyt nagrania: ") + n2 (r.peakDbfs, 1) + pl (" dBFS    częstotliwość: ") + String (roundToInt (fs)) + " Hz");
            }
            c = r.ok ? kGreen : kRed;
        }
        else
        {
            const auto rec = GlobalSettings::get().loopback();
            if (rec.valid)
            {
                ls.add (pl ("ostatni zapisany pomiar (") + rec.when + "):");
                ls.add (samplesPl (rec.latencySamples, 2) + pl (" przy ") + String (roundToInt (rec.sampleRate)) + pl (" Hz, wzmocnienie ") + n2 (rec.gainDb, 2) + " dB");
                ls.add (rec.device);
            }
            ls.add (pl ("UWAGA: nie wybieraj wyjść podłączonych do monitorów."));
        }
        lines (g, inner.reduced (14.0f, 10.0f), ls, c);
    }
    drawImpulse (g, impulseArea.toFloat());

    // preferences and information
    {
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        g.setColour (darkPlate ? th.text.withAlpha (0.85f) : th.text);
        g.setFont (mfont (11.5f));
        g.drawFittedText (pl ("Cel głośności pojawia się jako jasny znacznik na paskach M i S w MONITORING. "
                              "Wartości True Peak powyżej progu świecą na czerwono, do 2 dB poniżej na pomarańczowo. "
                              "Ustawienia są wspólne dla wszystkich instancji i programu Standalone."),
                          prefsInfo, Justification::topLeft, 7);
        auto inner = render::drawDisplayWindow (g, aboutArea.toFloat(), th, kAmber);
        StringArray ls { pl ("M∞ MATEO INFINITY PRO ") + String (MATEO_VERSION),
                         pl ("format: ") + formatName (proc.wrapperType),
                         pl ("ID wtyczki: Mteo / Mesp (jak w 1.x / 2.x)"),
                         pl ("silnik: C++17, 64-bit, JUCE ") + String (JUCE_MAJOR_VERSION) + "." + String (JUCE_MINOR_VERSION) + "." + String (JUCE_BUILDNUMBER),
                         pl ("plik ustawień:") };
        lines (g, inner.reduced (12.0f, 10.0f), ls, kAmber, 11.0f);
        g.setFont (mfont (10.0f, true));
        g.setColour (Colours::white.withAlpha (0.7f));
        g.drawFittedText (GlobalSettings::get().file().getFullPathName(), inner.reduced (12.0f, 10.0f).withTrimmedTop (5 * 17.0f).toNearestInt(), Justification::topLeft, 3, 0.8f);
    }
}

} // namespace mateo::gui
