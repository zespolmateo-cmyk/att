// Etap M10 verification of the spatial calibration: timing of the direct sound between microphone
// points to a fraction of a sample, the position of a speaker by trilateration (exact distances, then
// with measurement and placement errors against the stated uncertainty), the ranges of
// ITU-R BS.2051 and the checks of a system (positions, pairs, surround spacing, arrival times), the
// layout as measured in the Ambisonics decoder.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Acoustic/SpatialCalibration.h"

#include <cmath>
#include <random>
#include <vector>

using namespace mateo;
using namespace mateo::acoustic;

namespace
{
    constexpr double kPi = 3.141592653589793;

    // a speaker-like impulse response: a band-limited pulse at a fractional position (40 Hz - 16 kHz),
    // a small resonance and a reflection 3.5 ms later
    std::vector<float> speakerIr (double at, int length, double fs, double reflGain = 0.3)
    {
        std::vector<float> h (static_cast<size_t> (length), 0.0f);
        auto pulse = [&] (double t0, double g)
        {
            for (int i = 0; i < length; ++i)
            {
                const double t = i - t0;
                // difference of two sincs (band-pass) under a Hann window of +-64 samples
                if (std::abs (t) > 64.0) continue;
                auto sinc = [] (double x) { return std::abs (x) < 1e-12 ? 1.0 : std::sin (kPi * x) / (kPi * x); };
                const double fc2 = 16000.0 / fs * 2.0, fc1 = 40.0 / fs * 2.0;
                const double v = fc2 * sinc (fc2 * t) - fc1 * sinc (fc1 * t);
                const double w = 0.5 + 0.5 * std::cos (kPi * t / 64.0);
                h[static_cast<size_t> (i)] += static_cast<float> (g * v * w);
            }
        };
        pulse (at, 1.0);
        pulse (at + 0.0035 * fs, reflGain);
        // a little ringing after the direct sound
        for (int i = static_cast<int> (at) + 2; i < length && i < static_cast<int> (at) + 400; ++i)
            h[static_cast<size_t> (i)] += static_cast<float> (0.02 * std::exp (-(i - at) / 80.0) * std::sin (0.21 * (i - at)));
        return h;
    }
}

MTEST (M10_DirectSoundTiming)
{
    const double fs = 48000.0;
    std::mt19937 g (10);
    std::normal_distribution<double> noise (0.0, 1e-4);
    double worst = 0.0;
    for (double shift : { 0.0, 0.37, 5.5, 12.81, -7.23, 33.06 })
    {
        auto a = speakerIr (300.0, 2400, fs);
        auto b = speakerIr (300.0 + shift, 2400, fs, 0.2);       // another point: another reflection
        for (auto& v : b) v += static_cast<float> (noise (g));
        // both recorded from the same time line start, ir[0] at sample 1000
        const double d = relativeDelaySamples (a, 1000.0, b, 1000.0, 1300.0, fs);
        worst = std::max (worst, std::abs (d - shift));
    }
    mtest::report ("direct sound delay by correlation, 6 shifts up to 33 samples: largest error [samples]", worst);
    CHECK (worst < 0.02);
    // different starts of the stored responses (as two measurements have)
    {
        auto a = speakerIr (960.0, 3000, fs);
        auto b = speakerIr (980.4, 3000, fs);                   // b[0] is 10 samples later on the time line
        const double d = relativeDelaySamples (a, 5000.0, b, 5010.0, 5960.0, fs);
        CHECK (std::abs (d - 30.4) < 0.02);
    }
    // micPoint and slot names
    CHECK (micPoint (0, 0.25).x == 0.0 && micPoint (1, 0.25).y == 0.25 && micPoint (2, 0.25).x == 0.25 && micPoint (3, 0.25).z == 0.25);
    CHECK (std::string (slotName (2)) == "DO PRZODU");
}

MTEST (M10_Trilateration)
{
    const double d = 0.25;
    // a 7.1.4 room set up a little off the recommendation
    struct True { double az, el, r; };
    const True spk[] = { { 28.0, 2.0, 2.45 }, { -31.0, -1.0, 2.50 }, { 0.0, 1.0, 2.40 }, { 95.0, 0.0, 2.10 }, { -88.0, 3.0, 2.20 },
                         { 140.0, 2.0, 2.60 }, { -137.0, 0.0, 2.55 }, { 42.0, 40.0, 2.30 }, { -47.0, 43.0, 2.25 }, { 128.0, 46.0, 2.35 }, { -133.0, 38.0, 2.40 } };
    double worstPos = 0.0;
    for (const auto& t : spk)
    {
        const auto s = ambi::direction (t.az, t.el);
        const ambi::Vec3 p { s.x * t.r, s.y * t.r, s.z * t.r };
        std::array<double, kLocateSlots> r {};
        for (int k = 0; k < kLocateSlots; ++k)
        {
            const auto m = micPoint (k, d);
            r[static_cast<size_t> (k)] = std::sqrt ((p.x - m.x) * (p.x - m.x) + (p.y - m.y) * (p.y - m.y) + (p.z - m.z) * (p.z - m.z));
        }
        const auto L = locateSpeaker (r, d);
        CHECK (L.ok);
        worstPos = std::max (worstPos, std::sqrt (std::pow (L.position.x - p.x, 2) + std::pow (L.position.y - p.y, 2) + std::pow (L.position.z - p.z, 2)));
        CHECK (std::abs (L.az - t.az) < 1e-6 && std::abs (L.el - t.el) < 1e-6 && std::abs (L.distanceM - t.r) < 1e-9 && L.residualMm < 1e-6);
    }
    mtest::report ("trilateration, exact distances, 11 speakers: largest position error [m]", worstPos);
    CHECK (worstPos < 1e-9);

    // errors: the time of flight +-0.2 mm (a hundredth of a sample is 0.07 mm), the microphone placed
    // +-2 mm off each point; the direction error against the uncertainty the result states
    std::mt19937 g (2026);
    std::normal_distribution<double> place (0.0, 0.002), timing (0.0, 0.0002);
    int within = 0, trials = 0;
    double sumErr = 0.0, sumUnc = 0.0, worstErr = 0.0, worstDist = 0.0;
    for (int trial = 0; trial < 200; ++trial)
    {
        const auto& t = spk[static_cast<size_t> (trial % 11)];
        const auto s = ambi::direction (t.az, t.el);
        const ambi::Vec3 p { s.x * t.r, s.y * t.r, s.z * t.r };
        std::array<double, kLocateSlots> r {};
        for (int k = 0; k < kLocateSlots; ++k)
        {
            auto m = micPoint (k, d);
            if (k > 0) { m.x += place (g); m.y += place (g); m.z += place (g); }
            r[static_cast<size_t> (k)] = std::sqrt ((p.x - m.x) * (p.x - m.x) + (p.y - m.y) * (p.y - m.y) + (p.z - m.z) * (p.z - m.z)) + timing (g);
        }
        const auto L = locateSpeaker (r, d);
        const auto e = ambi::direction (L.az, L.el);
        const double err = std::acos (std::clamp (e.x * s.x + e.y * s.y + e.z * s.z, -1.0, 1.0)) * 180.0 / kPi;
        sumErr += err;
        sumUnc += L.uncertaintyDeg;
        worstErr = std::max (worstErr, err);
        worstDist = std::max (worstDist, std::abs (L.distanceM - t.r));
        if (err <= 2.0 * L.uncertaintyDeg) ++within;
        ++trials;
    }
    mtest::report ("placement +-2 mm, timing +-0.2 mm, d = 25 cm: mean / largest direction error [deg]", sumErr / trials);
    mtest::report ("", worstErr);
    mtest::report ("   mean stated uncertainty [deg], share within 2x the stated value, largest distance error [mm]", sumUnc / trials);
    mtest::report ("", static_cast<double> (within) / trials);
    mtest::report ("", 1000.0 * worstDist);
    CHECK (sumErr / trials < 1.5 && worstErr < 5.0 && within >= 0.95 * trials && worstDist < 0.005);

    // refusals
    CHECK (! locateSpeaker ({ 2.0, 2.0, 2.0, 2.0 }, 0.02).ok);
    CHECK (! locateSpeaker ({ 2.0, -1.0, 2.0, 2.0 }, 0.25).ok);
    CHECK (! locateSpeaker ({ 0.1, 0.2, 0.2, 0.2 }, 0.25).ok);
}

MTEST (M10_RecommendedPositions)
{
    PositionRange r;
    CHECK (recommendedRange ("7.1.4", "Ltf", r) && r.azMin == 30.0 && r.azMax == 45.0 && r.elMin == 30.0 && r.elMax == 55.0 && r.azStandard && r.elStandard);
    CHECK (recommendedRange ("7.1.4", "Ptr", r) && r.azMin == 100.0 && r.azMax == 150.0);
    CHECK (recommendedRange ("5.1.4", "Ltr", r) && r.azMax == 135.0);
    CHECK (recommendedRange ("7.1", "P", r) && r.azMin == 30.0 && r.azMax == 45.0 && r.azStandard && ! r.elStandard);
    CHECK (recommendedRange ("7.1", "Lss", r) && r.azMin == 85.0 && r.azMax == 110.0);
    CHECK (recommendedRange ("7.1", "Prs", r) && r.azMin == 120.0 && r.azMax == 150.0);
    CHECK (recommendedRange ("5.1", "Ls", r) && r.azMin == 100.0 && r.azMax == 120.0 && r.elMin == 0.0 && r.elMax == 15.0 && r.elStandard);
    CHECK (recommendedRange ("2.0", "L", r) && r.azMin == 25.0 && r.azMax == 35.0 && ! r.azStandard);
    CHECK (recommendedRange ("9.1.6", "Pw", r) && r.azMin == 50.0 && r.azMax == 70.0 && ! r.azStandard);
    CHECK (! recommendedRange ("7.1.4", "LFE", r) && ! recommendedRange ("2.0", "C", r));
    CHECK (mirrorName ("Lss") == "Pss" && mirrorName ("Ptf") == "Ltf" && mirrorName ("L") == "P" && mirrorName ("C").empty() && mirrorName ("LFE").empty());

    // every nominal layout passes its own check
    for (const auto& l : ambi::layouts())
    {
        std::vector<SpeakerPlace> pl;
        for (const auto& s : l.speakers) pl.push_back ({ s.name, s.lfe, s.az, s.el, false, 0.0 });
        const auto c = checkSystem (l.id, pl);
        CHECK (c.problems == 0);
        if (c.problems != 0) mtest::report ("nominal layout fails: " + l.id, c.problems);
    }
    // a system set up badly: L too narrow, a top too low, the side pair asymmetric, the surrounds too
    // close, one speaker 0.3 ms late after the alignment
    std::vector<SpeakerPlace> bad;
    for (const auto& s : ambi::findLayout ("7.1.4")->speakers) bad.push_back ({ s.name, s.lfe, s.az, s.el, true, 0.0 });
    auto set = [&bad] (const std::string& n, double az, double el, double late = 0.0)
    {
        for (auto& p : bad) if (p.name == n) { p.az = az; p.el = el; p.arrivalAfterMs = late; }
    };
    set ("L", 22.0, 0.0);
    set ("Ltf", 40.0, 25.0);
    set ("Lss", 100.0, 0.0);
    set ("Pss", -85.0, 0.0);
    set ("Lrs", 120.0, 0.0, 0.3);
    const auto c = checkSystem ("7.1.4", bad);
    int azBad = 0, elBad = 0;
    for (const auto& s : c.speakers) { azBad += s.azOk ? 0 : 1; elBad += s.elOk ? 0 : 1; }
    bool pairBad = false, spacingBad = false;
    for (const auto& p : c.pairs) if (p.left == "L" || p.left == "Lss") pairBad = pairBad || ! p.ok;
    for (const auto& sp : c.spacings) if (sp.front == "Lss") spacingBad = ! sp.ok;
    mtest::report ("bad 7.1.4: problems found", c.problems);
    CHECK (azBad == 1 && elBad == 1 && pairBad && spacingBad && ! c.arrivalOk && std::abs (c.arrivalSpreadUs - 300.0) < 1e-9);
    for (const auto& s : c.speakers)
        if (s.name == "L") CHECK (std::abs (s.azOffBy - 8.0) < 1e-9);
        else if (s.name == "Ltf") CHECK (std::abs (s.elOffBy - 5.0) < 1e-9);
    // L, Ltf; the pairs L/P (8 deg), Ltf/Ptf (20 deg in elevation), Lss/Pss (15 deg) and Lrs/Prs
    // (15 deg); the spacing Lss-Lrs (20 deg); the arrival
    CHECK (c.problems == 1 + 1 + 4 + 1 + 1);

    // the layout as placed, decoded by AllRAD: a source at a placed speaker plays from that speaker
    std::vector<SpeakerPlace> real;
    for (const auto& s : ambi::findLayout ("7.1.4")->speakers) real.push_back ({ s.name, s.lfe, s.az, s.el, true, 0.0 });
    auto move = [&real] (const std::string& n, double az, double el) { for (auto& p : real) if (p.name == n) { p.az = az; p.el = el; } };
    move ("L", 37.0, 3.0);
    move ("Ptf", -33.0, 38.0);
    move ("Lrs", 150.0, 0.0);
    const auto placed = placedLayout (*ambi::findLayout ("7.1.4"), real);
    CHECK (placed.id == "zmierzony" && placed.channels() == 12);
    const auto dec = ambi::designDecoder (placed, { 3, true, ambi::Method::AllRAD });
    const auto q = ambi::analyse (dec, placed);
    double worst = 0.0;
    for (const auto& s : placed.speakers)
    {
        if (s.lfe) continue;
        const int ai = static_cast<int> (std::lround ((s.az + 180.0) / 5.0)) % 72, ei = static_cast<int> (std::lround ((s.el + 90.0) / 5.0));
        worst = std::max (worst, static_cast<double> (q.errorDeg[static_cast<size_t> (ei * 72 + ai)]));
    }
    mtest::report ("7.1.4 as placed: largest direction error at a speaker [deg] (grid 5 deg)", worst);
    CHECK (worst < 12.0 && q.energySpreadDb < 4.0);
    // a measured pair is still a pair of cardioids
    std::vector<SpeakerPlace> two { { "L", false, 27.0, 1.0, true, 0.0 }, { "P", false, -33.0, 0.0, true, 0.0 } };
    const auto pair = placedLayout (*ambi::findLayout ("2.0"), two);
    CHECK (ambi::designDecoder (pair, { 3, true, ambi::Method::AllRAD }).method == ambi::Method::Cardioids);
}

//==============================================================================
#include "../Source/Core/Monitor/RoomCorrection.h"

namespace
{
    // gain and delay every bus channel gets: a unit impulse per channel, then where it comes out and how high
    struct Seen { int at = -1; double g = 0.0; };
    std::vector<Seen> throughCorrection (const monitor::CorrectionProfile& p, int numCh, const std::array<monitor::ChannelRole, 16>& roles,
                                         const std::array<std::string, 16>& names)
    {
        const double fs = 48000.0;
        monitor::RoomCorrection rc;
        rc.prepare (fs, numCh, roles, names);
        rc.setProfile (&p);
        const int n = 256, blocks = 40;
        std::vector<std::vector<double>> out (static_cast<size_t> (numCh), std::vector<double> (static_cast<size_t> (n * blocks), 0.0));
        std::vector<std::vector<double>> b (static_cast<size_t> (numCh), std::vector<double> (static_cast<size_t> (n)));
        std::vector<double*> ptr;
        for (auto& v : b) ptr.push_back (v.data());
        for (int blk = 0; blk < blocks; ++blk)
        {
            for (int c = 0; c < numCh; ++c)
            {
                std::fill (b[static_cast<size_t> (c)].begin(), b[static_cast<size_t> (c)].end(), 0.0);
                if (blk == 20) b[static_cast<size_t> (c)][0] = 0.25;          // after the switch has faded in
            }
            rc.process (ptr.data(), numCh, n, true, false);
            for (int c = 0; c < numCh; ++c) std::copy (b[static_cast<size_t> (c)].begin(), b[static_cast<size_t> (c)].end(), out[static_cast<size_t> (c)].begin() + blk * n);
        }
        std::vector<Seen> s (static_cast<size_t> (numCh));
        for (int c = 0; c < numCh; ++c)
            for (int i = 20 * n; i < blocks * n; ++i)
                if (std::abs (out[static_cast<size_t> (c)][static_cast<size_t> (i)]) > std::abs (s[static_cast<size_t> (c)].g))
                {
                    s[static_cast<size_t> (c)].g = out[static_cast<size_t> (c)][static_cast<size_t> (i)] / 0.25;
                    s[static_cast<size_t> (c)].at = i - 20 * n;
                }
        return s;
    }
}

MTEST (M10_SpeakerNamesInTheCorrection)
{
    using monitor::ChannelRole;
    const auto& L = *ambi::findLayout ("7.1.4");
    // a 7.1.4 profile: channel k gets -k/2 dB and k * 0.25 ms (no EQ, the LFE too)
    monitor::CorrectionProfile p;
    p.name = "7.1.4 test";
    for (int k = 0; k < 12; ++k)
    {
        monitor::CorrectionProfile::Channel c;
        c.speaker = L.speakers[static_cast<size_t> (k)].name;
        c.role = monitor::roleForSpeaker (c.speaker, L.speakers[static_cast<size_t> (k)].lfe);
        c.gainDb = -0.5 * k;
        c.delayMs = 0.25 * k;
        p.channels.push_back (c);
    }
    std::string err;
    CHECK (p.validate (err));
    // the bus of a host 7.1.4: roles as the plugin gives them, names from the channel types
    std::array<ChannelRole, 16> roles {};
    const ChannelRole r714[12] = { ChannelRole::Left, ChannelRole::Right, ChannelRole::Centre, ChannelRole::Lfe, ChannelRole::SurroundLeft, ChannelRole::SurroundRight,
                                   ChannelRole::OtherLeft, ChannelRole::OtherRight, ChannelRole::OtherLeft, ChannelRole::OtherRight, ChannelRole::OtherLeft, ChannelRole::OtherRight };
    std::array<std::string, 16> names {};
    for (int k = 0; k < 12; ++k) { roles[static_cast<size_t> (k)] = r714[k]; names[static_cast<size_t> (k)] = L.speakers[static_cast<size_t> (k)].name; }
    const auto s = throughCorrection (p, 12, roles, names);
    bool exact = true;
    for (int k = 0; k < 12; ++k)
        exact = exact && s[static_cast<size_t> (k)].at == k * 12 && std::abs (20.0 * std::log10 (s[static_cast<size_t> (k)].g) + 0.5 * k) < 1e-6;
    mtest::report ("7.1.4 profile on a 7.1.4 bus: every speaker its own gain and delay (1 = yes)", exact ? 1.0 : 0.0);
    CHECK (exact);
    // the same bus in another order (a host with the tops first): still by name
    std::array<ChannelRole, 16> rolesB {};
    std::array<std::string, 16> namesB {};
    const int order[12] = { 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7 };
    for (int c = 0; c < 12; ++c) { rolesB[static_cast<size_t> (c)] = r714[order[c]]; namesB[static_cast<size_t> (c)] = L.speakers[static_cast<size_t> (order[c])].name; }
    const auto sb = throughCorrection (p, 12, rolesB, namesB);
    bool reordered = true;
    for (int c = 0; c < 12; ++c) reordered = reordered && sb[static_cast<size_t> (c)].at == order[c] * 12;
    CHECK (reordered);

    // regression: a classic profile (L, P, SUB) behaves exactly as before on a named 7.1.4 bus, as on
    // a bus without names (version 3.7)
    monitor::CorrectionProfile classic;
    classic.name = "stereo";
    const char* cn[3] = { "L", "P", "SUB" };
    for (int k = 0; k < 3; ++k)
    {
        monitor::CorrectionProfile::Channel c;
        c.speaker = cn[k];
        c.role = monitor::roleForSpeaker (c.speaker, k == 2);
        c.gainDb = -1.0 - k;
        c.delayMs = 0.5 + k;
        c.bands.push_back ({ 0, 300.0 + 200.0 * k, 2.0, -3.0 });
        classic.channels.push_back (c);
    }
    std::array<std::string, 16> none {};
    const auto withNames = throughCorrection (classic, 12, roles, names);
    const auto without = throughCorrection (classic, 12, roles, none);
    bool same = true;
    for (int c = 0; c < 12; ++c) same = same && withNames[static_cast<size_t> (c)].at == without[static_cast<size_t> (c)].at && withNames[static_cast<size_t> (c)].g == without[static_cast<size_t> (c)].g;
    CHECK (same && withNames[3].at == static_cast<int> (2.5 * 48) && withNames[0].at > 0 && withNames[4].at == 0);
    // a 5.1 profile (Ls / Ps) on a 7.1 bus finds the side surrounds by role
    monitor::CorrectionProfile p51;
    p51.name = "5.1";
    for (const auto& sp : ambi::findLayout ("5.1")->speakers)
    {
        monitor::CorrectionProfile::Channel c;
        c.speaker = sp.name;
        c.role = monitor::roleForSpeaker (sp.name, sp.lfe);
        c.gainDb = sp.name == "Ls" ? -4.0 : 0.0;
        p51.channels.push_back (c);
    }
    std::array<ChannelRole, 16> r71 {};
    std::array<std::string, 16> n71 {};
    const auto& L71 = *ambi::findLayout ("7.1");
    for (int k = 0; k < 8; ++k) { r71[static_cast<size_t> (k)] = r714[k < 6 ? k : 6 + (k - 6) % 2]; n71[static_cast<size_t> (k)] = L71.speakers[static_cast<size_t> (k)].name; }
    const auto s71 = throughCorrection (p51, 8, r71, n71);
    CHECK (std::abs (20.0 * std::log10 (s71[4].g) + 4.0) < 1e-6 && std::abs (s71[6].g - 1.0) < 1e-9);
    // names under other spellings
    CHECK (monitor::sameSpeaker ("SUB", "LFE") && monitor::sameSpeaker ("R", "P") && monitor::sameSpeaker ("Rtf", "Ptf") && ! monitor::sameSpeaker ("L", "Ls") && ! monitor::sameSpeaker ("", ""));
}
