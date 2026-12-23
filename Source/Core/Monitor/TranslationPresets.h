// Mateo Infinity Pro - "Jak zabrzmi gdzie indziej": generic playback-device curves.
// These are general curves (not measurements of any particular product). Each one is level matched
// analytically: pink noise with an L/R correlation of 0.5 keeps its BS.1770 loudness.
#pragma once

#include "../DSP/Biquad.h"
#include "../Analysis/Loudness.h"

#include <vector>

namespace mateo::monitor
{

struct FilterSpec
{
    dsp::rbj::Type type;
    double hz, q, gainDb;
};

struct TranslationSpec
{
    const char* name;          // UTF-8, Polish
    const char* description;   // UTF-8, Polish
    double width;              // 0 = mono, 1 = unchanged stereo
    std::vector<FilterSpec> filters;
};

constexpr double kMatchCorrelation = 0.5;

// index 0..6; the processor uses 0 = off and 1..7 for these
inline const std::vector<TranslationSpec>& translationPresets()
{
    using T = dsp::rbj::Type;
    static const std::vector<TranslationSpec> p {
        { "TELEFON", "Głośnik smartfona: brak dołu poniżej ok. 350 Hz, wypchnięte średnie, mono.", 0.0,
          { { T::HighPass, 350, 0.54, 0 }, { T::HighPass, 350, 1.31, 0 }, { T::Peak, 2800, 1.2, 4 }, { T::LowPass, 9000, 0.71, 0 } } },
        { "LAPTOP", "Wbudowane głośniki laptopa: dół od ok. 200 Hz, wąska stereofonia, jasna góra.", 0.4,
          { { T::HighPass, 200, 0.54, 0 }, { T::HighPass, 200, 1.31, 0 }, { T::Peak, 4000, 1.0, 3 }, { T::LowPass, 15000, 0.71, 0 } } },
        { "GŁOŚNIK BT", "Mały głośnik Bluetooth: podbity wyższy bas ok. 120 Hz, nic poniżej 80 Hz, mono.", 0.0,
          { { T::HighPass, 80, 0.54, 0 }, { T::HighPass, 80, 1.31, 0 }, { T::Peak, 120, 1.4, 4 }, { T::Peak, 3000, 1.0, 2 }, { T::LowPass, 14000, 0.71, 0 } } },
        { "TELEWIZOR", "Głośniki telewizora: dół od ok. 120 Hz, podbita czytelność mowy, ściszona góra.", 0.6,
          { { T::HighPass, 120, 0.54, 0 }, { T::HighPass, 120, 1.31, 0 }, { T::Peak, 2500, 1.0, 2 }, { T::HighShelf, 10000, 0.71, -3 }, { T::LowPass, 17000, 0.71, 0 } } },
        { "SAMOCHÓD", "Kabina auta: mocno podbity niski bas, przygaszone średnie i góra.", 0.8,
          { { T::HighPass, 30, 0.71, 0 }, { T::LowShelf, 70, 0.71, 6 }, { T::Peak, 1200, 0.8, -2 }, { T::HighShelf, 9000, 0.71, -3 } } },
        { "SŁUCHAWKI DOUSZNE", "Typowe słuchawki douszne: więcej basu, podbite 3 kHz, łagodnie ścięta góra.", 1.0,
          { { T::HighPass, 25, 0.71, 0 }, { T::LowShelf, 100, 0.71, 3 }, { T::Peak, 3000, 1.5, 3 }, { T::HighShelf, 10000, 0.71, -2 } } },
        { "KUCHNIA MONO", "Małe radio kuchenne: wąskie pasmo ok. 180 Hz - 6 kHz, środek do przodu, mono.", 0.0,
          { { T::HighPass, 180, 0.54, 0 }, { T::HighPass, 180, 1.31, 0 }, { T::Peak, 1500, 1.0, 3 }, { T::LowPass, 6000, 0.54, 0 }, { T::LowPass, 6000, 1.31, 0 } } },
    };
    return p;
}

// gain (dB) that keeps the loudness of correlated pink noise unchanged
inline double translationMakeupDb (const TranslationSpec& s, double fs)
{
    dsp::BiquadCoeffs ks, kh;
    analysis::kWeighting (fs, ks, kh);
    std::vector<dsp::BiquadCoeffs> f;
    for (const auto& spec : s.filters) f.push_back (dsp::rbj::design (spec.type, spec.hz, spec.q, spec.gainDb, fs));
    // pink noise has equal power per octave: integrate uniformly over log frequency
    const double lo = std::log (10.0), hi = std::log (0.49 * fs);
    const int steps = 4000;
    double pin = 0.0, pout = 0.0;
    for (int i = 0; i < steps; ++i)
    {
        const double hz = std::exp (lo + (hi - lo) * (i + 0.5) / steps);
        const double k = ks.magnitudeSquared (hz, fs) * kh.magnitudeSquared (hz, fs);
        double h = 1.0;
        for (const auto& c : f) h *= c.magnitudeSquared (hz, fs);
        pin += k;
        pout += k * h;
    }
    const double rho = kMatchCorrelation;
    const double widthPower = ((1.0 + rho) + s.width * s.width * (1.0 - rho)) * 0.5;
    pout *= widthPower;
    return pout > 0.0 ? 10.0 * std::log10 (pin / pout) : 0.0;
}

} // namespace mateo::monitor
