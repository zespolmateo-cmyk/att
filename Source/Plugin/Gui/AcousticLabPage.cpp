// M∞ Mateo Infinity Pro - ACOUSTIC LAB → POMIAR (etap M4): microphone, dB SPL calibration, speakers and safety, results
#include <algorithm>   // GCC 15: no longer included indirectly
#include "Pages.h"
#include "../PluginProcessor.h"
#include "../Settings.h"

#include <cmath>

namespace mateo::gui
{

using namespace juce;
using mateo::AcousticRunner;
using mateo::acoustic::SplCalibration;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a), kPink (0xffff6aa8);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }

    void lines (Graphics& g, Rectangle<float> r, const StringArray& ls, Colour c, float size = 11.0f)
    {
        const float lh = size + 5.5f;
        for (const auto& l : ls)
        {
            if (r.getHeight() < lh * 0.8f) break;
            render::drawGlowText (g, l, r.removeFromTop (lh), mfont (size, true), c, Justification::centredLeft, 0.45f);
        }
    }

    String n2 (double v, int d) { return d <= 0 ? String (roundToInt (v)) : String (v, d).replaceCharacter ('.', ','); }
    double parseNumber (const String& t, double fallback)
    {
        const auto s = t.trim().replaceCharacter (',', '.');
        return s.containsOnly ("0123456789.-+") && s.isNotEmpty() ? s.getDoubleValue() : fallback;
    }
    Colour speakerColour (int i) { return i == 0 ? kBlue : (i == 1 ? kPink : kGreen); }
    const int kSmoothing[] = { 1, 3, 6, 12, 24, 48 };
}

bool AcousticMeasurePage::standalone() const { return proc.deviceManager() != nullptr; }

AcousticMeasurePage::AcousticMeasurePage (MateoProcessor& p) : proc (p)
{
    auto label = [this] (Label& l, const String& text)
    {
        l.setText (text, dontSendNotification);
        addAndMakeVisible (l);
    };
    label (micLabel, pl ("WEJŚCIE MIKROFONU POMIAROWEGO"));
    label (fileLabel, pl ("PLIK KALIBRACJI MIKROFONU (Sonarworks: plik 30° do stereo)"));
    label (methodLabel, pl ("METODA KALIBRACJI dB SPL"));
    label (calLevelLabel, pl ("POZIOM KALIBRATORA"));
    label (noiseLabel, pl ("SZUM RÓŻOWY Z GŁOŚNIKA"));
    label (readingLabel, pl ("ODCZYT MIERNIKA (dB)"));
    label (sensLabel, pl ("CZUŁOŚĆ MIKROFONU mV/Pa"));
    label (gainLabel, pl ("WZMOCNIENIE PREAMPU dB"));
    label (dbuLabel, pl ("dBu PRZY 0 dBFS (A16)"));
    label (spkLabel, pl ("GŁOŚNIK        WYJŚCIE KARTY"));
    label (maxOutLabel, pl ("MAKS. POZIOM SYGNAŁU TESTOWEGO"));
    label (maxSplLabel, pl ("MAKS. SPL - POWYŻEJ ZATRZYMANIE"));
    label (targetLabel, pl ("POZIOM SPRAWDZANIA (CEL)"));

    micBox.onChange = [this]
    {
        auto& s = proc.acousticSession();
        s.micChannel = micBox.getSelectedId() - 1;
        proc.acousticSessionChanged();
        tryAttach (true);
    };
    addAndMakeVisible (micBox);

    loadMicBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Plik kalibracji mikrofonu"), File::getSpecialLocation (File::userDocumentsDirectory), "*.txt;*.cal;*.frd;*.csv");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            const auto err = proc.acousticSession().loadMicFile (f);
            if (err.isNotEmpty()) { calMsg = err; calMsgColour = kRed; }
            else { calMsg = pl ("Wczytano plik mikrofonu: ") + f.getFileName(); calMsgColour = kGreen; proc.acousticSessionChanged(); }
            repaint();
        });
    };
    clearMicBtn.onClick = [this]
    {
        auto& s = proc.acousticSession();
        s.mic = {};
        s.micFile.clear();
        proc.acousticSessionChanged();
        calMsg = pl ("Plik mikrofonu usunięty - wyniki bez korekcji mikrofonu.");
        calMsgColour = kAmber;
    };
    addAndMakeVisible (loadMicBtn);
    addAndMakeVisible (clearMicBtn);

    methodBox.addItemList ({ pl ("KALIBRATOR AKUSTYCZNY  (±0,3 dB)"), pl ("MIERNIK SPL + SZUM RÓŻOWY  (±1-2 dB)"), pl ("OBLICZONA Z TORU  (±1-3 dB)") }, 1);
    methodBox.setSelectedId (1, dontSendNotification);
    methodBox.onChange = [this] { proc.uiState.setProperty ("acMethod", methodBox.getSelectedId(), nullptr); showMethodControls(); };
    addAndMakeVisible (methodBox);

    calLevelBox.addItemList ({ "94 dB SPL", "104 dB SPL", "114 dB SPL" }, 1);
    calLevelBox.setSelectedId (1, dontSendNotification);
    addChildComponent (calLevelBox);
    calToneBtn.onClick = [this] { calibrateTone(); };
    calToneBtn.setTooltip (pl ("Załóż kalibrator na mikrofon, włącz go i kliknij. Pomiar trwa 3 sekundy."));
    addChildComponent (calToneBtn);

    noiseSpkBox.addItemList ({ "L", "P" }, 1);
    noiseSpkBox.setSelectedId (1, dontSendNotification);
    addChildComponent (noiseSpkBox);
    noiseLevel.setRange (-40.0, -15.0, 1.0);
    noiseLevel.setValue (-30.0, dontSendNotification);
    noiseLevel.setTextValueSuffix (" dBFS");
    noiseLevel.setTextBoxStyle (Slider::TextBoxRight, false, 78, 22);
    addChildComponent (noiseLevel);
    noiseBtn.setClickingTogglesState (false);
    noiseBtn.onClick = [this]
    {
        auto& run = proc.acoustic();
        if (run.phase() == AcousticRunner::Phase::Noise) { run.stopNoise(); return; }
        auto& s = proc.acousticSession();
        const int spk = jlimit (0, 1, noiseSpkBox.getSelectedItemIndex());
        String err;
        const double lvl = std::min (noiseLevel.getValue(), s.maxOutputDbfs);
        if (! run.startNoise (s.speakers[static_cast<size_t> (spk)].outChannel, lvl, false, err)) { calMsg = err; calMsgColour = kRed; }
        else { calMsg = pl ("Szum różowy ") + n2 (lvl, 0) + pl (" dBFS z głośnika ") + s.speakers[static_cast<size_t> (spk)].name + pl (". Wpisz odczyt miernika obok mikrofonu."); calMsgColour = kBlue; }
    };
    addChildComponent (noiseBtn);
    weightBox.addItemList ({ pl ("miernik: ważenie A, wolno"), pl ("miernik: ważenie C, wolno") }, 1);
    weightBox.setSelectedId (2, dontSendNotification);
    addChildComponent (weightBox);
    readingEd.setInputRestrictions (6, "0123456789,.");
    readingEd.setText ("75,0", false);
    addChildComponent (readingEd);
    meterSaveBtn.onClick = [this] { calibrateMeter(); };
    addChildComponent (meterSaveBtn);

    sensEd.setInputRestrictions (6, "0123456789,.");
    sensEd.setText ("10,0", false);
    gainEd.setInputRestrictions (5, "0123456789,.");
    gainEd.setText ("40,0", false);
    dbuEd.setInputRestrictions (5, "0123456789,.-");
    dbuEd.setText ("18,0", false);
    for (auto* e : { &sensEd, &gainEd, &dbuEd }) addChildComponent (e);
    chainBtn.onClick = [this] { calibrateChain(); };
    addChildComponent (chainBtn);
    clearCalBtn.onClick = [this]
    {
        proc.acousticSession().spl = {};
        proc.acousticSession().calDevice.clear();
        proc.acousticSessionChanged();
        calMsg = pl ("Kalibracja usunięta - poziomy względne (dBFS).");
        calMsgColour = kAmber;
    };
    addAndMakeVisible (clearCalBtn);

    // speakers
    const char* names[] = { "L", "P", "SUB" };
    for (int i = 0; i < 3; ++i)
    {
        spkOn[i].setButtonText (names[i]);
        spkOn[i].onClick = [this, i]
        {
            auto& s = proc.acousticSession();
            if (i < static_cast<int> (s.speakers.size())) s.speakers[static_cast<size_t> (i)].enabled = spkOn[i].getToggleState();
            proc.acousticSessionChanged();
        };
        spkOut[i].onChange = [this, i]
        {
            auto& s = proc.acousticSession();
            if (i < static_cast<int> (s.speakers.size()) && spkOut[i].getSelectedId() > 0) s.speakers[static_cast<size_t> (i)].outChannel = spkOut[i].getSelectedId() - 1;
            proc.acousticSessionChanged();
        };
        addAndMakeVisible (spkOn[i]);
        addAndMakeVisible (spkOut[i]);
    }
    maxOut.setRange (-40.0, -6.0, 1.0);
    maxOut.setTextValueSuffix (" dBFS");
    maxSpl.setRange (70.0, 105.0, 1.0);
    maxSpl.setTextValueSuffix (" dB SPL");
    for (auto* sl : { &maxOut, &maxSpl, &target })
    {
        sl->setTextBoxStyle (Slider::TextBoxRight, false, 92, 22);
        addAndMakeVisible (sl);
    }
    maxOut.onValueChange = [this] { proc.acousticSession().maxOutputDbfs = maxOut.getValue(); dirty = true; };
    maxSpl.onValueChange = [this] { proc.acousticSession().maxSpl = maxSpl.getValue(); dirty = true; };
    target.onValueChange = [this]
    {
        auto& s = proc.acousticSession();
        if (s.spl.valid()) s.targetSpl = target.getValue(); else s.targetUncalDbfs = target.getValue();
        dirty = true;
    };
    maxOut.setTooltip (pl ("Żaden sygnał testowy (szum, sweep) nie przekroczy tego poziomu na wyjściu karty."));
    maxSpl.setTooltip (pl ("Gdy mikrofon zmierzy więcej niż ta wartość + 3 dB, pomiar zatrzymuje się w 10 ms (tylko z kalibracją)."));
    target.setTooltip (pl ("Sprawdzanie poziomu: szum zaczyna od -60 dBFS i rośnie 6 dB/s, aż mikrofon pokaże ten poziom."));

    posMinus.onClick = [this] { auto& s = proc.acousticSession(); s.position = jmax (1, s.position - 1); proc.acousticSessionChanged(); };
    posPlus.onClick = [this] { auto& s = proc.acousticSession(); s.position = jmin (99, s.position + 1); proc.acousticSessionChanged(); };
    addAndMakeVisible (posMinus);
    addAndMakeVisible (posPlus);
    measureBtn.onClick = [this] { startMeasurement(); };
    measureBtn.setTooltip (pl ("Kolejno każdy zaznaczony głośnik: sprawdzenie poziomu cichym szumem, potem sweep (6 s)."));
    stopBtn.onClick = [this]
    {
        proc.acoustic().emergencyStop();
        proc.acoustic().stopNoise();
        runMsg = pl ("STOP - sygnał wyciszony w 10 ms.");
    };
    stopBtn.addShortcut (KeyPress (KeyPress::escapeKey));
    stopBtn.setTooltip (pl ("Natychmiastowe wyciszenie sygnału testowego (Esc)."));
    addAndMakeVisible (measureBtn);
    addAndMakeVisible (stopBtn);
    addAndMakeVisible (bar);

    // results
    const char* views[] = { "SPL", "FAZA", "IMPULS" };
    for (int i = 0; i < 3; ++i)
    {
        viewBtns[i].setButtonText (pl (views[i]));
        viewBtns[i].setClickingTogglesState (true);
        viewBtns[i].setRadioGroupId (6201);
        viewBtns[i].onClick = [this, i] { if (viewBtns[i].getToggleState()) setView (i); };
        addAndMakeVisible (viewBtns[i]);
    }
    for (int i = 0; i < 6; ++i) smoothBox.addItem ("1/" + String (kSmoothing[i]) + " okt.", i + 1);
    smoothBox.setSelectedId (jlimit (1, 6, static_cast<int> (proc.uiState.getProperty ("acSmooth", 3))), dontSendNotification);
    smoothBox.onChange = [this] { proc.uiState.setProperty ("acSmooth", smoothBox.getSelectedId(), nullptr); rebuildCurves(); repaint(); };
    addAndMakeVisible (smoothBox);
    avgBtn.setToggleState (static_cast<bool> (proc.uiState.getProperty ("acAvg", true)), dontSendNotification);
    avgBtn.onClick = [this] { proc.uiState.setProperty ("acAvg", avgBtn.getToggleState(), nullptr); repaint(); };
    addAndMakeVisible (avgBtn);
    clearBtn.onClick = [this]
    {
        if (clearArmed == 0) { clearArmed = 90; clearBtn.setButtonText (pl ("KLIKNIJ PONOWNIE")); return; }
        clearArmed = 0;
        clearBtn.setButtonText (pl ("USUŃ POMIARY"));
        proc.acousticSession().measurements.clear();
        proc.acousticSessionChanged();
    };
    addAndMakeVisible (clearBtn);

    methodBox.setSelectedId (jlimit (1, 3, static_cast<int> (proc.uiState.getProperty ("acMethod", 1))), dontSendNotification);
    setView (jlimit (0, 2, static_cast<int> (proc.uiState.getProperty ("acView", 0))));
    for (auto* sl : { &noiseLevel, &maxOut, &maxSpl, &target }) sl->sendLookAndFeelChange();
    syncFromSession();
    rebuildChannelBoxes();
    showMethodControls();
}

AcousticMeasurePage::~AcousticMeasurePage()
{
    proc.acoustic().stopNoise();
}

void AcousticMeasurePage::visibilityChanged()
{
    // pink noise never keeps playing on a page nobody looks at
    if (! isShowing()) proc.acoustic().stopNoise();
}

void AcousticMeasurePage::themeChanged()
{
    for (auto* l : { &micLabel, &fileLabel, &methodLabel, &calLevelLabel, &noiseLabel, &readingLabel, &sensLabel, &gainLabel, &dbuLabel,
                     &spkLabel, &maxOutLabel, &maxSplLabel, &targetLabel })
    {
        l->setFont (mfont (10.5f, true));
        l->setColour (Label::textColourId, th.text);
    }
    for (auto& b : spkOn)
    {
        b.setColour (ToggleButton::tickColourId, kGreen);
        b.setColour (ToggleButton::textColourId, th.text);
    }
    avgBtn.setColour (ToggleButton::tickColourId, kAmber);
    avgBtn.setColour (ToggleButton::textColourId, th.text);
    measureBtn.setColour (TextButton::buttonColourId, Colour (0xff1d5fa8));
    measureBtn.setColour (TextButton::textColourOffId, Colours::white);
    stopBtn.setColour (TextButton::buttonColourId, Colour (0xffc0261c));
    stopBtn.setColour (TextButton::textColourOffId, Colours::white);
    for (auto& b : viewBtns) b.setColour (TextButton::buttonOnColourId, kBlue);
}

void AcousticMeasurePage::syncFromSession()
{
    auto& s = proc.acousticSession();
    maxOut.setValue (s.maxOutputDbfs, dontSendNotification);
    maxSpl.setValue (s.maxSpl, dontSendNotification);
    shownCalibrated = s.spl.valid();
    if (shownCalibrated) { target.setRange (55.0, 90.0, 1.0); target.setTextValueSuffix (" dB SPL"); target.setValue (s.targetSpl, dontSendNotification); }
    else { target.setRange (-50.0, -15.0, 1.0); target.setTextValueSuffix (" dBFS mikr."); target.setValue (s.targetUncalDbfs, dontSendNotification); }
    for (int i = 0; i < 3 && i < static_cast<int> (s.speakers.size()); ++i)
        spkOn[i].setToggleState (s.speakers[static_cast<size_t> (i)].enabled, dontSendNotification);
}

void AcousticMeasurePage::rebuildChannelBoxes()
{
    auto* dm = proc.deviceManager();
    auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
    shownDevice = dev;
    const auto outs = dev != nullptr ? dev->getOutputChannelNames() : StringArray();
    const auto ins = dev != nullptr ? dev->getInputChannelNames() : StringArray();
    shownOuts = outs;
    shownIns = ins;
    const auto activeOut = dev != nullptr ? dev->getActiveOutputChannels() : BigInteger();
    const auto activeIn = dev != nullptr ? dev->getActiveInputChannels() : BigInteger();
    auto& s = proc.acousticSession();
    auto fill = [] (ComboBox& b, const StringArray& names, const BigInteger& active, int want)
    {
        b.clear (dontSendNotification);
        if (names.isEmpty())
        {
            if (want >= 0) b.addItem (pl ("kanał ") + String (want + 1), want + 1);
        }
        for (int i = 0; i < names.size(); ++i)
            b.addItem (String (i + 1) + ": " + names[i] + (active[i] ? String() : pl ("  (wyłączony)")), i + 1);
        if (want >= 0) b.setSelectedId (want + 1, dontSendNotification);
        b.setTextWhenNothingSelected (pl ("wybierz kanał"));
    };
    fill (micBox, ins, activeIn, s.micChannel);
    for (int i = 0; i < 3 && i < static_cast<int> (s.speakers.size()); ++i)
        fill (spkOut[i], outs, activeOut, s.speakers[static_cast<size_t> (i)].outChannel);
}

void AcousticMeasurePage::tryAttach (bool report)
{
    auto* dm = proc.deviceManager();
    if (dm == nullptr) return;
    auto& s = proc.acousticSession();
    if (s.micChannel < 0) return;
    String err;
    if (! proc.acoustic().attach (*dm, s.micChannel, err))
    {
        if (report) { calMsg = err; calMsgColour = kRed; }
    }
    else if (report) { calMsg = pl ("Mikrofon na wejściu ") + String (s.micChannel + 1) + pl (" - mierniki działają."); calMsgColour = kGreen; }
}

void AcousticMeasurePage::showMethodControls()
{
    const int m = methodBox.getSelectedId();
    for (Component* c : std::initializer_list<Component*> { &calLevelLabel, &calLevelBox, &calToneBtn }) c->setVisible (m == 1);
    for (Component* c : std::initializer_list<Component*> { &noiseLabel, &noiseSpkBox, &noiseLevel, &noiseBtn, &weightBox, &readingLabel, &readingEd, &meterSaveBtn }) c->setVisible (m == 2);
    for (Component* c : std::initializer_list<Component*> { &sensLabel, &gainLabel, &dbuLabel, &sensEd, &gainEd, &dbuEd, &chainBtn }) c->setVisible (m == 3);
    resized();
    repaint();
}

void AcousticMeasurePage::calibrateTone()
{
    auto& run = proc.acoustic();
    String err;
    if (! run.attached()) { calMsg = pl ("Najpierw wybierz wejście mikrofonu."); calMsgColour = kRed; return; }
    if (! run.startCapture (AcousticRunner::CaptureKind::Band1k, 3.0, err)) { calMsg = err; calMsgColour = kRed; return; }
    pendingCapture = 1;
    calMsg = pl ("Pomiar tonu kalibratora (3 s) ...");
    calMsgColour = kBlue;
}

void AcousticMeasurePage::calibrateMeter()
{
    auto& run = proc.acoustic();
    if (run.phase() != AcousticRunner::Phase::Noise) { calMsg = pl ("Najpierw włącz szum różowy (SZUM: START) i odczytaj miernik."); calMsgColour = kRed; return; }
    const double reading = parseNumber (readingEd.getText(), -1.0);
    if (reading < 40.0 || reading > 120.0) { calMsg = pl ("Wpisz odczyt miernika od 40 do 120 dB."); calMsgColour = kRed; return; }
    String err;
    if (! run.startCapture (weightBox.getSelectedId() == 1 ? AcousticRunner::CaptureKind::A : AcousticRunner::CaptureKind::C, 4.0, err)) { calMsg = err; calMsgColour = kRed; return; }
    pendingCapture = 2;
    calMsg = pl ("Uśrednianie poziomu mikrofonu (4 s) - nie ruszaj miernika ani mikrofonu ...");
    calMsgColour = kBlue;
}

void AcousticMeasurePage::calibrateChain()
{
    const double sens = parseNumber (sensEd.getText(), -1.0), gain = parseNumber (gainEd.getText(), -1.0), dbu = parseNumber (dbuEd.getText(), -100.0);
    if (sens <= 0.1 || sens > 200.0 || gain < 0.0 || gain > 80.0 || dbu < 0.0 || dbu > 30.0)
    {
        calMsg = pl ("Sprawdź wartości: czułość 0,1-200 mV/Pa, wzmocnienie 0-80 dB, poziom 0-30 dBu.");
        calMsgColour = kRed;
        return;
    }
    auto c = SplCalibration::fromChain (sens, gain, dbu);
    proc.acousticSession().setCalibration (c, proc.currentDeviceName(),
                                          n2 (sens, 1) + " mV/Pa, " + n2 (gain, 1) + " dB, " + n2 (dbu, 1) + " dBu");
    proc.acousticSessionChanged();
    calMsg = pl ("Kalibracja obliczona z toru: K = ") + n2 (c.offsetDb, 2) + " dB (±2 dB).";
    calMsgColour = kGreen;
}

void AcousticMeasurePage::captureFinished()
{
    auto& run = proc.acoustic();
    auto& s = proc.acousticSession();
    const double rms = run.capturedRms();
    const double db = rms > 1e-12 ? 20.0 * std::log10 (rms) : -240.0;
    if (pendingCapture == 1)
    {
        const double calDb = 94.0 + 10.0 * calLevelBox.getSelectedItemIndex();
        const double purity = run.level1k() - run.levelZSlow();
        if (db < -80.0) { calMsg = pl ("Brak tonu kalibratora na wejściu (") + n2 (db, 1) + pl (" dBFS). Sprawdź phantom 48 V i wejście."); calMsgColour = kRed; }
        else if (run.micPeakDbfs() > -1.0) { calMsg = pl ("Przesterowanie - zmniejsz wzmocnienie preampu i powtórz."); calMsgColour = kRed; }
        else if (purity < -1.5) { calMsg = pl ("To nie wygląda na czysty ton 1 kHz (pasmo 1 kHz ") + n2 (purity, 1) + pl (" dB poniżej całości). Sprawdź kalibrator."); calMsgColour = kRed; }
        else
        {
            auto c = SplCalibration::fromCalibrator (rms, calDb);
            s.setCalibration (c, proc.currentDeviceName(), pl ("kalibrator ") + n2 (calDb, 0) + " dB, ton " + n2 (db, 2) + " dBFS");
            proc.acousticSessionChanged();
            calMsg = pl ("Kalibracja zapisana: ") + n2 (calDb, 0) + " dB SPL = " + n2 (db, 2) + " dBFS,  K = " + n2 (c.offsetDb, 2) + " dB (±0,3 dB).";
            calMsgColour = kGreen;
        }
    }
    else if (pendingCapture == 2)
    {
        const double reading = parseNumber (readingEd.getText(), 75.0);
        if (db < -90.0) { calMsg = pl ("Mikrofon nie słyszy szumu - sprawdź wyjście głośnika i wejście mikrofonu."); calMsgColour = kRed; }
        else
        {
            auto c = SplCalibration::fromSplMeter (rms, reading);
            const String w = weightBox.getSelectedId() == 1 ? "A" : "C";
            s.setCalibration (c, proc.currentDeviceName(), pl ("miernik ") + n2 (reading, 1) + " dB" + w + pl (", szum różowy"));
            proc.acousticSessionChanged();
            calMsg = pl ("Kalibracja zapisana: ") + n2 (reading, 1) + " dB" + w + " = " + n2 (db, 2) + " dBFS,  K = " + n2 (c.offsetDb, 2) + " dB (±1,5 dB).";
            calMsgColour = kGreen;
        }
        run.stopNoise();
    }
    pendingCapture = 0;
}

void AcousticMeasurePage::startMeasurement()
{
    if (! standalone()) { runMsg = pl ("Pomiar działa w programie Standalone."); return; }
    if (! proc.acoustic().attached()) tryAttach (true);
    String err;
    if (! proc.startAcousticMeasurement (err)) runMsg = err;
    else runMsg = pl ("Pomiar pozycji ") + String (proc.acousticSession().position) + pl (" ...");
}

void AcousticMeasurePage::setView (int v)
{
    view = v;
    proc.uiState.setProperty ("acView", v, nullptr);
    viewBtns[v].setToggleState (true, dontSendNotification);
    smoothBox.setEnabled (v == 0);
    avgBtn.setEnabled (v == 0);
    repaint();
}

void AcousticMeasurePage::rebuildCurves()
{
    curves.clear();
    auto& s = proc.acousticSession();
    const double frac = kSmoothing[jlimit (0, 5, smoothBox.getSelectedId() - 1)];
    shownSmoothing = smoothBox.getSelectedId();
    for (size_t i = 0; i < s.speakers.size(); ++i)
    {
        const auto ms = s.measurementsOf (s.speakers[i].name);
        if (ms.empty()) continue;
        Curves c;
        c.name = s.speakers[i].name;
        c.colour = speakerColour (static_cast<int> (i));
        std::vector<std::vector<double>> sameGrid;
        for (const auto* m : ms)
        {
            if (! m->result.ok || m->result.hz.empty()) continue;
            c.hz.push_back (m->result.hz);
            c.db.push_back (frac > 1.0 ? acoustic::smoothFractional (m->result.hz, m->result.levelDb, frac) : m->result.levelDb);
            c.positions.push_back (m->position);
            if (m->result.hz.size() == ms.front()->result.hz.size()) sameGrid.push_back (c.db.back());
            c.latest = m;
        }
        if (c.hz.empty()) { c.latest = ms.back(); curves.push_back (std::move (c)); continue; }
        if (sameGrid.size() > 1) c.avg = acoustic::powerAverage (sameGrid);
        curves.push_back (std::move (c));
    }
    shownRevision = proc.acousticRevision();
}

void AcousticMeasurePage::refresh (engine::AnalogEngine&)
{
    auto* dm = proc.deviceManager();
    auto* dev = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
    auto& run = proc.acoustic();
    auto& s = proc.acousticSession();
    if (dev != shownDevice || (dev != nullptr && (dev->getOutputChannelNames() != shownOuts || dev->getInputChannelNames() != shownIns)))
        rebuildChannelBoxes();
    if (dm != nullptr && ! run.attached() && ! attachTried) { attachTried = true; tryAttach (false); }
    if (pendingCapture != 0 && run.captureReady()) captureFinished();
    if (s.spl.valid() != shownCalibrated) syncFromSession();
    if (dirty && ! ModifierKeys::currentModifiers.isAnyMouseButtonDown()) { dirty = false; proc.acousticSessionChanged(); }
    if (proc.acousticRevision() != shownRevision || smoothBox.getSelectedId() != shownSmoothing) rebuildCurves();
    if (clearArmed > 0 && --clearArmed == 0) clearBtn.setButtonText (pl ("USUŃ POMIARY"));

    const auto ph = run.phase();
    if (ph != shownPhase)
    {
        if (ph == AcousticRunner::Phase::Done) runMsg = pl ("Pomiar zakończony. Przesuń mikrofon i zwiększ pozycję, żeby uśrednić kilka miejsc.");
        else if (ph == AcousticRunner::Phase::Failed) runMsg = run.failMessage();
        else if (ph == AcousticRunner::Phase::Aborted) runMsg = pl ("STOP - sygnał wyciszony w 10 ms. Nic nie zapisano.");
        shownPhase = ph;
    }
    const bool busy = run.busy();
    const bool measuring = busy && ph != AcousticRunner::Phase::Noise;
    const bool sa = dm != nullptr;
    progress = measuring ? run.progress() : (ph == AcousticRunner::Phase::Done ? 1.0 : 0.0);
    for (Component* c : std::initializer_list<Component*> { &micBox, &calToneBtn, &calLevelBox, &methodBox, &noiseSpkBox, &noiseLevel, &weightBox, &readingEd, &meterSaveBtn,
                                                           &sensEd, &gainEd, &dbuEd, &chainBtn, &clearCalBtn, &loadMicBtn, &clearMicBtn, &maxOut, &maxSpl, &target,
                                                           &posMinus, &posPlus, &clearBtn })
        c->setEnabled (sa && ! measuring);
    noiseBtn.setEnabled (sa && ! measuring);
    noiseBtn.setButtonText (ph == AcousticRunner::Phase::Noise ? pl ("SZUM: STOP") : pl ("SZUM: START"));
    for (int i = 0; i < 3; ++i) { spkOn[i].setEnabled (sa && ! busy); spkOut[i].setEnabled (sa && ! busy); }
    measureBtn.setEnabled (sa && ! busy);
    stopBtn.setEnabled (busy);
    repaint();
}

void AcousticMeasurePage::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    col1 = r.removeFromLeft (r.getWidth() * 29 / 100);
    r.removeFromLeft (8);
    col2 = r.removeFromLeft (r.getWidth() * 35 / 100);
    r.removeFromLeft (8);
    col3 = r;

    // microphone and calibration
    auto a = col1.reduced (16, 30);
    auto row = [] (Rectangle<int>& b, int h) { auto x = b.removeFromTop (h); b.removeFromTop (3); return x; };
    micLabel.setBounds (row (a, 15));
    micBox.setBounds (row (a, 26));
    fileLabel.setBounds (row (a, 15));
    {
        auto x = row (a, 26);
        clearMicBtn.setBounds (x.removeFromRight (64));
        x.removeFromRight (4);
        loadMicBtn.setBounds (x);
    }
    a.removeFromTop (16);                                  // file name line (painted)
    meterArea = row (a, 158);
    a.removeFromTop (2);
    methodLabel.setBounds (row (a, 15));
    methodBox.setBounds (row (a, 26));
    methodArea = a.removeFromTop (156);
    {
        auto m = methodArea;
        const int half = (m.getWidth() - 6) / 2;
        // calibrator
        calLevelLabel.setBounds (row (m, 15));
        calLevelBox.setBounds (m.withHeight (26).withWidth (half));
        calToneBtn.setBounds (m.withHeight (26).withTrimmedLeft (half + 6));
        // SPL meter (same area, other controls)
        m = methodArea;
        noiseLabel.setBounds (row (m, 15));
        {
            auto x = row (m, 24);
            noiseSpkBox.setBounds (x.removeFromLeft (52));
            x.removeFromLeft (4);
            noiseBtn.setBounds (x.removeFromRight (106));
            x.removeFromRight (4);
            noiseLevel.setBounds (x);
        }
        weightBox.setBounds (row (m, 24));
        readingLabel.setBounds (m.withHeight (15).withWidth (half));
        m.removeFromTop (17);
        {
            auto x = row (m, 26);
            readingEd.setBounds (x.removeFromLeft (half - 30));
            meterSaveBtn.setBounds (x.withTrimmedLeft (6));
        }
        // chain
        m = methodArea;
        const int third = (m.getWidth() - 8) / 3;
        {
            auto x = row (m, 28);
            sensLabel.setBounds (x.removeFromLeft (third));
            x.removeFromLeft (4);
            gainLabel.setBounds (x.removeFromLeft (third));
            x.removeFromLeft (4);
            dbuLabel.setBounds (x);
        }
        {
            auto x = row (m, 24);
            sensEd.setBounds (x.removeFromLeft (third));
            x.removeFromLeft (4);
            gainEd.setBounds (x.removeFromLeft (third));
            x.removeFromLeft (4);
            dbuEd.setBounds (x);
        }
        chainBtn.setBounds (row (m, 26));
        for (auto* l : { &sensLabel, &gainLabel, &dbuLabel }) l->setMinimumHorizontalScale (0.6f);
    }
    a.removeFromTop (4);
    clearCalBtn.setBounds (a.removeFromBottom (24).removeFromRight (150));
    a.removeFromBottom (4);
    calArea = a;

    // speakers and safety
    auto b = col2.reduced (16, 30);
    spkLabel.setBounds (row (b, 15));
    spkArea = b.removeFromTop (3 * 29);
    for (int i = 0; i < 3; ++i)
    {
        auto x = spkArea.withTrimmedTop (i * 29).withHeight (26);
        spkOn[i].setBounds (x.removeFromLeft (70));
        x.removeFromLeft (4);
        spkOut[i].setBounds (x.removeFromLeft (x.getWidth() * 62 / 100));
    }
    b.removeFromTop (6);
    maxOutLabel.setBounds (row (b, 15));
    maxOut.setBounds (row (b, 24));
    maxSplLabel.setBounds (row (b, 15));
    maxSpl.setBounds (row (b, 24));
    targetLabel.setBounds (row (b, 15));
    target.setBounds (row (b, 24));
    b.removeFromTop (4);
    posArea = row (b, 28);
    {
        auto x = posArea;
        posPlus.setBounds (x.removeFromRight (32));
        x.removeFromRight (4);
        posMinus.setBounds (x.removeFromRight (32));
    }
    b.removeFromTop (4);
    {
        auto x = row (b, 50);
        measureBtn.setBounds (x.removeFromLeft (x.getWidth() * 55 / 100).reduced (1));
        x.removeFromLeft (6);
        stopBtn.setBounds (x.reduced (1));
    }
    bar.setBounds (row (b, 16));
    b.removeFromTop (4);
    runArea = b;

    // results
    auto c = col3.reduced (16, 30);
    {
        auto x = row (c, 26);
        for (int i = 0; i < 3; ++i) { viewBtns[i].setBounds (x.removeFromLeft (i == 2 ? 74 : 60)); x.removeFromLeft (3); }
        x.removeFromLeft (6);
        smoothBox.setBounds (x.removeFromLeft (102));
        x.removeFromLeft (6);
        clearBtn.setBounds (x.removeFromRight (122));
        x.removeFromRight (4);
        avgBtn.setBounds (x);
    }
    c.removeFromTop (4);
    tableArea = c.removeFromBottom (174);
    c.removeFromBottom (6);
    plotArea = c;
}

void AcousticMeasurePage::drawMeters (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    auto& run = proc.acoustic();
    auto& s = proc.acousticSession();
    const bool cal = s.spl.valid();
    auto a = inner.reduced (10.0f, 7.0f);
    render::drawGlowText (g, pl ("MIKROFON NA ŻYWO") + (cal ? pl ("   (dB SPL, K = ") + n2 (s.spl.offsetDb, 1) + ")" : pl ("   (dBFS - bez kalibracji)")),
                          a.removeFromTop (14.0f), mfont (10.5f, true), kGreen, Justification::centredLeft, 0.6f);
    a.removeFromTop (4.0f);
    if (! standalone() || ! run.attached())
    {
        render::drawGlowText (g, standalone() ? pl ("wybierz wejście mikrofonu") : pl ("mierniki mikrofonu działają w programie Standalone"),
                              a, mfont (11.0f, true), kGreen.withAlpha (0.8f), Justification::centred, 0.4f);
        return;
    }
    struct M { const char* name; double v; };
    const M ms[] = { { "Z szybko", run.levelZFast() }, { "Z wolno", run.levelZSlow() }, { "A wolno", run.levelA() }, { "C wolno", run.levelC() }, { "1 kHz", run.level1k() } };
    const float lh = (a.getHeight() - 16.0f) / 5.0f;
    for (const auto& m : ms)
    {
        auto line = a.removeFromTop (lh);
        g.setFont (mfont (10.5f, true));
        g.setColour (Colours::white.withAlpha (0.75f));
        g.drawText (pl (m.name), line.removeFromLeft (64.0f), Justification::centredLeft);
        const double shown = cal ? m.v + s.spl.offsetDb : m.v;
        auto txt = line.removeFromRight (86.0f);
        auto barR = line.reduced (4.0f, lh * 0.28f);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (barR, 2.0f);
        const double lo = -100.0, hi = 0.0;
        const float f = static_cast<float> (jlimit (0.0, 1.0, (m.v - lo) / (hi - lo)));
        ColourGradient grad (kGreen.darker (0.3f), barR.getX(), 0, kRed, barR.getRight(), 0, false);
        grad.addColour (0.8, kAmber);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (barR.withWidth (barR.getWidth() * f), 2.0f);
        render::drawGlowText (g, m.v > -150.0 ? n2 (shown, 1) + (cal ? " dB" : " dBFS") : String ("---"), txt, mfont (11.0f, true),
                              kGreen, Justification::centredRight, 0.5f);
    }
    const double pk = run.micPeakDbfs();
    render::drawGlowText (g, pl ("szczyt wejścia: ") + (pk > -150.0 ? n2 (pk, 1) + " dBFS" : String ("---")) + (pk > -3.0 ? pl ("   ZA GŁOŚNO") : String()),
                          a.removeFromTop (16.0f), mfont (10.5f, true), pk > -3.0 ? kRed : kGreen.withAlpha (0.85f), Justification::centredLeft, 0.5f);
}

void AcousticMeasurePage::drawCalStatus (Graphics& g, Rectangle<float> r)
{
    auto& s = proc.acousticSession();
    const bool cal = s.spl.valid();
    const bool mismatch = cal && proc.acousticCalibrationMismatch();
    const Colour c = mismatch ? kRed : (cal ? kGreen : kAmber);
    auto inner = render::drawDisplayWindow (g, r, th, c);
    auto a = inner.reduced (12.0f, 8.0f);
    StringArray ls;
    if (cal)
    {
        ls.add (pl ("KALIBRACJA: ") + String::fromUTF8 (SplCalibration::methodName (s.spl.method)));
        ls.add (pl ("K = ") + n2 (s.spl.offsetDb, 2) + pl (" dB    dokładność ±") + n2 (s.spl.uncertaintyDb, 1) + " dB");
        ls.add (String (s.spl.when) + "   " + String::fromUTF8 (s.spl.note.c_str()));
        ls.add (pl ("wejście ") + String (s.calMicChannel + 1) + "   " + s.calDevice);
    }
    else
    {
        ls.add (pl ("BRAK KALIBRACJI: wyniki w dB względnych"));
        ls.add (pl ("Pomiar działa, ale bez dB SPL i limitu SPL."));
    }
    lines (g, a.removeFromTop (static_cast<float> (ls.size()) * 16.5f), ls, c, 10.5f);
    a.removeFromTop (3.0f);
    StringArray warn;
    if (mismatch) warn.add (pl ("UWAGA: inne urządzenie lub wejście niż przy kalibracji - kalibruj ponownie."));
    warn.add (pl ("Po kalibracji NIE zmieniaj wzmocnienia przedwzmacniacza."));
    warn.add (pl ("Mikrofon: ") + (s.mic.loaded() ? String::fromUTF8 (s.mic.name.c_str()) + " (" + String (static_cast<int> (s.mic.hz.size())) + pl (" punktów)") : pl ("bez pliku kalibracji")));
    lines (g, a.removeFromTop (static_cast<float> (warn.size()) * 15.5f), warn, mismatch ? kRed : kAmber, 10.0f);
    if (calMsg.isNotEmpty())
    {
        a.removeFromTop (3.0f);
        g.setFont (mfont (10.5f, true));
        g.setColour (calMsgColour);
        g.drawFittedText (calMsg, a.toNearestInt(), Justification::topLeft, 3, 0.85f);
    }
}

void AcousticMeasurePage::drawRunStatus (Graphics& g, Rectangle<float> r)
{
    auto& run = proc.acoustic();
    auto& s = proc.acousticSession();
    const auto ph = run.phase();
    const Colour c = ph == AcousticRunner::Phase::Failed || ph == AcousticRunner::Phase::Aborted ? kRed : (run.busy() ? kAmber : kBlue);
    auto inner = render::drawDisplayWindow (g, r, th, c);
    auto a = inner.reduced (12.0f, 8.0f);
    auto para = [&g, &a] (const String& text, Colour col, float size, int maxLines)
    {
        g.setFont (mfont (size, true));
        const int linesUsed = jmin (maxLines, jmax (1, roundToInt (std::ceil (GlyphArrangement::getStringWidth (g.getCurrentFont(), text) / jmax (1.0f, a.getWidth() * 0.97f)))));
        auto box = a.removeFromTop ((size + 5.0f) * static_cast<float> (linesUsed));
        g.setColour (col);
        g.drawFittedText (text, box.toNearestInt(), Justification::topLeft, linesUsed, 0.9f);
        a.removeFromTop (3.0f);
    };
    if (! standalone())
    {
        para (pl ("Pomiar akustyczny działa w programie Standalone (bezpośredni dostęp do karty: A16 + RayDAT). Tu widać zapisane wyniki - tylko do odczytu."), kBlue, 10.5f, 4);
        if (! s.measurements.empty())
        {
            String last;
            for (const auto& m : s.measurements) if (m.when > last) last = m.when;
            para (pl ("ostatni pomiar: ") + last + pl ("   pomiarów: ") + String (static_cast<int> (s.measurements.size())), kBlue, 10.5f, 1);
        }
        para (pl ("plik sesji: ") + s.file().getFullPathName(), kBlue.withAlpha (0.8f), 9.5f, 3);
        return;
    }
    para (pl ("STAN: ") + run.statusText(), c, 11.0f, 1);
    if (runMsg.isNotEmpty() && ! run.busy()) para (runMsg, c, 10.5f, 3);
    // timing reference for the distances
    const int lo = GlobalSettings::get().loopbackOutChannel(), li = GlobalSettings::get().loopbackInChannel();
    const auto rec = GlobalSettings::get().loopback();
    if (lo >= 0 && li >= 0) para (pl ("czas: pętla wyj. ") + String (lo + 1) + pl (" → wej. ") + String (li + 1) + pl (" (nagrywana z każdym sweepem)"), kBlue, 10.0f, 2);
    else if (rec.valid) para (pl ("czas: z ostatniego testu pętli (") + samplesPl (rec.latencySamples, 1) + ")", kBlue, 10.0f, 2);
    else para (pl ("czas: brak pętli - odległości nieznane (test pętli w USTAWIENIACH)"), kAmber, 10.0f, 2);
    a.removeFromTop (4.0f);
    StringArray safety {
        pl ("BEZPIECZEŃSTWO:"),
        pl ("• start -60 dBFS, +6 dB/s, max ") + n2 (s.maxOutputDbfs, 0) + " dBFS",
        s.spl.valid() ? pl ("• stop: SPL > ") + n2 (s.maxSpl + 3.0, 0) + pl (" dB lub przester.") : pl ("• stop: przester. lub mikr. > -6 dBFS"),
        pl ("• SUB: szum do 200 Hz, sweep 15-300 Hz"),
        pl ("• sweep z łagodnym startem 30 ms"),
        pl ("• STOP lub Esc: cisza w 10 ms"),
        pl ("• wtyczka milczy w czasie pomiaru") };
    lines (g, a, safety, kAmber.withAlpha (0.9f), 10.0f);
}

void AcousticMeasurePage::drawPlot (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    auto& s = proc.acousticSession();
    const bool cal = s.spl.valid();
    const String titles[] = { cal ? pl ("CHARAKTERYSTYKA W PUNKCIE ODSŁUCHU  [dB SPL]") : pl ("CHARAKTERYSTYKA W PUNKCIE ODSŁUCHU  [dB względne]"),
                              pl ("FAZA (bez opóźnienia przelotu)  [°]"), pl ("ODPOWIEDŹ IMPULSOWA  (0 ms = przyjście dźwięku)") };
    render::drawGlowText (g, titles[view], inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.5f, true), kBlue, Justification::topLeft, 0.7f);
    auto plot = inner.reduced (44.0f, 26.0f).withTrimmedTop (4.0f).withTrimmedRight (-24.0f);
    if (curves.empty())
    {
        render::drawGlowText (g, standalone() ? pl ("brak pomiarów - zaznacz głośniki i kliknij ZMIERZ ZAZNACZONE") : pl ("brak zapisanych pomiarów (pomiar w programie Standalone)"),
                              plot, mfont (11.5f, true), kBlue, Justification::centred, 0.4f);
        return;
    }
    g.setFont (mfont (9.5f, true));
    if (view == 0 || view == 1)
    {
        const double fLo = 20.0, fHi = 20000.0;
        auto X = [&] (double f) { return plot.getX() + plot.getWidth() * static_cast<float> (std::log (f / fLo) / std::log (fHi / fLo)); };
        double y0, y1;
        if (view == 0)
        {
            double top = -300.0;
            for (const auto& c : curves)
                for (size_t k = 0; k < c.db.size(); ++k)
                    for (size_t i = 0; i < c.db[k].size(); ++i)
                        if (c.hz[k][i] >= 25.0 && c.hz[k][i] <= 16000.0) top = std::max (top, c.db[k][i]);
            y1 = std::ceil ((top + 3.0) / 5.0) * 5.0;
            y0 = y1 - 50.0;
        }
        else { y0 = -180.0; y1 = 180.0; }
        auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (y0, y1, v) - y0) / (y1 - y0)); };
        const double step = view == 0 ? 10.0 : 90.0;
        for (double v = y0; v <= y1 + 1e-9; v += step)
        {
            g.setColour (th.screenGrid);
            g.drawHorizontalLine (roundToInt (Y (v)), plot.getX(), plot.getRight());
            g.setColour (Colours::white.withAlpha (0.55f));
            g.drawText (String (roundToInt (v)), Rectangle<float> (plot.getX() - 42.0f, Y (v) - 6.0f, 38.0f, 12.0f), Justification::centredRight);
        }
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            g.setColour (th.screenGrid.withAlpha (0.8f));
            g.drawVerticalLine (roundToInt (X (f)), plot.getY(), plot.getBottom());
            g.setColour (Colours::white.withAlpha (0.55f));
            g.drawText (f >= 1000.0 ? String (roundToInt (f / 1000.0)) + "k" : String (roundToInt (f)), Rectangle<float> (X (f) - 18.0f, plot.getBottom() + 2.0f, 36.0f, 11.0f), Justification::centred);
        }
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.toNearestInt().expanded (2));
        for (const auto& c : curves)
        {
            if (view == 0)
            {
                const bool showAvg = avgBtn.getToggleState() && ! c.avg.empty();
                for (size_t k = 0; k < c.db.size(); ++k)
                {
                    Path p;
                    for (size_t i = 0; i < c.db[k].size(); ++i)
                    {
                        const float x = X (c.hz[k][i]), y = Y (c.db[k][i]);
                        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    g.setColour (c.colour.withAlpha (showAvg ? 0.35f : 0.9f));
                    g.strokePath (p, PathStrokeType (showAvg ? 1.0f : 1.6f));
                }
                if (showAvg)
                {
                    Path p;
                    for (size_t i = 0; i < c.avg.size(); ++i)
                    {
                        const float x = X (c.hz[0][i]), y = Y (c.avg[i]);
                        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    g.setColour (c.colour.withAlpha (0.25f));
                    g.strokePath (p, PathStrokeType (5.0f));
                    g.setColour (c.colour.brighter (0.2f));
                    g.strokePath (p, PathStrokeType (2.0f));
                }
            }
            else if (c.latest != nullptr && c.latest->result.ok)
            {
                const auto& rr = c.latest->result;
                float lastY = 0.0f;
                Path p;
                bool started = false;
                for (size_t i = 0; i < rr.phaseDeg.size(); ++i)
                {
                    const float x = X (rr.hz[i]), y = Y (rr.phaseDeg[i]);
                    if (! started || std::abs (y - lastY) > plot.getHeight() * 0.5f) { p.startNewSubPath (x, y); started = true; }
                    else p.lineTo (x, y);
                    lastY = y;
                }
                g.setColour (c.colour.withAlpha (0.9f));
                g.strokePath (p, PathStrokeType (1.4f));
            }
        }
    }
    else
    {
        const double t0 = -5.0, t1 = 60.0;
        auto X = [&] (double t) { return plot.getX() + plot.getWidth() * static_cast<float> ((t - t0) / (t1 - t0)); };
        auto Y = [&] (double v) { return plot.getCentreY() - plot.getHeight() * 0.48f * static_cast<float> (jlimit (-1.0, 1.0, v)); };
        for (double v : { -1.0, -0.5, 0.0, 0.5, 1.0 })
        {
            g.setColour (v == 0.0 ? th.screenGrid.brighter (0.3f) : th.screenGrid);
            g.drawHorizontalLine (roundToInt (Y (v)), plot.getX(), plot.getRight());
        }
        for (double t = 0.0; t <= t1; t += 10.0)
        {
            g.setColour (th.screenGrid.withAlpha (0.8f));
            g.drawVerticalLine (roundToInt (X (t)), plot.getY(), plot.getBottom());
            g.setColour (Colours::white.withAlpha (0.55f));
            g.drawText (String (roundToInt (t)) + " ms", Rectangle<float> (X (t) - 22.0f, plot.getBottom() + 2.0f, 44.0f, 11.0f), Justification::centred);
        }
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.toNearestInt().expanded (2));
        for (const auto& c : curves)
        {
            if (c.latest == nullptr || c.latest->result.ir.empty()) continue;
            const auto& rr = c.latest->result;
            float peak = 1e-12f;
            for (float v : rr.ir) peak = std::max (peak, std::abs (v));
            Path p;
            const int n = static_cast<int> (rr.ir.size());
            const int stepI = std::max (1, static_cast<int> (rr.fs * (t1 - t0) / 1000.0 / (2.0 * plot.getWidth())));
            bool started = false;
            for (int i = 0; i < n; i += stepI)
            {
                const double t = rr.irStartMs + 1000.0 * i / rr.fs;
                if (t < t0) continue;
                if (t > t1) break;
                // the strongest sample of each pixel column keeps the peaks visible
                float v = 0.0f;
                for (int k = i; k < std::min (n, i + stepI); ++k) if (std::abs (rr.ir[static_cast<size_t> (k)]) > std::abs (v)) v = rr.ir[static_cast<size_t> (k)];
                const float x = X (t), y = Y (v / peak);
                if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
            }
            g.setColour (c.colour.withAlpha (0.85f));
            g.strokePath (p, PathStrokeType (1.2f));
        }
    }
    // legend
    float lx = plot.getRight() - 4.0f;
    for (int i = static_cast<int> (curves.size()) - 1; i >= 0; --i)
    {
        const auto& c = curves[static_cast<size_t> (i)];
        const String t = c.name + (c.positions.size() > 1 ? " (" + String (static_cast<int> (c.positions.size())) + pl (" poz.)") : String());
        const float w = 18.0f + GlyphArrangement::getStringWidth (mfont (10.0f, true), t);
        auto box = Rectangle<float> (lx - w, plot.getY() + 2.0f, w, 14.0f);
        g.setColour (c.colour);
        g.fillRect (box.removeFromLeft (12.0f).reduced (1.0f, 5.0f));
        g.setFont (mfont (10.0f, true));
        g.drawText (t, box.withTrimmedLeft (4.0f), Justification::centredLeft);
        lx -= w + 10.0f;
    }
}

void AcousticMeasurePage::drawTable (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    auto a = inner.reduced (12.0f, 8.0f);
    const float cols[] = { 0.0f, 0.11f, 0.20f, 0.36f, 0.50f, 0.70f, 0.81f };
    const char* heads[] = { "GŁOŚNIK", "POZ.", "ODLEGŁOŚĆ", "PRZELOT", "SPL @ 1 kHz", "S/N", "STAN" };
    auto head = a.removeFromTop (16.0f);
    g.setFont (mfont (10.0f, true));
    g.setColour (kAmber.withAlpha (0.8f));
    for (int i = 0; i < 7; ++i)
        g.drawText (pl (heads[i]), Rectangle<float> (head.getX() + head.getWidth() * cols[i], head.getY(), head.getWidth() * ((i < 6 ? cols[i + 1] : 1.0f) - cols[i]), head.getHeight()), Justification::centredLeft);
    a.removeFromTop (2.0f);
    const StoredMeasurement* L = nullptr;
    const StoredMeasurement* P = nullptr;
    int rowsShown = 0;
    for (const auto& c : curves)
    {
        if (c.latest == nullptr || rowsShown >= 4) continue;
        const auto& rr = c.latest->result;
        if (c.name == "L") L = c.latest;
        if (c.name == "P") P = c.latest;
        auto line = a.removeFromTop (18.0f);
        ++rowsShown;
        const bool sub = rr.f2 <= 400.0;
        String cells[7];
        cells[0] = c.name;
        cells[1] = String (c.latest->position);
        cells[2] = rr.distanceM > 0.0 ? n2 (rr.distanceM, 2) + " m" + (sub ? pl (" ak.") : String()) : String ("---");
        cells[3] = rr.timeOfFlightMs > 0.0 ? n2 (rr.timeOfFlightMs, 2) + " ms" : String ("---");
        cells[4] = rr.levelAt1k > -150.0 && ! sub ? n2 (rr.levelAt1k, 1) + (rr.calibrated ? pl (" dB ±") + n2 (rr.uncertaintyDb, 1) : pl (" dB wzgl.")) : String ("---");
        cells[5] = n2 (rr.snrDb, 0) + " dB";
        cells[6] = rr.ok ? String ("OK") : pl ("BŁĄD");
        for (int i = 0; i < 7; ++i)
            render::drawGlowText (g, cells[i], Rectangle<float> (line.getX() + line.getWidth() * cols[i], line.getY(), line.getWidth() * ((i < 6 ? cols[i + 1] : 1.0f) - cols[i]), line.getHeight()),
                                  mfont (10.5f, true), i == 0 ? c.colour : (i == 6 && ! rr.ok ? kRed : kAmber), Justification::centredLeft, 0.45f);
    }
    a.removeFromTop (4.0f);
    StringArray notes;
    if (L != nullptr && P != nullptr && L->result.distanceM > 0.0 && P->result.distanceM > 0.0)
    {
        const double d = L->result.distanceM - P->result.distanceM;
        notes.add (pl ("różnica L - P: ") + n2 (d * 100.0, 1) + " cm = " + n2 (1000.0 * d / 343.0, 2) + pl (" ms  (bliższy głośnik opóźnić o tyle)"));
    }
    for (const auto& c : curves)
        if (c.latest != nullptr && ! c.latest->result.ok) notes.add (c.name + ": " + String::fromUTF8 (c.latest->result.message.c_str()));
    notes.add (pl ("ak. = odległość akustyczna subwoofera (z opóźnieniem jego filtra) - do zgrania w czasie."));
    notes.add (pl ("Wyniki zapisane: ") + proc.acousticSession().file().getFileName() + pl ("  (dla korekcji w etapie M5)"));
    lines (g, a, notes, kAmber.withAlpha (0.85f), 9.5f);
}

void AcousticMeasurePage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("MIKROFON I KALIBRACJA dB SPL"), kGreen, 201);
    plate (g, col2, th, pl ("GŁOŚNIKI I BEZPIECZEŃSTWO"), kRed, 203);
    plate (g, col3, th, pl ("WYNIKI POMIARU"), kBlue, 205);
    const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
    auto& s = proc.acousticSession();

    // microphone file name under the buttons
    {
        auto fileLine = Rectangle<float> (static_cast<float> (loadMicBtn.getX()), static_cast<float> (loadMicBtn.getBottom() + 1), static_cast<float> (col1.getWidth() - 32), 14.0f);
        g.setFont (mfont (10.0f, true));
        g.setColour (darkPlate ? th.text.withAlpha (0.8f) : th.textDim);
        g.drawText (s.mic.loaded() ? File (s.micFile).getFileName() + "  (" + String (static_cast<int> (s.mic.hz.size())) + pl (" pkt")
                                         + (s.mic.hasSensFactor ? pl (", Sens Factor ") + n2 (s.mic.sensFactorDb, 1) + " dB)" : String (")"))
                                   : pl ("brak pliku - wyniki bez korekcji mikrofonu"), fileLine, Justification::centredLeft, true);
    }
    drawMeters (g, meterArea.toFloat());
    {
        static const char* steps[] = {
            "JAK: 1) wybierz wejście mikrofonu, gałkę preampu ustaw jak do pomiarów  2) załóż kalibrator na kapsułę i włącz (1 kHz)  "
            "3) ZMIERZ TON KALIBRATORA (3 s)  4) zdejmij kalibrator - gałki preampu już nie ruszaj.",
            "JAK: 1) miernik SPL tuż przy mikrofonie (ważenie C lub A, wolno)  2) SZUM: START z głośnika L lub P  "
            "3) wpisz odczyt miernika i ZAPISZ KALIBRACJĘ (4 s) - szum wyłączy się sam.",
            "JAK: czułość z karty mikrofonu, wzmocnienie ze skali gałki preampu, poziom A16 dla 0 dBFS z jego ustawień. "
            "Dokładność zależy od skali gałki (około ±2 dB)." };
        const int m = jlimit (1, 3, methodBox.getSelectedId());
        auto box = methodArea.withTrimmedTop (m == 1 ? 50 : (m == 2 ? 121 : 90));
        if (box.getHeight() > 12)
        {
            g.setFont (mfont (10.0f, true));
            g.setColour (darkPlate ? th.text.withAlpha (0.8f) : th.textDim);
            g.drawFittedText (pl (steps[m - 1]), box, Justification::topLeft, jmax (1, box.getHeight() / 13), 0.85f);
        }
    }
    drawCalStatus (g, calArea.toFloat());

    // speakers: type of each row
    for (int i = 0; i < 3 && i < static_cast<int> (s.speakers.size()); ++i)
    {
        auto x = spkArea.withTrimmedTop (i * 29).withHeight (26);
        x.removeFromLeft (74 + (x.getWidth() - 74) * 62 / 100 + 6);
        g.setFont (mfont (10.0f, true));
        g.setColour (darkPlate ? th.text.withAlpha (0.85f) : th.textDim);
        g.drawFittedText (s.speakers[static_cast<size_t> (i)].isSub ? pl ("subwoofer\n15-300 Hz") : pl ("szerokopasm.\n20 Hz-20 kHz"), x, Justification::centredLeft, 2, 0.8f);
        render::drawLed (g, { static_cast<float> (spkOn[i].getX()) - 2.0f, static_cast<float> (x.getCentreY()) }, 0.0f, speakerColour (i), 0.0f);
    }
    {
        auto x = posArea;
        x.removeFromRight (72);
        render::drawEngraved (g, pl ("POZYCJA MIKROFONU:  ") + String (s.position), x.toFloat(), mfont (12.0f, true), th.text, darkPlate, Justification::centredLeft);
    }
    drawRunStatus (g, runArea.toFloat());
    drawPlot (g, plotArea.toFloat());
    drawTable (g, tableArea.toFloat());
}

} // namespace mateo::gui
