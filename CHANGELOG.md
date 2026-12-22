# Historia zmian — M∞ Mateo Infinity Pro

Szczegóły i wyniki pomiarów każdej wersji: [README](README.md). Obsługa: [docs/INSTRUKCJA.md](docs/INSTRUKCJA.md).

## 4.0.0 — etap M12: testy końcowe i dokumentacja

**Naprawione**

* **Analog Recall nie był w pełni powtarzalny.** Przywołanie egzemplarza (`recall`) nie zerowało stanu dryftu
  termicznego, więc po dłuższym graniu wynik różnił się od nowej instancji o ok. 5·10⁻⁵ (−86 dB). Teraz przywołanie
  zaczyna dryft od początku jak nowa instancja — różnica dokładnie 0 (test `M12_AnalogRecallIgnoresHistory`).
* Program testów rdzenia zastępował tylko część form `operator new` / `delete`; AddressSanitizer wykrył niezgodność
  przy tymczasowych buforach biblioteki standardowej. Dotyczyło to wyłącznie programu testowego, nie wtyczki.

**Sprawdzone**

* AddressSanitizer + UndefinedBehaviorSanitizer na wszystkich testach rdzenia: bez błędów pamięci i niezdefiniowanych
  zachowań. Pod sanitizerem (3–10× wolniej) nie przechodzą tylko 4 testy czasu wykonania — oczekiwane.
* ThreadSanitizer na strumieniu ADM (przewijanie i pętla z drugiego wątku w trakcie odtwarzania): bez wyścigów.
* Nowe testy systemowe prawdziwej wtyczki (`PluginM12Tests.cpp`): 60 przebiegów (5 konfiguracji × 3 częstotliwości ×
  4 bufory) z przełączaniem trybów — 0 alokacji w wątku audio, wyjście zawsze skończone; MIX bit w bit jak nowa
  instancja; losowa automatyzacja wszystkich 95 parametrów; zgłaszana latencja = słyszana; pełny stan i profile po
  zapisie identyczne; tabela kosztu CPU.

**Dokumentacja**

* `docs/INSTRUKCJA.md` — instrukcja obsługi od instalacji do ADM, bezpieczeństwo, lista sprawdzeń na Twoim sprzęcie,
  rozwiązywanie problemów, słowniczek.
* `docs/ARCHITEKTURA.md` — moduły, tor sygnału, wątki, zasady czasu rzeczywistego, testy.
* `CHANGELOG.md` — ten plik.

Testy: 2487 sprawdzeń rdzenia + 789 sprawdzeń wtyczki, wszystkie przechodzą.

## 3.9 — etap M11: OBIEKTY / ADM

* Pliki ADM BWF (RIFF / RF64 / BW64 z `ds64`, `axml`, `chna`) czytane strumieniowo z dysku, do 128 ścieżek,
  przeliczanie częstotliwości w locie.
* Model ITU-R BS.2076: programy, treści, obiekty (zagnieżdżone), łoże (DirectSpeakers), definicje wspólne, bloki
  w czasie; zapis i odczyt współrzędnych biegunowych i kartezjańskich.
* Renderowanie bezpośrednio na zmierzone głośniki (VBAP z biegunami wirtualnymi, rozciągłość, channelLock) albo przez
  Ambisonics 3. rzędu; wzmocnienia zmieniane jak w BS.2127.
* Strona OBIEKTY / ADM: lista obiektów, wyciszanie i solo, mapa z 2-sekundowym śladem, widok pokoju z góry,
  transport z pętlą; scena testowa ADM do zapisania.
* Testy: 2485 sprawdzeń rdzenia + 683 sprawdzenia wtyczki.

## 3.8 — etap M10: IMMERSIVE LAB

* System do 9.1.6 + SUB, pomiar w 4 punktach mikrofonu, położenia głośników z trilateracji wobec ITU-R BS.2051,
  wyrównanie czasu i poziomu, weryfikacja przez kalibrację.
* Profil systemu po nazwach głośników, Standalone gra przez cały system, dekoder „Twój system” w Cubase.
* Testy: 2347 + 653.

## 3.7 — etap M9: Ambisonics i SPATIAL LAB

* Ambisonics 1.–3. rzędu (AmbiX, N3D, FuMa), analiza sceny, obrót.
* Dekodery AllRAD i mode matching na 9 układów z mapami jakości; binauralnie MagLS (model głowy albo SOFA).
* Scena testowa i pliki Ambisonics jako źródło.
* Testy: 2283 + 560.

## 3.6 — etap M8: dźwięk systemowy i profile odsłuchu

* Źródło programu w Standalone: para wejść karty (TotalMix Loopback) albo dźwięk Windows (WASAPI) z wyrównaniem
  zegarów.
* Profile odsłuchu, presety fabryczne, przenoszenie profili.
* Testy: 2067 + 502.

## 3.5 — etap M7: HEADPHONE LAB, ANALYZER LAB

* Korekcja słuchawek z profili AutoEQ / Equalizer APO / CSV.
* Wirtualna reżyserka w słuchawkach (Twój pokój z pomiaru albo EBU, model głowy albo SOFA).
* ANALYZER LAB: FFT, RTA, spektrogram, obraz stereo, dynamika.
* Testy: 1999 + 444.

## 3.4 — etap M6: FIR, fazy, NAGRANIE / MIKS, bass management

* Korekcja IIR albo FIR; faza minimalna, mieszana, liniowa; latencja zgłaszana do DAW.
* Bass management ze zgraniem subwoofera z pomiaru; wyjścia głośników w Standalone.
* Testy: 1894 + 359.

## 3.3 — etap M5: analiza i korekcja pomieszczenia

* Analiza pomieszczenia (mody, szum tła NR, pogłos ISO 3382, odbicia), ocena EBU Tech 3276 / ITU-R BS.1116-3.
* Krzywe docelowe, automatyczna korekcja z pomiarem weryfikacyjnym, profile korekcji w MONITORING.
* Testy: 1772 + 303.

## 3.2 — etap M4: ACOUSTIC LAB

* Pomiar głośników mikrofonem przez A16 / RayDAT, plik kalibracji mikrofonu, kalibracja dB SPL trzema metodami,
  ograniczenia bezpieczeństwa, średnia z kilku pozycji mikrofonu.
* Testy: 1080 + 226.

## 3.1 — etap M3: USTAWIENIA i Standalone

* Karta dźwiękowa po polsku, własne okno Standalone, ASIO przez GitHub Actions (zmienna MATEO_ASIO), test pętli
  zwrotnej, preferencje wspólne.
* Testy: 491 + 80.

## 3.0 — etap M2: M∞ Mateo Infinity Pro

* Nowa nazwa i logo, dwie maszyny (ANALOG MACHINE, MASZYNA POMIAROWA), tryb instancji MIX / MONITOR.
* MIX bit w bit jak wersja 2.0; eksport offline bez odsłuchu.
* MONITORING z presetami „Jak zabrzmi gdzie indziej”, REFERENCE MATCH, LUFS / LRA / True Peak (BS.1770).
* Wielokanałowość do 9.1.6.
* Testy: 455 + 44.

## 2.0 — Etap 5 (Mateo Engineering Studio Pro)

* Fotorealistyczny wygląd sprzętu, edytor schematów, `.subckt` i biblioteka modeli producentów, Projektant komponentów,
  laboratorium usterek, pasożyty PCB, optymalizator, uczenie się prawdziwego urządzenia z nagrania, identyfikacja
  obwodu, benchmark.
* Naprawiony stopień tranzystorowy w skrajnych ustawieniach (start Newtona z poprzedniego rozwiązania).
* Testy: 388.

## 1.x — Etapy 1–4

* **Etap 4**: Analog DNA (geny, mutacja, krzyżowanie, kod DNA, odcisk), realizm stereo, PRZESTRZEŃ, panel
  transjentów; naprawione przeciążenie stopnia tranzystorowego. 299 testów.
* **Etap 3**: Matryca analogowa z interakcją impedancji, tory równoległe, biblioteka torów, tłumacz netlisty na audio.
  257 testów.
* **Etap 2**: interfejs po polsku, korektory pasywny LC i konsolowy, kompresory VCA / opto / FET / vari-mu, pentoda
  EF86, wielogałęziowa sieć zasilania, pętla masy, przesłuch. 211 testów.
* **Etap 1**: solver obwodów (MNA, Newton-Raphson, SPICE), silnik audio stopni, zasilacz i magistrala, termika,
  szumy, Analog Depth Engine, oversampling x1–x32, LAB i CIRCUIT LAB.
