// Mateo Engineering Studio Pro - parameter layout (Polish names) and mapping to the engine
#pragma once
#include <algorithm>   // GCC 15: no longer included indirectly
#include <cstdint>   // GCC 15: no longer included indirectly

#include <juce_audio_processors/juce_audio_processors.h>
#include "../Core/Engine/AnalogEngine.h"
#include "Lang.h"

#include <cstring>
#include <string>
#include <vector>

namespace mateo::params
{

// macro knobs (0..100 %)
inline constexpr const char* kDrive = "drive";
inline constexpr const char* kLoad = "load";
inline constexpr const char* kSag = "sag";
inline constexpr const char* kDepth = "depth";
inline constexpr const char* kPhase = "phase";
inline constexpr const char* kHarmonics = "harmonics";
inline constexpr const char* kCrosstalk = "crosstalk";
inline constexpr const char* kNoise = "noise";
inline constexpr const char* kDrift = "drift";
inline constexpr const char* kTransformer = "transformer";
inline constexpr const char* kDynamics = "dynamics";
inline constexpr const char* kMix = "mix";

// environment
inline constexpr const char* kInTrim = "inTrim";
inline constexpr const char* kOutTrim = "outTrim";
inline constexpr const char* kCalibration = "calibration";
inline constexpr const char* kTemperature = "temperature";
inline constexpr const char* kAging = "aging";
inline constexpr const char* kMismatch = "mismatch";
inline constexpr const char* kRandomization = "randomization";
inline constexpr const char* kMatching = "matching";
inline constexpr const char* kSeed = "seed";
inline constexpr const char* kRecall = "recall";
inline constexpr const char* kPowerBus = "powerBus";
inline constexpr const char* kMains = "mains";
inline constexpr const char* kOversampling = "oversampling";
inline constexpr const char* kQuality = "quality";
inline constexpr const char* kAutoGain = "autoGain";
inline constexpr const char* kMonoSafe = "monoSafe";
inline constexpr const char* kBypass = "bypass";
inline constexpr const char* kMode = "mode";
inline constexpr const char* kModel = "model";
inline constexpr const char* kSlotIn = "slotIn";
inline constexpr const char* kSlotA = "slotA";
inline constexpr const char* kSlotB = "slotB";
inline constexpr const char* kSlotOut = "slotOut";

// Etap 2: equalisers
inline constexpr const char* kEqType = "eqType";
inline constexpr const char* kPqLowFreq = "pqLowFreq";
inline constexpr const char* kPqLowBoost = "pqLowBoost";
inline constexpr const char* kPqLowAtten = "pqLowAtten";
inline constexpr const char* kPqHighFreq = "pqHighFreq";
inline constexpr const char* kPqBandwidth = "pqBandwidth";
inline constexpr const char* kPqHighBoost = "pqHighBoost";
inline constexpr const char* kPqAttenFreq = "pqAttenFreq";
inline constexpr const char* kPqHighAtten = "pqHighAtten";
inline constexpr const char* kCqHpf = "cqHpf";
inline constexpr const char* kCqLowFreq = "cqLowFreq";
inline constexpr const char* kCqLowGain = "cqLowGain";
inline constexpr const char* kCqLmfFreq = "cqLmfFreq";
inline constexpr const char* kCqLmfGain = "cqLmfGain";
inline constexpr const char* kCqLmfQ = "cqLmfQ";
inline constexpr const char* kCqHmfFreq = "cqHmfFreq";
inline constexpr const char* kCqHmfGain = "cqHmfGain";
inline constexpr const char* kCqHmfQ = "cqHmfQ";
inline constexpr const char* kCqHighFreq = "cqHighFreq";
inline constexpr const char* kCqHighGain = "cqHighGain";
// compressor
inline constexpr const char* kCompType = "compType";
inline constexpr const char* kCompThreshold = "compThreshold";
inline constexpr const char* kCompRatio = "compRatio";
inline constexpr const char* kCompAttack = "compAttack";
inline constexpr const char* kCompRelease = "compRelease";
inline constexpr const char* kCompMakeup = "compMakeup";
inline constexpr const char* kCompScHpf = "compScHpf";
inline constexpr const char* kCompMix = "compMix";
inline constexpr const char* kCompLink = "compLink";
inline constexpr const char* kCompOrder = "compOrder";
// Etap 4: Stereo Reality Engine
inline constexpr const char* kStereoReal = "stereoReal";
// Etap 3: Analog Matrix
inline constexpr const char* kMxParallel = "mxParallel";
inline constexpr const char* kMxBlend = "mxBlend";
inline const char* mxTypeId (int k) { static const char* ids[] = { "mx1Type", "mx2Type", "mx3Type", "mx4Type", "mx5Type", "mx6Type", "mx7Type", "mx8Type" }; return ids[k]; }
inline const char* mxOnId (int k)   { static const char* ids[] = { "mx1On", "mx2On", "mx3On", "mx4On", "mx5On", "mx6On", "mx7On", "mx8On" }; return ids[k]; }
inline const char* mxTrimId (int k) { static const char* ids[] = { "mx1Trim", "mx2Trim", "mx3Trim", "mx4Trim", "mx5Trim", "mx6Trim", "mx7Trim", "mx8Trim" }; return ids[k]; }
// power network
inline constexpr const char* kMainsVoltage = "mainsVoltage";
inline constexpr const char* kGroundLoop = "groundLoop";
inline constexpr const char* kBusCrosstalk = "busCrosstalk";

struct MacroInfo { const char* id; const char* label; const char* description; float defaultValue; };

// labels and descriptions are UTF-8 (convert with pl())
inline const std::array<MacroInfo, 12>& macros()
{
    static const std::array<MacroInfo, 12> m { {
        { kDrive,       "WYSTEROWANIE",  "Poziom sygnału na wejściu obwodu (dBu na pierwszym stopniu)", 50.0f },
        { kLoad,        "OBCIĄŻENIE",    "Impedancja, którą obciążony jest każdy stopień: lekko (1 MΩ) do ciężko (600 Ω)", 30.0f },
        { kSag,         "SPADEK ZASIL.", "Konstrukcja zasilacza: sztywny do uginającego się (spadek, tętnienia, powrót)", 30.0f },
        { kDepth,       "GŁĘBIA",        "Analog Depth Engine: węzeł waraktorowy, różnice elementów L/P", 30.0f },
        { kPhase,       "FAZA",          "Pojemności pasożytnicze i sprzęgające: faza wynika z układu", 40.0f },
        { kHarmonics,   "HARMONICZNE",   "Lokalne sprzężenie zwrotne i punkt pracy stopni wzmacniających", 50.0f },
        { kCrosstalk,   "PRZESŁUCH",     "Pojemnościowe i masowe sprzężenie kanałów L/P", 20.0f },
        { kNoise,       "SZUM",          "0 = wyłączony, 50 % = poziom fizyczny, 100 % = +30 dB", 50.0f },
        { kDrift,       "DRYFT",         "Powolny dryft termiczny i elementów", 20.0f },
        { kTransformer, "TRANSFORMATOR", "Rdzeń i straty: duży i czysty do małego i nasycającego się (także cewki korektora)", 40.0f },
        { kDynamics,    "DYNAMIKA",      "Stałe czasowe przesunięcia polaryzacji: blokowanie siatki, katoda, emiter", 50.0f },
        { kMix,         "MIKS",          "Proporcja sygnału przetworzonego i suchego (z kompensacją latencji)", 100.0f },
    } };
    return m;
}

inline juce::StringArray modelNames()
{
    juce::StringArray s;
    for (int i = 0; i < static_cast<int> (engine::ModelId::Count); ++i)
        s.add (modelTitlePl (static_cast<engine::ModelId> (i)));
    return s;
}

inline const std::vector<engine::StageType>& transformerSlotTypes()
{
    static const std::vector<engine::StageType> t { engine::StageType::None, engine::StageType::TransformerNickel,
                                                    engine::StageType::TransformerSteel, engine::StageType::TransformerVintage };
    return t;
}

inline const std::vector<engine::StageType>& amplifierSlotTypes()
{
    static const std::vector<engine::StageType> t { engine::StageType::None, engine::StageType::Tube12AX7, engine::StageType::Tube12AU7,
                                                    engine::StageType::BjtClassA, engine::StageType::BjtModern, engine::StageType::OpAmpConsole,
                                                    engine::StageType::OpAmpDiscrete, engine::StageType::OpAmpModern, engine::StageType::OpAmpVintage,
                                                    engine::StageType::PentodeEF86 };
    return t;
}

inline const std::vector<engine::StageType>& eqTypes()
{
    static const std::vector<engine::StageType> t { engine::StageType::None, engine::StageType::EqPassive, engine::StageType::EqConsole };
    return t;
}

inline const std::vector<engine::StageType>& compTypes()
{
    static const std::vector<engine::StageType> t { engine::StageType::None, engine::StageType::CompVca, engine::StageType::CompOpto,
                                                    engine::StageType::CompFet, engine::StageType::CompVariMu };
    return t;
}

// every device the Analog Matrix accepts (index = value of the mxNType parameters)
inline const std::vector<engine::StageType>& matrixSlotTypes()
{
    using S = engine::StageType;
    static const std::vector<engine::StageType> t { S::None, S::TransformerNickel, S::TransformerSteel, S::TransformerVintage,
                                                    S::Tube12AX7, S::Tube12AU7, S::PentodeEF86, S::BjtClassA, S::BjtModern,
                                                    S::OpAmpConsole, S::OpAmpDiscrete, S::OpAmpModern, S::OpAmpVintage,
                                                    S::EqPassive, S::EqConsole, S::CompVca, S::CompOpto, S::CompFet, S::CompVariMu,
                                                    S::CustomNetlist };
    return t;
}

inline int matrixIndexOf (engine::StageType t)
{
    const auto& l = matrixSlotTypes();
    for (size_t i = 0; i < l.size(); ++i) if (l[i] == t) return static_cast<int> (i);
    return 0;
}

inline juce::StringArray namesOf (const std::vector<engine::StageType>& types)
{
    juce::StringArray s;
    for (auto t : types) s.add (stageNamePl (t));
    return s;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = [] (float v, int) { return String (v, 1) + " %"; };
    auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    auto hz = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz"; };
    auto num = [] (float v, int) { return String (v, 1); };
    auto F = [&layout] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float, int)> f)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, pl (name), r, def, AudioParameterFloatAttributes().withStringFromValueFunction (std::move (f))));
    };
    auto C = [&layout] (const char* id, const char* name, StringArray items, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, pl (name), items, def));
    };
    auto B = [&layout] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, pl (name), def));
    };
    auto logRange = [] (float lo, float hi, float centre)
    {
        NormalisableRange<float> r (lo, hi, 0.0f);
        r.setSkewForCentre (centre);
        return r;
    };

    for (const auto& m : macros())
        F (m.id, m.label, NormalisableRange<float> (0.0f, 100.0f, 0.01f), m.defaultValue, pct);

    F (kInTrim, "Trym wejścia", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, db);
    F (kOutTrim, "Trym wyjścia", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, db);
    F (kCalibration, "Kalibracja (0 dBFS =)", NormalisableRange<float> (8.0f, 28.0f, 0.5f), 18.0f, [] (float v, int) { return "+" + String (v, 1) + " dBu"; });
    F (kTemperature, "Temperatura układu", NormalisableRange<float> (5.0f, 70.0f, 0.1f), 25.0f, [] (float v, int) { return String (v, 1) + String::fromUTF8 (" °C"); });
    F (kAging, "Starzenie elementów", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 10.0f, pct);
    F (kMismatch, "Różnice elementów L/P", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, pct);
    F (kRandomization, "Losowość egzemplarza", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct);
    B (kMatching, "Parowanie elementów", false);
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { kSeed, 1 }, pl ("Numer seryjny egzemplarza"), 1, 9999, 1));
    B (kRecall, "Analog Recall", true);
    C (kPowerBus, "Magistrala zasilania", StringArray { pl ("Własny zasilacz"), "Magistrala A", "Magistrala B", "Magistrala C", "Magistrala D" }, 0);
    C (kMains, "Częstotliwość sieci", StringArray { "50 Hz", "60 Hz" }, 0);
    C (kOversampling, "Nadpróbkowanie", StringArray { "x1", "x2", "x4", "x8", "x16", "x32" }, 2);
    C (kQuality, "Jakość", StringArray { "Eko", pl ("Wysoka jakość") }, 1);
    C (kAutoGain, "Auto gain", StringArray { pl ("Wyłączony"), "Statyczny", pl ("Dopasowanie głośności") }, 1);
    B (kMonoSafe, "Bezpieczne mono", true);
    B (kBypass, "Obejście (bypass)", false);
    C (kMode, "Tryb", StringArray { pl ("Pojedyncze urządzenie"), pl ("Pełny tor analogowy"), pl ("Matryca analogowa") }, 0);
    C (kModel, "Model", modelNames(), 0);
    C (kSlotIn, "Tor: transformator wejściowy", namesOf (transformerSlotTypes()), 1);
    C (kSlotA, "Tor: wzmacniacz A", namesOf (amplifierSlotTypes()), 1);
    C (kSlotB, "Tor: wzmacniacz B", namesOf (amplifierSlotTypes()), 0);
    C (kSlotOut, "Tor: transformator wyjściowy", namesOf (transformerSlotTypes()), 2);

    // ---- Etap 2: equalisers
    C (kEqType, "Korektor", namesOf (eqTypes()), 0);
    C (kPqLowFreq, "Pasywny: częstotliwość basu", StringArray { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2);
    F (kPqLowBoost, "Pasywny: podbicie basu", NormalisableRange<float> (0.0f, 10.0f, 0.01f), 0.0f, num);
    F (kPqLowAtten, "Pasywny: tłumienie basu", NormalisableRange<float> (0.0f, 10.0f, 0.01f), 0.0f, num);
    C (kPqHighFreq, "Pasywny: częstotliwość podbicia góry", StringArray { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 4);
    F (kPqBandwidth, "Pasywny: szerokość pasma", NormalisableRange<float> (0.0f, 10.0f, 0.01f), 5.0f, num);
    F (kPqHighBoost, "Pasywny: podbicie góry", NormalisableRange<float> (0.0f, 10.0f, 0.01f), 0.0f, num);
    C (kPqAttenFreq, "Pasywny: częstotliwość tłumienia góry", StringArray { "5 kHz", "10 kHz", "20 kHz" }, 1);
    F (kPqHighAtten, "Pasywny: tłumienie góry", NormalisableRange<float> (0.0f, 10.0f, 0.01f), 0.0f, num);
    F (kCqHpf, "Konsolowy: filtr górnoprzepustowy", logRange (10.0f, 350.0f, 60.0f), 10.0f,
       [] (float v, int) { return v <= 12.0f ? String::fromUTF8 ("wył.") : String (roundToInt (v)) + " Hz"; });
    F (kCqLowFreq, "Konsolowy: bas - częstotliwość", logRange (30.0f, 450.0f, 110.0f), 100.0f, hz);
    F (kCqLowGain, "Konsolowy: bas - wzmocnienie", NormalisableRange<float> (-15.0f, 15.0f, 0.01f), 0.0f, db);
    F (kCqLmfFreq, "Konsolowy: niskie średnie - częst.", logRange (200.0f, 2500.0f, 700.0f), 600.0f, hz);
    F (kCqLmfGain, "Konsolowy: niskie średnie - wzm.", NormalisableRange<float> (-15.0f, 15.0f, 0.01f), 0.0f, db);
    F (kCqLmfQ, "Konsolowy: niskie średnie - Q", logRange (0.5f, 3.0f, 1.2f), 1.0f, num);
    F (kCqHmfFreq, "Konsolowy: wysokie średnie - częst.", logRange (600.0f, 7000.0f, 2000.0f), 3000.0f, hz);
    F (kCqHmfGain, "Konsolowy: wysokie średnie - wzm.", NormalisableRange<float> (-15.0f, 15.0f, 0.01f), 0.0f, db);
    F (kCqHmfQ, "Konsolowy: wysokie średnie - Q", logRange (0.5f, 3.0f, 1.2f), 1.0f, num);
    F (kCqHighFreq, "Konsolowy: góra - częstotliwość", logRange (1500.0f, 16000.0f, 5000.0f), 8000.0f, hz);
    F (kCqHighGain, "Konsolowy: góra - wzmocnienie", NormalisableRange<float> (-15.0f, 15.0f, 0.01f), 0.0f, db);

    // ---- compressor
    C (kCompType, "Kompresor", namesOf (compTypes()), 0);
    F (kCompThreshold, "Kompresor: próg", NormalisableRange<float> (-40.0f, 0.0f, 0.1f), -18.0f, [] (float v, int) { return String (v, 1) + " dBFS"; });
    F (kCompRatio, "Kompresor: ratio", logRange (1.0f, 30.0f, 5.0f), 4.0f, [] (float v, int) { return v > 20.0f ? String::fromUTF8 ("WSZYSTKIE") : String (v, 1) + ":1"; });
    F (kCompAttack, "Kompresor: atak", logRange (0.02f, 100.0f, 5.0f), 10.0f, [] (float v, int) { return v < 1.0f ? String (roundToInt (v * 1000.0f)) + String::fromUTF8 (" µs") : String (v, 1) + " ms"; });
    F (kCompRelease, "Kompresor: powrót", logRange (20.0f, 3000.0f, 300.0f), 300.0f, [] (float v, int) { return v >= 2500.0f ? String ("AUTO") : String (roundToInt (v)) + " ms"; });
    F (kCompMakeup, "Kompresor: wzmocnienie wyjściowe", NormalisableRange<float> (0.0f, 24.0f, 0.01f), 0.0f, db);
    F (kCompScHpf, "Kompresor: filtr toru bocznego", logRange (20.0f, 400.0f, 90.0f), 60.0f, hz);
    F (kCompMix, "Kompresor: miks równoległy", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 100.0f, pct);
    B (kCompLink, "Kompresor: połączenie stereo", true);
    C (kCompOrder, "Kolejność w torze", StringArray { pl ("Korektor → kompresor"), pl ("Kompresor → korektor") }, 0);

    // ---- Etap 3: Analog Matrix (default: nickel input transformer, 12AX7, FET-input op-amp buffer, steel output)
    {
        const engine::StageType defaults[8] = { engine::StageType::TransformerNickel, engine::StageType::Tube12AX7, engine::StageType::OpAmpModern,
                                                engine::StageType::TransformerSteel, engine::StageType::None, engine::StageType::None,
                                                engine::StageType::None, engine::StageType::None };
        for (int k = 0; k < 8; ++k)
        {
            const String n = pl ("Matryca ") + String (k + 1) + ": ";
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { mxTypeId (k), 1 }, n + pl ("urządzenie"), namesOf (matrixSlotTypes()), matrixIndexOf (defaults[k])));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { mxOnId (k), 1 }, n + pl ("włączone"), true));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { mxTrimId (k), 1 }, n + pl ("wysterowanie"), NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
                                                               AudioParameterFloatAttributes().withStringFromValueFunction (db)));
        }
        C (kMxParallel, "Matryca: połączenie", StringArray { pl ("Szeregowo (1 → 8)"), pl ("Równolegle (tor A ‖ tor B)") }, 0);
        F (kMxBlend, "Matryca: udział toru B", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 50.0f, pct);
    }

    // ---- Etap 4
    F (kStereoReal, "Realizm stereo", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 30.0f, pct);

    // ---- power network
    F (kMainsVoltage, "Napięcie sieci", NormalisableRange<float> (-10.0f, 10.0f, 0.1f), 0.0f, [] (float v, int) { return (v >= 0.0f ? "+" : "") + String (v, 1) + " %"; });
    F (kGroundLoop, "Pętla masy", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct);
    F (kBusCrosstalk, "Przesłuch między ścieżkami", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct);
    return layout;
}

// cached raw parameter pointers for the audio thread
struct ParamCache
{
    std::array<std::atomic<float>*, 12> macro {};
    // all parameters, looked up by id without allocation (safe on the audio thread)
    std::vector<std::pair<std::string, std::atomic<float>*>> p;

    void bind (juce::AudioProcessorValueTreeState& s)
    {
        for (size_t i = 0; i < 12; ++i) macro[i] = s.getRawParameterValue (macros()[i].id);
        for (auto* prm : s.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                p.emplace_back (rp->getParameterID().toStdString(), s.getRawParameterValue (rp->getParameterID()));
        recall = get (kRecall);
    }

    std::atomic<float>* get (const char* id) const noexcept
    {
        for (const auto& e : p)
            if (std::strcmp (e.first.c_str(), id) == 0) return e.second;
        return nullptr;
    }

    float v (const char* id) const noexcept
    {
        auto* a = get (id);
        return a != nullptr ? a->load() : 0.0f;
    }

    std::atomic<float>* recall = nullptr;

    engine::EngineParams toEngine() const
    {
        engine::EngineParams e;
        auto m = [this] (int i) { return static_cast<double> (macro[static_cast<size_t> (i)]->load()) * 0.01; };
        e.drive = m (0); e.load = m (1); e.sag = m (2); e.depth = m (3); e.phase = m (4); e.harmonics = m (5);
        e.crosstalk = m (6); e.noise = m (7); e.drift = m (8); e.transformer = m (9); e.dynamics = m (10); e.mix = m (11);
        e.inputTrimDb = v (kInTrim); e.outputTrimDb = v (kOutTrim);
        e.calibrationDbu = v (kCalibration); e.ambientC = v (kTemperature);
        e.aging = v (kAging) * 0.01; e.mismatch = v (kMismatch) * 0.01; e.randomization = v (kRandomization) * 0.01;
        e.matching = v (kMatching) > 0.5f;
        e.seed = static_cast<std::uint64_t> (std::max (1.0f, v (kSeed)));
        e.powerGroup = static_cast<int> (v (kPowerBus));
        e.mainsHz = v (kMains) > 0.5f ? 60.0 : 50.0;
        static const int factors[6] = { 1, 2, 4, 8, 16, 32 };
        e.oversampling = factors[juce::jlimit (0, 5, static_cast<int> (v (kOversampling)))];
        e.highQuality = v (kQuality) > 0.5f;
        e.autoGain = static_cast<int> (v (kAutoGain));
        e.monoSafe = v (kMonoSafe) > 0.5f;
        e.bypass = v (kBypass) > 0.5f;
        const int mode = static_cast<int> (v (kMode) + 0.5f);
        e.mode = mode == 2 ? engine::EngineMode::Matrix : (mode == 1 ? engine::EngineMode::FullChain : engine::EngineMode::SingleAnalog);
        e.model = static_cast<engine::ModelId> (juce::jlimit (0, static_cast<int> (engine::ModelId::Count) - 1, static_cast<int> (v (kModel))));
        auto pick = [] (const std::vector<engine::StageType>& list, float idx) { return list[static_cast<size_t> (juce::jlimit (0, static_cast<int> (list.size()) - 1, static_cast<int> (idx)))]; };
        e.slotIn = pick (transformerSlotTypes(), v (kSlotIn));
        e.slotA = pick (amplifierSlotTypes(), v (kSlotA));
        e.slotB = pick (amplifierSlotTypes(), v (kSlotB));
        e.slotOut = pick (transformerSlotTypes(), v (kSlotOut));

        e.eqType = pick (eqTypes(), v (kEqType));
        e.peq.lowFreq = static_cast<int> (v (kPqLowFreq)); e.peq.lowBoost = v (kPqLowBoost); e.peq.lowAtten = v (kPqLowAtten);
        e.peq.highFreq = static_cast<int> (v (kPqHighFreq)); e.peq.bandwidth = v (kPqBandwidth); e.peq.highBoost = v (kPqHighBoost);
        e.peq.attenFreq = static_cast<int> (v (kPqAttenFreq)); e.peq.highAtten = v (kPqHighAtten);
        e.ceq.hpf = v (kCqHpf); e.ceq.lowFreq = v (kCqLowFreq); e.ceq.lowGain = v (kCqLowGain);
        e.ceq.lmfFreq = v (kCqLmfFreq); e.ceq.lmfGain = v (kCqLmfGain); e.ceq.lmfQ = v (kCqLmfQ);
        e.ceq.hmfFreq = v (kCqHmfFreq); e.ceq.hmfGain = v (kCqHmfGain); e.ceq.hmfQ = v (kCqHmfQ);
        e.ceq.highFreq = v (kCqHighFreq); e.ceq.highGain = v (kCqHighGain);

        e.compType = pick (compTypes(), v (kCompType));
        e.comp.threshold = v (kCompThreshold); e.comp.ratio = v (kCompRatio);
        e.comp.attackMs = v (kCompAttack); e.comp.releaseMs = v (kCompRelease);
        e.comp.makeupDb = v (kCompMakeup); e.comp.scHpf = v (kCompScHpf); e.comp.mix = v (kCompMix) * 0.01;
        e.comp.link = v (kCompLink) > 0.5f;
        e.compBeforeEq = v (kCompOrder) > 0.5f;

        for (int k = 0; k < 8; ++k)
        {
            auto& m = e.matrix[static_cast<size_t> (k)];
            m.type = pick (matrixSlotTypes(), v (mxTypeId (k)));
            m.on = v (mxOnId (k)) > 0.5f;
            m.trimDb = v (mxTrimId (k));
        }
        e.matrixParallel = v (kMxParallel) > 0.5f;
        e.matrixBlend = v (kMxBlend) * 0.01;

        e.stereoRealism = v (kStereoReal) * 0.01;
        e.mainsVoltage = v (kMainsVoltage) * 0.01;
        e.groundLoop = v (kGroundLoop) * 0.01;
        e.busCrosstalk = v (kBusCrosstalk) * 0.01;
        return e;
    }
};

} // namespace mateo::params
