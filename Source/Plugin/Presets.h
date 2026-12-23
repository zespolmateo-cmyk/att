// Mateo Engineering Studio Pro - factory presets (whole circuit + environment), Polish names
#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <utility>

namespace mateo::presets
{

struct Preset
{
    const char* name;       // UTF-8
    const char* category;   // UTF-8
    std::vector<std::pair<const char*, float>> values; // parameter id -> real value
};

inline const std::vector<Preset>& factory()
{
    static const std::vector<Preset> p {
        { "Start - Brit klasa A", "Start", { { "model", 0 }, { "mode", 0 } } },
        { "Wokal - ciepły preamp brytyjski", "Wokal", { { "model", 0 }, { "drive", 58 }, { "harmonics", 55 }, { "transformer", 45 }, { "depth", 35 }, { "load", 30 }, { "dynamics", 45 } } },
        { "Wokal - jedwabista lampa", "Wokal", { { "model", 4 }, { "drive", 52 }, { "harmonics", 40 }, { "transformer", 35 }, { "depth", 40 }, { "dynamics", 55 }, { "sag", 35 } } },
        { "Wokal - lampa AX7 do przodu", "Wokal", { { "model", 3 }, { "drive", 60 }, { "harmonics", 62 }, { "transformer", 40 }, { "depth", 30 }, { "load", 40 } } },
        { "Wokal - pentoda EF86 z bliska", "Wokal", { { "model", 9 }, { "drive", 55 }, { "harmonics", 45 }, { "dynamics", 55 }, { "depth", 30 } } },
        { "Wokal - pasywny LC + opto", "Wokal", { { "model", 0 }, { "eqType", 1 }, { "pqLowFreq", 3 }, { "pqLowBoost", 2.5f }, { "pqHighFreq", 4 }, { "pqHighBoost", 4 }, { "pqBandwidth", 6 }, { "pqAttenFreq", 2 }, { "pqHighAtten", 2 },
                                                  { "compType", 2 }, { "compThreshold", -24 }, { "compMakeup", 4 } } },
        { "Wokal - konsola + FET", "Wokal", { { "model", 1 }, { "eqType", 2 }, { "cqHpf", 90 }, { "cqLmfFreq", 350 }, { "cqLmfGain", -2.5f }, { "cqHmfFreq", 3500 }, { "cqHmfGain", 2.0f }, { "cqHighFreq", 10000 }, { "cqHighGain", 2.5f },
                                              { "compType", 3 }, { "compThreshold", -22 }, { "compRatio", 4 }, { "compAttack", 0.8f }, { "compRelease", 150 }, { "compMakeup", 5 } } },
        { "Chórki - klej konsoli", "Wokal", { { "model", 1 }, { "drive", 62 }, { "harmonics", 45 }, { "crosstalk", 35 }, { "depth", 45 }, { "powerBus", 1 }, { "busCrosstalk", 25 } } },
        { "Bus - kanał konsoli + VCA", "Bus", { { "model", 1 }, { "drive", 55 }, { "crosstalk", 30 }, { "depth", 40 }, { "powerBus", 1 },
                                                { "compType", 1 }, { "compThreshold", -16 }, { "compRatio", 2 }, { "compAttack", 10 }, { "compRelease", 2600 }, { "compMakeup", 2 } } },
        { "Bus - amerykańskie żelazo", "Bus", { { "model", 2 }, { "drive", 55 }, { "transformer", 50 }, { "harmonics", 50 }, { "depth", 35 } } },
        { "Mastering - delikatne żelazo + vari-mu", "Mastering", { { "model", 5 }, { "drive", 45 }, { "transformer", 35 }, { "depth", 25 }, { "noise", 0 }, { "drift", 0 }, { "oversampling", 3 },
                                                                   { "compType", 4 }, { "compThreshold", -14 }, { "compRatio", 3 }, { "compAttack", 2 }, { "compRelease", 2600 }, { "compMix", 100 } } },
        { "Mastering - pasywny LC (wierzch i dół)", "Mastering", { { "model", 5 }, { "eqType", 1 }, { "pqLowFreq", 1 }, { "pqLowBoost", 3 }, { "pqLowAtten", 2 }, { "pqHighFreq", 6 }, { "pqHighBoost", 2.5f }, { "pqBandwidth", 9 },
                                                                    { "noise", 0 }, { "drift", 0 }, { "oversampling", 3 } } },
        { "Mastering - czysty punkt odniesienia", "Mastering", { { "model", 7 }, { "drive", 40 }, { "depth", 10 }, { "noise", 0 }, { "drift", 0 }, { "crosstalk", 0 } } },
        { "Perkusja - pchnięty tranzystor + FET", "Perkusja", { { "model", 6 }, { "drive", 75 }, { "harmonics", 70 }, { "dynamics", 70 }, { "sag", 55 },
                                                                { "compType", 3 }, { "compThreshold", -26 }, { "compRatio", 25 }, { "compAttack", 0.2f }, { "compRelease", 80 }, { "compMix", 45 } } },
        { "Bas - nasycone żelazo", "Bas", { { "model", 5 }, { "drive", 70 }, { "transformer", 80 }, { "load", 55 } } },
        { "Lo-Fi - stary układ scalony", "Kreatywne", { { "model", 8 }, { "drive", 78 }, { "harmonics", 70 }, { "noise", 70 }, { "drift", 50 }, { "aging", 60 } } },
        { "Kreatywne - zmęczony egzemplarz z przydźwiękiem", "Kreatywne", { { "model", 3 }, { "drive", 65 }, { "aging", 85 }, { "drift", 70 }, { "noise", 65 }, { "sag", 80 }, { "mismatch", 70 }, { "groundLoop", 45 }, { "mainsVoltage", -6 } } },
        { "Tor - żelazo > AX7 > klasa A > żelazo", "Tor", { { "mode", 1 }, { "slotIn", 1 }, { "slotA", 1 }, { "slotB", 3 }, { "slotOut", 2 }, { "drive", 50 } } },
        { "Tor - pełny: EF86 > pasywny LC > opto > żelazo", "Tor", { { "mode", 1 }, { "slotIn", 1 }, { "slotA", 9 }, { "slotB", 0 }, { "slotOut", 3 }, { "eqType", 1 }, { "pqLowBoost", 3 }, { "pqHighBoost", 3 },
                                                                       { "compType", 2 }, { "compThreshold", -22 }, { "compMakeup", 3 } } },
        { "Tor - stal > op-amp dyskretny > konsola EQ > VCA", "Tor", { { "mode", 1 }, { "slotIn", 2 }, { "slotA", 6 }, { "slotB", 0 }, { "slotOut", 3 }, { "eqType", 2 }, { "cqHighGain", 2 },
                                                                          { "compType", 1 }, { "compThreshold", -18 }, { "compRatio", 4 }, { "drive", 55 } } },
        // Etap 3: Analog Matrix (mxNType: 0 brak, 1 nikiel, 2 stal, 3 stal vintage, 4 12AX7, 5 12AU7, 6 EF86, 7 BJT kl. A,
        // 8 BJT dyskretny, 9 op-amp konsolowy, 10 op-amp dyskretny, 11 op-amp nowoczesny, 12 op-amp vintage,
        // 13 pasywny LC, 14 konsolowy EQ, 15 VCA, 16 opto, 17 FET, 18 vari-mu, 19 układ z Circuit Lab)
        { "Matryca - lampa, bufor, żelazo", "Matryca", { { "mode", 2 }, { "mx1Type", 1 }, { "mx2Type", 4 }, { "mx3Type", 11 }, { "mx4Type", 2 }, { "drive", 55 } } },
        { "Matryca - równolegle: lampa + czysty tor", "Matryca", { { "mode", 2 }, { "mxParallel", 1 }, { "mx1Type", 1 }, { "mx2Type", 4 }, { "mx3Type", 11 }, { "mx4Type", 3 },
                                                                   { "mxBlend", 40 }, { "mx2Trim", 6 }, { "drive", 55 } } },
        { "Matryca - wokal: EF86, bufor, opto, pasywny LC, żelazo", "Matryca", { { "mode", 2 }, { "mx1Type", 1 }, { "mx2Type", 6 }, { "mx3Type", 11 }, { "mx4Type", 16 }, { "mx5Type", 13 }, { "mx6Type", 3 },
                                                                            { "compThreshold", -22 }, { "compMakeup", 3 }, { "pqHighBoost", 3 }, { "pqLowBoost", 2 } } },
        { "Matryca - lampa i tranzystor równolegle", "Matryca", { { "mode", 2 }, { "mxParallel", 1 }, { "mx1Type", 1 }, { "mx2Type", 4 }, { "mx3Type", 11 }, { "mx4Type", 2 },
                                                                    { "mx5Type", 2 }, { "mx6Type", 7 }, { "mx7Type", 3 }, { "mx8Type", 0 }, { "mxBlend", 50 } } },
        { "Matryca - FET równolegle (Nowy Jork)", "Matryca", { { "mode", 2 }, { "mxParallel", 1 }, { "mx1Type", 9 }, { "mx2Type", 17 }, { "mx3Type", 0 }, { "mx4Type", 0 },
                                                                 { "compThreshold", -30 }, { "compRatio", 25 }, { "compAttack", 0.2f }, { "compRelease", 120 }, { "compMakeup", 8 },
                                                                 { "mxBlend", 60 } } },
        { "Matryca - lampa prosto w transformator (lekcja impedancji)", "Matryca", { { "mode", 2 }, { "mx1Type", 4 }, { "mx2Type", 2 }, { "mx3Type", 0 }, { "mx4Type", 0 } } },
    };
    return p;
}

// Library of matrix chains: only the matrix is changed (the rest of the settings stay)
struct MatrixChain
{
    const char* name;   // UTF-8
    bool parallel;
    float blend;
    int types[8];
    float trims[8];
};

inline const std::vector<MatrixChain>& matrixChains()
{
    static const std::vector<MatrixChain> c {
        { "Lampa, bufor, żelazo",                    false, 50, { 1, 4, 11, 2, 0, 0, 0, 0 },   { 0, 0, 0, 0, 0, 0, 0, 0 } },
        { "Brytyjski klasy A, bufor, pasywny LC",    false, 50, { 1, 7, 11, 13, 2, 0, 0, 0 },   { 0, 0, 0, 0, 0, 0, 0, 0 } },
        { "Konsola: op-amp, EQ, VCA, op-amp",        false, 50, { 9, 14, 15, 9, 0, 0, 0, 0 },  { 0, 0, 0, 0, 0, 0, 0, 0 } },
        { "Wokal: nikiel, EF86, bufor, opto, LC",    false, 50, { 1, 6, 11, 16, 13, 3, 0, 0 },  { 0, 0, 0, 0, 0, 0, 0, 0 } },
        { "Mastering: stal, vari-mu, LC, stal",      false, 50, { 2, 18, 13, 2, 0, 0, 0, 0 },  { 0, -3, 0, 0, 0, 0, 0, 0 } },
        { "Równolegle: lampa ‖ czysty",              true,  40, { 1, 4, 11, 3, 0, 0, 0, 0 },   { 0, 6, 0, 0, 0, 0, 0, 0 } },
        { "Równolegle: lampa ‖ tranzystor",          true,  50, { 1, 4, 11, 2, 2, 7, 3, 0 },   { 0, 0, 0, 0, 0, 0, 0, 0 } },
        { "Równolegle: FET ‖ czysty (Nowy Jork)",    true,  60, { 9, 17, 0, 0, 0, 0, 0, 0 },   { 0, 6, 0, 0, 0, 0, 0, 0 } },
        { "Układ z Circuit Lab między żelazem",      false, 50, { 1, 19, 11, 2, 0, 0, 0, 0 },  { 0, -20, 0, 0, 0, 0, 0, 0 } },
        { "Pusta matryca",                           false, 50, { 0, 0, 0, 0, 0, 0, 0, 0 },    { 0, 0, 0, 0, 0, 0, 0, 0 } },
    };
    return c;
}

} // namespace mateo::presets
