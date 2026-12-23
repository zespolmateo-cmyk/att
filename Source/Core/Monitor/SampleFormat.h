// Mateo Infinity Pro - samples of a Windows output as they come from WASAPI (etap M8): float 32 or
// integer 16 / 24 / 32 bit, interleaved, 1 to 18 channels with a WAVEFORMATEXTENSIBLE channel mask,
// turned into interleaved stereo float. More than two channels are mixed down like ITU-R BS.775
// (centre and surrounds at -3 dB, LFE left out); a mono output plays on both sides.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace mateo::monitor
{

enum class SampleType { Float32, Int16, Int24, Int32 };

struct StereoDownmix
{
    std::vector<float> toL, toR;      // gain of every channel into L and R
};

// Windows speaker bits (ksmedia.h)
namespace speaker
{
    constexpr std::uint32_t FL = 0x1, FR = 0x2, FC = 0x4, LFE = 0x8, BL = 0x10, BR = 0x20, FLC = 0x40, FRC = 0x80,
                            BC = 0x100, SL = 0x200, SR = 0x400, TC = 0x800, TFL = 0x1000, TFC = 0x2000, TFR = 0x4000,
                            TBL = 0x8000, TBC = 0x10000, TBR = 0x20000;
}

inline StereoDownmix stereoDownmix (int channels, std::uint32_t mask)
{
    using namespace speaker;
    StereoDownmix m;
    m.toL.assign (static_cast<size_t> (channels > 0 ? channels : 0), 0.0f);
    m.toR = m.toL;
    if (channels <= 0) return m;
    if (channels == 1) { m.toL[0] = m.toR[0] = 1.0f; return m; }
    int bitsSet = 0;
    for (std::uint32_t b = mask; b != 0; b &= b - 1) ++bitsSet;
    if (mask == 0 || bitsSet < channels)
    {
        // no usable mask: the first two channels are L and R
        m.toL[0] = 1.0f;
        m.toR[1] = 1.0f;
        return m;
    }
    constexpr float h = 0.70710678f, q = 0.5f;
    int ch = 0;
    for (std::uint32_t bit = 1; bit != 0 && ch < channels; bit <<= 1)
    {
        if ((mask & bit) == 0) continue;
        float l = 0.0f, r = 0.0f;
        switch (bit)
        {
            case FL: case FLC: l = 1.0f; break;
            case FR: case FRC: r = 1.0f; break;
            case FC: l = r = h; break;
            case BL: case SL: case TFL: l = h; break;
            case BR: case SR: case TFR: r = h; break;
            case BC: case TC: case TFC: case TBC: l = r = q; break;
            case TBL: l = q; break;
            case TBR: r = q; break;
            default: break;                 // LFE and unknown positions
        }
        m.toL[static_cast<size_t> (ch)] = l;
        m.toR[static_cast<size_t> (ch)] = r;
        ++ch;
    }
    return m;
}

inline void toStereo (const void* data, int frames, int channels, SampleType type, const StereoDownmix& m, float* outLR) noexcept
{
    const auto* bytes = static_cast<const unsigned char*> (data);
    const int bps = type == SampleType::Int16 ? 2 : (type == SampleType::Int24 ? 3 : 4);
    const int frameBytes = bps * channels;
    for (int f = 0; f < frames; ++f)
    {
        float l = 0.0f, r = 0.0f;
        const unsigned char* p = bytes + static_cast<size_t> (f) * static_cast<size_t> (frameBytes);
        for (int c = 0; c < channels; ++c, p += bps)
        {
            float v = 0.0f;
            switch (type)
            {
                case SampleType::Float32: std::memcpy (&v, p, 4); break;
                case SampleType::Int16:
                {
                    std::int16_t s;
                    std::memcpy (&s, p, 2);
                    v = static_cast<float> (s) * (1.0f / 32768.0f);
                    break;
                }
                case SampleType::Int24:
                {
                    const std::int32_t s = static_cast<std::int32_t> (static_cast<std::uint32_t> (p[0]) << 8 | static_cast<std::uint32_t> (p[1]) << 16
                                                                     | static_cast<std::uint32_t> (p[2]) << 24) >> 8;
                    v = static_cast<float> (s) * (1.0f / 8388608.0f);
                    break;
                }
                case SampleType::Int32:
                {
                    std::int32_t s;
                    std::memcpy (&s, p, 4);
                    v = static_cast<float> (static_cast<double> (s) * (1.0 / 2147483648.0));
                    break;
                }
            }
            l += v * m.toL[static_cast<size_t> (c)];
            r += v * m.toR[static_cast<size_t> (c)];
        }
        outLR[2 * f] = l;
        outLR[2 * f + 1] = r;
    }
}

} // namespace mateo::monitor
