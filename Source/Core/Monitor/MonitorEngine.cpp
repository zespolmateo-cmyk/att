// Mateo Infinity Pro - monitor engine implementation
#include <algorithm>   // GCC 15: no longer included indirectly
#include "MonitorEngine.h"

namespace mateo::monitor
{

void MonitorEngine::prepare (double fs, int numChannels, const std::vector<ChannelRole>& roles)
{
    channels = std::clamp (numChannels, 1, kMaxChannels);
    leftIdx = 0;
    rightIdx = channels > 1 ? 1 : 0;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        role[static_cast<size_t> (c)] = c < static_cast<int> (roles.size()) ? roles[static_cast<size_t> (c)] : ChannelRole::Other;
        if (c < channels && role[static_cast<size_t> (c)] == ChannelRole::Left) leftIdx = c;
        if (c < channels && role[static_cast<size_t> (c)] == ChannelRole::Right) rightIdx = c;
    }
    presets.clear();
    for (const auto& spec : translationPresets())
    {
        Prepared p;
        for (const auto& f : spec.filters) p.coeffs.push_back (dsp::rbj::design (f.type, f.hz, f.q, f.gainDb, fs));
        p.width = spec.width;
        p.makeupDb = translationMakeupDb (spec, fs);
        p.makeup = std::pow (10.0, p.makeupDb / 20.0);
        presets.push_back (std::move (p));
    }
    fade.prepare (fs, 10.0);
    for (auto& side : filt)
        for (auto& b : side) b.reset();
    current = requested = 0;
    active = 0;
}

void MonitorEngine::process (double* const* ch, int numCh, int n) noexcept
{
    numCh = std::min (numCh, channels);
    if (requested != current) fade.request();
    if (fade.readyToSwitch())
    {
        current = requested;
        active = current;
        for (auto& side : filt)
            for (auto& b : side) b.reset();
        if (current > 0)
            for (int s = 0; s < 2; ++s)
                for (size_t f = 0; f < presets[static_cast<size_t> (current - 1)].coeffs.size(); ++f)
                    filt[static_cast<size_t> (s)][f].set (presets[static_cast<size_t> (current - 1)].coeffs[f]);
        fade.switched();
    }

    if (current > 0)
    {
        const auto& p = presets[static_cast<size_t> (current - 1)];
        const size_t nf = p.coeffs.size();
        constexpr double k = 0.70710678118654752;
        for (int i = 0; i < n; ++i)
        {
            double L = 0.0, R = 0.0;
            if (numCh == 1)
            {
                L = R = ch[0][i];
            }
            else
            {
                for (int c = 0; c < numCh; ++c)
                {
                    const double x = ch[c][i];
                    switch (role[static_cast<size_t> (c)])
                    {
                        case ChannelRole::Left: L += x; break;
                        case ChannelRole::Right: R += x; break;
                        case ChannelRole::SurroundLeft:
                        case ChannelRole::OtherLeft: L += k * x; break;
                        case ChannelRole::SurroundRight:
                        case ChannelRole::OtherRight: R += k * x; break;
                        case ChannelRole::Centre:
                        case ChannelRole::Other: L += k * x; R += k * x; break;
                        case ChannelRole::Lfe: break;
                    }
                }
            }
            const double m = 0.5 * (L + R), s = 0.5 * (L - R) * p.width;
            L = m + s;
            R = m - s;
            for (size_t f = 0; f < nf; ++f)
            {
                L = filt[0][f].process (L);
                R = filt[1][f].process (R);
            }
            L *= p.makeup;
            R *= p.makeup;
            if (numCh == 1)
            {
                ch[0][i] = 0.5 * (L + R);
            }
            else
            {
                for (int c = 0; c < numCh; ++c) ch[c][i] = 0.0;
                ch[leftIdx][i] = L;
                ch[rightIdx][i] = R;
            }
        }
    }
    fade.apply (ch, numCh, n);
}

} // namespace mateo::monitor
