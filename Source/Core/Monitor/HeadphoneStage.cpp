// Mateo Infinity Pro - listening on headphones
#include "HeadphoneStage.h"

#include <algorithm>
#include <cmath>

namespace mateo::monitor
{

namespace
{
    int pow2Near (double v) { int p = 16; while (p < static_cast<int> (std::lround (v))) p <<= 1; return p; }
    constexpr double kDown = 0.70710678118654752;   // ITU-R BS.775 downmix of C and the surrounds
}

int HeadphoneStage::earlyPartition (double fs) noexcept { return pow2Near (128.0 * fs / 48000.0 * 0.95); }
int HeadphoneStage::latePartition (double fs) noexcept { return pow2Near (512.0 * fs / 48000.0 * 0.95); }

HeadphoneStage::HeadphoneStage()
{
    fftEarly.prepare (2 * earlyPartition (sampleRate));
    fftLate.prepare (2 * latePartition (sampleRate));
}

std::vector<std::string> HeadphoneStage::busSpeakers() const
{
    std::vector<std::string> v;
    if (busL >= 0) v.push_back ("L");
    if (busR >= 0) v.push_back ("P");
    if (busC >= 0) v.push_back ("C");
    if (busLs >= 0) v.push_back ("Ls");
    if (busRs >= 0) v.push_back ("Ps");
    return v;
}

void HeadphoneStage::prepare (double fs, int maxBlock, int numChannels, const std::array<ChannelRole, kMaxChannels>& roles)
{
    sampleRate = fs;
    blockMax = std::max (1, maxBlock);
    channels = std::clamp (numChannels, 1, kMaxChannels);
    role = roles;
    busL = busR = busC = busLs = busRs = busLfe = -1;
    for (int c = 0; c < channels; ++c)
    {
        switch (roles[static_cast<size_t> (c)])
        {
            case ChannelRole::Left: if (busL < 0) busL = c; break;
            case ChannelRole::Right: if (busR < 0) busR = c; break;
            case ChannelRole::Centre: if (busC < 0) busC = c; break;
            case ChannelRole::SurroundLeft: if (busLs < 0) busLs = c; break;
            case ChannelRole::SurroundRight: if (busRs < 0) busRs = c; break;
            case ChannelRole::Lfe: if (busLfe < 0) busLfe = c; break;
            default: break;
        }
    }
    const int p1 = earlyPartition (fs), p2 = latePartition (fs);
    fftEarly.prepare (2 * p1);
    fftLate.prepare (2 * p2);
    for (auto& s : convEarly) for (auto& c : s) c.prepare (p1, static_cast<int> (std::ceil (kMaxEarlyS * fs / p1)));
    for (auto& c : convLate) c.prepare (p2, static_cast<int> (std::ceil (kMaxLateS * fs / p2)));
    feeds.assign (kMaxSpeakers, std::vector<double> (static_cast<size_t> (blockMax), 0.0));
    for (auto& e : ear) e.assign (static_cast<size_t> (blockMax), 0.0);
    tmp.assign (static_cast<size_t> (blockMax), 0.0);
    sum.assign (static_cast<size_t> (blockMax), 0.0);
    for (auto& d : latDelay) { d.prepare (p1 + 1); d.setDelay (0); }
    release = std::exp (-1.0 / (0.05 * fs));
    fade.prepare (fs, 10.0);
    std::lock_guard<std::mutex> lk (lock);
    for (auto& s : slots) s = Slot {};
    build (slots[0]);
    slots[0].serial = ++serialCounter;
    middle.store (1);
    front = 0;
    back = 2;
    applied = State {};
    roomInstalled = slots[0].room;
    profileInstalled = slots[0].eq;
    isRunning = isRoom = isEq = false;
    latencyNow = 0;
}

void HeadphoneStage::build (Slot& s) const
{
    s = Slot {};
    s.speakerOf.fill (-1);
    const int p1 = earlyPartition (sampleRate), p2 = latePartition (sampleRate);
    const auto* set = storedRoom.get();
    if (set != nullptr && set->ok() && std::abs (set->fs - sampleRate) < 1.0 && fftEarly.size() == 2 * p1 && fftLate.size() == 2 * p2)
    {
        auto indexOf = [set] (const char* name)
        {
            for (size_t i = 0; i < set->names.size() && i < static_cast<size_t> (kMaxSpeakers); ++i)
                if (set->names[i] == name) return static_cast<int> (i);
            return -1;
        };
        const std::pair<int, const char*> map[] = { { busL, "L" }, { busR, "P" }, { busC, "C" }, { busLs, "Ls" }, { busRs, "Ps" } };
        for (const auto& [bus, name] : map)
            if (bus >= 0)
            {
                const int k = indexOf (name);
                if (k >= 0) { s.speakerOf[static_cast<size_t> (bus)] = k; ++s.speakers; }
            }
        s.centre = indexOf ("C");
        s.left = indexOf ("L");
        s.right = indexOf ("P");
        if (s.speakers > 0)
        {
            const size_t maxEarly = static_cast<size_t> (kMaxEarlyS * sampleRate), maxLate = static_cast<size_t> (kMaxLateS * sampleRate);
            for (size_t k = 0; k < set->early.size() && k < static_cast<size_t> (kMaxSpeakers); ++k)
                for (int e = 0; e < 2; ++e)
                {
                    auto h = set->early[k][static_cast<size_t> (e)];
                    if (h.size() > maxEarly) h.resize (maxEarly);
                    s.early[k][static_cast<size_t> (e)].make (h, p1, fftEarly);
                }
            // the tail runs with long partitions: it starts that much earlier, so the sum stays aligned
            const size_t lead = static_cast<size_t> (p2 - p1);
            for (int e = 0; e < 2; ++e)
            {
                const auto& l = set->late[static_cast<size_t> (e)];
                std::vector<double> h;
                if (l.size() > lead) h.assign (l.begin() + static_cast<long> (lead), l.end());
                if (h.size() > maxLate) h.resize (maxLate);
                if (! h.empty()) s.late[static_cast<size_t> (e)].make (h, p2, fftLate);
            }
            s.room = true;
        }
    }
    if (const auto* p = storedProfile.get())
    {
        std::string err;
        if (p->validate (err))
        {
            s.eqBands = std::min (static_cast<int> (p->bands.size()), kMaxBands);
            for (int b = 0; b < s.eqBands; ++b) s.coeffs[static_cast<size_t> (b)] = dsp::designEqBand (p->bands[static_cast<size_t> (b)], sampleRate);
            s.preamp = std::pow (10.0, p->preampDb / 20.0);
            s.eq = true;
        }
    }
}

void HeadphoneStage::publish()
{
    auto& b = slots[static_cast<size_t> (back)];
    build (b);
    b.serial = ++serialCounter;
    roomInstalled = b.room;
    profileInstalled = b.eq;
    back = middle.exchange (back | kDirty) & 3;
}

void HeadphoneStage::setBrirs (const spatial::BrirSet* set)
{
    std::lock_guard<std::mutex> lk (lock);
    storedRoom = set != nullptr ? std::make_unique<spatial::BrirSet> (*set) : nullptr;
    publish();
}

void HeadphoneStage::setProfile (const headphone::HeadphoneProfile* p)
{
    std::lock_guard<std::mutex> lk (lock);
    storedProfile = p != nullptr ? std::make_unique<headphone::HeadphoneProfile> (*p) : nullptr;
    publish();
}

HeadphoneStage::State HeadphoneStage::desired (const Slot& s, const HeadphoneSettings& st) const noexcept
{
    State d;
    d.on = st.active;
    d.room = d.on && st.virtualRoom && s.room;
    d.eq = d.on && st.eq && s.eq;
    d.latency = d.room ? earlyPartition (sampleRate) : (st.virtualRoom ? std::max (0, st.latency) : 0);
    d.lfe10 = d.room && st.lfePlus10;
    d.serial = (d.room || d.eq) ? s.serial : -1;
    return d;
}

void HeadphoneStage::load (const Slot& s, const State& a) noexcept
{
    for (auto& sp : convEarly) for (auto& c : sp) c.reset();
    for (auto& c : convLate) c.reset();
    for (auto& e : eqFilt)
        for (int b = 0; b < s.eqBands; ++b)
        {
            e[static_cast<size_t> (b)].set (s.coeffs[static_cast<size_t> (b)]);
            e[static_cast<size_t> (b)].reset();
        }
    for (auto& d : latDelay) { d.reset(); d.setDelay (a.room ? 0 : a.latency); }
    limGain = { { 1.0, 1.0 } };
    lfeGain = a.lfe10 ? std::pow (10.0, 0.5) : 1.0;
}

void HeadphoneStage::process (double* const* ch, int numCh, int n, const HeadphoneSettings& st) noexcept
{
    numCh = std::min (numCh, channels);
    if (n > blockMax)
    {
        // longer than prepared: in pieces (the scratch buffers hold one block)
        double* part[kMaxChannels];
        for (int off = 0; off < n; off += blockMax)
        {
            for (int c = 0; c < numCh; ++c) part[c] = ch[c] + off;
            process (part, numCh, std::min (blockMax, n - off), st);
        }
        return;
    }
    const bool dirty = (middle.load() & kDirty) != 0;
    const bool wanted = st.active || st.latency > 0;
    if (! applied.active() && ! wanted && fade.idle())
    {
        if (dirty) front = middle.exchange (front) & 3;
        isRunning = isRoom = isEq = false;
        latencyNow = 0;
        limiterGr = 0.0;
        return;
    }
    const State want = desired (slots[static_cast<size_t> (front)], st);
    // on a stereo bus "headphones" without room, correction and latency do not change a sample:
    // such a switch needs no fade
    const bool stereoBus = channels <= 2;
    auto transparent = [stereoBus] (const State& x) { return ! x.room && ! x.eq && x.latency == 0 && (! x.on || stereoBus); };
    if (fade.idle() && transparent (applied) && transparent (want))
    {
        if (dirty) front = middle.exchange (front) & 3;
        const Slot& ns = slots[static_cast<size_t> (front)];
        const State now = desired (ns, st);
        if (transparent (now)) { applied = now; load (ns, applied); }
    }
    if ((middle.load() & kDirty) != 0 || desired (slots[static_cast<size_t> (front)], st) != applied) fade.request();
    if (fade.readyToSwitch())
    {
        if ((middle.load() & kDirty) != 0) front = middle.exchange (front) & 3;
        const Slot& ns = slots[static_cast<size_t> (front)];
        applied = desired (ns, st);
        load (ns, applied);
        fade.switched();
    }
    const Slot& s = slots[static_cast<size_t> (front)];
    const State& a = applied;
    isRunning = a.on;
    isRoom = a.room;
    isEq = a.eq;
    latencyNow = a.room ? earlyPartition (sampleRate) : a.latency;
    const auto un = static_cast<size_t> (n);
    double minGain = 1.0;

    if (a.on)
    {
        double* e0 = ear[0].data();
        double* e1 = ear[1].data();
        if (a.room)
        {
            for (auto& f : feeds) std::fill (f.begin(), f.begin() + static_cast<long> (un), 0.0);
            for (int c = 0; c < numCh; ++c)
            {
                const int k = s.speakerOf[static_cast<size_t> (c)];
                if (k < 0) continue;
                auto& f = feeds[static_cast<size_t> (k)];
                for (size_t i = 0; i < un; ++i) f[i] += ch[c][i];
            }
            if (busLfe >= 0 && busLfe < numCh)
            {
                const double* x = ch[busLfe];
                if (s.centre >= 0) { auto& f = feeds[static_cast<size_t> (s.centre)]; for (size_t i = 0; i < un; ++i) f[i] += lfeGain * x[i]; }
                else
                    for (int k : { s.left, s.right })
                        if (k >= 0) { auto& f = feeds[static_cast<size_t> (k)]; for (size_t i = 0; i < un; ++i) f[i] += kDown * lfeGain * x[i]; }
            }
            std::fill (e0, e0 + n, 0.0);
            std::fill (e1, e1 + n, 0.0);
            std::fill (sum.begin(), sum.begin() + static_cast<long> (un), 0.0);
            for (int k = 0; k < kMaxSpeakers; ++k)
            {
                if (s.early[static_cast<size_t> (k)][0].empty()) continue;
                const auto& f = feeds[static_cast<size_t> (k)];
                for (size_t i = 0; i < un; ++i) sum[i] += f[i];
                for (int e = 0; e < 2; ++e)
                {
                    std::copy (f.begin(), f.begin() + static_cast<long> (un), tmp.begin());
                    convEarly[static_cast<size_t> (k)][static_cast<size_t> (e)].process (s.early[static_cast<size_t> (k)][static_cast<size_t> (e)], fftEarly, tmp.data(), n);
                    double* out = ear[e].data();
                    for (size_t i = 0; i < un; ++i) out[i] += tmp[i];
                }
            }
            for (int e = 0; e < 2; ++e)
            {
                if (s.late[static_cast<size_t> (e)].empty()) continue;
                std::copy (sum.begin(), sum.begin() + static_cast<long> (un), tmp.begin());
                convLate[static_cast<size_t> (e)].process (s.late[static_cast<size_t> (e)], fftLate, tmp.data(), n);
                double* out = ear[e].data();
                for (size_t i = 0; i < un; ++i) out[i] += tmp[i];
            }
        }
        else
        {
            if (busL >= 0 && busR >= 0 && busL < numCh && busR < numCh)
            {
                std::copy (ch[busL], ch[busL] + n, e0);
                std::copy (ch[busR], ch[busR] + n, e1);
                if (busC >= 0 && busC < numCh) for (int i = 0; i < n; ++i) { e0[i] += kDown * ch[busC][i]; e1[i] += kDown * ch[busC][i]; }
                if (busLs >= 0 && busLs < numCh) for (int i = 0; i < n; ++i) e0[i] += kDown * ch[busLs][i];
                if (busRs >= 0 && busRs < numCh) for (int i = 0; i < n; ++i) e1[i] += kDown * ch[busRs][i];
            }
            else
            {
                std::copy (ch[0], ch[0] + n, e0);
                std::copy (ch[0], ch[0] + n, e1);
            }
            if (a.latency > 0)
                for (int e = 0; e < 2; ++e)
                    for (int i = 0; i < n; ++i) ear[e][static_cast<size_t> (i)] = latDelay[static_cast<size_t> (e)].process (ear[e][static_cast<size_t> (i)]);
        }
        if (a.eq)
            for (int e = 0; e < 2; ++e)
            {
                double* x = ear[e].data();
                for (int i = 0; i < n; ++i) x[i] *= s.preamp;
                for (int b = 0; b < s.eqBands; ++b)
                {
                    auto& f = eqFilt[static_cast<size_t> (e)][static_cast<size_t> (b)];
                    for (int i = 0; i < n; ++i) x[i] = f.process (x[i]);
                }
            }
        if (a.room || a.eq)
        {
            const double ceil = std::pow (10.0, kLimitDbfs / 20.0);
            for (int e = 0; e < 2; ++e)
            {
                double g = limGain[static_cast<size_t> (e)];
                double* x = ear[e].data();
                for (int i = 0; i < n; ++i)
                {
                    const double v = x[i];
                    if (std::abs (v) * g > ceil) g = ceil / std::abs (v);
                    x[i] = v * g;
                    g = 1.0 - (1.0 - g) * release;
                    minGain = std::min (minGain, g);
                }
                limGain[static_cast<size_t> (e)] = g;
            }
        }
        // the ears on L and P, everything else silent
        for (int c = 0; c < numCh; ++c)
        {
            if (c == busL) std::copy (e0, e0 + n, ch[c]);
            else if (c == busR) std::copy (e1, e1 + n, ch[c]);
            else std::fill (ch[c], ch[c] + n, 0.0);
        }
        if (busL < 0 || busR < 0)       // mono bus
            for (int i = 0; i < n; ++i) ch[0][i] = 0.5 * (e0[i] + e1[i]);
    }
    else if (a.latency > 0)
    {
        // the room was announced to the host but cannot be heard (offline export): keep its latency
        for (int c = 0; c < numCh; ++c)
            for (int i = 0; i < n; ++i) ch[c][i] = latDelay[static_cast<size_t> (c)].process (ch[c][i]);
    }
    limiterGr = minGain < 1.0 ? -20.0 * std::log10 (minGain) : 0.0;
    fade.apply (ch, numCh, n);
}

} // namespace mateo::monitor
