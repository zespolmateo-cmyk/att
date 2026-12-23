#include "ObjectRenderer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mateo::obj
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kFadeDeg = 10.0;
    constexpr int kGridPoints = 3000;

    double chord (const ambi::Vec3& a, const ambi::Vec3& b) { return std::sqrt ((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
    double angleDeg (const ambi::Vec3& a, const ambi::Vec3& b) { return std::acos (std::clamp (a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0)) * 180.0 / kPi; }
    void normalise (double* g, int n)
    {
        double e = 0.0;
        for (int k = 0; k < n; ++k) e += g[k] * g[k];
        if (e <= 1e-30) return;
        const double s = 1.0 / std::sqrt (e);
        for (int k = 0; k < n; ++k) g[k] *= s;
    }
}

const std::vector<ambi::Vec3>& extentGrid()
{
    static const auto grid = ambi::fibonacciSphere (kGridPoints);
    return grid;
}

void extentWeights (double az, double el, double width, double height, std::vector<float>& w)
{
    const auto& grid = extentGrid();
    w.assign (grid.size(), 0.0f);
    width = std::clamp (width, 0.0, 360.0);
    height = std::clamp (height, 0.0, 360.0);
    // the object frame: the source on the x axis
    const double ca = std::cos (az * kPi / 180.0), sa = std::sin (az * kPi / 180.0);
    const double ce = std::cos (el * kPi / 180.0), se = std::sin (el * kPi / 180.0);
    // the region: width x height around the source in its own frame (azimuth x elevation), soft edges
    const double hw = 0.5 * width, hh = 0.5 * height;
    for (size_t i = 0; i < grid.size(); ++i)
    {
        const auto& v = grid[i];
        // rotate by -az around z, then by +el around y
        const double x1 = ca * v.x + sa * v.y, y1 = -sa * v.x + ca * v.y, z1 = v.z;
        const double x2 = ce * x1 + se * z1, z2 = -se * x1 + ce * z1;
        const double la = std::atan2 (y1, x2) * 180.0 / kPi, le = std::asin (std::clamp (z2, -1.0, 1.0)) * 180.0 / kPi;
        const double d = std::max (std::abs (la) - hw, std::abs (le) - hh);
        w[i] = static_cast<float> (std::clamp (1.0 - d / kFadeDeg, 0.0, 1.0));
    }
}

void encode (double az, double el, double width, double height, double* y16)
{
    ambi::sh (3, az, el, ambi::Norm::SN3D, y16);
    const double big = std::max (width, height);
    if (big <= 0.0) return;
    const double alpha = std::max (0.0, 1.0 - big / kFadeDeg);
    std::vector<float> w;
    extentWeights (az, el, width, height, w);
    const auto& grid = extentGrid();
    double acc[ambi::kMaxChannels] {}, y[ambi::kMaxChannels], sw = 0.0;
    for (size_t i = 0; i < grid.size(); ++i)
    {
        if (w[i] <= 0.0f) continue;
        ambi::sh (3, grid[i], ambi::Norm::SN3D, y);
        for (int k = 0; k < ambi::kMaxChannels; ++k) acc[k] += w[i] * y[k];
        sw += w[i];
    }
    if (sw <= 1e-12) return;
    // the same energy as a point source (energy of SN3D: sum of (2n+1) y^2)
    auto energy = [] (const double* v) { double e = 0.0; for (int k = 0; k < ambi::kMaxChannels; ++k) e += (2.0 * ambi::orderOf (k) + 1.0) * v[k] * v[k]; return e; };
    for (auto& a : acc) a /= sw;
    const double ep = energy (y16), es = energy (acc);
    const double s = es > 1e-12 ? std::sqrt (ep / es) : 1.0;
    for (int k = 0; k < ambi::kMaxChannels; ++k)
    {
        const double spread = acc[k] * s;
        y16[k] = alpha * y16[k] + (1.0 - alpha) * spread;
    }
    const double e2 = energy (y16);
    if (e2 > 1e-12) { const double s2 = std::sqrt (ep / e2); for (int k = 0; k < ambi::kMaxChannels; ++k) y16[k] *= s2; }
}

//==============================================================================
bool LayoutPanner::build (const ambi::Layout& layout, std::string& error)
{
    lay = layout;
    numOut = layout.channels();
    lfeOut = -1;
    top = bottom = -1;
    outOf.clear();
    topNeighbours.clear();
    if (numOut > kMaxOutputs) { error = "Układ ma więcej niż 16 kanałów."; return false; }
    std::vector<ambi::Vec3> pts;
    double maxEl = -90.0, minEl = 90.0;
    for (int c = 0; c < numOut; ++c)
    {
        const auto& s = layout.speakers[static_cast<size_t> (c)];
        if (s.lfe) { if (lfeOut < 0) lfeOut = c; continue; }
        pts.push_back (ambi::direction (s.az, s.el));
        outOf.push_back (c);
        maxEl = std::max (maxEl, s.el);
        minEl = std::min (minEl, s.el);
    }
    if (pts.size() < 4) { error = "Układ ma mniej niż 4 głośniki: obiekty idą przez Ambisonics."; return false; }
    if (maxEl < 30.0) { top = static_cast<int> (pts.size()); pts.push_back ({ 0.0, 0.0, 1.0 }); outOf.push_back (-1); }
    if (minEl > -60.0) { bottom = static_cast<int> (pts.size()); pts.push_back ({ 0.0, 0.0, -1.0 }); outOf.push_back (-1); }
    vbap.build (pts);
    std::vector<int> bottomNeighbours;
    for (const auto& f : vbap.faceList())
        for (int pole : { top, bottom })
            if (pole >= 0 && (f[0] == pole || f[1] == pole || f[2] == pole))
                for (int v : f)
                {
                    auto& nb = pole == top ? topNeighbours : bottomNeighbours;
                    if (v != top && v != bottom && std::find (nb.begin(), nb.end(), v) == nb.end()) nb.push_back (v);
                }
    bottomNb = bottomNeighbours;
    const auto& grid = extentGrid();
    gridGains.assign (grid.size() * static_cast<size_t> (numOut), 0.0f);
    double g[kMaxOutputs];
    for (size_t i = 0; i < grid.size(); ++i)
    {
        std::vector<double> h;
        if (! vbap.gains (grid[i], h)) { error = "Układ nie obejmuje wszystkich kierunków."; return false; }
        point (grid[i], g);
        for (int c = 0; c < numOut; ++c) gridGains[i * static_cast<size_t> (numOut) + static_cast<size_t> (c)] = static_cast<float> (g[c]);
    }
    return true;
}

void LayoutPanner::point (const ambi::Vec3& dir, double* g) const
{
    std::fill (g, g + numOut, 0.0);
    std::vector<double> h;
    if (! vbap.gains (dir, h)) return;
    // the imaginary poles go to their neighbours (amplitude), then power is normalised
    auto share = [&] (int pole, const std::vector<int>& nb)
    {
        if (pole < 0 || nb.empty() || h[static_cast<size_t> (pole)] == 0.0) return;
        const double s = h[static_cast<size_t> (pole)] / std::sqrt (static_cast<double> (nb.size()));
        for (int v : nb) h[static_cast<size_t> (v)] += s;
        h[static_cast<size_t> (pole)] = 0.0;
    };
    share (top, topNeighbours);
    share (bottom, bottomNb);
    for (size_t i = 0; i < h.size(); ++i)
        if (outOf[i] >= 0) g[outOf[i]] += h[i];
    normalise (g, numOut);
}

void LayoutPanner::extent (double az, double el, double width, double height, double* g) const
{
    point (ambi::direction (az, el), g);
    const double big = std::max (width, height);
    if (big <= 0.0) return;
    const double alpha = std::max (0.0, 1.0 - big / kFadeDeg);
    std::vector<float> w;
    extentWeights (az, el, width, height, w);
    double acc[kMaxOutputs] {}, sw = 0.0;
    for (size_t i = 0; i < w.size(); ++i)
    {
        if (w[i] <= 0.0f) continue;
        const float* gg = &gridGains[i * static_cast<size_t> (numOut)];
        for (int c = 0; c < numOut; ++c) acc[c] += w[i] * gg[c] * gg[c];
        sw += w[i];
    }
    if (sw <= 1e-12) return;
    for (int c = 0; c < numOut; ++c) g[c] = std::sqrt (alpha * g[c] * g[c] + (1.0 - alpha) * acc[c] / sw);
    normalise (g, numOut);
}

bool LayoutPanner::lock (double az, double el, double maxDistance, double& lockAz, double& lockEl) const
{
    const auto d = ambi::direction (az, el);
    double best = 1e9;
    int bi = -1;
    for (int c = 0; c < numOut; ++c)
    {
        const auto& s = lay.speakers[static_cast<size_t> (c)];
        if (s.lfe) continue;
        const double dist = chord (d, ambi::direction (s.az, s.el));
        // ties: the lower speaker, then the one nearer the front
        const bool better = dist < best - 1e-9
                            || (std::abs (dist - best) <= 1e-9 && bi >= 0
                                && (std::abs (s.el) < std::abs (lay.speakers[static_cast<size_t> (bi)].el)
                                    || (std::abs (s.el) == std::abs (lay.speakers[static_cast<size_t> (bi)].el) && std::abs (s.az) < std::abs (lay.speakers[static_cast<size_t> (bi)].az))));
        if (better) { best = dist; bi = c; }
    }
    if (bi < 0 || (maxDistance > 0.0 && best > maxDistance)) return false;
    lockAz = lay.speakers[static_cast<size_t> (bi)].az;
    lockEl = lay.speakers[static_cast<size_t> (bi)].el;
    return true;
}

int LayoutPanner::directSpeaker (double az, double el, bool lfe) const
{
    if (lfe) return lfeOut;
    const auto d = ambi::direction (az, el);
    for (int c = 0; c < numOut; ++c)
    {
        const auto& s = lay.speakers[static_cast<size_t> (c)];
        if (! s.lfe && angleDeg (d, ambi::direction (s.az, s.el)) < 1.0) return c;
    }
    return -1;
}

//==============================================================================
Plan buildPlan (const adm::Document& doc, const Target& t, double fs)
{
    Plan plan;
    plan.ambisonic = t.panner == nullptr;
    plan.outputs = plan.ambisonic ? ambi::kMaxChannels : t.panner->outputs();
    std::vector<double> hoaMatrix;            // layout target: outputs x 16
    bool lfeLost = false, lockUsed = false;
    for (size_t ci = 0; ci < doc.channels.size(); ++ci)
    {
        const auto& ch = doc.channels[ci];
        if (! ch.playable || ch.track < 0) continue;
        Item item;
        item.channel = static_cast<int> (ci);
        const auto f = std::find (plan.tracks.begin(), plan.tracks.end(), ch.track);
        item.slot = static_cast<int> (f - plan.tracks.begin());
        if (f == plan.tracks.end()) plan.tracks.push_back (ch.track);
        const int64_t objEnd = ch.objectEnd >= 0.0 ? static_cast<int64_t> (std::llround (ch.objectEnd * fs)) : std::numeric_limits<int64_t>::max() / 4;
        Gains prev {};
        bool havePrev = false;
        int64_t prevEnd = -1;
        for (size_t bk = 0; bk < ch.blocks.size(); ++bk)
        {
            const auto& b = ch.blocks[bk];
            double g[kMaxOutputs] {};
            const double gain = ch.objectMute ? 0.0 : ch.objectGain * (ch.type == adm::Type::Objects ? b.gain : 1.0);
            if (ch.type == adm::Type::Objects)
            {
                double az = b.az, el = b.el;
                if (plan.ambisonic) { double y[ambi::kMaxChannels]; encode (az, el, b.width, b.height, y); std::copy (y, y + ambi::kMaxChannels, g); }
                else
                {
                    double la = 0.0, le = 0.0;
                    if (b.channelLock && t.panner->lock (az, el, b.maxDistance, la, le)) { az = la; el = le; lockUsed = true; }
                    t.panner->extent (az, el, b.width, b.height, g);
                }
            }
            else if (ch.type == adm::Type::DirectSpeakers)
            {
                if (plan.ambisonic)
                {
                    if (b.lfe) g[0] = 1.0;                       // the LFE plays from W (everywhere)
                    else { double y[ambi::kMaxChannels]; ambi::sh (3, b.az, b.el, ambi::Norm::SN3D, y); std::copy (y, y + ambi::kMaxChannels, g); }
                }
                else
                {
                    const int o = t.panner->directSpeaker (b.az, b.el, b.lfe);
                    if (o >= 0) g[o] = 1.0;
                    else if (b.lfe) lfeLost = true;
                    else t.panner->point (ambi::direction (b.az, b.el), g);
                }
            }
            else if (ch.type == adm::Type::HOA)
            {
                const int n = b.order, acn = n * n + n + b.degree;
                const ambi::Norm from = b.normalization == "N3D" ? ambi::Norm::N3D : (b.normalization == "FuMa" ? ambi::Norm::FuMa : ambi::Norm::SN3D);
                const double conv = 1.0 / ambi::normGain (acn, from);             // to SN3D
                if (plan.ambisonic) g[acn] = conv;
                else
                {
                    if (hoaMatrix.empty() && t.layout != nullptr)
                    {
                        ambi::DecoderOptions o;
                        o.order = 3;
                        o.maxRe = true;
                        o.method = ambi::Method::AllRAD;
                        const auto d = ambi::designDecoder (*t.layout, o);
                        hoaMatrix = d.matrix;
                    }
                    if (! hoaMatrix.empty())
                        for (int c = 0; c < plan.outputs; ++c) g[c] = hoaMatrix[static_cast<size_t> (c * ambi::kMaxChannels + acn)] * conv;
                }
            }
            Gains to {};
            for (int c = 0; c < plan.outputs; ++c) to[static_cast<size_t> (c)] = static_cast<float> (g[c] * gain);
            Segment s;
            s.start = static_cast<int64_t> (std::llround (b.start * fs));
            s.end = std::min (objEnd, static_cast<int64_t> (std::llround ((b.start + b.duration) * fs)));
            if (ch.blocks.size() == 1 && ch.type != adm::Type::Objects) s.end = objEnd;          // channel beds and HOA: to the end
            if (ch.blocks.size() == 1 && ch.type == adm::Type::Objects && ch.objectEnd < 0.0) s.end = objEnd;
            s.to = to;
            // BS.2127: the first block (or one after a gap) starts at its gains; a ramp only between neighbours
            const bool continuous = havePrev && prevEnd == s.start;
            s.from = continuous ? prev : to;
            if (! continuous || (b.jump && b.interpolation <= 0.0)) s.rampEnd = s.start;
            else if (b.jump) s.rampEnd = std::min (s.end, s.start + static_cast<int64_t> (std::llround (b.interpolation * fs)));
            else s.rampEnd = s.end;
            prev = to;
            havePrev = true;
            prevEnd = s.end;
            if (s.end > s.start || bk + 1 == ch.blocks.size()) item.segments.push_back (s);
        }
        plan.items.push_back (std::move (item));
    }
    if (lfeLost) plan.note += "układ bez LFE: kanał LFE wyciszony";
    if (lockUsed) plan.note += std::string (plan.note.empty() ? "" : "; ") + "channelLock: obiekty przyciągnięte do głośników";
    return plan;
}

//==============================================================================
void Renderer::prepare (int maxItems)
{
    cursor.assign (static_cast<size_t> (std::max (1, maxItems)), 0);
    lastPos = -1;
}

void Renderer::reset() noexcept
{
    std::fill (cursor.begin(), cursor.end(), 0);
    lastPos = -1;
}

void Renderer::render (const Plan& plan, const float* const* slots, int64_t pos, int n, float* const* out, int numOut,
                       const std::atomic<uint8_t>* channelFlags, bool anySolo) noexcept
{
    const int outs = std::min (numOut, plan.outputs);
    for (int c = 0; c < numOut; ++c) std::fill (out[c], out[c] + n, 0.0f);
    if (lastPos >= 0 && pos != lastPos) std::fill (cursor.begin(), cursor.end(), 0);    // a seek or a loop jump
    lastPos = pos + n;
    const size_t items = std::min (plan.items.size(), cursor.size());
    for (size_t i = 0; i < items; ++i)
    {
        const auto& it = plan.items[i];
        if (channelFlags != nullptr)
        {
            const auto f = channelFlags[it.channel].load (std::memory_order_relaxed);
            if ((f & kMute) != 0 || (anySolo && (f & kSolo) == 0)) continue;
        }
        const float* x = slots[it.slot];
        auto& c = cursor[i];
        int64_t tt = pos;
        int done = 0;
        while (done < n)
        {
            while (c < it.segments.size() && it.segments[c].end <= tt) ++c;
            if (c >= it.segments.size()) break;
            const auto& s = it.segments[c];
            if (s.start > tt)
            {
                const auto gap = std::min<int64_t> (n - done, s.start - tt);
                done += static_cast<int> (gap);
                tt += gap;
                continue;
            }
            const int len = static_cast<int> (std::min<int64_t> (n - done, s.end - tt));
            if (len <= 0) { ++c; continue; }
            const int ramp = tt < s.rampEnd ? static_cast<int> (std::min<int64_t> (len, s.rampEnd - tt)) : 0;
            const double span = static_cast<double> (std::max<int64_t> (1, s.rampEnd - s.start));
            for (int o = 0; o < outs; ++o)
            {
                const float a = s.from[static_cast<size_t> (o)], b = s.to[static_cast<size_t> (o)];
                float* y = out[o] + done;
                if (ramp > 0)
                {
                    double g = a + (b - a) * static_cast<double> (tt - s.start) / span;
                    const double dg = (b - a) / span;
                    if (a != 0.0f || b != 0.0f)
                        for (int k = 0; k < ramp; ++k, g += dg) y[k] += static_cast<float> (x[done + k] * g);
                }
                if (b != 0.0f)
                    for (int k = ramp; k < len; ++k) y[k] += x[done + k] * b;
            }
            done += len;
            tt += len;
        }
    }
}

} // namespace mateo::obj
