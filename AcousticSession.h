// M∞ Mateo Infinity Pro - ACOUSTIC LAB session: speakers and their outputs, microphone input and
// calibration file, SPL calibration, safety limits and the measurements (kept for etap M5).
// Saved as JSON in %APPDATA%\Mateo\Pomiary\ after every change. Message thread only.
#pragma once

#include "../Core/Acoustic/AcousticMeasurement.h"
#include "../Core/Acoustic/Assessment.h"
#include "../Core/Acoustic/Correction.h"
#include "../Core/Acoustic/BassAlignment.h"
#include "../Core/Monitor/RoomCorrection.h"
#include "../Core/Acoustic/SpatialCalibration.h"

#include <juce_core/juce_core.h>

namespace mateo
{

struct SpeakerSetup
{
    juce::String name;
    int outChannel = 0;            // device output channel (0-based)
    bool enabled = true;
    bool isSub = false;
};

struct StoredMeasurement
{
    juce::String speaker, when;
    int position = 1;
    bool withCorrection = false;   // verification measurement through the correction (etap M5)
    acoustic::AcousticResult result;
};

// etap M10: IMMERSIVE LAB - a speaker system of a layout (up to 9.1.6), its outputs, where the
// speakers stand and the measurements at the four microphone points of the localisation
struct ImmersiveSpeaker
{
    juce::String name;             // the name of the layout ("L", "Lss", "Ltf" ...); "LFE" / "SUB": a subwoofer
    int outChannel = -1;           // device output (0-based), -1: not connected
    bool enabled = true;
    bool isSub = false;
    double nomAz = 0.0, nomEl = 0.0;
    bool manual = false;           // position entered by hand (tape measure), used when not localised
    double manAz = 0.0, manEl = 0.0, manDistM = 0.0;
};

struct ImmersiveSystem
{
    juce::String layoutId { "2.0" };
    bool extraSub = false;         // a subwoofer added to a layout without LFE (2.0, 4.0)
    std::vector<ImmersiveSpeaker> speakers;
    double spacingM = 0.25;        // distance of the microphone points from the centre
    int slot = 0;                  // the microphone point of the next measurement (0 centre, 1 left, 2 front, 3 up)
    bool playThrough = false;      // Standalone: the program plays through every speaker of this system
    std::vector<StoredMeasurement> measurements;   // position = microphone point + 1
    // builds the speakers of a layout; outputs and entered positions of the same names stay
    void setLayout (const juce::String& id, bool sub);
    ImmersiveSpeaker* find (const juce::String& name);
    const ImmersiveSpeaker* find (const juce::String& name) const;
    const StoredMeasurement* measurement (const juce::String& speaker, int slot, bool verify = false) const;
    int connected() const;
};

struct ImmersiveAnalysis
{
    struct Speaker
    {
        juce::String name;
        bool isSub = false, connected = false;
        bool measured = false;                     // at the centre
        int slotsMeasured = 0;
        double arrivalMs = 0.0, flightMs = -1.0, distanceM = -1.0, levelDb = -200.0;   // at the centre (level: sweep of -20 dBFS)
        bool located = false;
        acoustic::LocateResult loc;
        int placeFrom = 0;                         // 0 nominal, 1 entered, 2 measured
        double az = 0.0, el = 0.0;
        double delayMs = 0.0, gainDb = 0.0;        // the alignment of the calibration
        double arrivalAfterMs = 0.0;               // at the centre after the alignment (whole samples)
        bool verified = false;
        double verifyArrivalMs = 0.0, verifyLevelDb = -200.0;
    };
    std::vector<Speaker> speakers;
    bool timing = false;                           // the latency of the interface is known (distances, localisation)
    bool calibrated = false;                       // every connected speaker measured at the centre: the alignment exists
    acoustic::CorrectionSet correction;
    acoustic::SystemCheck check;
    ambi::Layout placed;
    double rawSpreadUs = 0.0;                      // arrival spread before the alignment
    double verifySpreadUs = -1.0, verifyLevelSpreadDb = -1.0;   // measured through the calibration
    int located = 0, locatable = 0;
    juce::String message;                          // Polish
    const Speaker* find (const juce::String& n) const;
};

class AcousticSession
{
public:
    AcousticSession();

    std::vector<SpeakerSetup> speakers;
    int micChannel = 0;
    acoustic::MicCalibration mic;
    juce::String micFile;
    acoustic::SplCalibration spl;
    juce::String calDevice;        // device and microphone input the calibration was made on
    int calMicChannel = -1;
    double maxOutputDbfs = -20.0;  // test signals never louder (RMS of the noise, peak of the sweep)
    double maxSpl = 90.0;          // stop above this (+3 dB margin) when calibrated
    double targetSpl = 75.0;       // level of the level check (calibrated)
    double targetUncalDbfs = -30.0;// level of the level check on the microphone input (not calibrated)
    int position = 1;              // microphone position of the next measurement
    int phonesOut = -1;            // etap M7: device output of the left headphone channel (-1: the L / P outputs)
    std::vector<StoredMeasurement> measurements;

    // etap M5: room, background noise, correction settings and the last designed correction
    acoustic::RoomDimensions dims;
    std::vector<double> noiseOctaves;      // dB (SPL when noiseCalibrated), 31.5 Hz - 8 kHz
    juce::String noiseWhen;
    bool noiseCalibrated = false;
    juce::String targetId { "flat" };
    double customTilt = 0.0, customHfSlope = -1.0, customHfFrom = 2000.0, customBassDb = 0.0, customBassHz = 100.0;
    int rangeMode = 0;                     // 0: bass 20-500 Hz, 1: 20 Hz-2 kHz, 2: 20 Hz-16 kHz
    double maxBoostDb = 4.0;
    int maxBands = 10;
    bool alignLevels = true, alignTime = true;
    bool hasProfile = false;
    monitor::CorrectionProfile profile;    // the last designed correction (also used for verification)

    juce::var toVar() const;
    void fromVar (const juce::var& v);
    bool save() const;
    bool load();
    juce::File file() const;
    static void useFileForTesting (const juce::File& f);

    juce::String loadMicFile (const juce::File& f);   // returns an error message, empty when fine
    void setCalibration (acoustic::SplCalibration c, const juce::String& device, const juce::String& note);
    // the calibration was made with another device or another microphone input
    bool calibrationMismatch (const juce::String& currentDevice) const;
    // measurements of one speaker (every position, sorted by position); verification ones separately
    std::vector<const StoredMeasurement*> measurementsOf (const juce::String& speaker, bool withCorrection = false) const;

    // etap M5 helpers
    acoustic::TargetCurve target() const;
    acoustic::CorrectionOptions correctionOptions (double fs) const;
    // power average over the microphone positions, normalised to a sweep of kReferenceDbfs: every
    // speaker is measured at its own level (level check), the comparison needs the same electrical level
    static constexpr double kReferenceDbfs = -20.0;
    std::vector<double> averagedResponse (const juce::String& speaker, std::vector<double>& hz, bool withCorrection = false) const;
    // etap M6: the measured complex responses (primary position) with the correction of the profile
    std::vector<acoustic::BassChannel> bassChannels (const monitor::CorrectionProfile& p, const std::vector<StoredMeasurement>* from = nullptr) const;
    std::vector<acoustic::SpeakerInput> correctionInputs() const;
    acoustic::AssessmentInput assessmentInput() const;
    monitor::CorrectionProfile makeProfile (const acoustic::CorrectionSet& set, const juce::String& name) const;

    // etap M10: IMMERSIVE LAB
    ImmersiveSystem immersive;
    ImmersiveAnalysis immersiveAnalysis (double fs) const;
    monitor::CorrectionProfile makeImmersiveProfile (const ImmersiveAnalysis& a, const juce::String& name) const;
    static constexpr double kSpeedOfSound = 343.0;
};

} // namespace mateo
