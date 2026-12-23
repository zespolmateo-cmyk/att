// Mateo Infinity Pro - the shared signal chain of both machines
#include <algorithm>   // GCC 15: no longer included indirectly
#include "InfinityChain.h"

#include <cmath>

namespace mateo::monitor
{

void InfinityChain::prepare (double fs, int maxBlock, int numChannels, const std::vector<ChannelRole>& roles,
                             const std::vector<std::string>& names)
{
    sampleRate = fs;
    blockMax = std::max (1, maxBlock);
    channels = std::clamp (numChannels, 1, kMaxChannels);
    leftIdx = 0;
    rightIdx = channels > 1 ? 1 : 0;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        role[static_cast<size_t> (c)] = c < static_cast<int> (roles.size()) ? roles[static_cast<size_t> (c)] : ChannelRole::Other;
        if (channels > 1 && c < channels && role[static_cast<size_t> (c)] == ChannelRole::Left) leftIdx = c;
        if (channels > 1 && c < channels && role[static_cast<size_t> (c)] == ChannelRole::Right) rightIdx = c;
    }
    for (auto& d : delay) { d.prepare (kMaxLatency); d.setDelay (0); }
    mon.prepare (fs, channels, roles);
    std::array<std::string, kMaxChannels> nm {};
    for (int c = 0; c < channels && c < static_cast<int> (names.size()); ++c) nm[static_cast<size_t> (c)] = names[static_cast<size_t> (c)];
    room.prepare (fs, channels, role, nm);
    phones.prepare (fs, maxBlock, channels, role);
    mixLoud.prepare (fs, channels);
    outLoud.prepare (fs, channels);
    for (int c = 0; c < channels; ++c)
    {
        mixLoud.setChannelWeight (c, loudnessWeight (role[static_cast<size_t> (c)]));
        outLoud.setChannelWeight (c, loudnessWeight (role[static_cast<size_t> (c)]));
    }
    ref.prepare (fs);
    refL.assign (static_cast<size_t> (blockMax), 0.0);
    refR.assign (static_cast<size_t> (blockMax), 0.0);
    fade.prepare (fs, 5.0);
    first = true;
    delayApplied = 0;
    xf = 0.0;
    xfStep = 1.0 / (0.02 * fs);                     // 20 ms equal-power crossfade
    avg = std::exp (-1.0 / (3.0 * fs));             // 3 s averaging of the stereo metrics
    sLL = sRR = sLR = sM = sS = 0.0;
}

void InfinityChain::runAnalog (engine::AnalogEngine& a, double* const* ch, int numCh, int n) noexcept
{
    double* p[2] = { ch[leftIdx], ch[numCh > 1 ? rightIdx : leftIdx] };
    a.process (p, numCh > 1 ? 2 : 1, n);
}

void InfinityChain::process (engine::AnalogEngine& analog, const ChainSettings& s, double* const* ch, int numCh, int n, const TransportInfo& t) noexcept
{
    numCh = std::min (numCh, channels);
    if (numCh <= 0 || n <= 0) return;
    n = std::min (n, blockMax);

    // 1. the analog machine (or its latency, when it is part of the reported chain but must not run)
    const bool wantAnalog = analogNominal (s) && ! (s.nonRealtime && s.mode == ListenMode::Monitor);
    const int wantDelay = latencyFor (analog, s);
    if (first)
    {
        analogApplied = wantAnalog;
        first = false;
    }
    if (wantAnalog != analogApplied) fade.request();
    if (fade.readyToSwitch())
    {
        analogApplied = wantAnalog;
        if (analogApplied) analog.resetState();
        fade.switched();
    }
    if (wantDelay != delayApplied)
    {
        for (auto& d : delay) { d.reset(); d.setDelay (wantDelay); }
        delayApplied = wantDelay;
    }
    analogRunning = analogApplied;

    if (analogApplied)
        runAnalog (analog, ch, numCh, n);
    else if (delayApplied > 0)
        for (int c : { leftIdx, rightIdx })
        {
            if (c == rightIdx && rightIdx == leftIdx) break;
            auto& d = delay[static_cast<size_t> (c)];
            for (int i = 0; i < n; ++i) ch[c][i] = d.process (ch[c][i]);
        }
    if (delayApplied > 0)
        for (int c = 0; c < numCh; ++c)
        {
            if (c == leftIdx || c == rightIdx) continue;
            auto& d = delay[static_cast<size_t> (c)];
            for (int i = 0; i < n; ++i) ch[c][i] = d.process (ch[c][i]);
        }

    // 2. metering of the mix (what is printed), stereo metrics for Reference Match
    mixLoud.process (ch, numCh, n);
    if (mixTap != nullptr) mixTap->push (ch[leftIdx], ch[std::min (rightIdx, numCh - 1)], n);
    {
        const double* L = ch[leftIdx];
        const double* R = ch[numCh > 1 ? rightIdx : leftIdx];
        for (int i = 0; i < n; ++i)
        {
            const double l = L[i], r = R[i], m = 0.5 * (l + r), sd = 0.5 * (l - r);
            mixMid.push (static_cast<float> (m));
            sLL = avg * sLL + l * l; sRR = avg * sRR + r * r; sLR = avg * sLR + l * r;
            sM = avg * sM + m * m; sS = avg * sS + sd * sd;
        }
        mixCorrelation = (sLL > 1e-12 && sRR > 1e-12) ? static_cast<float> (sLR / std::sqrt (sLL * sRR)) : 1.0f;
        mixSideToMidDb = (sM > 1e-12 && sS > 1e-14) ? static_cast<float> (10.0 * std::log10 (sS / sM)) : -200.0f;
    }

    // 3. mix / reference switch (listening only)
    const bool allowed = listeningAllowed (s);
    const double target = mixLoud.measuredSeconds() >= 3.0 ? mixLoud.integrated() : mixLoud.shortTerm();
    ref.render (refL.data(), refR.data(), n, t.playing, t.valid, t.seconds, target);
    const double want = (allowed && s.listenReference && ref.ready()) ? 1.0 : 0.0;
    if (xf != want || want > 0.0)
    {
        constexpr double halfPi = 1.5707963267948966;
        for (int i = 0; i < n; ++i)
        {
            xf = want > xf ? std::min (want, xf + xfStep) : std::max (want, xf - xfStep);
            const double gm = std::cos (xf * halfPi), gr = std::sin (xf * halfPi);
            if (numCh == 1)
            {
                ch[0][i] = gm * ch[0][i] + gr * 0.5 * (refL[static_cast<size_t> (i)] + refR[static_cast<size_t> (i)]);
                continue;
            }
            for (int c = 0; c < numCh; ++c)
            {
                if (c == leftIdx) ch[c][i] = gm * ch[c][i] + gr * refL[static_cast<size_t> (i)];
                else if (c == rightIdx) ch[c][i] = gm * ch[c][i] + gr * refR[static_cast<size_t> (i)];
                else ch[c][i] *= gm;
            }
        }
    }
    referenceAudible = xf > 0.5;

    // 4. monitor engine: playback-device presets
    mon.setPreset (allowed ? s.translation : 0);
    mon.process (ch, numCh, n);
    // 4b. speakers (after the playback-device preset): bass management, room correction, protection
    //     or (etap M7) headphones: virtual control room, headphone correction, protection
    StageSettings st;
    HeadphoneSettings hs;
    if (s.headphones)
    {
        hs.active = allowed;
        hs.virtualRoom = s.virtualRoom;
        hs.eq = s.headphoneEq;
        hs.latency = phonesLatency (s);
        hs.lfePlus10 = s.lfePlus10;
    }
    else
    {
        st.correction = allowed && s.roomCorrection;
        st.compare = s.correctionCompare;
        st.fir = s.mixingWork;
        st.latency = roomLatency (s);
        st.bass = allowed && s.bassManagement;
        st.crossoverHz = s.crossoverHz;
        st.lfePlus10 = s.lfePlus10;
    }
    room.process (ch, numCh, n, st);       // switched off (and faded out) while on headphones
    phones.process (ch, numCh, n, hs);

    // 5. click-free switching of the analog machine, output metering
    fade.apply (ch, numCh, n);
    outLoud.process (ch, numCh, n);
    if (outTap != nullptr) outTap->push (ch[leftIdx], ch[std::min (rightIdx, numCh - 1)], n);
}

} // namespace mateo::monitor
