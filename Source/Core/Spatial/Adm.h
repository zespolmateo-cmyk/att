// Mateo Infinity Pro - the audio definition model (ITU-R BS.2076) of an ADM BWF file (etap M11)
//
// Reading: the 'axml' XML and the 'chna' table of a BW64 file give, for the chosen audioProgramme, every
// track that plays: its type (DirectSpeakers, Objects, HOA; Matrix and Binaural are recognised and
// reported, not played), the object it belongs to (with nested objects: gains, mute and start times
// combined) and its audioBlockFormats: position (polar, or Cartesian converted to polar), extent, gain,
// jumpPosition / interpolationLength, channelLock, diffuse. Track -> channel goes through
// audioTrackUID -> audioTrackFormat -> audioStreamFormat -> audioChannelFormat (or straight to the
// audioChannelFormat, BS.2076-2), common definitions (ITU-R BS.2094) by their IDs where the file leaves
// them out. What is present but not rendered (zone exclusion, screen reference, divergence, diffuse) is
// listed per track, nothing is dropped silently.
//
// Writing: a programme of Objects (polar blocks) and DirectSpeakers channels, with the 'chna' entries.
//
// Cartesian positions (the room-centric metadata of Dolby Atmos masters) follow the principle of
// ITU-R BS.2127 section 10: the corners of the unit square are the speakers at +-30 and +-110 degrees,
// azimuth is mapped piecewise along its edges with the tangent law, elevation 30 degrees <-> 45 degrees.
#pragma once

#include "Bw64.h"

#include <cmath>
#include <string>
#include <vector>

namespace mateo::adm
{

enum class Type { Unknown = 0, DirectSpeakers = 1, Matrix = 2, Objects = 3, HOA = 4, Binaural = 5 };
const char* typeName (Type t);                    // Polish

struct Block
{
    double start = 0.0, duration = -1.0;          // seconds from the start of the programme; -1 = to the next block / the end
    bool cartesian = false;
    double az = 0.0, el = 0.0, dist = 1.0;        // polar (degrees; azimuth + to the left), always filled
    double x = 0.0, y = 1.0, z = 0.0;             // Cartesian as written (when cartesian)
    double width = 0.0, height = 0.0, depth = 0.0;  // extent, degrees (Cartesian extents converted)
    double gain = 1.0;                            // linear
    double diffuse = 0.0;
    bool jump = false;
    double interpolation = -1.0;                  // seconds; -1 = over the whole block (no jumpPosition)
    bool channelLock = false;
    double maxDistance = -1.0;
    bool zoneExclusion = false, screenRef = false, divergence = false;
    // DirectSpeakers
    std::string speakerLabel;
    bool lfe = false;
    // HOA
    int order = -1, degree = 0;
    std::string normalization = "SN3D";
};

struct Channel
{
    int track = -1;                               // 0-based track of the file
    Type type = Type::Unknown;
    std::string objectName, objectId, channelName, channelId, packId, trackUid;
    double objectGain = 1.0;                      // linear, nested objects multiplied
    bool objectMute = false;
    double objectStart = 0.0, objectEnd = -1.0;   // seconds; -1 = to the end
    bool commonDefinition = false;                // the channel came from the built-in BS.2094 table
    std::vector<Block> blocks;
    bool playable = true;
    std::string note;                             // what is not rendered, in Polish
};

struct Programme
{
    std::string id, name, language;
    double loudness = NAN, truePeak = NAN, range = NAN;   // loudnessMetadata, when present
    std::vector<std::string> contentNames;
};

struct Document
{
    bool ok = false;
    std::string error;
    std::vector<std::string> warnings;
    std::vector<Programme> programmes;
    int programme = 0;                            // the one the channels belong to
    std::vector<Channel> channels;
    int objectsCount = 0, speakersCount = 0, hoaCount = 0, unsupportedCount = 0;
    double seconds = 0.0;
};

// fileTracks / fileSeconds from the BW64 header
Document parse (const std::string& axml, const std::vector<bw64::ChnaEntry>& chna, int fileTracks, double fileSeconds, int programmeIndex = 0);

//==============================================================================
struct WriteItem
{
    std::string name;
    Type type = Type::Objects;                    // Objects or DirectSpeakers
    std::vector<Block> blocks;                    // Objects: polar blocks (start, duration, az, el, dist, width, height, gain, jump)
    std::string speakerLabel;                     // DirectSpeakers: BS.2051 label (M+030 ...) or LFE
};

// the XML (ebuCoreMain / audioFormatExtended) and the chna entries for tracks 1..items.size()
std::string writeXml (const std::string& programmeName, const std::vector<WriteItem>& items, double seconds, std::vector<bw64::ChnaEntry>& chna);

// where a channel is at time t (seconds), as its gains are interpolated: false when it is silent then
bool positionAt (const Channel& ch, double t, double& az, double& el, double& width, double& height, double& gain);

// the test programme of Mateo (16 s): a 2.0 bed and LFE (DirectSpeakers), objects going round, flying
// over the head, jumping between the corners (jumpPosition) and a wide one at the back (extent)
void makeTestScene (double fs, std::vector<WriteItem>& items, std::vector<std::vector<float>>& audio);

//==============================================================================
bool parseTime (const std::string& s, double& seconds);       // hh:mm:ss.fffff or hh:mm:ss.nnnnnSddddd
std::string formatTime (double seconds);                      // hh:mm:ss.fffff

void cartToPolar (double x, double y, double z, double& az, double& el, double& d);
void polarToCart (double az, double el, double d, double& x, double& y, double& z);

// a BS.2051 speaker label (M+030, U-110, T+000, B+045, LFE, LFE1 ...; with or without the urn prefix)
bool labelPosition (const std::string& label, double& az, double& el, bool& lfe);
// the common definitions of ITU-R BS.2094 for DirectSpeakers channels (a selection: AC_00010001..AC_00010012)
bool commonChannel (const std::string& channelFormatId, std::string& name, std::string& label);

} // namespace mateo::adm
