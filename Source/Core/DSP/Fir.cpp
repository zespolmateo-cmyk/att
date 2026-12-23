// Mateo Infinity Pro - FIR filters, real FFT and partitioned convolution
#include "Fir.h"
#include "../Common/MathUtil.h"

#include <algorithm>
#include <cmath>

namespace mateo::dsp
{

using cd = std::complex<double>;

void RealFft::prepare (int size)
{
    n = std::max (4, size);
    h = n / 2;
    rev.assign (static_cast<size_t> (h), 0);
    int bits = 0;
    while ((1 << bits) < h) ++bits;
    for (int i = 0; i < h; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        rev[static_cast<size_t> (i)] = r;
    }
    tw.resize (static_cast<size_t> (std::max (1, h / 2)));
    for (int k = 0; k < std::max (1, h / 2); ++k)
        tw[static_cast<size_t> (k)] = std::polar (1.0, -constants::twoPi * k / h);
    split.resize (static_cast<size_t> (h));
    for (int k = 0; k < h; ++k)
        split[static_cast<size_t> (k)] = std::polar (1.0, -constants::twoPi * k / n);
    scratch.assign (static_cast<size_t> (h), cd {});
}

void RealFft::fftHalf (cd* a, bool inv) const noexcept
{
    for (int i = 0; i < h; ++i)
    {
        const int r = rev[static_cast<size_t> (i)];
        if (i < r) std::swap (a[i], a[r]);
    }
    for (int len = 2; len <= h; len <<= 1)
    {
        const int half = len / 2, step = h / len;
        for (int i = 0; i < h; i += len)
            for (int j = 0; j < half; ++j)
            {
                const cd w = inv ? std::conj (tw[static_cast<size_t> (j * step)]) : tw[static_cast<size_t> (j * step)];
                const cd& b = a[i + j + half];
                const double vr = b.real() * w.real() - b.imag() * w.imag();
                const double vi = b.real() * w.imag() + b.imag() * w.real();
                const cd u = a[i + j];
                a[i + j] = cd (u.real() + vr, u.imag() + vi);
                a[i + j + half] = cd (u.real() - vr, u.imag() - vi);
            }
    }
}

void RealFft::forward (const double* in, cd* out) const noexcept
{
    forward (in, out, scratch.data());
}

void RealFft::forward (const double* in, cd* out, cd* z) const noexcept
{
    for (int m = 0; m < h; ++m) z[m] = cd (in[2 * m], in[2 * m + 1]);
    fftHalf (z, false);
    for (int k = 0; k <= h; ++k)
    {
        const cd zk = z[k % h], zc = std::conj (z[(h - k) % h]);
        const cd e = 0.5 * (zk + zc);
        const cd o = cd (0.0, -0.5) * (zk - zc);
        const cd w = k < h ? split[static_cast<size_t> (k)] : cd (-1.0, 0.0);
        out[k] = e + w * o;
    }
}

void RealFft::inverse (const cd* in, double* out, cd* z) const noexcept
{
    for (int k = 0; k < h; ++k)
    {
        const cd xk = in[k], xc = std::conj (in[h - k]);
        const cd e = 0.5 * (xk + xc);
        const cd o = 0.5 * (xk - xc) * std::conj (split[static_cast<size_t> (k)]);
        z[k] = e + cd (0.0, 1.0) * o;
    }
    fftHalf (z, true);
    const double s = 1.0 / h;
    for (int m = 0; m < h; ++m)
    {
        out[2 * m] = z[m].real() * s;
        out[2 * m + 1] = z[m].imag() * s;
    }
}

std::vector<double> linearPhaseFir (const std::function<double (double)>& magDb, double fs, int taps)
{
    // frequency sampling on a grid 4x finer than the filter, zero phase, then a window that keeps
    // the middle untouched and only tapers the outer quarter on each side (Tukey 0.5)
    const int m = taps * 4;
    RealFft fft (m);
    std::vector<cd> spec (static_cast<size_t> (m / 2 + 1));
    for (int k = 0; k <= m / 2; ++k)
        spec[static_cast<size_t> (k)] = cd (std::pow (10.0, magDb (fs * k / m) / 20.0), 0.0);
    std::vector<double> zp (static_cast<size_t> (m));
    std::vector<cd> work (static_cast<size_t> (m / 2));
    fft.inverse (spec.data(), zp.data(), work.data());
    std::vector<double> out (static_cast<size_t> (taps), 0.0);
    const int c = taps / 2;
    const double taper = 0.5;                    // fraction of each half that is tapered
    for (int i = 1; i < taps; ++i)
    {
        const int k = i - c;                     // -c+1 .. c-1 (symmetric; tap 0 stays 0)
        const double r = std::abs (k) / static_cast<double> (c);
        double w = 1.0;
        if (r > 1.0 - taper) w = 0.5 * (1.0 + std::cos (constants::pi * (r - (1.0 - taper)) / taper));
        // the zero-phase response is even; averaging both sides makes the FIR exactly symmetric
        const double v = 0.5 * (zp[static_cast<size_t> ((k + m) % m)] + zp[static_cast<size_t> ((m - k) % m)]);
        out[static_cast<size_t> (i)] = w * v;
    }
    return out;
}

cd firResponse (const std::vector<double>& t, double hz, double fs)
{
    const double w = -constants::twoPi * hz / fs;
    cd s {}, step = std::polar (1.0, w), z (1.0, 0.0);
    for (size_t i = 0; i < t.size(); ++i)
    {
        s += t[i] * z;
        z *= step;
        if ((i & 1023) == 1023) z = std::polar (1.0, w * static_cast<double> (i + 1));   // keep the phasor exact
    }
    return s;
}

double firMagnitudeError (const std::vector<double>& t, const std::function<double (double)>& magDb, double fs, double fLo, double fHi)
{
    double worst = 0.0;
    for (double f = fLo; f <= fHi * 1.0001; f *= std::pow (2.0, 1.0 / 24.0))
    {
        const double got = 20.0 * std::log10 (std::max (std::abs (firResponse (t, f, fs)), 1e-12));
        worst = std::max (worst, std::abs (got - magDb (f)));
    }
    return worst;
}

void FirPartitions::make (const std::vector<double>& taps, int partitionSize, const RealFft& fft2p)
{
    partSize = partitionSize;
    parts = static_cast<int> ((taps.size() + static_cast<size_t> (partSize) - 1) / static_cast<size_t> (partSize));
    const auto bins = static_cast<size_t> (partSize + 1);
    spectra.assign (static_cast<size_t> (parts) * bins, cd {});
    std::vector<double> frame (static_cast<size_t> (2 * partSize), 0.0);
    std::vector<cd> work (static_cast<size_t> (partSize));
    for (int k = 0; k < parts; ++k)
    {
        std::fill (frame.begin(), frame.end(), 0.0);
        for (int i = 0; i < partSize; ++i)
        {
            const auto t = static_cast<size_t> (k * partSize + i);
            if (t < taps.size()) frame[static_cast<size_t> (i)] = taps[t];
        }
        fft2p.forward (frame.data(), spectra.data() + static_cast<size_t> (k) * bins, work.data());
    }
}

void PartitionedConvolver::prepare (int partitionSize, int maxParts)
{
    p = std::max (4, partitionSize);
    maxP = std::max (1, maxParts);
    inFrame.assign (static_cast<size_t> (2 * p), 0.0);
    timeBuf.assign (static_cast<size_t> (2 * p), 0.0);
    outBlock.assign (static_cast<size_t> (p), 0.0);
    inBlock.assign (static_cast<size_t> (p), 0.0);
    fdl.assign (static_cast<size_t> (maxP) * static_cast<size_t> (p + 1), cd {});
    acc.assign (static_cast<size_t> (p + 1), cd {});
    work.assign (static_cast<size_t> (p), cd {});
    fill = head = 0;
}

void PartitionedConvolver::reset() noexcept
{
    std::fill (inFrame.begin(), inFrame.end(), 0.0);
    std::fill (outBlock.begin(), outBlock.end(), 0.0);
    std::fill (inBlock.begin(), inBlock.end(), 0.0);
    std::fill (fdl.begin(), fdl.end(), cd {});
    fill = head = 0;
}

void PartitionedConvolver::runBlock (const FirPartitions& f, const RealFft& fft) noexcept
{
    const auto bins = static_cast<size_t> (p + 1);
    // overlap-save frame: previous block, then the new one
    std::copy (inFrame.begin() + p, inFrame.end(), inFrame.begin());
    std::copy (inBlock.begin(), inBlock.end(), inFrame.begin() + p);
    cd* slot = fdl.data() + static_cast<size_t> (head) * bins;
    fft.forward (inFrame.data(), slot, work.data());

    std::fill (acc.begin(), acc.end(), cd {});
    const int parts = std::min (f.parts, maxP);
    double* a = reinterpret_cast<double*> (acc.data());
    for (int k = 0; k < parts; ++k)
    {
        int s = head - k;
        if (s < 0) s += maxP;
        const double* x = reinterpret_cast<const double*> (fdl.data() + static_cast<size_t> (s) * bins);
        const double* hh = reinterpret_cast<const double*> (f.spectra.data() + static_cast<size_t> (k) * bins);
        for (size_t b = 0; b < 2 * bins; b += 2)
        {
            const double xr = x[b], xi = x[b + 1], hr = hh[b], hi = hh[b + 1];
            a[b] += xr * hr - xi * hi;
            a[b + 1] += xr * hi + xi * hr;
        }
    }
    fft.inverse (acc.data(), timeBuf.data(), work.data());
    std::copy (timeBuf.begin() + p, timeBuf.end(), outBlock.begin());
    head = (head + 1) % maxP;
}

void PartitionedConvolver::process (const FirPartitions& f, const RealFft& fft, double* x, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        inBlock[static_cast<size_t> (fill)] = x[i];
        x[i] = outBlock[static_cast<size_t> (fill)];
        if (++fill == p)
        {
            runBlock (f, fft);
            fill = 0;
        }
    }
}

//==============================================================================
void MimoFilters::make (const std::vector<std::vector<double>>& taps, int numIns, int numOuts, int partitionSize, const RealFft& fft2p)
{
    ins = numIns;
    outs = numOuts;
    partSize = partitionSize;
    parts = 0;
    f.assign (static_cast<size_t> (ins * outs), FirPartitions {});
    for (int i = 0; i < ins * outs && static_cast<size_t> (i) < taps.size(); ++i)
    {
        f[static_cast<size_t> (i)].make (taps[static_cast<size_t> (i)], partitionSize, fft2p);
        parts = std::max (parts, f[static_cast<size_t> (i)].parts);
    }
}

void MimoConvolver::prepare (int partitionSize, int maxIns, int maxOuts, int maxParts)
{
    p = std::max (4, partitionSize);
    maxI = std::max (1, maxIns);
    maxO = std::max (1, maxOuts);
    maxP = std::max (1, maxParts);
    inBlocks.assign (static_cast<size_t> (maxI * p), 0.0);
    inFrames.assign (static_cast<size_t> (maxI * 2 * p), 0.0);
    outBlocks.assign (static_cast<size_t> (maxO * p), 0.0);
    timeBuf.assign (static_cast<size_t> (2 * p), 0.0);
    fdl.assign (static_cast<size_t> (maxI) * static_cast<size_t> (maxP) * static_cast<size_t> (p + 1), cd {});
    acc.assign (static_cast<size_t> (p + 1), cd {});
    work.assign (static_cast<size_t> (p), cd {});
    fill = head = 0;
}

void MimoConvolver::reset() noexcept
{
    std::fill (inBlocks.begin(), inBlocks.end(), 0.0);
    std::fill (inFrames.begin(), inFrames.end(), 0.0);
    std::fill (outBlocks.begin(), outBlocks.end(), 0.0);
    std::fill (fdl.begin(), fdl.end(), cd {});
    fill = head = 0;
}

void MimoConvolver::runBlock (const MimoFilters& f, const RealFft& fft) noexcept
{
    const auto bins = static_cast<size_t> (p + 1);
    const int ins = std::min (f.ins, maxI), outs = std::min (f.outs, maxO), parts = std::min (f.parts, maxP);
    for (int c = 0; c < ins; ++c)
    {
        double* frame = inFrames.data() + static_cast<size_t> (c * 2 * p);
        std::copy (frame + p, frame + 2 * p, frame);
        std::copy (inBlocks.begin() + c * p, inBlocks.begin() + (c + 1) * p, frame + p);
        fft.forward (frame, fdl.data() + (static_cast<size_t> (c) * static_cast<size_t> (maxP) + static_cast<size_t> (head)) * bins, work.data());
    }
    for (int o = 0; o < outs; ++o)
    {
        std::fill (acc.begin(), acc.end(), cd {});
        double* a = reinterpret_cast<double*> (acc.data());
        for (int c = 0; c < ins; ++c)
        {
            const auto& fp = f.at (c, o);
            for (int k = 0; k < std::min (parts, fp.parts); ++k)
            {
                int sl = head - k;
                if (sl < 0) sl += maxP;
                const double* x = reinterpret_cast<const double*> (fdl.data() + (static_cast<size_t> (c) * static_cast<size_t> (maxP) + static_cast<size_t> (sl)) * bins);
                const double* hh = reinterpret_cast<const double*> (fp.spectra.data() + static_cast<size_t> (k) * bins);
                for (size_t b = 0; b < 2 * bins; b += 2)
                {
                    const double xr = x[b], xi = x[b + 1], hr = hh[b], hi = hh[b + 1];
                    a[b] += xr * hr - xi * hi;
                    a[b + 1] += xr * hi + xi * hr;
                }
            }
        }
        fft.inverse (acc.data(), timeBuf.data(), work.data());
        std::copy (timeBuf.begin() + p, timeBuf.end(), outBlocks.begin() + o * p);
    }
    head = (head + 1) % maxP;
}

void MimoConvolver::process (const MimoFilters& f, const RealFft& fft, const double* const* in, double* const* out, int n) noexcept
{
    const int ins = std::min (f.ins, maxI), outs = std::min (f.outs, maxO);
    int i = 0;
    while (i < n)
    {
        const int m = std::min (n - i, p - fill);
        for (int c = 0; c < ins; ++c) std::copy (in[c] + i, in[c] + i + m, inBlocks.begin() + c * p + fill);
        for (int o = 0; o < outs; ++o) std::copy (outBlocks.begin() + o * p + fill, outBlocks.begin() + o * p + fill + m, out[o] + i);
        fill += m;
        i += m;
        if (fill == p)
        {
            runBlock (f, fft);
            fill = 0;
        }
    }
}

} // namespace mateo::dsp
