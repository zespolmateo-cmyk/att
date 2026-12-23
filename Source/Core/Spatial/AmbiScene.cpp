// Mateo Infinity Pro - Ambisonics scenes (etap M9)
#include <cstdint>   // GCC 15: no longer included indirectly
#include "AmbiScene.h"

#include <algorithm>
#include <cmath>

namespace mateo::ambi
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kAroundOn = 0.6, kAroundStep = 0.8, kFadeS = 0.005, kOrbitS = 8.0;
}

double TestScene::Pink::next (double w) noexcept
{
    b0 = 0.99886 * b0 + w * 0.0555179;
    b1 = 0.99332 * b1 + w * 0.0750759;
    b2 = 0.96900 * b2 + w * 0.1538520;
    b3 = 0.86650 * b3 + w * 0.3104856;
    b4 = 0.55000 * b4 + w * 0.5329522;
    b5 = -0.7616 * b5 - w * 0.0168980;
    const double out = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
    b6 = w * 0.115926;
    return out;
}

double TestScene::white() noexcept
{
    rng ^= rng >> 12;
    rng ^= rng << 25;
    rng ^= rng >> 27;
    const std::uint64_t v = rng * 0x2545F4914F6CDD1Dull;
    return static_cast<double> (v >> 11) * (2.0 / 9007199254740992.0) - 1.0;
}

double TestScene::aroundAz (int step) noexcept
{
    static constexpr double a[kAroundSteps] = { 0.0, 45.0, 90.0, 135.0, 180.0, -135.0, -90.0, -45.0, 0.0 };
    return a[std::clamp (step, 0, kAroundSteps - 1)];
}

double TestScene::aroundEl (int step) noexcept { return step == kAroundSteps - 1 ? 90.0 : 0.0; }

void TestScene::prepare (double fs, int order)
{
    sampleRate = fs;
    sceneOrder = std::clamp (order, 1, kMaxOrder);
    channels = channelsFor (sceneOrder);
    diffuseGains.clear();
    for (const auto& p : symmetricSphere (kDiffuseSources))
    {
        if (static_cast<int> (diffuseGains.size()) >= kDiffuseSources) break;
        std::array<double, kMaxChannels> g {};
        sh (sceneOrder, p, Norm::SN3D, g.data());
        diffuseGains.push_back (g);
    }
    hpCoeffs = dsp::rbj::design (dsp::rbj::Type::HighPass, 30.0, 0.70710678118654752, 0.0, fs);
    // the RMS of the band-limited pink noise, measured once over 20 s (deterministic)
    {
        Pink p;
        dsp::Biquad hp;
        hp.set (hpCoeffs);
        std::uint64_t keep = rng;
        rng = 0x9E3779B97F4A7C15ull;
        double s = 0.0;
        const int n = static_cast<int> (20.0 * fs);
        for (int i = 0; i < 8192; ++i) hp.process (p.next (white()));
        for (int i = 0; i < n; ++i) { const double v = hp.process (p.next (white())); s += v * v; }
        pinkNorm = 1.0 / std::sqrt (s / n);
        rng = keep;
    }
    reset();
}

void TestScene::reset() noexcept
{
    rng = 0x9E3779B97F4A7C15ull;
    for (auto& p : pink) p = Pink {};
    for (auto& h : highPass) { h.set (hpCoeffs); h.reset(); }
    phase = 0.0;
    env = 0.0;
    gains.fill (0.0);
    appliedKind = -1;
}

void TestScene::render (double* const* ch, int numCh, int n) noexcept
{
    const int K = std::min (numCh, channels);
    for (int c = 0; c < numCh; ++c) std::fill (ch[c], ch[c] + n, 0.0);
    const int k = kind.load();
    const double amp = std::pow (10.0, levelDb.load() / 20.0) * pinkNorm;
    if (k != appliedKind)
    {
        appliedKind = k;
        phase = 0.0;
        env = 0.0;
    }
    const double dt = 1.0 / sampleRate;
    if (static_cast<SceneKind> (k) == SceneKind::Diffuse)
    {
        const int S = static_cast<int> (diffuseGains.size());
        const double g = amp / std::sqrt (static_cast<double> (std::max (1, S)));
        for (int i = 0; i < n; ++i)
            for (int s = 0; s < S; ++s)
            {
                const double v = g * highPass[static_cast<size_t> (s)].process (pink[static_cast<size_t> (s)].next (white()));
                const auto& dg = diffuseGains[static_cast<size_t> (s)];
                for (int c = 0; c < K; ++c) ch[c][i] += v * dg[static_cast<size_t> (c)];
            }
        nowOn = true;
        nowAz = 0.0;
        nowEl = 0.0;
        return;
    }
    // one source: its direction for this block, the gains interpolated over the block
    double a = az.load(), e = el.load();
    double target = 1.0;
    int step = 0;
    if (static_cast<SceneKind> (k) == SceneKind::Orbit)
    {
        a = a + 360.0 * phase;
        phase += n * dt / kOrbitS;
        phase -= std::floor (phase);
    }
    else if (static_cast<SceneKind> (k) == SceneKind::Around)
    {
        step = static_cast<int> (phase / kAroundStep) % kAroundSteps;
        a = aroundAz (step);
        e = aroundEl (step);
    }
    a = std::remainder (a, 360.0);
    std::array<double, kMaxChannels> next {};
    sh (sceneOrder, a, e, Norm::SN3D, next.data());
    nowAz = a;
    nowEl = e;
    for (int i = 0; i < n; ++i)
    {
        if (static_cast<SceneKind> (k) == SceneKind::Around)
        {
            const double t = std::fmod (phase, kAroundStep);
            target = t < kAroundOn ? 1.0 : 0.0;
            phase += dt;
            if (phase >= kAroundStep * kAroundSteps) phase -= kAroundStep * kAroundSteps;
            if (static_cast<int> (phase / kAroundStep) % kAroundSteps != step) target = 0.0;   // fade out before the next step
        }
        env += std::clamp (target - env, -dt / kFadeS, dt / kFadeS);
        const double v = amp * env * highPass[0].process (pink[0].next (white()));
        const double u = static_cast<double> (i + 1) / n;
        for (int c = 0; c < K; ++c)
            ch[c][i] = v * (gains[static_cast<size_t> (c)] + u * (next[static_cast<size_t> (c)] - gains[static_cast<size_t> (c)]));
    }
    nowOn = env > 0.01;
    gains = next;
}

//==============================================================================
ScenePlayer::~ScenePlayer()
{
    delete pending.exchange (nullptr);
    delete current;
    for (auto& r : retired) delete r.exchange (nullptr);
}

void ScenePlayer::install (std::unique_ptr<SceneFile> f)
{
    latest = f.get();
    clearRequest = false;
    if (auto* old = pending.exchange (f.release())) delete old;     // never taken by the audio thread
}

void ScenePlayer::clear()
{
    latest = nullptr;
    if (auto* old = pending.exchange (nullptr)) delete old;
    clearRequest = true;
}

bool ScenePlayer::retire (SceneFile* f) noexcept
{
    if (f == nullptr) return true;
    for (auto& r : retired)
    {
        SceneFile* expected = nullptr;
        if (r.compare_exchange_strong (expected, f)) return true;
    }
    return false;       // no free slot until the message thread collects: the swap waits
}

void ScenePlayer::collectRetired()
{
    for (auto& r : retired) delete r.exchange (nullptr);
}

void ScenePlayer::render (double* const* ch, int numCh, int n) noexcept
{
    if (clearRequest.load() && retire (current))
    {
        clearRequest = false;
        current = nullptr;
        idx = 0;
    }
    if (pending.load() != nullptr && retire (current))
    {
        current = pending.exchange (nullptr);
        idx = 0;
    }
    for (int c = 0; c < numCh; ++c) std::fill (ch[c], ch[c] + n, 0.0);
    if (current == nullptr || current->ch.empty() || current->ch[0].empty()) { pos = 0.0; return; }
    const auto len = static_cast<long long> (current->ch[0].size());
    const int K = std::min (numCh, static_cast<int> (current->ch.size()));
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < K; ++c) ch[c][i] = current->ch[static_cast<size_t> (c)][static_cast<size_t> (idx)];
        if (++idx >= len) idx = 0;
    }
    pos = static_cast<double> (idx) / current->fs;
}

//==============================================================================
void SceneAnalyzer::prepare (int o)
{
    order = std::clamp (o, 1, kMaxOrder);
    const int K = channelsFor (order);
    const auto w = maxReWeights (order);
    double norm = 0.0;
    for (int n = 0; n <= order; ++n) norm += (2.0 * n + 1.0) * w[static_cast<size_t> (n)];
    beams.assign (static_cast<size_t> (SceneSnapshot::kAz * SceneSnapshot::kEl), {});
    for (int e = 0; e < SceneSnapshot::kEl; ++e)
        for (int a = 0; a < SceneSnapshot::kAz; ++a)
        {
            auto& b = beams[static_cast<size_t> (e * SceneSnapshot::kAz + a)];
            double y[kMaxChannels];
            sh (order, -180.0 + 5.0 * a, -90.0 + 5.0 * e, Norm::SN3D, y);
            // plane wave a = Y(d0) s (SN3D): sum (2n+1) g_n Y(d) . Y(d0) = sum (2n+1) g_n P_n (cos) -> s at d0
            for (int k = 0; k < K; ++k) b[static_cast<size_t> (k)] = (2.0 * orderOf (k) + 1.0) * w[static_cast<size_t> (orderOf (k))] * y[k] / norm;
        }
    cov.assign (static_cast<size_t> (K * K), 0.0);
}

void SceneAnalyzer::analyse (const float* const* ch, int frames, SceneSnapshot& out)
{
    const int K = channelsFor (order);
    out.order = order;
    out.frames = frames;
    out.mapDb.assign (static_cast<size_t> (SceneSnapshot::kAz * SceneSnapshot::kEl), -60.0f);
    if (frames <= 0) { out.valid = false; return; }
    std::fill (cov.begin(), cov.end(), 0.0);
    for (int i = 0; i < frames; ++i)
        for (int a = 0; a < K; ++a)
        {
            const double va = ch[a][i];
            if (va == 0.0) continue;
            for (int b = a; b < K; ++b) cov[static_cast<size_t> (a * K + b)] += va * ch[b][i];
        }
    for (int a = 0; a < K; ++a)
        for (int b = a; b < K; ++b)
        {
            cov[static_cast<size_t> (a * K + b)] /= frames;
            cov[static_cast<size_t> (b * K + a)] = cov[static_cast<size_t> (a * K + b)];
        }
    const double w2 = cov[0];
    out.wRmsDb = 10.0 * std::log10 (std::max (1e-20, w2));
    // first order: W, Y, Z, X (ACN 0..3, SN3D)
    const double ix = cov[static_cast<size_t> (0 * K + 3)], iy = cov[static_cast<size_t> (0 * K + 1)], iz = cov[static_cast<size_t> (0 * K + 2)];
    const double v2 = cov[static_cast<size_t> (1 * K + 1)] + cov[static_cast<size_t> (2 * K + 2)] + cov[static_cast<size_t> (3 * K + 3)];
    const double energy = 0.5 * (w2 + v2);
    const double inten = std::sqrt (ix * ix + iy * iy + iz * iz);
    out.energyDb = 10.0 * std::log10 (std::max (1e-20, energy));
    out.diffuseness = energy > 1e-20 ? std::clamp (1.0 - inten / energy, 0.0, 1.0) : 1.0;
    angles ({ ix, iy, iz }, out.doaAz, out.doaEl);
    // steered-response power on the grid
    double best = 1e-30;
    int bestIdx = 0;
    std::vector<double> p (beams.size());
    for (size_t d = 0; d < beams.size(); ++d)
    {
        const auto& b = beams[d];
        double s = 0.0;
        for (int a = 0; a < K; ++a)
        {
            double t = 0.0;
            for (int c = 0; c < K; ++c) t += cov[static_cast<size_t> (a * K + c)] * b[static_cast<size_t> (c)];
            s += b[static_cast<size_t> (a)] * t;
        }
        p[d] = std::max (0.0, s);
        if (p[d] > best) { best = p[d]; bestIdx = static_cast<int> (d); }
    }
    for (size_t d = 0; d < beams.size(); ++d)
        out.mapDb[d] = static_cast<float> (std::max (-60.0, 10.0 * std::log10 (std::max (1e-30, p[d] / best))));
    out.peakAz = -180.0 + 5.0 * (bestIdx % SceneSnapshot::kAz);
    out.peakEl = -90.0 + 5.0 * (bestIdx / SceneSnapshot::kAz);
    out.valid = w2 > 1e-14;
}

} // namespace mateo::ambi
