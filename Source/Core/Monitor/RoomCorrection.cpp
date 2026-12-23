// Mateo Infinity Pro - room correction in the monitor chain
#include "RoomCorrection.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mateo::monitor
{

double CorrectionProfile::channelMaxGainDb (const Channel& c, double fs) const
{
    double top = -300.0;
    for (double f = 10.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 24.0))
        top = std::max (top, dsp::eqDb (c.bands, f, fs) + c.gainDb);
    return top;
}

bool CorrectionProfile::validate (std::string& error) const
{
    auto fail = [&error] (const std::string& e) { error = e; return false; };
    if (channels.empty()) return fail ("Profil nie ma żadnego kanału.");
    if (channels.size() > static_cast<size_t> (RoomCorrection::kMaxChannels)) return fail ("Profil ma za dużo kanałów.");
    if (! (bypassMatchDb >= -40.0 && bypassMatchDb <= 6.0)) return fail ("Błędne wyrównanie głośności w profilu.");
    for (const auto& c : channels)
    {
        if (c.bands.size() > static_cast<size_t> (RoomCorrection::kMaxBands)) return fail ("Kanał " + c.speaker + ": za dużo filtrów.");
        for (const auto& b : c.bands)
            if (! (b.type >= 0 && b.type <= 2 && b.hz >= 10.0 && b.hz <= 24000.0 && b.q >= 0.1 && b.q <= 30.0 && b.gainDb >= -30.0 && b.gainDb <= 12.0))
                return fail ("Kanał " + c.speaker + ": filtr poza dozwolonym zakresem.");
        if (! (c.gainDb >= -40.0 && c.gainDb <= RoomCorrection::kMaxGainDb)) return fail ("Kanał " + c.speaker + ": błędne wzmocnienie.");
        if (! (c.delayMs >= 0.0 && c.delayMs <= RoomCorrection::kMaxDelayMs)) return fail ("Kanał " + c.speaker + ": opóźnienie poza zakresem 0-50 ms.");
        if (c.placed && ! (c.az >= -180.0 && c.az <= 180.0 && c.el >= -90.0 && c.el <= 90.0)) return fail ("Kanał " + c.speaker + ": błędne położenie głośnika.");
        const double top = channelMaxGainDb (c);
        if (top > RoomCorrection::kMaxGainDb + 1e-6)
        {
            char buf[64];
            std::snprintf (buf, sizeof (buf), "%.1f", top);
            for (char* c = buf; *c != 0; ++c) if (*c == '.') *c = ',';
            return fail ("Kanał " + c.speaker + " podbija o " + buf + " dB (więcej niż +6 dB) - profil odrzucony dla bezpieczeństwa głośników.");
        }
    }
    for (const auto& b : bass)
        if (! (b.hz >= BassManager::kMinHz && b.hz <= BassManager::kMaxHz && b.phaseMode >= 0 && b.phaseMode <= 2
               && b.subDelayMs >= 0.0 && b.subDelayMs <= BassManager::kMaxDelayMs && b.mainsDelayMs >= 0.0 && b.mainsDelayMs <= BassManager::kMaxDelayMs))
            return fail ("Zgranie subwoofera w profilu jest poza dozwolonym zakresem.");
    return true;
}

bool CorrectionProfile::hasPlacedSystem() const noexcept
{
    int placedCount = 0;
    for (const auto& c : channels)
    {
        if (c.role == ChannelRole::Lfe) continue;
        if (! c.placed) return false;
        ++placedCount;
    }
    return placedCount >= 3;
}

const BassAlignment* CorrectionProfile::alignmentFor (double hz, int phaseMode) const noexcept
{
    for (const auto& b : bass)
        if (std::abs (b.hz - hz) < 0.5 && b.phaseMode == phaseMode) return &b;
    return nullptr;
}

ChannelRole roleForSpeaker (const std::string& n, bool isSub)
{
    if (isSub || n == "SUB" || n == "LFE") return ChannelRole::Lfe;
    if (n == "L") return ChannelRole::Left;
    if (n == "P" || n == "R") return ChannelRole::Right;
    if (n == "C") return ChannelRole::Centre;
    if (n == "Ls" || n == "LS" || n == "Lt") return ChannelRole::SurroundLeft;
    if (n == "Ps" || n == "Rs" || n == "PS" || n == "RS") return ChannelRole::SurroundRight;
    return ChannelRole::Other;
}

bool sameSpeaker (const std::string& a, const std::string& b)
{
    auto canon = [] (std::string n)
    {
        if (n == "SUB" || n == "LFE1") return std::string ("LFE");
        if (n == "R") return std::string ("P");
        if (n.size() > 1 && n[0] == 'R' && n != "R") n[0] = 'P';            // Rs, Rss, Rtf ... -> Ps, Pss, Ptf
        if (n == "LS") return std::string ("Ls");
        if (n == "PS") return std::string ("Ps");
        return n;
    };
    return ! a.empty() && ! b.empty() && canon (a) == canon (b);
}

RoomCorrection::RoomCorrection()
{
    // a profile can be installed before prepare(): the FIR plans exist for the default rate
    fftMixed.prepare (2 * firPartition (PhaseMode::Mixed, sampleRate));
    fftLinear.prepare (2 * firPartition (PhaseMode::Linear, sampleRate));
}

int RoomCorrection::firTaps (PhaseMode m, double fs) noexcept
{
    if (m == PhaseMode::Minimum) return 0;
    const double want = (m == PhaseMode::Mixed ? 4096.0 : 32768.0) * fs / 48000.0;
    int t = 1024;
    while (t < static_cast<int> (std::lround (want)) && t < (m == PhaseMode::Mixed ? 16384 : 65536)) t <<= 1;
    return t;
}

int RoomCorrection::firPartition (PhaseMode m, double fs) noexcept
{
    const int t = firTaps (m, fs);
    return m == PhaseMode::Mixed ? t / 16 : t / 32;
}

int RoomCorrection::firLatencyFor (PhaseMode m, double fs) noexcept
{
    return m == PhaseMode::Minimum ? 0 : firTaps (m, fs) / 2 + firPartition (m, fs);
}

void RoomCorrection::build (Slot& s, const CorrectionProfile* p, PhaseMode m) const
{
    s = Slot {};
    s.mode = m;
    if (p == nullptr) return;
    s.valid = true;
    s.bypassGain = std::pow (10.0, p->bypassMatchDb / 20.0);
    s.bass = p->bass;
    const int maxDelay = static_cast<int> (kMaxDelayMs * 0.001 * sampleRate);
    const int taps = firTaps (m, sampleRate), part = firPartition (m, sampleRate);
    const auto& plan = m == PhaseMode::Linear ? fftLinear : fftMixed;
    // etap M10: every profile channel takes the bus channel of its own name first; then the channels of
    // a classic profile that found no name go by their role (the rule up to version 3.7)
    std::vector<int> target (p->channels.size(), -1);
    for (size_t i = 0; i < p->channels.size(); ++i)
        for (int k = 0; k < channels; ++k)
            if (! s.used[static_cast<size_t> (k)] && sameSpeaker (busName[static_cast<size_t> (k)], p->channels[i].speaker))
            {
                target[i] = k;
                s.used[static_cast<size_t> (k)] = true;
                break;
            }
    for (size_t i = 0; i < p->channels.size(); ++i)
    {
        if (target[i] >= 0) continue;
        for (int k = 0; k < channels; ++k)
            if (role[static_cast<size_t> (k)] == p->channels[i].role && ! s.used[static_cast<size_t> (k)])
            {
                // a speaker without a classic role (Lss, Ltf ...) goes only to a channel of its own name;
                // on a bus without names the order of the roles decides, as before
                if (p->channels[i].role == ChannelRole::Other && ! busName[static_cast<size_t> (k)].empty()) continue;
                // a bus channel that has a name of its own is left for that speaker
                bool named = false;
                if (! busName[static_cast<size_t> (k)].empty())
                    for (const auto& other : p->channels)
                        named = named || sameSpeaker (busName[static_cast<size_t> (k)], other.speaker);
                if (named) continue;
                target[i] = k;
                s.used[static_cast<size_t> (k)] = true;
                break;
            }
    }
    for (size_t i = 0; i < p->channels.size(); ++i)
    {
        const auto& ch = p->channels[i];
        const int c = target[i];
        if (c < 0) continue;
        const auto ci = static_cast<size_t> (c);
        // bands that stay minimum phase in the FIR modes come first
        std::vector<dsp::EqBand> low, high;
        for (size_t b = 0; b < ch.bands.size() && b < static_cast<size_t> (kMaxBands); ++b)
            (m == PhaseMode::Mixed && ch.bands[b].hz < kMixedSplitHz ? low : high).push_back (ch.bands[b]);
        const int nb = std::min (static_cast<int> (ch.bands.size()), kMaxBands);
        for (int b = 0; b < nb; ++b) s.coeffs[ci][static_cast<size_t> (b)] = dsp::designEqBand (ch.bands[static_cast<size_t> (b)], sampleRate);
        for (size_t b = 0; b < low.size(); ++b) s.coeffsLow[ci][b] = dsp::designEqBand (low[b], sampleRate);
        s.bands[ci] = nb;
        s.iirInFir[ci] = static_cast<int> (low.size());
        if (! high.empty() && plan.size() == 2 * part)
        {
            const auto mag = [&high, this] (double hz) { return dsp::eqDb (high, std::max (hz, 1.0), sampleRate); };
            const auto t = dsp::linearPhaseFir (mag, sampleRate, taps);
            s.fir[ci].make (t, part, plan);
            s.firError = std::max (s.firError, dsp::firMagnitudeError (t, mag, sampleRate, 20.0, std::min (20000.0, 0.45 * sampleRate)));
        }
        s.gain[ci] = std::pow (10.0, ch.gainDb / 20.0);
        s.delay[ci] = std::clamp (static_cast<int> (std::lround (ch.delayMs * 0.001 * sampleRate)), 0, maxDelay);
        ++s.usedChannels;
    }
    s.latency = firLatencyFor (m, sampleRate);
}

void RoomCorrection::publish()
{
    auto& b = slots[static_cast<size_t> (back)];
    build (b, stored.get(), mode.load());
    b.serial = ++serialCounter;
    nominalLatency = b.valid && b.usedChannels > 0 ? b.latency : 0;
    nominalError = b.firError;
    profileInstalled = b.valid;
    mapped = b.valid ? b.usedChannels : 0;
    back = middle.exchange (back | kDirty) & 3;
}

void RoomCorrection::prepare (double fs, int numChannels, const std::array<ChannelRole, kMaxChannels>& roles,
                              const std::array<std::string, kMaxChannels>& names)
{
    sampleRate = fs;
    channels = std::clamp (numChannels, 1, kMaxChannels);
    role = roles;
    busName = names;
    for (auto& d : delays) { d.prepare (static_cast<int> (kMaxDelayMs * 0.001 * fs) + 1); d.setDelay (0); }
    const int maxLat = firLatencyFor (PhaseMode::Linear, fs);
    for (auto& d : latDelay) { d.prepare (maxLat + 1); d.setDelay (0); }
    fftMixed.prepare (2 * firPartition (PhaseMode::Mixed, fs));
    fftLinear.prepare (2 * firPartition (PhaseMode::Linear, fs));
    for (auto& c : convMixed) c.prepare (firPartition (PhaseMode::Mixed, fs), firTaps (PhaseMode::Mixed, fs) / firPartition (PhaseMode::Mixed, fs));
    for (auto& c : convLinear) c.prepare (firPartition (PhaseMode::Linear, fs), firTaps (PhaseMode::Linear, fs) / firPartition (PhaseMode::Linear, fs));
    bm.prepare (fs, channels, roles);
    limGain.fill (1.0);
    release = std::exp (-1.0 / (0.05 * fs));
    fade.prepare (fs, 10.0);
    std::lock_guard<std::mutex> lk (profileLock);
    for (auto& s : slots) s = Slot {};
    build (slots[0], stored.get(), mode.load());
    slots[0].serial = ++serialCounter;
    middle.store (1);
    front = 0;
    back = 2;
    applied = State {};
    iirNow.fill (0);
    latUse.fill (0);
    convNow.fill (false);
    limitNow.fill (false);
    nominalLatency = slots[0].valid && slots[0].usedChannels > 0 ? slots[0].latency : 0;
    nominalError = slots[0].firError;
    profileInstalled = slots[0].valid;
    isRunning = isComparing = isFir = isBass = false;
    latencyNow = 0;
    mapped = slots[0].valid ? slots[0].usedChannels : 0;
}

void RoomCorrection::setProfile (const CorrectionProfile* p)
{
    std::lock_guard<std::mutex> lk (profileLock);
    stored = p != nullptr ? std::make_unique<CorrectionProfile> (*p) : nullptr;
    publish();
}

void RoomCorrection::setPhaseMode (PhaseMode m)
{
    if (m == PhaseMode::Minimum) m = PhaseMode::Mixed;
    std::lock_guard<std::mutex> lk (profileLock);
    if (m == mode.load()) return;
    mode = m;
    publish();
}

RoomCorrection::State RoomCorrection::desired (const Slot& s, const StageSettings& st) const noexcept
{
    State d;
    d.on = st.correction && s.valid && s.usedChannels > 0;
    d.compare = d.on && st.compare;
    d.fir = d.on && st.fir;
    d.latency = st.fir ? (d.on ? s.latency : std::max (0, st.latency)) : 0;
    d.bass = st.bass && bm.routable();
    d.fc = d.bass ? std::clamp (st.crossoverHz, BassManager::kMinHz, BassManager::kMaxHz) : 0.0;
    d.lfe10 = d.bass && st.lfePlus10;
    d.serial = (d.on || d.bass) ? s.serial : -1;
    return d;
}

void RoomCorrection::load (const Slot& s, const State& a) noexcept
{
    for (int c = 0; c < kMaxChannels; ++c)
    {
        const auto ci = static_cast<size_t> (c);
        const bool used = a.on && s.used[ci];
        iirNow[ci] = used && ! a.compare ? (a.fir ? s.iirInFir[ci] : s.bands[ci]) : 0;
        const auto& k = a.fir ? s.coeffsLow[ci] : s.coeffs[ci];
        for (int b = 0; b < iirNow[ci]; ++b)
        {
            filt[ci][static_cast<size_t> (b)].set (k[static_cast<size_t> (b)]);
            filt[ci][static_cast<size_t> (b)].reset();
        }
        convNow[ci] = used && ! a.compare && a.fir && ! s.fir[ci].empty();
        convMixed[ci].reset();
        convLinear[ci].reset();
        latUse[ci] = a.on ? (a.fir && ! convNow[ci] ? s.latency : 0) : a.latency;
        latDelay[ci].reset();
        latDelay[ci].setDelay (latUse[ci]);
        delays[ci].reset();
        delays[ci].setDelay (used && ! a.compare ? s.delay[ci] : 0);
        limitNow[ci] = used || (a.bass && c < channels);
        limGain[ci] = 1.0;
    }
    const BassAlignment* al = nullptr;
    if (a.bass && a.on && ! a.compare)   // the alignment was computed with the correction in the chain
        for (const auto& b : s.bass)
            if (std::abs (b.hz - a.fc) < 0.5 && b.phaseMode == (a.fir ? static_cast<int> (s.mode) : 0)) { al = &b; break; }
    if (a.bass) bm.configure (a.fc, a.lfe10, al);
    bassFromMeasurement = al != nullptr;
    bassSubMs = al != nullptr ? bm.subDelayMs() : 0.0;
    bassMainsMs = al != nullptr ? bm.mainsDelayMs() : 0.0;
    bassInv = al != nullptr && al->invert;
}

void RoomCorrection::process (double* const* ch, int numCh, int n, const StageSettings& st) noexcept
{
    numCh = std::min (numCh, channels);
    const bool dirty = (middle.load() & kDirty) != 0;
    const bool wanted = st.correction || st.bass || (st.fir && st.latency > 0);
    if (! applied.active() && ! wanted && fade.idle())
    {
        // nothing is heard either way: take a new profile at once, never touch the signal
        if (dirty) front = middle.exchange (front) & 3;
        isRunning = isComparing = isFir = isBass = false;
        latencyNow = 0;
        limiterGr = 0.0;
        return;
    }
    const State want = desired (slots[static_cast<size_t> (front)], st);
    if (dirty || want != applied) fade.request();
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
    isRunning = a.on && ! a.compare;
    isComparing = a.on && a.compare;
    isFir = a.on && a.fir && ! a.compare;
    isBass = a.bass;
    latencyNow = a.on && a.fir ? s.latency : a.latency;

    if (a.bass) bm.process (ch, numCh, n);

    double minGain = 1.0;
    const double ceil = std::pow (10.0, kLimitDbfs / 20.0);
    const bool linear = s.mode == PhaseMode::Linear;
    const auto& plan = linear ? fftLinear : fftMixed;
    for (int c = 0; c < numCh; ++c)
    {
        const auto ci = static_cast<size_t> (c);
        double* x = ch[c];
        const bool used = a.on && s.used[ci];
        for (int b = 0; b < iirNow[ci]; ++b)
        {
            auto& f = filt[ci][static_cast<size_t> (b)];
            for (int i = 0; i < n; ++i) x[i] = f.process (x[i]);
        }
        if (convNow[ci]) (linear ? convLinear : convMixed)[ci].process (s.fir[ci], plan, x, n);
        if (latUse[ci] > 0)
            for (int i = 0; i < n; ++i) x[i] = latDelay[ci].process (x[i]);
        if (used)
        {
            const double gain = a.compare ? s.bypassGain : s.gain[ci];
            if (a.compare) for (int i = 0; i < n; ++i) x[i] *= gain;
            else for (int i = 0; i < n; ++i) x[i] = delays[ci].process (x[i] * gain);
        }
        if (limitNow[ci])
        {
            // protective limiter: instant attack, 50 ms release
            double g = limGain[ci];
            for (int i = 0; i < n; ++i)
            {
                const double v = x[i];
                if (std::abs (v) * g > ceil) g = ceil / std::abs (v);
                x[i] = v * g;
                g = 1.0 - (1.0 - g) * release;
                minGain = std::min (minGain, g);
            }
            limGain[ci] = g;
        }
    }
    limiterGr = minGain < 1.0 ? -20.0 * std::log10 (minGain) : 0.0;
    fade.apply (ch, numCh, n);
}

} // namespace mateo::monitor
