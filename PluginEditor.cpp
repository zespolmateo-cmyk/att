// M∞ Mateo Infinity Pro - editor implementation
#include "PluginEditor.h"
#include "Presets.h"
#include "Gui/Logo.h"

using namespace mateo;
using namespace mateo::gui;
using namespace juce;

namespace
{
    File userPresetFolder()
    {
        auto f = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Mateo Engineering Studio Pro").getChildFile ("Presets");   // folder kept from 1.x / 2.x
        f.createDirectory();
        return f;
    }

    void drawCaseCheek (Graphics& g, Rectangle<float> r, const Theme& th, int seed)
    {
        if (th.woodCase)
        {
            const auto light = th.sideA.brighter (0.25f), dark = th.sideB.darker (0.2f);
            g.setOpacity (1.0f);
            g.drawImageAt (render::walnut (static_cast<int> (r.getWidth()), static_cast<int> (r.getHeight()), light, dark, seed), static_cast<int> (r.getX()), static_cast<int> (r.getY()));
            // varnish: rounded edge highlights
            ColourGradient varnish (Colours::white.withAlpha (0.16f), r.getX(), r.getY(), Colours::transparentWhite, r.getX() + r.getWidth() * 0.45f, r.getY(), false);
            g.setGradientFill (varnish);
            g.fillRect (r);
            ColourGradient edge (Colours::transparentBlack, r.getRight() - r.getWidth() * 0.4f, r.getY(), Colours::black.withAlpha (0.45f), r.getRight(), r.getY(), false);
            g.setGradientFill (edge);
            g.fillRect (r);
        }
        else
        {
            g.setOpacity (1.0f);
            g.drawImageAt (render::brushedMetal (static_cast<int> (r.getWidth()), static_cast<int> (r.getHeight()), th.sideA.brighter (0.3f), seed, true),
                           static_cast<int> (r.getX()), static_cast<int> (r.getY()));
            ColourGradient edge (Colours::white.withAlpha (0.12f), r.getX(), r.getY(), Colours::black.withAlpha (0.4f), r.getRight(), r.getY(), false);
            g.setGradientFill (edge);
            g.fillRect (r);
        }
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawRect (r, 1.0f);
    }

    Colour mainPlateColour (const Theme& th)
    {
        if (th.neon) return Colour (0xff0e0c1a);
        if (th.name == "Modern") return Colour (0xff2b2f35);
        if (th.name == "Dark") return Colour (0xff17181b);
        if (th.name == "Custom") return th.panel.darker (0.75f);
        return Colour (0xff332b25);
    }

    class ColourPickerPanel : public Component, private ChangeListener
    {
    public:
        ColourPickerPanel (Colour initial, std::function<void (Colour)> cb) : callback (std::move (cb))
        {
            selector.setCurrentColour (initial, dontSendNotification);
            selector.addChangeListener (this);
            addAndMakeVisible (selector);
            setSize (300, 300);
        }
        ~ColourPickerPanel() override { selector.removeChangeListener (this); }
        void resized() override { selector.setBounds (getLocalBounds()); }

    private:
        void changeListenerCallback (ChangeBroadcaster*) override { if (callback) callback (selector.getCurrentColour()); }
        ColourSelector selector { ColourSelector::showColourAtTop | ColourSelector::showSliders | ColourSelector::showColourspace };
        std::function<void (Colour)> callback;
    };

    class CustomThemePanel : public Component, private ChangeListener
    {
    public:
        CustomThemePanel (ValueTree uiTree, std::function<void()> cb) : ui (uiTree), callback (std::move (cb))
        {
            panelSel.setCurrentColour (Colour::fromString (ui.getProperty ("customPanel", "ff3a3f4a").toString()), dontSendNotification);
            accentSel.setCurrentColour (Colour::fromString (ui.getProperty ("customAccent", "ff7cf06b").toString()), dontSendNotification);
            panelSel.addChangeListener (this);
            accentSel.addChangeListener (this);
            metal.setToggleState (static_cast<bool> (ui.getProperty ("customMetal", false)), dontSendNotification);
            metal.onClick = [this] { ui.setProperty ("customMetal", metal.getToggleState(), nullptr); if (callback) callback(); };
            for (auto* c : std::initializer_list<Component*> { &panelSel, &accentSel, &metal, &l1, &l2 }) addAndMakeVisible (c);
            l1.setText ("PANEL", dontSendNotification); l2.setText (pl ("AKCENT / PODŚWIETLENIE"), dontSendNotification);
            setSize (560, 330);
        }
        ~CustomThemePanel() override { panelSel.removeChangeListener (this); accentSel.removeChangeListener (this); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6);
            metal.setBounds (r.removeFromBottom (28));
            auto left = r.removeFromLeft (r.getWidth() / 2);
            l1.setBounds (left.removeFromTop (18)); panelSel.setBounds (left.reduced (2));
            l2.setBounds (r.removeFromTop (18)); accentSel.setBounds (r.reduced (2));
        }

    private:
        void changeListenerCallback (ChangeBroadcaster*) override
        {
            ui.setProperty ("customPanel", panelSel.getCurrentColour().toString(), nullptr);
            ui.setProperty ("customAccent", accentSel.getCurrentColour().toString(), nullptr);
            if (callback) callback();
        }
        ValueTree ui;
        std::function<void()> callback;
        ColourSelector panelSel { ColourSelector::showColourAtTop | ColourSelector::showSliders | ColourSelector::showColourspace };
        ColourSelector accentSel { ColourSelector::showColourAtTop | ColourSelector::showSliders | ColourSelector::showColourspace };
        ToggleButton metal { pl ("Metalowa obudowa zamiast drewnianej") };
        Label l1, l2;
    };
}

//==============================================================================
class MateoEditor::Content : public Component
{
public:
    Content (MateoEditor& ed, MateoProcessor& p) : studio (p), editor (ed), proc (p), chain (p), matrix (p), dnaPage (p), space (p), lab (p), circuitLab (p), schematic (p), workshop (p), calibration (p), environment (p),
                                                   monitoring (p), reference (p), acousticLab (p), settings (p), headphoneLab (p), analyzerLab (p), spatialLab (p)
    {
        modeBox.addItemList ({ pl ("POJEDYNCZE URZĄDZENIE"), pl ("PEŁNY TOR ANALOGOWY"), pl ("MATRYCA ANALOGOWA") }, 1);
        modelBox.addItemList (params::modelNames(), 1);
        osBox.addItemList ({ pl ("NADPRÓBK. x1"), pl ("NADPRÓBK. x2"), pl ("NADPRÓBK. x4"), pl ("NADPRÓBK. x8"), pl ("NADPRÓBK. x16"), pl ("NADPRÓBK. x32") }, 1);
        qualityBox.addItemList ({ "EKO", pl ("WYSOKA JAKOŚĆ") }, 1);
        autoGainBox.addItemList ({ pl ("AUTO GAIN WYŁ."), "AUTO GAIN STATYCZNY", pl ("DOPASOWANIE GŁOŚNOŚCI") }, 1);
        themeBox.addItemList (themeNames(), 1);
        modeAttach = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, params::kMode, modeBox);
        modelAttach = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, params::kModel, modelBox);
        osAttach = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, params::kOversampling, osBox);
        qualityAttach = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, params::kQuality, qualityBox);
        autoAttach = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, params::kAutoGain, autoGainBox);
        bypass.setClickingTogglesState (true);
        bypassAttach = std::make_unique<APVTS::ButtonAttachment> (p.apvts, params::kBypass, bypass);
        osBox.setTooltip (pl ("x16 / x32 są przeznaczone do zgrywania offline (duże obciążenie CPU)"));
        autoGainBox.setTooltip (pl ("Statyczny: wysterowanie kompensowane na wyjściu. Dopasowanie głośności: powolne dopasowanie RMS do sygnału suchego (testy w ciemno)."));

        themeBox.setSelectedItemIndex (static_cast<int> (proc.uiState.getProperty ("theme", 0)), dontSendNotification);
        themeBox.onChange = [this] { proc.uiState.setProperty ("theme", themeBox.getSelectedItemIndex(), nullptr); editor.applyTheme (themeBox.getSelectedItemIndex()); };
        colours.onClick = [this] { editor.openCustomThemeEditor(); };
        colours.setTooltip (pl ("Kolory własnego motywu"));

        for (int i = 0; i < 2; ++i)
        {
            auto& b = i == 0 ? aBtn : bBtn;
            b.setClickingTogglesState (false);
            b.onClick = [this, i] { proc.selectSnapshot (i); blindText.clear(); };
        }
        xBtn.onClick = [this] { proc.startBlindTest(); blindText = "X = ?"; };
        revealBtn.onClick = [this] { if (proc.isBlind() || blindText == "X = ?") blindText = proc.revealBlind(); };
        copyBtn.onClick = [this] { proc.copySnapshot (proc.activeSnapshot(), 1 - proc.activeSnapshot()); };
        aBtn.setTooltip (pl ("Migawka ustawień A")); bBtn.setTooltip (pl ("Migawka ustawień B"));
        xBtn.setTooltip (pl ("Test w ciemno: losowo A lub B, z dopasowaniem głośności")); copyBtn.setTooltip (pl ("Kopiuj aktywną migawkę do drugiej"));
        bypass.setTooltip (pl ("Obejście (bypass) - sygnał bit w bit, z zachowaniem latencji"));

        refreshPresets();
        presetBox.onChange = [this]
        {
            const int idx = presetBox.getSelectedItemIndex();
            const int nf = static_cast<int> (presets::factory().size());
            if (idx < 0) return;
            if (idx < nf) proc.setCurrentProgram (idx);
            else if (idx - nf < userPresets.size()) proc.loadPresetFromFile (userPresets[idx - nf]);
        };
        savePreset.onClick = [this]
        {
            chooser = std::make_unique<FileChooser> ("Zapisz preset", userPresetFolder().getChildFile (pl ("Mój układ.mesp")), "*.mesp");
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f == File()) return;
                proc.savePresetToFile (f.withFileExtension ("mesp"));
                refreshPresets();
            });
        };
        loadPreset.onClick = [this]
        {
            chooser = std::make_unique<FileChooser> ("Wczytaj preset", userPresetFolder(), "*.mesp");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile()) proc.loadPresetFromFile (f);
            });
        };

        for (auto* c : std::initializer_list<Component*> { &modeBox, &modelBox, &osBox, &qualityBox, &autoGainBox, &themeBox, &colours, &bypass,
                                                           &aBtn, &bBtn, &xBtn, &revealBtn, &copyBtn, &presetBox, &savePreset, &loadPreset })
            addAndMakeVisible (c);

        studio.onColourRequest = [this] (int dev, Component* anchor) { editor.openColourPicker (dev, anchor); };
        tabs.addTab ("STUDIO", Colours::transparentBlack, &studio, false);
        tabs.addTab ("TOR", Colours::transparentBlack, &chain, false);
        tabs.addTab ("MATRYCA", Colours::transparentBlack, &matrix, false);
        tabs.addTab ("DNA", Colours::transparentBlack, &dnaPage, false);
        tabs.addTab (pl ("PRZESTRZEŃ"), Colours::transparentBlack, &space, false);
        tabs.addTab ("LAB", Colours::transparentBlack, &lab, false);
        tabs.addTab ("CIRCUIT LAB", Colours::transparentBlack, &circuitLab, false);
        tabs.addTab ("SCHEMAT", Colours::transparentBlack, &schematic, false);
        tabs.addTab ("WARSZTAT", Colours::transparentBlack, &workshop, false);
        tabs.addTab ("KALIBRACJA", Colours::transparentBlack, &calibration, false);
        tabs.addTab (pl ("ŚRODOWISKO"), Colours::transparentBlack, &environment, false);
        tabs.setTabBarDepth (34);
        tabs.setCurrentTabIndex (static_cast<int> (proc.uiState.getProperty ("tab", 0)));
        tabs.getTabbedButtonBar().addChangeListener (&tabListener);
        tabListener.onChange = [this] { proc.uiState.setProperty ("tab", tabs.getCurrentTabIndex(), nullptr); };
        addAndMakeVisible (tabs);

        // MASZYNA POMIAROWA: its own subpages; the ones of later stages are greyed out with the stage number
        mtabs.addTab ("MONITORING", Colours::transparentBlack, &monitoring, false);
        mtabs.addTab ("REFERENCE MATCH", Colours::transparentBlack, &reference, false);
        mtabs.addTab ("ACOUSTIC LAB", Colours::transparentBlack, &acousticLab, false);
        mtabs.addTab ("HEADPHONE LAB", Colours::transparentBlack, &headphoneLab, false);
        mtabs.addTab ("ANALYZER LAB", Colours::transparentBlack, &analyzerLab, false);
        mtabs.addTab ("SPATIAL LAB", Colours::transparentBlack, &spatialLab, false);
        mtabs.addTab ("USTAWIENIA", Colours::transparentBlack, &settings, false);
        mtabs.setTabBarDepth (34);
        mtabs.getTabbedButtonBar().getProperties().set ("wide", true);
        {
            const int mt = static_cast<int> (proc.uiState.getProperty ("mtab", 0));
            mtabs.setCurrentTabIndex (jlimit (0, 6, mt));
        }
        mtabs.getTabbedButtonBar().addChangeListener (&mtabListener);
        mtabListener.onChange = [this] { proc.uiState.setProperty ("mtab", mtabs.getCurrentTabIndex(), nullptr); };
        addChildComponent (mtabs);

        // machine selector: one button opens one machine
        for (auto* b : { &analogMachineBtn, &measureMachineBtn })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (5101);
            addAndMakeVisible (b);
        }
        analogMachineBtn.setTooltip (pl ("Symulator analogowy: 11 stron dotychczasowej wtyczki"));
        measureMachineBtn.setTooltip (pl ("Maszyna pomiarowa: monitoring, Reference Match i kolejne laboratoria (zmienia tylko widok, nie tryb dźwięku)"));
        analogMachineBtn.onClick = [this] { if (analogMachineBtn.getToggleState()) showMachine (0); };
        measureMachineBtn.onClick = [this] { if (measureMachineBtn.getToggleState()) showMachine (1); };

        // the mode of this instance: a separate switch, its state always visible
        for (auto* b : { &mixBtn, &monitorBtn })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (5102);
            addAndMakeVisible (b);
        }
        mixBtn.setTooltip (pl ("MIX: na ścieżce lub szynie miksu. Brzmienie trafia do eksportu, funkcje odsłuchowe są zablokowane."));
        monitorBtn.setTooltip (pl ("MONITOR: w Control Room (inserty monitora). Tylko odsłuch - nic nie trafia do eksportu."));
        mixBtn.onClick = [this] { if (mixBtn.getToggleState()) { proc.monitorState.mode = 0; proc.monitorState.listenReference = false; } };
        monitorBtn.onClick = [this] { if (monitorBtn.getToggleState()) proc.monitorState.mode = 1; };
        (proc.monitorState.mode.load() == 1 ? monitorBtn : mixBtn).setToggleState (true, dontSendNotification);

        showMachine (jlimit (0, 1, static_cast<int> (proc.uiState.getProperty ("machine", 0))));
    }

    ~Content() override
    {
        tabs.getTabbedButtonBar().removeChangeListener (&tabListener);
        mtabs.getTabbedButtonBar().removeChangeListener (&mtabListener);
    }

    void showMachine (int m)
    {
        proc.uiState.setProperty ("machine", m, nullptr);
        tabs.setVisible (m == 0);
        mtabs.setVisible (m == 1);
        (m == 0 ? analogMachineBtn : measureMachineBtn).setToggleState (true, dontSendNotification);
        repaint();
    }

    void setTheme (const Theme& t)
    {
        th = t;
        for (auto* pg : std::initializer_list<Page*> { &studio, &chain, &matrix, &dnaPage, &space, &lab, &circuitLab, &schematic, &workshop, &calibration, &environment, &monitoring, &reference, &acousticLab, &settings, &headphoneLab, &analyzerLab, &spatialLab }) pg->setTheme (t);
        for (auto* b : { &analogMachineBtn, &measureMachineBtn }) b->setColour (TextButton::buttonOnColourId, Colour (0xff2aa6ff));
        mixBtn.setColour (TextButton::buttonOnColourId, Colour (0xffffb02a));
        monitorBtn.setColour (TextButton::buttonOnColourId, Colour (0xff2aa6ff));
        bypass.setColour (TextButton::buttonOnColourId, Colour (0xffff3a2a));
        for (auto* b : { &aBtn, &bBtn, &xBtn }) b->setColour (TextButton::buttonOnColourId, t.accent2);
        colours.setVisible (t.name == themeNames()[4]);
        repaint();
    }

    void tick()
    {
        auto& e = proc.engine();
        auto& active = mtabs.isVisible() ? mtabs : tabs;
        if (auto* pg = dynamic_cast<Page*> (active.getCurrentContentComponent())) pg->refresh (e);
        const int mode = proc.monitorState.mode.load();
        if (mixBtn.getToggleState() != (mode == 0)) (mode == 0 ? mixBtn : monitorBtn).setToggleState (true, dontSendNotification);
        const int status = mode * 4 + (proc.monitorState.analogInMonitor.load() ? 2 : 0) + (proc.chain().referenceAudible.load() ? 1 : 0);
        ++blinkTick;
        if (status != shownStatus || (status & 2) != 0) { shownStatus = status; repaint (statusArea.expanded (4)); }
        proc.housekeeping();
        modelBox.setVisible (proc.currentEngineParams().mode == engine::EngineMode::SingleAnalog);
        aBtn.setToggleState (! proc.isBlind() && proc.activeSnapshot() == 0, dontSendNotification);
        bBtn.setToggleState (! proc.isBlind() && proc.activeSnapshot() == 1, dontSendNotification);
        xBtn.setToggleState (proc.isBlind(), dontSendNotification);
        if (blindText != shownBlind) { shownBlind = blindText; repaint (blindArea); }
    }

    void refreshPresets()
    {
        presetBox.clear (dontSendNotification);
        int id = 1;
        for (const auto& pr : presets::factory()) presetBox.addItem (pl (pr.category) + "  |  " + pl (pr.name), id++);
        userPresets = userPresetFolder().findChildFiles (File::findFiles, false, "*.mesp");
        if (! userPresets.isEmpty()) presetBox.addSeparator();
        for (const auto& f : userPresets) presetBox.addItem (pl ("Użytkownika  |  ") + f.getFileNameWithoutExtension(), id++);
        presetBox.setTextWhenNothingSelected (pl ("BIBLIOTEKA PRESETÓW"));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (30, 0);
        auto row1 = r.removeFromTop (52).reduced (0, 8);
        row1.removeFromLeft (470);
        modeBox.setBounds (row1.removeFromLeft (220).reduced (3, 2));
        modelBox.setBounds (row1.removeFromLeft (250).reduced (3, 2));
        bypass.setBounds (row1.removeFromRight (120).reduced (3, 2));
        row1.removeFromRight (10);
        colours.setBounds (row1.removeFromRight (86).reduced (3, 2));
        themeBox.setBounds (row1.removeFromRight (124).reduced (3, 2));

        auto row2 = r.removeFromTop (38).reduced (0, 4);
        row2.removeFromLeft (92);
        presetBox.setBounds (row2.removeFromLeft (270).reduced (3, 2));
        savePreset.setBounds (row2.removeFromLeft (72).reduced (3, 2));
        loadPreset.setBounds (row2.removeFromLeft (76).reduced (3, 2));
        row2.removeFromLeft (8);
        osBox.setBounds (row2.removeFromLeft (124).reduced (3, 2));
        qualityBox.setBounds (row2.removeFromLeft (132).reduced (3, 2));
        autoGainBox.setBounds (row2.removeFromLeft (186).reduced (3, 2));
        copyBtn.setBounds (row2.removeFromRight (50).reduced (3, 2));
        revealBtn.setBounds (row2.removeFromRight (66).reduced (3, 2));
        xBtn.setBounds (row2.removeFromRight (42).reduced (3, 2));
        bBtn.setBounds (row2.removeFromRight (42).reduced (3, 2));
        aBtn.setBounds (row2.removeFromRight (42).reduced (3, 2));
        blindArea = row2.removeFromRight (64);

        // machine strip
        auto strip = getLocalBounds().reduced (30, 0).withTrimmedTop (96).withHeight (40).reduced (0, 3);
        analogMachineBtn.setBounds (strip.removeFromLeft (236).reduced (2, 0));
        measureMachineBtn.setBounds (strip.removeFromLeft (236).reduced (2, 0));
        monitorBtn.setBounds (strip.removeFromRight (112).reduced (2, 0));
        mixBtn.setBounds (strip.removeFromRight (82).reduced (2, 0));
        modeLabelArea = strip.removeFromRight (132);
        strip.removeFromLeft (14);
        strip.removeFromRight (10);
        statusArea = strip;

        tabs.setBounds (getLocalBounds().reduced (26, 0).withTrimmedTop (136).withTrimmedBottom (8));
        mtabs.setBounds (tabs.getBounds());
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.fillAll (th.background);
        // main chassis: painted / brushed steel plate between the cheeks
        auto chassis = r.reduced (22.0f, 0.0f);
        const auto plateCol = mainPlateColour (th);
        const bool brushed = th.name == "Modern" || th.name == "Dark";
        g.setOpacity (1.0f);
        g.drawImageAt (brushed ? render::brushedMetal (static_cast<int> (chassis.getWidth()), static_cast<int> (chassis.getHeight()), plateCol, 3)
                               : render::paintedSteel (static_cast<int> (chassis.getWidth()), static_cast<int> (chassis.getHeight()), plateCol, 3),
                       static_cast<int> (chassis.getX()), static_cast<int> (chassis.getY()));
        ColourGradient light (Colours::white.withAlpha (0.06f), chassis.getX(), chassis.getY(), Colours::black.withAlpha (0.3f), chassis.getX(), chassis.getBottom(), false);
        g.setGradientFill (light);
        g.fillRect (chassis);

        // header faceplate
        auto header = chassis.withHeight (96.0f).reduced (6.0f, 6.0f);
        render::drawFaceplate (g, header, th, 5, true, 6.0f);
        drawInfinityLogo (g, Rectangle<float> (header.getX() + 16.0f, header.getY() + 6.0f, 72.0f, 72.0f));
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, pl ("M∞ MATEO INFINITY PRO"), Rectangle<float> (header.getX() + 98.0f, header.getY() + 6.0f, 360.0f, 30.0f),
                              mfont (21.0f, true), th.text, darkPlate, Justification::centredLeft);
        if (th.neon)
            render::drawGlowText (g, pl ("PROFESSIONAL AUDIO ENGINEERING SYSTEM  -  WERSJA ") + String (MATEO_VERSION).upToLastOccurrenceOf (".", false, false), Rectangle<float> (header.getX() + 100.0f, header.getY() + 32.0f, 360.0f, 14.0f),
                                  mfont (10.5f, true), th.accent2, Justification::centredLeft, 0.8f);
        else
            render::drawEngraved (g, pl ("PROFESSIONAL AUDIO ENGINEERING SYSTEM  -  WERSJA ") + String (MATEO_VERSION).upToLastOccurrenceOf (".", false, false), Rectangle<float> (header.getX() + 100.0f, header.getY() + 32.0f, 360.0f, 14.0f),
                                  mfont (10.5f, true), th.text.withAlpha (0.6f), darkPlate, Justification::centredLeft);

        // machine strip: engraved mode label and the status window
        {
            const bool darkChassis = mainPlateColour (th).getPerceivedBrightness() < 0.5f;
            g.setFont (mfont (12.0f, true));
            g.setColour (darkChassis ? Colours::black.withAlpha (0.6f) : Colours::white.withAlpha (0.5f));
            g.drawText (pl ("TRYB INSTANCJI"), modeLabelArea.toFloat().translated (0.0f, darkChassis ? -1.0f : 1.0f).withTrimmedRight (8.0f), Justification::centredRight);
            g.setColour (darkChassis ? Colour (0xffe9ecf0) : Colour (0xff1b1d21));
            g.drawText (pl ("TRYB INSTANCJI"), modeLabelArea.toFloat().withTrimmedRight (8.0f), Justification::centredRight);
        }
        {
            const int mode = proc.monitorState.mode.load();
            const bool warn = mode == 1 && proc.monitorState.analogInMonitor.load();
            const Colour amber (0xffffb02a), blue (0xff2aa6ff);
            const Colour c = warn ? amber : (mode == 1 ? blue : amber);
            auto inner = render::drawDisplayWindow (g, statusArea.toFloat(), th, c);
            const float lit = warn ? (((blinkTick / 15) % 2) == 0 ? 1.0f : 0.25f) : 1.0f;
            render::drawLed (g, { inner.getX() + 12.0f, inner.getCentreY() }, 4.0f, warn ? Colour (0xffff4a3a) : c, lit);
            String text;
            if (warn) text = pl ("MONITOR  |  ANALOG W ODSŁUCHU - NIE TRAFIA DO EKSPORTU");
            else if (mode == 1) text = pl ("MONITOR  |  tylko odsłuch, nic nie trafia do eksportu");
            else text = pl ("MIX  |  brzmienie trafia do eksportu, funkcje odsłuchowe zablokowane");
            if (mode == 1 && proc.chain().referenceAudible.load()) text << pl ("  |  SŁYCHAĆ WZORZEC");
            render::drawGlowText (g, text, inner.withTrimmedLeft (24.0f).reduced (4.0f, 0.0f), mfont (12.0f, true), c, Justification::centredLeft, 0.8f);
            render::finishDisplayWindow (g, inner);
        }

        if (shownBlind.isNotEmpty())
            render::drawGlowText (g, shownBlind, blindArea.toFloat(), mfont (14.0f, true), th.accent2, Justification::centred, 1.0f);

        drawCaseCheek (g, r.withWidth (22.0f), th, 7);
        drawCaseCheek (g, r.withTrimmedLeft (r.getWidth() - 22.0f), th, 11);
    }

    StudioPage studio;

private:
    MateoEditor& editor;
    MateoProcessor& proc;
    Theme th = makeTheme (0, {});
    ComboBox modeBox, modelBox, osBox, qualityBox, autoGainBox, themeBox, presetBox;
    TextButton colours { "KOLORY" }, bypass { pl ("OBEJŚCIE") }, aBtn { "A" }, bBtn { "B" }, xBtn { "X" }, revealBtn { pl ("POKAŻ") }, copyBtn { "A>B" };
    TextButton savePreset { "ZAPISZ" }, loadPreset { "WCZYTAJ" };
    std::unique_ptr<APVTS::ComboBoxAttachment> modeAttach, modelAttach, osAttach, qualityAttach, autoAttach;
    std::unique_ptr<APVTS::ButtonAttachment> bypassAttach;
    std::unique_ptr<FileChooser> chooser;
    Array<File> userPresets;
    String blindText, shownBlind;
    Rectangle<int> blindArea;

    ChainPage chain;
    MatrixPage matrix;
    DnaPage dnaPage;
    SpacePage space;
    LabPage lab;
    CircuitLabPage circuitLab;
    SchematicPage schematic;
    WorkshopPage workshop;
    CalibrationPage calibration;
    EnvironmentPage environment;
    MonitoringPage monitoring;
    ReferencePage reference;
    AcousticLabPage acousticLab;
    SettingsLabPage settings;
    HeadphoneLabPage headphoneLab;
    AnalyzerLabPage analyzerLab;
    SpatialLabPage spatialLab;
    TabbedComponent tabs { TabbedButtonBar::TabsAtTop };
    TabbedComponent mtabs { TabbedButtonBar::TabsAtTop };
    TextButton analogMachineBtn { "ANALOG MACHINE" }, measureMachineBtn { "MASZYNA POMIAROWA" }, mixBtn { "MIX" }, monitorBtn { "MONITOR" };
    Rectangle<int> statusArea, modeLabelArea;
    int shownStatus = -1, blinkTick = 0;

    struct TabListener : public ChangeListener
    {
        std::function<void()> onChange;
        void changeListenerCallback (ChangeBroadcaster*) override { if (onChange) onChange(); }
    } tabListener, mtabListener;
};

//==============================================================================
MateoEditor::MateoEditor (MateoProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (*this, p);
    addAndMakeVisible (*content);
    applyTheme (static_cast<int> (proc.uiState.getProperty ("theme", 0)));

    setResizable (true, true);
    setResizeLimits (kBaseWidth * 3 / 4, kBaseHeight * 3 / 4, kBaseWidth * 2, kBaseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (static_cast<double> (kBaseWidth) / kBaseHeight);
    const int w = static_cast<int> (proc.uiState.getProperty ("width", kBaseWidth));
    setSize (w, w * kBaseHeight / kBaseWidth);
    startTimerHz (30);
}

MateoEditor::~MateoEditor()
{
    stopTimer();
    content.reset();
    setLookAndFeel (nullptr);
}

void MateoEditor::paint (Graphics& g)
{
    g.fillAll (lnf.theme().background);
}

void MateoEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / kBaseWidth;
    content->setTransform (AffineTransform::scale (scale));
    content->setBounds (0, 0, kBaseWidth, kBaseHeight);
    proc.uiState.setProperty ("width", getWidth(), nullptr);
}

void MateoEditor::timerCallback()
{
    content->tick();
}

void MateoEditor::applyTheme (int index)
{
    const auto t = makeTheme (index, proc.uiState);
    lnf.setTheme (t);
    content->setTheme (t);
    sendLookAndFeelChange();
    repaint();
}

void MateoEditor::openColourPicker (int device, Component* anchor)
{
    const auto t = lnf.theme();
    const auto current = ledColour (proc.uiState, device, t);
    auto panel = std::make_unique<ColourPickerPanel> (current, [this, device] (Colour c)
    {
        proc.uiState.setProperty ("led" + String (device), c.toString(), nullptr);
        content->studio.updateLedColours();
        content->repaint();
    });
    const auto area = getLocalArea (nullptr, anchor->getScreenBounds());
    CallOutBox::launchAsynchronously (std::move (panel), area, this);
}

void MateoEditor::openCustomThemeEditor()
{
    auto panel = std::make_unique<CustomThemePanel> (proc.uiState, [this] { applyTheme (4); });
    const auto area = getLocalArea (nullptr, Rectangle<int> (getScreenX() + getWidth() - 200, getScreenY() + 60, 100, 30));
    CallOutBox::launchAsynchronously (std::move (panel), area, this);
}
