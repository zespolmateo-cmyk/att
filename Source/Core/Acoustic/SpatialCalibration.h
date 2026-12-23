// Mateo Infinity Pro - spatial calibration of a speaker system (etap M10, IMMERSIVE LAB).
//   * Where a speaker is: the measurement microphone at four known points (the listening position,
//     and the same distance d to the left, to the front and up). The direct sound of every speaker is
//     timed at each point: the distance at the centre from the time of flight (the latency of the
//     interface from the loopback), the differences between the points by cross-correlation of the
//     direct sound (to a hundredth of a sample). The speaker's position follows by trilateration
//     (closed form, then least squares over all four distances) with its residual and an estimate
//     of the uncertainty of the direction.
//   * Whether the system is set up as recommended: the azimuth and elevation of every speaker against
//     the ranges of Recommendation ITU-R BS.2051 (systems A, B, D, I, J; where the Recommendation
//     gives only one value, or for a speaker it does not describe, a tolerance chosen by Mateo and
//     marked as such), the symmetry of pairs (within 10 degrees for pairs above 45 degrees, otherwise
//     5), the spacing of the surrounds of one side (30 - 60 degrees) and the arrival times after the
//     alignment (within 100 microseconds).
//   * The layout as measured, for the Ambisonics decoder of SPATIAL LAB.
#pragma once

#include "../Spatial/AmbiDecoder.h"

#include <array>
#include <string>
#include <vector>

namespace mateo::acoustic
{

// microphone points of the localisation: 0 centre, 1 left, 2 front, 3 up (x front, y left, z up)
constexpr int kLocateSlots = 4;
ambi::Vec3 micPoint (int slot, double spacingM) noexcept;
const char* slotName (int slot) noexcept;          // Polish

// the delay of b against a in samples (positive: b later), from the cross-correlation of the direct
// sound: aStart / bStart are the positions of a[0] / b[0] on a common time line (samples), centre the
// position of the direct sound there, the window +- halfWindowMs around it (Hann). Parabolic
// interpolation of an upsampled correlation.
double relativeDelaySamples (const std::vector<float>& a, double aStart, const std::vector<float>& b, double bStart,
                             double centre, double fs, double halfWindowMs = 1.5);

struct LocateResult
{
    bool ok = false;
    std::string message;                    // Polish, when not ok
    ambi::Vec3 position {};                 // metres from the centre point
    double az = 0.0, el = 0.0, distanceM = 0.0;
    double residualMm = 0.0;                // RMS of the four distance equations
    double uncertaintyDeg = 0.0;            // of the direction, from the residual and +-2 mm of microphone placement
};

// distances from the four microphone points (metres)
LocateResult locateSpeaker (const std::array<double, kLocateSlots>& distancesM, double spacingM);

//==============================================================================
struct PositionRange
{
    double azMin = 0.0, azMax = 0.0;        // degrees, the left speaker (the right one mirrored)
    double elMin = 0.0, elMax = 0.0;
    bool azStandard = false, elStandard = false;   // from BS.2051 (false: a tolerance chosen by Mateo)
    std::string source;                     // Polish: "BS.2051 system J", "Mateo: nominał ±10°" ...
};

// the recommended range of a speaker of a layout (LFE / SUB: none, returns false)
bool recommendedRange (const std::string& layoutId, const std::string& speaker, PositionRange& r);

struct SpeakerPlace
{
    std::string name;
    bool lfe = false;
    double az = 0.0, el = 0.0;              // where it is (measured, entered or nominal)
    bool measured = false;
    double arrivalAfterMs = 0.0;            // arrival at the centre after the alignment (0 when aligned)
};

struct PlaceCheck
{
    std::string name;
    bool hasRange = false, azOk = true, elOk = true;
    PositionRange range;
    double azOffBy = 0.0, elOffBy = 0.0;    // how far outside the range (degrees, 0 inside)
};

struct SystemCheck
{
    std::vector<PlaceCheck> speakers;
    struct Pair { std::string left, right; double azDiff = 0.0, elDiff = 0.0, limit = 5.0; bool ok = true; };
    std::vector<Pair> pairs;
    struct Spacing { std::string front, back; double deg = 0.0; bool ok = true; };   // surrounds of one side
    std::vector<Spacing> spacings;
    double arrivalSpreadUs = 0.0;           // after the alignment
    bool arrivalOk = true;
    int problems = 0;
    std::string system;                     // "BS.2051 system J (4+7+0)" / "Dolby ... (zakresy Mateo)"
};

SystemCheck checkSystem (const std::string& layoutId, const std::vector<SpeakerPlace>& places);

// the layout with the speakers where they are (for AllRAD); id "zmierzony"
ambi::Layout placedLayout (const ambi::Layout& nominal, const std::vector<SpeakerPlace>& places);

// a mirror name of a speaker (L <-> P, Lss <-> Pss ...), empty for C / LFE
std::string mirrorName (const std::string& n);

} // namespace mateo::acoustic
