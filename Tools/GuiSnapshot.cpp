// Renders the editor (every page, several themes) to PNG files while real audio runs through
// the processor. Used to check the interface without a DAW: build with -DMATEO_BUILD_SNAPSHOT=ON.
#include "../Source/Plugin/PluginProcessor.h"
#include "../Source/Plugin/PluginEditor.h"
#include "../Source/Plugin/Gui/Logo.h"
#include "../Source/Plugin/Settings.h"
#include "../Source/Plugin/HeadphoneProfiles.h"
#include "../Source/Plugin/ListeningProfiles.h"
#include "../Tests/SimulatedDevice.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <thread>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();

    // "icon": the application icons (Resources/icon_512.png, icon_64.png) and a logo preview
    if (argc > 2 && juce::String (argv[2]) == "icon")
    {
        for (int size : { 512, 64, 32 })
        {
            auto img = mateo::gui::renderInfinityIcon (size);
            auto f = outDir.getChildFile ("icon_" + juce::String (size) + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
        }
        return 0;
    }

    // preferences in a temporary file; a simulated 16-channel interface with a loopback cable on channel 15
    const auto prefs = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_snapshot_prefs.settings");
    prefs.deleteFile();
    mateo::GlobalSettings::useFileForTesting (prefs);
    mateo::GlobalSettings::get().setLoopbackChoice (mateo::testing::SimulatedDevice::kLoopChannel, mateo::testing::SimulatedDevice::kLoopChannel, -30.0);
    // ACOUSTIC LAB: a fresh session in a temporary file; the simulated room answers on input 3
    const auto session = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_snapshot_acoustic.json");
    session.deleteFile();
    mateo::AcousticSession::useFileForTesting (session);
    const auto profiles = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_snapshot_profiles");
    profiles.deleteRecursively();
    mateo::CorrectionProfiles::useFolderForTesting (profiles);
    const auto phones = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_snapshot_headphones");
    phones.deleteRecursively();
    mateo::HeadphoneProfiles::useFolderForTesting (phones);
    const auto listening = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_snapshot_listening");
    listening.deleteRecursively();
    mateo::ListeningProfiles::useFolderForTesting (listening);
    const auto micFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Sonarworks XREF20 - 30deg.txt");
    {
        juce::String t ("\"Sens Factor =-0.8dB, SERNO: 10001\"\n");
        const auto shelf = mateo::testing::Room::micShelf (48000.0);
        for (double hz = 5.0; hz < 24000.0; hz *= std::pow (2.0, 1.0 / 12.0))
            t << juce::String (hz, 2) << "\t" << juce::String (10.0 * std::log10 (shelf.magnitudeSquared (hz, 48000.0)), 3) << "\n";
        micFile.replaceWithText (t);
    }
    mateo::testing::SimulatedDeviceManager simDevice (1137, true);
    simDevice.openAll();

    auto procHeap = std::make_unique<MateoProcessor>();   // on the heap: the plugin is ~450 KB, Windows threads get 1 MB of stack
    auto& proc = *procHeap;
    proc.setRateAndBufferSizeDetails (48000.0, 512);
    proc.prepareToPlay (48000.0, 512);

    std::atomic<bool> stop { false }, pauseAudio { false }, audioPaused { false };
    std::atomic<int> busChannels { 2 };      // etap M6: a 3.1 monitor bus for some shots
    std::atomic<bool> feedStop { false };     // etap M8: the simulated sound of Windows
    std::thread windowsFeed;
    bool standaloneRouting = false;
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        double ph = 0.0, t = 0.0;
        juce::Random rnd (3);
        float lp = 0.0f;
        auto start = std::chrono::steady_clock::now();
        long long blocks = 0;
        while (! stop)
        {
            if (pauseAudio) { audioPaused = true; std::this_thread::sleep_for (std::chrono::milliseconds (2)); start = std::chrono::steady_clock::now(); blocks = 0; continue; }
            audioPaused = false;
            if (b.getNumChannels() != busChannels.load()) b.setSize (busChannels.load(), 512);
            b.clear();
            for (int i = 0; i < 512; ++i)
            {
                // vocal-like test signal: glottal saw with vibrato, syllable envelope, breath noise
                const double f0 = 196.0 * (1.0 + 0.012 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t));
                ph += f0 / 48000.0;
                if (ph >= 1.0) ph -= 1.0;
                const double saw = 2.0 * ph - 1.0;
                lp += 0.18f * (static_cast<float> (saw) - lp);
                const double env = 0.55 + 0.45 * std::sin (2.0 * juce::MathConstants<double>::pi * 1.7 * t);
                // a kick-like hit every 0.5 s (decaying 60 Hz body and a short click) for the transient panel
                const double th = std::fmod (t, 0.5);
                const double kick = 0.45 * std::exp (-th / 0.07) * std::sin (2.0 * juce::MathConstants<double>::pi * (55.0 + 90.0 * std::exp (-th / 0.01)) * th)
                                  + 0.2 * std::exp (-th / 0.0015) * std::sin (2.0 * juce::MathConstants<double>::pi * 3000.0 * th);
                const float s = static_cast<float> (0.3 * env * (lp + 0.25 * saw) + kick + 0.01 * (rnd.nextFloat() - 0.5f));
                if (b.getNumChannels() == 16)
                {
                    // etap M9: a third-order AmbiX scene - the voice at 25 deg left, 5 up; the kick at 60 deg
                    // right; quiet room noise from everywhere
                    static double yv[16], yk[16];
                    static bool once = false;
                    if (! once) { mateo::ambi::sh (3, 25.0, 5.0, mateo::ambi::Norm::SN3D, yv); mateo::ambi::sh (3, -60.0, 0.0, mateo::ambi::Norm::SN3D, yk); once = true; }
                    const double v = 0.3 * env * (lp + 0.25 * saw);
                    for (int k = 0; k < 16; ++k) b.setSample (k, i, static_cast<float> (v * yv[k] + kick * yk[k] + (k == 0 ? 0.004 * (rnd.nextFloat() - 0.5f) : 0.0)));
                    t += 1.0 / 48000.0;
                    continue;
                }
                b.setSample (0, i, s);
                b.setSample (1, i, 0.92f * s + 0.03f * (rnd.nextFloat() - 0.5f));
                t += 1.0 / 48000.0;
            }
            proc.processBlock (b, m);
            // in real time, like a driver (512 samples at exactly 48 kHz)
            ++blocks;
            std::this_thread::sleep_until (start + std::chrono::nanoseconds (blocks * 512LL * 1000000000LL / 48000LL));
        }
    });

    static const char* kEf86 =
        "* Pentoda EF86 - stopien wzmacniajacy\nVB bplus 0 DC 250\nVIN in 0 SIN(0 0.2 1k) AC 1\nCIN in g 100n\nRG g 0 1Meg\n"
        "RP bplus p 100k TOL=5%\nRG2 bplus s 390k TOL=5%\nCG2 s 0 100n\nRK k 0 2.2k TOL=5%\nCK k 0 47u ESR=0.3\nXV1 p s g k EF86\n"
        "COUT p out 100n\nRL out 0 470k\n.tran 10u 5m\n.ac dec 20 10 100k\n.probe V(out) V(s)\n";
    // a reference track for REFERENCE MATCH: 30 s, 44.1 kHz (converted to 48 kHz by the plugin), chords + drums
    const auto refWav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_reference_test.wav");
    {
        const double fs = 44100.0;
        const int n = static_cast<int> (fs * 30.0);
        juce::AudioBuffer<float> rb (2, n);
        juce::Random rr (11);
        const double chords[4][3] = { { 220.0, 277.18, 329.63 }, { 196.0, 246.94, 293.66 }, { 174.61, 220.0, 261.63 }, { 196.0, 246.94, 329.63 } };
        double hpL = 0.0, hpR = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const auto& ch = chords[static_cast<int> (t / 2.0) % 4];
            double pad = 0.0;
            for (int k = 0; k < 3; ++k) pad += std::sin (2.0 * juce::MathConstants<double>::pi * ch[k] * t) + 0.3 * std::sin (4.0 * juce::MathConstants<double>::pi * ch[k] * t);
            const double beat = std::fmod (t, 0.5);
            const double kick = 0.8 * std::exp (-beat / 0.08) * std::sin (2.0 * juce::MathConstants<double>::pi * (50.0 + 80.0 * std::exp (-beat / 0.012)) * beat);
            const double hb = std::fmod (t + 0.25, 0.5);
            const double nz = rr.nextFloat() * 2.0 - 1.0;
            hpL = 0.6 * hpL + 0.4 * nz;
            const double hat = 0.25 * std::exp (-hb / 0.02) * (nz - hpL);
            hpR = 0.6 * hpR + 0.4 * nz;
            const double vol = t > 20.0 ? 1.0 : 0.55 + 0.45 * (t / 20.0);
            rb.setSample (0, i, static_cast<float> (vol * (0.09 * pad * (1.0 + 0.2 * std::sin (t)) + kick + hat)));
            rb.setSample (1, i, static_cast<float> (vol * (0.09 * pad * (1.0 - 0.2 * std::sin (t)) + kick + 0.8 * hat)));
        }
        refWav.deleteFile();
        juce::WavAudioFormat wav;
        if (auto os = std::unique_ptr<juce::OutputStream> (refWav.createOutputStream()))
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (fs).withNumChannels (2).withBitsPerSample (24)))
                w->writeFromAudioSampleBuffer (rb, 0, n);
    }

    // tabs: 0 STUDIO, 1 TOR, 2 MATRYCA, 3 DNA, 4 PRZESTRZEN, 5 LAB, 6 CIRCUIT LAB, 7 SCHEMAT, 8 WARSZTAT, 9 KALIBRACJA, 10 SRODOWISKO
    // machine 1 = MASZYNA POMIAROWA (tab: 0 MONITORING, 1 REFERENCE MATCH); mode 1 = MONITOR; preset -1 = keep
    struct Shot { int theme, tab, preset; const char* name; const char* click; int waitMs; const char* netlist;
                  int machine = 0, mode = 0, translation = 0; bool analogInMonitor = false, reference = false, listenRef = false, device = false;
                  int acoustic = 0;        // 1: prepare the room and calibrate, 2: second microphone position, 4: profile in use
                  int acSub = 0;           // ACOUSTIC LAB subpage
                  int m6 = 0;              // 1: 3.1 bus, MIKS mixed, bass 80 Hz; 2: 3.1, MIKS linear, 100 Hz; 3: NAGRANIE, 80 Hz
                  int m7 = 0;              // headphones: 1 AutoEQ CSV + measured room + head model, 2 APO + EBU room + SOFA, 3 no room
                  int analyzer = 0;        // ANALYZER LAB: 1 FFT, 2 RTA 1/3 with peak hold, 3 RTA 1/12 at the output
                  int m8 = 0;              // Standalone program source: 1 the sound of Windows, 2 inputs 1/2, 3 profiles, 4 MONITORING with a profile
                  int m9 = 0;              // SPATIAL LAB: 1 Ambisonics bus 7.1.4 orbit, 2 headphones 5.1.4, 3 MIX with a scene, 4 Standalone file
                  int m10 = 0;             // IMMERSIVE LAB (7.1.4 measured in the simulated room): 1 result, 2 profile, 3 SPATIAL LAB "Twój system", 4 measuring
                  int m11 = 0; };          // OBIEKTY / ADM (the test programme): 1 whole system, 2 headphones, 3 DAW Ambisonics bus, 4 SPATIAL LAB map
    const Shot shots[] = { { 0, 0, 1, "studio_vintage", nullptr, 2200, nullptr },
                           { 1, 0, 3, "studio_modern", nullptr, 2200, nullptr },
                           { 2, 0, 6, "studio_neon", nullptr, 2200, nullptr },
                           { 3, 0, 9, "studio_dark", nullptr, 2200, nullptr },
                           { 0, 1, 5, "tor_vintage", nullptr, 3000, nullptr },
                           { 2, 1, 6, "tor_neon", nullptr, 3000, nullptr },
                           { 0, 3, 1, "dna_vintage", "GENERUJ PROPOZYCJĘ", 1500, nullptr },
                           { 0, 3, -1, "dna_pomiar", "ZMIERZ DNA BRZMIENIA", 30000, nullptr },
                           { 2, 3, 13, "dna_neon", "KRZYŻUJ A × B", 1500, nullptr },
                           { 2, 4, 21, "przestrzen_neon", nullptr, 6000, nullptr },
                           { 0, 4, 13, "przestrzen_vintage", nullptr, 6000, nullptr },
                           { 3, 2, 23, "matryca_dark", nullptr, 3000, nullptr },
                           { 0, 5, 5, "lab", "SZYBKI TEST", 80000, nullptr },
                           { 1, 6, 0, "circuit_lab", "LICZ .AC", 4000, kEf86 },
                           { 0, 7, 1, "schemat_vintage", "LICZ .TRAN", 2500, nullptr },
                           { 2, 7, 6, "schemat_neon", "LICZ .AC", 2500, nullptr },
                           { 1, 8, 3, "warsztat_modern", "ZE SCHEMATU|DODAJ USTERKĘ|PASOŻYTY PCB|DODAJ ELEMENT|DODAJ CEL|OPTYMALIZUJ", 6000, nullptr },
                           { 3, 9, 16, "kalibracja_dark", "NAGRANIE DEMONSTRACYJNE|ROZPOZNAJ OBWÓD|@32000|UŻYJ NAJLEPSZEGO MODELU|@500|3. UCZ SIĘ URZĄDZENIA|@60000|URUCHOM BENCHMARK", 25000, nullptr },
                           { 3, 10, 16, "environment", "ODCZYTAJ PUNKTY PRACY", 4000, nullptr },
                           { 1, 0, 3, "monitoring_modern", nullptr, 6000, nullptr, 1, 1, 1, false, false, false },
                           { 2, 0, 6, "monitoring_neon_analog", nullptr, 6000, nullptr, 1, 1, 6, true, false, false },
                           { 0, 0, 1, "monitoring_mix_vintage", nullptr, 5000, nullptr, 1, 0, 0, false, false, false },
                           { 3, 1, 9, "reference_dark", nullptr, 9000, nullptr, 1, 1, 0, false, true, true },
                           { 1, 1, 3, "reference_modern_mix", nullptr, 6000, nullptr, 1, 0, 0, false, true, false },
                           { 1, 6, 3, "ustawienia_standalone_modern", "URUCHOM TEST PĘTLI", 5500, nullptr, 1, 1, 0, false, false, false, true },
                           { 3, 6, 9, "ustawienia_standalone_dark", nullptr, 2500, nullptr, 1, 1, 0, false, false, false, true },
                           { 2, 6, 6, "ustawienia_daw_neon", nullptr, 2500, nullptr, 1, 0, 0, false, false, false, false },
                           { 1, 2, 3, "acoustic_modern", "ZMIERZ TON KALIBRATORA|@3600|!calibrator-off|ZMIERZ ZAZNACZONE", 44000, nullptr, 1, 1, 0, false, false, false, true, 1 },
                           { 0, 2, 1, "acoustic_vintage_w_toku", "+|ZMIERZ ZAZNACZONE", 8200, nullptr, 1, 1, 0, false, false, false, true, 2 },
                           { 3, 2, 9, "acoustic_dark_srednia", "SPL", 40000, nullptr, 1, 1, 0, false, false, false, true },
                           { 0, 2, 1, "acoustic_vintage_miernik", "SZUM: START", 3000, nullptr, 1, 1, 0, false, false, false, true, 3 },
                           { 1, 2, 3, "acoustic_modern_faza", "FAZA", 2500, nullptr, 1, 1, 0, false, false, false, true },
                           { 2, 2, 6, "acoustic_daw_neon", "IMPULS", 2500, nullptr, 1, 0, 0, false, false, false, false },
                           { 1, 2, 3, "analiza_modern", "ZMIERZ SZUM TŁA (10 s)", 11500, nullptr, 1, 1, 0, false, false, false, true, 0, 1 },
                           { 3, 2, 9, "ocena_dark", nullptr, 2500, nullptr, 1, 1, 0, false, false, false, true, 0, 2 },
                           { 1, 2, 3, "korekcja_modern", "OBLICZ KOREKCJĘ", 2500, nullptr, 1, 1, 0, false, false, false, true, 0, 3 },
                           { 0, 2, 1, "korekcja_vintage_weryfikacja", "POMIAR WERYFIKACYJNY|@42000|ZAPISZ PROFIL", 1500, nullptr, 1, 1, 0, false, false, false, true, 0, 3 },
                           { 2, 0, 6, "monitoring_korekcja_neon", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, false, 4, 0 },
                           { 3, 2, 9, "korekcja_daw_dark", nullptr, 2500, nullptr, 1, 0, 0, false, false, false, false, 0, 3 },
                           // etap M6
                           { 1, 2, 3, "korekcja_podzial_sub_modern", "PODZIAŁ SUB", 2500, nullptr, 1, 1, 0, false, false, false, true, 0, 3, 3 },
                           { 2, 0, 6, "monitoring_m6_miks_neon", nullptr, 4000, nullptr, 1, 1, 0, false, false, false, false, 4, 0, 1 },
                           { 0, 0, 1, "monitoring_m6_liniowa_vintage", nullptr, 4000, nullptr, 1, 1, 0, false, false, false, false, 4, 0, 2 },
                           { 3, 2, 9, "korekcja_podzial_sub_dark", "PODZIAŁ SUB", 2500, nullptr, 1, 1, 0, false, false, false, false, 0, 3, 2 },
                           // etap M7 (tabs of MASZYNA POMIAROWA: 3 HEADPHONE LAB, 4 ANALYZER LAB)
                           { 1, 3, 3, "headphone_lab_modern", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 1 },
                           { 2, 3, 6, "headphone_lab_neon_sofa", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 2 },
                           { 0, 3, 1, "headphone_lab_vintage_glowa", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 3 },
                           { 3, 0, 9, "monitoring_sluchawki_dark", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 1 },
                           { 1, 4, 3, "analyzer_lab_modern", nullptr, 7000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 1 },
                           { 2, 4, 6, "analyzer_lab_neon_rta", "PEAK HOLD", 7000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 2 },
                           { 0, 4, 1, "analyzer_lab_vintage_wyjscie", nullptr, 7000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 1, 3 },
                           // etap M8 (USTAWIENIA is tab 6): the program of the Standalone and listening profiles
                           { 1, 6, 3, "ustawienia_dzwiek_windows_modern", nullptr, 14000, nullptr, 1, 1, 0, false, false, false, true, 4, 0, 0, 0, 0, 1 },
                           { 3, 6, 9, "ustawienia_dzwiek_wejscia_dark", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, true, 4, 0, 0, 0, 0, 2 },
                           { 2, 6, 6, "ustawienia_profile_neon", "WCZYTAJ PROFIL", 1500, nullptr, 1, 1, 0, false, false, false, true, 4, 0, 0, 0, 0, 3 },
                           { 0, 0, 1, "monitoring_profil_windows_vintage", nullptr, 4000, nullptr, 1, 1, 0, false, false, false, true, 4, 0, 0, 0, 0, 4 },
                           // etap M9 (SPATIAL LAB is tab 5)
                           { 1, 5, 3, "spatial_lab_modern_714", nullptr, 6000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 1 },
                           { 2, 5, 6, "spatial_lab_neon_sluchawki", nullptr, 6000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 2 },
                           { 3, 5, 9, "spatial_lab_dark_mix", nullptr, 5000, nullptr, 1, 0, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 3 },
                           { 0, 5, 1, "spatial_lab_vintage_standalone_plik", nullptr, 6000, nullptr, 1, 1, 0, false, false, false, true, 0, 0, 0, 0, 0, 0, 4 },
                           { 3, 0, 9, "monitoring_ambisonics_dark", nullptr, 4000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 1 },
                           // etap M10 (SPATIAL LAB, sub-tab IMMERSIVE LAB)
                           { 1, 5, 3, "immersive_lab_modern_714", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, true, 0, 0, 0, 0, 0, 0, 0, 1 },
                           { 3, 5, 9, "immersive_lab_dark_profil", "UTWÓRZ PROFIL SYSTEMU", 2500, nullptr, 1, 1, 0, false, false, false, true, 0, 0, 0, 0, 0, 0, 0, 2 },
                           { 0, 5, 1, "spatial_lab_vintage_twoj_system", nullptr, 6000, nullptr, 1, 1, 0, false, false, false, true, 0, 0, 0, 0, 0, 0, 0, 3 },
                           { 2, 5, 6, "immersive_lab_neon_w_toku", "ZMIERZ: W GÓRĘ", 7000, nullptr, 1, 1, 0, false, false, false, true, 0, 0, 0, 0, 0, 0, 0, 4 },
                           // etap M11 (SPATIAL LAB, sub-tab OBIEKTY / ADM)
                           { 1, 5, 3, "obiekty_adm_modern_system", nullptr, 2500, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
                           { 3, 5, 9, "obiekty_adm_dark_sluchawki", nullptr, 2500, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 0, 0, 2 },
                           { 2, 5, 6, "obiekty_adm_neon_szyna_ambisonics", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 0, 0, 3 },
                           { 0, 5, 1, "spatial_lab_vintage_adm", nullptr, 3000, nullptr, 1, 1, 0, false, false, false, false, 0, 0, 0, 0, 0, 0, 0, 0, 4 } };
    std::function<juce::Button* (juce::Component*, const juce::String&)> findButton = [&] (juce::Component* c, const juce::String& text) -> juce::Button*
    {
        if (auto* b = dynamic_cast<juce::Button*> (c))
        {
            bool visible = true;
            for (auto* p = c; p != nullptr; p = p->getParentComponent()) visible = visible && p->isVisible();
            if (b->getButtonText() == text && visible) return b;
        }
        for (auto* child : c->getChildren())
            if (auto* f = findButton (child, text)) return f;
        return nullptr;
    };
    const juce::String only (argc > 2 ? juce::String (argv[2]) : juce::String());
    for (const auto& s : shots)
    {
        if (only.isNotEmpty())
        {
            bool match = false;
            for (const auto& part : juce::StringArray::fromTokens (only, ",", "")) match = match || juce::String (s.name).contains (part);
            if (! match) continue;
        }
        proc.uiState.setProperty ("theme", s.theme, nullptr);
        proc.uiState.setProperty ("tab", s.tab, nullptr);
        proc.uiState.setProperty ("width", 1360, nullptr);
        if (s.preset >= 0) proc.setCurrentProgram (s.preset);
        if (s.netlist != nullptr) proc.uiState.setProperty ("netlist", juce::String (s.netlist), nullptr);
        proc.uiState.setProperty ("machine", s.machine, nullptr);
        if (s.machine == 1) { proc.uiState.setProperty ("mtab", s.tab, nullptr); proc.uiState.setProperty ("tab", 0, nullptr); }
        proc.monitorState.mode = s.mode;
        proc.monitorState.translation = s.translation;
        proc.monitorState.analogInMonitor = s.analogInMonitor;
        proc.monitorState.listenReference = false;
        if (s.reference && proc.chain().reference().uiTrack() == nullptr)
        {
            proc.loadReference (refWav);
            while (proc.referenceBusy()) juce::Thread::sleep (20);
            proc.installPendingReference();
            proc.setReferenceLoop (true, 8.0, 16.0);
        }
        proc.monitorState.listenReference = s.listenRef;
        proc.setDeviceManagerForTesting (s.device ? &simDevice : nullptr);
        if (s.acoustic == 1)
        {
            auto& as = proc.acousticSession();
            as.speakers = { { "L", 0, true, false }, { "P", 1, true, false }, { "SUB", 2, true, true } };
            as.micChannel = mateo::testing::Room::kMicInput;
            as.loadMicFile (micFile);
            as.position = 1;
            as.dims = { 5.6, 4.2, 2.7 };
            proc.acousticSessionChanged();
            mateo::testing::Room::get().calibrator = true;
            mateo::testing::Room::get().reverb = true;
        }
        if (s.acoustic == 4)
        {
            juce::String err;
            if (! proc.useCorrectionProfile (juce::String::fromUTF8 ("Moja reżyserka"), err)) std::printf ("  (profil: %s)\n", err.toRawUTF8());
            proc.monitorState.roomCorrection = true;
        }
        if (s.acoustic == 2) mateo::testing::Room::get().micPosition = 1;
        if (s.m6 > 0)
        {
            // a 3.1 monitor bus (L, R, C, LFE), like the Control Room of Cubase
            if (busChannels.load() != 4)
            {
                pauseAudio = true;
                while (! audioPaused) juce::Thread::sleep (2);
                using CS = juce::AudioChannelSet;
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (CS::channelSetWithChannels ({ CS::left, CS::right, CS::centre, CS::LFE }));
                l.outputBuses.add (l.inputBuses[0]);
                proc.setBusesLayout (l);
                proc.prepareToPlay (48000.0, 512);
                busChannels = 4;
                pauseAudio = false;
            }
            proc.monitorState.mixingWork = s.m6 != 3;
            proc.setPhaseMode (s.m6 == 2 ? 2 : 1);
            proc.monitorState.bassManagement = true;
            proc.monitorState.crossoverHz = s.m6 == 2 ? 100 : 80;
            proc.monitorState.roomCorrection = true;
            if (proc.correctionProfile() == nullptr)
            {
                juce::String err;
                if (! proc.useCorrectionProfile (juce::String::fromUTF8 ("Moja reżyserka"), err)) std::printf ("  (profil: %s)\n", err.toRawUTF8());
            }
        }
        proc.monitorState.headphones = false;
        if (s.m7 > 0 || s.analyzer > 0)
        {
            proc.monitorState.roomCorrection = false;
            proc.monitorState.bassManagement = false;
            proc.monitorState.headphones = true;
            proc.monitorState.headphoneEq = true;
            proc.monitorState.virtualRoom = s.m7 != 0 || s.analyzer == 3;
            const int kind = s.m7 > 0 ? s.m7 : 1;
            // a headphone profile from a test file (an AutoEQ results CSV or an Equalizer APO text)
            mateo::headphone::HeadphoneProfile hp;
            juce::String err;
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_snapshot_phones")
                                  .getChildFile (kind == 2 ? juce::String::fromUTF8 ("Przykład APO (plik testowy) ParametricEQ.txt") : juce::String::fromUTF8 ("Przykład AutoEQ (plik testowy).csv"));
            file.getParentDirectory().createDirectory();
            if (kind == 2)
                file.replaceWithText ("Preamp: -6.2 dB\nFilter 1: ON LSC Fc 105 Hz Gain 5.0 dB Q 0.70\nFilter 2: ON PK Fc 180 Hz Gain -2.4 dB Q 0.80\n"
                                      "Filter 3: ON PK Fc 2400 Hz Gain 3.3 dB Q 1.60\nFilter 4: ON PK Fc 4100 Hz Gain -4.1 dB Q 3.00\n"
                                      "Filter 5: ON PK Fc 6300 Hz Gain 2.2 dB Q 4.00\nFilter 6: ON HSC Fc 10000 Hz Gain -1.8 dB Q 0.70\n");
            else
            {
                juce::String t ("frequency,raw,target\n");
                juce::Random rr (4);
                for (double f = 20.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 48.0))
                {
                    const double target = 6.0 / (1.0 + std::pow (f / 105.0, 2.0)) + 8.0 * std::exp (-std::pow (std::log2 (f / 2900.0) / 0.9, 2.0));
                    const double raw = 2.0 / (1.0 + std::pow (f / 90.0, 2.0)) + 4.5 * std::exp (-std::pow (std::log2 (f / 2200.0) / 0.7, 2.0))
                                     - 4.0 * std::exp (-std::pow (std::log2 (f / 4300.0) / 0.25, 2.0)) + 5.0 * std::exp (-std::pow (std::log2 (f / 8200.0) / 0.3, 2.0))
                                     - (f > 10000.0 ? 6.0 * std::log2 (f / 10000.0) : 0.0) + 0.4 * (rr.nextFloat() - 0.5f);
                    t << juce::String (f, 2) << "," << juce::String (raw, 3) << "," << juce::String (target, 3) << "\n";
                }
                file.replaceWithText (t);
            }
            if (mateo::HeadphoneProfiles::importFile (file, hp, err)) { mateo::HeadphoneProfiles::save (hp); proc.useHeadphoneProfile (hp); }
            else std::printf ("  (profil słuchawek: %s)\n", err.toRawUTF8());
            auto o = proc.phoneOptions();
            o.room = s.m7 == 2 ? 1 : (s.m7 == 3 ? 2 : 0);
            o.angleDeg = s.m7 == 2 ? 30.0 : 30.0;
            o.hrir = 0;
#ifdef MATEO_TEST_SOFA
            if (s.m7 == 2) { o.hrir = 1; o.sofaPath = juce::String::fromUTF8 (MATEO_TEST_SOFA); }
#endif
            proc.setPhoneOptions (o);
            if (s.analyzer > 0)
            {
                const int mode[] = { 1, 1, 2, 4 };
                proc.uiState.setProperty ("anMode", mode[s.analyzer], nullptr);
                proc.uiState.setProperty ("anSource", s.analyzer == 3 ? 2 : 1, nullptr);
                proc.uiState.setProperty ("anWindow", 2, nullptr);
                proc.uiState.setProperty ("anSize", 16384, nullptr);
                proc.uiState.setProperty ("anAvg", s.analyzer == 1 ? 3 : 2, nullptr);
                proc.uiState.setProperty ("anTilt", s.analyzer == 2 ? 2 : 1, nullptr);
            }
        }
        if (s.m8 > 0)
        {
            // the processor as in the Standalone program: L / P / SUB routed, inputs 1-16
            if (! standaloneRouting)
            {
                pauseAudio = true;
                while (! audioPaused) std::this_thread::sleep_for (std::chrono::milliseconds (1));
                juce::BigInteger all;
                all.setRange (0, 16, true);
                proc.setSpeakerRoutingForTesting (all);
                proc.setInputsForTesting (all);
                proc.prepareToPlay (48000.0, 512);
                proc.refreshSpeakerRouting();
                pauseAudio = false;
                standaloneRouting = true;
            }
            proc.uiState.setProperty ("setSub", s.m8 == 3 ? 2 : 1, nullptr);
            auto c = proc.programChoice();
            c.source = (s.m8 == 1 || s.m8 == 4) ? 1 : 0;
            c.inputChannel = 0;
            proc.setProgramChoice (c);
            if (c.source == 1 && ! windowsFeed.joinable())
            {
                // the capture of Windows is simulated here (this is not Windows): 44,1 kHz with a clock
                // 37 ppm faster than the interface, packets of 10 ms with their capture time
                windowsFeed = std::thread ([&]
                {
                    const double fsIn = 44100.0, period = 441.0 / (fsIn * (1.0 + 37e-6));
                    auto& src = proc.systemAudio();
                    src.setInputRate (fsIn);
                    const double t0 = mateo::monitor::AsyncSource::monotonicSeconds();
                    std::vector<float> l (441), r (441);
                    long long k = 0;
                    int packet = 0;
                    const double chords[4][3] = { { 220.0, 277.18, 329.63 }, { 196.0, 246.94, 293.66 }, { 174.61, 220.0, 261.63 }, { 196.0, 246.94, 329.63 } };
                    while (! feedStop.load())
                    {
                        for (int i = 0; i < 441; ++i)
                        {
                            const double t = static_cast<double> (k + i) / fsIn;
                            const auto& ch = chords[static_cast<int> (t / 2.0) % 4];
                            double pad = 0.0;
                            for (int q = 0; q < 3; ++q) pad += std::sin (2.0 * juce::MathConstants<double>::pi * ch[q] * t);
                            const double beat = std::fmod (t, 0.5);
                            const double kick = 0.7 * std::exp (-beat / 0.08) * std::sin (2.0 * juce::MathConstants<double>::pi * (50.0 + 80.0 * std::exp (-beat / 0.012)) * beat);
                            l[static_cast<size_t> (i)] = static_cast<float> (0.08 * pad * (1.0 + 0.2 * std::sin (t)) + kick);
                            r[static_cast<size_t> (i)] = static_cast<float> (0.08 * pad * (1.0 - 0.2 * std::sin (t)) + kick);
                        }
                        src.push (l.data(), r.data(), 441, t0 + packet * period);
                        k += 441;
                        ++packet;
                        const double wait = t0 + packet * period + 0.002 - mateo::monitor::AsyncSource::monotonicSeconds();
                        if (wait > 0.0) std::this_thread::sleep_for (std::chrono::microseconds (static_cast<long long> (wait * 1e6)));
                    }
                });
            }
            if (s.m8 == 3 || s.m8 == 4)
            {
                // two profiles of the user, then a factory preset, so that loading one changes something
                proc.monitorState.roomCorrection = true;
                proc.monitorState.mixingWork = true;
                proc.setPhaseMode (2);
                proc.monitorState.bassManagement = true;
                proc.monitorState.crossoverHz = 80;
                proc.monitorState.translation = 0;
                const auto mine = juce::String::fromUTF8 ("Miks wokalu (moja reżyserka)");
                mateo::ListeningProfiles::save (proc.captureListeningProfile (mine));
                proc.monitorState.translation = 5;
                proc.monitorState.mixingWork = false;
                mateo::ListeningProfiles::save (proc.captureListeningProfile (juce::String::fromUTF8 ("Kontrola: samochód")));
                if (const auto* rec = mateo::ListeningProfiles::findFactory (juce::String::fromUTF8 ("Nagrywanie (bez opóźnienia)"))) proc.applyListeningProfile (*rec);
                if (const auto* off = mateo::ListeningProfiles::findFactory (juce::String::fromUTF8 ("Bez korekcji (porównanie)"))) proc.applyListeningProfile (*off);
                proc.uiState.setProperty ("lpSelect", mine, nullptr);
                if (s.m8 == 4)
                {
                    mateo::ListeningProfile prof;
                    juce::String err;
                    if (mateo::ListeningProfiles::load (mine, prof, err)) proc.applyListeningProfile (prof);
                }
            }
        }
        proc.sceneAudition = false;
        if (s.m9 > 0)
        {
            proc.uiState.setProperty ("spTab", 0, nullptr);
            pauseAudio = true;
            while (! audioPaused) std::this_thread::sleep_for (std::chrono::milliseconds (1));
            if (s.m9 < 4)
            {
                // a DAW instance on a third-order Ambisonics bus (Cubase: an Ambisonics track or Control Room)
                proc.clearSpeakerRoutingForTesting();
                standaloneRouting = false;
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (juce::AudioChannelSet::ambisonic (3));
                l.outputBuses.add (juce::AudioChannelSet::ambisonic (3));
                proc.setBusesLayout (l);
                proc.prepareToPlay (48000.0, 512);
                busChannels = 16;
            }
            else
            {
                juce::BigInteger all;
                all.setRange (0, 16, true);
                proc.setSpeakerRoutingForTesting (all);
                proc.setInputsForTesting (all);
                proc.prepareToPlay (48000.0, 512);
                proc.refreshSpeakerRouting();
                standaloneRouting = true;
                busChannels = 2;
            }
            proc.monitorState.roomCorrection = false;
            proc.monitorState.bassManagement = false;
            proc.monitorState.virtualRoom = false;
            proc.monitorState.headphones = s.m9 == 2;
            proc.monitorState.headphoneEq = false;
            auto o = proc.spatialOptions();
            o.layout = s.m9 == 1 ? "7.1.4" : (s.m9 == 2 ? "5.1.4" : (s.m9 == 3 ? "9.1.6" : "7.1.2"));
            o.method = 0;
            o.maxRe = true;
            o.magLs = true;
            o.hrir = 0;
#ifdef MATEO_TEST_SOFA
            if (s.m9 == 2) { o.hrir = 1; o.sofaPath = juce::String::fromUTF8 (MATEO_TEST_SOFA); }
#endif
            o.yaw = s.m9 == 1 ? 0.0 : (s.m9 == 2 ? 30.0 : 0.0);
            o.pitch = o.roll = 0.0;
            o.sceneKind = s.m9 == 1 ? 1 : 2;
            o.sceneAz = 0.0;
            o.sceneEl = s.m9 == 1 ? 20.0 : 0.0;
            o.sceneLevelDb = -20.0;
            o.sceneSource = s.m9 == 4 ? 1 : 0;
            o.sceneOrder = 3;
            proc.setSpatialOptions (o);
            proc.rebuildSpatial();
            proc.uiState.setProperty ("spQuality", s.m9 == 2 ? 3 : (s.m9 == 4 ? 2 : 1), nullptr);
            if (s.m9 == 4)
            {
                // a second-order AmbiX file: a pad up at the left, a shaker behind at the right, 20 s at 44.1 kHz
                const auto amb = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_scena_ambix_2rzad.wav");
                if (! amb.existsAsFile())
                {
                    const double fs = 44100.0;
                    const int n = static_cast<int> (fs * 20.0);
                    juce::AudioBuffer<float> fb (9, n);
                    double ya[9], yb[9];
                    mateo::ambi::sh (2, 70.0, 35.0, mateo::ambi::Norm::SN3D, ya);
                    mateo::ambi::sh (2, -130.0, 10.0, mateo::ambi::Norm::SN3D, yb);
                    juce::Random rr (21);
                    double lpn = 0.0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double t = i / fs;
                        const double pad = 0.08 * (std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t) + std::sin (2.0 * juce::MathConstants<double>::pi * 329.63 * t)
                                                   + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * t));
                        const double nz = rr.nextFloat() * 2.0 - 1.0;
                        lpn = 0.5 * lpn + 0.5 * nz;
                        const double sh = 0.25 * std::exp (-std::fmod (t, 0.25) / 0.03) * (nz - lpn);
                        for (int k = 0; k < 9; ++k) fb.setSample (k, i, static_cast<float> (pad * ya[k] + sh * yb[k]));
                    }
                    juce::WavAudioFormat wav;
                    if (auto os = std::unique_ptr<juce::OutputStream> (amb.createOutputStream()))
                        if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (fs).withNumChannels (9).withBitsPerSample (24)))
                            w->writeFromAudioSampleBuffer (fb, 0, n);
                }
                proc.loadSceneFile (amb);
                proc.waitForSceneFile();
            }
            proc.sceneAudition = s.m9 != 3;
            pauseAudio = false;
        }
        if (s.m10 > 0)
        {
            // the Standalone program on a stereo bus, outputs 1-12 = the speakers of a 7.1.4 system in the
            // simulated room (their truth: positions, sensitivities, responses; four microphone points)
            auto& room = mateo::testing::Room::get();
            auto& as = proc.acousticSession();
            pauseAudio = true;
            while (! audioPaused) std::this_thread::sleep_for (std::chrono::milliseconds (1));
            {
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (juce::AudioChannelSet::stereo());
                l.outputBuses.add (juce::AudioChannelSet::stereo());
                proc.setBusesLayout (l);
                juce::BigInteger all;
                all.setRange (0, 16, true);
                proc.setSpeakerRoutingForTesting (all);
                proc.setInputsForTesting (all);
                proc.prepareToPlay (48000.0, 512);
                proc.refreshSpeakerRouting();
                standaloneRouting = true;
                busChannels = 2;
            }
            pauseAudio = false;
            proc.sceneAudition = false;
            room.immersive = true;
            room.calibrator = false;
            room.reverb = false;
            const bool measured = as.immersive.layoutId == "7.1.4" && as.immersive.measurements.size() >= 60;
            if (! measured)
            {
                as.micChannel = mateo::testing::Room::kMicInput;
                as.loadMicFile (micFile);
                as.setCalibration (mateo::acoustic::SplCalibration::fromCalibrator (std::pow (10.0, (94.0 - 124.0) / 20.0), 94.0), proc.currentDeviceName(), "kalibrator 94 dB");
                as.targetSpl = 72.0;
                as.maxSpl = 95.0;
                as.maxOutputDbfs = -20.0;
                as.rangeMode = 2;
                as.immersive = mateo::ImmersiveSystem {};
                as.immersive.setLayout ("7.1.4", false);
                for (size_t k = 0; k < as.immersive.speakers.size(); ++k) as.immersive.speakers[k].outChannel = static_cast<int> (k);
                as.immersive.spacingM = mateo::testing::Room::kSpacing;
                proc.acousticSessionChanged();
                juce::String err;
                proc.acoustic().attach (simDevice, mateo::testing::Room::kMicInput, err);
                for (int slot = 0; slot <= 4; ++slot)
                {
                    as.immersive.slot = slot < 4 ? slot : 0;
                    room.micSlot = as.immersive.slot;
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                    if (! proc.startImmersiveMeasurement (err, slot == 4)) { std::printf ("  (pomiar: %s)\n", err.toRawUTF8()); break; }
                    while (proc.acoustic().busy()) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
                    std::printf ("  IMMERSIVE LAB: %s\n", slot < 4 ? ("punkt " + juce::String (slot + 1) + " / 4").toRawUTF8() : "weryfikacja");
                }
            }
            as.immersive.slot = s.m10 == 4 ? 3 : 0;
            room.micSlot = as.immersive.slot;
            if (s.m10 == 3)
            {
                if (! proc.hasSystemLayout()) proc.makeImmersiveProfile (juce::String::fromUTF8 ("Reżyserka 7.1.4"));
                pauseAudio = true;
                while (! audioPaused) std::this_thread::sleep_for (std::chrono::milliseconds (1));
                proc.setImmersivePlayThrough (true);
                pauseAudio = false;
                proc.monitorState.roomCorrection = true;
                auto o = proc.spatialOptions();
                o.layout = "zmierzony";
                o.method = 0;
                o.maxRe = true;
                o.sceneSource = 0;
                o.sceneKind = 1;
                o.sceneAz = 60.0;
                o.sceneEl = 30.0;
                o.yaw = o.pitch = o.roll = 0.0;
                proc.setSpatialOptions (o);
                proc.rebuildSpatial();
                proc.uiState.setProperty ("spQuality", 1, nullptr);
                proc.sceneAudition = true;
            }
            proc.uiState.setProperty ("spTab", s.m10 == 3 ? 0 : 1, nullptr);
        }
        if (s.m11 > 0)
        {
            // the test programme of Mateo written as ADM BWF and streamed as the scene of SPATIAL LAB
            // (a measurement left running by the shot before holds the outputs: stopped first)
            if (proc.acoustic().busy())
            {
                proc.acoustic().emergencyStop();
                for (int w = 0; w < 200 && proc.acoustic().busy(); ++w) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            }
            auto& as = proc.acousticSession();
            const auto admFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mateo_scena_adm.wav");
            if (! admFile.existsAsFile()) { juce::String err; proc.writeAdmTestScene (admFile, err); }
            pauseAudio = true;
            while (! audioPaused) std::this_thread::sleep_for (std::chrono::milliseconds (1));
            if (s.m11 == 3)
            {
                proc.clearSpeakerRoutingForTesting();
                standaloneRouting = false;
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (juce::AudioChannelSet::ambisonic (3));
                l.outputBuses.add (juce::AudioChannelSet::ambisonic (3));
                proc.setBusesLayout (l);
                proc.prepareToPlay (48000.0, 512);
                busChannels = 16;
            }
            else
            {
                juce::AudioProcessor::BusesLayout l;
                l.inputBuses.add (juce::AudioChannelSet::stereo());
                l.outputBuses.add (juce::AudioChannelSet::stereo());
                proc.setBusesLayout (l);
                juce::BigInteger all;
                all.setRange (0, 16, true);
                proc.setSpeakerRoutingForTesting (all);
                proc.setInputsForTesting (all);
                if (as.immersive.layoutId != "7.1.4" || as.immersive.connected() < 12)
                {
                    as.immersive.setLayout ("7.1.4", false);
                    for (size_t k = 0; k < as.immersive.speakers.size(); ++k) as.immersive.speakers[k].outChannel = static_cast<int> (k);
                }
                as.immersive.playThrough = true;
                if (as.phonesOut < 0) as.phonesOut = 14;
                proc.prepareToPlay (48000.0, 512);
                proc.refreshSpeakerRouting();
                standaloneRouting = true;
                busChannels = 2;
            }
            pauseAudio = false;
            proc.monitorState.headphones = s.m11 == 2;
            proc.monitorState.virtualRoom = false;
            proc.refreshSpeakerRouting();
            auto o = proc.spatialOptions();
            o.sceneSource = 2;
            o.admDirect = true;
            o.admLoop = true;
            if (s.m11 == 3 || s.m11 == 4) o.layout = "7.1.4";
            proc.setSpatialOptions (o);
            proc.rebuildSpatial();
            if (proc.admFilePath() != admFile || proc.admDocument() == nullptr) proc.loadAdmFile (admFile);
            proc.waitForAdmFile();
            if (const auto* d = proc.admDocument())
                for (size_t k = 0; k < d->channels.size(); ++k)
                    proc.setAdmFlags (static_cast<int> (k), s.m11 == 2 && d->channels[k].objectName == "Przelot" ? mateo::obj::Renderer::kSolo : 0);
            proc.setAdmPlaying (true);
            proc.admSeek (s.m11 == 2 ? 1.5 : 3.6);
            proc.sceneAudition = true;
            proc.uiState.setProperty ("spTab", s.m11 == 4 ? 0 : 2, nullptr);
        }
        if (s.machine == 1 && s.tab == 2) proc.uiState.setProperty ("acMethod", s.acoustic == 3 ? 2 : 1, nullptr);
        if (s.machine == 1 && s.tab == 2) proc.uiState.setProperty ("acSub", s.acSub, nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setVisible (true);
        ed->setSize (1360, 940);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
        // clicks separated by '|', "@N" waits N ms in between
        if (s.click != nullptr)
            for (const auto& step : juce::StringArray::fromTokens (juce::String::fromUTF8 (s.click), "|", ""))
            {
                if (step.startsWith ("@")) { juce::MessageManager::getInstance()->runDispatchLoopUntil (step.substring (1).getIntValue()); continue; }
                if (step == "!calibrator-off") { mateo::testing::Room::get().calibrator = false; continue; }
                if (auto* b = findButton (ed.get(), step)) b->triggerClick();
                else std::printf ("  (brak przycisku: %s)\n", step.toRawUTF8());
                juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (s.waitMs);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1360.0f / static_cast<float> (juce::jmax (1, ed->getWidth())));
        juce::PNGImageFormat png;
        auto f = outDir.getChildFile (juce::String (s.name) + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
        std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    }
    proc.acoustic().detach();
    feedStop = true;
    if (windowsFeed.joinable()) windowsFeed.join();
    stop = true;
    audio.join();
    proc.setDeviceManagerForTesting (nullptr);
    simDevice.closeAudioDevice();
    return 0;
}
