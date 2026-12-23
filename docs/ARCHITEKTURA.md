# M∞ Mateo Infinity Pro 4.0 — architektura

Dokument dla osoby, która będzie program rozwijać albo sprawdzać. Obsługa jest w [INSTRUKCJA](INSTRUKCJA.md),
wyniki pomiarów każdego etapu w [README](../README.md).

C++17, JUCE 8.0.9 (tylko wtyczka, okno i karta dźwiękowa), własny silnik DSP w 64-bit double.
Około 63 tys. wierszy w 154 plikach źródłowych i testowych.

---

## 1. Zasady

1. **Jeden silnik.** ANALOG MACHINE i MASZYNA POMIAROWA to jeden procesor i jeden tor sygnału (`InfinityChain`);
   nie ma drugiego silnika ani drugiej kopii stopni.
2. **MIX jest nietykalny.** W trybie MIX wyjście jest bit w bit takie, jak dawnej wtyczki (ANALOG MACHINE); każdy
   moduł odsłuchu jest pomijany, nie „ustawiany na zero”. Test `P12_MixIsTheMixOfAFreshInstance` sprawdza, że po
   dowolnej historii trybów MONITOR wyjście MIX jest identyczne z nowej instancji.
3. **Odsłuch nie trafia do eksportu.** Przy przetwarzaniu offline (`isNonRealtime()`) odsłuch jest wyłączony także
   w MONITOR.
4. **Wątek audio nie czeka i nie alokuje.** Bez blokad, bez `new`, bez plików. Wszystko, co trzeba policzyć lub
   wczytać, liczy się w innym wątku i trafia do wątku audio gotowe (sekcja 4). Testy liczą alokacje w wątku audio:
   0 w każdej konfiguracji.
5. **Bez udawanych wyników.** Każdy wykres i każda liczba w interfejsie pochodzi z sygnału, pomiaru albo modelu,
   który jest w testach porównany z teorią lub normą.
6. **Zgłaszana latencja = słyszana latencja** (test `P12_LatencyToldIsTheLatencyHeard`).

---

## 2. Moduły

```
Source/Core                    biblioteka mateo_core — bez JUCE, testowana w Linuksie
├── Circuit      laboratorium obwodów: MNA, Newton-Raphson, SPICE, schematy
├── Engine       ANALOG MACHINE: stopnie obwodów w czasie rzeczywistym, środowisko (zasilanie, termika, dryft),
│                Analog DNA, Depth Engine, laboratorium pomiarowe
├── DSP          FFT, biquady, filtry TPT, oversampling, FIR (partycjonowany splot), resampler sinc
├── Analysis     LUFS / LRA / True Peak (BS.1770), Reference Match, analizatory (FFT, RTA, spektrogram, stereo)
├── Measure      test pętli zwrotnej (opóźnienie karty)
├── Acoustic     pomiar głośników (sweep log), kalibracja mikrofonu i dB SPL, analiza pomieszczenia (ISO 3382,
│                mody, odbicia), ocena EBU Tech 3276 / ITU-R BS.1116-3, korekcja, zgranie SUB,
│                kalibracja przestrzenna (trilateracja, BS.2051), ograniczenia bezpieczeństwa
├── Monitor      MonitorEngine (presety odtwarzaczy), RoomCorrection (IIR / FIR), BassManager, HeadphoneStage,
│                AmbisonicStage, AsyncSource (źródło z innym zegarem), InfinityChain — wspólny tor
├── Headphone    profile słuchawek (AutoEQ, Equalizer APO, CSV)
└── Spatial      Ambisonics (SH do 3. rzędu, AmbiX / N3D / FuMa), dekodery AllRAD / mode matching, MagLS,
                 HRIR (model głowy, SOFA), wirtualna reżyserka, XML, BW64, ADM (BS.2076), renderer obiektów
                 (VBAP, rozciągłość, BS.2127), strumień ścieżek z dysku

Source/Plugin                  JUCE: procesor, parametry, stan, profile, okno Standalone
├── PluginProcessor            tryby, routing, stan projektu, wymiana danych z wątkiem audio
├── AdmPlayback.cpp            wczytanie i odtwarzanie programu ADM
├── AcousticRunner / Session   pomiar akustyczny (Standalone)
├── LoopbackRunner             test pętli
├── CorrectionProfiles, HeadphoneProfiles, ListeningProfiles, Settings   pliki użytkownika
├── StandaloneApp / Access     własne okno Standalone, karta dźwiękowa, ASIO
├── Platform/SystemAudioCapture   WASAPI loopback (dźwięk Windows)
└── Gui                        strony obu maszyn, wygląd (4 motywy), mierniki, render 3D

Tools/GuiSnapshot.cpp          zrzuty ekranu z prawdziwego edytora (bez kopii interfejsu)
Tests/                         testy rdzenia (Infinity*, Stage*) i wtyczki (Plugin*)
```

---

## 3. Tor sygnału (`InfinityChain`)

```
wejście ─► 1. ANALOG MACHINE (albo jej latencja, gdy jest w zgłoszonym torze, a nie gra)
        ─► 2. pomiar miksu (LUFS, True Peak, metryki stereo)          ← to trafia do eksportu
        ─► 3. przełącznik miks / utwór wzorcowy                       ┐
        ─► 4. presety „Jak zabrzmi gdzie indziej”                     │ tylko MONITOR
        ─► 4b. głośniki: bass management, korekcja, ograniczenie      │ i tylko w czasie rzeczywistym
        ─►    słuchawki: korekcja, wirtualna reżyserka                │
        ─►    Ambisonics / ADM: scena → dekoder → głośniki            ┘
        ─► 5. płynne przełączanie, mierniki wyjścia ─► wyjście
```

Źródła programu w Standalone: wejścia karty, dźwięk Windows (WASAPI, `AsyncSource` wyrównuje zegary resamplerem
ze zmiennym krokiem), plik Ambisonics, program ADM.

---

## 4. Wątki i wymiana danych

| Wątek | Co robi | Jak oddaje wynik do audio |
|---|---|---|
| audio (host / karta) | `processBlock` → `InfinityChain` | — |
| interfejs (message thread, 30 Hz) | strony, analizatory, mapy sceny, analiza pomiarów | parametry atomowe; obiekty przez wskaźnik atomowy |
| budowa filtrów (korekcja, słuchawki, reżyserka) | projekt filtrów po zmianie profilu lub częstotliwości | potrójny bufor: trzy gotowe gniazda, wątek audio bierze najnowsze przez jedną wymianę atomową |
| pomiar (`AcousticRunner`, `LoopbackRunner`) | sweep, nagranie, analiza | wątek audio tylko gra i nagrywa do bufora przygotowanego wcześniej |
| `SystemAudioCapture` | przechwytywanie WASAPI | kolejka lock-free do `AsyncSource` |
| `TrackStreamer` (ADM) | czytanie pliku z dysku, przeliczenie częstotliwości | bufor pierścieniowy 64 k próbek na ścieżkę; przewijanie przez numer generacji |
| plan ADM | wzmocnienia segmentów (VBAP, rozciągłość) | lista planów gotowa przed odtworzeniem |
| `sceneWorker`, `refWorker`, `dnaWorker`, `netlistWorker` | wczytanie pliku sceny, utworu wzorcowego, generacja DNA, kompilacja netlisty | wynik przejmuje wątek interfejsu i instaluje go w torze tak jak filtry |

Zwalnianie: obiekt, którego może jeszcze używać wątek audio, jest chroniony licznikiem w stylu hazard pointer
(`admBusyAudio`) — wątek tła czeka, aż blok audio się skończy, i dopiero wtedy go usuwa.

Sprawdzone narzędziami (etap M12): AddressSanitizer + UndefinedBehaviorSanitizer na całym zestawie testów rdzenia,
ThreadSanitizer na `TrackStreamer` (przewijanie i pętla z innego wątku w trakcie odtwarzania) — bez błędów
w kodzie programu.

---

## 5. Stan i pliki

* **Stan projektu** (Cubase): wszystkie parametry + stan stron + nazwy profili. Profile są zapisywane po nazwie
  w folderze użytkownika, projekt odwołuje się do nazwy (test `P12_WholeStateSurvives`: zapis → nowa instancja →
  odczyt daje identyczny XML).
* **Profile korekcji** — korekcja każdego głośnika po nazwie kanału, opcjonalnie położenia (IMMERSIVE LAB).
* **Profile odsłuchu** — cały odsłuch (bez trybu MIX / MONITOR).
* **Ustawienia Standalone** — karta, kanały, wynik testu pętli, źródło programu.
* Odczyt każdego pliku sprawdza zakresy; błędny plik nie wczytuje się (komunikat po polsku), stan zostaje bez zmian.

---

## 6. Koszt (etap M12, 48 kHz, bufor 512, % jednego rdzenia wolnego procesora chmurowego)

| Konfiguracja | Koszt |
|---|---|
| szyna stereo, MIX (ANALOG MACHINE, ustawienia domyślne) | 33,3% |
| Control Room stereo, MONITOR + korekcja FIR | 1,5% |
| słuchawki + wirtualna reżyserka | 2,5% |
| 7.1.4, korekcja FIR każdego głośnika + bass management | 12,7% |
| Ambisonics 3. rzędu → słuchawki | 2,3% |
| Standalone L / P / SUB | 2,2% |
| Standalone, cały system + program ADM + FIR | 12,7% |

Na typowym komputerze studyjnym zwykle 2–3× mniej.

---

## 7. Testy

| Program | Gdzie | Co |
|---|---|---|
| `mateo_tests` | Linux i Windows (CI) | rdzeń: solver, silnik, DSP, pomiary akustyczne na symulowanych pokojach, korekcja, Ambisonics, ADM — porównania z teorią, normami i przypadkami referencyjnymi |
| `mateo_plugin_tests` | Windows (CI), Linux (Xvfb) | prawdziwa wtyczka: tryby, stan, latencja, routing, interfejs, testy systemowe P12 |
| `mateo_gui_snapshot` | Linux (Xvfb) | zrzuty ekranu prawdziwego edytora do `docs/` |

Testy systemowe P12 (etap M12):

* 5 konfiguracji (DAW stereo, DAW 7.1.4, DAW Ambisonics, Standalone L/P/SUB, Standalone system) × 3 częstotliwości ×
  4 bufory (32, 480, 2048, zmienny) = 60 przebiegów z przełączaniem 12 stanów co 0,25 s: wyjście skończone,
  szczyt ograniczony, 0 alokacji w wątku audio;
* MIX bit w bit jak nowa instancja po dowolnej historii trybów (z przywołaniem Analog Recall);
* losowa automatyzacja wszystkich 95 parametrów (16 875 zmian w 30 s): wyjście skończone;
* zgłaszana latencja = zmierzona (faza mieszana 2304, liniowa 17 408 próbek);
* pełny stan i profil po zapisie i odczycie identyczne.

GitHub Actions buduje oba programy testowe, uruchamia je i pakuje wtyczkę **tylko wtedy**, gdy wszystkie przejdą.

---

## 8. Czego nie da się sprawdzić bez sprzętu

Sterownik ASIO RME, pętla przez Ferrofish A16, plik kalibracji z Twojego egzemplarza Sonarworks, prawdziwe
przechwytywanie WASAPI, eksport ADM z Cubase (w tym tabela definicji wspólnych kanałów), kalibracja dB SPL.
Lista do jednorazowego sprawdzenia: [INSTRUKCJA §11](INSTRUKCJA.md#11-sprawdzenie-na-twoim-sprzęcie).
