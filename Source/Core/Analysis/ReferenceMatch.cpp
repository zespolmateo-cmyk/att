// Mateo Infinity Pro - Reference Match implementation
#include "ReferenceMatch.h"
#include "../DSP/FFT.h"

#include <algorithm>
#include <cmath>

namespace mateo::analysis
{

const std::vector<double>& compareBandCentres()
{
    static const std::vector<double> c = []
    {
        std::vector<double> v;
        for (double f = 20.0; f <= 20500.0; f *= std::pow (2.0, 1.0 / 6.0)) v.push_back (f);
        return v;
    }();
    return c;
}

//==============================================================================
void SpectrumAverager::prepare (double sampleRate)
{
    fs = sampleRate;
    window = dsp::blackmanHarris (kFft);
    const auto& centres = compareBandCentres();
    bandOfBin.assign (kFft / 2, -1);
    const double edge = std::pow (2.0, 1.0 / 12.0);
    for (int b = 1; b < kFft / 2; ++b)
    {
        const double f = b * fs / kFft;
        for (size_t k = 0; k < centres.size(); ++k)
            if (f >= centres[k] / edge && f < centres[k] * edge) { bandOfBin[static_cast<size_t> (b)] = static_cast<int> (k); break; }
    }
    reset();
}

void SpectrumAverager::reset()
{
    power.assign (compareBandCentres().size(), 0.0);
    count = 0;
}

void SpectrumAverager::addFrame (const float* mid)
{
    std::vector<std::complex<double>> a (kFft);
    for (int i = 0; i < kFft; ++i) a[static_cast<size_t> (i)] = { mid[i] * window[static_cast<size_t> (i)], 0.0 };
    dsp::fft (a);
    for (int b = 1; b < kFft / 2; ++b)
    {
        const int k = bandOfBin[static_cast<size_t> (b)];
        if (k >= 0) power[static_cast<size_t> (k)] += std::norm (a[static_cast<size_t> (b)]);
    }
    ++count;
}

void SpectrumAverager::addSignal (const float* l, const float* r, int n)
{
    std::vector<float> mid (kFft);
    for (int off = 0; off + kFft <= n; off += kFft / 2)
    {
        for (int i = 0; i < kFft; ++i) mid[static_cast<size_t> (i)] = 0.5f * (l[off + i] + (r != nullptr ? r[off + i] : l[off + i]));
        addFrame (mid.data());
    }
}

std::vector<double> SpectrumAverager::bandsDb() const
{
    std::vector<double> out (power.size(), -200.0);
    if (count == 0) return out;
    for (size_t k = 0; k < power.size(); ++k)
        out[k] = power[k] > 0.0 ? 10.0 * std::log10 (power[k] / count) : -200.0;
    return out;
}

//==============================================================================
double ReferenceTrack::regionLufs (double a, double b) const
{
    const int nSub = static_cast<int> (subEnergy.size());
    int s0 = 0, s1 = nSub;
    if (b > a)
    {
        s0 = std::clamp (static_cast<int> (std::floor (a * 10.0)), 0, nSub);
        s1 = std::clamp (static_cast<int> (std::ceil (b * 10.0)), 0, nSub);
    }
    std::vector<double> z;
    for (int i = s0 + 3; i < s1; ++i)
    {
        const double e = 0.25 * (subEnergy[static_cast<size_t> (i)] + subEnergy[static_cast<size_t> (i - 1)]
                                 + subEnergy[static_cast<size_t> (i - 2)] + subEnergy[static_cast<size_t> (i - 3)]);
        if (energyToLufs (e) > -70.0) z.push_back (e);
    }
    if (z.empty()) return kSilenceLufs;
    double sum = 0.0;
    for (double e : z) sum += e;
    const double thr = energyToLufs (sum / static_cast<double> (z.size())) - 10.0;
    double s = 0.0;
    int n = 0;
    for (double e : z)
        if (energyToLufs (e) > thr) { s += e; ++n; }
    return n > 0 ? energyToLufs (s / n) : kSilenceLufs;
}

std::unique_ptr<ReferenceTrack> analyseReference (std::vector<float> l, std::vector<float> r, double fs, std::string name)
{
    auto t = std::make_unique<ReferenceTrack>();
    t->name = std::move (name);
    t->fs = fs;
    if (r.size() != l.size()) r = l;
    t->l = std::move (l);
    t->r = std::move (r);
    const int n = static_cast<int> (t->l.size());

    // 100 ms K-weighted energies (same filters as the live meter)
    dsp::BiquadCoeffs sc, hc;
    kWeighting (fs, sc, hc);
    dsp::Biquad s1[2], s2[2];
    for (int c = 0; c < 2; ++c) { s1[c].set (sc); s2[c].set (hc); }
    const int sub = std::max (1, static_cast<int> (std::lround (fs * 0.1)));
    for (int off = 0; off + sub <= n; off += sub)
    {
        double e = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            const float* x = c == 0 ? t->l.data() : t->r.data();
            for (int i = 0; i < sub; ++i)
            {
                const double y = s2[c].process (s1[c].process (x[off + i]));
                e += y * y;
            }
        }
        t->subEnergy.push_back (e / sub);
    }

    auto meter = std::make_unique<LoudnessMeter>();
    meter->prepare (fs, 2);
    std::vector<double> a (4096), b (4096);
    double sLL = 0.0, sRR = 0.0, sLR = 0.0, sM = 0.0, sS = 0.0;
    for (int off = 0; off < n; off += 4096)
    {
        const int len = std::min (4096, n - off);
        for (int i = 0; i < len; ++i)
        {
            const double x = t->l[static_cast<size_t> (off + i)], y = t->r[static_cast<size_t> (off + i)];
            a[static_cast<size_t> (i)] = x;
            b[static_cast<size_t> (i)] = y;
            sLL += x * x; sRR += y * y; sLR += x * y;
            sM += 0.25 * (x + y) * (x + y);
            sS += 0.25 * (x - y) * (x - y);
        }
        const double* ch[2] = { a.data(), b.data() };
        meter->process (ch, 2, len);
    }
    t->integratedLufs = t->regionLufs (0.0, 0.0);
    t->lra = meter->loudnessRange();
    t->truePeakDb = meter->truePeakDb();
    t->correlation = (sLL > 0.0 && sRR > 0.0) ? sLR / std::sqrt (sLL * sRR) : 1.0;
    t->sideToMidDb = (sM > 0.0 && sS > 0.0) ? 10.0 * std::log10 (sS / sM) : -200.0;

    SpectrumAverager spec;
    spec.prepare (fs);
    spec.addSignal (t->l.data(), t->r.data(), n);
    t->spectrumDb = spec.bandsDb();
    return t;
}

//==============================================================================
ReferencePlayer::~ReferencePlayer()
{
    delete pending.exchange (nullptr);
    delete current;
    collectRetired();
}

void ReferencePlayer::prepare (double fs)
{
    sampleRate = fs;
    smooth = std::exp (-1.0 / (0.3 * fs));          // 300 ms gain smoothing
}

void ReferencePlayer::install (std::unique_ptr<ReferenceTrack> t)
{
    collectRetired();
    auto* raw = t.release();
    latest = raw;
    if (auto* old = pending.exchange (raw)) delete old;   // never seen by the audio thread
    refLufs = raw != nullptr ? raw->integratedLufs : kSilenceLufs;
    loopOn = false;
    loopA = 0.0;
    loopB = 0.0;
}

void ReferencePlayer::clear()
{
    if (auto* old = pending.exchange (nullptr)) delete old;
    latest = nullptr;
    refLufs = kSilenceLufs;
    clearRequested = true;
}

void ReferencePlayer::collectRetired()
{
    for (auto& s : retired)
        if (auto* p = s.exchange (nullptr)) delete p;
}

void ReferencePlayer::retire (ReferenceTrack* t) noexcept
{
    if (t == nullptr) return;
    for (auto& s : retired)
    {
        ReferenceTrack* expected = nullptr;
        if (s.compare_exchange_strong (expected, t)) return;
    }
    // all slots busy: the message thread has not collected for a long time; keep the memory (no free on the audio thread)
}

void ReferencePlayer::setLoop (bool on, double a, double b)
{
    loopA = std::max (0.0, std::min (a, b));
    loopB = std::max (a, b);
    loopOn = on && loopB.load() - loopA.load() > 0.2;
    if (latest != nullptr)
        refLufs = loopOn.load() ? latest->regionLufs (loopA.load(), loopB.load()) : latest->integratedLufs;
}

void ReferencePlayer::render (double* l, double* r, int n, bool advance, bool hostValid, double hostSeconds, double targetLufs) noexcept
{
    if (clearRequested.exchange (false)) { retire (current); current = nullptr; }
    if (auto* p = pending.exchange (nullptr)) { retire (current); current = p; pos = 0.0; snapGain = true; }

    const double seek = seekRequest.exchange (-1.0);
    if (seek >= 0.0) { pos = seek * sampleRate; posSeconds = seek; }

    if (! ready() || ! advance)
    {
        // nothing loaded, or the transport is stopped: silence (the position is kept)
        std::fill (l, l + n, 0.0);
        std::fill (r, r + n, 0.0);
        return;
    }

    const auto& t = *current;
    const double len = static_cast<double> (t.l.size());
    double a = 0.0, b = len;
    if (loopOn.load())
    {
        a = std::clamp (loopA.load() * sampleRate, 0.0, len);
        b = std::clamp (loopB.load() * sampleRate, a + 1.0, len);
    }
    auto wrap = [a, b] (double p) { const double w = b - a; if (p < a || p >= b) p = a + std::fmod (std::fmod (p - a, w) + w, w); return p; };

    if (syncToHost.load() && hostValid) pos = hostSeconds * sampleRate;
    pos = wrap (pos);

    // loudness match: the reference is brought to the loudness of the mix
    if (targetLufs > -70.0) target = targetLufs;
    const double ref = refLufs.load();
    double wantDb = manualOffsetDb.load();
    if (levelMatch.load() && ref > -70.0 && target > -70.0) wantDb += target - ref;
    wantDb = std::clamp (wantDb, -40.0, 30.0);

    const double wantGain = std::pow (10.0, wantDb / 20.0);
    if (snapGain) { gain = wantGain; snapGain = false; }
    for (int i = 0; i < n; ++i)
    {
        gain = wantGain + (gain - wantGain) * smooth;
        const auto idx = static_cast<size_t> (pos);
        l[i] = t.l[idx] * gain;
        r[i] = t.r[idx] * gain;
        pos += 1.0;
        if (pos >= b) pos = a;
    }
    posSeconds = pos / sampleRate;
    gainDbShown = 20.0 * std::log10 (std::max (gain, 1e-10));
}

} // namespace mateo::analysis
