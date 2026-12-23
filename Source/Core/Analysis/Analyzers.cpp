// Mateo Infinity Pro - ANALYZER LAB
#include "Analyzers.h"
#include "../Common/MathUtil.h"

#include <algorithm>
#include <cmath>

namespace mateo::analysis
{

//==============================================================================
void StereoRing::prepare (int capacityPow2)
{
    int c = 1024;
    while (c < capacityPow2) c <<= 1;
    a.assign (static_cast<size_t> (c), 0.0f);
    b.assign (static_cast<size_t> (c), 0.0f);
    mask = c - 1;
    w = 0;
    rd = 0;
    lost = 0;
}

int StereoRing::available() const noexcept
{
    return (w.load (std::memory_order_acquire) - rd.load (std::memory_order_acquire)) & 0x7fffffff;
}

void StereoRing::push (const double* l, const double* r, int n) noexcept
{
    if (mask == 0) return;
    const int wi = w.load (std::memory_order_relaxed);
    const int used = (wi - rd.load (std::memory_order_acquire)) & 0x7fffffff;
    const int room = mask + 1 - used;
    const int m = std::min (n, room);
    for (int i = 0; i < m; ++i)
    {
        a[static_cast<size_t> ((wi + i) & mask)] = static_cast<float> (l[i]);
        b[static_cast<size_t> ((wi + i) & mask)] = static_cast<float> (r[i]);
    }
    if (m < n) lost.fetch_add (n - m, std::memory_order_relaxed);
    w.store ((wi + m) & 0x7fffffff, std::memory_order_release);
}

int StereoRing::pop (float* l, float* r, int max) noexcept
{
    if (mask == 0) return 0;
    const int ri = rd.load (std::memory_order_relaxed);
    const int m = std::min (max, (w.load (std::memory_order_acquire) - ri) & 0x7fffffff);
    for (int i = 0; i < m; ++i)
    {
        l[i] = a[static_cast<size_t> ((ri + i) & mask)];
        r[i] = b[static_cast<size_t> ((ri + i) & mask)];
    }
    rd.store ((ri + m) & 0x7fffffff, std::memory_order_release);
    return m;
}

//==============================================================================
void MultiRing::prepare (int channels, int capacityPow2)
{
    int c = 1024;
    while (c < capacityPow2) c <<= 1;
    chans = std::clamp (channels, 1, kMaxChannels);
    data.assign (static_cast<size_t> (c) * static_cast<size_t> (chans), 0.0f);
    mask = c - 1;
    w = 0;
    rd = 0;
    lost = 0;
}

int MultiRing::available() const noexcept
{
    return (w.load (std::memory_order_acquire) - rd.load (std::memory_order_acquire)) & 0x7fffffff;
}

void MultiRing::push (const double* const* ch, int numCh, int n) noexcept
{
    if (mask == 0) return;
    const int wi = w.load (std::memory_order_relaxed);
    const int used = (wi - rd.load (std::memory_order_acquire)) & 0x7fffffff;
    const int m = std::min (n, mask + 1 - used);
    const int k = std::min (numCh, chans);
    for (int i = 0; i < m; ++i)
    {
        float* f = data.data() + static_cast<size_t> ((wi + i) & mask) * static_cast<size_t> (chans);
        for (int c = 0; c < k; ++c) f[c] = static_cast<float> (ch[c][i]);
        for (int c = k; c < chans; ++c) f[c] = 0.0f;
    }
    if (m < n) lost.fetch_add (n - m, std::memory_order_relaxed);
    w.store ((wi + m) & 0x7fffffff, std::memory_order_release);
}

int MultiRing::pop (float* const* out, int max) noexcept
{
    if (mask == 0) return 0;
    const int ri = rd.load (std::memory_order_relaxed);
    const int m = std::min (max, (w.load (std::memory_order_acquire) - ri) & 0x7fffffff);
    for (int i = 0; i < m; ++i)
    {
        const float* f = data.data() + static_cast<size_t> ((ri + i) & mask) * static_cast<size_t> (chans);
        for (int c = 0; c < chans; ++c) out[c][i] = f[c];
    }
    rd.store ((ri + m) & 0x7fffffff, std::memory_order_release);
    return m;
}

//==============================================================================
void SpectrumAnalyzer::prepare (double rate, int n, Window w)
{
    fs = rate;
    size = 4096;
    while (size < n && size < 65536) size <<= 1;
    hop = size / 4;
    win.resize (static_cast<size_t> (size));
    for (int i = 0; i < size; ++i)
    {
        const double x = constants::twoPi * i / size;
        double v = 0.0;
        switch (w)
        {
            case Window::Hann: v = 0.5 - 0.5 * std::cos (x); break;
            case Window::BlackmanHarris: v = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x); break;
            case Window::FlatTop: v = 0.21557895 - 0.41663158 * std::cos (x) + 0.277263158 * std::cos (2 * x) - 0.083578947 * std::cos (3 * x) + 0.006947368 * std::cos (4 * x); break;
        }
        win[static_cast<size_t> (i)] = v;
    }
    double s1 = 0.0, s2 = 0.0;
    for (double v : win) { s1 += v; s2 += v * v; }
    coherentGain = s1;
    sumW2 = s2;
    enbw = size * s2 / (s1 * s1);
    fft.prepare (size);
    buf.assign (static_cast<size_t> (size), 0.0);
    work.assign (static_cast<size_t> (size), 0.0);
    spec.assign (static_cast<size_t> (size / 2 + 1), {});
    scratch.assign (static_cast<size_t> (size / 2), {});
    reset();
}

void SpectrumAnalyzer::reset()
{
    avg.assign (static_cast<size_t> (size / 2 + 1), 0.0);
    peak.assign (static_cast<size_t> (size / 2 + 1), 0.0);
    last.assign (static_cast<size_t> (size / 2 + 1), 0.0);
    std::fill (buf.begin(), buf.end(), 0.0);
    fill = 0;
    frameCount = 0;
    received = 0;
}

void SpectrumAnalyzer::frame()
{
    for (int i = 0; i < size; ++i) work[static_cast<size_t> (i)] = buf[static_cast<size_t> (i)] * win[static_cast<size_t> (i)];
    fft.forward (work.data(), spec.data(), scratch.data());
    // exponential averaging; at the start the plain mean of the frames so far (no fade-in from zero)
    double alpha = avgSeconds > 0.0 ? std::exp (-hop / (avgSeconds * fs)) : 0.0;
    alpha = std::min (alpha, frameCount / (frameCount + 1.0));
    for (size_t k = 0; k < spec.size(); ++k)
    {
        const double p = std::norm (spec[k]);
        last[k] = p;
        avg[k] = frameCount == 0 ? p : alpha * avg[k] + (1.0 - alpha) * p;
        peak[k] = std::max (peak[k], p);
    }
    ++frameCount;
}

void SpectrumAnalyzer::push (const double* x, int n)
{
    if (size == 0) return;
    for (int i = 0; i < n; ++i)
    {
        buf[static_cast<size_t> (size - hop + fill)] = x[i];
        ++received;
        if (++fill == hop)
        {
            if (received >= size) frame();        // only whole windows of signal
            std::copy (buf.begin() + hop, buf.end(), buf.begin());
            fill = 0;
        }
    }
}

void SpectrumAnalyzer::push (const float* x, int n)
{
    double tmp[512];
    for (int off = 0; off < n; off += 512)
    {
        const int m = std::min (512, n - off);
        for (int i = 0; i < m; ++i) tmp[i] = x[off + i];
        push (tmp, m);
    }
}

std::vector<double> SpectrumAnalyzer::sineDb (bool peakHold) const
{
    const auto& p = peakHold ? peak : avg;
    std::vector<double> out (p.size());
    for (size_t k = 0; k < p.size(); ++k)
    {
        const double c = (k == 0 || k == p.size() - 1) ? 1.0 : 2.0;
        out[k] = 10.0 * std::log10 (std::max (1e-30, c * c * p[k] / (coherentGain * coherentGain)));
    }
    return out;
}

namespace
{
    std::vector<double> bands (const std::vector<double>& p, double fs, int size, double sumW2, const std::vector<double>& centres, double fraction)
    {
        std::vector<double> out;
        out.reserve (centres.size());
        const double half = std::pow (2.0, 0.5 / fraction), bin = fs / size;
        for (double fc : centres)
        {
            const double lo = fc / half, hi = fc * half;
            double ms = 0.0;
            // fractional bins at the edges: each bin covers +-half a bin around its centre
            const int k0 = std::max (0, static_cast<int> (std::floor (lo / bin - 0.5))), k1 = std::min (static_cast<int> (p.size()) - 1, static_cast<int> (std::ceil (hi / bin + 0.5)));
            for (int k = k0; k <= k1; ++k)
            {
                const double a = std::max (lo, (k - 0.5) * bin), b = std::min (hi, (k + 0.5) * bin);
                if (b <= a) continue;
                const double c = (k == 0 || k == static_cast<int> (p.size()) - 1) ? 1.0 : 2.0;
                ms += (b - a) / bin * c * p[static_cast<size_t> (k)] / (size * sumW2);
            }
            out.push_back (10.0 * std::log10 (std::max (1e-30, 2.0 * ms)));
        }
        return out;
    }
}

std::vector<double> SpectrumAnalyzer::bandDb (const std::vector<double>& centres, double fraction, bool peakHold) const
{
    return bands (peakHold ? peak : avg, fs, size, sumW2, centres, fraction);
}

std::vector<double> SpectrumAnalyzer::lastFrameBandDb (const std::vector<double>& centres, double fraction) const
{
    return bands (last, fs, size, sumW2, centres, fraction);
}

std::vector<double> octaveCentres (double f1, double f2, double fraction)
{
    std::vector<double> c;
    const int k0 = static_cast<int> (std::ceil (fraction * std::log2 (f1 / 1000.0) - 1e-9));
    const int k1 = static_cast<int> (std::floor (fraction * std::log2 (f2 / 1000.0) + 1e-9));
    for (int k = k0; k <= k1; ++k) c.push_back (1000.0 * std::pow (2.0, k / fraction));
    return c;
}

//==============================================================================
void StereoAnalyzer::prepare (double rate, double integrationS)
{
    fs = rate;
    a = std::exp (-1.0 / (integrationS * rate));
    const auto lp250 = dsp::rbj::design (dsp::rbj::Type::LowPass, 250.0, 0.70710678, 0.0, fs);
    const auto hp250 = dsp::rbj::design (dsp::rbj::Type::HighPass, 250.0, 0.70710678, 0.0, fs);
    const auto lp4k = dsp::rbj::design (dsp::rbj::Type::LowPass, 4000.0, 0.70710678, 0.0, fs);
    const auto hp4k = dsp::rbj::design (dsp::rbj::Type::HighPass, 4000.0, 0.70710678, 0.0, fs);
    for (auto* f : { &lowL, &lowR }) for (auto& q : *f) q.set (lp250);
    for (auto* f : { &highL, &highR }) for (auto& q : *f) q.set (hp4k);
    for (auto* f : { &midL, &midR }) { (*f)[0].set (hp250); (*f)[1].set (hp250); (*f)[2].set (lp4k); (*f)[3].set (lp4k); }
    reset();
}

void StereoAnalyzer::reset()
{
    ll.fill (0.0);
    rr.fill (0.0);
    lr.fill (0.0);
    mm = ss = 0.0;
    for (auto* f : { &lowL, &lowR, &highL, &highR }) for (auto& q : *f) q.reset();
    for (auto* f : { &midL, &midR }) for (auto& q : *f) q.reset();
    points.clear();
    decim = 0;
}

void StereoAnalyzer::sample (double l, double r)
{
    double vl[4] = { l, l, l, l }, vr[4] = { r, r, r, r };
    for (auto& q : lowL) vl[1] = q.process (vl[1]);
    for (auto& q : lowR) vr[1] = q.process (vr[1]);
    for (auto& q : midL) vl[2] = q.process (vl[2]);
    for (auto& q : midR) vr[2] = q.process (vr[2]);
    for (auto& q : highL) vl[3] = q.process (vl[3]);
    for (auto& q : highR) vr[3] = q.process (vr[3]);
    for (size_t i = 0; i < 4; ++i)
    {
        ll[i] = a * ll[i] + (1.0 - a) * vl[i] * vl[i];
        rr[i] = a * rr[i] + (1.0 - a) * vr[i] * vr[i];
        lr[i] = a * lr[i] + (1.0 - a) * vl[i] * vr[i];
    }
    const double m = 0.5 * (l + r), s = 0.5 * (l - r);
    mm = a * mm + (1.0 - a) * m * m;
    ss = a * ss + (1.0 - a) * s * s;
    if (++decim >= 4)
    {
        decim = 0;
        points.push_back ({ static_cast<float> ((l + r) * 0.70710678), static_cast<float> ((l - r) * 0.70710678) });
        if (points.size() > 1024) points.pop_front();
    }
}

void StereoAnalyzer::push (const double* l, const double* r, int n) { for (int i = 0; i < n; ++i) sample (l[i], r[i]); }
void StereoAnalyzer::push (const float* l, const float* r, int n) { for (int i = 0; i < n; ++i) sample (l[i], r[i]); }

double StereoAnalyzer::corrOf (int i) const noexcept
{
    const auto k = static_cast<size_t> (i);
    const double d = ll[k] * rr[k];
    return d > 1e-24 ? std::clamp (lr[k] / std::sqrt (d), -1.0, 1.0) : 0.0;
}

double StereoAnalyzer::balanceDb() const noexcept { return 10.0 * std::log10 (std::max (1e-30, ll[0]) / std::max (1e-30, rr[0])); }
double StereoAnalyzer::widthDb() const noexcept { return 10.0 * std::log10 (std::max (1e-30, ss) / std::max (1e-30, mm)); }
double StereoAnalyzer::monoDb() const noexcept { return 10.0 * std::log10 (std::max (1e-30, mm) / std::max (1e-30, 0.5 * (ll[0] + rr[0]))); }

//==============================================================================
void DynamicsAnalyzer::prepare (double rate)
{
    fs = rate;
    meter.prepare (rate, 2);
    bl.assign (4096, 0.0);
    br.assign (4096, 0.0);
    reset();
}

void DynamicsAnalyzer::reset()
{
    meter.requestReset();
    peakDb = -200.0;
    sumSq = 0.0;
    count = 0;
    sinceHist = 0;
    hist.clear();
    tp3.fill (-200.0);
    tpPos = 0;
}

void DynamicsAnalyzer::push (const float* l, const float* r, int n)
{
    const int histStep = static_cast<int> (fs * 0.1);
    for (int off = 0; off < n;)
    {
        const int m = std::min ({ n - off, 4096, histStep - sinceHist });
        double pk = 0.0;
        for (int i = 0; i < m; ++i)
        {
            const double x = l[off + i], y = r[off + i];
            bl[static_cast<size_t> (i)] = x;
            br[static_cast<size_t> (i)] = y;
            pk = std::max ({ pk, std::abs (x), std::abs (y) });
            sumSq += x * x + y * y;
        }
        count += 2 * m;
        if (pk > 0.0) peakDb = std::max (peakDb, 20.0 * std::log10 (pk));
        const double* ptr[2] = { bl.data(), br.data() };
        meter.process (ptr, 2, m);
        sinceHist += m;
        if (sinceHist >= histStep)
        {
            sinceHist = 0;
            const double st = meter.shortTerm();
            // the meter closed its 100 ms block together with this one
            tp3[static_cast<size_t> (tpPos)] = meter.truePeakRecentDb();
            tpPos = (tpPos + 1) % 30;
            hist.push_back (std::isfinite (st) ? std::max (st, -70.0) : -70.0);
            if (hist.size() > 6000) hist.erase (hist.begin());
        }
        off += m;
    }
}

double DynamicsAnalyzer::rmsDb() const noexcept
{
    return count > 0 && sumSq > 0.0 ? 10.0 * std::log10 (2.0 * sumSq / static_cast<double> (count)) : -200.0;
}

double DynamicsAnalyzer::plrDb() const noexcept
{
    const double i = meter.integrated(), t = meter.truePeakDb();
    return std::isfinite (i) && std::isfinite (t) && i > -70.0 ? t - i : 0.0;
}

double DynamicsAnalyzer::psrDb() const noexcept
{
    const double s = meter.shortTerm(), t = *std::max_element (tp3.begin(), tp3.end());
    return std::isfinite (s) && std::isfinite (t) && s > -70.0 && t > -150.0 ? t - s : 0.0;
}

//==============================================================================
void Spectrogram::prepare (int rows, int columns, double f1, double f2)
{
    nr = std::max (8, rows);
    nc = std::max (8, columns);
    hz.resize (static_cast<size_t> (nr));
    for (int i = 0; i < nr; ++i) hz[static_cast<size_t> (i)] = f1 * std::pow (f2 / f1, i / static_cast<double> (nr - 1));
    fraction = nr / std::log2 (f2 / f1);
    data.assign (static_cast<size_t> (nr) * static_cast<size_t> (nc), -140.0f);
    head = 0;
}

void Spectrogram::add (const SpectrumAnalyzer& a)
{
    if (nr == 0) return;
    const auto v = a.lastFrameBandDb (hz, std::max (1.0, fraction));
    for (int i = 0; i < nr; ++i) data[static_cast<size_t> (head) * static_cast<size_t> (nr) + static_cast<size_t> (i)] = static_cast<float> (v[static_cast<size_t> (i)]);
    head = (head + 1) % nc;
}

float Spectrogram::at (int column, int row) const noexcept
{
    const int c = (head + column) % nc;
    return data[static_cast<size_t> (c) * static_cast<size_t> (nr) + static_cast<size_t> (row)];
}

} // namespace mateo::analysis
