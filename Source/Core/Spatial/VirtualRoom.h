// Mateo Infinity Pro - virtual control room for headphones (etap M7).
// Binaural room impulse responses (one per speaker and ear) are built on the message thread from:
//   * the direct sound and the early reflections of a rectangular room (image sources up to the 3rd
//     order, each through the HRIR of its own direction; walls reflect with the absorption that gives
//     the room's mid-frequency reverberation time by Eyring's formula; the speakers aim at the listener
//     and radiate as cardioids, directivity factor Q = 3),
//   * a late tail shared by all speakers: noise per octave band decaying with the room's reverberation
//     time in that band, its level from the diffuse field (critical distance of a speaker with
//     directivity Q = 3) and the two ears decorrelated as in a diffuse field (sin kd / kd).
// The room comes from the ACOUSTIC LAB measurement (dimensions and T30 / T20 per octave), from the
// EBU Tech 3276 recommendation, or is left out (head only). The whole set is scaled so that a centred
// sound is as loud as on plain headphones.
#pragma once

#include "Hrir.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace mateo::spatial
{

static constexpr int kRtBands = 8;              // 62.5, 125, ... 8000 Hz
inline double rtBandHz (int b) { return 62.5 * static_cast<double> (1 << b); }

struct RoomModel
{
    std::string name;
    double lengthM = 6.0, widthM = 4.6, heightM = 2.8;  // front-back, left-right, floor-ceiling
    double listenerFromFrontM = 2.6, listenerHeightM = 1.2;
    std::array<double, kRtBands> rtS { { 0.33, 0.28, 0.23, 0.23, 0.23, 0.23, 0.23, 0.22 } };
    double directivityQ = 3.0;
    bool anechoic = false;                          // direct sound only
    int maxOrder = 3;

    double volume() const noexcept { return lengthM * widthM * heightM; }
    double surface() const noexcept { return 2.0 * (lengthM * widthM + lengthM * heightM + widthM * heightM); }
    double midRt() const noexcept { return 0.5 * (rtS[3] + rtS[4]); }
    // mean absorption from Eyring's formula at the mid-frequency reverberation time
    double meanAbsorption() const noexcept;
    double criticalDistance (int band) const noexcept;    // m
};

// EBU Tech 3276: a 6.0 x 4.6 x 2.8 m room (77 m3), Tm = 0.25 (V / 100)^(1/3), the low end inside the tolerance
RoomModel ebuRoom();
RoomModel anechoicRoom();

struct VirtualSpeaker
{
    std::string name;                               // "L", "P", "C", "Ls", "Ps"
    double azDeg = 30.0, elDeg = 0.0, distM = 2.0;
};
// the usual places (ITU-R BS.775): L / P at +-30, C at 0, Ls / Ps at +-110
VirtualSpeaker standardSpeaker (const std::string& name, double distM, double stereoAngleDeg = 30.0);

struct BrirSet
{
    double fs = 48000.0;
    std::vector<std::string> names;
    std::vector<std::array<std::vector<double>, 2>> early;   // per speaker: left ear, right ear
    std::array<std::vector<double>, 2> late;                  // shared tail (fed with the sum of the speakers)
    int lateStart = 0;                                        // samples; the tail is zero before
    // read-outs
    int reflections = 0;                                      // image sources per speaker (without the direct sound)
    double tailStartMs = 0.0, meanAbsorption = 0.0, criticalDistanceM = 0.0, directToReverbDb = 0.0, gainDb = 0.0;
    std::string hrirName, roomName;
    std::vector<double> firstSpeakerDelaysMs;                // arrival of every image of the first speaker (direct first)
    bool ok() const noexcept { return ! early.empty(); }
};

BrirSet buildBrirs (const RoomModel& room, const std::vector<VirtualSpeaker>& speakers, const HrirSource& hrir, double fs, std::uint32_t seed = 1);

} // namespace mateo::spatial
