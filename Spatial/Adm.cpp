#include "Adm.h"
#include "Xml.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>

namespace mateo::adm
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    double rad (double d) { return d * kPi / 180.0; }
    double deg (double r) { return r * 180.0 / kPi; }

    double num (const std::string& s, double fallback)
    {
        const auto t = xml::trim (s);
        if (t.empty()) return fallback;
        char* end = nullptr;
        const double v = std::strtod (t.c_str(), &end);
        return end != nullptr && end != t.c_str() ? v : fallback;
    }
    bool flag (const std::string& s) { const auto t = xml::trim (s); return t == "1" || t == "true"; }

    Type typeOf (const xml::Element& e)
    {
        const auto d = e.attr ("typeDefinition");
        const auto l = e.attr ("typeLabel");
        if (d == "DirectSpeakers" || l == "0001") return Type::DirectSpeakers;
        if (d == "Matrix" || l == "0002") return Type::Matrix;
        if (d == "Objects" || l == "0003") return Type::Objects;
        if (d == "HOA" || l == "0004") return Type::HOA;
        if (d == "Binaural" || l == "0005") return Type::Binaural;
        return Type::Unknown;
    }

    std::string hex4 (int v) { char b[8]; std::snprintf (b, sizeof (b), "%04x", v & 0xFFFF); return b; }
    std::string hex8 (int v) { char b[12]; std::snprintf (b, sizeof (b), "%08x", v); return b; }
    std::string fmtNum (double v) { char b[32]; std::snprintf (b, sizeof (b), "%.4f", v); std::string s (b); while (s.size() > 1 && s.back() == '0') s.pop_back(); if (! s.empty() && s.back() == '.') s.pop_back(); return s == "-0" ? "0" : s; }

    // the azimuth sectors of the unit square: the corners are the speakers at +-30 and +-110 degrees
    struct Sector { double azLow, azHigh, xLow, yLow, xHigh, yHigh; };
    const Sector kSectors[] = { { -30.0, 0.0, 1.0, 1.0, 0.0, 1.0 }, { 0.0, 30.0, 0.0, 1.0, -1.0, 1.0 }, { 30.0, 110.0, -1.0, 1.0, -1.0, -1.0 },
                                { 110.0, 250.0, -1.0, -1.0, 1.0, -1.0 }, { 250.0, 330.0, 1.0, -1.0, 1.0, 1.0 } };
    constexpr double kElTop = 30.0, kElDash = 45.0;

    // tangent law between two azimuths: 0 at azLow, 1 at azHigh
    double azToLinear (double lo, double hi, double az)
    {
        const double mid = 0.5 * (lo + hi), range = hi - mid;
        const double g = 0.5 * (1.0 + std::tan (rad (az - mid)) / std::tan (rad (range)));
        return std::atan2 (g, 1.0 - g) * 2.0 / kPi;
    }
    double linearToAz (double lo, double hi, double p)
    {
        const double mid = 0.5 * (lo + hi), range = hi - mid;
        const double t = std::tan (p * kPi / 2.0);
        const double g = t / (1.0 + t);
        return mid + deg (std::atan ((2.0 * g - 1.0) * std::tan (rad (range))));
    }
}

const char* typeName (Type t)
{
    switch (t)
    {
        case Type::DirectSpeakers: return "kanał głośnika";
        case Type::Matrix: return "Matrix";
        case Type::Objects: return "obiekt";
        case Type::HOA: return "HOA";
        case Type::Binaural: return "binauralny";
        default: return "nieznany";
    }
}

//==============================================================================
bool parseTime (const std::string& s0, double& seconds)
{
    const auto s = xml::trim (s0);
    int h = 0, m = 0;
    if (s.size() < 8 || s[2] != ':' || s[5] != ':') return false;
    h = std::atoi (s.substr (0, 2).c_str());
    m = std::atoi (s.substr (3, 2).c_str());
    const auto rest = s.substr (6);
    const auto sp = rest.find ('S');
    double sec = 0.0;
    if (sp != std::string::npos)
    {
        // hh:mm:ss.nnnnnSddddd: a fraction in samples of the given rate
        const auto dot = rest.find ('.');
        if (dot == std::string::npos || dot > sp) return false;
        const double whole = std::atof (rest.substr (0, dot).c_str());
        const double n = std::atof (rest.substr (dot + 1, sp - dot - 1).c_str());
        const double d = std::atof (rest.substr (sp + 1).c_str());
        if (d <= 0.0) return false;
        sec = whole + n / d;
    }
    else sec = std::atof (rest.c_str());
    if (h < 0 || m < 0 || m > 59 || sec < 0.0) return false;
    seconds = h * 3600.0 + m * 60.0 + sec;
    return true;
}

std::string formatTime (double seconds)
{
    seconds = std::max (0.0, seconds);
    const int h = static_cast<int> (seconds / 3600.0);
    const int m = static_cast<int> ((seconds - h * 3600.0) / 60.0);
    double s = seconds - h * 3600.0 - m * 60.0;
    char b[40];
    std::snprintf (b, sizeof (b), "%02d:%02d:%08.5f", h, m, s);
    return b;
}

void polarToCart (double az, double el, double d, double& x, double& y, double& z)
{
    double rxy = d;
    if (std::abs (el) > kElTop)
    {
        const double elT = kElDash + (90.0 - kElDash) * (std::abs (el) - kElTop) / (90.0 - kElTop);
        z = d * (el > 0.0 ? 1.0 : -1.0);
        rxy = d * std::tan (rad (90.0 - elT));
    }
    else z = d * std::tan (rad (kElDash * el / kElTop));
    double a = std::fmod (az, 360.0);
    if (a < -30.0) a += 360.0;
    if (a >= 330.0) a -= 360.0;
    for (const auto& s : kSectors)
        if (a >= s.azLow && a <= s.azHigh)
        {
            const double p = azToLinear (s.azLow, s.azHigh, a);
            x = rxy * (s.xLow + p * (s.xHigh - s.xLow));
            y = rxy * (s.yLow + p * (s.yHigh - s.yLow));
            if (std::abs (x) < 1e-12) x = 0.0;
            if (std::abs (y) < 1e-12) y = 0.0;
            return;
        }
    x = 0.0;
    y = rxy;
}

void cartToPolar (double x, double y, double z, double& az, double& el, double& d)
{
    const double rxy = std::max (std::abs (x), std::abs (y));
    if (rxy < 1e-9)
    {
        az = 0.0;
        el = std::abs (z) < 1e-9 ? 0.0 : (z > 0.0 ? 90.0 : -90.0);
        d = std::abs (z);
        return;
    }
    const double qx = x / rxy, qy = y / rxy;               // on the square
    double g = deg (std::atan2 (-qx, qy));                  // geometric angle: the corners at -45, 0, 45, 135, -135
    if (g < -45.0) g += 360.0;
    struct C { double lo, hi; const Sector* s; };
    const C cs[] = { { -45.0, 0.0, &kSectors[0] }, { 0.0, 45.0, &kSectors[1] }, { 45.0, 135.0, &kSectors[2] }, { 135.0, 225.0, &kSectors[3] }, { 225.0, 315.0, &kSectors[4] } };
    az = 0.0;
    for (const auto& c : cs)
        if (g >= c.lo && g <= c.hi)
        {
            const auto& s = *c.s;
            const double len = std::hypot (s.xHigh - s.xLow, s.yHigh - s.yLow);
            const double p = std::clamp (std::hypot (qx - s.xLow, qy - s.yLow) / len, 0.0, 1.0);
            az = linearToAz (s.azLow, s.azHigh, p);
            break;
        }
    if (az > 180.0) az -= 360.0;
    const double elT = deg (std::atan (z / rxy));
    if (std::abs (elT) > kElDash)
    {
        el = (elT > 0.0 ? 1.0 : -1.0) * (kElTop + (90.0 - kElTop) * (std::abs (elT) - kElDash) / (90.0 - kElDash));
        d = std::abs (z);
    }
    else
    {
        el = kElTop * elT / kElDash;
        d = rxy;
    }
}

bool labelPosition (const std::string& label0, double& az, double& el, bool& lfe)
{
    auto label = xml::trim (label0);
    const auto c = label.rfind (':');
    if (c != std::string::npos) label = label.substr (c + 1);
    lfe = false;
    if (label.rfind ("LFE", 0) == 0) { lfe = true; az = 0.0; el = -30.0; return true; }
    if (label.size() < 5 || (label[1] != '+' && label[1] != '-')) return false;
    switch (label[0])
    {
        case 'M': el = 0.0; break;
        case 'U': el = 30.0; break;
        case 'T': el = 90.0; break;
        case 'B': el = -30.0; break;
        default: return false;
    }
    char* end = nullptr;
    const double a = std::strtod (label.c_str() + 2, &end);
    if (end == label.c_str() + 2) return false;
    az = label[1] == '-' ? -a : a;
    if (label == "U+045" || label == "U-045") el = 30.0;
    return true;
}

bool commonChannel (const std::string& id, std::string& name, std::string& label)
{
    // ITU-R BS.2094-1, common definitions for channel-based (DirectSpeakers) audio (a selection)
    static const std::map<std::string, std::pair<const char*, const char*>> table {
        { "AC_00010001", { "FrontLeft", "M+030" } },          { "AC_00010002", { "FrontRight", "M-030" } },
        { "AC_00010003", { "FrontCentre", "M+000" } },        { "AC_00010004", { "LowFrequencyEffects", "LFE" } },
        { "AC_00010005", { "SurroundLeft", "M+110" } },       { "AC_00010006", { "SurroundRight", "M-110" } },
        { "AC_00010007", { "FrontLeftOfCentre", "M+022" } },  { "AC_00010008", { "FrontRightOfCentre", "M-022" } },
        { "AC_00010009", { "BackCentre", "M+180" } },         { "AC_0001000a", { "SideLeft", "M+090" } },
        { "AC_0001000b", { "SideRight", "M-090" } },          { "AC_0001000c", { "TopCentre", "T+000" } },
        { "AC_0001000d", { "FrontLeftHeight", "U+030" } },    { "AC_0001000e", { "FrontCentreHeight", "U+000" } },
        { "AC_0001000f", { "FrontRightHeight", "U-030" } },   { "AC_00010010", { "BackLeftHeight", "U+110" } },
        { "AC_00010011", { "BackCentreHeight", "U+180" } },   { "AC_00010012", { "BackRightHeight", "U-110" } } };
    std::string key = id;
    std::transform (key.begin() + std::min<size_t> (3, key.size()), key.end(), key.begin() + std::min<size_t> (3, key.size()), [] (unsigned char ch) { return static_cast<char> (std::tolower (ch)); });
    const auto it = table.find (key);
    if (it == table.end()) return false;
    name = it->second.first;
    label = it->second.second;
    return true;
}

//==============================================================================
Document parse (const std::string& axml, const std::vector<bw64::ChnaEntry>& chna, int fileTracks, double fileSeconds, int programmeIndex)
{
    Document doc;
    doc.seconds = fileSeconds;
    if (axml.empty()) { doc.error = "Plik nie ma bloku axml (to nie jest ADM BWF)."; return doc; }
    const auto pr = xml::parse (axml);
    if (pr.root == nullptr) { doc.error = "Błąd XML w axml: " + pr.error; return doc; }
    std::vector<const xml::Element*> afe;
    pr.root->findAll ("audioFormatExtended", afe);
    if (afe.empty()) { doc.error = "W axml nie ma audioFormatExtended."; return doc; }
    std::map<std::string, const xml::Element*> programmes, contents, objects, packs, channelsById, streams, trackFormats, trackUids;
    std::vector<const xml::Element*> programmeOrder, objectOrder;
    for (const auto* root : afe)
        for (const auto& c : root->children)
        {
            const auto n = xml::Element::localName (c->name);
            if (n == "audioProgramme") { programmes[c->attr ("audioProgrammeID")] = c.get(); programmeOrder.push_back (c.get()); }
            else if (n == "audioContent") contents[c->attr ("audioContentID")] = c.get();
            else if (n == "audioObject") { objects[c->attr ("audioObjectID")] = c.get(); objectOrder.push_back (c.get()); }
            else if (n == "audioPackFormat") packs[c->attr ("audioPackFormatID")] = c.get();
            else if (n == "audioChannelFormat") channelsById[c->attr ("audioChannelFormatID")] = c.get();
            else if (n == "audioStreamFormat") streams[c->attr ("audioStreamFormatID")] = c.get();
            else if (n == "audioTrackFormat") trackFormats[c->attr ("audioTrackFormatID")] = c.get();
            else if (n == "audioTrackUID") trackUids[c->attr ("UID")] = c.get();
        }
    std::map<std::string, bw64::ChnaEntry> byUid;
    for (const auto& e : chna) byUid[e.trackUid] = e;
    for (const auto* p : programmeOrder)
    {
        Programme g;
        g.id = p->attr ("audioProgrammeID");
        g.name = p->attr ("audioProgrammeName");
        g.language = p->attr ("audioProgrammeLanguage");
        if (const auto* lm = p->child ("loudnessMetadata"))
        {
            g.loudness = num (lm->childText ("integratedLoudness"), NAN);
            g.truePeak = num (lm->childText ("maxTruePeak"), NAN);
            g.range = num (lm->childText ("loudnessRange"), NAN);
        }
        for (const auto* r : p->childrenNamed ("audioContentIDRef"))
        {
            const auto it = contents.find (xml::trim (r->text));
            g.contentNames.push_back (it != contents.end() ? it->second->attr ("audioContentName", xml::trim (r->text)) : xml::trim (r->text));
        }
        doc.programmes.push_back (g);
    }
    // the objects that play
    std::vector<const xml::Element*> top;
    if (! programmeOrder.empty())
    {
        doc.programme = std::clamp (programmeIndex, 0, static_cast<int> (programmeOrder.size()) - 1);
        for (const auto* r : programmeOrder[static_cast<size_t> (doc.programme)]->childrenNamed ("audioContentIDRef"))
        {
            const auto it = contents.find (xml::trim (r->text));
            if (it == contents.end()) { doc.warnings.push_back ("Brak audioContent " + xml::trim (r->text) + "."); continue; }
            for (const auto* o : it->second->childrenNamed ("audioObjectIDRef"))
            {
                const auto jt = objects.find (xml::trim (o->text));
                if (jt != objects.end()) top.push_back (jt->second);
                else doc.warnings.push_back ("Brak audioObject " + xml::trim (o->text) + ".");
            }
        }
    }
    else
    {
        std::set<std::string> nested;
        for (const auto* o : objectOrder)
            for (const auto* r : o->childrenNamed ("audioObjectIDRef")) nested.insert (xml::trim (r->text));
        for (const auto* o : objectOrder)
            if (nested.count (o->attr ("audioObjectID")) == 0) top.push_back (o);
        doc.warnings.push_back ("Brak audioProgramme: grają wszystkie obiekty najwyższego poziomu.");
    }

    std::set<int> usedTracks;
    std::function<void (const xml::Element*, double, bool, double, double, std::set<std::string>&)> walk;
    walk = [&] (const xml::Element* o, double gain, bool mute, double start, double end, std::set<std::string>& seen)
    {
        const auto oid = o->attr ("audioObjectID");
        if (! seen.insert (oid).second) { doc.warnings.push_back ("Cykl w audioObject " + oid + "."); return; }
        double os = 0.0, od = -1.0;
        if (const auto* a = o->attribute ("start")) parseTime (*a, os);
        if (const auto* a = o->attribute ("duration")) { double dd = 0.0; if (parseTime (*a, dd)) od = dd; }
        const double s = start + os;
        double e = od >= 0.0 ? s + od : end;
        if (end >= 0.0 && e >= 0.0) e = std::min (e, end);
        double g = gain;
        if (const auto* ge = o->child ("gain"))
        {
            const double v = num (ge->text, 1.0);
            g *= ge->attr ("gainUnit") == "dB" ? std::pow (10.0, v / 20.0) : v;
        }
        const bool m = mute || flag (o->childText ("mute"));
        for (const auto* r : o->childrenNamed ("audioObjectIDRef"))
        {
            const auto it = objects.find (xml::trim (r->text));
            if (it != objects.end()) walk (it->second, g, m, s, e, seen);
            else doc.warnings.push_back ("Brak audioObject " + xml::trim (r->text) + ".");
        }
        const auto packRefs = o->childrenNamed ("audioPackFormatIDRef");
        for (const auto* r : o->childrenNamed ("audioTrackUIDRef"))
        {
            const auto uid = xml::trim (r->text);
            if (uid == "ATU_00000000") continue;                    // a silent track
            Channel ch;
            ch.objectName = o->attr ("audioObjectName", oid);
            ch.objectId = oid;
            ch.trackUid = uid;
            ch.objectGain = g;
            ch.objectMute = m;
            ch.objectStart = s;
            ch.objectEnd = e;
            std::string tf, pack;
            const auto ce = byUid.find (uid);
            if (ce != byUid.end()) { ch.track = ce->second.track - 1; tf = ce->second.trackFormat; pack = ce->second.packFormat; }
            if (const auto ut = trackUids.find (uid); ut != trackUids.end())
            {
                if (tf.empty()) tf = ut->second->childText ("audioTrackFormatIDRef", ut->second->childText ("audioChannelFormatIDRef"));
                if (pack.empty()) pack = ut->second->childText ("audioPackFormatIDRef");
            }
            if (pack.empty() && ! packRefs.empty()) pack = xml::trim (packRefs.front()->text);
            ch.packId = pack;
            if (ch.track < 0 || ch.track >= fileTracks)
            {
                ch.playable = false;
                ch.note = "brak ścieżki w pliku dla " + uid;
                doc.channels.push_back (ch);
                continue;
            }
            if (! usedTracks.insert (ch.track).second) doc.warnings.push_back ("Ścieżka " + std::to_string (ch.track + 1) + " użyta więcej niż raz.");
            // track -> channel format
            std::string cf;
            if (tf.rfind ("AC_", 0) == 0) cf = tf;
            else if (tf.rfind ("AT_", 0) == 0)
            {
                if (const auto t = trackFormats.find (tf); t != trackFormats.end())
                {
                    const auto sid = t->second->childText ("audioStreamFormatIDRef");
                    if (const auto st = streams.find (sid); st != streams.end()) cf = st->second->childText ("audioChannelFormatIDRef");
                }
                if (cf.empty() && tf.size() >= 11) cf = "AC_" + tf.substr (3, 8);      // the common-definition convention
            }
            ch.channelId = cf;
            const auto cit = channelsById.find (cf);
            std::string commonName, commonLabel;
            if (cit == channelsById.end())
            {
                if (commonChannel (cf, commonName, commonLabel))
                {
                    ch.type = Type::DirectSpeakers;
                    ch.channelName = commonName;
                    ch.commonDefinition = true;
                    Block b;
                    b.speakerLabel = commonLabel;
                    labelPosition (commonLabel, b.az, b.el, b.lfe);
                    ch.blocks.push_back (b);
                }
                else
                {
                    ch.playable = false;
                    ch.note = "kanał " + (cf.empty() ? std::string ("?") : cf) + " nie jest opisany w pliku";
                }
                doc.channels.push_back (ch);
                continue;
            }
            const auto& c = *cit->second;
            ch.type = typeOf (c);
            ch.channelName = c.attr ("audioChannelFormatName", cf);
            bool lowPass = false;
            for (const auto* fq : c.childrenNamed ("frequency"))
                if (fq->attr ("typeDefinition") == "lowPass" && num (fq->text, 1e9) <= 200.0) lowPass = true;
            std::string packNorm = "SN3D";
            if (const auto pk = packs.find (pack); pk != packs.end() && pk->second->child ("normalization") != nullptr) packNorm = pk->second->childText ("normalization");
            std::set<std::string> notes;
            for (const auto* bf : c.childrenNamed ("audioBlockFormat"))
            {
                Block b;
                double rt = 0.0, du = -1.0;
                if (const auto* a = bf->attribute ("rtime")) parseTime (*a, rt);
                if (const auto* a = bf->attribute ("duration")) { double dd = 0.0; if (parseTime (*a, dd)) du = dd; }
                b.start = s + rt;
                b.duration = du;
                double px = 0.0, py = 1.0, pz = 0.0, paz = 0.0, pel = 0.0, pd = 1.0;
                bool hx = false, hp = false;
                for (const auto* p : bf->childrenNamed ("position"))
                {
                    if (p->attribute ("bound") != nullptr) continue;
                    const auto co = p->attr ("coordinate");
                    const double v = num (p->text, 0.0);
                    if (co == "azimuth") { paz = v; hp = true; }
                    else if (co == "elevation") { pel = v; hp = true; }
                    else if (co == "distance") pd = v;
                    else if (co == "X") { px = v; hx = true; }
                    else if (co == "Y") { py = v; hx = true; }
                    else if (co == "Z") { pz = v; hx = true; }
                }
                // X / Y / Z without azimuth / elevation count as Cartesian even when <cartesian> is missing
                b.cartesian = flag (bf->childText ("cartesian")) || (hx && ! hp && bf->child ("cartesian") == nullptr);
                if (ch.type == Type::Objects)
                {
                    if (b.cartesian)
                    {
                        b.x = px; b.y = py; b.z = pz;
                        cartToPolar (px, py, pz, b.az, b.el, b.dist);
                        b.width = std::min (360.0, num (bf->childText ("width"), 0.0) * 180.0);
                        b.height = std::min (180.0, num (bf->childText ("height"), 0.0) * 90.0);
                        b.depth = num (bf->childText ("depth"), 0.0);
                    }
                    else
                    {
                        b.az = paz; b.el = pel; b.dist = pd;
                        b.width = num (bf->childText ("width"), 0.0);
                        b.height = num (bf->childText ("height"), 0.0);
                        b.depth = num (bf->childText ("depth"), 0.0);
                    }
                    if (const auto* ge = bf->child ("gain"))
                    {
                        const double v = num (ge->text, 1.0);
                        b.gain = ge->attr ("gainUnit") == "dB" ? std::pow (10.0, v / 20.0) : v;
                    }
                    b.diffuse = std::clamp (num (bf->childText ("diffuse"), 0.0), 0.0, 1.0);
                    if (const auto* j = bf->child ("jumpPosition"); j != nullptr && flag (j->text))
                    {
                        b.jump = true;
                        b.interpolation = std::max (0.0, num (j->attr ("interpolationLength"), 0.0));
                    }
                    if (const auto* cl = bf->child ("channelLock"); cl != nullptr && flag (cl->text))
                    {
                        b.channelLock = true;
                        b.maxDistance = num (cl->attr ("maxDistance"), -1.0);
                    }
                    b.zoneExclusion = bf->child ("zoneExclusion") != nullptr;
                    b.screenRef = flag (bf->childText ("screenRef"));
                    if (const auto* dv = bf->child ("objectDivergence")) b.divergence = num (dv->text, 0.0) > 0.0;
                    if (b.zoneExclusion) notes.insert ("wykluczenie stref");
                    if (b.screenRef) notes.insert ("odniesienie do ekranu");
                    if (b.divergence) notes.insert ("rozbieżność");
                    if (b.diffuse > 0.0) notes.insert ("diffuse (grane jako bezpośredni)");
                    if (b.depth > 0.0) notes.insert ("głębokość");
                }
                else if (ch.type == Type::DirectSpeakers)
                {
                    b.speakerLabel = bf->childText ("speakerLabel");
                    bool lf = false;
                    double la = 0.0, le = 0.0;
                    const bool hasLabel = ! b.speakerLabel.empty() && labelPosition (b.speakerLabel, la, le, lf);
                    const bool hasPos = bf->child ("position") != nullptr;
                    if (b.cartesian) cartToPolar (px, py, pz, b.az, b.el, b.dist);
                    else if (hasPos) { b.az = paz; b.el = pel; b.dist = pd; }
                    else if (hasLabel) { b.az = la; b.el = le; }
                    b.lfe = lowPass || lf;
                }
                else if (ch.type == Type::HOA)
                {
                    b.order = static_cast<int> (num (bf->childText ("order"), -1.0));
                    b.degree = static_cast<int> (num (bf->childText ("degree"), 0.0));
                    b.normalization = bf->childText ("normalization", packNorm);
                }
                ch.blocks.push_back (b);
            }
            if (ch.blocks.empty()) { Block b; b.start = s; ch.blocks.push_back (b); notes.insert ("brak audioBlockFormat"); }
            std::stable_sort (ch.blocks.begin(), ch.blocks.end(), [] (const Block& a, const Block& b) { return a.start < b.start; });
            for (size_t k = 0; k < ch.blocks.size(); ++k)
            {
                auto& b = ch.blocks[k];
                if (b.duration < 0.0)
                {
                    const double next = k + 1 < ch.blocks.size() ? ch.blocks[k + 1].start : (e >= 0.0 ? e : std::max (fileSeconds, b.start));
                    b.duration = std::max (0.0, next - b.start);
                }
            }
            if (ch.type == Type::Matrix || ch.type == Type::Binaural || ch.type == Type::Unknown)
            {
                ch.playable = false;
                notes.insert (std::string ("typ ") + typeName (ch.type) + " nie jest renderowany");
            }
            if (ch.type == Type::HOA)
            {
                const auto& b = ch.blocks.front();
                if (b.order < 0 || b.order > 3 || std::abs (b.degree) > b.order) { ch.playable = false; notes.insert ("HOA rzędu " + std::to_string (b.order) + " (obsługiwane do 3.)"); }
                if (b.normalization != "SN3D" && b.normalization != "N3D" && b.normalization != "FuMa") { ch.playable = false; notes.insert ("normalizacja " + b.normalization); }
            }
            for (const auto& n : notes) ch.note += (ch.note.empty() ? "" : ", ") + n;
            doc.channels.push_back (ch);
        }
        seen.erase (oid);
    };
    for (const auto* o : top)
    {
        std::set<std::string> seen;
        walk (o, 1.0, false, 0.0, -1.0, seen);
    }
    for (const auto& c : doc.channels)
    {
        if (! c.playable) { ++doc.unsupportedCount; continue; }
        if (c.type == Type::Objects) ++doc.objectsCount;
        else if (c.type == Type::DirectSpeakers) ++doc.speakersCount;
        else if (c.type == Type::HOA) ++doc.hoaCount;
    }
    if (doc.channels.empty()) { doc.error = "Program nie ma żadnej ścieżki do odtworzenia."; return doc; }
    doc.ok = true;
    return doc;
}

//==============================================================================
std::string writeXml (const std::string& programmeName, const std::vector<WriteItem>& items, double seconds, std::vector<bw64::ChnaEntry>& chna)
{
    xml::Element root;
    root.name = "ebuCoreMain";
    root.set ("xmlns:dc", "http://purl.org/dc/elements/1.1/").set ("xmlns", "urn:ebu:metadata-schema:ebuCore_2015")
        .set ("schema", "EBU_CORE_20150310.xsd").set ("version", "1.6").set ("xml:lang", "en");
    auto& afe = root.add ("coreMetadata").add ("format").add ("audioFormatExtended");
    afe.set ("version", "ITU-R_BS.2076-2");
    auto& prog = afe.add ("audioProgramme");
    prog.set ("audioProgrammeID", "APR_1001").set ("audioProgrammeName", programmeName).set ("start", formatTime (0.0)).set ("end", formatTime (seconds));
    prog.add ("audioContentIDRef").text = "ACO_1001";
    auto& content = afe.add ("audioContent");
    content.set ("audioContentID", "ACO_1001").set ("audioContentName", programmeName);
    chna.clear();
    int nObj = 0, nSpk = 0;
    std::vector<std::pair<int, int>> speakers;      // item index, speaker number
    for (size_t k = 0; k < items.size(); ++k)
        if (items[k].type == Type::DirectSpeakers) speakers.emplace_back (static_cast<int> (k), ++nSpk);
    if (! speakers.empty()) content.add ("audioObjectIDRef").text = "AO_1001";
    for (size_t k = 0; k < items.size(); ++k)
        if (items[k].type == Type::Objects) content.add ("audioObjectIDRef").text = "AO_" + hex4 (0x1002 + nObj++);
    auto uidOf = [] (size_t k) { return "ATU_" + hex8 (static_cast<int> (k) + 1); };
    // the bed: one object, one pack of DirectSpeakers channels
    if (! speakers.empty())
    {
        auto& o = afe.add ("audioObject");
        o.set ("audioObjectID", "AO_1001").set ("audioObjectName", "Bed").set ("start", formatTime (0.0)).set ("duration", formatTime (seconds));
        o.add ("audioPackFormatIDRef").text = "AP_00011001";
        for (const auto& s : speakers) o.add ("audioTrackUIDRef").text = uidOf (static_cast<size_t> (s.first));
        auto& p = afe.add ("audioPackFormat");
        p.set ("audioPackFormatID", "AP_00011001").set ("audioPackFormatName", "Bed").set ("typeLabel", "0001").set ("typeDefinition", "DirectSpeakers");
        for (const auto& s : speakers) p.add ("audioChannelFormatIDRef").text = "AC_0001" + hex4 (0x1000 + s.second);
    }
    nObj = 0;
    for (size_t k = 0; k < items.size(); ++k)
    {
        const auto& it = items[k];
        std::string cfId, packId, base;
        if (it.type == Type::Objects)
        {
            const int idx = 0x1001 + nObj;
            base = "0003" + hex4 (idx);
            packId = "AP_" + base;
            cfId = "AC_" + base;
            auto& o = afe.add ("audioObject");
            o.set ("audioObjectID", "AO_" + hex4 (0x1002 + nObj)).set ("audioObjectName", it.name).set ("start", formatTime (0.0)).set ("duration", formatTime (seconds));
            o.add ("audioPackFormatIDRef").text = packId;
            o.add ("audioTrackUIDRef").text = uidOf (k);
            auto& p = afe.add ("audioPackFormat");
            p.set ("audioPackFormatID", packId).set ("audioPackFormatName", it.name).set ("typeLabel", "0003").set ("typeDefinition", "Objects");
            p.add ("audioChannelFormatIDRef").text = cfId;
            auto& c = afe.add ("audioChannelFormat");
            c.set ("audioChannelFormatID", cfId).set ("audioChannelFormatName", it.name).set ("typeLabel", "0003").set ("typeDefinition", "Objects");
            int bn = 0;
            for (const auto& b : it.blocks)
            {
                auto& bf = c.add ("audioBlockFormat");
                bf.set ("audioBlockFormatID", "AB_" + base + "_" + hex8 (++bn)).set ("rtime", formatTime (b.start)).set ("duration", formatTime (b.duration));
                bf.add ("position").set ("coordinate", "azimuth").text = fmtNum (b.az);
                bf.add ("position").set ("coordinate", "elevation").text = fmtNum (b.el);
                bf.add ("position").set ("coordinate", "distance").text = fmtNum (b.dist);
                if (b.width > 0.0) bf.add ("width").text = fmtNum (b.width);
                if (b.height > 0.0) bf.add ("height").text = fmtNum (b.height);
                if (b.gain != 1.0) bf.add ("gain").text = fmtNum (b.gain);
                if (b.jump)
                {
                    auto& j = bf.add ("jumpPosition");
                    j.set ("interpolationLength", fmtNum (std::max (0.0, b.interpolation)));
                    j.text = "1";
                }
                if (b.channelLock) bf.add ("channelLock").text = "1";
            }
            ++nObj;
        }
        else
        {
            int num = 0;
            for (const auto& s : speakers) if (s.first == static_cast<int> (k)) num = s.second;
            base = "0001" + hex4 (0x1000 + num);
            packId = "AP_00011001";
            cfId = "AC_" + base;
            auto& c = afe.add ("audioChannelFormat");
            c.set ("audioChannelFormatID", cfId).set ("audioChannelFormatName", it.name).set ("typeLabel", "0001").set ("typeDefinition", "DirectSpeakers");
            double az = 0.0, el = 0.0;
            bool lfe = false;
            labelPosition (it.speakerLabel, az, el, lfe);
            if (lfe) c.add ("frequency").set ("typeDefinition", "lowPass").text = "120";
            auto& bf = c.add ("audioBlockFormat");
            bf.set ("audioBlockFormatID", "AB_" + base + "_00000001");
            bf.add ("speakerLabel").text = it.speakerLabel;
            bf.add ("position").set ("coordinate", "azimuth").text = fmtNum (az);
            bf.add ("position").set ("coordinate", "elevation").text = fmtNum (el);
            bf.add ("position").set ("coordinate", "distance").text = "1";
        }
        auto& sf = afe.add ("audioStreamFormat");
        sf.set ("audioStreamFormatID", "AS_" + base).set ("audioStreamFormatName", "PCM_" + it.name).set ("formatLabel", "0001").set ("formatDefinition", "PCM");
        sf.add ("audioChannelFormatIDRef").text = cfId;
        sf.add ("audioTrackFormatIDRef").text = "AT_" + base + "_01";
        auto& tf = afe.add ("audioTrackFormat");
        tf.set ("audioTrackFormatID", "AT_" + base + "_01").set ("audioTrackFormatName", "PCM_" + it.name).set ("formatLabel", "0001").set ("formatDefinition", "PCM");
        tf.add ("audioStreamFormatIDRef").text = "AS_" + base;
        auto& u = afe.add ("audioTrackUID");
        u.set ("UID", uidOf (k));
        u.add ("audioTrackFormatIDRef").text = "AT_" + base + "_01";
        u.add ("audioPackFormatIDRef").text = packId;
        bw64::ChnaEntry e;
        e.track = static_cast<int> (k) + 1;
        e.trackUid = uidOf (k);
        e.trackFormat = "AT_" + base + "_01";
        e.packFormat = packId;
        chna.push_back (e);
    }
    return xml::write (root);
}

//==============================================================================
bool positionAt (const Channel& ch, double t, double& az, double& el, double& width, double& height, double& gain)
{
    if (! ch.playable || ch.blocks.empty() || ch.objectMute) return false;
    if (t < ch.objectStart || (ch.objectEnd >= 0.0 && t >= ch.objectEnd)) return false;
    const bool single = ch.blocks.size() == 1;
    size_t k = 0;
    if (! single)
    {
        while (k < ch.blocks.size() && ! (t >= ch.blocks[k].start && t < ch.blocks[k].start + ch.blocks[k].duration)) ++k;
        if (k == ch.blocks.size()) return false;
    }
    const auto& b = ch.blocks[k];
    az = b.az;
    el = b.el;
    width = b.width;
    height = b.height;
    gain = ch.objectGain * (ch.type == Type::Objects ? b.gain : 1.0);
    if (k > 0 && ch.type == Type::Objects)
    {
        const auto& a = ch.blocks[k - 1];
        const bool continuous = std::abs (a.start + a.duration - b.start) < 1e-9;
        const double len = b.jump ? b.interpolation : b.duration;
        if (continuous && len > 0.0)
        {
            const double f = std::clamp ((t - b.start) / len, 0.0, 1.0);
            // along the sphere: the directions mixed, then normalised
            const double ax = std::cos (rad (a.el)) * std::cos (rad (a.az)), ay = std::cos (rad (a.el)) * std::sin (rad (a.az)), az0 = std::sin (rad (a.el));
            const double bx = std::cos (rad (b.el)) * std::cos (rad (b.az)), by = std::cos (rad (b.el)) * std::sin (rad (b.az)), bz = std::sin (rad (b.el));
            double x = ax + (bx - ax) * f, y = ay + (by - ay) * f, z = az0 + (bz - az0) * f;
            const double n = std::sqrt (x * x + y * y + z * z);
            if (n > 1e-9)
            {
                x /= n; y /= n; z /= n;
                az = deg (std::atan2 (y, x));
                el = deg (std::asin (std::clamp (z, -1.0, 1.0)));
            }
            width = a.width + (b.width - a.width) * f;
            height = a.height + (b.height - a.height) * f;
            gain = ch.objectGain * (a.gain + (b.gain - a.gain) * f);
        }
    }
    return true;
}

//==============================================================================
void makeTestScene (double fs, std::vector<WriteItem>& items, std::vector<std::vector<float>>& audio)
{
    const double seconds = 16.0;
    const auto n = static_cast<size_t> (seconds * fs);
    items.clear();
    audio.clear();
    uint32_t seed = 12345;
    auto white = [&seed]
    {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<double> (seed >> 8) / 8388608.0 - 1.0;
    };
    auto pink = [&] (double rmsDb)
    {
        // Paul Kellet's filter, normalised to the RMS asked for
        std::vector<float> v (n);
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, e = 0.0;
        std::vector<double> t (n);
        for (size_t i = 0; i < n; ++i)
        {
            const double w = white();
            b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
            b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
            t[i] = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
            b6 = w * 0.115926;
            e += t[i] * t[i];
        }
        const double g = std::pow (10.0, rmsDb / 20.0) / std::sqrt (e / static_cast<double> (n));
        for (size_t i = 0; i < n; ++i) v[i] = static_cast<float> (t[i] * g);
        return v;
    };
    auto fade = [&] (std::vector<float>& v)
    {
        const auto f = static_cast<size_t> (0.5 * fs);
        for (size_t i = 0; i < f && i < n; ++i) { const auto g = static_cast<float> (static_cast<double> (i) / static_cast<double> (f)); v[i] *= g; v[n - 1 - i] *= g; }
    };
    auto add = [&] (const std::string& name, Type type, const std::string& label, std::vector<float> sig)
    {
        WriteItem it;
        it.name = name;
        it.type = type;
        it.speakerLabel = label;
        items.push_back (it);
        audio.push_back (std::move (sig));
    };
    // the bed
    auto l = pink (-32.0), r = pink (-32.0);
    fade (l);
    fade (r);
    add ("Tło L", Type::DirectSpeakers, "M+030", std::move (l));
    add ("Tło P", Type::DirectSpeakers, "M-030", std::move (r));
    {
        std::vector<float> v (n, 0.0f);
        for (size_t i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / fs, ph = std::fmod (t, 4.0);
            if (ph < 0.5) v[i] = static_cast<float> (0.125 * std::sin (2.0 * kPi * 45.0 * t) * std::sin (kPi * ph / 0.5));
        }
        add ("LFE", Type::DirectSpeakers, "LFE1", std::move (v));
    }
    // going round: pink noise pulsing 4 times a second, one turn in 8 s
    {
        auto v = pink (-18.0);
        for (size_t i = 0; i < n; ++i)
        {
            const double ph = std::fmod (static_cast<double> (i) / fs * 4.0, 1.0);
            v[i] *= static_cast<float> (ph < 0.5 ? std::min (1.0, std::min (ph, 0.5 - ph) / 0.02) : 0.0);
        }
        fade (v);
        add ("Orbita", Type::Objects, "", std::move (v));
        for (int k = 0; k < 160; ++k)
        {
            Block b;
            b.start = k * 0.1;
            b.duration = 0.1;
            b.az = std::fmod (k * 0.1 / 8.0 * 360.0 + 180.0, 360.0) - 180.0;
            b.el = 0.0;
            items.back().blocks.push_back (b);
        }
    }
    // over the head: 2 kHz ticks, front -> top -> back in 8 s and back again
    {
        std::vector<float> v (n, 0.0f);
        for (size_t i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / fs, ph = std::fmod (t, 0.25);
            v[i] = static_cast<float> (0.3 * std::sin (2.0 * kPi * 2000.0 * t) * std::exp (-ph * 40.0));
        }
        fade (v);
        add ("Przelot", Type::Objects, "", std::move (v));
        for (int k = 0; k < 160; ++k)
        {
            const double t = std::fmod (k * 0.1, 16.0), u = t < 8.0 ? t / 8.0 : (16.0 - t) / 8.0;   // 0 front .. 1 back
            Block b;
            b.start = k * 0.1;
            b.duration = 0.1;
            const double over = u * 180.0;                // 0 front, 90 top, 180 back
            b.az = over <= 90.0 ? 0.0 : 180.0;
            b.el = over <= 90.0 ? over : 180.0 - over;
            items.back().blocks.push_back (b);
        }
    }
    // jumps between the four upper corners every 2 s (bursts of noise)
    {
        std::vector<float> v (n, 0.0f);
        for (size_t i = 0; i < n; ++i)
        {
            const double ph = std::fmod (static_cast<double> (i) / fs, 0.5);
            if (ph < 0.15) v[i] = static_cast<float> (0.25 * white() * std::sin (kPi * ph / 0.15));
        }
        add ("Skoki", Type::Objects, "", std::move (v));
        const double corners[4][2] = { { 45.0, 30.0 }, { -45.0, 30.0 }, { -135.0, 30.0 }, { 135.0, 30.0 } };
        for (int k = 0; k < 8; ++k)
        {
            Block b;
            b.start = k * 2.0;
            b.duration = 2.0;
            b.az = corners[k % 4][0];
            b.el = corners[k % 4][1];
            b.jump = true;
            b.interpolation = 0.0;
            items.back().blocks.push_back (b);
        }
    }
    // a wide source at the back: 120 x 40 degrees
    {
        auto v = pink (-22.0);
        fade (v);
        add ("Szeroki", Type::Objects, "", std::move (v));
        Block b;
        b.start = 0.0;
        b.duration = seconds;
        b.az = 180.0;
        b.el = 20.0;
        b.width = 120.0;
        b.height = 40.0;
        b.gain = 0.5;
        items.back().blocks.push_back (b);
    }
}

} // namespace mateo::adm
