// Mateo Infinity Pro - bass management
#include "BassManager.h"

#include <algorithm>
#include <cmath>

namespace mateo::monitor
{

void BassManager::prepare (double fs, int numChannels, const std::array<ChannelRole, kMaxChannels>& roles)
{
    sampleRate = fs;
    channels = std::clamp (numChannels, 1, kMaxChannels);
    lfe = -1;
    mains = 0;
    isMain.fill (false);
    for (int c = 0; c < channels; ++c)
        if (roles[static_cast<size_t> (c)] == ChannelRole::Lfe && lfe < 0) lfe = c;
    for (int c = 0; c < channels; ++c)
        if (c != lfe && roles[static_cast<size_t> (c)] != ChannelRole::Lfe) { isMain[static_cast<size_t> (c)] = true; ++mains; }
    const int maxDelay = static_cast<int> (std::ceil (kMaxDelayMs * 0.001 * fs)) + 1;
    for (auto& d : mainDelay) { d.prepare (maxDelay); d.setDelay (0); }
    subDelay.prepare (maxDelay);
    subDelay.setDelay (0);
    configure (80.0, false, nullptr);
}

void BassManager::configure (double hz, bool lfePlus10, const BassAlignment* a) noexcept
{
    fc = std::clamp (hz, kMinHz, kMaxHz);
    lfeGain = lfePlus10 ? std::pow (10.0, 10.0 / 20.0) : 1.0;
    const auto h = highPass (fc, sampleRate), l = lowPass (fc, sampleRate);
    for (auto& pair : hp) for (auto& b : pair) { b.set (h); b.reset(); }
    for (auto& b : lp) { b.set (l); b.reset(); }
    const auto toSamples = [this] (double ms) { return static_cast<int> (std::lround (std::clamp (ms, 0.0, kMaxDelayMs) * 0.001 * sampleRate)); };
    const int dm = a != nullptr ? toSamples (a->mainsDelayMs) : 0;
    const int ds = a != nullptr ? toSamples (a->subDelayMs) : 0;
    for (auto& d : mainDelay) { d.reset(); d.setDelay (dm); }
    subDelay.reset();
    subDelay.setDelay (ds);
    mainDelayMs = dm * 1000.0 / sampleRate;
    invert = a != nullptr && a->invert;
}

void BassManager::process (double* const* ch, int numCh, int n) noexcept
{
    numCh = std::min (numCh, channels);
    if (lfe < 0 || lfe >= numCh || mains == 0) return;
    const double pol = invert ? -1.0 : 1.0;
    double* sub = ch[lfe];
    for (int i = 0; i < n; ++i)
    {
        double sum = 0.0;
        for (int c = 0; c < numCh; ++c)
        {
            const auto ci = static_cast<size_t> (c);
            if (! isMain[ci]) continue;
            const double x = ch[c][i];
            sum += x;
            ch[c][i] = mainDelay[ci].process (hp[ci][1].process (hp[ci][0].process (x)));
        }
        const double low = lp[1].process (lp[0].process (sum));
        sub[i] = subDelay.process (pol * (low + lfeGain * sub[i]));
    }
}

} // namespace mateo::monitor
