// Mateo Engineering Studio Pro - LAB (measurement suite) and CIRCUIT LAB (SPICE simulator) pages
#include <algorithm>   // GCC 15: no longer included indirectly
#include <cstdint>   // GCC 15: no longer included indirectly
#include "Pages.h"
#include "../PluginProcessor.h"
#include "../../Core/Circuit/SpiceParser.h"

#include <thread>

namespace mateo::gui
{

using namespace juce;

namespace
{
    struct Cancelled {};

    void drawPlotFrame (Graphics& g, Rectangle<float> r, const Theme& th, const String& title)
    {
        render::drawDisplayWindow (g, r, th, th.accent);
        g.setColour (th.accent);
        g.setFont (mfont (11.5f, true));
        g.drawText (title, r.reduced (10.0f, 6.0f).toNearestInt(), Justification::topLeft);
    }

    const char* kExampleNames[] = { "12AX7 - wspólna katoda", "NPN klasy A, emiter częściowo odsprzęgnięty", "Op-amp x11 na uginającym się zasilaniu",
                                    "Transformator audio 1:2 z obciążeniem", "Ogranicznik diodowy", "Wtórnik źródłowy JFET", "Prostownik + filtr RC (tętnienia)",
                                    "Pentoda EF86 - stopień wzmacniający", "MOSFET - wspólne źródło" };
    constexpr int kNumExamples = 9;

    const char* kExamples[] = {
        "* 12AX7 - stopien ze wspolna katoda (Mateo Circuit Lab)\n"
        "VB bplus 0 DC 250\n"
        "VIN in 0 SIN(0 1 1k) AC 1\n"
        "CIN in g 47n\n"
        "RGS g grid 33k\n"
        "RG g 0 1Meg\n"
        "XV1 plate grid k 12AX7\n"
        "RK k 0 1.5k TOL=5%\n"
        "CK k 0 22u ESR=0.5\n"
        "RP bplus plate 100k TOL=5%\n"
        "COUT plate out 100n\n"
        "RL out 0 220k\n"
        ".tran 10u 5m\n"
        ".ac dec 20 10 200k\n"
        ".probe V(out) V(k) V(grid)\n",

        "* NPN klasy A, wspolny emiter, emiter czesciowo odsprzegniety\n"
        "VCC vcc 0 DC 24\n"
        "VIN in 0 SIN(0 50m 1k) AC 1\n"
        "RS in a 600\n"
        "CIN a b 10u\n"
        "R1 vcc b 68k TOL=5%\n"
        "R2 b 0 12k TOL=5%\n"
        "RC vcc c 3.9k TOL=5%\n"
        "RE e 0 1k TOL=5%\n"
        "RE2 e x 150\n"
        "CE x 0 220u ESR=0.2 DA=0.02\n"
        "Q1 c b e QV\n"
        "COUT c out 10u\n"
        "RL out 0 47k\n"
        ".model QV NPN(IS=5p BF=80 BR=5 NF=1.15 VAF=40 CJE=40p CJC=15p)\n"
        ".tran 5u 4m\n"
        ".ac dec 20 10 1Meg\n"
        ".probe V(out) V(c) V(e)\n",

        "* Op-amp x11 na uginajacym sie zasilaniu (prad pobierany z szyn)\n"
        "VP src 0 DC 15\n"
        "RS src vcc 22\n"
        "CS vcc 0 470u\n"
        "VN vee 0 DC -15\n"
        "VIN in 0 SIN(0 1 2k) AC 1\n"
        "RF out fb 10k\n"
        "RG fb 0 1k\n"
        "XU1 in fb out vcc vee OPAMP_VINTAGE\n"
        "RL out 0 600\n"
        ".tran 2u 2m\n"
        ".ac dec 20 100 2Meg\n"
        ".probe V(out) V(vcc)\n",

        "* Transformator audio 1:2 z obciazeniem (sprzezone cewki)\n"
        "VIN in 0 SIN(0 2 50) AC 1\n"
        "RS in p 150\n"
        "L1 p 0 8 R=40\n"
        "L2 s 0 32 R=160\n"
        "K1 L1 L2 0.998\n"
        "CW s 0 200p\n"
        "RL s 0 10k\n"
        ".tran 50u 60m\n"
        ".ac dec 20 1 200k\n"
        ".probe V(s) V(p)\n",

        "* Ogranicznik diodowy\n"
        "VIN in 0 SIN(0 4 1k)\n"
        "R1 in out 2.2k\n"
        "D1 out 0 DX\n"
        "D2 0 out DX\n"
        ".model DX D(IS=2.52n N=1.752 RS=0.568 CJO=4p)\n"
        ".tran 2u 3m\n"
        ".probe V(in) V(out)\n",

        "* Wtornik zrodlowy JFET\n"
        "VDD vdd 0 DC 15\n"
        "VIN in 0 SIN(0 1 1k) AC 1\n"
        "CIN in g 100n\n"
        "RG g 0 1Meg\n"
        "J1 vdd g s JX\n"
        "RS s 0 3.3k\n"
        ".model JX NJF(VTO=-2 BETA=1.3m LAMBDA=0.01)\n"
        ".tran 5u 3m\n"
        ".ac dec 20 10 1Meg\n"
        ".probe V(s) V(g)\n",

        "* Prostownik dwupolowkowy + filtr RC: tetnienia rosna z obciazeniem\n"
        "VT a 0 SIN(0 30 50)\n"
        "VTN b 0 SIN(0 -30 50)\n"
        "D1 a raw DR\n"
        "D2 b raw DR\n"
        "CRES raw 0 2200u ESR=0.05\n"
        "RF raw rail 10\n"
        "CF rail 0 1000u\n"
        "RLOAD rail 0 100\n"
        ".model DR D(IS=10n N=1.9 RS=0.05)\n"
        ".tran 50u 150m\n"
        ".probe V(raw) V(rail)\n",

        "* Pentoda EF86 - stopien wzmacniajacy (siatka ekranowa przez 390k)\n"
        "VB bplus 0 DC 250\n"
        "VIN in 0 SIN(0 0.2 1k) AC 1\n"
        "CIN in g 100n\n"
        "RG g 0 1Meg\n"
        "RP bplus p 100k TOL=5%\n"
        "RG2 bplus s 390k TOL=5%\n"
        "CG2 s 0 100n\n"
        "RK k 0 2.2k TOL=5%\n"
        "CK k 0 47u ESR=0.3\n"
        "XV1 p s g k EF86\n"
        "COUT p out 100n\n"
        "RL out 0 470k\n"
        ".tran 10u 5m\n"
        ".ac dec 20 10 100k\n"
        ".probe V(out) V(s)\n",

        "* MOSFET - wspolne zrodlo\n"
        "VDD vdd 0 DC 15\n"
        "VIN in 0 SIN(0 0.1 1k) AC 1\n"
        "CIN in g 1u\n"
        "R1 vdd g 330k\n"
        "R2 g 0 100k\n"
        "RD vdd d 2.2k TOL=5%\n"
        "RS s 0 470\n"
        "CS s 0 100u\n"
        "M1 d g s 0 NM W=100u L=1u\n"
        "COUT d out 10u\n"
        "RL out 0 47k\n"
        ".model NM NMOS(VTO=1.5 KP=20u LAMBDA=0.01)\n"
        ".tran 10u 5m\n"
        ".ac dec 20 10 1Meg\n"
        ".probe V(out) V(d)\n"
    };
}

//==============================================================================
struct LabJob
{
    std::atomic<float> progress { 0.0f };
    std::atomic<bool> done { false }, cancel { false };
    std::mutex m;
    std::string stage;
    engine::lab::LabReport report;
};

static std::shared_ptr<LabJob>& currentLabJob()
{
    static std::shared_ptr<LabJob> job;
    return job;
}

LabPage::LabPage (MateoProcessor& p) : proc (p)
{
    runFull.onClick = [this] { start (false); };
    runQuick.onClick = [this] { start (true); };
    addAndMakeVisible (runFull);
    addAndMakeVisible (runQuick);
    addAndMakeVisible (bar);
    reportView.setMultiLine (true);
    reportView.setReadOnly (true);
    reportView.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 12.5f, Font::plain)));
    reportView.setText (pl ("MATEO LAB\n\nUruchamia kopię bieżącego układu poza torem audio i mierzy ją sygnałami laboratoryjnymi:\n"
                            "THD / THD+N / widmo harmonicznych, IMD SMPTE, charakterystyka amplitudowa i fazowa,\n"
                            "poziom szumu, aliasing, stabilność odpowiedzi impulsowej, przeciążenie +24 dBFS / DC i powrót,\n"
                            "bit-exact bypass i MIKS 0 %, deterministyczny Analog Recall, suma mono, CPU,\n"
                            "a gdy w torze jest kompresor: krzywa kompresji i czas powrotu.\n\n"
                            "Odtwarzanie audio nie jest przerywane."), false);
    addAndMakeVisible (reportView);
    startTimerHz (15);
}

LabPage::~LabPage()
{
    stopTimer();
    if (worker != nullptr && worker->joinable())
    {
        if (auto job = currentLabJob()) job->cancel = true;
        worker->join();
    }
}

void LabPage::themeChanged()
{
    bar.setColour (ProgressBar::foregroundColourId, th.accent);
    runFull.setColour (TextButton::buttonOnColourId, th.accent);
    runQuick.setColour (TextButton::buttonOnColourId, th.accent2);
}

void LabPage::start (bool quick)
{
    if (running) return;
    if (worker != nullptr && worker->joinable()) worker->join();
    auto job = std::make_shared<LabJob>();
    currentLabJob() = job;
    const auto params = proc.currentEngineParams();
    const double fs = proc.currentSampleRate();
    running = true;
    runFull.setEnabled (false);
    runQuick.setEnabled (false);
    worker = std::make_unique<std::thread> ([job, params, fs, quick]
    {
        try
        {
            auto rep = engine::lab::runFullSuite (params, fs, [job] (float f, const std::string& s)
            {
                if (job->cancel) throw Cancelled();
                job->progress = f;
                std::lock_guard<std::mutex> l (job->m);
                job->stage = s;
            }, quick);
            std::lock_guard<std::mutex> l (job->m);
            job->report = rep;
        }
        catch (const Cancelled&) {}
        job->done = true;
    });
}

void LabPage::timerCallback()
{
    auto job = currentLabJob();
    if (! running || job == nullptr) return;
    progress = job->progress.load();
    {
        std::lock_guard<std::mutex> l (job->m);
        bar.setTextToDisplay (String::fromUTF8 (job->stage.c_str()));
    }
    if (job->done)
    {
        if (worker != nullptr && worker->joinable()) worker->join();
        worker.reset();
        running = false;
        runFull.setEnabled (true);
        runQuick.setEnabled (true);
        {
            std::lock_guard<std::mutex> l (job->m);
            report = job->report;
        }
        hasReport = true;
        reportView.setText (String::fromUTF8 (engine::lab::formatReport (report).c_str()), false);
        progress = 1.0;
        repaint();
    }
}

void LabPage::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (36);
    runFull.setBounds (top.removeFromLeft (220).reduced (2));
    runQuick.setBounds (top.removeFromLeft (140).reduced (2));
    top.removeFromLeft (10);
    bar.setBounds (top.reduced (2, 6));
    r.removeFromTop (8);
    reportView.setBounds (r.removeFromLeft (r.getWidth() / 2 - 6));
}

void LabPage::paint (Graphics& g)
{
    auto r = getLocalBounds().reduced (14, 10);
    r.removeFromTop (44);
    r.removeFromLeft (r.getWidth() / 2 + 6);
    auto harm = r.removeFromTop (210).toFloat();
    r.removeFromTop (8);
    auto resp = r.removeFromTop (r.getHeight() - 112).toFloat();
    r.removeFromTop (8);
    auto checks = r.toFloat();

    Rectangle<float> curveArea;
    if (hasReport && ! report.compressionCurve.empty())
        curveArea = resp.removeFromRight (resp.getWidth() * 0.42f).withTrimmedLeft (8.0f);
    drawPlotFrame (g, harm, th, pl ("WIDMO HARMONICZNYCH  (dBc, 1 kHz: -18 dBFS / -6 dBFS)"));
    drawPlotFrame (g, resp, th, pl ("CHARAKTERYSTYKA AMPLITUDOWA I FAZOWA (-30 dBFS)"));
    drawPlotFrame (g, checks, th, pl ("LISTA TESTÓW"));
    if (! hasReport) return;

    // static compression curve measured on the running compressor model (input vs output, 1 kHz)
    if (! curveArea.isEmpty())
    {
        drawPlotFrame (g, curveArea, th, pl ("KRZYWA KOMPRESJI (1 kHz)"));
        auto a = curveArea.reduced (34.0f, 28.0f).withTrimmedBottom (-6.0f);
        double lo = 1e9, hi = -1e9;
        for (const auto& pt : report.compressionCurve) { lo = std::min ({ lo, pt.inDb, pt.outDb }); hi = std::max ({ hi, pt.inDb, pt.outDb }); }
        lo = std::floor (lo / 10.0) * 10.0; hi = std::ceil (hi / 10.0) * 10.0;
        if (hi - lo < 10.0) hi = lo + 10.0;
        auto xOf = [&] (double d) { return a.getX() + a.getWidth() * static_cast<float> ((d - lo) / (hi - lo)); };
        auto yOf = [&] (double d) { return a.getBottom() - a.getHeight() * static_cast<float> ((d - lo) / (hi - lo)); };
        g.setColour (th.screenGrid);
        for (double d = lo; d <= hi + 0.1; d += 10.0)
        {
            g.drawVerticalLine (static_cast<int> (xOf (d)), a.getY(), a.getBottom());
            g.drawHorizontalLine (static_cast<int> (yOf (d)), a.getX(), a.getRight());
        }
        g.setColour (Colours::white.withAlpha (0.25f));
        g.drawLine (xOf (lo), yOf (lo), xOf (hi), yOf (hi), 1.0f);       // 1:1 reference
        Path cp;
        for (size_t i = 0; i < report.compressionCurve.size(); ++i)
        {
            const auto& pt = report.compressionCurve[i];
            if (i == 0) cp.startNewSubPath (xOf (pt.inDb), yOf (pt.outDb)); else cp.lineTo (xOf (pt.inDb), yOf (pt.outDb));
        }
        g.setColour (th.accent2.withAlpha (0.3f)); g.strokePath (cp, PathStrokeType (5.0f));
        g.setColour (th.accent2); g.strokePath (cp, PathStrokeType (1.8f));
        for (const auto& pt : report.compressionCurve)
        {
            g.setColour (Colour (0xffffd23a));
            g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ xOf (pt.inDb), yOf (pt.outDb) }));
        }
        g.setColour (Colours::white.withAlpha (0.6f));
        g.setFont (mfont (9.5f, true));
        g.drawText (String (roundToInt (lo)), Rectangle<float> (a.getX() - 30.0f, a.getBottom() - 6.0f, 28.0f, 12.0f), Justification::centredRight);
        g.drawText (String (roundToInt (hi)), Rectangle<float> (a.getX() - 30.0f, a.getY() - 6.0f, 28.0f, 12.0f), Justification::centredRight);
        g.drawText (pl ("wejście dBFS"), Rectangle<float> (a.getRight() - 90.0f, a.getBottom() + 2.0f, 90.0f, 12.0f), Justification::centredRight);
        g.drawText (pl ("wyjście"), a.withHeight (12.0f), Justification::topLeft);
        const auto& last = report.compressionCurve.back();
        g.drawText ("max. redukcja " + String (last.grDb, 1) + " dB", a.withHeight (12.0f).translated (0.0f, 13.0f), Justification::topLeft);
    }

    // harmonic bars
    {
        auto a = harm.reduced (16.0f, 26.0f).withTrimmedBottom (-8.0f);
        const float bw = a.getWidth() / 9.0f;
        for (int h = 2; h <= 10; ++h)
        {
            const float x = a.getX() + (h - 2) * bw;
            for (int k = 0; k < 2; ++k)
            {
                const double db = k == 0 ? report.thd.harmonicsDb[h] : report.thdHot.harmonicsDb[h];
                const float frac = jlimit (0.0f, 1.0f, static_cast<float> ((db + 140.0) / 140.0));
                auto barR = Rectangle<float> (x + 6.0f + k * (bw * 0.5f - 6.0f), a.getBottom() - 14.0f - frac * (a.getHeight() - 20.0f), bw * 0.5f - 8.0f, frac * (a.getHeight() - 20.0f));
                const auto c = knobRingColour (h - 2, th).withAlpha (k == 0 ? 0.6f : 1.0f);
                g.setColour (c.withAlpha (0.25f));
                g.fillRoundedRectangle (barR.expanded (2.0f), 3.0f);
                g.setColour (c);
                g.fillRoundedRectangle (barR, 2.0f);
            }
            g.setColour (Colours::white.withAlpha (0.7f));
            g.setFont (mfont (10.0f, true));
            g.drawText ("H" + String (h), Rectangle<float> (x, a.getBottom() - 12.0f, bw, 12.0f), Justification::centred);
        }
    }

    // frequency response (magnitude and phase)
    {
        auto a = resp.reduced (40.0f, 28.0f);
        const double f0 = 10.0, f1 = 24000.0;
        auto xOf = [&] (double f) { return a.getX() + a.getWidth() * static_cast<float> (std::log (f / f0) / std::log (f1 / f0)); };
        double peakDb = 0.0;
        for (const auto& p : report.response) peakDb = std::max (peakDb, std::abs (p.magDb));
        const double range = peakDb > 5.5 ? 18.0 : 6.0;   // autoscale for equaliser curves
        auto yMag = [&] (double db) { return a.getCentreY() - static_cast<float> (jlimit (-range, range, db)) * a.getHeight() / static_cast<float> (2.0 * range); };
        auto yPh = [&] (double deg) { return a.getCentreY() - static_cast<float> (deg) * a.getHeight() / 360.0f; };     // +-180
        g.setColour (th.screenGrid);
        for (double f : { 20.0, 100.0, 1000.0, 10000.0 }) g.drawVerticalLine (static_cast<int> (xOf (f)), a.getY(), a.getBottom());
        g.drawHorizontalLine (static_cast<int> (a.getCentreY()), a.getX(), a.getRight());
        Path mag, ph;
        for (size_t i = 0; i < report.response.size(); ++i)
        {
            const auto& p = report.response[i];
            const float x = xOf (p.hz);
            if (i == 0) { mag.startNewSubPath (x, yMag (p.magDb)); ph.startNewSubPath (x, yPh (p.phaseDeg)); }
            else { mag.lineTo (x, yMag (p.magDb)); ph.lineTo (x, yPh (p.phaseDeg)); }
        }
        g.setColour (th.accent2.withAlpha (0.3f)); g.strokePath (mag, PathStrokeType (5.0f));
        g.setColour (th.accent2); g.strokePath (mag, PathStrokeType (1.8f));
        g.setColour (th.accent.withAlpha (0.8f)); g.strokePath (ph, PathStrokeType (1.2f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setFont (mfont (10.0f, true));
        g.setColour (th.accent2); g.drawText (pl ("amplituda (±") + String (roundToInt (range)) + " dB)", a.withHeight (12.0f), Justification::topRight);
        g.setColour (th.accent); g.drawText (pl ("faza (±180°)"), a.withHeight (12.0f).translated (0.0f, 12.0f), Justification::topRight);
    }

    // checklist with LEDs
    {
        auto a = checks.reduced (14.0f, 26.0f).withTrimmedBottom (-14.0f);
        struct Item { const char* name; bool ok; };
        const Item items[] = { { "Stabilność", report.stability.finite && report.stability.impulseDecays }, { "Bypass bit-exact", report.bypassExact },
                               { "MIKS 0% bit-exact", report.mixZeroExact }, { "Deterministyczność", report.deterministic },
                               { "Bezpieczne mono", report.monoLossDb > -0.5 }, { "Powrót < 1,5 s", report.stability.recoveryMs < 1500.0 } };
        const float w = a.getWidth() / 3.0f;
        for (int i = 0; i < 6; ++i)
        {
            auto cell = Rectangle<float> (a.getX() + (i % 3) * w, a.getY() + (i / 3) * 26.0f, w, 24.0f);
            const auto c = items[i].ok ? Colour (0xff3dff7a) : Colour (0xffff3a3a);
            auto dot = Rectangle<float> (10.0f, 10.0f).withCentre ({ cell.getX() + 8.0f, cell.getCentreY() });
            g.setColour (c.withAlpha (0.3f)); g.fillEllipse (dot.expanded (4.0f));
            g.setColour (c); g.fillEllipse (dot);
            g.setColour (Colours::white.withAlpha (0.85f));
            g.setFont (mfont (11.5f, true));
            g.drawText (pl (items[i].name), cell.withTrimmedLeft (20.0f), Justification::centredLeft);
        }
    }
}

//==============================================================================
struct CircuitJob
{
    std::atomic<bool> done { false };
    std::mutex m;
    juce::String text;
    struct Curve { juce::String name; std::vector<double> x, y; };
    std::vector<Curve> curves, phase;
    bool ac = false;
};

static std::shared_ptr<CircuitJob>& currentCircuitJob()
{
    static std::shared_ptr<CircuitJob> job;
    return job;
}

CircuitLabPage::CircuitLabPage (MateoProcessor& p) : proc (p)
{
    netlist.setMultiLine (true, false);
    netlist.setReturnKeyStartsNewLine (true);
    netlist.setTabKeyUsedAsCharacter (true);
    netlist.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 13.0f, Font::plain)));
    const String saved = proc.uiState.getProperty ("netlist", String()).toString();
    netlist.setText (saved.isNotEmpty() ? saved : String (kExamples[0]), false);
    netlist.onTextChange = [this] { proc.uiState.setProperty ("netlist", netlist.getText(), nullptr); };
    addAndMakeVisible (netlist);

    output.setMultiLine (true);
    output.setReadOnly (true);
    output.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain)));
    addAndMakeVisible (output);

    for (int i = 0; i < kNumExamples; ++i) examples.addItem (pl (kExampleNames[i]), i + 1);
    examples.setTextWhenNothingSelected (pl ("PRZYKŁADOWE UKŁADY..."));
    examples.onChange = [this] { if (examples.getSelectedItemIndex() >= 0) loadExample (examples.getSelectedItemIndex()); };
    addAndMakeVisible (examples);

    opBtn.onClick = [this] { run (Job::Op); };
    tranBtn.onClick = [this] { run (Job::Tran); };
    acBtn.onClick = [this] { run (Job::Ac); };
    mcBtn.onClick = [this] { run (Job::MonteCarlo); };
    importBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Importuj netlistę SPICE"), File(), "*.cir;*.sp;*.spice;*.net;*.txt");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile()) netlist.setText (f.loadFileAsString(), true);
        });
    };
    exportBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Eksportuj netlistę SPICE"), File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("mateo_circuit.cir"), "*.cir");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == File()) return;
            circuit::Circuit c;
            const auto pr = circuit::SpiceParser::parse (netlist.getText().toStdString(), c);
            if (pr.ok) { c.finalize(); f.replaceWithText (c.toSpice()); }
            else f.replaceWithText (netlist.getText());
        });
    };
    translateBtn.setTooltip (pl ("Zamienia netlistę w urządzenie audio działające w czasie rzeczywistym i wstawia je do MATRYCY "
                                 "(wejście: źródło VIN, wyjście: pierwsze .probe V(...); opcjonalnie linia .audio in=VIN out=V(out) norm=on)"));
    translateBtn.onClick = [this]
    {
        proc.translateNetlist (netlist.getText(), true);
        waitingForTranslation = true;
        output.setText (pl ("Tłumaczę netlistę na urządzenie audio (punkt pracy, impedancje, 16 instancji: 8 miejsc x 2 kanały)..."), false);
    };
    for (auto* b : { &opBtn, &tranBtn, &acBtn, &mcBtn, &importBtn, &exportBtn, &translateBtn }) addAndMakeVisible (b);
    startTimerHz (10);
}

CircuitLabPage::~CircuitLabPage()
{
    stopTimer();
    if (worker != nullptr && worker->joinable()) worker->join();
}

void CircuitLabPage::themeChanged()
{
    examples.setColour (ComboBox::textColourId, th.accent);
    translateBtn.setColour (TextButton::buttonColourId, th.accent.withAlpha (0.55f));
}

void CircuitLabPage::loadExample (int index)
{
    if (isPositiveAndBelow (index, kNumExamples)) netlist.setText (kExamples[index], true);
}

void CircuitLabPage::run (Job jobType)
{
    if (running) return;
    if (worker != nullptr && worker->joinable()) worker->join();
    auto job = std::make_shared<CircuitJob>();
    currentCircuitJob() = job;
    running = true;
    const std::string text = netlist.getText().toStdString();
    output.setText (pl ("obliczam..."), false);

    worker = std::make_unique<std::thread> ([job, text, jobType]
    {
        String out;
        circuit::Circuit c;
        const auto pr = circuit::SpiceParser::parse (text, c);
        for (const auto& e : pr.errors) out << pl ("BŁĄD: ") << String::fromUTF8 (e.c_str()) << "\n";
        for (const auto& w : pr.warnings) out << "uwaga: " << String::fromUTF8 (w.c_str()) << "\n";
        if (! pr.ok)
        {
            std::lock_guard<std::mutex> l (job->m);
            job->text = out;
            job->done = true;
            return;
        }
        c.finalize();

        std::vector<std::string> probes = pr.probes;
        if (probes.empty())
            for (int i = 0; i < c.numNodes() && probes.size() < 4; ++i)
                if (c.nodeName (i).rfind ("#", 0) != 0) probes.push_back ("V(" + c.nodeName (i) + ")");

        auto findCmd = [&c] (circuit::AnalysisCommand::Type t) -> const circuit::AnalysisCommand*
        {
            for (const auto& cmd : c.commands) if (cmd.type == t) return &cmd;
            return nullptr;
        };

        std::vector<CircuitJob::Curve> curves, phase;
        bool ac = false;
        if (jobType == Job::Op)
        {
            const auto op = c.operatingPoint();
            out << String::fromUTF8 (c.operatingPointReport (op, {}).c_str());
        }
        else if (jobType == Job::Tran)
        {
            circuit::AnalysisCommand def; def.tstep = 10e-6; def.tstop = 5e-3;
            const auto* cmd = findCmd (circuit::AnalysisCommand::Type::Tran);
            const auto& t = cmd ? *cmd : def;
            const double tstop = std::min (t.tstop, 2000.0 * std::max (t.tstep, 1e-9) * 50.0);
            const auto r = c.transient (t.tstep, tstop, t.tstart, probes, {}, t.tmax);
            out << ".TRAN " << String::fromUTF8 (r.message.c_str()) << "  (" << (int) r.time.size() << pl (" punktów)\n");
            for (size_t p = 0; p < r.probes.size(); ++p)
            {
                CircuitJob::Curve cv;
                cv.name = r.probes[p];
                cv.x = r.time;
                for (auto& x : cv.x) x *= 1000.0;
                cv.y = r.data[p];
                double mn = 1e30, mx = -1e30;
                for (double v : cv.y) { mn = std::min (mn, v); mx = std::max (mx, v); }
                out << "  " << cv.name << ": min " << String (mn, 4) << " V, maks " << String (mx, 4) << " V, p-p " << String (mx - mn, 4) << " V\n";
                curves.push_back (std::move (cv));
            }
        }
        else if (jobType == Job::Ac)
        {
            ac = true;
            circuit::AnalysisCommand def; def.pointsPerDecade = 20; def.fstart = 10.0; def.fstop = 100000.0;
            const auto* cmd = findCmd (circuit::AnalysisCommand::Type::Ac);
            const auto& a = cmd ? *cmd : def;
            const auto r = c.ac (a.pointsPerDecade, a.fstart, a.fstop, probes);
            out << ".AC " << String::fromUTF8 (r.message.c_str()) << "\n";
            for (size_t p = 0; p < r.probes.size(); ++p)
            {
                CircuitJob::Curve m, ph;
                m.name = ph.name = r.probes[p];
                for (size_t i = 0; i < r.freq.size(); ++i)
                {
                    m.x.push_back (r.freq[i]);
                    ph.x.push_back (r.freq[i]);
                    m.y.push_back (20.0 * std::log10 (std::abs (r.data[p][i]) + 1e-30));
                    ph.y.push_back (std::arg (r.data[p][i]) * 180.0 / MathConstants<double>::pi);
                }
                // unwrap the phase so the Bode plot has no 360 degree jumps
                for (size_t i = 1; i < ph.y.size(); ++i)
                {
                    while (ph.y[i] - ph.y[i - 1] > 180.0) ph.y[i] -= 360.0;
                    while (ph.y[i] - ph.y[i - 1] < -180.0) ph.y[i] += 360.0;
                }
                // -3 dB points relative to the maximum
                double mx = -1e9; for (double v : m.y) mx = std::max (mx, v);
                double lo = 0.0, hi = 0.0;
                for (size_t i = 0; i < m.y.size(); ++i) if (m.y[i] >= mx - 3.0) { if (lo == 0.0) lo = m.x[i]; hi = m.x[i]; }
                out << "  " << m.name << ": maks " << String (mx, 2) << " dB, pasmo -3 dB " << String (lo, 1) << " Hz .. " << String (hi, 1) << " Hz\n";
                curves.push_back (std::move (m));
                phase.push_back (std::move (ph));
            }
        }
        else
        {
            out << pl ("MONTE CARLO (8 egzemplarzy, tolerancje TOL= elementów)\n");
            std::vector<std::vector<double>> vals (probes.size());
            for (int run = 0; run < 8; ++run)
            {
                c.applyTolerances (static_cast<std::uint64_t> (1000 + run));
                const auto op = c.operatingPoint();
                for (size_t p = 0; p < probes.size(); ++p) vals[p].push_back (op.ok ? c.evalProbe (probes[p], op.x) : 0.0);
            }
            for (size_t p = 0; p < probes.size(); ++p)
            {
                double mn = 1e30, mx = -1e30, mean = 0.0;
                for (double v : vals[p]) { mn = std::min (mn, v); mx = std::max (mx, v); mean += v / vals[p].size(); }
                out << "  " << String (probes[p]) << pl (": średnio ") << String (mean, 4) << " V, rozrzut " << String (mn, 4) << " .. " << String (mx, 4) << " V\n";
                CircuitJob::Curve cv;
                cv.name = probes[p];
                for (size_t i = 0; i < vals[p].size(); ++i) { cv.x.push_back (static_cast<double> (i + 1)); cv.y.push_back (vals[p][i]); }
                curves.push_back (std::move (cv));
            }
        }

        std::lock_guard<std::mutex> l (job->m);
        job->text = out;
        job->curves = std::move (curves);
        job->phase = std::move (phase);
        job->ac = ac;
        job->done = true;
    });
}

void CircuitLabPage::timerCallback()
{
    if (waitingForTranslation && ! proc.netlistBusy())
    {
        waitingForTranslation = false;
        output.setText (proc.netlistStatus() + (proc.netlistReady() ? pl ("\n\nUrządzenie „Układ z Circuit Lab” jest w zakładce MATRYCA. "
                                                                         "Każda zmiana netlisty wymaga ponownego TŁUMACZ NA AUDIO.") : String()), false);
    }
    auto job = currentCircuitJob();
    if (! running || job == nullptr || ! job->done) return;
    if (worker != nullptr && worker->joinable()) worker->join();
    worker.reset();
    running = false;
    std::lock_guard<std::mutex> l (job->m);
    output.setText (job->text, false);
    curves.clear(); phaseCurves.clear();
    int ci = 0;
    for (auto& c : job->curves) curves.push_back ({ c.name, c.x, c.y, knobRingColour (ci++ * 3, th) });
    ci = 0;
    for (auto& c : job->phase) phaseCurves.push_back ({ c.name, c.x, c.y, knobRingColour (ci++ * 3, th).withAlpha (0.7f) });
    logX = job->ac;
    repaint();
}

void CircuitLabPage::visibilityChanged()
{
    // the schematic editor and the workshop can hand a netlist over to the Circuit Lab
    if (! isShowing()) return;
    const String saved = proc.uiState.getProperty ("netlist", String()).toString();
    if (saved.isNotEmpty() && saved != netlist.getText()) netlist.setText (saved, false);
}

void CircuitLabPage::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (34);
    examples.setBounds (top.removeFromLeft (260).reduced (2));
    for (auto* b : { &opBtn, &tranBtn, &acBtn, &mcBtn, &importBtn, &exportBtn })
        b->setBounds (top.removeFromLeft (118).reduced (2));
    top.removeFromLeft (8);
    translateBtn.setBounds (top.removeFromLeft (190).reduced (2));
    r.removeFromTop (8);
    auto left = r.removeFromLeft (520);
    netlist.setBounds (left.removeFromTop (left.getHeight() - 210));
    left.removeFromTop (8);
    output.setBounds (left);
}

void CircuitLabPage::paint (Graphics& g)
{
    auto r = getLocalBounds().reduced (14, 10);
    r.removeFromTop (42);
    r.removeFromLeft (532);
    auto plot = r.toFloat();
    drawPlotFrame (g, plot, th, logX ? pl ("WYKRES BODEGO (amplituda dB / faza °)") : pl ("PRZEBIEGI / WYNIKI"));
    if (curves.empty())
    {
        g.setColour (Colours::white.withAlpha (0.45f));
        g.setFont (mfont (12.0f));
        g.drawFittedText (pl ("Mateo Circuit Lab: zmodyfikowana analiza węzłowa (MNA) + Newton-Raphson.\n"
                              "R C(ESR/upływ/DA) L K V I D Q J M, triody 12AX7/12AU7/12AT7, pentoda EF86, makromodele op-ampów z prawdziwymi szynami zasilania.\n"
                              "Edytuj netlistę, potem uruchom .OP, .TRAN, .AC albo Monte Carlo tolerancji TOL=."),
                          plot.reduced (30.0f).toNearestInt(), Justification::centred, 6);
        return;
    }
    auto a = plot.reduced (50.0f, 34.0f);
    auto magArea = logX ? a.removeFromTop (a.getHeight() * 0.62f) : a;
    if (logX) a.removeFromTop (26.0f);

    auto drawSet = [&] (const std::vector<Curve>& set, Rectangle<float> area, bool logScale)
    {
        double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
        for (const auto& c : set)
            for (size_t i = 0; i < c.x.size(); ++i)
            {
                x0 = std::min (x0, c.x[i]); x1 = std::max (x1, c.x[i]);
                y0 = std::min (y0, c.y[i]); y1 = std::max (y1, c.y[i]);
            }
        if (x1 <= x0) x1 = x0 + 1.0;
        if (y1 - y0 < 1e-9) { y0 -= 1.0; y1 += 1.0; }
        const double pad = 0.08 * (y1 - y0);
        y0 -= pad; y1 += pad;
        auto xOf = [&] (double x) { return area.getX() + area.getWidth() * static_cast<float> (logScale ? std::log (x / x0) / std::log (x1 / x0) : (x - x0) / (x1 - x0)); };
        auto yOf = [&] (double y) { return area.getBottom() - area.getHeight() * static_cast<float> ((y - y0) / (y1 - y0)); };
        g.setColour (th.screenGrid);
        for (int i = 0; i <= 8; ++i) g.drawHorizontalLine (static_cast<int> (area.getY() + area.getHeight() * i / 8.0f), area.getX(), area.getRight());
        for (int i = 0; i <= 10; ++i) g.drawVerticalLine (static_cast<int> (area.getX() + area.getWidth() * i / 10.0f), area.getY(), area.getBottom());
        g.setColour (Colours::white.withAlpha (0.55f));
        g.setFont (mfont (10.0f));
        g.drawText (String (y1, 3), Rectangle<float> (area.getX() - 48.0f, area.getY() - 6.0f, 46.0f, 12.0f), Justification::centredRight);
        g.drawText (String (y0, 3), Rectangle<float> (area.getX() - 48.0f, area.getBottom() - 6.0f, 46.0f, 12.0f), Justification::centredRight);
        g.drawText (String (x0, 3), Rectangle<float> (area.getX() - 20.0f, area.getBottom() + 2.0f, 60.0f, 12.0f), Justification::centredLeft);
        g.drawText (String (x1, 3) + (logScale ? " Hz" : (curves.front().x.size() <= 8 ? " egz." : " ms")), Rectangle<float> (area.getRight() - 70.0f, area.getBottom() + 2.0f, 70.0f, 12.0f), Justification::centredRight);
        int legend = 0;
        for (const auto& c : set)
        {
            Path p;
            for (size_t i = 0; i < c.x.size(); ++i)
            {
                const float x = xOf (std::max (c.x[i], logScale ? 1e-12 : -1e300)), y = yOf (c.y[i]);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (c.colour.withAlpha (0.25f));
            g.strokePath (p, PathStrokeType (4.0f));
            g.setColour (c.colour);
            g.strokePath (p, PathStrokeType (1.4f));
            g.setFont (mfont (10.5f, true));
            g.drawText (c.name, Rectangle<float> (area.getRight() - 150.0f, area.getY() + 4.0f + 13.0f * legend++, 146.0f, 12.0f), Justification::centredRight);
        }
    };
    drawSet (curves, magArea, logX);
    if (logX && ! phaseCurves.empty()) drawSet (phaseCurves, a, true);
}

} // namespace mateo::gui
