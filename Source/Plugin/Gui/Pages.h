// Mateo Engineering Studio Pro - editor pages: STUDIO, TOR, LAB, CIRCUIT LAB, ŚRODOWISKO
#pragma once
#include <cstdint>   // GCC 15: no longer included indirectly

#include "Meters.h"
#include "MateoLookAndFeel.h"
#include "../../Core/Engine/Measurement.h"
#include "../../Core/Circuit/Circuit.h"
#include "../../Core/Engine/EqStages.h"
#include "../Lang.h"
#include "../AcousticRunner.h"
#include "../AcousticSession.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <deque>
#include <set>
#include "../../Core/Engine/AnalogDna.h"
#include "../../Core/Engine/HardwareMatch.h"
#include "../../Core/Circuit/Schematic.h"
#include "../../Core/Circuit/CircuitTools.h"
#include "../../Core/Analysis/ReferenceMatch.h"
#include "../../Core/Analysis/Analyzers.h"
#include "../../Core/Monitor/AsyncSource.h"
#include "../ListeningProfiles.h"
#include "../Platform/SystemAudioCapture.h"
#include "../../Core/Spatial/VirtualRoom.h"
#include "../../Core/Spatial/AmbiScene.h"
#include "../../Core/Spatial/AmbiDecoder.h"
#include "../../Core/Spatial/Adm.h"
#include <map>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <mutex>
#include <thread>

class MateoProcessor;

namespace mateo::gui
{

using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
class MacroKnob : public juce::Component
{
public:
    MacroKnob (APVTS& s, const juce::String& id, const juce::String& label, const juce::String& tip);
    void setRingColour (juce::Colour c);
    void setTheme (const Theme& t);
    void setOnFaceplate (bool b) { onFaceplate = b; }   // knob sits on a device faceplate (not on the case)
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;

private:
    APVTS& state;
    juce::String paramId, caption;
    juce::Colour textColour { juce::Colours::white };
    bool onFaceplate = false, lightFace = false;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
class Page : public ThemedComponent
{
public:
    virtual void refresh (engine::AnalogEngine&) {}
};

//==============================================================================
class StudioPage : public Page
{
public:
    StudioPage (MateoProcessor& p);
    ~StudioPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void updateLedColours();
    std::function<void (int device, juce::Component* anchor)> onColourRequest;

private:
    MateoProcessor& proc;
    std::array<std::unique_ptr<DevicePanel>, engine::kChainPositions + 1> devices;   // stages + supply
    std::vector<std::unique_ptr<MacroKnob>> knobs;
    VuMeter vuL { 0 }, vuR { 1 };
    LedMeter ledIn { true }, ledOut { false };
    juce::Rectangle<int> infoArea;
    Oscilloscope scope;
    SpectrumAnalyser spectrum;
    Vectorscope vector;
    juce::ComboBox slotBoxes[4];
    juce::Label slotLabels[4];
    std::unique_ptr<APVTS::ComboBoxAttachment> slotAttach[4];
    juce::String info, modelText;
    bool chainMode = false;
};

//==============================================================================
// TOR: the whole analog chain - order of devices, equaliser, compressor and the power network
class GainReductionMeter : public ThemedComponent
{
public:
    void tick (engine::AnalogEngine& e) override;
    void paint (juce::Graphics&) override;
    void setActive (bool a) { active = a; }

private:
    float needle = 0.0f, peak = 0.0f;
    int hold = 0;
    bool active = false;
};

class ChainPage : public Page
{
public:
    ChainPage (MateoProcessor& p);
    ~ChainPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void updateLedColours() { repaint(); }

private:
    struct LabeledBox
    {
        juce::ComboBox box;
        juce::Label label;
        std::unique_ptr<APVTS::ComboBoxAttachment> attach;
    };
    void addBox (LabeledBox& b, const char* paramId, const juce::String& caption, const juce::StringArray& items);
    MacroKnob& addKnob (std::vector<std::unique_ptr<MacroKnob>>& set, const char* id, const char* caption, const char* tip);
    void layoutBox (LabeledBox& b, juce::Rectangle<int> cell);
    void updateResponse (const engine::EngineParams& p);
    void drawDiagram (juce::Graphics& g, juce::Rectangle<float> r);
    void drawEqPanel (juce::Graphics& g, juce::Rectangle<float> r);
    void drawCompPanel (juce::Graphics& g, juce::Rectangle<float> r);
    void drawPowerPanel (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    LabeledBox slots[4], eqBox, compBox, orderBox;
    LabeledBox pqLowFreq, pqHighFreq, pqAttenFreq, busBox, mainsBox;
    std::vector<std::unique_ptr<MacroKnob>> passiveKnobs, consoleKnobs, compKnobs, powerKnobs;
    juce::ToggleButton linkBtn { pl ("POŁĄCZENIE STEREO (L+P)") };
    std::unique_ptr<APVTS::ButtonAttachment> linkAttach;
    GainReductionMeter grMeter;

    // panel rectangles (set in resized)
    juce::Rectangle<int> diagramArea, eqArea, compArea, powerArea, eqCurveArea, grHistoryArea;

    // GUI-side copies of the equaliser circuits, used only to draw the response curve
    engine::PassiveEqStage guiPassive;
    engine::ConsoleEqStage guiConsole;
    engine::PassiveEqControls lastPeq;
    engine::ConsoleEqControls lastCeq;
    engine::StageType lastEqType = engine::StageType::Count;
    std::vector<float> responseDb;

    // live state from the engine
    int stageTypes[engine::kChainPositions] {};
    float activity[engine::kChainPositions] {};
    float railV[3] {}, railNom[3] {}, railRipple[3] {};
    bool railUsed[3] {};
    float mainsLoad = 1.0f, humDb = -200.0f, grDb = 0.0f;
    std::deque<float> grHistory;
    engine::EngineParams params;
    int frame = 0;
};

//==============================================================================
// MATRYCA: the Analog Matrix editor - 8 free slots, series or two parallel lanes, real impedances
class MatrixPage : public Page, private juce::Timer
{
public:
    MatrixPage (MateoProcessor& p);
    ~MatrixPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    void refreshLibrary();
    juce::Rectangle<int> cardBounds (int k) const;

    struct SlotUI
    {
        juce::ComboBox type;
        juce::ToggleButton on;
        std::unique_ptr<MacroKnob> trim;
        std::unique_ptr<APVTS::ComboBoxAttachment> typeAttach;
        std::unique_ptr<APVTS::ButtonAttachment> onAttach;
    };
    MateoProcessor& proc;
    SlotUI slots[engine::kMatrixSlots];
    juce::ComboBox topology, library;
    std::unique_ptr<APVTS::ComboBoxAttachment> topologyAttach;
    juce::Slider blend { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    std::unique_ptr<APVTS::SliderAttachment> blendAttach;
    juce::Label blendLabel;
    juce::TextButton enableBtn { pl ("WŁĄCZ MATRYCĘ") }, saveBtn { "ZAPISZ TOR" }, loadBtn { "WCZYTAJ TOR" }, copyBtn { pl ("KOPIUJ OBECNY TOR") };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> userChains;

    int stageTypes[engine::kChainPositions] {};
    float activity[engine::kChainPositions] {}, zOut[engine::kChainPositions] {}, zLoad[engine::kChainPositions] {}, cpuUs[engine::kChainPositions] {};
    float railV[3] {};
    bool matrixMode = false, parallel = false;
    float grDb = 0.0f;
    int netFailures = 0;
    juce::String netStatus;
};

//==============================================================================
// DNA: the Analog DNA generator - genes, full list of changes with locks, code, crossover, fingerprint
class DnaChangeList : public juce::Component
{
public:
    std::vector<mateo::dna::Change> changes;
    std::set<std::string>* locks = nullptr;
    std::function<void()> onLockChanged;
    Theme th = makeTheme (0, {});
    juce::String emptyText;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    static constexpr int kRowH = 21, kHeadH = 24;
};

class DnaPage : public Page, private juce::Timer
{
public:
    DnaPage (MateoProcessor& p);
    ~DnaPage() override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    mateo::dna::Genome genome() const;
    void setGenome (const mateo::dna::Genome& g);
    void propose();
    void storeGenome();

    MateoProcessor& proc;
    juce::Slider genes[mateo::dna::kGenes];
    juce::Label geneLabels[mateo::dna::kGenes];
    juce::ComboBox family;
    juce::Slider mutation { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label mutationLabel, seedLabel;
    juce::TextButton newSeed { "LOSUJ ZIARNO" }, generateBtn { pl ("GENERUJ PROPOZYCJĘ") }, applyBtn { "ZASTOSUJ" }, crossBtn { pl ("KRZYŻUJ A × B") },
                     measureBtn { pl ("ZMIERZ DNA BRZMIENIA") }, copyBtn { "KOPIUJ KOD" }, loadBtn { "WCZYTAJ KOD" }, unlockBtn { pl ("ODBLOKUJ WSZYSTKO") };
    juce::TextEditor code;
    DnaChangeList list;
    std::set<std::string> locks;
    std::uint32_t seed = 1;
    bool proposalIsCross = false;
    mateo::engine::lab::DnaFingerprint measured;
    bool hasMeasured = false;
    float progress = 0.0f;
    juce::Rectangle<int> radarArea;
};

//==============================================================================
// PRZESTRZEŃ: Stereo Reality Engine, stereo image per band (input vs output), transient panel
class SpacePage : public Page
{
public:
    SpacePage (MateoProcessor& p);
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Band { float corrIn = 1, corrOut = 1, sideIn = -100, sideOut = -100, monoIn = 0, monoOut = 0; };
    MateoProcessor& proc;
    std::vector<std::unique_ptr<MacroKnob>> knobs;
    juce::ToggleButton monoSafe { pl ("GŁĘBIA BEZPIECZNA DLA MONO") };
    std::unique_ptr<APVTS::ButtonAttachment> monoAttach;
    Vectorscope vector;
    Band bands[3];
    std::vector<float> bufL = std::vector<float> (4096), bufR = std::vector<float> (4096), inL = std::vector<float> (4096), inR = std::vector<float> (4096);
    std::array<float, engine::Diagnostics::kTransPoints> tIn {}, tOut {};
    float tPkIn = -200, tPkOut = -200, tCrIn = 0, tCrOut = 0, tAtkIn = 0, tAtkOut = 0, tAvg = 0;
    int tCount = 0, lastSeq = -1;
    double fs = 48000.0;
    juce::Rectangle<int> bandArea, transArea;
};

//==============================================================================
class LabPage : public Page, private juce::Timer
{
public:
    LabPage (MateoProcessor& p);
    ~LabPage() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void themeChanged() override;

private:
    void start (bool quick);
    void timerCallback() override;

    MateoProcessor& proc;
    juce::TextButton runFull { pl ("PEŁNY ZESTAW TESTÓW") }, runQuick { pl ("SZYBKI TEST") };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    juce::TextEditor reportView;
    std::unique_ptr<std::thread> worker;
    std::atomic<bool> running { false }, finished { false };
    std::atomic<float> progressValue { 0.0f };
    juce::String stageText;
    juce::CriticalSection lock;
    engine::lab::LabReport report;
    bool hasReport = false;
};

//==============================================================================
class CircuitLabPage : public Page, private juce::Timer
{
public:
    CircuitLabPage (MateoProcessor& p);
    ~CircuitLabPage() override;
    void visibilityChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void themeChanged() override;

private:
    enum class Job { Op, Tran, Ac, MonteCarlo };
    void run (Job j);
    void timerCallback() override;
    void loadExample (int index);

    MateoProcessor& proc;
    juce::TextEditor netlist, output;
    juce::TextButton opBtn { "LICZ .OP" }, tranBtn { "LICZ .TRAN" }, acBtn { "LICZ .AC" }, mcBtn { "MONTE CARLO x8" };
    juce::TextButton importBtn { "IMPORT SPICE" }, exportBtn { "EKSPORT SPICE" };
    juce::TextButton translateBtn { pl ("TŁUMACZ NA AUDIO") };
    bool waitingForTranslation = false;
    juce::ComboBox examples;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<std::thread> worker;
    std::atomic<bool> running { false }, finished { false };
    juce::CriticalSection lock;

    // results for plotting
    struct Curve { juce::String name; std::vector<double> x, y; juce::Colour colour; };
    std::vector<Curve> curves, phaseCurves;
    bool logX = false;
    juce::String xLabel, yLabel, resultText;
};

//==============================================================================
class EnvironmentPage : public Page
{
public:
    EnvironmentPage (MateoProcessor& p);
    void refresh (engine::AnalogEngine& e) override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void themeChanged() override;

private:
    struct Row
    {
        juce::String id;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<APVTS::SliderAttachment> attach;
    };
    MateoProcessor& proc;
    std::vector<Row> rows;
    juce::ToggleButton matching { pl ("PAROWANIE ELEMENTÓW (idealna para L/P)") }, recall { pl ("ANALOG RECALL (powtarzalne odtwarzanie)") }, monoSafe { pl ("GŁĘBIA BEZPIECZNA DLA MONO") };
    std::unique_ptr<APVTS::ButtonAttachment> matchingA, recallA, monoA;
    juce::ComboBox busBox, mainsBox;
    std::unique_ptr<APVTS::ComboBoxAttachment> busA, mainsA;
    juce::TextButton newUnit { pl ("NOWY EGZEMPLARZ (LOSOWY NUMER)") }, opReport { pl ("ODCZYTAJ PUNKTY PRACY") };
    HistoryPlot history;
    juce::TextEditor opText;
    float cpuUs[engine::kChainPositions] {};
    int stageTypes[engine::kChainPositions] {};
    float newton = 0.0f, cpu = 0.0f, nullDb = -200.0f;
    int frame = 0;
};

//==============================================================================
// Etap 5: plot in a display window (frequency responses, device curves, scope traces)
class PlotView : public ThemedComponent
{
public:
    struct Series { juce::String name; std::vector<double> x, y; juce::Colour colour; bool dashed = false; };
    void setData (std::vector<Series> s, bool logXAxis, bool logYAxis, const juce::String& xl, const juce::String& yl, const juce::String& t)
    {
        series = std::move (s); logX = logXAxis; logY = logYAxis; xLabel = xl; yLabel = yl; title = t; message.clear(); repaint();
    }
    void setMessage (const juce::String& t, const juce::String& m) { title = t; message = m; series.clear(); repaint(); }
    void paint (juce::Graphics&) override;

    std::vector<Series> series;
    bool logX = false, logY = false;
    juce::String xLabel, yLabel, title, message;
};

//==============================================================================
// SCHEMAT: schematic editor -> netlist, .OP voltages on the drawing, animated current, current scope
class SchematicCanvas : public ThemedComponent, private juce::Timer
{
public:
    enum class Tool { Select, Wire, Place };
    SchematicCanvas();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void clearResults() { nodeV.clear(); partI.clear(); hasOp = false; repaint(); }
    void rotateSelected();
    void deleteSelected();

    mateo::circuit::schematic::Schematic sch;
    Tool tool = Tool::Select;
    mateo::circuit::schematic::PartKind placeKind = mateo::circuit::schematic::PartKind::Resistor;
    int selPart = -1, selWire = -1;
    std::map<std::string, double> nodeV, partI;
    std::map<juce::String, std::pair<int, int>> nodeTagAt;
    bool hasOp = false;
    std::string probePart;
    std::function<void()> onEdited, onSelection;
    static constexpr float kGrid = 14.0f;

private:
    void timerCallback() override;
    juce::Point<float> toScreen (mateo::circuit::schematic::GridPoint p) const;
    mateo::circuit::schematic::GridPoint toGrid (juce::Point<float> p) const;
    void drawPart (juce::Graphics& g, const mateo::circuit::schematic::Part& p, bool selected);
    int wireAt (juce::Point<float> p) const;
    mateo::circuit::schematic::GridPoint dragStart, wireEnd, hover;
    bool dragging = false, wiring = false;
    float phase = 0.0f;
    juce::Point<float> origin { 10.0f, 10.0f };
};

class SchematicPage : public Page
{
public:
    SchematicPage (MateoProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void themeChanged() override;

private:
    void selectTool (int index);
    void updateProperties();
    void edited();
    void runOp();
    void runAc();
    void runTran();
    MateoProcessor& proc;
    SchematicCanvas canvas;
    PlotView plot;
    juce::OwnedArray<juce::TextButton> tools;
    juce::ComboBox examples, modelBox;
    juce::TextButton newBtn { "NOWY" }, opBtn { "LICZ .OP" }, acBtn { "LICZ .AC" }, tranBtn { "LICZ .TRAN" }, probeBtn { pl ("SONDA PRĄDU") },
                     toLabBtn { "DO CIRCUIT LAB" }, audioBtn { pl ("TŁUMACZ NA AUDIO") }, rotateBtn { pl ("OBRÓĆ") }, deleteBtn { pl ("USUŃ") };
    juce::TextEditor valueEd, freqEd;
    juce::Label partTitle, valueLabel, freqLabel, modelLabel, descLabel, status;
    juce::Rectangle<int> toolArea, propArea;
};

//==============================================================================
// WARSZTAT: Component Designer, Failure Lab with PCB parasitics, optimizer of component values
class WorkshopPage : public Page, private juce::Timer
{
public:
    WorkshopPage (MateoProcessor& p);
    ~WorkshopPage() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void themeChanged() override;
    void visibilityChanged() override;

private:
    void timerCallback() override;
    void loadPart (int index);
    void updateCurves();
    void saveUserPart();
    void setSource (const juce::String& text, const juce::String& from);
    void refreshElements();
    juce::String faultyNetlist (bool withFaults, bool withPcb) const;
    void compare();
    void startOptimise();

    MateoProcessor& proc;
    // designer
    juce::ComboBox partBox;
    juce::Label partDesc, nameLabel;
    struct ParamUI { juce::String key; std::unique_ptr<juce::Slider> slider; std::unique_ptr<juce::Label> label; bool logScale = false; };
    std::vector<ParamUI> paramUI;
    juce::String partKind;
    PlotView curves;
    juce::TextEditor nameEd;
    juce::TextButton saveBtn { "ZAPISZ DO BIBLIOTEKI" };
    // failure lab
    juce::String source, sourceFrom;
    juce::TextButton fromSchBtn { "ZE SCHEMATU" }, fromLabBtn { "Z CIRCUIT LAB" }, addFaultBtn { pl ("DODAJ USTERKĘ") }, clearBtn { pl ("WYCZYŚĆ") },
                     compareBtn { pl ("PORÓWNAJ (.AC)") }, audioBtn { pl ("TŁUMACZ NA AUDIO") };
    juce::ComboBox elementBox, faultBox;
    juce::Slider severity { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::ToggleButton pcbToggle { pl ("PASOŻYTY PCB") };
    juce::Slider nodeCap { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, padCap { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 traceL { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label sevLabel, nodeCapLabel, padCapLabel, traceLabel, sourceLabel, faultDesc;
    juce::TextEditor faultList;
    std::vector<mateo::circuit::tools::Fault> faults;
    std::vector<mateo::circuit::tools::ElementInfo> elements;
    PlotView comparePlot;
    // optimizer
    juce::ComboBox varBox, targetType, seriesBox;
    juce::TextEditor varMin, varMax, targetNode, targetValue, targetFreq, optList, optResult;
    juce::TextButton addVarBtn { "DODAJ ELEMENT" }, addTargetBtn { "DODAJ CEL" }, optBtn { "OPTYMALIZUJ" }, applyBtn { pl ("ZASTOSUJ WARTOŚCI") }, clearOptBtn { pl ("WYCZYŚĆ") };
    std::vector<mateo::circuit::tools::OptVariable> vars;
    std::vector<mateo::circuit::tools::OptTarget> targets;
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    struct OptJob;
    std::shared_ptr<OptJob> job;
    std::thread worker;
    juce::String optimisedNetlist;
    juce::Rectangle<int> col1, col2, col3;
};

//==============================================================================
// KALIBRACJA: learning a real device from a recording, circuit identification, CPU benchmark
class CalibrationPage : public Page, private juce::Timer
{
public:
    CalibrationPage (MateoProcessor& p);
    ~CalibrationPage() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void themeChanged() override;

private:
    void timerCallback() override;
    void saveSignal();
    void loadRecording();
    void demoRecording();
    void setRecording (const std::vector<double>& rec, double fs, const juce::String& name);
    void startFit();
    void startIdentify();
    void startBenchmark();
    void applyFit();
    void showFeatures();

    MateoProcessor& proc;
    juce::TextButton saveSigBtn { pl ("1. ZAPISZ SYGNAŁ TESTOWY (WAV)") }, loadBtn { pl ("2. WCZYTAJ NAGRANIE ZE SPRZĘTU") }, demoBtn { pl ("NAGRANIE DEMONSTRACYJNE") },
                     fitBtn { pl ("3. UCZ SIĘ URZĄDZENIA") }, applyBtn { pl ("ZASTOSUJ DO WTYCZKI") }, idBtn { pl ("ROZPOZNAJ OBWÓD") }, useBestBtn { pl ("UŻYJ NAJLEPSZEGO MODELU") },
                     benchBtn { "URUCHOM BENCHMARK" };
    juce::Label status, fitText;
    PlotView respPlot, thdPlot;
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    std::unique_ptr<juce::FileChooser> chooser;
    struct Job;
    std::shared_ptr<Job> job;
    std::thread worker;
    mateo::engine::lab::HwFeatures target;
    double targetFs = 48000.0;
    bool hasTarget = false, hasFit = false;
    mateo::engine::lab::FitResult fit;
    mateo::engine::lab::HwFeatures before;
    std::vector<mateo::engine::lab::IdMatch> ranks;
    std::vector<mateo::engine::lab::BenchRow> bench;
    juce::String recordingName;
    juce::Rectangle<int> col1, col2, col3, rankArea, benchArea;
};


//==============================================================================
// MASZYNA POMIAROWA (etap M2)
class MonitoringPage : public Page
{
public:
    MonitoringPage (MateoProcessor& p);
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct LoudRead { double m = -200, s = -200, i = -200, lra = 0, tp = -200, tpNow = -200, secs = 0; };
    void drawLoudness (juce::Graphics& g, juce::Rectangle<float> r, const LoudRead& v, const juce::String& title, const juce::String& note, juce::Colour c);
    void drawResponse (juce::Graphics& g, juce::Rectangle<float> r);
    void drawFlow (juce::Graphics& g, juce::Rectangle<float> r);

    void fillProfiles();
    void drawSpeakers (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::ToggleButton analogBtn { pl ("ANALOG W ODSŁUCHU") };
    juce::ToggleButton corrBtn { pl ("KOREKCJA POMIESZCZENIA") }, compareBtn { pl ("A/B: BEZ KOREKCJI") };   // etap M5
    juce::ComboBox profileBox;
    juce::TextButton presetBtns[8];
    juce::TextButton resetBtn { pl ("ZERUJ POMIAR") };
    juce::ComboBox listenBox;                                  // etap M8: listening profile
    juce::StringArray listenNames;
    juce::String listenShown;
    int listenTick = 0;
    void fillListenBox();
    // etap M6: work mode, phase mode, bass management
    juce::TextButton recBtn { "NAGRANIE" }, mixWorkBtn { "MIKS" };
    juce::ComboBox phaseBox, xoverBox;
    juce::ToggleButton bassBtn { pl ("BASS MANAGEMENT") }, lfeBtn { pl ("LFE +10 dB") };
    juce::Rectangle<int> col1, col2, col3, stateArea, infoArea, flowArea, descArea, corrArea, respArea, mixArea, outArea, spkArea, presetDesc;
    juce::Rectangle<int> modeLabel, phaseLabel, xoverLabel, spkStatus;
    double phaseBoxRate = 0.0;
    LoudRead mix, out;
    int shownPreset = -1, profileTick = 0;
    juce::StringArray shownProfiles;
    juce::String shownName;
};

class ReferencePage : public Page
{
public:
    ReferencePage (MateoProcessor& p);
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void updateOverview();
    double xToSeconds (float x) const;
    float secondsToX (double s) const;

    MateoProcessor& proc;
    juce::TextButton loadBtn { pl ("WCZYTAJ WZORZEC") }, clearBtn { pl ("USUŃ") }, mixBtn { "MIKS" }, refBtn { "WZORZEC" }, resetSpecBtn { pl ("ZERUJ WIDMO MIKSU") };
    juce::ToggleButton matchBtn { pl ("WYRÓWNAJ GŁOŚNOŚĆ (LUFS)") }, syncBtn { pl ("SYNCHRONIZUJ Z TRANSPORTEM DAW") }, loopBtn { pl ("PĘTLA") };
    juce::Slider offset { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label offsetLabel;
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> top, waveArea, loudArea, specArea, widthArea, ctrlArea;
    const analysis::ReferenceTrack* shownTrack = nullptr;
    std::vector<float> overMin, overMax;
    analysis::SpectrumAverager mixSpec;
    std::vector<float> frame = std::vector<float> (analysis::SpectrumAverager::kFft);
    int frameTick = 0;
    double specFs = 0.0;
    float dragX0 = -1.0f;
    bool dragging = false;
    juce::String status;
};

// the audio interface of the Standalone program, in Polish: driver type, device, rate, buffer, channels
class AudioDevicePanel : public ThemedComponent, private juce::ChangeListener
{
public:
    explicit AudioDevicePanel (juce::AudioDeviceManager& dm);
    ~AudioDevicePanel() override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void refreshAll();

private:
    struct ChannelList;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void apply (const std::function<void (juce::AudioDeviceManager::AudioDeviceSetup&)>& change);
    void toggleChannel (bool input, int index);

    juce::AudioDeviceManager& manager;
    juce::ComboBox typeBox, outDeviceBox, inDeviceBox, rateBox, bufferBox;
    juce::TextButton panelBtn { pl ("PANEL STEROWNIKA") }, resetBtn { pl ("RESETUJ URZĄDZENIE") };
    std::unique_ptr<ChannelList> outList, inList;
    juce::Rectangle<int> rowType, rowOut, rowIn, rowRate, outListArea, inListArea, errorArea;
    juce::String error;
    bool separate = false, updating = false;
};

// USTAWIENIA (etap M3): audio device (Standalone) or host information (DAW), loopback test, preferences
class SettingsPage : public Page
{
public:
    SettingsPage (MateoProcessor& p);
    ~SettingsPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void rebuildChannelLists();
    void startTest();
    void drawImpulse (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    std::unique_ptr<AudioDevicePanel> devicePanel;
    juce::ToggleButton muteInputBtn { pl ("WYCISZ WEJŚCIE (ochrona przed sprzężeniem)") };
    juce::ComboBox outBox, inBox, targetBox;
    juce::Slider level { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Slider customTarget { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Slider tpCeiling { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label outLabel, inLabel, levelLabel, targetLabel, customLabel, tpLabel;
    juce::TextButton startBtn { pl ("URUCHOM TEST PĘTLI") }, stopBtn { "STOP" };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    juce::Rectangle<int> col1, col2, col3, deviceInfo, loopInfo, impulseArea, prefsInfo, aboutArea, selectorArea;
    juce::StringArray shownOut, shownIn;
    juce::String testMessage;
    juce::AudioIODevice* shownDevice = nullptr;
};

// ACOUSTIC LAB → POMIAR (etap M4): measurement microphone, dB SPL calibration, speakers with safety,
// results. Measuring works in the Standalone program; inside a DAW the page shows the saved results.
class AcousticMeasurePage : public Page
{
public:
    AcousticMeasurePage (MateoProcessor& p);
    ~AcousticMeasurePage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;

private:
    struct Curves
    {
        juce::String name;
        juce::Colour colour;
        std::vector<std::vector<double>> hz, db;      // every position, smoothed
        std::vector<int> positions;
        std::vector<double> avg;                      // power average (same grid as hz[0])
        const StoredMeasurement* latest = nullptr;
    };
    void rebuildChannelBoxes();
    void syncFromSession();
    void tryAttach (bool report);
    void showMethodControls();
    void calibrateTone();
    void calibrateMeter();
    void calibrateChain();
    void captureFinished();
    void startMeasurement();
    void rebuildCurves();
    void setView (int v);
    void drawMeters (juce::Graphics& g, juce::Rectangle<float> r);
    void drawCalStatus (juce::Graphics& g, juce::Rectangle<float> r);
    void drawRunStatus (juce::Graphics& g, juce::Rectangle<float> r);
    void drawPlot (juce::Graphics& g, juce::Rectangle<float> r);
    void drawTable (juce::Graphics& g, juce::Rectangle<float> r);
    bool standalone() const;

    MateoProcessor& proc;
    // microphone and calibration
    juce::Label micLabel, fileLabel, methodLabel, calLevelLabel, noiseLabel, readingLabel, sensLabel, gainLabel, dbuLabel;
    juce::ComboBox micBox, methodBox, calLevelBox, noiseSpkBox, weightBox;
    juce::TextButton loadMicBtn { pl ("WCZYTAJ PLIK MIKROFONU") }, clearMicBtn { pl ("USUŃ") }, calToneBtn { pl ("ZMIERZ TON KALIBRATORA") },
                     noiseBtn { pl ("SZUM: START") }, meterSaveBtn { pl ("ZAPISZ KALIBRACJĘ") }, chainBtn { pl ("OBLICZ KALIBRACJĘ") },
                     clearCalBtn { pl ("USUŃ KALIBRACJĘ") };
    juce::Slider noiseLevel { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::TextEditor readingEd, sensEd, gainEd, dbuEd;
    // speakers and safety
    juce::ToggleButton spkOn[3];
    juce::ComboBox spkOut[3];
    juce::Slider maxOut { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, maxSpl { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 target { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label spkLabel, maxOutLabel, maxSplLabel, targetLabel;
    juce::TextButton posMinus { "-" }, posPlus { "+" }, measureBtn { pl ("ZMIERZ ZAZNACZONE") }, stopBtn { pl ("STOP  (Esc)") };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    // results
    juce::TextButton viewBtns[3], clearBtn { pl ("USUŃ POMIARY") };
    juce::ComboBox smoothBox;
    juce::ToggleButton avgBtn { pl ("ŚREDNIA POZYCJI") };
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> col1, col2, col3, meterArea, methodArea, calArea, spkArea, posArea, runArea, plotArea, tableArea;
    std::vector<Curves> curves;
    int shownRevision = -1, shownSmoothing = -1, view = 0, pendingCapture = 0, clearArmed = 0;
    bool dirty = false, shownCalibrated = false, attachTried = false;
    juce::String calMsg, runMsg;
    juce::Colour calMsgColour { 0xff2aa6ff };
    juce::StringArray shownOuts, shownIns;
    juce::AudioIODevice* shownDevice = nullptr;
    mateo::AcousticRunner::Phase shownPhase = mateo::AcousticRunner::Phase::Idle;
};

// ACOUSTIC LAB → ANALIZA (etap M5): room dimensions and modes, background noise, decay times,
// early reflections and resonances
class RoomAnalysisPage : public Page
{
public:
    RoomAnalysisPage (MateoProcessor& p);
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void commitDims();
    void update();
    void drawRoom (juce::Graphics& g, juce::Rectangle<float> r);
    void drawNoise (juce::Graphics& g, juce::Rectangle<float> r);
    void drawDecay (juce::Graphics& g, juce::Rectangle<float> r);
    void drawDecayTable (juce::Graphics& g, juce::Rectangle<float> r);
    void drawEtc (juce::Graphics& g, juce::Rectangle<float> r);
    void drawResonances (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::Label dimLabel;
    juce::TextEditor lenEd, widEd, heiEd;
    juce::TextButton noiseBtn { juce::String::fromUTF8 ("ZMIERZ SZUM TŁA (10 s)") }, spkBtns[3];
    juce::Rectangle<int> col1, col2, col3, roomArea, noiseArea, decayArea, tableArea, etcArea, resArea;
    acoustic::AssessmentInput data;
    acoustic::RoomAssessment assessment;
    int shownRevision = -1, speaker = 0;
    juce::String noiseMsg;
};

// ACOUSTIC LAB → OCENA EBU / ITU (etap M5): every criterion with value, requirement, verdict, advice
class RoomAssessmentPage : public Page
{
public:
    RoomAssessmentPage (MateoProcessor& p);
    ~RoomAssessmentPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct List;
    void update();
    void drawOrr (juce::Graphics& g, juce::Rectangle<float> r);
    void drawSummary (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::Viewport view;
    std::unique_ptr<List> list;
    juce::Rectangle<int> col1, col2, orrArea, sumArea, listArea;
    acoustic::AssessmentInput data;
    acoustic::RoomAssessment assessment;
    int shownRevision = -1;
};

// ACOUSTIC LAB → KOREKCJA (etap M5): target curve, settings, automatic correction, profile, verification
class RoomCorrectionPage : public Page
{
public:
    RoomCorrectionPage (MateoProcessor& p);
    ~RoomCorrectionPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;

private:
    void syncFromSession();
    void storeSettings();
    void compute();
    void drawCurves (juce::Graphics& g, juce::Rectangle<float> r);
    void drawEq (juce::Graphics& g, juce::Rectangle<float> r);
    void drawTable (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::ComboBox targetBox, rangeBox;
    juce::Label targetLabel, rangeLabel, boostLabel, bandsLabel, tiltLabel, hfLabel, hfFromLabel, bassLabel, bassHzLabel, nameLabel;
    juce::Slider tilt { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, hfSlope { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 hfFrom { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, bassDb { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 bassHz { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, boost { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 bands { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::ToggleButton levelsBtn { juce::String::fromUTF8 ("WYRÓWNAJ POZIOMY") }, timeBtn { juce::String::fromUTF8 ("WYRÓWNAJ CZAS") };
    juce::TextEditor nameEd;
    juce::TextButton computeBtn { juce::String::fromUTF8 ("OBLICZ KOREKCJĘ") }, saveBtn { juce::String::fromUTF8 ("ZAPISZ PROFIL") },
                     useBtn { juce::String::fromUTF8 ("UŻYJ W TEJ INSTANCJI") }, verifyBtn { juce::String::fromUTF8 ("POMIAR WERYFIKACYJNY") }, spkBtns[3],
                     xoverBtn { juce::String::fromUTF8 ("PODZIAŁ SUB") };   // etap M6
    void drawCrossover (juce::Graphics& g, juce::Rectangle<float> r);
    void drawCrossoverLoss (juce::Graphics& g, juce::Rectangle<float> r);
    void drawCrossoverTable (juce::Graphics& g, juce::Rectangle<float> r);
    void updateBass();
    std::vector<acoustic::BassChannel> bassIn;
    int bassShownFor = -1;
    juce::Rectangle<int> col1, col2, descArea, curveArea, eqArea, tableArea, statusArea;
    std::unique_ptr<acoustic::CorrectionSet> set;
    int speaker = 0, shownRevision = -1;
    bool updating = false, verifying = false, triedRestore = false;
    juce::String status;
    juce::Colour statusColour { 0xff2aa6ff };
};

// ACOUSTIC LAB: four subpages - POMIAR (M4), ANALIZA, OCENA EBU / ITU, KOREKCJA (M5)
class AcousticLabPage : public Page
{
public:
    AcousticLabPage (MateoProcessor& p);
    ~AcousticLabPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;

private:
    MateoProcessor& proc;
    AcousticMeasurePage measure;
    RoomAnalysisPage analysis;
    RoomAssessmentPage assessment;
    RoomCorrectionPage correction;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    struct Listener : public juce::ChangeListener
    {
        std::function<void()> onChange;
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (onChange) onChange(); }
    } listener;
};

// a subpage of a later stage: its tab is shown greyed out with the stage number and never opens
class FuturePage : public Page {};

//==============================================================================
// HEADPHONE LAB (etap M7): listening on headphones, headphone correction profiles, virtual control room
class HeadphoneLabPage : public Page
{
public:
    HeadphoneLabPage (MateoProcessor& p);
    ~HeadphoneLabPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void fillProfiles();
    void fillOutputs();
    void applyRoomOptions();
    void drawEq (juce::Graphics& g, juce::Rectangle<float> r);
    void drawFilters (juce::Graphics& g, juce::Rectangle<float> r);
    void drawRoom (juce::Graphics& g, juce::Rectangle<float> r);
    void drawBrir (juce::Graphics& g, juce::Rectangle<float> r);
    void drawStatus (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::ToggleButton phonesBtn { juce::String::fromUTF8 ("ODSŁUCH NA SŁUCHAWKACH") }, eqBtn { juce::String::fromUTF8 ("KOREKCJA SŁUCHAWEK") },
                       roomBtn { juce::String::fromUTF8 ("WIRTUALNA REŻYSERKA") };
    juce::ComboBox profileBox, outBox, roomBox, hrirBox, angleBox;
    juce::TextButton importBtn { juce::String::fromUTF8 ("IMPORTUJ PLIK...") }, sofaBtn { juce::String::fromUTF8 ("WCZYTAJ SOFA...") };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> col1, col2, col3, eqArea, filterArea, roomArea, brirArea, statusArea, settingsText, outLabel, roomLabel, hrirLabel, angleLabel;
    juce::String message;
    juce::Colour messageColour;
    juce::StringArray shownProfiles;
    int profileTick = 0, outputsFor = -1;
    int shownRoomRev = -1;
    spatial::RoomModel shownModel;
    double shownDist = 2.0;
    std::vector<float> etcL, etcR;
};

// ANALYZER LAB (etap M7): spectrum / RTA, spectrogram, goniometer and correlation, dynamics, loudness history
class AnalyzerLabPage : public Page
{
public:
    AnalyzerLabPage (MateoProcessor& p);
    ~AnalyzerLabPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;

private:
    void configure();
    void drawSpectrum (juce::Graphics& g, juce::Rectangle<float> r);
    void drawSpectrogram (juce::Graphics& g, juce::Rectangle<float> r);
    void drawStereo (juce::Graphics& g, juce::Rectangle<float> r);
    void drawDynamics (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::ComboBox sourceBox, modeBox, sizeBox, windowBox, avgBox, tiltBox;
    juce::ToggleButton holdBtn { "PEAK HOLD" };
    juce::TextButton resetBtn { "RESET" };
    juce::Rectangle<int> controls, specArea, sgArea, stereoArea, dynArea;
    analysis::SpectrumAnalyzer spectrum;
    analysis::Spectrogram sgram;
    analysis::StereoAnalyzer stereo;
    analysis::DynamicsAnalyzer dynamics;
    juce::Image sgImage;
    std::vector<float> bufL, bufR;
    double analysedRate = 0.0;
    long long lost = 0, lostBase[2] { 0, 0 };
};

//==============================================================================
// USTAWIENIA → DŹWIĘK SYSTEMOWY (etap M8): what the Standalone program plays - a pair of inputs of the
// interface (TotalMix Loopback) or the sound of Windows (WASAPI loopback) - with levels, the clock of
// the capture and a guide
class ProgramSourcePage : public Page
{
public:
    ProgramSourcePage (MateoProcessor& p);
    ~ProgramSourcePage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void fillPairs();
    void fillEndpoints();
    void choose (int source);
    void drawMeters (juce::Graphics& g, juce::Rectangle<float> r);
    void drawStatus (juce::Graphics& g, juce::Rectangle<float> r);
    void drawChart (juce::Graphics& g, juce::Rectangle<float> r);
    void drawGuide (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::TextButton inputsBtn { pl ("WEJŚCIA KARTY") }, systemBtn { pl ("DŹWIĘK WINDOWS") };
    juce::ComboBox pairBox, endpointBox;
    juce::TextButton refreshBtn { pl ("ODŚWIEŻ LISTĘ") };
    juce::Rectangle<int> col1, col2, col3, srcLabel, pairLabel, endLabel, meterArea, statusArea, chartArea, guideArea;
    std::vector<platform::RenderEndpoint> endpoints;
    std::string listError;
    juce::StringArray shownInputs;
    int shownMic = -2;
    double levelDb[2] { -120.0, -120.0 }, holdDb[2] { -120.0, -120.0 };
    int holdTicks[2] { 0, 0 };
    std::vector<float> ppmHist, bufHist, targetHist;
    int tick = 0;
    monitor::AsyncSource::Stats stats;
};

// USTAWIENIA → PROFILE ODSŁUCHU (etap M8): whole set-ups of MASZYNA POMIAROWA under a name, factory
// presets, export / import, and the correction and headphone profiles taken to another computer
class ListeningProfilesPage : public Page
{
public:
    ListeningProfilesPage (MateoProcessor& p);
    ~ListeningProfilesPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Entry { juce::String name; bool factory = false, header = false; };
    struct ListModel;
    void fillList();
    const Entry* selected() const;
    bool selectedProfile (ListeningProfile& out) const;
    void apply();
    void save (bool overwrite);
    void showResult (const juce::StringArray& changedList, const juce::StringArray& keptList, const juce::StringArray& problemList, const juce::String& what);
    void drawContents (juce::Graphics& g, juce::Rectangle<float> r);
    void drawResult (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    std::vector<Entry> entries;
    std::unique_ptr<ListModel> model;
    juce::ListBox list;
    juce::TextEditor nameEdit;
    juce::TextButton applyBtn { pl ("WCZYTAJ PROFIL") }, saveBtn { pl ("ZAPISZ OBECNE") }, overwriteBtn { pl ("NADPISZ ZAZNACZONY") },
                     deleteBtn { pl ("USUŃ") }, exportBtn { pl ("EKSPORTUJ…") }, importBtn { pl ("IMPORTUJ…") },
                     corrExportBtn { pl ("EKSPORTUJ KOREKCJĘ…") }, corrImportBtn { pl ("IMPORTUJ KOREKCJĘ…") },
                     phonesExportBtn { pl ("EKSPORTUJ SŁUCHAWKI…") }, phonesImportBtn { pl ("IMPORTUJ SŁUCHAWKI…") };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> col1, col2, col3, listArea, nameLabel, contentsArea, resultArea, transferArea, transferLabel;
    juce::StringArray changed, kept, problems;
    juce::String message, resultTitle;
    juce::Colour messageColour;
    int listTick = 0;
    juce::StringArray shownUser;
};

// USTAWIENIA: KARTA AUDIO I PĘTLA, DŹWIĘK SYSTEMOWY, PROFILE ODSŁUCHU
class SettingsLabPage : public Page
{
public:
    SettingsLabPage (MateoProcessor& p);
    ~SettingsLabPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void showView (int index);

private:
    MateoProcessor& proc;
    SettingsPage device;
    ProgramSourcePage source;
    ListeningProfilesPage profiles;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    struct Listener : public juce::ChangeListener
    {
        std::function<void()> onChange;
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (onChange) onChange(); }
    } listener;
};

// SPATIAL LAB (etap M9): Ambisonics - what is in the scene (energy map, direction, diffuseness), the
// test scene and Ambisonics files, the rotation, the decoders for speakers and headphones with the
// maps of their quality; IMMERSIVE LAB (M10) and objects / ADM (M11) greyed out until they are built
class AmbisonicsPage : public Page
{
public:
    AmbisonicsPage (MateoProcessor& p);
    ~AmbisonicsPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void apply();                                     // the controls -> the processor
    void pullScene();                                 // the ring -> the window -> the analyzer
    void drawStatus (juce::Graphics& g, juce::Rectangle<float> r);
    void drawMap (juce::Graphics& g, juce::Rectangle<float> r);
    void drawReadouts (juce::Graphics& g, juce::Rectangle<float> r);
    void drawQuality (juce::Graphics& g, juce::Rectangle<float> r);
    void drawLayout (juce::Graphics& g, juce::Rectangle<float> r);
    void drawDecoderText (juce::Graphics& g, juce::Rectangle<float> r);
    juce::StringArray outputNames() const;

    MateoProcessor& proc;
    juce::ComboBox formatBox, sourceBox, kindBox, orderBox, fileFormatBox, layoutBox, methodBox, hrirBox, qualityBox;
    juce::ToggleButton auditionBtn { juce::String::fromUTF8 ("SCENA TESTOWA ZAMIAST WEJŚCIA") }, maxReBtn { juce::String::fromUTF8 ("WAGI max-rE") },
                       magLsBtn { juce::String::fromUTF8 ("MagLS (wysokie tony)") };
    juce::Slider azSlider, elSlider, levelSlider, yawSlider, pitchSlider, rollSlider;
    juce::TextButton fileBtn { juce::String::fromUTF8 ("WCZYTAJ PLIK...") }, clearFileBtn { juce::String::fromUTF8 ("USUŃ") },
                     sofaBtn { juce::String::fromUTF8 ("WCZYTAJ SOFA...") }, resetRotBtn { juce::String::fromUTF8 ("ZERUJ") },
                     speakersBtn { juce::String::fromUTF8 ("GŁOŚNIKI") }, phonesBtn { juce::String::fromUTF8 ("SŁUCHAWKI") };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> col1, col2, col3, statusArea, mapArea, readArea, qualityArea, layoutArea, decoderText;
    juce::Rectangle<int> formatLabel, sourceLabel, kindLabel, azLabel, elLabel, levelLabel, orderLabel, fileLabel, yawLabel, pitchLabel, rollLabel,
                         layoutLabel, methodLabel, hrirLabel, qualityLabel, targetLabel;
    // the scene window (last frames) and its analysis
    static constexpr int kWindow = 8192;
    std::vector<std::vector<float>> window, popBuf;
    int windowFill = 0, analyseTick = 0, shownRev = -1;
    mateo::ambi::SceneAnalyzer analyzer;
    int analyzerOrder = 0;
    mateo::ambi::SceneSnapshot snap;
    std::vector<float> mapSmooth;
    double doaAz = 0.0, doaEl = 0.0, psi = 1.0, wDb = -120.0;
    bool sceneValid = false;
    std::array<float, 16> outLevel {}, outHold {};
    std::array<int, 16> holdTicks {};
    juce::Image mapImage, qualityImage;
    int qualityFor = -1, qualityKind = -1;
    bool updating = false;
};

// SPATIAL LAB → IMMERSIVE LAB (etap M10): the speaker system up to 9.1.6, the measurement at four microphone
// points, the places of the speakers against ITU-R BS.2051, the alignment, the verification, the profile
class ImmersiveLabPage : public Page
{
public:
    ImmersiveLabPage (MateoProcessor& p);
    ~ImmersiveLabPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int kRows = 16;
    bool standalone() const;
    void syncFromSession();
    void fillOutputs();
    void syncEditor();
    void changed (bool rows);
    void setSlot (int s);
    void startMeasure (bool verify);
    ImmersiveSpeaker* editedSpeaker();
    void drawRows (juce::Graphics& g);
    void drawSystem (juce::Graphics& g, juce::Rectangle<float> r);
    void drawPoints (juce::Graphics& g, juce::Rectangle<float> r);
    void drawRun (juce::Graphics& g, juce::Rectangle<float> r);
    void drawMap (juce::Graphics& g, juce::Rectangle<float> r);
    void drawTable (juce::Graphics& g, juce::Rectangle<float> r);
    void drawCheck (juce::Graphics& g, juce::Rectangle<float> r);

    MateoProcessor& proc;
    juce::ComboBox layoutBox, editBox;
    juce::ToggleButton subBtn { "+ SUB" }, manualBtn, playBtn { juce::String::fromUTF8 ("GRAJ PRZEZ CAŁY SYSTEM (Standalone)") };
    juce::ToggleButton rowOn[kRows];
    juce::ComboBox rowOut[kRows];
    juce::TextButton slotBtn[4], measureBtn { juce::String::fromUTF8 ("ZMIERZ") }, verifyBtn { juce::String::fromUTF8 ("WERYFIKACJA PRZEZ KALIBRACJĘ") },
                     stopBtn { "STOP" }, clearBtn { juce::String::fromUTF8 ("USUŃ POMIARY") },
                     profileBtn { juce::String::fromUTF8 ("UTWÓRZ PROFIL SYSTEMU") };
    juce::Slider spacing, manAz, manEl, manDist;
    juce::TextEditor profileName;
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    juce::Rectangle<int> col1, col2, col3, layoutLabel, rowsHead, systemArea, pointsArea, spacingLabel, runArea, mapArea, tableArea, checkArea,
                         editLabel, azLabel, elLabel, distLabel;
    juce::Rectangle<int> rowStatus[kRows];
    int shownRows = 0, clearArmed = 0;
    bool updating = false, dirty = false, measuringVerify = false;
    juce::String shownLayout, runMsg, profileMsg;
    juce::Colour runColour { 0xff2aa6ff }, profileColour { 0xff2ee860 };
    juce::StringArray shownOuts;
    juce::AudioIODevice* shownDevice = nullptr;
    mateo::AcousticRunner::Phase shownPhase = mateo::AcousticRunner::Phase::Idle;
};

// SPATIAL LAB → OBIEKTY / ADM (etap M11): an ADM BWF programme - its objects and channels, where they are
// now (map and room), mute / solo, the transport, straight to the speakers or through Ambisonics
class ObjectsPage : public Page
{
public:
    ObjectsPage (MateoProcessor& p);
    ~ObjectsPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct List : public juce::Component
    {
        explicit List (ObjectsPage& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        ObjectsPage& owner;
    };
    void apply();
    void drawInfo (juce::Graphics& g, juce::Rectangle<float> r);
    void drawRender (juce::Graphics& g, juce::Rectangle<float> r);
    void drawMap (juce::Graphics& g, juce::Rectangle<float> r);
    void drawRoom (juce::Graphics& g, juce::Rectangle<float> r);
    const mateo::ambi::Layout* shownLayout() const;

    MateoProcessor& proc;
    juce::TextButton loadBtn { juce::String::fromUTF8 ("WCZYTAJ ADM BWF...") }, saveBtn { juce::String::fromUTF8 ("ZAPISZ SCENĘ TESTOWĄ ADM...") },
                     clearBtn { juce::String::fromUTF8 ("USUŃ") }, playBtn { juce::String::fromUTF8 ("PAUZA") }, startBtn { juce::String::fromUTF8 ("|◀") },
                     unsoloBtn { juce::String::fromUTF8 ("WYŁĄCZ M / S") };
    juce::ToggleButton auditionBtn, directBtn { juce::String::fromUTF8 ("BEZPOŚREDNIO NA GŁOŚNIKI SYSTEMU") }, loopBtn { juce::String::fromUTF8 ("PĘTLA") };
    juce::Slider seek;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Viewport listView;
    List list { *this };
    juce::Rectangle<int> col1, col2, col3, infoArea, renderArea, headArea, mapArea, roomArea, timeArea;
    const mateo::adm::Document* shownDoc = nullptr;
    double now = 0.0;
    bool updating = false;
    juce::String msg;
    juce::Colour msgColour { 0xff2ee860 };
};

class SpatialLabPage : public Page
{
public:
    SpatialLabPage (MateoProcessor& p);
    ~SpatialLabPage() override;
    void refresh (engine::AnalogEngine& e) override;
    void themeChanged() override;
    void resized() override;

private:
    MateoProcessor& proc;
    AmbisonicsPage ambisonics;
    ImmersiveLabPage immersive;
    ObjectsPage objects;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    struct TabListener : public juce::ChangeListener
    {
        std::function<void()> onChange;
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (onChange) onChange(); }
    } tabListener;
};

} // namespace mateo::gui
