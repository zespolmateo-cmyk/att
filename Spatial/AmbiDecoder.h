// Mateo Infinity Pro - Ambisonics decoders (etap M9)
//
// Speakers: the layouts of ITU-R BS.2051 / Dolby Atmos home in their nominal positions (the measured
// positions come with IMMERSIVE LAB, etap M10), decoded with
//   * AllRAD (Zotter & Frank): the order-N panning function sampled on 240 virtual speakers, each of
//     them panned with VBAP on the triangulated layout (imaginary speaker below, discarded; above,
//     shared by its neighbours, when the layout has nothing near the zenith),
//   * mode matching (pseudo-inverse of the harmonics of the speakers; for regular layouts),
//   * a virtual cardioid pair for stereo.
// Max-rE weights are optional; every decoder is normalised to a mean energy of 1 over the sphere.
// Quality is measured like Gerzon: energy E, energy vector rE (its length and its direction error)
// on a 5-degree grid of source directions.
//
// Headphones: the HRIRs of 110 directions on a sphere (spherical head model or a measured SOFA set)
// fitted with order-N harmonics: one filter per Ambisonics channel and ear. Below the order-dependent
// limit (N * c / (2 pi r)) a least-squares fit keeps the interaural time differences, above it MagLS
// fits the magnitudes only (keeps the level differences); a diffuse-field equalisation corrects the
// rest of the timbre; a source in front plays as loud as the signal itself.
#pragma once

#include "Ambisonics.h"
#include "Hrir.h"

#include <memory>
#include <string>
#include <vector>

namespace mateo::ambi
{

struct Speaker
{
    std::string name;
    double az = 0.0, el = 0.0;
    bool lfe = false;
};

struct Layout
{
    std::string id, name;              // name in Polish
    std::vector<Speaker> speakers;     // in channel order (SMPTE / ITU: L R C LFE ...)
    int channels() const noexcept { return static_cast<int> (speakers.size()); }
    int loudspeakers() const noexcept;  // without LFE
};

const std::vector<Layout>& layouts();
const Layout* findLayout (const std::string& id);

enum class Method { AllRAD = 0, ModeMatching = 1, Cardioids = 2 };

struct DecoderOptions
{
    int order = 1;
    bool maxRe = true;
    Method method = Method::AllRAD;
};

struct SpeakerDecoder
{
    std::string layoutId;
    int order = 1, effectiveOrder = 1;          // mode matching may use a lower order
    Method method = Method::AllRAD;
    bool maxRe = true;
    std::vector<double> matrix;                 // channels x kMaxChannels (row-major), LFE rows zero
    int channels = 0;
    bool imaginaryTop = false, imaginaryBottom = false;
    int triangles = 0;
    double gain = 1.0;                          // energy normalisation applied
};

SpeakerDecoder designDecoder (const Layout& layout, const DecoderOptions& o);

struct DecoderQuality
{
    int azSteps = 72, elSteps = 37;             // azimuth -180..175, elevation -90..90 (5 degrees)
    std::vector<float> energyDb, reLength, errorDeg;   // elSteps rows x azSteps columns
    // area-weighted over the upper hemisphere (el >= 0) and on the horizontal plane
    double meanRe = 0.0, meanErrorDeg = 0.0, maxErrorDeg = 0.0, energySpreadDb = 0.0;
    double horizontalMeanErrorDeg = 0.0, horizontalMaxErrorDeg = 0.0, horizontalEnergySpreadDb = 0.0, horizontalMeanRe = 0.0;
};

DecoderQuality analyse (const SpeakerDecoder& d, const Layout& layout);

// VBAP on a triangulated set of directions (exposed for the tests)
class Vbap
{
public:
    void build (const std::vector<Vec3>& points);
    // gains for every point (power-normalised); false when no triangle holds the direction
    bool gains (const Vec3& dir, std::vector<double>& g) const;
    int triangles() const noexcept { return static_cast<int> (faces.size()); }
    const std::vector<std::array<int, 3>>& faceList() const noexcept { return faces; }

private:
    std::vector<Vec3> pts;
    std::vector<std::array<int, 3>> faces;
    std::vector<std::array<double, 9>> inverses;
};

//==============================================================================
struct BinauralDecoder
{
    int order = 1, length = 0;
    double fs = 48000.0;
    // filters [acn][ear][length]; acn < channelsFor (order)
    std::vector<std::vector<double>> filters;  // index acn * 2 + ear
    double gainDb = 0.0;                       // loudness normalisation applied
    double crossoverHz = 0.0;                  // complex fit -> magnitudes only (MagLS) / max-rE
    bool magLs = true;
    double maxEqDb = 0.0;                      // largest diffuse-field correction
    int leadSamples = 0;                       // samples before the earliest sound (part of the latency)
    std::string hrirName;
    const std::vector<double>& filter (int acn, int ear) const { return filters[static_cast<size_t> (acn * 2 + ear)]; }
};

struct BinauralOptions
{
    int order = 1;
    bool magLs = true;                         // false: complex fit everywhere, max-rE above the limit
    bool diffuseEq = true;
    int virtualSpeakers = 110;
};

BinauralDecoder designBinaural (const spatial::HrirSource& hrir, double fs, const BinauralOptions& o);

} // namespace mateo::ambi
