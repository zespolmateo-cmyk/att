// Mateo Engineering Studio Pro - Etap 5: library of manufacturer models
// Real part numbers with parameters close to the SPICE models published by the manufacturers
// (diodes, bipolar transistors, JFETs, MOSFETs, triodes, op-amps). The SPICE parser pulls a part
// from here automatically when a netlist uses its name without defining it.
// Op-amp subcircuits use the industry pin order:  IN+  IN-  V+  V-  OUT
#pragma once

#include <string>
#include <vector>

namespace mateo::circuit
{

struct LibraryEntry
{
    const char* name;
    const char* kind;         // "D", "NPN", "PNP", "NJF", "PJF", "NMOS", "TRIODE", "OPAMP"
    const char* maker;
    const char* description;  // Polish, UTF-8
    const char* spice;        // .model line or .subckt block
};

inline const std::vector<LibraryEntry>& libraryEntries()
{
    static const std::vector<LibraryEntry> lib {
        // ---- diodes ----
        { "1N4148", "D", "Vishay / onsemi", "Szybka dioda krzemowa, klasyczny clipper w przesterach.",
          ".model 1N4148 D IS=2.52n N=1.752 RS=0.568 CJO=4p" },
        { "1N914", "D", "Fairchild", "Odpowiednik 1N4148 starszej produkcji.",
          ".model 1N914 D IS=2.52n N=1.752 RS=0.568 CJO=4p" },
        { "1N4001", "D", "Diodes Inc.", "Dioda prostownicza 1 A - zasilacze, mostki.",
          ".model 1N4001 D IS=14.1n N=1.984 RS=33.9m CJO=25.9p" },
        { "1N34A", "D", "Sylvania", "Dioda germanowa: niski próg 0,3 V, miękkie obcinanie.",
          ".model 1N34A D IS=130n N=1.3 RS=7 CJO=1p" },
        { "BAT41", "D", "STMicroelectronics", "Dioda Schottky'ego: próg ok. 0,4 V.",
          ".model BAT41 D IS=0.4n N=1.05 RS=10 CJO=2p" },
        { "LED_RED", "D", "ogólny", "Czerwona dioda LED: twarde obcinanie przy ok. 1,8 V.",
          ".model LED_RED D IS=7.6e-18 N=2 RS=5 CJO=40p" },
        // ---- bipolar transistors ----
        { "2N3904", "NPN", "onsemi", "Uniwersalny NPN małej mocy.",
          ".model 2N3904 NPN IS=6.734f BF=416.4 BR=0.7371 NF=1 VAF=74.03 CJE=4.493p CJC=3.638p" },
        { "2N2222A", "NPN", "onsemi", "NPN średniej mocy, stopnie wyjściowe i bufory.",
          ".model 2N2222A NPN IS=14.34f BF=255.9 BR=6.092 NF=1 VAF=74.03 CJE=22.01p CJC=7.306p" },
        { "BC549C", "NPN", "Philips", "Niskoszumny NPN o wysokim wzmocnieniu - przedwzmacniacze.",
          ".model BC549C NPN IS=7.049f BF=490 BR=1 NF=1 VAF=62.8 CJE=11.5p CJC=5.25p" },
        { "BC109C", "NPN", "Mullard", "Klasyczny NPN z brytyjskich konsolet lat 60.",
          ".model BC109C NPN IS=1.8f BF=420 BR=2 NF=1 VAF=80 CJE=8p CJC=4p" },
        { "2N5088", "NPN", "Fairchild", "NPN o bardzo wysokim wzmocnieniu (β ok. 1000).",
          ".model 2N5088 NPN IS=5.9f BF=1122 BR=1.2 NF=1 VAF=62 CJE=5p CJC=4.5p" },
        { "2N3906", "PNP", "onsemi", "Uniwersalny PNP, para do 2N3904.",
          ".model 2N3906 PNP IS=1.41f BF=180.7 BR=4.977 NF=1 VAF=18.7 CJE=8.063p CJC=9.728p" },
        { "BC559C", "PNP", "Philips", "Niskoszumny PNP, para do BC549C.",
          ".model BC559C PNP IS=4f BF=420 BR=2 NF=1 VAF=45 CJE=12p CJC=7p" },
        { "AC128", "PNP", "Philips", "Germanowy PNP: niski β, duży prąd upływu, miękki charakter fuzzów.",
          ".model AC128 PNP IS=200n BF=90 BR=4 NF=1 VAF=30 CJE=50p CJC=30p EG=0.67" },
        // ---- JFETs ----
        { "2N5457", "NJF", "onsemi", "JFET N ogólnego przeznaczenia - bufory, wzmacniacze.",
          ".model 2N5457 NJF VTO=-1.372 BETA=1.125m LAMBDA=2.3m IS=181.3f CGS=4.5p CGD=4.5p" },
        { "2N5458", "NJF", "onsemi", "JFET N o wyższym prądzie IDSS.",
          ".model 2N5458 NJF VTO=-2.0 BETA=0.9m LAMBDA=2.5m IS=181f CGS=4.5p CGD=4.5p" },
        { "J201", "NJF", "Vishay", "JFET o niskim progu - bardzo czułe bufory i booster.",
          ".model J201 NJF VTO=-0.8 BETA=1.3m LAMBDA=3m IS=100f CGS=4p CGD=3p" },
        { "2SK30A", "NJF", "Toshiba", "Japoński JFET z klasycznych przedwzmacniaczy.",
          ".model 2SK30A NJF VTO=-1.2 BETA=2.1m LAMBDA=4m IS=50f CGS=8p CGD=2.5p" },
        { "MPF102", "NJF", "Motorola", "JFET N z szerokim zakresem IDSS.",
          ".model MPF102 NJF VTO=-3.0 BETA=0.6m LAMBDA=2m IS=33f CGS=3p CGD=3p" },
        // ---- MOSFETs (W/L = 100 by default) ----
        { "2N7000", "NMOS", "onsemi", "MOSFET N małej mocy - wzmacniacze w stylu lampowym.",
          ".model 2N7000 NMOS VTO=2.0 KP=5e-4 LAMBDA=0.01 CGSO=4e-7 CGDO=1e-7" },
        { "BS170", "NMOS", "onsemi", "MOSFET N małej mocy, krewniak 2N7000.",
          ".model BS170 NMOS VTO=1.8 KP=6e-4 LAMBDA=0.01 CGSO=3e-7 CGDO=0.8e-7" },
        { "IRF510", "NMOS", "Vishay", "MOSFET mocy - stopnie wyjściowe.",
          ".model IRF510 NMOS VTO=3.8 KP=0.015 LAMBDA=0.003 CGSO=1.8e-6 CGDO=0.3e-6" },
        // ---- triodes (Koren model, wrappers around the built-in triode) ----
        { "6SN7", "TRIODE", "RCA", "Podwójna trioda oktalowa o niskim μ - stopnie sterujące.",
          ".subckt 6SN7 P G K PARAMS: EMISSION=1\nX1 P G K TRIODE MU=20 EX=1.3 KG1=1730 KP=245 KVB=300 CGK=2.4p CGP=4p CPK=0.7p EMISSION={EMISSION}\n.ends" },
        { "6922", "TRIODE", "Philips", "Trioda E88CC/6922 - niski szum, przedwzmacniacze hi-fi.",
          ".subckt 6922 P G K PARAMS: EMISSION=1\nX1 P G K TRIODE MU=28 EX=1.3 KG1=330 KP=320 KVB=300 CGK=3.1p CGP=1.4p CPK=0.18p EMISSION={EMISSION}\n.ends" },
        { "12BH7", "TRIODE", "RCA", "Trioda o dużym prądzie - bufory katodowe.",
          ".subckt 12BH7 P G K PARAMS: EMISSION=1\nX1 P G K TRIODE MU=16.4 EX=1.3 KG1=865 KP=210 KVB=300 CGK=3.2p CGP=2.6p CPK=0.5p EMISSION={EMISSION}\n.ends" },
        { "5751", "TRIODE", "GE", "Odmiana 12AX7 o niższym wzmocnieniu (μ 70).",
          ".subckt 5751 P G K PARAMS: EMISSION=1\nX1 P G K TRIODE MU=70 EX=1.4 KG1=1150 KP=600 KVB=300 CGK=1.6p CGP=1.7p CPK=0.46p EMISSION={EMISSION}\n.ends" },
        { "12AY7", "TRIODE", "GE", "Trioda o średnim μ z klasycznych preampów.",
          ".subckt 12AY7 P G K PARAMS: EMISSION=1\nX1 P G K TRIODE MU=44 EX=1.35 KG1=1220 KP=400 KVB=300 CGK=1.3p CGP=1.3p CPK=0.6p EMISSION={EMISSION}\n.ends" },
        // ---- op-amps (pins: IN+ IN- V+ V- OUT) ----
        { "TL072", "OPAMP", "Texas Instruments", "Podwójny op-amp JFET - efekty, filtry.",
          ".subckt TL072 INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP GBW=3MEG SR=13MEG AOL=106 ROUT=75 HEADROOM=1.5\n.ends" },
        { "NE5532", "OPAMP", "Signetics", "Klasyk konsolet: niski szum, duża wydajność prądowa.",
          ".subckt NE5532 INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP GBW=10MEG SR=9MEG AOL=100 ROUT=40 HEADROOM=1.4\n.ends" },
        { "NE5534", "OPAMP", "Signetics", "Pojedynczy 5534 - wzmacniacze mikrofonowe.",
          ".subckt NE5534 INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP GBW=10MEG SR=13MEG AOL=100 ROUT=30 HEADROOM=1.3\n.ends" },
        { "LM741", "OPAMP", "National", "Pierwszy popularny op-amp: wolny slew rate, ciepłe zniekształcenia.",
          ".subckt LM741 INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP GBW=1MEG SR=0.5MEG AOL=106 ROUT=75 HEADROOM=2\n.ends" },
        { "RC4558", "OPAMP", "Texas Instruments", "Op-amp z klasycznych overdrive'ów.",
          ".subckt RC4558 INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP GBW=3MEG SR=1.7MEG AOL=100 ROUT=60 HEADROOM=1.6\n.ends" },
        { "OPA2134", "OPAMP", "Texas Instruments", "Audiofilski op-amp FET, bardzo niskie zniekształcenia.",
          ".subckt OPA2134 INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP GBW=8MEG SR=20MEG AOL=120 ROUT=30 HEADROOM=1.2\n.ends" },
        { "LM358", "OPAMP", "onsemi", "Tani op-amp z pojedynczym zasilaniem.",
          ".subckt LM358 INP INN VCC VEE OUT\nX1 INP INN OUT VCC VEE OPAMP GBW=1MEG SR=0.3MEG AOL=100 ROUT=100 HEADROOM=1.5\n.ends" },
    };
    return lib;
}

inline const LibraryEntry* findLibraryEntry (const std::string& nameUpper)
{
    for (const auto& e : libraryEntries())
        if (nameUpper == e.name) return &e;
    return nullptr;
}

} // namespace mateo::circuit
