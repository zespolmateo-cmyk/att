// Mateo Infinity Pro - analysis of the listening room from the acoustic measurements (etap M5):
//   * levels in fractional-octave bands (pink noise through the measured response),
//   * decay times per band (ISO 3382: Schroeder backward integration, truncation where the decay
//     meets the noise floor, EDT / T20 / T30),
//   * early reflections (energy-time curve 1-8 kHz relative to the direct sound),
//   * resonances (room modes) and deep dips at low frequencies,
//   * room modes predicted from the dimensions, Schroeder frequency,
//   * background noise in octave bands and its NR rating (ISO/R 1996 noise rating curves).
#pragma once

#include "MicCalibration.h"

#include <string>
#include <vector>

namespace mateo::acoustic
{

// exact centres 1000 * 2^(k / perOctave) between fLo and fHi
std::vector<double> bandCentres (double fLo, double fHi, int perOctave);
// pink-noise level in each band: power mean of the response over the (logarithmic) grid inside the band
std::vector<double> bandLevels (const std::vector<double>& hz, const std::vector<double>& db, const std::vector<double>& centres, int perOctave);
// power smoothing whose octave fraction changes from fracLow (below fLowEdge) to fracHigh (above fHighEdge)
std::vector<double> smoothVariable (const std::vector<double>& hz, const std::vector<double>& db, double fracLow, double fracHigh,
                                    double fLowEdge = 200.0, double fHighEdge = 4000.0);

struct DecayBand
{
    double centreHz = 0.0;
    double edt = -1.0, t20 = -1.0, t30 = -1.0;   // seconds; -1 = not measurable
    double dynamicRangeDb = 0.0;                 // energy peak to noise floor in this band
    double truncationMs = 0.0;                   // where the decay meets the noise
    bool reliable = false;                       // T20 measured with enough range
    std::vector<float> edcDb;                    // Schroeder curve from the direct sound, edcStepMs apart
    double edcStepMs = 2.0;
    double t60() const noexcept { return t20 > 0.0 ? t20 : (t30 > 0.0 ? t30 : edt); }
};

// ir: impulse response, the direct sound inside its first 40 ms (as stored by the measurement)
DecayBand decayOfBand (const std::vector<float>& ir, double fs, double centreHz, double bandwidthOct = 1.0);
std::vector<DecayBand> decayTimes (const std::vector<float>& ir, double fs, const std::vector<double>& centres, double bandwidthOct = 1.0);
std::vector<double> decayOctaveCentres();          // 63 Hz ... 8 kHz

struct Reflection
{
    double delayMs = 0.0, levelDb = 0.0, extraPathM = 0.0;   // after the direct sound, relative to it
};

struct ReflectionAnalysis
{
    bool valid = false;
    std::vector<float> etcDb;                // 1-8 kHz energy-time curve relative to the direct sound
    double etcStartMs = -2.0, etcStepMs = 0.05;
    std::vector<Reflection> reflections;     // local maxima above -30 dB between 1 and 50 ms
    double strongestEarlyDb = -200.0, strongestEarlyMs = 0.0;   // strongest inside 1 ms .. windowMs
};

ReflectionAnalysis analyseReflections (const std::vector<float>& ir, double fs, double irStartMs, double windowMs = 15.0, double c = 343.0);

struct Resonance
{
    double hz = 0.0, gainDb = 0.0, q = 0.0;  // relative to the one-octave smoothed response
    bool peak = true;
    double decayMs = -1.0;                   // T20 in a 1/3 octave band around it (when measurable)
};

std::vector<Resonance> findResonances (const std::vector<double>& hz, const std::vector<double>& db, double fLo, double fHi,
                                       double peakDb = 3.0, double dipDb = 6.0);

struct RoomDimensions
{
    double length = 0.0, width = 0.0, height = 0.0;   // metres
    bool valid() const noexcept { return length > 1.0 && width > 1.0 && height > 1.5 && length < 100.0 && width < 100.0 && height < 30.0; }
    double volume() const noexcept { return length * width * height; }
    double floorArea() const noexcept { return length * width; }
};

struct RoomMode
{
    double hz = 0.0;
    int nx = 0, ny = 0, nz = 0;
    int kind = 1;                            // 1 axial, 2 tangential, 3 oblique
};

std::vector<RoomMode> roomModes (const RoomDimensions& d, double maxHz, double c = 343.0);
double schroederFrequency (double t60, double volume);

// background noise -----------------------------------------------------------------------------
std::vector<double> noiseOctaveCentres();                       // 31.5 Hz ... 8 kHz (9 bands)
// octave band levels of a microphone recording: dB re full scale + offsetDb (K of the SPL calibration),
// minus the microphone deviation at the band centre
std::vector<double> octaveBandLevels (const std::vector<float>& x, double fs, double offsetDb, const MicCalibration* mic);
double nrCurveLevel (int band, double nr);                      // level of curve NR in band 0..8
double nrOfBand (int band, double level);
double noiseRating (const std::vector<double>& octaveLevels);   // highest band value (not rounded)

} // namespace mateo::acoustic
