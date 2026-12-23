// Mateo Infinity Pro - monitor engine: everything that changes only what you hear in the control
// room (never the exported mix). Etap M2: playback-device presets. Later stages add room correction,
// bass management and speaker protection in the same place.
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly

#include "../DSP/Biquad.h"
#include "TranslationPresets.h"

#include <array>
#include <atomic>
#include <vector>

namespace mateo::monitor
{

enum class ChannelRole { Left, Right, Centre, Lfe, SurroundLeft, SurroundRight, OtherLeft, OtherRight, Other };

// BS.1770 channel weight for a role (LFE excluded, side / surround +1.5 dB)
inline double loudnessWeight (ChannelRole r) noexcept
{
    switch (r)
    {
        case ChannelRole::Lfe: return 0.0;
        case ChannelRole::SurroundLeft:
        case ChannelRole::SurroundRight: return 1.41;
        default: return 1.0;
    }
}

// 1 -> 0 -> 1 gain ramp around a state change (no clicks when something is switched)
class SwitchFade
{
public:
    void prepare (double fs, double ms) noexcept { step = 1.0 / std::max (1.0, fs * ms * 0.001); }
    void request() noexcept { if (state == Idle) state = Out; }
    bool readyToSwitch() const noexcept { return state == Silent; }
    void switched() noexcept { state = In; }
    bool idle() const noexcept { return state == Idle; }
    // applies the ramp to all channels; returns false when nothing was changed (gain 1)
    bool apply (double* const* ch, int numCh, int n) noexcept
    {
        if (state == Idle) return false;
        for (int i = 0; i < n; ++i)
        {
            if (state == Out) { g -= step; if (g <= 0.0) { g = 0.0; state = Silent; } }
            else if (state == In) { g += step; if (g >= 1.0) { g = 1.0; state = Idle; } }
            for (int c = 0; c < numCh; ++c) ch[c][i] *= g;
        }
        return true;
    }

private:
    enum State { Idle, Out, Silent, In };
    State state = Idle;
    double g = 1.0, step = 0.002;
};

class MonitorEngine
{
public:
    static constexpr int kMaxChannels = 16;
    static constexpr int kMaxFilters = 8;

    void prepare (double fs, int numChannels, const std::vector<ChannelRole>& roles);
    // 0 = off, 1..7 = translationPresets()[index - 1]; changes are faded (10 ms out, 10 ms in)
    void setPreset (int index) noexcept { requested = std::clamp (index, 0, static_cast<int> (presets.size())); }
    void process (double* const* ch, int numCh, int n) noexcept;
    int activePreset() const noexcept { return active.load(); }
    double makeupDb (int index) const noexcept { return index >= 1 && index <= static_cast<int> (presets.size()) ? presets[static_cast<size_t> (index - 1)].makeupDb : 0.0; }

private:
    struct Prepared
    {
        std::vector<dsp::BiquadCoeffs> coeffs;
        double width = 1.0, makeupDb = 0.0, makeup = 1.0;
    };
    std::vector<Prepared> presets;
    std::array<ChannelRole, kMaxChannels> role {};
    int channels = 2, leftIdx = 0, rightIdx = 1;
    std::array<std::array<dsp::Biquad, kMaxFilters>, 2> filt;
    int requested = 0, current = 0;
    std::atomic<int> active { 0 };
    SwitchFade fade;
};

} // namespace mateo::monitor
