// Mateo Infinity Pro - virtual control room for headphones
#include <cstdint>   // GCC 15: no longer included indirectly
#include "VirtualRoom.h"
#include "../Common/MathUtil.h"
#include "../DSP/Fir.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <random>

namespace mateo::spatial
{

using cd = std::complex<double>;
static constexpr double kC = 343.0;

double RoomModel::meanAbsorption() const noexcept
{
    const double rt = std::max (0.05, midRt());
    return std::clamp (1.0 - std::exp (-0.161 * volume() / (surface() * rt)), 0.01, 0.99);
}

double RoomModel::criticalDistance (int band) const noexcept
{
    return 0.057 * std::sqrt (directivityQ * volume() / std::max (0.05, rtS[static_cast<size_t> (band)]));
}

RoomModel ebuRoom()
{
    RoomModel r;
    r.name = "EBU Tech 3276";
    r.lengthM = 6.0;
    r.widthM = 4.6;
    r.heightM = 2.8;
    r.listenerFromFrontM = 2.6;
    const double tm = 0.25 * std::cbrt (r.volume() / 100.0);
    // flat at Tm from 200 Hz to 4 kHz; at 63 / 125 Hz and 8 kHz inside the tolerance of the recommendation
    r.rtS = { { tm + 0.10, tm + 0.05, tm, tm, tm, tm, tm, tm - 0.01 } };
    return r;
}

RoomModel anechoicRoom()
{
    RoomModel r;
    r.name = "bez pomieszczenia";
    r.anechoic = true;
    r.maxOrder = 0;
    return r;
}

VirtualSpeaker standardSpeaker (const std::string& name, double distM, double angle)
{
    VirtualSpeaker s;
    s.name = name;
    s.distM = distM;
    if (name == "L") s.azDeg = angle;
    else if (name == "P") s.azDeg = -angle;
    else if (name == "C") s.azDeg = 0.0;
    else if (name == "Ls") s.azDeg = 110.0;
    else if (name == "Ps") s.azDeg = -110.0;
    return s;
}

namespace
{
    struct P3 { double x, y, z; };

    struct Image { P3 pos; int order; P3 mirror; };   // mirror: +-1 per axis (odd number of reflections flips it)

    // images of a source in a box [0,L]x[0,W]x[0,H] up to maxOrder reflections
    std::vector<Image> images (const P3& s, const RoomModel& r, int maxOrder)
    {
        std::vector<Image> out;
        const double dims[3] = { r.lengthM, r.widthM, r.heightM };
        const double src[3] = { s.x, s.y, s.z };
        struct Ax { double v; int order; double sign; };
        std::vector<Ax> ax[3];
        for (int a = 0; a < 3; ++a)
            for (int n = -maxOrder; n <= maxOrder; ++n)
                for (int u = 0; u < 2; ++u)
                {
                    const int o = std::abs (n) + std::abs (n - u);
                    if (o > maxOrder) continue;
                    ax[a].push_back ({ (1 - 2 * u) * src[a] + 2.0 * n * dims[a], o, u == 1 ? -1.0 : 1.0 });
                }
        for (const auto& x : ax[0])
            for (const auto& y : ax[1])
                for (const auto& z : ax[2])
                    if (x.order + y.order + z.order <= maxOrder)
                        out.push_back ({ { x.v, y.v, z.v }, x.order + y.order + z.order, { x.sign, y.sign, z.sign } });
        std::sort (out.begin(), out.end(), [] (const Image& a, const Image& b) { return a.order < b.order; });
        return out;
    }

    int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

    // power-complementary octave weights on a log-frequency axis
    double bandWeight (int b, double f)
    {
        if (f <= 0.0) return b == 0 ? 1.0 : 0.0;
        const double p = std::log2 (f / 62.5);
        if (b == 0 && p <= 0.0) return 1.0;
        if (b == kRtBands - 1 && p >= kRtBands - 1) return 1.0;
        const double d = p - b;
        if (std::abs (d) >= 1.0) return 0.0;
        return std::cos (constants::pi * 0.5 * d);
    }

    // energy per octave band of an impulse response (Parseval over the FFT bins)
    std::array<double, kRtBands> bandEnergy (const std::vector<double>& h, double fs)
    {
        std::array<double, kRtBands> e {};
        const int n = nextPow2 (static_cast<int> (h.size()) * 2 + 16);
        dsp::RealFft fft (n);
        std::vector<double> x (static_cast<size_t> (n), 0.0);
        std::copy (h.begin(), h.end(), x.begin());
        std::vector<cd> X (static_cast<size_t> (n / 2 + 1)), w (static_cast<size_t> (n / 2));
        fft.forward (x.data(), X.data(), w.data());
        for (int k = 0; k <= n / 2; ++k)
        {
            const double f = fs * k / n, p = std::norm (X[static_cast<size_t> (k)]) * ((k == 0 || k == n / 2) ? 1.0 : 2.0) / n;
            for (int b = 0; b < kRtBands; ++b)
            {
                const double wb = bandWeight (b, f);
                e[static_cast<size_t> (b)] += p * wb * wb;
            }
        }
        return e;
    }

    // mean power of a response over 1/12 octave points between f1 and f2
    double meanPower (const std::vector<double>& h, double fs, double f1, double f2)
    {
        double s = 0.0;
        int n = 0;
        for (double f = f1; f <= f2 * 1.0001; f *= std::pow (2.0, 1.0 / 12.0)) { s += std::norm (dsp::firResponse (h, f, fs)); ++n; }
        return n > 0 ? s / n : 0.0;
    }
}

BrirSet buildBrirs (const RoomModel& room, const std::vector<VirtualSpeaker>& speakers, const HrirSource& hrir, double fs, std::uint32_t seed)
{
    BrirSet set;
    set.fs = fs;
    set.hrirName = hrir.name();
    set.roomName = room.name;
    if (speakers.empty()) return set;
    const int maxOrder = room.anechoic ? 0 : std::clamp (room.maxOrder, 0, 4);
    const double beta = room.anechoic ? 0.0 : std::sqrt (1.0 - room.meanAbsorption());
    set.meanAbsorption = room.anechoic ? 1.0 : room.meanAbsorption();
    set.criticalDistanceM = room.anechoic ? 0.0 : 0.5 * (room.criticalDistance (3) + room.criticalDistance (4));

    // listener at the centre line, facing the front wall (x = L)
    const P3 lis { room.lengthM - room.listenerFromFrontM, room.widthM * 0.5, room.listenerHeightM };
    auto place = [&] (const VirtualSpeaker& s)
    {
        const double az = s.azDeg * constants::pi / 180.0, el = s.elDeg * constants::pi / 180.0;
        P3 p { lis.x + s.distM * std::cos (el) * std::cos (az), lis.y + s.distM * std::cos (el) * std::sin (az), lis.z + s.distM * std::sin (el) };
        p.x = std::clamp (p.x, 0.25, room.lengthM - 0.25);
        p.y = std::clamp (p.y, 0.25, room.widthM - 0.25);
        p.z = std::clamp (p.z, 0.25, room.heightM - 0.25);
        return p;
    };
    double minDist = 1e9, refDist = 0.0;
    for (const auto& s : speakers)
    {
        const P3 p = place (s);
        const double d = std::sqrt ((p.x - lis.x) * (p.x - lis.x) + (p.y - lis.y) * (p.y - lis.y) + (p.z - lis.z) * (p.z - lis.z));
        minDist = std::min (minDist, d);
        refDist += d / static_cast<double> (speakers.size());
    }
    // the first image that is not modelled marks the start of the tail
    double tailStart = 0.0;
    if (! room.anechoic)
    {
        double first = 1e9;
        for (const auto& s : speakers)
            for (const auto& im : images (place (s), room, maxOrder + 1))
                if (im.order == maxOrder + 1)
                {
                    const double r = std::sqrt ((im.pos.x - lis.x) * (im.pos.x - lis.x) + (im.pos.y - lis.y) * (im.pos.y - lis.y) + (im.pos.z - lis.z) * (im.pos.z - lis.z));
                    first = std::min (first, r / kC);
                }
        tailStart = std::max (first - minDist / kC, 0.012);       // relative to the earliest direct sound
    }
    const double shift = minDist / kC * fs;                      // the earliest direct sound arrives at once

    // early part
    for (size_t si = 0; si < speakers.size(); ++si)
    {
        std::array<std::vector<double>, 2> ears;
        const P3 p = place (speakers[si]);
        // the speaker aims at the listener; it radiates as a cardioid (directivity factor 3, the same Q
        // the diffuse tail uses), so a wall behind it gets less than the listener in front of it
        const double pd = std::sqrt ((lis.x - p.x) * (lis.x - p.x) + (lis.y - p.y) * (lis.y - p.y) + (lis.z - p.z) * (lis.z - p.z));
        const P3 axis { (lis.x - p.x) / pd, (lis.y - p.y) / pd, (lis.z - p.z) / pd };
        const auto ims = images (p, room, maxOrder);
        for (const auto& im : ims)
        {
            const double dx = im.pos.x - lis.x, dy = im.pos.y - lis.y, dz = im.pos.z - lis.z;
            const double r = std::sqrt (dx * dx + dy * dy + dz * dz);
            const double az = std::atan2 (dy, dx) * 180.0 / constants::pi, el = std::asin (std::clamp (dz / r, -1.0, 1.0)) * 180.0 / constants::pi;
            // angle between the mirrored axis of the image and its ray towards the listener
            const double cosE = -(axis.x * im.mirror.x * dx + axis.y * im.mirror.y * dy + axis.z * im.mirror.z * dz) / r;
            const double dirGain = 0.5 * (1.0 + std::clamp (cosE, -1.0, 1.0));
            const double g = std::pow (beta, im.order) / r * dirGain;
            if (im.order > 0 && g < 1e-5) continue;
            const double delay = r / kC * fs - shift;
            if (im.order > 0 && delay > (tailStart + 0.020) * fs) continue;      // part of the diffuse tail
            const Hrir h = hrir.get (az, el);
            addDelayed (ears[0], h.left, delay, g);
            addDelayed (ears[1], h.right, delay, g);
            if (si == 0) set.firstSpeakerDelaysMs.push_back (1000.0 * r / kC);
            if (si == 0 && im.order > 0) ++set.reflections;
        }
        const size_t n = std::max (ears[0].size(), ears[1].size());
        ears[0].resize (n, 0.0);
        ears[1].resize (n, 0.0);
        set.early.push_back (std::move (ears));
        set.names.push_back (speakers[si].name);
    }

    // the early part ends 20 ms into the tail (later images are part of the diffuse field)
    if (! room.anechoic)
    {
        const int end = static_cast<int> (std::lround ((tailStart + 0.020) * fs)), fadeOut = static_cast<int> (0.005 * fs);
        for (auto& s : set.early)
            for (auto& e : s)
                if (static_cast<int> (e.size()) > end)
                {
                    e.resize (static_cast<size_t> (end));
                    for (int i = 0; i < fadeOut; ++i) e[static_cast<size_t> (end - 1 - i)] *= 0.5 - 0.5 * std::cos (constants::pi * i / fadeOut);
                }
    }

    // late tail
    set.lateStart = static_cast<int> (std::lround (tailStart * fs));
    set.tailStartMs = 1000.0 * tailStart;
    if (! room.anechoic)
    {
        double longest = 0.0;
        for (double t : room.rtS) longest = std::max (longest, t);
        const int len = static_cast<int> (std::min (1.5, tailStart + 1.05 * longest) * fs);
        const int n = nextPow2 (len);
        dsp::RealFft fft (n);
        std::vector<cd> spec (static_cast<size_t> (n / 2 + 1)), work (static_cast<size_t> (n / 2));
        std::vector<double> tmp (static_cast<size_t> (n));
        std::mt19937 rng (seed);
        std::normal_distribution<double> gauss;
        // diffuse-field band energy at the ears: average of the HRIRs over directions, at the mean distance
        std::array<double, kRtBands> diffuse {};
        int dirs = 0;
        for (double el : { -30.0, 0.0, 30.0, 60.0 })
            for (double az = 0.0; az < 360.0; az += 30.0)
            {
                const Hrir h = hrir.get (az, el);
                const auto el0 = bandEnergy (h.left, fs), er0 = bandEnergy (h.right, fs);
                for (int b = 0; b < kRtBands; ++b) diffuse[static_cast<size_t> (b)] += 0.5 * (el0[static_cast<size_t> (b)] + er0[static_cast<size_t> (b)]);
                ++dirs;
            }
        set.late[0].assign (static_cast<size_t> (len), 0.0);
        set.late[1].assign (static_cast<size_t> (len), 0.0);
        const double fade = 0.004 * fs;
        for (int b = 0; b < kRtBands; ++b)
        {
            const double rt = std::max (0.05, room.rtS[static_cast<size_t> (b)]);
            const double fc = rtBandHz (b);
            const double kd = constants::twoPi * fc / kC * 0.18;
            const double gamma = std::clamp (std::sin (kd) / kd, 0.0, 1.0);
            const double dirE = diffuse[static_cast<size_t> (b)] / dirs / (refDist * refDist);
            const double rc = room.criticalDistance (b);
            const double target = dirE * (refDist / rc) * (refDist / rc) * std::exp (-13.8155 * tailStart / rt);
            std::array<std::vector<double>, 3> noise;           // common, left, right
            for (auto& v : noise)
            {
                for (int k = 0; k <= n / 2; ++k)
                {
                    const double wb = bandWeight (b, fs * k / n);
                    spec[static_cast<size_t> (k)] = wb > 0.0 ? cd (gauss (rng), (k == 0 || k == n / 2) ? 0.0 : gauss (rng)) * wb : cd {};
                }
                fft.inverse (spec.data(), tmp.data(), work.data());
                v.assign (tmp.begin(), tmp.begin() + len);
            }
            std::array<std::vector<double>, 2> band;
            double energy = 0.0;
            for (int e = 0; e < 2; ++e)
            {
                band[static_cast<size_t> (e)].assign (static_cast<size_t> (len), 0.0);
                for (int i = 0; i < len; ++i)
                {
                    const double t = (i - set.lateStart) / fs;
                    double env = std::exp (-6.9078 * std::max (0.0, t) / rt);
                    if (i < set.lateStart - fade) env = 0.0;
                    else if (i < set.lateStart) env *= 0.5 - 0.5 * std::cos (constants::pi * (i - (set.lateStart - fade)) / fade);
                    const double v = (std::sqrt (gamma) * noise[0][static_cast<size_t> (i)] + std::sqrt (1.0 - gamma) * noise[static_cast<size_t> (e + 1)][static_cast<size_t> (i)]) * env;
                    band[static_cast<size_t> (e)][static_cast<size_t> (i)] = v;
                    energy += 0.5 * v * v;
                }
            }
            const double g = energy > 0.0 ? std::sqrt (target / energy) : 0.0;
            for (int e = 0; e < 2; ++e)
                for (int i = 0; i < len; ++i) set.late[static_cast<size_t> (e)][static_cast<size_t> (i)] += g * band[static_cast<size_t> (e)][static_cast<size_t> (i)];
        }
    }

    // loudness: a centred sound (the same in L and P, or in every speaker) as loud as on plain headphones
    std::vector<size_t> centre;
    for (size_t i = 0; i < set.names.size(); ++i) if (set.names[i] == "L" || set.names[i] == "P") centre.push_back (i);
    if (centre.empty()) for (size_t i = 0; i < set.names.size(); ++i) centre.push_back (i);
    double pw = 0.0;
    for (int e = 0; e < 2; ++e)
    {
        std::vector<double> h;
        for (size_t i : centre)
        {
            const auto& x = set.early[i][static_cast<size_t> (e)];
            if (h.size() < x.size()) h.resize (x.size(), 0.0);
            for (size_t k = 0; k < x.size(); ++k) h[k] += x[k];
            const auto& l = set.late[static_cast<size_t> (e)];
            if (h.size() < l.size()) h.resize (l.size(), 0.0);
            for (size_t k = 0; k < l.size(); ++k) h[k] += l[k];
        }
        pw += 0.5 * meanPower (h, fs, 250.0, 4000.0);
    }
    const double scale = pw > 0.0 ? 1.0 / std::sqrt (pw) : 1.0;
    set.gainDb = 20.0 * std::log10 (scale);
    for (auto& s : set.early) for (auto& e : s) for (auto& v : e) v *= scale;
    for (auto& e : set.late) for (auto& v : e) v *= scale;

    // direct to reverberant ratio of the first speaker at the ears, 500 Hz - 2 kHz
    if (! room.anechoic)
    {
        const P3 p = place (speakers[0]);
        const double d = std::sqrt ((p.x - lis.x) * (p.x - lis.x) + (p.y - lis.y) * (p.y - lis.y) + (p.z - lis.z) * (p.z - lis.z));
        const double dx = p.x - lis.x, dy = p.y - lis.y, dz = p.z - lis.z;
        const Hrir h = hrir.get (std::atan2 (dy, dx) * 180.0 / constants::pi, std::asin (dz / d) * 180.0 / constants::pi);
        double direct = 0.0, total = 0.0;
        for (int e = 0; e < 2; ++e)
        {
            std::vector<double> dir;
            addDelayed (dir, e == 0 ? h.left : h.right, 0.0, scale / d);
            const auto de = bandEnergy (dir, fs);
            auto all = set.early[0][static_cast<size_t> (e)];
            const auto& l = set.late[static_cast<size_t> (e)];
            if (all.size() < l.size()) all.resize (l.size(), 0.0);
            for (size_t k = 0; k < l.size(); ++k) all[k] += l[k];
            const auto ae = bandEnergy (all, fs);
            direct += de[3] + de[4] + de[5];
            total += ae[3] + ae[4] + ae[5];
        }
        set.directToReverbDb = 10.0 * std::log10 (direct / std::max (1e-30, total - direct));
    }
    return set;
}

} // namespace mateo::spatial
