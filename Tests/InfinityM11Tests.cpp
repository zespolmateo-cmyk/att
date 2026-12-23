// Etap M11 verification of objects / ADM: the XML reader, BW64 files (RIFF + JUNK, BW64 + ds64, PCM and
// float) written and read back, ADM times, the Cartesian <-> polar conversion, BS.2051 labels, a
// programme parsed from XML written by hand (beds by common definitions, Cartesian and polar objects,
// nested objects, HOA, an unsupported type), the writer read back, the panner (power, direction,
// extent, channelLock, DirectSpeakers), the Ambisonics encoder, the gain segments of BS.2127 rendered
// without allocation, and the streaming of tracks with sample-rate conversion, seeking and looping.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "AllocCounter.h"
#include "../Source/Core/Spatial/Xml.h"
#include "../Source/Core/Spatial/Bw64.h"
#include "../Source/Core/Spatial/Adm.h"
#include "../Source/Core/Spatial/ObjectRenderer.h"
#include "../Source/Core/Spatial/ObjectStream.h"
#include "../Source/Core/DSP/Resampler.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>
#include <thread>
#include <vector>

using namespace mateo;

namespace
{
    constexpr double kPi = 3.141592653589793;

    std::string tempPath (const char* name) { return (std::filesystem::temp_directory_path() / name).string(); }

    double angleBetween (const ambi::Vec3& a, const ambi::Vec3& b) { return std::acos (std::clamp (a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0)) * 180.0 / kPi; }

    // energy vector of power-normalised gains on a layout
    ambi::Vec3 energyVector (const ambi::Layout& l, const double* g, double& length)
    {
        ambi::Vec3 v { 0.0, 0.0, 0.0 };
        double e = 0.0;
        for (int c = 0; c < l.channels(); ++c)
        {
            if (l.speakers[static_cast<size_t> (c)].lfe) continue;
            const auto d = ambi::direction (l.speakers[static_cast<size_t> (c)].az, l.speakers[static_cast<size_t> (c)].el);
            const double p = g[c] * g[c];
            v.x += p * d.x; v.y += p * d.y; v.z += p * d.z;
            e += p;
        }
        length = e > 0.0 ? std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z) / e : 0.0;
        const double n = std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z);
        if (n > 0.0) { v.x /= n; v.y /= n; v.z /= n; }
        return v;
    }

    const char* kHandXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<!-- an ADM programme written by hand for the test: a 2.0 + LFE bed by common definitions, Cartesian, polar,
     nested and HOA objects, a Matrix channel -->
<ebuCoreMain xmlns="urn:ebu:metadata-schema:ebuCore_2015" xmlns:dc="http://purl.org/dc/elements/1.1/">
 <coreMetadata><format><audioFormatExtended version="ITU-R_BS.2076-2">
  <audioProgramme audioProgrammeID="APR_1001" audioProgrammeName="Test &amp; Mix" audioProgrammeLanguage="pl">
   <audioContentIDRef>ACO_1001</audioContentIDRef>
   <loudnessMetadata><integratedLoudness>-18.5</integratedLoudness><maxTruePeak>-1.2</maxTruePeak><loudnessRange>6.4</loudnessRange></loudnessMetadata>
  </audioProgramme>
  <audioProgramme audioProgrammeID="APR_1002" audioProgrammeName="Druga"><audioContentIDRef>ACO_1002</audioContentIDRef></audioProgramme>
  <audioContent audioContentID="ACO_1001" audioContentName="Muzyka">
   <audioObjectIDRef>AO_1001</audioObjectIDRef><audioObjectIDRef>AO_1002</audioObjectIDRef><audioObjectIDRef>AO_1003</audioObjectIDRef>
   <audioObjectIDRef>AO_1005</audioObjectIDRef><audioObjectIDRef>AO_1006</audioObjectIDRef>
  </audioContent>
  <audioContent audioContentID="ACO_1002" audioContentName="Inne"><audioObjectIDRef>AO_1002</audioObjectIDRef></audioContent>
  <audioObject audioObjectID="AO_1001" audioObjectName="Bed">
   <audioPackFormatIDRef>AP_00010003</audioPackFormatIDRef>
   <audioTrackUIDRef>ATU_00000001</audioTrackUIDRef><audioTrackUIDRef>ATU_00000002</audioTrackUIDRef>
   <audioTrackUIDRef>ATU_00000003</audioTrackUIDRef><audioTrackUIDRef>ATU_00000000</audioTrackUIDRef>
  </audioObject>
  <audioObject audioObjectID="AO_1002" audioObjectName="Lot" start="00:00:00.00000">
   <audioPackFormatIDRef>AP_00031001</audioPackFormatIDRef><audioTrackUIDRef>ATU_00000004</audioTrackUIDRef>
  </audioObject>
  <audioObject audioObjectID="AO_1003" audioObjectName="Grupa" start="00:00:01.00000">
   <gain gainUnit="dB">-6</gain>
   <audioObjectIDRef>AO_1004</audioObjectIDRef>
  </audioObject>
  <audioObject audioObjectID="AO_1004" audioObjectName="Szeroki" start="00:00:00.50000" duration="00:00:02.00000">
   <audioPackFormatIDRef>AP_00031002</audioPackFormatIDRef><audioTrackUIDRef>ATU_00000005</audioTrackUIDRef>
  </audioObject>
  <audioObject audioObjectID="AO_1005" audioObjectName="Ambisonia">
   <audioPackFormatIDRef>AP_00041001</audioPackFormatIDRef>
   <audioTrackUIDRef>ATU_00000006</audioTrackUIDRef><audioTrackUIDRef>ATU_00000007</audioTrackUIDRef>
  </audioObject>
  <audioObject audioObjectID="AO_1006" audioObjectName="Macierz">
   <audioPackFormatIDRef>AP_00021001</audioPackFormatIDRef><audioTrackUIDRef>ATU_00000008</audioTrackUIDRef>
  </audioObject>
  <audioPackFormat audioPackFormatID="AP_00041001" audioPackFormatName="FOA" typeLabel="0004" typeDefinition="HOA"><normalization>N3D</normalization></audioPackFormat>
  <audioChannelFormat audioChannelFormatID="AC_00031001" audioChannelFormatName="Lot" typeLabel="0003" typeDefinition="Objects">
   <audioBlockFormat audioBlockFormatID="AB_00031001_00000001" rtime="00:00:00.00000" duration="00:00:01.00000">
    <cartesian>1</cartesian>
    <position coordinate="X">-1.0</position><position coordinate="Y">1.0</position><position coordinate="Z">0.0</position>
    <width>0.2</width><zoneExclusion><zone minX="-1" maxX="1" minY="-1" maxY="-0.5" minZ="0" maxZ="0">tył</zone></zoneExclusion>
   </audioBlockFormat>
   <audioBlockFormat audioBlockFormatID="AB_00031001_00000002" rtime="00:00:01.00000" duration="00:00:01.00000">
    <cartesian>1</cartesian>
    <position coordinate="X">1.0</position><position coordinate="Y">-1.0</position><position coordinate="Z">1.0</position>
    <jumpPosition interpolationLength="0.25">1</jumpPosition>
   </audioBlockFormat>
  </audioChannelFormat>
  <audioChannelFormat audioChannelFormatID="AC_00031002" audioChannelFormatName="Szeroki" typeLabel="0003" typeDefinition="Objects">
   <audioBlockFormat audioBlockFormatID="AB_00031002_00000001">
    <position coordinate="azimuth">135</position><position coordinate="elevation">10</position><position coordinate="distance">0.8</position>
    <width>60</width><height>20</height><gain gainUnit="dB">-3</gain><channelLock maxDistance="0.5">1</channelLock><diffuse>0.3</diffuse>
   </audioBlockFormat>
  </audioChannelFormat>
  <audioChannelFormat audioChannelFormatID="AC_00041001" audioChannelFormatName="W" typeDefinition="HOA">
   <audioBlockFormat audioBlockFormatID="AB_00041001_00000001"><order>0</order><degree>0</degree></audioBlockFormat>
  </audioChannelFormat>
  <audioChannelFormat audioChannelFormatID="AC_00041002" audioChannelFormatName="Y" typeDefinition="HOA">
   <audioBlockFormat audioBlockFormatID="AB_00041002_00000001"><order>1</order><degree>-1</degree></audioBlockFormat>
  </audioChannelFormat>
  <audioChannelFormat audioChannelFormatID="AC_00021001" audioChannelFormatName="M" typeLabel="0002" typeDefinition="Matrix">
   <audioBlockFormat audioBlockFormatID="AB_00021001_00000001"/>
  </audioChannelFormat>
  <audioStreamFormat audioStreamFormatID="AS_00031001"><audioChannelFormatIDRef>AC_00031001</audioChannelFormatIDRef></audioStreamFormat>
  <audioTrackFormat audioTrackFormatID="AT_00031001_01"><audioStreamFormatIDRef>AS_00031001</audioStreamFormatIDRef></audioTrackFormat>
 </audioFormatExtended></format></coreMetadata>
</ebuCoreMain>
)XML";

    std::vector<bw64::ChnaEntry> handChna()
    {
        return { { 1, "ATU_00000001", "AT_00010001_01", "AP_00010003" }, { 2, "ATU_00000002", "AT_00010002_01", "AP_00010003" },
                 { 3, "ATU_00000003", "AT_00010004_01", "AP_00010003" }, { 4, "ATU_00000004", "AT_00031001_01", "AP_00031001" },
                 { 5, "ATU_00000005", "AC_00031002", "AP_00031002" },     { 6, "ATU_00000006", "AC_00041001", "AP_00041001" },
                 { 7, "ATU_00000007", "AC_00041002", "AP_00041001" },     { 8, "ATU_00000008", "AC_00021001", "AP_00021001" } };
    }
}

MTEST (M11_Xml)
{
    const auto r = xml::parse ("\xEF\xBB\xBF<?xml version=\"1.0\"?>\n<!DOCTYPE x>\n<a:root xmlns:a=\"u\" k='1 &amp; 2'>tekst &lt;&#x41;&#66;&gt;<!-- c --><b x=\"&quot;\"/>"
                               "<b><![CDATA[<surowe>]]></b><c>  ąę  </c></a:root>\n\0\0");
    CHECK (r.root != nullptr && r.error.empty());
    if (r.root == nullptr) return;
    CHECK (r.root->name == "a:root" && xml::Element::localName (r.root->name) == "root" && r.root->attr ("k") == "1 & 2");
    CHECK (r.root->text == "tekst <AB>" && r.root->childrenNamed ("b").size() == 2 && r.root->childrenNamed ("b")[0]->attr ("x") == "\"");
    CHECK (r.root->childrenNamed ("b")[1]->text == "<surowe>" && r.root->childText ("c") == "ąę");
    const auto w = xml::write (*r.root);
    const auto r2 = xml::parse (w);
    CHECK (r2.root != nullptr && r2.root->attr ("k") == "1 & 2" && r2.root->childrenNamed ("b")[1]->text == "<surowe>");
    const auto bad = xml::parse ("<a>\n<b>\n</a>");
    CHECK (bad.root == nullptr && bad.error.find ("linia 3") != std::string::npos);
    mtest::report ("XML error message: " + bad.error, 0.0);
    CHECK (xml::parse ("<a x=1/>").root == nullptr && xml::parse ("<a>&nope;</a>").root == nullptr && xml::parse ("<a/><b/>").root == nullptr);
}

MTEST (M11_Bw64RoundTrip)
{
    const double fs = 48000.0;
    std::vector<std::vector<float>> ch (3, std::vector<float> (10001));
    for (size_t i = 0; i < ch[0].size(); ++i)
    {
        ch[0][i] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / fs));
        ch[1][i] = static_cast<float> (static_cast<double> (i % 200) / 200.0 - 0.5);
        ch[2][i] = i == 5000 ? -1.0f : 0.0f;
    }
    const std::string ax = "<ebuCoreMain><x>ąę</x></ebuCoreMain>";
    const std::vector<bw64::ChnaEntry> chna { { 1, "ATU_00000001", "AT_00031001_01", "AP_00031001" }, { 3, "ATU_00000003", "AC_00031003", "AP_00031003" } };
    for (int mode = 0; mode < 4; ++mode)
    {
        bw64::WriteOptions o;
        o.bw64 = mode == 1;
        o.bits = mode == 2 ? 16 : (mode == 3 ? 32 : 24);
        const auto path = tempPath ("mateo_m11_rt.wav");
        std::string err;
        CHECK (bw64::write (path, fs, ch, ax, chna, o, err));
        bw64::Reader r;
        bw64::Info info;
        CHECK (r.open (path, info));
        CHECK (info.container == (mode == 1 ? "BW64" : "RIFF") && info.channels == 3 && info.fs == fs && info.frames == 10001 && info.bits == o.bits && info.isFloat == (mode == 3));
        CHECK (info.axml == ax && info.chna.size() == 2 && info.chna[1].track == 3 && info.chna[1].trackFormat == "AC_00031003" && info.chna[0].packFormat == "AP_00031001");
        std::vector<float> a (10001), b (10001);
        float* out[2] = { a.data(), b.data() };
        CHECK (r.read (0, 10001, { 0, 2 }, out));
        const double tol = mode == 2 ? 1.0 / 32768.0 : (mode == 3 ? 0.0 : 1.0 / 8388608.0);
        double worst = 0.0;
        for (size_t i = 0; i < a.size(); ++i) worst = std::max ({ worst, std::abs (static_cast<double> (a[i] - ch[0][i])), std::abs (static_cast<double> (b[i] - ch[2][i])) });
        CHECK (worst <= tol);
        // a range past the end: the frames there are zero
        std::vector<float> c (100, 9.0f);
        float* oc[1] = { c.data() };
        CHECK (r.read (9950, 100, { 1 }, oc));
        CHECK (std::abs (c[0] - ch[1][9950]) <= tol + 1e-7 && c[51] == 0.0f && c[99] == 0.0f);
        if (mode == 0) mtest::report ("BW64: chunks of the written file: " + [&] { std::string s; for (const auto& k : info.chunks) s += k + " "; return s; }(), 0.0);
        r.close();
        std::filesystem::remove (path);
    }
    CHECK (! bw64::readInfo (tempPath ("mateo_brak_pliku.wav")).ok);
}

MTEST (M11_TimesLabelsAndCartesian)
{
    double t = 0.0;
    CHECK (adm::parseTime ("00:01:02.50000", t) && std::abs (t - 62.5) < 1e-12);
    CHECK (adm::parseTime ("01:00:00.24000S48000", t) && std::abs (t - 3600.5) < 1e-12);
    CHECK (adm::parseTime (adm::formatTime (1234.56789), t) && std::abs (t - 1234.56789) < 1e-5);
    CHECK (! adm::parseTime ("1:2:3", t) && adm::formatTime (61.25) == "00:01:01.25000");
    double az = 0.0, el = 0.0;
    bool lfe = false;
    CHECK (adm::labelPosition ("M+030", az, el, lfe) && az == 30.0 && el == 0.0 && ! lfe);
    CHECK (adm::labelPosition ("urn:itu:bs:2051:0:speaker:U-110", az, el, lfe) && az == -110.0 && el == 30.0);
    CHECK (adm::labelPosition ("T+000", az, el, lfe) && el == 90.0 && adm::labelPosition ("LFE1", az, el, lfe) && lfe);
    // the corners of the square are the speakers at +-30 and +-110 degrees
    struct P { double x, y, z, az, el; };
    const P anchors[] = { { -1, 1, 0, 30, 0 }, { 1, 1, 0, -30, 0 }, { -1, -1, 0, 110, 0 }, { 1, -1, 0, -110, 0 }, { 0, 1, 0, 0, 0 },
                          { 0, -1, 0, 180, 0 }, { -1, 0, 0, 70, 0 }, { 0, 0, 1, 0, 90 }, { -1, 1, 1, 30, 30 } };
    double worstAnchor = 0.0;
    for (const auto& p : anchors)
    {
        double a = 0.0, e = 0.0, d = 0.0;
        adm::cartToPolar (p.x, p.y, p.z, a, e, d);
        double da = std::abs (a - p.az);
        if (p.az == 180.0) da = std::min (da, std::abs (a + 180.0));
        worstAnchor = std::max ({ worstAnchor, p.el == 90.0 ? 0.0 : da, std::abs (e - p.el) });
    }
    mtest::report ("Cartesian -> polar at the corners and edges: largest error [deg]", worstAnchor);
    CHECK (worstAnchor < 1e-9);
    // polar -> Cartesian -> polar
    double worst = 0.0;
    for (int ia = -179; ia <= 180; ia += 7)
        for (int ie = -85; ie <= 85; ie += 5)
            for (double dd : { 0.4, 1.0 })
            {
                double x = 0.0, y = 0.0, z = 0.0, a = 0.0, e = 0.0, d = 0.0;
                adm::polarToCart (ia, ie, dd, x, y, z);
                adm::cartToPolar (x, y, z, a, e, d);
                double da = std::abs (a - ia);
                da = std::min (da, 360.0 - da);
                worst = std::max ({ worst, da, std::abs (e - ie), std::abs (d - dd) * 100.0 });
            }
    mtest::report ("polar -> Cartesian -> polar: largest error (deg, or distance x 100)", worst);
    CHECK (worst < 1e-7);
}

MTEST (M11_ParseProgramme)
{
    const auto doc = adm::parse (kHandXml, handChna(), 8, 3.0);
    CHECK (doc.ok);
    if (! doc.ok) { mtest::report ("parse error: " + doc.error, 0.0); return; }
    CHECK (doc.programmes.size() == 2 && doc.programmes[0].name == "Test & Mix" && doc.programmes[0].language == "pl");
    CHECK (std::abs (doc.programmes[0].loudness + 18.5) < 1e-9 && std::abs (doc.programmes[0].truePeak + 1.2) < 1e-9 && std::abs (doc.programmes[0].range - 6.4) < 1e-9);
    CHECK (doc.channels.size() == 8);       // 3 bed + Lot + Szeroki + 2 HOA + Matrix (the silent ATU is skipped)
    CHECK (doc.speakersCount == 3 && doc.objectsCount == 2 && doc.hoaCount == 2 && doc.unsupportedCount == 1);
    const auto& l = doc.channels[0];
    CHECK (l.type == adm::Type::DirectSpeakers && l.commonDefinition && l.blocks[0].speakerLabel == "M+030" && l.blocks[0].az == 30.0 && l.track == 0);
    CHECK (doc.channels[2].blocks[0].lfe && doc.channels[2].channelName == "LowFrequencyEffects");
    const auto& lot = doc.channels[3];
    CHECK (lot.type == adm::Type::Objects && lot.blocks.size() == 2 && lot.blocks[0].cartesian);
    CHECK (std::abs (lot.blocks[0].az - 30.0) < 1e-9 && std::abs (lot.blocks[0].el) < 1e-9 && std::abs (lot.blocks[0].width - 36.0) < 1e-9);
    CHECK (std::abs (lot.blocks[1].az + 110.0) < 1e-9 && std::abs (lot.blocks[1].el - 30.0) < 1e-9 && lot.blocks[1].jump && std::abs (lot.blocks[1].interpolation - 0.25) < 1e-12);
    CHECK (lot.blocks[0].zoneExclusion && lot.note.find ("wykluczenie stref") != std::string::npos);
    const auto& wide = doc.channels[4];
    CHECK (wide.objectName == "Szeroki" && std::abs (wide.objectGain - std::pow (10.0, -6.0 / 20.0)) < 1e-12);
    CHECK (std::abs (wide.objectStart - 1.5) < 1e-12 && std::abs (wide.objectEnd - 3.5) < 1e-12 && std::abs (wide.blocks[0].start - 1.5) < 1e-12);
    CHECK (wide.blocks[0].az == 135.0 && wide.blocks[0].width == 60.0 && wide.blocks[0].height == 20.0 && wide.blocks[0].channelLock && wide.blocks[0].maxDistance == 0.5);
    CHECK (std::abs (wide.blocks[0].gain - std::pow (10.0, -3.0 / 20.0)) < 1e-12 && wide.blocks[0].diffuse == 0.3 && wide.note.find ("diffuse") != std::string::npos);
    CHECK (doc.channels[5].type == adm::Type::HOA && doc.channels[6].blocks[0].order == 1 && doc.channels[6].blocks[0].degree == -1 && doc.channels[6].blocks[0].normalization == "N3D");
    CHECK (! doc.channels[7].playable && doc.channels[7].type == adm::Type::Matrix);
    mtest::report ("Matrix channel: " + doc.channels[7].note, 0.0);
    // the second programme: only the object "Lot"
    const auto d2 = adm::parse (kHandXml, handChna(), 8, 3.0, 1);
    CHECK (d2.ok && d2.programme == 1 && d2.channels.size() == 1 && d2.channels[0].objectName == "Lot");
    // a track missing from the file, a broken XML, no axml
    const auto d3 = adm::parse (kHandXml, handChna(), 4, 3.0);
    CHECK (d3.ok && ! d3.channels[4].playable && d3.channels[4].note.find ("brak ścieżki") != std::string::npos);
    CHECK (! adm::parse ("<ebuCoreMain><bez/></ebuCoreMain>", {}, 2, 1.0).ok && ! adm::parse ("<a>", {}, 2, 1.0).ok && ! adm::parse ("", {}, 2, 1.0).ok);
}

MTEST (M11_WriteAndReadBack)
{
    std::vector<adm::WriteItem> items (4);
    items[0].name = "L"; items[0].type = adm::Type::DirectSpeakers; items[0].speakerLabel = "M+030";
    items[1].name = "LFE"; items[1].type = adm::Type::DirectSpeakers; items[1].speakerLabel = "LFE1";
    items[2].name = "Orbita";
    for (int k = 0; k < 8; ++k)
    {
        adm::Block b;
        b.start = k * 0.5; b.duration = 0.5; b.az = -180.0 + 45.0 * k; b.el = 10.0; b.width = k * 5.0; b.gain = 0.5;
        items[2].blocks.push_back (b);
    }
    items[3].name = "Skok";
    for (int k = 0; k < 2; ++k)
    {
        adm::Block b;
        b.start = k * 2.0; b.duration = 2.0; b.az = k == 0 ? 30.0 : -110.0; b.el = k == 0 ? 0.0 : 45.0; b.jump = true; b.interpolation = 0.05; b.channelLock = k == 1;
        items[3].blocks.push_back (b);
    }
    std::vector<bw64::ChnaEntry> chna;
    const auto x = adm::writeXml ("Scena Mateo", items, 4.0, chna);
    CHECK (chna.size() == 4 && chna[2].track == 3);
    std::vector<std::vector<float>> ch (4, std::vector<float> (4 * 48000, 0.0f));
    const auto path = tempPath ("mateo_m11_adm.wav");
    std::string err;
    CHECK (bw64::write (path, 48000.0, ch, x, chna, {}, err));
    const auto info = bw64::readInfo (path);
    CHECK (info.ok && info.channels == 4 && info.chna.size() == 4);
    const auto doc = adm::parse (info.axml, info.chna, info.channels, info.seconds());
    CHECK (doc.ok && doc.programmes.size() == 1 && doc.programmes[0].name == "Scena Mateo" && doc.speakersCount == 2 && doc.objectsCount == 2);
    if (! doc.ok) return;
    CHECK (doc.channels[0].type == adm::Type::DirectSpeakers && doc.channels[0].blocks[0].speakerLabel == "M+030" && doc.channels[0].blocks[0].az == 30.0);
    CHECK (doc.channels[1].blocks[0].lfe);
    const auto& o = doc.channels[2];
    bool same = o.blocks.size() == 8;
    for (size_t k = 0; same && k < 8; ++k)
        same = std::abs (o.blocks[k].start - k * 0.5) < 1e-9 && std::abs (o.blocks[k].az - (-180.0 + 45.0 * k)) < 1e-9 && o.blocks[k].width == k * 5.0 && o.blocks[k].gain == 0.5;
    CHECK (same && o.track == 2);
    CHECK (doc.channels[3].blocks[1].jump && std::abs (doc.channels[3].blocks[1].interpolation - 0.05) < 1e-12 && doc.channels[3].blocks[1].channelLock && doc.channels[3].blocks[1].el == 45.0);
    std::filesystem::remove (path);
}

MTEST (M11_PannerPowerAndDirection)
{
    for (const char* id : { "4.0", "5.1", "7.1", "5.1.4", "7.1.4", "9.1.6" })
    {
        const auto& lay = *ambi::findLayout (id);
        obj::LayoutPanner p;
        std::string err;
        CHECK (p.build (lay, err));
        double worstPower = 0.0, sumErr = 0.0, maxErr = 0.0, sumRe = 0.0, lfe = 0.0;
        int n = 0;
        const auto test = ambi::fibonacciSphere (800);
        double g[obj::kMaxOutputs];
        for (const auto& d : test)
        {
            double az = 0.0, el = 0.0;
            ambi::angles (d, az, el);
            if (el < 0.0) continue;
            p.point (d, g);
            double e = 0.0;
            for (int c = 0; c < lay.channels(); ++c) e += g[c] * g[c];
            worstPower = std::max (worstPower, std::abs (e - 1.0));
            if (p.lfeOutput() >= 0) lfe = std::max (lfe, std::abs (g[p.lfeOutput()]));
            double len = 0.0;
            const auto v = energyVector (lay, g, len);
            const double er = angleBetween (v, d);
            sumErr += er; maxErr = std::max (maxErr, er); sumRe += len; ++n;
        }
        mtest::report (std::string ("VBAP ") + id + ": power error, mean / largest direction error of rE [deg] (upper hemisphere), mean |rE|", worstPower);
        mtest::report ("", sumErr / n);
        mtest::report ("", maxErr);
        mtest::report ("", sumRe / n);
        CHECK (worstPower < 1e-9 && lfe == 0.0);
        // a source at a speaker plays from it alone
        double worstAt = 0.0;
        for (int c = 0; c < lay.channels(); ++c)
        {
            const auto& s = lay.speakers[static_cast<size_t> (c)];
            if (s.lfe) continue;
            p.point (ambi::direction (s.az, s.el), g);
            worstAt = std::max (worstAt, 1.0 - g[c]);
        }
        CHECK (worstAt < 1e-6);
        // small moves, small changes
        double jump = 0.0;
        for (double az = -180.0; az < 180.0; az += 0.5)
        {
            double g1[obj::kMaxOutputs], g2[obj::kMaxOutputs];
            p.point (ambi::direction (az, 20.0), g1);
            p.point (ambi::direction (az + 0.5, 20.0), g2);
            for (int c = 0; c < lay.channels(); ++c) jump = std::max (jump, std::abs (g1[c] - g2[c]));
        }
        CHECK (jump < 0.06);
    }
    obj::LayoutPanner two;
    std::string err;
    CHECK (! two.build (*ambi::findLayout ("2.0"), err) && err.find ("Ambisonics") != std::string::npos);
}

MTEST (M11_ExtentLockAndDirect)
{
    const auto& lay = *ambi::findLayout ("7.1.4");
    obj::LayoutPanner p;
    std::string err;
    CHECK (p.build (lay, err));
    double g[obj::kMaxOutputs], pt[obj::kMaxOutputs];
    p.extent (30.0, 0.0, 0.0, 0.0, g);
    p.point (ambi::direction (30.0, 0.0), pt);
    double diff = 0.0;
    for (int c = 0; c < 12; ++c) diff = std::max (diff, std::abs (g[c] - pt[c]));
    CHECK (diff < 1e-12);
    // wider: still unit power, more speakers sound, a shorter energy vector
    double lastLen = 2.0;
    int lastCount = 0;
    bool monotonic = true, power = true;
    for (double w : { 0.0, 30.0, 90.0, 180.0, 360.0 })
    {
        p.extent (0.0, 0.0, w, w * 0.5, g);
        double e = 0.0;
        int count = 0;
        for (int c = 0; c < 12; ++c) { e += g[c] * g[c]; if (g[c] * g[c] > 0.01) ++count; }
        double len = 0.0;
        energyVector (lay, g, len);
        power = power && std::abs (e - 1.0) < 1e-9;
        monotonic = monotonic && len <= lastLen + 1e-9 && count >= lastCount;
        lastLen = len;
        lastCount = count;
        mtest::report ("extent width " + std::to_string (static_cast<int> (w)) + " deg: speakers above -20 dB, |rE|", count);
        mtest::report ("", len);
    }
    CHECK (power && monotonic && lastCount == 11);
    // channelLock: the nearest speaker; too far away with maxDistance: no lock
    double la = 0.0, le = 0.0;
    CHECK (p.lock (40.0, 5.0, -1.0, la, le) && la == lay.speakers[0].az && le == 0.0);
    CHECK (! p.lock (60.0, 0.0, 0.2, la, le));
    // DirectSpeakers: the speaker within 1 degree, the LFE, otherwise panned
    CHECK (p.directSpeaker (30.0, 0.0, false) == 0 && p.directSpeaker (0.0, 0.0, true) == 3 && p.directSpeaker (60.0, 0.0, false) == -1);
    // the encoder: a point equals the harmonics, extent keeps the energy, everything becomes W
    double y[16], s[16];
    obj::encode (50.0, 20.0, 0.0, 0.0, y);
    ambi::sh (3, 50.0, 20.0, ambi::Norm::SN3D, s);
    double d2 = 0.0;
    for (int k = 0; k < 16; ++k) d2 = std::max (d2, std::abs (y[k] - s[k]));
    CHECK (d2 < 1e-12);
    auto energy = [] (const double* v) { double e = 0.0; for (int k = 0; k < 16; ++k) e += (2.0 * ambi::orderOf (k) + 1.0) * v[k] * v[k]; return e; };
    obj::encode (50.0, 20.0, 90.0, 40.0, y);
    CHECK (std::abs (energy (y) - energy (s)) < 1e-9);
    obj::encode (0.0, 0.0, 360.0, 180.0, y);
    double rest = 0.0;
    for (int k = 1; k < 16; ++k) rest = std::max (rest, std::abs (y[k]));
    mtest::report ("encoder, extent over the whole sphere: largest non-W harmonic / W", rest / std::abs (y[0]));
    CHECK (rest / std::abs (y[0]) < 0.02);
}

MTEST (M11_PlanAndRender)
{
    // an object: L (30 deg) for 1 s, then a ramp over the next second to P (-30); then a jump to C
    std::vector<adm::WriteItem> items (2);
    items[0].name = "LFE"; items[0].type = adm::Type::DirectSpeakers; items[0].speakerLabel = "LFE1";
    items[1].name = "Ruch";
    adm::Block a, b, c;
    a.start = 0.0; a.duration = 1.0; a.az = 30.0;
    b.start = 1.0; b.duration = 1.0; b.az = -30.0;
    c.start = 2.0; c.duration = 1.0; c.az = 0.0; c.jump = true; c.interpolation = 0.0;
    items[1].blocks = { a, b, c };
    std::vector<bw64::ChnaEntry> chna;
    const auto doc = adm::parse (adm::writeXml ("Test", items, 3.0, chna), chna, 2, 3.0);
    CHECK (doc.ok && doc.channels.size() == 2 && doc.channels[0].blocks[0].lfe && doc.channels[1].objectName == "Ruch");
    const auto& lay = *ambi::findLayout ("5.1");
    obj::LayoutPanner p;
    std::string err;
    CHECK (p.build (lay, err));
    const double fs = 1000.0;
    const auto plan = obj::buildPlan (doc, { &p, &lay }, fs);
    CHECK (plan.items.size() == 2 && plan.tracks.size() == 2 && plan.outputs == 6 && ! plan.ambisonic);
    obj::Renderer r;
    r.prepare (static_cast<int> (plan.items.size()));
    std::vector<float> one (3000, 1.0f), lfe (3000, 0.5f);
    const float* slots[2] = { lfe.data(), one.data() };          // slot 0: the LFE (channel 0), slot 1: the object
    std::vector<std::vector<float>> out (6, std::vector<float> (3000));
    std::vector<float*> op;
    for (auto& o : out) op.push_back (o.data());
    std::vector<std::atomic<uint8_t>> flags (doc.channels.size());
    gAllocs = 0;
    gCountAllocs = true;
    for (int blk = 0; blk < 30; ++blk)
    {
        float* pp[6];
        for (int k = 0; k < 6; ++k) pp[k] = op[static_cast<size_t> (k)] + blk * 100;
        const float* sp[2] = { slots[0] + blk * 100, slots[1] + blk * 100 };
        r.render (plan, sp, blk * 100, 100, pp, 6, flags.data(), false);
    }
    gCountAllocs = false;
    CHECK (gAllocs.load() == 0);
    // L until 1 s, half way at 1.5 s, P at 2 s, C at once after 2 s; the LFE straight to the LFE
    CHECK (std::abs (out[0][500] - 1.0f) < 1e-6 && std::abs (out[1][500]) < 1e-6);
    CHECK (std::abs (out[0][1500] - 0.5f) < 2e-3 && std::abs (out[1][1500] - 0.5f) < 2e-3);
    CHECK (std::abs (out[1][1999] - 1.0f) < 2e-3 && std::abs (out[2][2000] - 1.0f) < 1e-6 && std::abs (out[1][2000]) < 1e-6);
    CHECK (std::abs (out[3][100] - 0.5f) < 1e-7 && out[3][2900] == 0.5f);
    // mute and solo
    float* pp[6];
    for (int k = 0; k < 6; ++k) pp[k] = op[static_cast<size_t> (k)];
    flags[0] = obj::Renderer::kMute;
    r.render (plan, slots, 500, 100, pp, 6, flags.data(), false);
    CHECK (out[3][0] == 0.0f && std::abs (out[0][0] - 1.0f) < 1e-6);
    flags[0] = obj::Renderer::kSolo;
    r.render (plan, slots, 600, 100, pp, 6, flags.data(), true);
    CHECK (out[3][0] == 0.5f && out[0][0] == 0.0f);
    flags[0] = 0;
    // a jump back (seek): the right gains again
    r.render (plan, slots, 1500, 1, pp, 6, flags.data(), false);
    CHECK (std::abs (out[0][0] - 0.5f) < 2e-3);
    r.render (plan, slots, 100, 1, pp, 6, flags.data(), false);
    CHECK (std::abs (out[0][0] - 1.0f) < 1e-6);
    // the Ambisonics target: W of the object = 1, the LFE into W
    const auto amb = obj::buildPlan (doc, {}, fs);
    CHECK (amb.ambisonic && amb.outputs == 16);
    std::vector<std::vector<float>> ao (16, std::vector<float> (10));
    float* ap[16];
    for (int k = 0; k < 16; ++k) ap[k] = ao[static_cast<size_t> (k)].data();
    obj::Renderer ra;
    ra.prepare (2);
    ra.render (amb, slots, 500, 10, ap, 16, flags.data(), false);
    double y[16];
    ambi::sh (3, 30.0, 0.0, ambi::Norm::SN3D, y);
    CHECK (std::abs (ao[0][0] - 1.5f) < 1e-6 && std::abs (ao[1][0] - static_cast<float> (y[1])) < 1e-6 && std::abs (ao[3][0] - static_cast<float> (y[3])) < 1e-6);
}

MTEST (M11_StreamTracks)
{
    const double fileFs = 44100.0;
    const int frames = 44100 * 3;
    std::vector<std::vector<float>> ch (3, std::vector<float> (static_cast<size_t> (frames)));
    std::mt19937 g (11);
    std::uniform_real_distribution<float> u (-0.5f, 0.5f);
    for (int i = 0; i < frames; ++i)
    {
        ch[0][static_cast<size_t> (i)] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 440.0 * i / fileFs));
        ch[1][static_cast<size_t> (i)] = u (g);
        ch[2][static_cast<size_t> (i)] = static_cast<float> (i) / static_cast<float> (frames);
    }
    const auto path = tempPath ("mateo_m11_stream.wav");
    std::string err;
    bw64::WriteOptions wo;
    wo.bits = 32;
    CHECK (bw64::write (path, fileFs, ch, "", {}, wo, err));
    auto collect = [] (obj::TrackStreamer& s, int slots, int64_t want, std::vector<std::vector<float>>& got, std::vector<int64_t>* positions = nullptr)
    {
        got.assign (static_cast<size_t> (slots), {});
        std::vector<std::vector<float>> buf (static_cast<size_t> (slots), std::vector<float> (512));
        std::vector<float*> bp;
        for (auto& b : buf) bp.push_back (b.data());
        const auto t0 = std::chrono::steady_clock::now();
        while (static_cast<int64_t> (got[0].size()) < want && std::chrono::steady_clock::now() - t0 < std::chrono::seconds (20))
        {
            int n = 0;
            const auto p = s.pull (bp.data(), slots, 512, n);
            if (p < 0 || n == 0) { std::this_thread::sleep_for (std::chrono::milliseconds (1)); continue; }
            if (positions != nullptr) positions->push_back (p);
            for (int k = 0; k < slots; ++k) got[static_cast<size_t> (k)].insert (got[static_cast<size_t> (k)].end(), buf[static_cast<size_t> (k)].begin(), buf[static_cast<size_t> (k)].begin() + n);
        }
    };
    // the file rate: the samples as they are
    {
        obj::TrackStreamer s;
        CHECK (s.open (path, { 2, 0 }, fileFs, err) && s.length() == frames);
        std::vector<std::vector<float>> got;
        collect (s, 2, frames, got);
        bool exact = got[0].size() >= static_cast<size_t> (frames);
        for (int i = 0; exact && i < frames; ++i) exact = got[0][static_cast<size_t> (i)] == ch[2][static_cast<size_t> (i)] && got[1][static_cast<size_t> (i)] == ch[0][static_cast<size_t> (i)];
        CHECK (exact);
        int n = 0;
        float* bp[2] = { got[0].data(), got[1].data() };
        CHECK (s.pull (bp, 2, 16, n) < 0 && s.finished());
        // a seek: the first frames come from there
        s.seek (100000);
        std::vector<std::vector<float>> after;
        collect (s, 2, 1000, after);
        CHECK (after[0].size() >= 1000 && after[0][0] == ch[2][100000] && after[0][999] == ch[2][100999]);
        s.close();
    }
    // 44.1 -> 48 kHz: the same as the offline converter of M2
    {
        obj::TrackStreamer s;
        CHECK (s.open (path, { 1 }, 48000.0, err) && s.length() == 144000);
        std::vector<std::vector<float>> got;
        collect (s, 1, 144000, got);
        dsp::SincResampler rs (fileFs, 48000.0);
        const auto ref = rs.process (ch[1].data(), frames);
        double worst = 0.0;
        const size_t n = std::min ({ ref.size(), got[0].size(), static_cast<size_t> (143000) });
        for (size_t i = 0; i < n; ++i) worst = std::max (worst, std::abs (static_cast<double> (ref[i] - got[0][i])));
        mtest::report ("streamed 44.1 -> 48 kHz against the offline converter: largest difference", worst);
        CHECK (n > 140000 && worst < 1e-5);
        s.close();
    }
    // a loop from 1 s to 2 s: positions wrap, the audio after the jump is the loop start
    {
        obj::TrackStreamer s;
        CHECK (s.open (path, { 2 }, fileFs, err));
        s.setLoop (true, 44100, 88200);
        s.seek (80000);
        std::vector<std::vector<float>> got;
        std::vector<int64_t> pos;
        collect (s, 1, 30000, got, &pos);
        CHECK (got[0].size() >= 30000 && got[0][0] == ch[2][80000] && got[0][8200] == ch[2][44100] && got[0][8199] == ch[2][88199]);
        bool wrapped = false;
        for (size_t k = 1; k < pos.size(); ++k) if (pos[k] < pos[k - 1]) wrapped = wrapped || pos[k] == 44100;
        CHECK (wrapped);
        s.close();
    }
    std::filesystem::remove (path);
}

MTEST (M11_RenderCostOf128Objects)
{
    // the size of a full Dolby Atmos master: 118 moving objects + a 7.1.2 bed = 128 tracks; 10 s at 48 kHz,
    // rendered to Ambisonics 3rd order (16) and straight to 7.1.4 (12) at the same time, as in Standalone
    std::vector<adm::WriteItem> items;
    const char* bed[] = { "M+030", "M-030", "M+000", "LFE1", "M+090", "M-090", "M+135", "M-135", "U+030", "U-030" };
    for (const char* l : bed) { adm::WriteItem it; it.name = l; it.type = adm::Type::DirectSpeakers; it.speakerLabel = l; items.push_back (it); }
    for (int k = 0; k < 118; ++k)
    {
        adm::WriteItem it;
        it.name = "Obiekt " + std::to_string (k + 1);
        for (int b = 0; b < 100; ++b)
        {
            adm::Block bl;
            bl.start = b * 0.1;
            bl.duration = 0.1;
            bl.az = std::fmod (k * 3.0 + b * 7.0, 360.0) - 180.0;
            bl.el = (k % 5) * 10.0;
            bl.width = (k % 4) * 15.0;
            it.blocks.push_back (bl);
        }
        items.push_back (it);
    }
    std::vector<bw64::ChnaEntry> chna;
    const auto doc = adm::parse (adm::writeXml ("Pełny", items, 10.0, chna), chna, 128, 10.0);
    CHECK (doc.ok && doc.channels.size() == 128);
    const auto& lay = *ambi::findLayout ("7.1.4");
    obj::LayoutPanner p;
    std::string err;
    CHECK (p.build (lay, err));
    const auto t0 = std::chrono::steady_clock::now();
    const auto spk = obj::buildPlan (doc, { &p, &lay }, 48000.0);
    const auto amb = obj::buildPlan (doc, {}, 48000.0);
    const double planMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    std::vector<std::vector<float>> in (128, std::vector<float> (512, 0.1f)), outA (16, std::vector<float> (512)), outS (12, std::vector<float> (512));
    std::vector<const float*> ip;
    std::vector<float*> pa, ps;
    for (auto& v : in) ip.push_back (v.data());
    for (auto& v : outA) pa.push_back (v.data());
    for (auto& v : outS) ps.push_back (v.data());
    std::vector<std::atomic<uint8_t>> flags (doc.channels.size());
    obj::Renderer ra, rs;
    ra.prepare (512);
    rs.prepare (512);
    const int blocks = static_cast<int> (10.0 * 48000.0 / 512.0);
    const auto t1 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        ra.render (amb, ip.data(), static_cast<int64_t> (b) * 512, 512, pa.data(), 16, flags.data(), false);
        rs.render (spk, ip.data(), static_cast<int64_t> (b) * 512, 512, ps.data(), 12, flags.data(), false);
    }
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t1).count();
    mtest::report ("128 tracks (118 moving objects, 100 blocks each): plans built in [ms]", planMs);
    mtest::report ("   rendering to Ambisonics 3rd order + straight to 7.1.4 [% of one core]", 100.0 * ms / 10000.0);
    CHECK (ms < 10000.0);
}
