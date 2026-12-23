// Mateo Infinity Pro - rendering an ADM programme (etap M11)
//
// Two targets, both built off the audio thread into a Plan of gain segments:
//   * a speaker layout (any table layout or "Twój system"): objects panned with VBAP on the triangulated
//     layout (imaginary speakers at the poles shared by their neighbours and power-normalised, as in the
//     AllRAD of M9), extent (width x height) by spreading the source over a 3000-point sphere: the region
//     width x height around the source in its own frame, with a 10-degree fade at the edges, channelLock to the nearest speaker, DirectSpeakers
//     channels to the speaker standing within 1 degree (LFE to the LFE) or panned at their position,
//     HOA channels through the AllRAD decoder of the layout;
//   * Ambisonics 3rd order (SN3D / ACN), for the headphones, the stereo pair and an Ambisonics bus:
//     objects encoded with the same extent, DirectSpeakers at their positions (LFE into W), HOA as it is.
// Gains follow ITU-R BS.2127: every audioBlockFormat gives target gains; without jumpPosition they are
// reached by a linear ramp over the whole block, with jumpPosition over its interpolationLength (0 = at
// once); the audio thread only interpolates (no allocation, no trigonometry).
#pragma once

#include "Adm.h"
#include "AmbiDecoder.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mateo::obj
{

constexpr int kMaxOutputs = 16;
using Gains = std::array<float, kMaxOutputs>;

class LayoutPanner
{
public:
    // false when the layout cannot hold a source in every direction (fewer than 4 speakers, e.g. 2.0)
    bool build (const ambi::Layout& layout, std::string& error);
    int outputs() const noexcept { return numOut; }
    void point (const ambi::Vec3& dir, double* g) const;                          // power-normalised
    void extent (double az, double el, double width, double height, double* g) const;
    bool lock (double az, double el, double maxDistance, double& lockAz, double& lockEl) const;
    int directSpeaker (double az, double el, bool lfe) const;                     // -1: pan it
    int lfeOutput() const noexcept { return lfeOut; }
    const ambi::Layout& layout() const noexcept { return lay; }

private:
    ambi::Layout lay;
    int numOut = 0, lfeOut = -1, top = -1, bottom = -1;
    std::vector<int> outOf;                       // hull point -> output (-1 imaginary)
    std::vector<int> topNeighbours, bottomNb;
    ambi::Vbap vbap;
    std::vector<float> gridGains;                 // grid point x numOut
};

// the sphere of the extent and its weights (shared by both targets)
const std::vector<ambi::Vec3>& extentGrid();
// weight of every grid direction for a source at (az, el) with the given extent (10-degree fade)
void extentWeights (double az, double el, double width, double height, std::vector<float>& w);
void encode (double az, double el, double width, double height, double* y16);    // SN3D ACN, order 3

struct Segment
{
    int64_t start = 0, rampEnd = 0, end = 0;      // project samples; the gains reach 'to' at rampEnd
    Gains from {}, to {};
};

struct Item
{
    int slot = -1;                                // index of the streamed track
    int channel = -1;                             // index into Document::channels
    std::vector<Segment> segments;
};

struct Plan
{
    bool ambisonic = false;
    int outputs = 0;
    std::vector<int> tracks;                      // file tracks streamed, in slot order
    std::vector<Item> items;
    std::string note;                             // what the target changed (Polish)
};

struct Target
{
    const LayoutPanner* panner = nullptr;         // nullptr: Ambisonics 3rd order (16 outputs)
    const ambi::Layout* layout = nullptr;         // for the HOA decoder of a layout target
};

Plan buildPlan (const adm::Document& doc, const Target& t, double fs);

// The audio-thread part: per item a cursor into its segments; mute / solo by Document channel index.
class Renderer
{
public:
    void prepare (int maxItems);
    void reset() noexcept;                        // after a seek or a loop jump
    // slots[k][0..n): the streamed tracks; out[c][0..n) are overwritten (c < plan.outputs)
    void render (const Plan& plan, const float* const* slots, int64_t pos, int n, float* const* out, int numOut,
                 const std::atomic<uint8_t>* channelFlags, bool anySolo) noexcept;
    static constexpr uint8_t kMute = 1, kSolo = 2;

private:
    std::vector<size_t> cursor;
    int64_t lastPos = -1;
};

} // namespace mateo::obj
