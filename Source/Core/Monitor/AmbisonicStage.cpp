// Mateo Infinity Pro - listening to an Ambisonics scene (etap M9)
#include "AmbisonicStage.h"

#include <algorithm>
#include <cmath>

namespace mateo::monitor
{

AmbisonicStage::AmbisonicStage()
{
    fft.prepare (2 * partition (sampleRate));
}

void AmbisonicStage::prepare (double fs, int maxBlock, int ord, int busChannels)
{
    sampleRate = fs;
    blockMax = std::max (1, maxBlock);
    sceneOrder = std::clamp (ord, 1, ambi::kMaxOrder);
    sceneChannels = ambi::channelsFor (sceneOrder);
    busCh = std::clamp (busChannels, 1, kMaxChannels);
    const int p = partition (fs);
    fft.prepare (2 * p);
    conv.prepare (p, sceneChannels, 2, static_cast<int> (std::ceil (kMaxFilterS * fs / p)) + 1);
    a.assign (static_cast<size_t> (kMaxChannels), std::vector<double> (static_cast<size_t> (blockMax), 0.0));
    b.assign (static_cast<size_t> (kMaxChannels), std::vector<double> (static_cast<size_t> (blockMax), 0.0));
    for (auto& d : latDelay) { d.prepare (p + 1); d.setDelay (0); }
    release = std::exp (-1.0 / (0.05 * fs));
    fade.prepare (fs, 10.0);
    rotNow.fill (0.0);
    for (int k = 0; k < kMaxChannels; ++k) rotNow[static_cast<size_t> (k * kMaxChannels + k)] = 1.0;
    rotNext = rotNow;
    rotApplied = {};
    rotIdentity = true;
    std::lock_guard<std::mutex> lk (lock);
    for (auto& s : slots) s = Slot {};
    build (slots[0]);
    slots[0].serial = ++serialCounter;
    middle.store (1);
    front = 0;
    back = 2;
    applied = State {};
    decoderInstalled = slots[0].speakers;
    binauralInstalled = slots[0].binaural;
    profileInstalled = slots[0].eq;
    isRunning = false;
    latencyNow = 0;
    targetNow = -1;
}

void AmbisonicStage::build (Slot& s) const
{
    s = Slot {};
    if (const auto* d = storedDecoder.get())
    {
        s.outs = std::min (d->channels, kMaxChannels);
        for (int r = 0; r < s.outs; ++r)
            for (int k = 0; k < kMaxChannels; ++k)
                s.matrix[static_cast<size_t> (r * kMaxChannels + k)] = k < sceneChannels ? d->matrix[static_cast<size_t> (r * ambi::kMaxChannels + k)] : 0.0;
        s.speakers = s.outs > 0;
    }
    if (const auto* bd = storedBinaural.get())
    {
        const int p = partition (sampleRate);
        if (std::abs (bd->fs - sampleRate) < 1.0 && fft.size() == 2 * p && bd->length > 0)
        {
            const int K = std::min (sceneChannels, ambi::channelsFor (bd->order));
            std::vector<std::vector<double>> taps (static_cast<size_t> (K * 2));
            const auto maxLen = static_cast<size_t> (kMaxFilterS * sampleRate);
            for (int k = 0; k < K; ++k)
                for (int e = 0; e < 2; ++e)
                {
                    auto t = bd->filter (k, e);
                    if (t.size() > maxLen) t.resize (maxLen);
                    taps[static_cast<size_t> (k * 2 + e)] = std::move (t);
                }
            s.bin.make (taps, K, 2, p, fft);
            s.binaural = true;
        }
    }
    if (const auto* p = storedProfile.get())
    {
        std::string err;
        if (p->validate (err))
        {
            s.eqBands = std::min (static_cast<int> (p->bands.size()), kMaxBands);
            for (int i = 0; i < s.eqBands; ++i) s.coeffs[static_cast<size_t> (i)] = dsp::designEqBand (p->bands[static_cast<size_t> (i)], sampleRate);
            s.preamp = std::pow (10.0, p->preampDb / 20.0);
            s.eq = true;
        }
    }
}

void AmbisonicStage::publish()
{
    auto& s = slots[static_cast<size_t> (back)];
    build (s);
    s.serial = ++serialCounter;
    decoderInstalled = s.speakers;
    binauralInstalled = s.binaural;
    profileInstalled = s.eq;
    back = middle.exchange (back | kDirty) & 3;
}

void AmbisonicStage::setDecoder (const ambi::SpeakerDecoder* d)
{
    std::lock_guard<std::mutex> lk (lock);
    storedDecoder = d != nullptr ? std::make_unique<ambi::SpeakerDecoder> (*d) : nullptr;
    publish();
}

void AmbisonicStage::setBinaural (const ambi::BinauralDecoder* bd)
{
    std::lock_guard<std::mutex> lk (lock);
    storedBinaural = bd != nullptr ? std::make_unique<ambi::BinauralDecoder> (*bd) : nullptr;
    publish();
}

void AmbisonicStage::setProfile (const headphone::HeadphoneProfile* p)
{
    std::lock_guard<std::mutex> lk (lock);
    storedProfile = p != nullptr ? std::make_unique<headphone::HeadphoneProfile> (*p) : nullptr;
    publish();
}

AmbisonicStage::State AmbisonicStage::desired (const Slot& s, const AmbiSettings& st) const noexcept
{
    State d;
    const bool phones = st.target == AmbiTarget::Headphones;
    d.on = st.active && (phones ? s.binaural : s.speakers);
    d.target = d.on ? static_cast<int> (st.target) : -1;
    d.eq = d.on && phones && st.eq && s.eq;
    d.latency = d.on ? (phones ? partition (sampleRate) : 0) : std::max (0, st.latency);
    d.format = st.format;
    d.serial = d.on ? s.serial : -1;
    return d;
}

void AmbisonicStage::load (const Slot& s, const State& st) noexcept
{
    conv.reset();
    for (auto& e : eqFilt)
        for (int i = 0; i < s.eqBands; ++i)
        {
            e[static_cast<size_t> (i)].set (s.coeffs[static_cast<size_t> (i)]);
            e[static_cast<size_t> (i)].reset();
        }
    for (auto& d : latDelay) { d.reset(); d.setDelay (st.on ? 0 : st.latency); }
    limGain.fill (1.0);
}

void AmbisonicStage::process (double* const* ch, int numCh, int n, const AmbiSettings& st) noexcept
{
    numCh = std::min (numCh, kMaxChannels);
    if (n > blockMax)
    {
        double* part[kMaxChannels];
        for (int off = 0; off < n; off += blockMax)
        {
            for (int c = 0; c < numCh; ++c) part[c] = ch[c] + off;
            process (part, numCh, std::min (blockMax, n - off), st);
        }
        return;
    }
    if (resetRequest.exchange (false)) load (slots[static_cast<size_t> (front)], applied);
    const bool dirty = (middle.load() & kDirty) != 0;
    const bool wanted = st.active || st.latency > 0;
    if (! applied.active() && ! wanted && fade.idle())
    {
        // off: not a sample is touched
        if (dirty) front = middle.exchange (front) & 3;
        isRunning = false;
        latencyNow = 0;
        targetNow = -1;
        limiterGr = 0.0;
        return;
    }
    if (dirty || desired (slots[static_cast<size_t> (front)], st) != applied) fade.request();
    if (fade.readyToSwitch())
    {
        if ((middle.load() & kDirty) != 0) front = middle.exchange (front) & 3;
        const Slot& ns = slots[static_cast<size_t> (front)];
        applied = desired (ns, st);
        load (ns, applied);
        fade.switched();
    }
    const Slot& s = slots[static_cast<size_t> (front)];
    const State& ap = applied;
    isRunning = ap.on;
    targetNow = ap.target;
    latencyNow = ap.on ? (ap.target == 1 ? partition (sampleRate) : 0) : ap.latency;
    double minGain = 1.0;

    if (ap.on)
    {
        const int K = std::min (sceneChannels, numCh);
        for (int k = 0; k < kMaxChannels; ++k)
        {
            double* x = a[static_cast<size_t> (k)].data();
            if (k < K) std::copy (ch[k], ch[k] + n, x);
            else std::fill (x, x + n, 0.0);
        }
        // 1. input format -> AmbiX
        if (ap.format != ambi::Norm::SN3D)
        {
            double* ptr[kMaxChannels];
            for (int k = 0; k < kMaxChannels; ++k) ptr[k] = a[static_cast<size_t> (k)].data();
            ambi::toSn3dAcn (ptr, sceneOrder, ap.format, n);
        }
        // 2. rotation: the matrix glides from the last one to the new one over the block
        const ambi::Rotation& r = st.rotation;
        const bool changed = r.yaw != rotApplied.yaw || r.pitch != rotApplied.pitch || r.roll != rotApplied.roll;
        if (changed)
        {
            rotator.compute (r, sceneOrder, rotNext.data());
            rotApplied = r;
        }
        if (changed || ! rotIdentity)
        {
            const int Kr = sceneChannels;
            double tmp[kMaxChannels];
            for (int i = 0; i < n; ++i)
            {
                const double u = changed ? static_cast<double> (i + 1) / n : 1.0;
                for (int row = 0; row < Kr; ++row)
                {
                    const double* m0 = rotNow.data() + row * kMaxChannels;
                    const double* m1 = rotNext.data() + row * kMaxChannels;
                    double v = 0.0;
                    for (int c = 0; c < Kr; ++c) v += (m0[c] + u * (m1[c] - m0[c])) * a[static_cast<size_t> (c)][static_cast<size_t> (i)];
                    tmp[row] = v;
                }
                for (int row = 0; row < Kr; ++row) a[static_cast<size_t> (row)][static_cast<size_t> (i)] = tmp[row];
            }
            rotNow = rotNext;
            rotIdentity = r.identity();
        }
        // 3. decoding
        int outs = 0;
        if (ap.target == 1)
        {
            const double* in[kMaxChannels];
            for (int k = 0; k < kMaxChannels; ++k) in[k] = a[static_cast<size_t> (k)].data();
            double* out[2] = { b[0].data(), b[1].data() };
            conv.process (s.bin, fft, in, out, n);
            outs = 2;
            // 4. headphone correction
            if (ap.eq)
                for (int e = 0; e < 2; ++e)
                {
                    double* x = b[static_cast<size_t> (e)].data();
                    for (int i = 0; i < n; ++i) x[i] *= s.preamp;
                    for (int q = 0; q < s.eqBands; ++q)
                    {
                        auto& f = eqFilt[static_cast<size_t> (e)][static_cast<size_t> (q)];
                        for (int i = 0; i < n; ++i) x[i] = f.process (x[i]);
                    }
                }
        }
        else
        {
            outs = std::min (s.outs, numCh);
            for (int o = 0; o < outs; ++o)
            {
                const double* m = s.matrix.data() + o * kMaxChannels;
                double* y = b[static_cast<size_t> (o)].data();
                std::fill (y, y + n, 0.0);
                for (int k = 0; k < sceneChannels; ++k)
                {
                    const double g = m[k];
                    if (g == 0.0) continue;
                    const double* x = a[static_cast<size_t> (k)].data();
                    for (int i = 0; i < n; ++i) y[i] += g * x[i];
                }
            }
        }
        // 5. protective limiter, every output on its own
        const double ceil = std::pow (10.0, kLimitDbfs / 20.0);
        for (int o = 0; o < outs; ++o)
        {
            double g = limGain[static_cast<size_t> (o)], pk = 0.0;
            double* x = b[static_cast<size_t> (o)].data();
            for (int i = 0; i < n; ++i)
            {
                const double v = x[i];
                if (std::abs (v) * g > ceil) g = ceil / std::abs (v);
                x[i] = v * g;
                pk = std::max (pk, std::abs (x[i]));
                g = 1.0 - (1.0 - g) * release;
                minGain = std::min (minGain, g);
            }
            limGain[static_cast<size_t> (o)] = g;
            if (pk > peaks[static_cast<size_t> (o)].load (std::memory_order_relaxed)) peaks[static_cast<size_t> (o)].store (pk, std::memory_order_relaxed);
        }
        for (int c = 0; c < numCh; ++c)
        {
            if (c < outs) std::copy (b[static_cast<size_t> (c)].data(), b[static_cast<size_t> (c)].data() + n, ch[c]);
            else std::fill (ch[c], ch[c] + n, 0.0);
        }
    }
    else if (ap.latency > 0)
    {
        // the binaural latency was announced to the host but nothing may be heard (offline export):
        // the scene goes through untouched, delayed by that latency
        for (int c = 0; c < numCh; ++c)
            for (int i = 0; i < n; ++i) ch[c][i] = latDelay[static_cast<size_t> (c)].process (ch[c][i]);
    }
    limiterGr = minGain < 1.0 ? -20.0 * std::log10 (minGain) : 0.0;
    fade.apply (ch, numCh, n);
}

} // namespace mateo::monitor
