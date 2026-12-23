// M∞ Mateo Infinity Pro - audio processor (ANALOG MACHINE + MASZYNA POMIAROWA in one engine)
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "Parameters.h"
#include "../Core/Engine/AnalogEngine.h"
#include "Presets.h"
#include "../Core/Engine/AnalogDna.h"
#include "../Core/Engine/Measurement.h"
#include "../Core/Monitor/InfinityChain.h"
#include "LoopbackRunner.h"
#include "AcousticRunner.h"
#include "AcousticSession.h"
#include "../Core/Headphone/HeadphoneProfile.h"
#include "../Core/Spatial/VirtualRoom.h"
#include "../Core/Analysis/Analyzers.h"
#include "CorrectionProfiles.h"
#include "../Core/Monitor/AsyncSource.h"
#include "Platform/SystemAudioCapture.h"
#include "ListeningProfiles.h"
#include "../Core/Monitor/AmbisonicStage.h"
#include "../Core/Spatial/AmbiDecoder.h"
#include "../Core/Spatial/AmbiScene.h"
#include "../Core/Spatial/ObjectRenderer.h"
#include "../Core/Spatial/ObjectStream.h"

#include <mutex>
#include <thread>

class MateoProcessor : public juce::AudioProcessor,
                       private juce::AsyncUpdater
{
public:
    MateoProcessor();
    ~MateoProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Mateo Infinity Pro"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    mateo::engine::AnalogEngine& engine() noexcept { return analog; }
    mateo::engine::EngineParams currentEngineParams() const { return cache.toEngine(); }
    double currentSampleRate() const noexcept { return sampleRate; }

    // UI state stored with the session: theme, per-device LED colours, circuit lab netlist
    juce::ValueTree uiState { "UI" };

    // A / B / X comparison (settings snapshots, loudness matched in blind mode)
    void selectSnapshot (int slot);          // 0 = A, 1 = B
    void startBlindTest();
    juce::String revealBlind() const;
    int activeSnapshot() const noexcept { return activeSlot; }
    bool isBlind() const noexcept { return blind.load(); }
    void copySnapshot (int from, int to);

    // Circuit-to-Audio translator: compiles the netlist on a background thread and hands it to the
    // engine; placeIntoMatrix puts "Układ z Circuit Lab" into the first free matrix slot when none uses it
    void translateNetlist (const juce::String& netlistText, bool placeIntoMatrix);
    juce::String netlistStatus() const;
    bool netlistBusy() const noexcept { return translating.load(); }
    bool netlistReady() const noexcept { return analog.hasNetlist(); }
    juce::String audioNetlist() const { return uiState.getProperty ("audioNetlist", juce::String()).toString(); }

    // Analog Matrix chains (only the matrix settings; the rest stays)
    void applyMatrixChain (const mateo::presets::MatrixChain& c);
    void copyCurrentChainToMatrix();
    bool saveMatrixChain (const juce::File& f);
    bool loadMatrixChain (const juce::File& f);
    void setParam (const char* id, float realValue);

    // Analog DNA
    mateo::dna::Values currentValues() const;
    mateo::dna::Values snapshotValues (int slot);          // 0 = A, 1 = B
    void applyDnaChanges (const std::vector<mateo::dna::Change>& changes);
    void measureDnaAsync();
    bool dnaMeasuring() const noexcept { return dnaBusy.load(); }
    bool dnaResult (mateo::engine::lab::DnaFingerprint& out) const;
    float dnaProgress() const noexcept { return dnaProgressValue.load(); }

    //==========================================================================
    // MASZYNA POMIAROWA (etap M2). Not automatable, saved with the session; a new instance is MIX.
    struct MonitorState
    {
        std::atomic<int> mode { 0 };                 // 0 = MIX, 1 = MONITOR
        std::atomic<bool> analogInMonitor { false };
        std::atomic<int> translation { 0 };          // 0 = off, 1..7 presets
        std::atomic<bool> listenReference { false };
        std::atomic<bool> roomCorrection { false };  // etap M5: the correction profile is heard (MONITOR / Standalone)
        std::atomic<bool> correctionCompare { false };   // A/B without the correction (not saved)
        // etap M6
        std::atomic<bool> mixingWork { false };      // false = NAGRANIE (no latency), true = MIKS (FIR, latency)
        std::atomic<bool> bassManagement { false };
        std::atomic<int> crossoverHz { 80 };
        std::atomic<bool> lfePlus10 { false };
        // etap M7
        std::atomic<bool> headphones { false };     // this instance feeds headphones
        std::atomic<bool> virtualRoom { false };    // binaural virtual control room
        std::atomic<bool> headphoneEq { false };    // headphone correction
    } monitorState;
    // etap M6: phase mode of MIKS (1 = MIESZANA, 2 = LINIOWA); message thread, redesigns the FIR filters
    void setPhaseMode (int mode);
    int phaseMode() const noexcept { return static_cast<int> (infinity.roomCorrection().phaseMode()); }
    int reportedLatencySamples() const noexcept { return reportedLatency.load(); }

    // etap M6: the Standalone program plays L, P and SUB on the outputs chosen in ACOUSTIC LAB
    // (inputs 1-2 are the program); inside a DAW the bus decides
    static constexpr int kRouteL = 0, kRouteP = 1, kRouteSub = 2;
    bool speakerRouting() const noexcept { return routingOn; }
    void refreshSpeakerRouting();                                  // message thread: after the speakers or the device changed
    void setSpeakerRoutingForTesting (const juce::BigInteger& activeOutputs) { routingTestOuts = activeOutputs; routingTest = true; }
    void clearSpeakerRoutingForTesting() { routingTest = false; }
    int routedOutput (int which) const noexcept;                   // device output, -1 none
    bool subwooferRouted() const noexcept;

    // etap M10: the Standalone program plays through every speaker of the system of IMMERSIVE LAB
    // ("graj przez cały system"): the program on L / P, the scene of SPATIAL LAB decoded to the system
    // (the measured places of the active profile, or the nominal layout), the correction by speaker name
    bool immersiveRouting() const noexcept { return immersiveOn; }
    void setImmersivePlayThrough (bool on);                       // message thread: the chain is prepared again
    void refreshImmersiveRouting();                               // message thread: the system or its outputs changed
    int systemChannels() const noexcept { return immersiveOn ? preparedChannels : 0; }
    juce::String systemChannelName (int k) const;
    int systemRoutedOutput (int k) const noexcept;                // device output of system channel k, -1 none
    // etap M10: "Twój system" - the layout of the active correction profile when it carries the measured
    // places of its speakers; the decoder of SPATIAL LAB uses it as the layout "zmierzony"
    bool hasSystemLayout() const noexcept { return systemLayout != nullptr; }
    const mateo::ambi::Layout* systemLayoutObject() const noexcept { return systemLayout.get(); }
    const mateo::ambi::Layout* spatialLayout() const noexcept;     // the layout of the decoder of SPATIAL LAB now
    // Standalone through the whole system: the layout the scene is decoded to (measured places or nominal)
    const mateo::ambi::Layout* immersivePlayLayout() const;
    // a DAW Ambisonics bus decoding to "Twój system": the delay, level and EQ of every output by name
    const mateo::monitor::RoomCorrection& systemCorrection() const noexcept { return systemRoom; }
    bool systemCorrectionActive() const noexcept { return systemRoomOn.load(); }
    mateo::monitor::ChainSettings chainSettings() const noexcept;
    mateo::monitor::InfinityChain& chain() noexcept { return infinity; }
    bool isStandaloneApp() const noexcept { return wrapperType == wrapperType_Standalone || routingTest; }
    int numMonitorChannels() const noexcept { return preparedChannels; }
    juce::String busLayoutName() const;

    // Reference Match: decoding and sample-rate conversion on a background thread
    void loadReference (const juce::File& f);
    void clearReference();
    void setReferenceLoop (bool on, double fromSeconds, double toSeconds);
    bool referenceBusy() const noexcept { return refBusy.load(); }
    float referenceProgress() const noexcept { return refProgress.load(); }
    juce::String referenceStatus() const;
    juce::File referenceFile() const { return refFile; }
    void installPendingReference();      // message thread (called by the async updater, tests, snapshots)
    void housekeeping();                 // message thread: frees retired reference tracks

    // USTAWIENIA (etap M3): the audio device of the Standalone program and the loopback test
    juce::AudioDeviceManager* deviceManager() const;              // nullptr inside a DAW
    juce::Value* standaloneMuteInput() const;
    void setDeviceManagerForTesting (juce::AudioDeviceManager* dm) { testDeviceManager = dm; }
    mateo::LoopbackRunner& loopback() noexcept { return loopbackRunner; }
    bool isMutedForMeasurement() const noexcept { return measurementMute.load(); }

    // ACOUSTIC LAB (etap M4): microphone measurements of the speakers in the Standalone program;
    // the session (calibration, results) is saved and can be read inside a DAW as well
    mateo::AcousticRunner& acoustic() noexcept { return acousticRunner; }
    mateo::AcousticSession& acousticSession();
    void acousticSessionChanged();                                 // saves, refreshes the views
    int acousticRevision() const noexcept { return acousticRev.load(); }
    bool startAcousticMeasurement (juce::String& error, bool verifyCorrection = false);   // every enabled speaker, in order

    // etap M5: background noise (10 s of the microphone, octave bands, NR) and the correction design
    bool startNoiseMeasurement (juce::String& error, double seconds = 10.0);
    bool noiseMeasurementRunning() const noexcept { return noisePending; }
    bool collectNoiseMeasurement();                               // message thread: true once stored
    mateo::acoustic::CorrectionSet designRoomCorrection (const juce::String& profileName);   // stored in the session
    juce::String saveRoomCorrection();                            // session profile -> profile folder; error or empty

    // etap M5: correction profile of this instance (saved with the project by name)
    bool useCorrectionProfile (const juce::String& name, juce::String& error);   // loads from the profile folder
    void useCorrectionProfile (const mateo::monitor::CorrectionProfile& p);     // already checked
    void clearCorrectionProfile();
    juce::String correctionProfileName() const { return correctionName; }
    juce::String correctionProfileError() const { return correctionError; }
    const mateo::monitor::CorrectionProfile* correctionProfile() const noexcept { return activeCorrection.get(); }
    bool acousticCalibrationMismatch();                            // made with another device or mic input
    juce::String currentDeviceName() const;

    // etap M7: HEADPHONE LAB
    struct PhoneOptions
    {
        int room = 0;                // 0: the measured room, 1: EBU Tech 3276, 2: no room (head only)
        int hrir = 0;                // 0: spherical head model, 1: SOFA file
        juce::String sofaPath;
        double angleDeg = 30.0;      // half the stereo angle
    };
    PhoneOptions phoneOptions() const { return phoneOpts; }
    void setPhoneOptions (const PhoneOptions& o);                 // message thread: builds the virtual room again
    void rebuildVirtualRoom();                                    // message thread
    juce::String virtualRoomStatus() const { return roomStatus; }
    bool virtualRoomFallback() const noexcept { return roomFallback; }
    const mateo::spatial::BrirSet* virtualRoomSet() const noexcept { return builtRoom.get(); }
    int virtualRoomRevision() const noexcept { return roomRevision; }
    mateo::spatial::RoomModel currentRoomModel (juce::String& note, double& speakerDistM);
    bool useHeadphoneProfile (const juce::String& name, juce::String& error);
    void useHeadphoneProfile (const mateo::headphone::HeadphoneProfile& p);
    void clearHeadphoneProfile();
    juce::String headphoneProfileName() const { return phoneProfileName; }
    const mateo::headphone::HeadphoneProfile* headphoneProfile() const noexcept { return activePhones.get(); }
    // etap M7: ANALYZER LAB reads L / P at the mix point (0) and at the output (1)
    mateo::analysis::StereoRing& analyzerRing (int point) noexcept { return point == 0 ? ringMix : ringOut; }

    // etap M8: what the Standalone program plays (message thread). Source 0: a pair of inputs of the
    // interface (e.g. TotalMix Loopback), 1: the sound of Windows (WASAPI loopback). The microphone
    // input of ACOUSTIC LAB is never played.
    struct ProgramChoice
    {
        int source = 0;
        int inputChannel = 0;                       // left input of the pair (device channel)
        juce::String endpointId, endpointName;      // Windows output, empty id = the default one
    };
    ProgramChoice programChoice() const { return program; }
    void setProgramChoice (const ProgramChoice& c);              // saved for the next start
    bool programInputBlocked() const noexcept { return programBlocked.load(); }   // the pair holds the microphone
    int programInputIndex (int side) const noexcept { return inIdx[static_cast<size_t> (side)].load(); }   // buffer channel, -1 none
    mateo::monitor::AsyncSource& systemAudio() noexcept { return systemSource; }
    mateo::platform::SystemAudioCapture::Status systemCaptureStatus() const;
    bool systemCaptureRunning() const noexcept { return systemCapture != nullptr && systemCapture->isStarted(); }
    void setInputsForTesting (const juce::BigInteger& activeInputs) { routingTestIns = activeInputs; routingTestInputs = true; }
    void setClockForTesting (double (*clock)()) { testClock = clock; }    // time of the audio blocks
    void disableSystemCaptureForTesting() { captureDisabled = true; }      // tests feed systemAudio() themselves
    float programPeak (int side) noexcept { return programPk[static_cast<size_t> (side)].exchange (0.0f); }   // since the last read

    // etap M8: listening profiles (message thread)
    mateo::ListeningProfile captureListeningProfile (const juce::String& name) const;   // everything as it is now
    struct ProfileResult { juce::StringArray changed, kept, problems; };
    ProfileResult applyListeningProfile (const mateo::ListeningProfile& p);
    juce::String listeningProfileName() const { return listeningName; }

    //==========================================================================
    // etap M9: SPATIAL LAB (Ambisonics). An instance on an Ambisonics bus (orders 1-3, in == out)
    // decodes the scene in MONITOR / Standalone to the speakers of a layout or to headphones; in MIX
    // the scene stays bit for bit and is only analysed. The Standalone program and a stereo instance
    // can play a test scene or an Ambisonics file (listening only).
    struct SpatialOptions
    {
        int format = 0;                     // bus input: 0 AmbiX (ACN / SN3D), 1 N3D, 2 FuMa
        juce::String layout { "7.1.4" };
        int method = 0;                     // 0 AllRAD, 1 mode matching
        bool maxRe = true;
        int hrir = 0;                       // 0 head model, 1 SOFA file
        juce::String sofaPath;
        bool magLs = true;
        double yaw = 0.0, pitch = 0.0, roll = 0.0;
        int sceneKind = 0;                  // test scene: 0 one source, 1 going round, 2 around, 3 diffuse
        double sceneAz = 30.0, sceneEl = 0.0, sceneLevelDb = -20.0;
        int sceneOrder = 3;                 // test scene outside an Ambisonics bus
        int sceneSource = 0;                // 0 test scene, 1 file, 2 ADM BWF programme (etap M11)
        int fileFormat = 0;                 // 0 AmbiX, 1 N3D, 2 FuMa (converted when the file is read)
        bool admDirect = true;              // ADM: straight to the speakers of the system when possible
        bool admLoop = true;
    };
    SpatialOptions spatialOptions() const { return spatialOpts; }
    void setSpatialOptions (const SpatialOptions& o);          // message thread: designs the decoders again when needed
    void rebuildSpatial();                                      // message thread
    int ambisonicBusOrder() const noexcept { return ambiBusOrder; }    // 0: the bus is not Ambisonics
    int spatialOrder() const noexcept;                          // the order the decoders are designed for
    const mateo::ambi::SpeakerDecoder* plannedDecoder() const noexcept { return planDecoder.get(); }
    const mateo::ambi::DecoderQuality* plannedQuality() const noexcept { return planQuality.get(); }
    const mateo::ambi::BinauralDecoder* binauralDecoder() const noexcept { return stageBinaural.get(); }
    juce::String spatialStatus() const { return spatialStatusText; }
    bool spatialFallback() const noexcept { return spatialHrirFallback; }
    int spatialRevision() const noexcept { return spatialRev; }
    mateo::monitor::AmbisonicStage& ambisonicStage() noexcept { return ambiStage; }
    mateo::analysis::MultiRing& sceneRing() noexcept { return sceneRingBuf; }
    mateo::ambi::TestScene& testScene() noexcept { return scene; }
    std::atomic<bool> sceneAudition { false };     // the test scene / file replaces the input (listening only, not saved)
    // what the decoding stage plays now: 0 speakers of the layout, 1 headphones (binaural), 2 stereo, -1 nothing
    int spatialTargetNow() const noexcept;
    void loadSceneFile (const juce::File& f);
    void clearSceneFile();
    bool sceneFileBusy() const noexcept { return sceneBusy.load(); }
    juce::String sceneFileStatus() const;
    juce::File sceneFilePath() const { return sceneFile; }
    const mateo::ambi::SceneFile* sceneFileInfo() const noexcept { return scenePlayer.uiFile(); }
    double sceneFilePosition() const noexcept { return scenePlayer.positionSeconds(); }
    void installPendingScene();                                 // message thread
    void waitForSceneFile();                                    // tests

    // etap M11: OBIEKTY / ADM - an ADM BWF programme is the scene of SPATIAL LAB (scene source 2). The file
    // is streamed (never loaded whole); objects are rendered straight to the speakers of the system
    // (Standalone through the whole system) or encoded to Ambisonics 3rd order for every other path.
    void loadAdmFile (const juce::File& f, int programme = 0);  // message thread; parsed in the background
    void clearAdmFile();
    bool admBusy() const noexcept { return admLoading.load(); }
    juce::String admStatus() const;
    juce::File admFilePath() const { return admPath; }
    const mateo::adm::Document* admDocument() const noexcept;   // message thread: the installed programme
    const mateo::bw64::Info* admInfo() const noexcept;
    double admPositionSeconds() const noexcept;
    double admLengthSeconds() const noexcept;
    bool admFinished() const noexcept;
    void setAdmPlaying (bool on) noexcept { admPlayOn = on; }
    bool admPlaying() const noexcept { return admPlayOn.load(); }
    void admSeek (double seconds);
    void setAdmFlags (int channel, uint8_t flags);              // obj::Renderer::kMute / kSolo
    uint8_t admFlags (int channel) const;
    bool admDirectActive() const noexcept { return admDirectNow.load(); }   // rendered straight to the speakers now
    // the peaks of what the decoding stage (or the straight ADM rendering) plays, per output of the layout
    double spatialOutputPeak (int ch) const noexcept;
    void resetSpatialPeaks() noexcept;
    juce::String admRenderInfo() const;
    int admUnderruns() const noexcept;
    bool writeAdmTestScene (const juce::File& f, juce::String& error);
    void installPendingAdm();                                   // message thread
    void waitForAdmFile();                                      // tests
    void rebuildAdmPlans();                                     // message thread: the speakers of the system changed

    static std::string speakerNameOf (juce::AudioChannelSet::ChannelType t);     // etap M10

    //==========================================================================
    // etap M10: IMMERSIVE LAB (measurement in the Standalone program only, like ACOUSTIC LAB)
    // every connected speaker of the system at the current microphone point; verify: through the
    // calibration (EQ, level and the alignment delay)
    bool startImmersiveMeasurement (juce::String& error, bool verify = false);
    const mateo::ImmersiveAnalysis& immersiveAnalysis();          // cached until the session changes
    // the calibration as a correction profile: saved in the profile folder (every instance can choose
    // it) and used by this instance; error or empty
    juce::String makeImmersiveProfile (const juce::String& name);
    juce::String immersiveProfileName() const { return immersiveProfile; }

    void loadFactoryPreset (int index);
    bool savePresetToFile (const juce::File& f);
    bool loadPresetFromFile (const juce::File& f);

private:
    template <typename Sample>
    void processAny (juce::AudioBuffer<Sample>& buffer);
    void handleAsyncUpdate() override;
    juce::ValueTree parameterSnapshot();
    void applySnapshot (const juce::ValueTree& t);

    mateo::params::ParamCache cache;
    mateo::engine::AnalogEngine analog;
    mateo::monitor::InfinityChain infinity;
    double sampleRate = 48000.0;
    int blockSize = 512, preparedChannels = 2;
    // etap M7
    PhoneOptions phoneOpts;
    juce::String roomStatus, phoneProfileName;
    bool roomFallback = false;
    int roomRevision = 0;
    std::unique_ptr<mateo::spatial::BrirSet> builtRoom;
    std::unique_ptr<mateo::headphone::HeadphoneProfile> activePhones;
    mateo::analysis::StereoRing ringMix, ringOut;
    std::atomic<bool> phonesDirty { false };
    bool routingOn = false, routingTest = false;
    std::atomic<bool> routingDirty { false };
    juce::BigInteger routingTestOuts;
    std::array<std::atomic<int>, 3> routeIdx { { -1, -1, -1 } }, routeAbs { { -1, -1, -1 } };   // buffer index / device output
    // etap M10: the whole system in Standalone; "Twój system" in a DAW Ambisonics bus
    static constexpr int kSys = mateo::monitor::InfinityChain::kMaxChannels;
    bool immersiveOn = false;
    std::array<std::string, kSys> sysNames;
    std::array<bool, kSys> sysSub {};
    std::array<int, kSys> sysOut {};
    std::array<std::atomic<int>, kSys> sysIdx {}, sysAbs {}, sysFromLayout {};
    std::unique_ptr<mateo::ambi::Layout> systemLayout;
    // etap M11: the ADM programme (owned by the message thread, read by the audio thread through the atomics)
    struct AdmFileData
    {
        mateo::adm::Document doc;
        mateo::bw64::Info info;
        juce::File file;
        std::unique_ptr<mateo::obj::TrackStreamer> stream;
        std::unique_ptr<std::atomic<uint8_t>[]> flags;
        int numFlags = 0;
        mateo::obj::Plan ambi;                                  // Ambisonics 3rd order (the slots of the stream)
    };
    struct AdmPlanData
    {
        mateo::obj::Plan speakers;
        std::string layoutId, layoutName;
        juce::String note;
    };
    static constexpr int kAdmMaxTracks = 128, kAdmMaxItems = 512;
    std::unique_ptr<AdmFileData> admFileOwned, admPendingFile;
    std::unique_ptr<AdmPlanData> admPlanOwned, admPendingPlan;
    std::atomic<AdmFileData*> admFileNow { nullptr };
    std::atomic<AdmPlanData*> admPlanNow { nullptr };
    mutable std::mutex admLock;
    std::unique_ptr<std::thread> admWorker, admPlanWorker;
    std::atomic<bool> admLoading { false }, admPlayOn { true }, admBusyAudio { false }, admDirectNow { false }, admAnySolo { false }, admReset { false }, admRateDirty { false };
    std::atomic<uint64_t> admBlocks { 0 };
    juce::String admStatusText, admPlanKey;
    juce::File admPath;
    mateo::obj::Renderer admRenderer, admRendererSpk;
    std::vector<std::vector<float>> admSlots, admAmbiOut, admSpkOut;
    std::vector<float*> admSlotPtr, admAmbiPtr, admSpkPtr;
    bool admDirectBlock = false;
    std::array<std::atomic<double>, mateo::obj::kMaxOutputs> admPeaks {};
    void waitAdmAudio();
    void renderAdm (double* const* ch, int numCh, int n, bool direct) noexcept;
    mateo::monitor::RoomCorrection systemRoom;
    bool systemRoomPrepared = false;
    std::atomic<bool> systemRoomOn { false };
    void rebuildSystemLayout();
    void prepareSystemRoom();
    void reprepareStandalone();
    int systemLatency (const mateo::monitor::ChainSettings& s) const noexcept;
    void auditionSystem (int n, int numCh) noexcept;
    // etap M8: the program of the Standalone
    ProgramChoice program;
    std::atomic<int> programKind { 0 };
    std::array<std::atomic<int>, 2> inIdx { { 0, 1 } };
    std::array<std::atomic<float>, 2> programPk { { 0.0f, 0.0f } };
    std::atomic<bool> programBlocked { false };
    bool routingTestInputs = false;
    juce::BigInteger routingTestIns;
    mateo::monitor::AsyncSource systemSource;
    std::unique_ptr<mateo::platform::SystemAudioCapture> systemCapture;
    void applyProgramCapture();                                   // message thread
    juce::String listeningName;
    double (*testClock)() = nullptr;
    bool captureDisabled = false;
    std::vector<std::vector<double>> chBuf;
    std::vector<double*> chPtr;
    // etap M9
    SpatialOptions spatialOpts;
    int ambiBusOrder = 0;
    std::atomic<int> ambiFormat { 0 }, sceneSourceNow { 0 }, sceneOrderNow { 3 };
    std::atomic<double> rotYaw { 0.0 }, rotPitch { 0.0 }, rotRoll { 0.0 };
    mateo::monitor::AmbisonicStage ambiStage;
    mateo::ambi::TestScene scene;
    mateo::ambi::ScenePlayer scenePlayer;
    mateo::analysis::MultiRing sceneRingBuf;
    std::vector<std::vector<double>> ambiBuf;
    std::vector<double*> ambiPtr;
    bool auditionWasOn = false;
    std::unique_ptr<mateo::ambi::SpeakerDecoder> planDecoder, stageDecoder;
    std::unique_ptr<mateo::ambi::DecoderQuality> planQuality;
    std::unique_ptr<mateo::ambi::BinauralDecoder> stageBinaural;
    juce::String spatialStatusText;
    bool spatialHrirFallback = false;
    int spatialRev = 0;
    std::atomic<bool> spatialDirty { false };
    std::unique_ptr<std::thread> sceneWorker;
    std::atomic<bool> sceneBusy { false }, sceneCancel { false };
    mutable std::mutex sceneLock;
    std::unique_ptr<mateo::ambi::SceneFile> sceneReady;
    juce::String sceneStatusText;
    juce::File sceneFile;
    void renderScene (double* const* ch, int numCh, int n, bool speakersDirect = false) noexcept;                 // audio thread
    void processAmbisonicBlock (double* const* ch, int numCh, int n, const mateo::monitor::ChainSettings& s) noexcept;
    void auditionScene (double* l, double* r, int n, const mateo::monitor::ChainSettings& s) noexcept;
    int ambisonicLatency (const mateo::monitor::ChainSettings& s) const noexcept;

    std::unique_ptr<std::thread> refWorker;
    std::atomic<bool> refBusy { false }, refCancel { false };
    std::atomic<float> refProgress { 0.0f };
    mutable std::mutex refLock;
    std::unique_ptr<mateo::analysis::ReferenceTrack> refReady;
    juce::String refStatus;
    juce::File refFile;
    double refLoadedFs = 0.0;
    bool refLoopOn = false;
    double refLoopA = 0.0, refLoopB = 0.0;

    std::atomic<bool> measurementMute { false };
    mateo::LoopbackRunner loopbackRunner { measurementMute };
    mateo::AcousticRunner acousticRunner { measurementMute };
    std::unique_ptr<mateo::AcousticSession> acousticSess;
    bool acousticVerify = false, noisePending = false;
    bool acousticImmersive = false;                     // etap M10: the running measurement belongs to IMMERSIVE LAB
    std::unique_ptr<mateo::ImmersiveAnalysis> immersiveCache;
    int immersiveCacheRev = -1;
    double immersiveCacheFs = 0.0;
    juce::String immersiveProfile;
    std::unique_ptr<mateo::monitor::CorrectionProfile> activeCorrection;
    juce::String correctionName, correctionError;
    std::atomic<int> acousticRev { 0 };
    void storeAcousticResult (const mateo::AcousticRunner::Target& t, const mateo::acoustic::SweepPlan& plan,
                              const std::vector<double>& mic, const std::vector<double>* loop);
    juce::AudioDeviceManager* testDeviceManager = nullptr;
    std::atomic<int> reportedLatency { 0 };
    bool wasPlaying = false;

    std::unique_ptr<std::thread> netlistWorker, dnaWorker;
    std::atomic<bool> dnaBusy { false }, dnaHasResult { false };
    std::atomic<float> dnaProgressValue { 0.0f };
    mateo::engine::lab::DnaFingerprint dnaLast;
    std::atomic<bool> translating { false }, placePending { false };
    juce::CriticalSection statusLock;
    juce::String translateStatus;

    juce::ValueTree snapshots[2];
    int activeSlot = 0;
    int blindSlot = -1;
    std::atomic<bool> blind { false };
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MateoProcessor)
};
