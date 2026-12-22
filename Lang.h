// Mateo Engineering Studio Pro - Polish user interface texts
// All strings with Polish characters go through juce::String::fromUTF8 (the source files are UTF-8,
// MSVC is told so with /utf-8).
#pragma once

#include <juce_core/juce_core.h>
#include "../Core/Engine/AnalogEngine.h"

namespace mateo
{

inline juce::String pl (const char* utf8) { return juce::String::fromUTF8 (utf8); }

// "N próbek" with the Polish plural: 1 próbka, 2-4 próbki (not 12-14), 5+ próbek, fractions: próbki
inline juce::String samplesPl (double v, int decimals = 0)
{
    const bool whole = decimals <= 0;
    const juce::String num = whole ? juce::String (juce::roundToInt (v)) : juce::String (v, decimals).replaceCharacter ('.', ',');
    if (! whole) return num + juce::String::fromUTF8 (" próbki");
    const int n = std::abs (juce::roundToInt (v));
    if (n == 1) return num + juce::String::fromUTF8 (" próbka");
    if (n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 12 || n % 100 > 14)) return num + juce::String::fromUTF8 (" próbki");
    return num + juce::String::fromUTF8 (" próbek");
}

// upper case with every Polish letter (the generic conversion misses some of them, e.g. "ł")
inline juce::String plUpper (const juce::String& s)
{
    static const juce::juce_wchar lowerPl[] = { 0x105, 0x107, 0x119, 0x142, 0x144, 0xF3, 0x15B, 0x17A, 0x17C };
    static const juce::juce_wchar upperPl[] = { 0x104, 0x106, 0x118, 0x141, 0x143, 0xD3, 0x15A, 0x179, 0x17B };
    juce::String out;
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
    {
        juce::juce_wchar c = *p;
        bool done = false;
        for (int i = 0; i < 9; ++i) if (c == lowerPl[i]) { c = upperPl[i]; done = true; break; }
        if (! done) c = juce::CharacterFunctions::toUpperCase (c);
        out += juce::String::charToString (c);
    }
    return out;
}

inline juce::String stageNamePl (engine::StageType t) { return pl (engine::stageTypeNamePl (t)); }

inline juce::String stageSubtitlePl (engine::StageType t)
{
    using S = engine::StageType;
    switch (t)
    {
        case S::InputLine:          return pl ("IMPEDANCJA WEJŚCIOWA");
        case S::OutputLine:         return pl ("IMPEDANCJA WYJŚCIOWA / KABEL");
        case S::TransformerNickel:
        case S::TransformerSteel:
        case S::TransformerVintage: return pl ("RDZEŃ JILES-ATHERTON");
        case S::Tube12AX7:
        case S::Tube12AU7:          return pl ("TRIODA - MODEL KORENA");
        case S::PentodeEF86:        return pl ("PENTODA - SIATKA EKRANOWA");
        case S::BjtClassA:
        case S::BjtModern:          return pl ("EBERS-MOLL + TERMIKA");
        case S::OpAmpConsole:
        case S::OpAmpDiscrete:
        case S::OpAmpModern:
        case S::OpAmpVintage:       return pl ("SLEW RATE / GBW");
        case S::EqPassive:          return pl ("SIEĆ RLC + LAMPA 12AU7");
        case S::EqConsole:          return pl ("ŻYRATORY + OP-AMPY");
        case S::CompVca:            return pl ("TRANZYSTOROWE OGNIWO VCA");
        case S::CompOpto:           return pl ("PANEL EL + FOTOREZYSTOR");
        case S::CompFet:            return pl ("JFET JAKO REZYSTOR");
        case S::CompVariMu:         return pl ("LAMPY REMOTE-CUTOFF");
        case S::CustomNetlist:      return pl ("NETLISTA W CZASIE RZECZYWISTYM");
        default: break;
    }
    return {};
}

inline juce::String modelTitlePl (engine::ModelId m) { return pl (engine::modelNamePl (m)); }

inline juce::String modelDescriptionPl (engine::ModelId m)
{
    using M = engine::ModelId;
    switch (m)
    {
        case M::BritClassA:         return pl ("Niklowy transformator wejściowy 1:2, tranzystor klasy A, stalowy transformator wyjściowy. Inspiracja: brytyjskie preampy transformatorowe.");
        case M::ConsoleChannel:     return pl ("Dwa stopnie scalone na stabilizowanej szynie ±16 V. Inspiracja: kanały dużych konsol VCA.");
        case M::AmericanDiscrete:   return pl ("Stalowy transformator wejściowy, dyskretny op-amp klasy A na ±24 V, stalowy transformator wyjściowy.");
        case M::TubePreampAX7:      return pl ("Niklowy transformator wejściowy, 12AX7 ze wspólną katodą na niestabilizowanym B+, stalowy transformator wyjściowy.");
        case M::TubeWarmAU7:        return pl ("Stopień 12AU7 o niskim mu, starostalowy transformator wyjściowy.");
        case M::IronVintage:        return pl ("Same transformatory: starostalowy wejściowy i stalowy wyjściowy. Charakter magnetyczny bez stopni wzmacniających.");
        case M::DiscreteTransistor: return pl ("Pojedynczy dyskretny tranzystor NPN ze sprzężeniem równoległym, bez transformatorów.");
        case M::ModernOpAmp:        return pl ("Niskoszumny nowoczesny op-amp na stabilizowanej szynie: czysty punkt odniesienia.");
        case M::VintageIC:          return pl ("Wczesny op-amp scalony (wolny slew rate) i stalowy transformator wyjściowy.");
        case M::PentodePre:         return pl ("Niklowy transformator wejściowy, pentoda EF86 z uginającą się siatką ekranową, stalowy transformator wyjściowy.");
        case M::Count:              break;
    }
    return {};
}

inline juce::String railNamePl (int r)
{
    switch (r)
    {
        case 0:  return pl ("WYSOKIE NAPIĘCIE (LAMPY)");
        case 1:  return pl ("SZYNA KLASY A");
        default: return pl ("SZYNA OP-AMPÓW (STAB.)");
    }
}

} // namespace mateo
