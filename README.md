# M∞ Mateo Infinity Pro 4.0 — Professional Audio Engineering System

Jedna wtyczka, jeden silnik, dwie maszyny:

* **ANALOG MACHINE** — dotychczasowy symulator elektroniki analogowej (11 stron, bez zmian),
* **MASZYNA POMIAROWA** — monitoring, porównanie z utworem wzorcowym, pomiar głośności,
  laboratorium akustyczne, słuchawkowe i analizatory, przestrzeń Ambisonics, kalibracja systemów immersyjnych
  i programy obiektowe ADM (SPATIAL LAB → IMMERSIVE LAB, OBIEKTY / ADM).

VST3 + Standalone, Windows x64, C++17, JUCE 8.0.9, własny silnik DSP w 64-bit double.
Do wersji 2.0 wtyczka nazywała się **Mateo Engineering Studio Pro**. Identyfikator wtyczki się nie
zmienił, więc projekty Cubase zapisane z wersją 1.x/2.x otwierają się z tą wersją.

Wersja 4.0 kończy plan specyfikacji v5 (etapy M1–M12).

| Dokument | Dla kogo |
|---|---|
| [**docs/INSTRUKCJA.md**](docs/INSTRUKCJA.md) | instrukcja obsługi: instalacja, Twój tor, pomiar i korekcja, Cubase, słuchawki, Ambisonics, system immersyjny, ADM, bezpieczeństwo, lista sprawdzeń na sprzęcie, problemy |
| [**docs/ARCHITEKTURA.md**](docs/ARCHITEKTURA.md) | budowa programu: moduły, tor sygnału, wątki, zasady czasu rzeczywistego, testy |
| [**CHANGELOG.md**](CHANGELOG.md) | historia wersji 1.x → 4.0 |
| ten plik | co powstało w każdym etapie i wyniki pomiarów z testów |

![OBIEKTY / ADM: scena testowa ADM BWF grana bezpośrednio na głośniki systemu 7.1.4 - obiekty z 2-sekundowym śladem, łoże, szeroki obiekt z tyłu, widok pokoju z góry](docs/obiekty_adm_modern_system.png)

![OBIEKTY / ADM na słuchawkach (binauralnie), solo obiektu „Przelot” nad głową](docs/obiekty_adm_dark_sluchawki.png)

![OBIEKTY / ADM w Cubase na szynie Ambisonics 3. rzędu](docs/obiekty_adm_neon_szyna_ambisonics.png)

![SPATIAL LAB: mapa energii programu ADM i wyjścia przy renderowaniu bezpośrednio na głośniki](docs/spatial_lab_vintage_adm.png)

![IMMERSIVE LAB: system 7.1.4 zmierzony w symulowanym pokoju w czterech punktach mikrofonu - położenia głośników (trilateracja) na tle zakresów ITU-R BS.2051 system J, wyrównanie czasu i poziomu, weryfikacja](docs/immersive_lab_modern_714.png)

![IMMERSIVE LAB: profil systemu zapisany i włączony; L (28°) i Ptf (47°) stoją 2° poza zakresem normy](docs/immersive_lab_dark_profil.png)

![SPATIAL LAB w Standalone: dekoder „Twój system” (zmierzone położenia), scena gra przez wszystkie 12 głośników](docs/spatial_lab_vintage_twoj_system.png)

![IMMERSIVE LAB w trakcie pomiaru w punkcie W GÓRĘ](docs/immersive_lab_neon_w_toku.png)

![SPATIAL LAB: szyna Ambisonics 3. rzędu, dekoder AllRAD na 7.1.4, scena testowa - źródło dookoła na wysokości 20°](docs/spatial_lab_modern_714.png)

![SPATIAL LAB: dekodowanie binauralne na słuchawki (MagLS, HRTF z pliku SOFA), obrót sceny 30°, mapa błędu kierunku dla 5.1.4](docs/spatial_lab_neon_sluchawki.png)

![SPATIAL LAB w trybie MIX: scena bit w bit, tylko analiza - głos z lewej przodu i stopa z prawej na mapie energii](docs/spatial_lab_dark_mix.png)

![SPATIAL LAB w Standalone: plik AmbiX 2. rzędu gra przez L / P, mapa skupienia |rE| dla 7.1.2](docs/spatial_lab_vintage_standalone_plik.png)

![MONITORING instancji na szynie Ambisonics: ścieżka sygnału sceny](docs/monitoring_ambisonics_dark.png)

![USTAWIENIA - DŹWIĘK SYSTEMOWY: dźwięk Windows z dopasowaniem zegara (na zrzucie: symulowane przechwytywanie, bo zrzut powstaje w Linuksie)](docs/ustawienia_dzwiek_windows_modern.png)

![USTAWIENIA - PROFILE ODSŁUCHU: presety fabryczne, profile użytkownika, porównanie z obecnymi ustawieniami](docs/ustawienia_profile_neon.png)

![MONITORING: wybór profilu odsłuchu, Standalone gra dźwięk Windows](docs/monitoring_profil_windows_vintage.png)

![USTAWIENIA - DŹWIĘK SYSTEMOWY: para wejść karty (TotalMix Loopback)](docs/ustawienia_dzwiek_wejscia_dark.png)

![HEADPHONE LAB: korekcja słuchawek z pliku AutoEQ, wirtualna reżyserka z pomiaru pokoju](docs/headphone_lab_modern.png)

![HEADPHONE LAB: profil Equalizer APO, reżyserka EBU Tech 3276, zmierzone HRTF z pliku SOFA](docs/headphone_lab_neon_sofa.png)

![ANALYZER LAB: FFT, spektrogram, goniometr, korelacja w pasmach, dynamika](docs/analyzer_lab_modern.png)

![ANALYZER LAB: RTA 1/3 oktawy z PEAK HOLD i nachyleniem +3 dB/okt.](docs/analyzer_lab_neon_rta.png)

![MONITORING: instancja na słuchawkach](docs/monitoring_sluchawki_dark.png)

![MONITORING: tryb MIKS (FIR, faza mieszana), bass management 80 Hz zgrany z pomiaru, szyna 3.1](docs/monitoring_m6_miks_neon.png)

![ACOUSTIC LAB - KOREKCJA - PODZIAŁ SUB: monitory i subwoofer na podziale, bez zgrania i po zgraniu](docs/korekcja_podzial_sub_modern.png)

![MONITORING: faza liniowa, podział 100 Hz](docs/monitoring_m6_liniowa_vintage.png)

![ACOUSTIC LAB - KOREKCJA: cel, filtry, pomiar weryfikacyjny](docs/korekcja_vintage_weryfikacja.png)

![ACOUSTIC LAB - ANALIZA: pomieszczenie, szum tła, pogłos, odbicia, rezonanse](docs/analiza_modern.png)

![ACOUSTIC LAB - OCENA EBU / ITU](docs/ocena_dark.png)

![MONITORING z korekcją pomieszczenia](docs/monitoring_korekcja_neon.png)

![MASZYNA POMIAROWA - ACOUSTIC LAB: mikrofon, kalibracja dB SPL, głośniki, wyniki](docs/acoustic_modern.png)

![ACOUSTIC LAB - średnia z dwóch pozycji mikrofonu](docs/acoustic_dark_srednia.png)

![MASZYNA POMIAROWA - USTAWIENIA: karta, test pętli zwrotnej, preferencje](docs/ustawienia_standalone_modern.png)

![MASZYNA POMIAROWA - MONITORING](docs/monitoring_modern.png)

![REFERENCE MATCH - porównanie z utworem wzorcowym](docs/reference_dark.png)

![ANALOG MACHINE - STUDIO](docs/studio_vintage.png)

---

## M12. Co nowego w wersji 4.0 — testy końcowe i dokumentacja

Ostatni etap nie dodaje stron. Sprawdza całość tak, jak będzie pracować w studiu — prawdziwa wtyczka, wszystkie
konfiguracje naraz, narzędzia wykrywające błędy pamięci i wątków — i porządkuje dokumentację.

| Część | Stan |
|---|---|
| **Naprawione: Analog Recall** — przywołanie egzemplarza nie zerowało stanu dryftu termicznego, więc po dłuższym graniu wynik różnił się od nowej instancji o ok. 5·10⁻⁵ (−86 dB). Teraz przywołanie zaczyna dryft od początku: różnica dokładnie 0 | gotowe |
| **AddressSanitizer + UndefinedBehaviorSanitizer** na wszystkich testach rdzenia: bez błędów pamięci i niezdefiniowanych zachowań w programie. Jedyne zgłoszenie dotyczyło programu testowego (niepełna zamiana `operator new` / `delete`) — poprawione. Pod sanitizerem nie przechodzą tylko 4 testy czasu wykonania (sanitizer spowalnia 3–10×) | gotowe |
| **ThreadSanitizer** na strumieniu ADM: przewijanie i pętla z drugiego wątku w trakcie odtwarzania — bez wyścigów | gotowe |
| **60 przebiegów systemowych** prawdziwej wtyczki: DAW stereo, DAW 7.1.4, DAW Ambisonics, Standalone L/P/SUB, Standalone cały system z ADM × 44,1 / 48 / 96 kHz × bufor 32 / 480 / 2048 / zmienny, z przełączaniem 12 stanów (MIX, MONITOR, korekcja IIR / FIR, faza, słuchawki, reżyserka, Ambisonics, ADM) co 0,25 s: **0 alokacji w wątku audio**, wyjście zawsze skończone i ograniczone | gotowe |
| **MIX bit w bit jak nowa instancja** po dowolnej historii trybów MONITOR (z przywołaniem Analog Recall) | gotowe |
| **Losowa automatyzacja wszystkich 95 parametrów** (16 875 zmian w 30 s): wyjście skończone | gotowe |
| **Zgłaszana latencja = słyszana**: faza mieszana 2304 próbki, liniowa 17 408 próbek (impuls zmierzony na wyjściu) | gotowe |
| **Pełny stan i profile**: zapis → nowa instancja → odczyt daje identyczny stan | gotowe |
| **Dokumentacja**: `docs/INSTRUKCJA.md`, `docs/ARCHITEKTURA.md`, `CHANGELOG.md` | gotowe |
| Testy: **2487 sprawdzeń rdzenia + 789 sprawdzeń wtyczki**, wszystkie przechodzą | gotowe |

### M12.1 Koszt całej wtyczki (48 kHz, bufor 512, % jednego rdzenia wolnego procesora chmurowego)

| Konfiguracja | Koszt |
|---|---|
| szyna stereo, MIX (ANALOG MACHINE, ustawienia domyślne) | 33,3% |
| Control Room stereo, MONITOR + korekcja FIR | 1,5% |
| słuchawki + wirtualna reżyserka | 2,5% |
| 7.1.4, korekcja FIR każdego głośnika + bass management | 12,7% |
| Ambisonics 3. rzędu → słuchawki | 2,3% |
| Standalone L / P / SUB | 2,2% |
| Standalone, cały system + program ADM + FIR | 12,7% |

Na typowym komputerze studyjnym zwykle 2–3× mniej. Odsłuch kosztuje niewiele — większość to ANALOG MACHINE w MIX.

### M12.2 Co zostaje do sprawdzenia na Twoim sprzęcie

Testy przechodzą na symulowanej karcie i w symulowanych pokojach. Bez Twojego sprzętu nie da się sprawdzić: ASIO RME
(zmienna MATEO_ASIO), pętli przez A16, pliku Sonarworks, przechwytywania WASAPI i TotalMix Loopback, eksportu ADM z Cubase
(definicje wspólne kanałów łoża) i kalibracji dB SPL. Lista z kryteriami: [INSTRUKCJA §11](docs/INSTRUKCJA.md#11-sprawdzenie-na-twoim-sprzęcie).

---

## M11. Co nowego w wersji 3.9 — OBIEKTY / ADM

SPATIAL LAB ma teraz wszystkie trzy podstrony czynne: **AMBISONICS · SCENA I DEKODER** (M9), **IMMERSIVE LAB · KALIBRACJA** (M10)
i **OBIEKTY / ADM · PROGRAM** (ten etap). Program ADM BWF jest trzecim źródłem sceny SPATIAL LAB (obok sceny testowej
i pliku Ambisonics). Gra tylko w MONITOR i w Standalone — w MIX i przy eksporcie offline nie gra.

Cubase Pro eksportuje miksy Dolby Atmos jako ADM BWF (Project → ADM Authoring for Dolby Atmos → Export ADM File), ale ich
nie importuje (import ADM ma tylko Nuendo). Mateo Infinity Pro wczytuje taki plik i gra go na zmierzonym systemie
albo na słuchawkach — można sprawdzić eksport, zanim trafi dalej.

| Część | Stan |
|---|---|
| **Plik ADM BWF** (ITU-R BS.2088): RIFF/WAVE, RF64 i BW64 z ds64 (pliki ponad 4 GB), PCM 16/24/32 bit, float 32/64 bit, bloki `axml` (XML) i `chna` (ścieżka → audioTrackUID) | gotowe |
| **Strumieniowanie z dysku**: plik nigdy nie jest wczytywany w całości (master Dolby Atmos ma do 128 ścieżek i wiele minut); wątek w tle czyta tylko ścieżki programu do bufora ok. 1,4 s na ścieżkę; konwersja częstotliwości w locie (ten sam filtr sinc co w M2); przewijanie, pętla, pauza; wątek audio tylko kopiuje (bez dostępu do pliku, alokacji i blokad) | gotowe |
| **Model ADM** (ITU-R BS.2076): programy (wybór, nazwy, loudnessMetadata), zawartości, obiekty zagnieżdżone (zysk, wyciszenie, czas startu i trwania łączone w dół), droga ścieżki audioTrackUID → audioTrackFormat → audioStreamFormat → audioChannelFormat albo wprost do audioChannelFormat (BS.2076-2) | gotowe |
| **Typy**: obiekty (współrzędne biegunowe i kartezjańskie), kanały głośników DirectSpeakers (etykieta BS.2051 albo pozycja; LFE po etykiecie albo filtrze lowPass), HOA do 3. rzędu (SN3D, N3D, FuMa); Matrix i Binaural rozpoznane i opisane na liście, ale nie grane | gotowe |
| **Opisane, nie renderowane**: wykluczenie stref, odniesienie do ekranu, rozbieżność, głębokość; diffuse grane jako dźwięk bezpośredni — każda ścieżka pokazuje, czego dotyczy | ograniczenie |
| **Bezpośrednio na głośniki** (Standalone, GRAJ PRZEZ CAŁY SYSTEM): VBAP na układzie systemu (zmierzone położenia z profilu albo nominalne), wyobrażone głośniki w biegunach rozdzielone na sąsiadów, rozciągłość (szerokość × wysokość wokół obiektu, łagodne brzegi 10°), channelLock z maxDistance, kanały łoża na swoje głośniki (±1°) albo panoramowane, LFE na LFE, HOA przez dekoder AllRAD układu | gotowe |
| **Przez Ambisonics 3. rzędu**: słuchawki (dekoder binauralny MagLS), para L/P (dwa kardioidy), szyna Ambisonics w Cubase, a w Standalone przez cały system także dekoder systemu (przełącznik BEZPOŚREDNIO) | gotowe |
| **Wzmocnienia jak w ITU-R BS.2127**: każdy blok daje docelowe wzmocnienia; bez jumpPosition rampa przez cały blok, z jumpPosition przez interpolationLength (0 = od razu); liczone w tle, wątek audio tylko interpoluje | gotowe |
| **Współrzędne kartezjańskie** (metadane Dolby Atmos): zasada BS.2127 §10 — narożniki kwadratu to głośniki ±30° i ±110°, azymut wzdłuż krawędzi prawem tangensa, wysokość 30° ↔ 45°; rozciągłość kartezjańska przeliczana w przybliżeniu (szerokość × 180°, wysokość × 90°) | gotowe / przybliżenie |
| **Definicje wspólne** ITU-R BS.2094 dla kanałów łoża, których plik nie opisuje: wybór AC_00010001–AC_00010012 | do sprawdzenia na pliku z Cubase |
| **Scena testowa ADM** (przycisk ZAPISZ SCENĘ TESTOWĄ ADM): 16 s, 7 ścieżek 24 bit — łoże 2.0 i LFE, obiekt krążący, przelot nad głową, skoki między narożnikami, szeroki obiekt z tyłu | gotowe |
| **OBIEKTY / ADM**: plik i program, lista obiektów i kanałów (pozycja teraz, poziom, rozciągłość, wyciszenie / solo), mapa azymut × wysokość ze śladem 2 s, pokój z góry, transport | gotowe |
| Testy: **2485 sprawdzeń rdzenia + 683 sprawdzenia wtyczki**, wszystkie przechodzą | gotowe |

### M11.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| zapis i odczyt BW64 (RIFF + JUNK, BW64 + ds64, PCM 16/24 bit, float) | próbki z dokładnością kwantyzacji, axml i chna bez zmian, ramki za końcem = 0 |
| przeliczenie kartezjańskie → biegunowe w narożnikach i na krawędziach | błąd 3·10⁻¹⁴° |
| biegunowe → kartezjańskie → biegunowe (cała sfera, dwie odległości) | błąd 3·10⁻¹⁴° |
| program pisany ręcznie: łoże z definicji wspólnych, obiekt kartezjański z jumpPosition, obiekt zagnieżdżony (−6 dB, start 1,5 s), HOA N3D, Matrix | wszystkie pola odczytane; Matrix opisany i pominięty; brak ścieżki i błędny XML zgłoszone |
| zapis ADM i odczyt z powrotem | położenia, czasy, rozciągłość, zysk, etykiety i LFE bez zmian |
| VBAP: moc na 5 układach (4.0 … 9.1.6) | błąd mocy ≤ 7·10⁻¹⁶; źródło w głośniku gra tylko z niego; LFE nigdy |
| VBAP 7.1.4 / 9.1.6: kierunek wektora energii, górna półsfera | średnio 8,2° / 7,8°, najwięcej 17,7° (układy płaskie: ok. 34°, bo nie mają wysokości) |
| rozciągłość 0 → 360° na 7.1.4 | moc zawsze 1; grające głośniki 1 → 5 → 7 → 9 → 11; długość wektora energii 1,00 → 0,21 |
| koder Ambisonics: rozciągłość na całą sferę | zostaje tylko W (reszta ≤ 9·10⁻⁶ W) |
| segmenty wzmocnień BS.2127: rampa przez blok, skok, wyciszenie / solo, przewinięcie wstecz | dokładnie (± 2·10⁻³ w połowie rampy); 0 alokacji w wątku audio |
| strumień 44,1 → 48 kHz wobec konwertera offline z M2 | różnica 0; przy częstotliwości pliku próbki identyczne; przewijanie i pętla bez przerw |
| wtyczka: Standalone L / P, kanał łoża M+030 solo | L głośniej od P o 9,5 dB (dwa kardioidy); słuchawki: lewe ucho głośniej o 1,8 dB (szum różowy, przewaga niskich tonów) |
| wtyczka: cały system 7.1.4, bezpośrednio | kanał łoża M+030 → 100% energii w L; LFE → 100% w LFE; obiekt 45° / 30° → Ltf 83%; po przewinięciu na −45° → Ptf; szeroki obiekt 120 × 40° → 6 głośników w 20 dB; przez Ambisonics ten sam kanał łoża: L 51% |
| wtyczka: szyna Ambisonics 3. rzędu w DAW przy 44,1 kHz | plik 48 kHz przepróbkowany w locie; MIX bit w bit; eksport offline bez programu |
| wtyczka: stan projektu, plik bez axml, brak pliku | ścieżka i opcje odtworzone; jasny komunikat zamiast wczytania |
| koszt: pełny master (128 ścieżek: 118 ruchomych obiektów + łoże 7.1.2), naraz do Ambisonics 3. rzędu i bezpośrednio na 7.1.4 | 12,8% jednego rdzenia; plany wzmocnień (118 × 100 bloków z rozciągłością) liczone w tle w 1,5 s |

### M11.2 Jak odsłuchać miks Dolby Atmos z Cubase

1. W Cubase: Project → ADM Authoring for Dolby Atmos → Export ADM File.
2. Standalone Mateo Infinity Pro: **SPATIAL LAB → OBIEKTY / ADM → WCZYTAJ ADM BWF...** i **ODSŁUCH PROGRAMU ADM**.
3. Z systemem z IMMERSIVE LAB i **GRAJ PRZEZ CAŁY SYSTEM** obiekty idą bezpośrednio na zmierzone głośniki (przełącznik
   **BEZPOŚREDNIO NA GŁOŚNIKI SYSTEMU**); na słuchawkach — binauralnie; na samych L / P — przez dwa kardioidy.
4. Lista pokazuje każdy obiekt i kanał z jego pozycją; **M** wycisza, **S** zostawia tylko wybrane. Ślad na mapie to ostatnie 2 s.
5. Bez własnego pliku: **ZAPISZ SCENĘ TESTOWĄ ADM...** zapisuje 16-sekundowy program testowy i od razu go wczytuje.

---

## M10. Co nowego w wersji 3.8 — IMMERSIVE LAB i kalibracja przestrzenna

SPATIAL LAB ma teraz czynne dwie podstrony: **AMBISONICS · SCENA I DEKODER** (M9) i **IMMERSIVE LAB · KALIBRACJA** (ten etap);
**OBIEKTY / ADM** powstało w M11. Pomiar działa tylko w Standalone; wtyczka w Cubase wczytuje gotowy profil.

| Część | Stan |
|---|---|
| **System głośników**: układ 2.0, 4.0, 5.1, 7.1, 5.1.2, 7.1.2, 5.1.4, 7.1.4, 9.1.6 (+ SUB dla 2.0 / 4.0), dla każdego głośnika wyjście karty i włącznik; zmiana układu zachowuje wyjścia i wpisy głośników o tych samych nazwach | gotowe |
| **Pomiar w czterech punktach mikrofonu**: ŚRODEK, W LEWO, DO PRZODU, W GÓRĘ (odstęp 0,10–0,50 m, domyślnie 0,25 m); jeden przycisk mierzy po kolei wszystkie podłączone głośniki tym samym sweepem i bezpieczeństwem co ACOUSTIC LAB; po punkcie strona podpowiada następny | gotowe |
| **Czas przyjścia** dźwięku bezpośredniego: okno Hanna wokół początku odpowiedzi, przesunięcie ułamkowe (interpolacja sinc 32-punktowa, złoty podział) — dokładność 0,0024 próbki | gotowe |
| **Położenie głośnika** z czterech odległości (trilateracja: rozwiązanie zamknięte, potem Gauss-Newton), z niepewnością liczoną z resztki dopasowania i błędu ustawienia mikrofonu ±2 mm; bez testu pętli (nieznane opóźnienie karty) strona mówi, że położeń nie da się wyznaczyć | gotowe |
| Głośnik, którego nie da się zlokalizować: położenie **wpisane ręcznie** (miarka, kątomierz) albo nominalne; subwoofera się nie lokalizuje (odległość akustyczna „ak.” z opóźnieniem jego filtra, jak w ACOUSTIC LAB) | gotowe |
| **Sprawdzenie z normą ITU-R BS.2051**: zakresy systemów A, B, D, I, J (np. 7.1.4 = system J), symetria par (≤ 10° dla nominału > 45°, inaczej ≤ 5°), odstęp głośników surround jednej strony 30–60°, wyrównanie w czasie ≤ 100 µs; tam gdzie norma podaje jedną wartość albo układ jest spoza normy (4.0, Lw, Ltm), tolerancja Mateo opisana na ekranie | gotowe |
| **Wyrównanie systemu**: opóźnienie każdego głośnika (najdalszy = 0) i poziom (najcichszy = 0 dB) z pomiaru w środku, korekcja EQ każdego głośnika (średnia mocy z punktów) tym samym projektem co w M5 | gotowe |
| **Weryfikacja przez kalibrację**: drugi pomiar w środku przez EQ, poziomy i opóźnienia — rozrzut przyjścia i poziomu wyświetlany na ekranie | gotowe |
| **Profil systemu**: korekcja każdego głośnika **po nazwie** (L, P, C, LFE, Lss … Ptr) razem ze zmierzonymi położeniami; dotychczasowe profile L / P / SUB działają bez zmian, profil 5.1 trafia na szynę 7.1 przez rolę głośnika | gotowe |
| **Standalone: GRAJ PRZEZ CAŁY SYSTEM** — program na L / P, scena SPATIAL LAB zdekodowana na wszystkie głośniki systemu (zmierzone położenia albo nominalne), korekcja każdego głośnika po nazwie, bass management do subwoofera; na słuchawkach uszy na wyjściach słuchawkowych, reszta cicha | gotowe |
| **Cubase: dekoder „Twój system”** w SPATIAL LAB — AllRAD liczony dla zmierzonych położeń z profilu; każde wyjście dostaje opóźnienie, poziom i EQ swojego głośnika (NAGRANIE bez latencji, MIKS z FIR i latencją zgłaszaną do DAW); MIX dalej bit w bit | gotowe |
| Testy: **2347 sprawdzeń rdzenia + 653 sprawdzenia wtyczki**, wszystkie przechodzą | gotowe |

### M10.1 Pomiary (testy CI)

Symulowany pokój 7.1.4 zna prawdę o każdym głośniku: położenie 3D (celowo nieidealne — L na 28°, Ptf na −47° / 43°),
czułość, charakterystykę, opóźnienie i odbicie; mikrofon w czterech punktach co 0,25 m, przesunięcia ułamkowe.

| Test | Wynik |
|---|---|
| czas przyjścia dźwięku bezpośredniego (przesunięcia ułamkowe) | największy błąd 0,0024 próbki |
| trilateracja bez błędów | błąd położenia 6·10⁻¹⁵ m |
| trilateracja z błędem ustawienia mikrofonu ±2 mm i czasu ±0,2 mm | błąd kierunku średnio 0,63°, najwięcej 1,6°; podana niepewność 0,67° (97% przypadków w 2× niepewności); odległość ≤ 3,8 mm |
| wszystkie układy w położeniach nominalnych / źle ustawiony 7.1.4 | 0 problemów / 8 problemów (każdy wskazany) |
| AllRAD dla zmierzonych (nieidealnych) położeń 7.1.4, źródło w głośniku | błąd kierunku do 7,6° (układ nominalny: 6,9°) |
| korekcja po nazwie: zysk / opóźnienie, inna kolejność kanałów szyny, profil L/P/SUB, 5.1 na szynie 7.1 | dokładnie; profil L/P/SUB identyczny jak przed M10 |
| wtyczka: 12 głośników × 4 punkty w symulowanym pokoju | odległości (11 głośników) ±0,31 mm; kierunek średnio 0,0002°, najwięcej 0,0007° (pokój bez błędu ustawienia mikrofonu; podana niepewność 0,65°); 11 / 11 zlokalizowanych |
| wtyczka: poziomy głośników względem L wobec prawdy pokoju (500 Hz – 2 kHz) | błąd ≤ 0,016 dB |
| wtyczka: rozrzut przyjścia przed / po wyrównaniu | 1458 µs → 1,2 µs (całe próbki przy 48 kHz) |
| wtyczka: sprawdzenie z BS.2051 system J | dokładnie 2 problemy: L (2° poza zakresem 30–45°) i Ptf (2° poza zakresem) |
| wtyczka: weryfikacja przez kalibrację | rozrzut przyjścia 0,7 µs, poziomu 0,71 dB |
| wtyczka: profil systemu | 12 kanałów, położenia zapisane z błędem 0,0007°; szyna 7.1.4 w DAW: każdy kanał opóźniony o czas swojego głośnika (±2 próbki, po kolejności kanałów JUCE) |
| wtyczka: Standalone „graj przez cały system” | program tylko na L / P (dokładne poziomy, inne wyjścia cisza); scena 90° → Lss (79% energii), −135° / 45° → Ptr; Lss zmierzony na 70°: źródło 70° daje mu 77% energii zamiast 67% przy położeniu nominalnym; korekcja po nazwie: L 0, P 19 próbek (0,4 ms) |
| wtyczka: dekoder „Twój system” na szynie Ambisonics 3. rzędu | MIX bit w bit; każde wyjście opóźnione dokładnie o czas swojego głośnika, poziom ±5·10⁻⁷ dB; źródło 70° → Lss 77%; inny układ = bez korekcji wyjść; bez profilu = 7.1.4 z komunikatem |
| koszt: 3. rząd → 12 wyjść „Twojego systemu”, korekcja FIR + bass management (MIKS) | 2,2% jednego rdzenia; latencja 2304 próbek zgłoszona do DAW |

### M10.2 Jak zmierzyć system (Standalone)

1. **USTAWIENIA:** test pętli zwrotnej (wolny kanał A16 z kablem) — bez niego nie ma odległości ani położeń, tylko wyrównanie względne.
   **ACOUSTIC LAB:** mikrofon (Sonarworks na wejściu A16 z 48 V), plik kalibracji mikrofonu i kalibracja dB SPL — jak w M4.
2. **SPATIAL LAB → IMMERSIVE LAB:** wybierz układ, przy każdym głośniku wyjście karty. Dziś masz 2.0 — wybierz 2.0 (i + SUB,
   jeśli dojdzie subwoofer); po dokupieniu głośników zmień układ, wyjścia już ustawione zostaną.
3. Mikrofon pionowo na wysokości uszu w miejscu odsłuchu → **ZMIERZ: ŚRODEK**. Potem przesuń go o odstęp (domyślnie 25 cm,
   zmierz miarką i wpisz dokładnie) **w lewo**, **do przodu** i **w górę** (nad środkiem) — po każdym przesunięciu jeden klik.
4. Mapa pokazuje, gdzie naprawdę stoją głośniki na tle zakresów normy; tabela — odległości, kąty, opóźnienia i poziomy.
   **WERYFIKACJA PRZEZ KALIBRACJĘ** sprawdza wynik (cel: ≤ 100 µs i ≤ 1 dB).
5. **UTWÓRZ PROFIL SYSTEMU** — zapisuje i włącza profil. W Standalone **GRAJ PRZEZ CAŁY SYSTEM** gra przez wszystkie głośniki.
   W Cubase: insert na szynie Ambisonics (Control Room), profil w MONITORING, w SPATIAL LAB układ **Twój system (IMMERSIVE LAB)**,
   wyjścia szyny w kolejności profilu (np. L P C LFE Lss Pss Lrs Prs Ltf Ptf Ltr Ptr) do wyjść karty.
6. Na symulacji położenia wychodzą prawie idealnie, bo symulowany mikrofon stoi dokładnie; w pokoju dokładność ogranicza ustawienie
   mikrofonu — przy ±2 mm wychodzi średnio ok. 0,6°, i taką niepewność strona pokazuje przy każdym głośniku.

---

## M9. Co nowego w wersji 3.7 — Ambisonics i SPATIAL LAB

SPATIAL LAB ma trzy podstrony: **AMBISONICS · SCENA I DEKODER** (ten etap), **IMMERSIVE LAB · M10** i **OBIEKTY / ADM · M11**
(wyszarzone do czasu ich zbudowania — IMMERSIVE LAB powstało w M10).

| Część | Stan |
|---|---|
| **Szyna Ambisonics** 1., 2. i 3. rzędu (4, 9, 16 kanałów, wejście = wyjście) — np. tor Ambisonics albo Control Room w formacie Ambisonics w Cubase | gotowe |
| **MIX**: scena przechodzi bit w bit (sprawdzone w float i double), wtyczka tylko ją analizuje; ANALOG MACHINE nie pracuje na szynie Ambisonics (zniszczyłaby scenę) | gotowe |
| **MONITOR / Standalone**: dekodowanie na głośniki układu albo **binauralnie na słuchawki** (ten sam przełącznik co w HEADPHONE LAB); kanały układu w kolejności L P C LFE … od pierwszego kanału szyny, reszta szyny cicha — tak, jak Cubase przyjmuje dekoder Ambisonics w Control Room | gotowe |
| Formaty wejścia: **AmbiX (ACN/SN3D)**, N3D, **FuMa** (kolejność W X Y Z R S T U V K L M N O P Q i wagi MaxN) | gotowe |
| **Obrót sceny** (yaw, pitch, roll) do 3. rzędu: macierz harmonicznych sferycznych liczona dokładnie, płynna zmiana w obrębie bloku (bez trzasków), bez alokacji | gotowe |
| **Układy głośników** (położenia nominalne ITU-R BS.2051 / Dolby): 2.0, 4.0, 5.1, 7.1, 5.1.2, 7.1.2, 5.1.4, 7.1.4, 9.1.6 | gotowe |
| **Dekoder AllRAD** (Zotter i Frank): 240 wirtualnych głośników panoramowanych VBAP na triangulacji układu; wirtualny głośnik w nadirze (pomijany), w zenicie tylko dla układów płaskich; ściany z czterech głośników (np. para przód–wysokość) z obiema przekątnymi, więc dekoder jest dokładnie symetryczny L/P | gotowe |
| **Mode matching** (pseudoodwrotność z regularyzacją, dla układów płaskich tylko harmoniczne poziome) i **dwa kardioidy** dla stereo; wagi **max-rE** do wyboru | gotowe |
| **Mapy jakości dekodera** (siatka 5°): energia, długość wektora energii \|rE\|, błąd kierunku; średnie dla górnej półsfery i płaszczyzny uszu; widok układu z góry z kolejnością kanałów | gotowe |
| **Dekoder binauralny**: HRTF ok. 110 kierunków (109, symetrycznie L/P) (model głowy albo plik SOFA, np. MIT KEMAR), dopasowanie harmonicznymi metodą najmniejszych kwadratów, powyżej granicy rzędu N·c/2πr **MagLS** (tylko moduły — zachowuje różnice poziomów i jasność), korekcja pola rozproszonego, głośność źródła z przodu = sygnał | gotowe |
| **Splot MIMO** (16 wejść → 2 uszy) z partycjami 128 próbek: jedna FFT na kanał wejścia, jedna odwrotna na ucho; latencja 128 próbek zgłaszana do DAW tylko na słuchawkach; eksport offline bez dekodowania, z tym samym opóźnieniem | gotowe |
| Korekcja słuchawek (profil z HEADPHONE LAB) na wyjściu binauralnym i **ogranicznik ochronny −0,2 dBFS** na każdym wyjściu dekodera | gotowe |
| **Analiza sceny**: mapa energii (wiązki max-rE), kierunek natężenia dźwięku, rozproszenie ψ (0 = fala płaska, 1 = pole rozproszone), poziom W, mierniki wyjść dekodera | gotowe |
| **Scena testowa** (tylko odsłuch, nigdy w eksporcie): szum różowy z jednego kierunku, źródło dookoła (8 s na obrót), dziewięć kierunków po kolei (8 dookoła i nad głową), pole rozproszone 31 źródeł | gotowe |
| **Pliki Ambisonics** (WAV/AIFF/FLAC, 4/9/16 kanałów, AmbiX, N3D albo FuMa; `.amb` = FuMa) wczytywane w tle, przepróbkowane do częstotliwości projektu, odtwarzane w pętli | gotowe |
| W Standalone i w instancji stereo scena gra przez L/P: stereo (kardioidy) na głośnikach, binauralnie na słuchawkach, a z włączoną wirtualną reżyserką — przez jej głośniki L/P | gotowe |
| MONITORING pokazuje ścieżkę sceny (format, scena testowa, obrót, dekoder, ogranicznik); projekt pamięta wszystkie ustawienia SPATIAL LAB i plik | gotowe |
| Testy: **2283 sprawdzenia rdzenia + 560 sprawdzeń wtyczki**, wszystkie przechodzą | gotowe |

### M9.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| harmoniczne sferyczne SN3D wobec wzorów zamkniętych, 200 kierunków, rzędy 0–3 | największy błąd 2,7·10⁻¹⁵ |
| ortonormalność N3D i macierz Grama SN3D na dokładnej kwadraturze sfery | błąd 4,7·10⁻¹⁵ / 1,0·10⁻¹⁵ |
| FuMa / N3D → AmbiX, rzędy 1–3; maksima FuMa (W = 1/√2, reszta 1) | błąd 1,1·10⁻¹⁶; maksima ±6·10⁻⁵ (siatka 1°) |
| obrót: M·Y(d) = Y(R·d), 40 obrotów × 8 kierunków × rzędy 1–3; ortogonalność; złożenie i odwrotność | błąd 2,5·10⁻¹⁵ / 1,6·10⁻¹⁵; 0 alokacji |
| wagi max-rE: g₁ wobec największego pierwiastka P_N+1 (teoria \|rE\|) | 0,5744 / 0,7740 / 0,8610 wobec 0,5774 / 0,7746 / 0,8611 |
| AllRAD N3, max-rE, górna półsfera: \|rE\|, błąd kierunku średni / maks., rozrzut energii | 7.1.4: 0,83, 3,7° / 10,6°, 2,57 dB · 9.1.6: 0,83, 4,0° / 11,1°, 3,18 dB · 5.1.4: 0,76, 7,6° / 25,0°, 3,63 dB · 7.1.2: 0,76, 8,0° / 16,0°, 2,51 dB · 5.1.2: 0,68, 11,1° / 26,6°, 3,37 dB |
| AllRAD, płaszczyzna uszu (układy płaskie) | 7.1 N3: \|rE\| 0,84, błąd 2,2° / 9,5°, 1,97 dB · 5.1 N3: 0,74, 7,5° / 22,1° (przerwa 140° z tyłu), 2,45 dB · 4.0 N1: 0,59, 0,03°, 0,01 dB |
| źródło dokładnie w głośniku: kierunek wektora energii | 7.1 / 7.1.4 / 9.1.6: ≤ 2,9° / 6,9° / 7,0°; 5.1.4: 10,3° |
| symetria L/P dekoderów, LFE bez sygnału, każdy głośnik używany | wszystkie układy: tak (błąd symetrii < 10⁻⁹) |
| max-rE wobec wag podstawowych, 50 równo rozłożonych głośników | \|rE\| 0,851 wobec 0,795 (teoria 0,861) |
| max-rE wobec wag podstawowych na 7.1.4 / 9.1.6: energia z głośników po przeciwnej stronie źródła | 0,17% wobec 0,81% / 0,23% wobec 1,22%; \|rE\| i rozrzut prawie te same (7.1.4: 0,83 / 0,86, 2,57 / 2,43 dB) — na 5.1 / 7.1 wagi podstawowe wypadają minimalnie lepiej (13,4% wobec 15,7%, 12,0% wobec 13,6%), przełącznik zostaje |
| mode matching: 4.0 N1 w poziomie / 7.1.4 (rząd 2) | dokładny (0 dB, 0°) / rozrzut 5,5 dB wobec 2,6 dB AllRAD — dlatego AllRAD jest domyślny |
| binauralnie, model głowy, 90°: ITD 500 Hz (dekoder / HRTF) | N1 0,60 / 0,83 ms (powyżej granicy rzędu 624 Hz), N2 0,80, N3 0,79 ms |
| ITD na 0,15 i 0,3 × granicy rzędu, 30–150° (błąd względny) | N1 11,7%, N2 6,2%, N3 5,4% (największy przy 90°, gdzie krzywa opóźnienia modelu ma załamanie) |
| ILD 2–8 kHz przy 90° (dekoder / HRTF), MagLS | N1 12,3 / 13,2 dB, N2 13,9, N3 12,7 dB; błąd ILD przy 1 kHz ≤ 1,9 dB |
| MIT KEMAR (SOFA) N3: ITD 500 Hz przy 90°; średni błąd ILD 2–8 kHz, 30–150° | 0,747 / 0,777 ms; 1,3 dB |
| źródło z przodu: średni poziom 250 Hz–4 kHz | 0,0 / 0,5 / 0,5 dB (N1 / N2 / N3) |
| splot MIMO 16 → 2 wobec splotu bezpośredniego, nieregularne bloki | błąd 3,6·10⁻¹⁴; 0 alokacji; pierwsze 128 próbek cisza |
| stopień: słuchawki wobec filtrów (impuls przez działający stopień) | błąd 3,5·10⁻¹⁸, dokładnie 128 próbek później |
| stopień: FuMa na wejściu wobec AmbiX, ta sama scena | różnica 7,8·10⁻¹⁸ |
| stopień: obrót 90° → 0° w trakcie grania (szum −20 dBFS); ogranicznik przy scenie +6 dBFS; preamp profilu słuchawek −6 dB | największy skok próbki 0,063 (tyle co sam szum); szczyt wyjścia −0,20 dBFS; słychać −6,00 dB |
| analizator: jedno źródło (4 kierunki, rzędy 1–3): kierunek natężenia, szczyt mapy, ψ, poziom W | błąd < 10⁻⁶°, 0°, ψ = 0,00, ±0,11 dB |
| analizator: pole rozproszone (31 źródeł) | ψ = 0,97, poziom W −19,85 dBFS (ustawione −20), mapa płaska w 6 dB |
| koszt: 3. rząd binauralnie z ciągłym obrotem | 2,2% jednego rdzenia, 0 alokacji w 10 s |
| wtyczka: MIX na szynie 3. rzędu | bit w bit (float i double), latencja 0; analiza znalazła źródło 70° / 20° (błąd < 1°) |
| wtyczka: MONITOR 7.1.4, źródło 90° | 79% energii w Lss; źródło −135° / 45° → Ptr; obrót 90° przenosi przód na Lss; FuMa → P; 5.1: źródło 110° → Ls, kanały 7–16 ciche |
| wtyczka: słuchawki | latencja 128 próbek zgłoszona; źródło 90°: L głośniej o 5,1 dB (1 kHz + szum); eksport offline: scena opóźniona o 128 próbek, bez dekodowania |
| wtyczka: Standalone, scena 90° | głośniki L/P: L > P (kardioid prawy ma zero); słuchawki na wyjściach 5/6: L > P o 5,3 dB, głośniki L/P ciche |
| wtyczka: plik AmbiX 44,1 kHz, 1. rząd, źródło −90° | przepróbkowany do 48 000 próbek; instancja stereo: P głośniej niż L o > 10 dB; plik 3-kanałowy odrzucony z komunikatem |

### M9.2 Jak używać

1. **Cubase — dekoder w Control Room:** w *Studio → Audio Connections → Control Room* ustaw *Main Mix* (albo kanał monitora)
   w formacie Ambisonics (AmbiX, 1.–3. rząd) i preset downmixu na ten sam format Ambisonics, potem wstaw M∞ jako insert w tym
   kanale. Tryb **MONITOR**. Wyjścia: kanały układu w kolejności z SPATIAL LAB (np. 7.1.4: L P C LFE Lss Pss Lrs Prs Ltf Ptf Ltr Ptr)
   od pierwszego kanału — podłącz je w tej kolejności do wyjść karty (u Ciebie A16 przez RayDAT). Słuchawki: druga instancja
   na wyjściu Phones, przycisk **SŁUCHAWKI**.
2. **Na torze Ambisonics w MIX:** wtyczka nic nie zmienia, pokazuje tylko mapę sceny — wygodne przy miksowaniu z wtyczkami
   panoramującymi Ambisonics.
3. **Scena testowa:** *SCENA TESTOWA ZAMIAST WEJŚCIA* (tylko MONITOR / Standalone). *Kierunki po kolei* sprawdza, czy każdy
   głośnik gra tam, gdzie powinien; *Pole rozproszone* — czy głośność jest równa ze wszystkich stron.
4. **Plik:** *WCZYTAJ PLIK…* (4, 9 albo 16 kanałów); format pliku wybierz przed wczytaniem (AmbiX dla większości plików,
   FuMa dla starych `.amb`). W Standalone plik gra przez L/P albo słuchawki.
5. **Dekoder:** *AllRAD* + *max-rE* to dobre ustawienie dla każdego układu; mapy pokazują, gdzie układ słabnie (np. 5.1:
   przerwa z tyłu; układy bez głośników wysokości nie oddadzą góry). Model głowy nie ma małżowiny — do oceny przód / tył
   i góry na słuchawkach wczytaj plik SOFA (np. SADIE II, MIT KEMAR albo własny pomiar).
6. Głośniki stoją w położeniach nominalnych; dekoder dla zmierzonych położeń i odległości (kalibracja przestrzenna) — zob. M10.

---

## M8. Co nowego w wersji 3.6 — dźwięk systemowy Windows, profile i presety odsłuchu

USTAWIENIA mają teraz trzy podstrony: **KARTA AUDIO I PĘTLA** (jak dotąd), **DŹWIĘK SYSTEMOWY** i **PROFILE ODSŁUCHU**.

| Część | Stan |
|---|---|
| **Źródło programu w Standalone**: para wejść karty (dowolna, np. 31/32) albo **dźwięk Windows**; wybór zapamiętany dla następnego startu | gotowe |
| **TotalMix Loopback** (opcja nr 1 dla RME): Windows gra na wolną parę kanałów karty, TotalMix FX oddaje ją na wejście tej samej pary, program gra ją przez korekcję na głośniki. Zegar wspólny, opóźnienie tylko bufora | gotowe |
| Para wejść z **mikrofonem pomiarowym** z ACOUSTIC LAB jest zablokowana (nie da się jej wybrać, a gdyby mikrofon trafił na wybraną parę, głośniki milkną) | gotowe |
| **Dźwięk Windows (WASAPI loopback)**: własny kod IAudioClient, tryb shared, wybrane wyjście Windows albo domyślne (z przejściem na nowe, gdy się zmieni), formaty float 32 / PCM 16, 24, 32 bit, do 32 kanałów (więcej niż 2: downmix ITU-R BS.775), sterowanie zdarzeniami (Windows 10 1703+) albo odpytywaniem, wątek „Pro Audio” | gotowe; skompilowane dla Windows, na prawdziwym Windows do sprawdzenia u Ciebie |
| Podtrzymanie wyjścia **cichym strumieniem** (bez niego Windows nie daje pakietów pętli, gdy nic nie gra) i ponowne łączenie po odłączeniu wyjścia lub zmianie formatu | gotowe |
| **Wyrównanie zegarów**: każdy pakiet ma czas QPC pierwszej próbki; resampler sinc (Kaiser, 32 przejścia przez zero, filtr antyaliasingowy) ze zmiennym krokiem i regulator PI trzymają bufor na celu (ok. 30 ms); start dokładnie na celu, płynne wyciszenie przed przerwą i wejście po niej, cel rośnie o 10 ms po każdej przerwie | gotowe |
| Strona DŹWIĘK SYSTEMOWY: poziomy programu, stan przechwytywania (wyjście, format, pakiety, nieciągłości), wykresy korekty zegara i bufora z ostatnich 60 s, instrukcja | gotowe |
| **Profile odsłuchu**: cała MASZYNA POMIAROWA pod jedną nazwą — korekcja i jej profil, NAGRANIE / MIKS i faza, bass management, preset „Jak zabrzmi”, analog w odsłuchu, słuchawki, ich profil i wirtualna reżyserka. Pliki `%APPDATA%\Mateo\Odsluch\*.mlp`, wspólne dla wszystkich instancji i Standalone | gotowe |
| **6 presetów fabrycznych** (nagrywanie bez opóźnienia, miks na monitorach, miks z fazą liniową, słuchawki z wirtualną reżyserką, słuchawki z samą korekcją, bez korekcji) — ustawiają tylko swoje przełączniki, Twoje profile korekcji zostają | gotowe |
| Tryb instancji (MIX / MONITOR) **nigdy** nie jest częścią profilu; w DAW przełącznik słuchawek też zostaje (decyduje miejsce instancji: Control Room albo Phones), w Standalone profil go przełącza | gotowe |
| Podgląd profilu: co ustawia i co jest teraz (różnice na pomarańczowo); wynik wczytania: co się zmieniło, co zostało, czego brakuje | gotowe |
| Eksport / import profili odsłuchu oraz **profili korekcji (.mcorr) i słuchawek (.mhp)** — przeniesienie na inny komputer; pliki sprawdzane przed zapisem | gotowe |
| Szybki wybór profilu w MONITORING; ścieżka sygnału pokazuje źródło (DŹWIĘK WINDOWS / WEJŚCIA n/n+1) | gotowe |
| Testy: **2067 sprawdzeń rdzenia + 502 sprawdzenia wtyczki**, wszystkie przechodzą | gotowe |

### M8.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| zegar 48 → 48 kHz, przechwytywanie +100 ppm / −250 ppm | oszacowanie 99,998 / −249,99 ppm; największy błąd po 90 s 0,013 / 0,028 ppm; bufor na celu ±0,005 ms |
| 44,1 → 48 kHz +50 ppm, 96 → 48 kHz −30 ppm, 48 → 96 kHz +20 ppm | oszacowanie 50,003 / −29,999 / 20,000 ppm; błąd ≤ 0,01 ppm |
| największa korekta przy łapaniu zegara (pierwsze 30 s), +100 / −250 / +50 / −30 / +20 ppm | 116 / 290 / 58 / 35 / 23 ppm (start na celu: regulator szuka tylko zegara) |
| nic nie ginie i nic się nie powtarza: różnica próbek wejście − wyjście 80–90 s wobec 140–150 s | zmiana ≤ 0,14 ms (jeden zgubiony pakiet to 10 ms) |
| sinus 997 Hz przez źródło: 44,1 → 48 kHz +80 ppm / 48 → 48 −120 ppm / 96 → 48 +40 ppm / 48 → 96 kHz | reszta (THD+N) −114,8 / −117,3 / −128,3 / −121,9 dB; poziom ±0,0001 dB; częstotliwość ±0,03 ppm |
| 96 → 48 kHz: ton 30 kHz (−6 dBFS) za filtrem | −121,1 dBFS |
| przerwa przechwytywania 200 ms | 1 przerwa z wyciszeniem: największy skok próbki 0,00655 (sam sinus 0,0065); cel 30,7 → 40,7 ms; potem bufor na celu i zegar z błędem < 3 ppm |
| karta stoi 300 ms | 1 przepełnienie, powrót na cel (−0,0001 ms), bez przerw |
| pakiety spóźnione 0–8 ms, nowy format wyjścia 44,1 → 48 kHz | 0 przerw; 1 restart, dźwięk po 1 s, zegar 25,00 ppm |
| wątek audio | 0 alokacji w 10 s; 0,94% jednego rdzenia na stereo 44,1 → 48 kHz |
| wtyczka, Standalone: wejścia 31/32 → głośniki L / P | dokładnie 0,200 / 0,100; pozostałe wyjścia 0; para z mikrofonem: głośniki milczą |
| wtyczka, Standalone: dźwięk Windows 44,1 kHz +80 ppm (symulowane przechwytywanie z czasem QPC) | zegar 80,17 ppm, bufor 30,67 ms; sinus 0,5 → szczyt 0,500, RMS 0,35355 (teoria 0,35355) |
| profil odsłuchu: zapis → zmiana wszystkiego → wczytanie | 6 zmian przywróconych, ponowne wczytanie: 0 zmian; preset fabryczny zostawia profil korekcji; tryb instancji bez zmian |
| pliki profili | eksport / import, nazwa presetu fabrycznego dostaje „(import)”, obce pliki odrzucone, wartości spoza zakresu przycięte |

### M8.2 Jak używać

1. **TotalMix Loopback (zalecane z RME):** w Windows wybierz jako wyjście parę kanałów RayDAT, która nie gra na monitory
   (np. ostatnią parę ADAT). W TotalMix FX, w rzędzie *Hardware Outputs*, włącz *Loopback* dla tej pary — jej sygnał trafia
   do nagrywania zamiast wejścia. W programie Standalone: *USTAWIENIA → DŹWIĘK SYSTEMOWY → WEJŚCIA KARTY* i ta sama para.
   Obie pary kanałów muszą być włączone w *KARTA AUDIO I PĘTLA*.
2. **Dźwięk Windows (WASAPI):** *DŹWIĘK WINDOWS* i wyjście (albo domyślne). Wyjście Windows nie może grać bezpośrednio na
   monitory, bo usłyszysz dźwięk dwa razy (bez korekcji i z korekcją). Windows nie oddaje w pętli treści chronionych DRM.
3. **Profile:** ustaw odsłuch, w *PROFILE ODSŁUCHU* wpisz nazwę i *ZAPISZ OBECNE*. Wczytanie: podwójne kliknięcie na liście,
   *WCZYTAJ PROFIL* albo lista *PROFIL ODSŁUCHU…* w MONITORING. Profil nie zmienia trybu MIX / MONITOR.
4. **Inny komputer:** *EKSPORTUJ KOREKCJĘ… / SŁUCHAWKI…* i profil odsłuchu, na drugim komputerze *IMPORTUJ…*.

---

## M7. Co nowego w wersji 3.5 — HEADPHONE LAB, wirtualna reżyserka, ANALYZER LAB

Dwie nowe zakładki MASZYNY POMIAROWEJ. Działają w MONITOR i w Standalone; w MIX i przy eksporcie offline
nic z nich nie słychać (MIX bit w bit jak wcześniej, eksport w MONITOR: tylko zgłoszone opóźnienie).

| Część | Stan |
|---|---|
| **ODSŁUCH NA SŁUCHAWKACH**: instancja zasila słuchawki — korekcja pomieszczenia, FIR i bass management są dla niej wyłączone, SUB milczy | gotowe |
| **Profil słuchawek z pliku**: Equalizer APO / AutoEQ `ParametricEQ.txt` (PK, LSC, HSC, LS, HS; przecinek dziesiętny, filtry OFF pomijane, brakujący preamp liczony) albo wyniki AutoEQ `.csv` (kolumny frequency, raw, target) — wtedy filtry dopasowuję tutaj (do 10 pasm, podbicie najwyżej +6 dB, preamp tak, żeby nic nie przekroczyło 0 dB). Inne pliki są odrzucane z powodem | gotowe |
| Profile w `%APPDATA%\Mateo\Sluchawki\*.mhp`, widoczne w każdej instancji; projekt pamięta wybrany profil | gotowe |
| **Wirtualna reżyserka**: każdy głośnik szyny (L, P, a na 5.1 także C, Ls, Ps; LFE przez C) z kierunku jak w pokoju — HRTF dla dźwięku bezpośredniego i każdego odbicia do 3. rzędu (metoda źródeł pozornych, głośniki kierunkowe Q = 3), dalej wspólny ogon pogłosowy z czasem pogłosu w 8 oktawach i spójnością uszu jak w polu rozproszonym | gotowe |
| Pomieszczenie: **Twoja reżyserka** (wymiary i pogłos z pomiaru w ACOUSTIC LAB), **reżyserka EBU Tech 3276** albo **bez pomieszczenia**; bez pomiaru — EBU, z wyraźną notą | gotowe |
| HRTF: **model głowy kulistej** (Brown i Duda; cień głowy i opóźnienie międzyuszne, bez małżowiny) albo **zmierzony zestaw SOFA (AES69)** wczytany przez libmysofa. Program nie dołącza żadnego zestawu HRTF — zestawy mają własne licencje; wczytujesz swój plik (np. z bazy SADIE II albo MIT KEMAR) | gotowe |
| Splot binauralny: część wczesna w blokach 128 próbek (opóźnienie 128 próbek = 2,7 ms przy 48 kHz, zgłaszane do DAW), ogon w blokach 512; głośność wyrównana tak, że dźwięk z centrum gra tak samo głośno z wirtualną reżyserką i bez niej | gotowe |
| Bez wirtualnej reżyserki: szyna stereo przechodzi bez zmian, wielokanałowa — downmix ITU-R BS.775 do L/P | gotowe |
| Standalone: słuchawki na wybranej parze wyjść karty (np. wyjście słuchawkowe RayDAT/A16), głośniki wtedy milczą | gotowe |
| **ANALYZER LAB**: dwa punkty pomiaru — MIKS (to, co idzie do eksportu) i WYJŚCIE (to, co słyszysz) | gotowe |
| FFT 4096–65536, okna Blackman-Harris / Hann / flat-top, skalowanie „sinus = jego poziom szczytowy”, uśrednianie 0,3–10 s, PEAK HOLD, nachylenie 0 / +3 / +4,5 dB/okt. | gotowe |
| RTA 1/3, 1/6, 1/12 oktawy (moc pasma AES17), spektrogram (ostatnie ~20 s) | gotowe |
| Stereo: goniometr, korelacja całego pasma i w pasmach < 250 Hz / 250 Hz–4 kHz / > 4 kHz, balans, szerokość S/M, suma mono | gotowe |
| Dynamika: PEAK, TRUE PEAK, RMS (AES17), CREST, LUFS-I/S, PLR, PSR (szczyt tych samych 3 s co LUFS-S), LRA, przebieg głośności z 2 minut | gotowe |
| Testy: **1999 sprawdzeń rdzenia + 444 sprawdzenia wtyczki**, wszystkie przechodzą | gotowe |

### M7.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| plik AutoEQ CSV → filtry | odchyłka od celu 20 Hz–10 kHz: 2,63 → 0,14 dB RMS (5 filtrów); najwyższe wzmocnienie z preampem ≤ 0 dB |
| model głowy: opóźnienie międzyuszne 30° / 60° / 90° przy 6 kHz wobec wzoru Woodwortha | 0,251 / 0,479 / 0,645 ms wobec 0,261 / 0,488 / 0,656 ms; przy 150 Hz większe (0,39 / 0,70 / 0,86 ms), jak w fizyce kuli |
| model głowy: różnica poziomów 90°, 6 kHz | 15,34 dB wobec 15,19 dB z rozwiązania analitycznego |
| plik SOFA MIT KEMAR (z kodu libmysofa, tylko do testów) | 710 kierunków, filtr 558 próbek przy 48 kHz, ITD 90° 0,729 ms, ILD 2–8 kHz 10,7 dB, przód symetryczny |
| reżyserka EBU: pogłos ogona wobec pokoju, 250 Hz–4 kHz | T30 0,252 / 0,224 / 0,225 / 0,221 / 0,224 s wobec 0,229 s |
| spójność uszu w ogonie: 40–120 Hz / 2–8 kHz | 0,96 / 0,05 (pole rozproszone: wysoka w basie, zanika w górze) |
| bezpośredni / pogłos 500 Hz–2 kHz wobec teorii pola rozproszonego | −0,91 dB wobec −0,86 dB |
| splot w stopniu słuchawkowym wobec splotu bezpośredniego | błąd 6·10⁻¹⁶ |
| szum różowy z centrum: słuchawki / wirtualna reżyserka | −13,68 / −13,65 LUFS |
| korekcja słuchawek w stopniu wobec profilu | 4·10⁻¹² dB |
| wirtualna reżyserka 5.1 | 3,1% jednego rdzenia, 0 alokacji w wątku audio |
| łańcuch: opóźnienie z reżyserką / bez | 128 / 0 próbek; MIX bit w bit; eksport offline: czyste opóźnienie 128 próbek |
| wtyczka, szyna stereo: tylko L gra | lewe ucho 3,5 dB głośniej niż prawe (prawe słyszy L jak w pokoju) |
| wtyczka, 5.1: tylko Ls gra / tylko C gra | lewe ucho 5,4 dB głośniej / oba uszy równo |
| wtyczka: pokój zmierzony w symulowanym ACOUSTIC LAB (pogłos 0,30 s, w basie 0,50 s) | pogłos 0,32–0,36 s od 500 Hz w górę, 0,41 s przy 62 Hz, odległość głośników 2,41 m (symulacja 2,40/2,43 m) |
| Standalone: słuchawki na wyjściach 9/10 | dokładnie tam, wszystkie inne wyjścia 0 |
| analizator: sinus −6,02 dBFS, okno flat-top / Blackman-Harris / Hann | największy błąd szczytu 0,002 / 0,56 / 0,96 dB |
| analizator: sinus −10 dBFS w paśmie 1/3 okt.; biały szum, suma pasm | −10,00 dBFS; −18,25 wobec −18,26 dBFS; nachylenie 2,99 dB/okt. |
| korelacja: niezależny szum / ten sam bas, niezależna góra | −0,006; < 250 Hz 1,00, > 4 kHz −0,01; suma mono −3,04 dB |
| dynamika: sinus −20 dBFS | peak / RMS −20,00, crest 0,00 dB, −19,99 LUFS; PSR po cichszych 0,3 s: 0,40 dB (oczekiwane 0,41) |
| analizator we wtyczce: sinus −20 dBFS, korekcja słuchawek −6,50 dB | MIKS −20,00 dBFS, WYJŚCIE −26,50 dBFS |

### M7.2 Jak używać

1. Pobierz profil swoich słuchawek z AutoEQ (plik `… ParametricEQ.txt`, ten sam co dla Equalizer APO) albo plik
   wyników `.csv`. Mikrofonem w studiu nie da się zmierzyć słuchawek tak, jak słyszy je ucho — potrzebny jest
   pomiar na symulatorze ucha, a takie są w AutoEQ.
2. Cubase: druga instancja w Control Room, na wyjściu **Phones**, tryb **MONITOR**. *HEADPHONE LAB* →
   *ODSŁUCH NA SŁUCHAWKACH*, *IMPORTUJ PLIK…*, *KOREKCJA SŁUCHAWEK*.
3. *WIRTUALNA REŻYSERKA*: pomieszczenie (najlepiej *Twoja reżyserka* — wpisz wymiary i zmierz głośniki w ACOUSTIC LAB),
   HRTF (model głowy albo własny plik SOFA), kąt głośników. Cubase kompensuje opóźnienie 2,7 ms.
4. Standalone: w *HEADPHONE LAB* wybierz parę wyjść, na której są słuchawki.
5. *ANALYZER LAB*: wybierz punkt (MIKS albo WYJŚCIE), tryb FFT / RTA, okno i uśrednianie. Flat-top do odczytu
   poziomu sinusa, Blackman-Harris do ogólnego widma. Projekt pamięta ustawienia.

---

## M6. Co nowego w wersji 3.4 — FIR, tryby fazy, NAGRANIE / MIKS, bass management

Korekcja pomieszczenia z etapu M5 działa teraz w dwóch trybach pracy, a subwoofer dostaje bas
monitorów przez zwrotnicę zgraną z pomiaru fazy. Wszystko w MONITORING (tryb MONITOR i Standalone);
w MIX i przy eksporcie offline nic z tego nie słychać (MIX bit w bit jak wcześniej).

| Część | Stan |
|---|---|
| **NAGRANIE**: korekcja jako filtry minimalnofazowe (IIR), zero opóźnienia — do nagrań i grania na żywo | gotowe |
| **MIKS**: ta sama charakterystyka jako filtry FIR, opóźnienie zgłaszane do DAW (Cubase je kompensuje); zmiana tylko po kliknięciu | gotowe |
| **Faza MIESZANA** (domyślna w MIKS): poniżej 250 Hz minimalna faza (mody pomieszczenia są minimalnofazowe — bez przedzwonienia), wyżej faza liniowa; 4096 współczynników przy 48 kHz, opóźnienie 48 ms | gotowe |
| **Faza LINIOWA**: cała korekcja bez przesunięcia fazy; 32768 współczynników przy 48 kHz, opóźnienie 363 ms (do masteringu); dokładność FIR jest liczona i pokazywana | gotowe |
| **Splot FIR**: własny, podzielony na równe bloki (overlap-save), rzeczywiste FFT, bez blokad i alokacji w wątku audio; A/B i eksport offline zachowują to samo opóźnienie jako zwykłe opóźnienie | gotowe |
| **Bass management**: monitory górnoprzepustowo, suma ich basu dolnoprzepustowo do kanału LFE (Linkwitz-Riley 24 dB/okt.), podział 60–120 Hz, kanał LFE miksu opcjonalnie +10 dB; ogranicznik ochronny na wszystkich kanałach, które zmienia | gotowe |
| **Zgranie subwoofera z monitorami**: z fazy pomiarów (L, P i SUB z kablem pętli — wspólny zegar) przewidywana suma na podziale i dobrane opóźnienie (SUB albo monitorów, do 20 ms) oraz biegunowość — dla każdego podziału i trybu fazy, zapisane w profilu | gotowe |
| **ACOUSTIC LAB → KOREKCJA → PODZIAŁ SUB**: wykres monitorów, subwoofera i sumy bez zgrania / po zgraniu, strata sumy dla każdego podziału, tabela opóźnień i biegunowości | gotowe |
| **Standalone**: L, P i SUB grają na wyjściach wybranych w ACOUSTIC LAB (program: wejścia 1–2, od wersji 3.6 do wyboru w USTAWIENIA → DŹWIĘK SYSTEMOWY); inne wyjścia milczą, więc mikrofon pomiarowy nigdy nie trafia do głośnika. Bez aktywnego wyjścia SUB bas zostaje w monitorach | gotowe |
| **Poprawka z M5**: każdy głośnik jest mierzony z własnym poziomem sweepa (sprawdzanie poziomu); korekcja porównuje teraz głośniki przy tym samym poziomie elektrycznym (w symulowanym pokoju SUB był mierzony 3,5 dB głośniej niż monitory — wcześniej poziom SUB był przez to zawyżony) | gotowe |
| Testy: **1894 sprawdzenia rdzenia + 359 sprawdzeń wtyczki**, wszystkie przechodzą | gotowe |

### M6.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| rzeczywiste FFT / splot podzielony wobec sumy bezpośredniej | błąd 1·10⁻¹² / 7·10⁻¹⁵ |
| FIR fazy mieszanej przy 44,1 / 48 / 96 kHz (filtry 300 Hz–8 kHz) | największy błąd 0,023 / 0,035 / 0,035 dB, opóźnienie stałe co do próbki |
| korekcja w stopniu: NAGRANIE / MIESZANA / LINIOWA wobec profilu | 0,00 / 0,00 / 0,03 dB |
| rozrzut opóźnienia grupowego 600 Hz–5 kHz: NAGRANIE / MIESZANA (do 10 kHz) | 0,54 ms / 0,003 ms |
| LINIOWA: rozrzut opóźnienia grupowego 40 Hz–5 kHz | 0,000 ms |
| MIESZANA: filtr 60 Hz zostaje minimalnofazowy | opóźnienie grupowe = filtr sam + 2304 próbki, co do 0,2 próbki |
| opóźnienie MIKS przy 48 kHz | MIESZANA 2304 próbki (48,0 ms), LINIOWA 17408 (362,7 ms); kanał bez korekcji opóźniony tak samo |
| A/B w MIKS, eksport offline w MIKS | ta sama głośność i to samo opóźnienie; eksport: czyste opóźnienie bit w bit |
| 600 bloków z przełączaniem NAGRANIE / MIKS / A/B | 0 alokacji w wątku audio |
| 16 kanałów z korekcją FIR (MIESZANA / LINIOWA) | 5,9% / 7,3% jednego rdzenia |
| zwrotnica: suma górnego i dolnego toru, 20 Hz–20 kHz | płaska co do 0,000 dB; −6,02 dB na podziale |
| subwoofer 3,5 m, monitory 2,4 m, podział 80 Hz | strata sumy 3,21 dB (dołek 7,6 dB) → 0,035 dB; dokładny model: najlepsze możliwe 0,035 dB |
| subwoofer odsunięty o 1 m (bez wyrównania czasu z M5) | zgranie zmienia się o −2,918 ms (fizyka: −2,915 ms) |
| symulacja w czasie (zwrotnica → głośniki → mikrofon) wobec przewidywania | różnica 0,014 dB; na 80 Hz +6,5 dB po zgraniu |
| symulowany pokój: pomiar → korekcja → zgranie przez wtyczkę | strata 1,13 → 0,017 dB; dokładny model pokoju: 0,018 dB |
| szyna 3.1, NAGRANIE, 40 Hz w L+P | do SUB, w L 30 razy ciszej; latencja zgłoszona do DAW 0 / 2304 / 17408 próbek |
| Standalone, L/P/SUB na wyjścia 5/6/7, szum na wejściu mikrofonu | dokładnie na swoich wyjściach, pozostałe 0 |
| poprawka M5: L–P po korekcji przy tym samym poziomie sweepa | 0,09 dB |

### M6.2 Jak używać

1. *ACOUSTIC LAB* (Standalone): zmierz L, P i SUB z kablem pętli (wspólny zegar), *KOREKCJA* → *OBLICZ KOREKCJĘ*.
   Zakładka *PODZIAŁ SUB* pokazuje, jak subwoofer i monitory sumują się na podziale. *ZAPISZ PROFIL*.
2. Cubase: wtyczka w insercie wyjścia odsłuchu **3.1** (Control Room) w trybie MONITOR — tylko szyna z kanałem LFE
   pozwala wysłać bas do subwoofera. Na szynie stereo działa korekcja L i P, bass management jest nieaktywny.
3. *MONITORING*: profil, *KOREKCJA POMIESZCZENIA*, *BASS MANAGEMENT* i podział (najczęściej 80 Hz).
4. *TRYB PRACY*: **NAGRANIE** przy nagraniach (zero opóźnienia), **MIKS** przy miksie (FIR, Cubase kompensuje opóźnienie).
   W MIKS wybierz fazę: MIESZANA (48 ms, zalecana) albo LINIOWA (363 ms, mastering).
5. Standalone: wyjścia L, P i SUB ustawiasz w *ACOUSTIC LAB → POMIAR*; program gra z wejść 1–2 (od 3.6: wybór źródła w *USTAWIENIA → DŹWIĘK SYSTEMOWY*).

---

## M5. Co nowego w wersji 3.3 — analiza, ocena EBU/ITU, korekcja pomieszczenia

ACOUSTIC LAB ma teraz cztery podstrony: **POMIAR** (etap M4, bez zmian w działaniu), **ANALIZA**,
**OCENA EBU / ITU** i **KOREKCJA**. Korekcję słychać w MONITORING (tryb MONITOR i Standalone).

| Część | Stan |
|---|---|
| **ANALIZA → pomieszczenie**: wymiary, objętość, nominalne Tm wg BS.1116, częstotliwość Schroedera, mody osiowe, styczne i ukośne do 200 Hz | gotowe |
| **ANALIZA → szum tła**: 10 s ciszy, pasma oktawowe 31,5 Hz–8 kHz (filtry Butterwortha 6. rzędu), krzywe NR 10/15/25, ocena NR; z kalibracją w dB SPL, z poprawką pliku mikrofonu | gotowe |
| **ANALIZA → pogłos**: EDT, T20, T30 w oktawach 63 Hz–8 kHz wg ISO 3382 (całkowanie Schroedera, punkt przecięcia z szumem, uzupełnienie ogona), pasma bez wystarczającego odstępu od szumu oznaczone, a nie zgadywane; średnia pozycji | gotowe |
| **ANALIZA → odbicia**: krzywa energii 1–8 kHz względem dźwięku bezpośredniego, okno 15 ms z granicą −10 dB, opóźnienie i różnica drogi (w metrach) każdego odbicia | gotowe |
| **ANALIZA → rezonanse i wcięcia** poniżej 300 Hz (względem mediany dwóch oktaw), dopasowane do modów z wymiarów | gotowe |
| **OCENA EBU / ITU**: 19 kryteriów EBU Tech 3276 i ITU-R BS.1116-3 (tolerancja charakterystyki, zgodność głośników, wczesne odbicia, Tm, pogłos w pasmach, szum NR, powierzchnia i proporcje, symetria ustawienia) plus dobra praktyka dla basu; przy każdym: wynik, wymaganie, werdykt i co zrobić. Bez danych: BRAK DANYCH, nic nie jest zgadywane | gotowe |
| **Krzywe docelowe**: płaska, EBU (−1 dB/okt. od 2 kHz), ITU (−1,5 dB/okt.), w stylu krzywej Harmana (przybliżenie), reżyserka masteringowa, duża reżyserka, bliskie pole, głośny odsłuch — oraz WŁASNA (nachylenie, spadek góry, bas). Presety „studyjne” to typowe ustawienia, nie pomiary konkretnych studiów | gotowe |
| **Automatyczna korekcja**: filtry parametryczne dopasowane metodą Levenberga-Marquardta; rezonanse cięte dokładnie, podbicia szerokie i ograniczone (domyślnie +4 dB), wąskie wcięcia nie są wypełniane, własny spadek basu głośnika nie jest podbijany, wąskie filtry tylko w zakresie modów; poziomy głośników, opóźnienia (wyrównanie czasu) i wspólny zapas, przez który żaden kanał nie przekracza 0 dB | gotowe |
| **Pomiar weryfikacyjny**: głośniki grają przez obliczoną korekcję; wynik obok przewidywania | gotowe |
| **Profile korekcji**: %APPDATA%\Mateo\Profile\*.mcorr; Standalone zapisuje, każda instancja (także w Cubase) wybiera profil w MONITORING; projekt pamięta nazwę profilu. Plik jest sprawdzany w całości; profil, który podbija któryś kanał o więcej niż +6 dB, jest odrzucany | gotowe |
| **Korekcja w łańcuchu MONITOR**: przełącznik, wybór profilu, A/B bez korekcji z wyrównaną głośnością, przejścia 10 ms, ogranicznik ochronny −0,2 dBFS; w MIX i przy eksporcie offline nieaktywna (bit w bit) | gotowe |
| Testy: **1772 sprawdzenia rdzenia + 303 sprawdzenia wtyczki**, wszystkie przechodzą | gotowe |

### M5.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| T20 przy pogłosie 0,35 s w każdej oktawie (12 odpowiedzi), 250 Hz–8 kHz | największy błąd 4,6% |
| T20 przy pogłosie 0,50 … 0,20 s zależnym od pasma | największy błąd 5,0% |
| szum 23 dB większy (−62 dB zamiast −85 dB) | T20 1 kHz różni się o mniej niż 6%; za dużo szumu: „niemierzalne” zamiast złej liczby |
| odbicie −8 dB po 3 ms i −20 dB po 22 ms | −8,0 dB po 3,0 ms; −20 dB, 7,55 m dłuższej drogi |
| mod 50 Hz +8 dB Q6, wcięcie 120 Hz −12 dB | wykryte: +7,5 dB Q 5,8; −11,5 dB |
| ton 1 kHz 84 dB SPL w analizie oktawowej | 84,0 dB |
| szum symulowanego mikrofonu w 9 oktawach | każde pasmo w granicach 1 dB od wartości obliczonej, NR 29 |
| dopasowanie filtrów do dwóch rezonansów | 2 filtry, błąd poniżej 0,001 dB |
| żądane podbicie 10 dB przy limicie 4 dB | najwyżej 3,6 dB |
| projekt korekcji: mod 50 Hz | ścięty o 6,3 dB, po korekcji 0,05 dB od celu |
| projekt korekcji: wcięcie (wygaszanie) 120 Hz −15 dB | podbite najwyżej o 1,9 dB (nie wypełniane) |
| głośnik P o 2 dB głośniejszy, subwoofer o 6 dB | P ściszony o 2 dB, SUB o 5,7 dB |
| korekcja w łańcuchu: EQ −6 dB + poziom −3 dB | 1 kHz −9,00 dB; opóźnienie 1 ms = 48 próbek |
| pełna skala +6 dB | ogranicznik: szczyt −0,20 dBFS |
| 300 bloków z przełączaniem, A/B i nowymi profilami | 0 alokacji w wątku audio |
| tryb MIX z włączoną korekcją | bit w bit jak bez profilu |
| symulowany pokój z pogłosem: pomiar → korekcja → weryfikacja (L / P), 35–450 Hz | odchyłka od celu 2,06 → 1,06 dB / 2,13 → 1,30 dB RMS; mod 50 Hz niżej o 7,7 / 7,0 dB; poziom L–P 0,07 dB |
| profil we wtyczce, sinus 50 Hz | −8,90 dB zmierzone = −8,90 dB z projektu |

### M5.2 Jak skorygować pomieszczenie

1. *POMIAR*: kalibracja i pomiar głośników, najlepiej w 3–5 pozycjach mikrofonu wokół miejsca odsłuchu.
2. *ANALIZA*: wpisz wymiary pokoju; w ciszy kliknij *ZMIERZ SZUM TŁA*.
3. *OCENA EBU / ITU*: zobacz, co poprawić akustyką i ustawieniem, zanim zrobisz korekcję (odbić, wcięć i pogłosu korekcja nie naprawi).
4. *KOREKCJA*: wybierz krzywą i zakres (zalecany: tylko bas 20–500 Hz), *OBLICZ KOREKCJĘ*, *POMIAR WERYFIKACYJNY*, *ZAPISZ PROFIL*.
5. Cubase: wtyczka w insercie Control Room w trybie MONITOR → *MONITORING* → profil i *KOREKCJA POMIESZCZENIA*.
   Przełącznik *A/B: BEZ KOREKCJI* porównuje z tą samą głośnością. Wspólny zapas (np. −3 dB) oddaj gałką odsłuchu.
6. SUB: korekcja kanału LFE działa, gdy szyna ma kanał LFE (monitor 3.1 lub większy); w insercie stereo kanały L i P.

---

## M4. Co nowego w wersji 3.2 — ACOUSTIC LAB

| Część | Stan |
|---|---|
| **ACOUSTIC LAB** w MASZYNIE POMIAROWEJ (do tej pory wyszarzone) | gotowe |
| **Mikrofon pomiarowy** na dowolnym wejściu karty (Sonarworks → preamp 48 V → A16 → ADAT → RayDAT). Mierniki na żywo: Z szybko / wolno, A, C, pasmo 1 kHz, szczyt wejścia; w dB SPL po kalibracji, w dBFS bez niej | gotowe |
| **Plik kalibracji mikrofonu**: Sonarworks TXT (do stereo plik 30°), miniDSP, REW, Dayton, CSV; przecinki dziesiętne, komentarze, „Sens Factor”. Błędny plik jest odrzucany z komunikatem, poprzedni zostaje | gotowe |
| **Kalibracja dB SPL, trzy metody**, każdy wynik pokazuje metodę i dokładność: kalibrator akustyczny 94/104/114 dB (±0,3 dB), miernik SPL + szum różowy z głośnika, ważenie A lub C (±1–2 dB), obliczona z toru: czułość mV/Pa, wzmocnienie preampu, poziom A16 w dBu (±1–3 dB). Bez kalibracji wyniki są względne. Ostrzeżenie: nie zmieniaj wzmocnienia preampu po kalibracji; czerwone ostrzeżenie, gdy zmieni się karta lub wejście mikrofonu | gotowe |
| **Głośniki**: L, P i SUB, każdy na wybranym wyjściu karty, pomiar kolejno wszystkich zaznaczonych. Sesja przechowuje dowolną listę głośników (gotowe pod więcej kanałów) | gotowe |
| **Pomiar**: sprawdzenie poziomu cichym szumem różowym, potem sweep 20 Hz–20 kHz (SUB: 15–300 Hz), 6 s. Wynik: charakterystyka w dB SPL z korekcją mikrofonu, faza, odpowiedź impulsowa, odległość i czas przelotu (z kablem pętli nagrywanym razem ze sweepem albo z ostatniego testu pętli), S/N, SPL przy 1 kHz z dokładnością, różnica odległości L–P | gotowe |
| **Kilka pozycji mikrofonu**: licznik pozycji, średnia energetyczna pozycji, wygładzanie 1/1–1/48 oktawy | gotowe |
| **Bezpieczeństwo**: start od −60 dBFS i wzrost 6 dB/s, limit poziomu sygnału testowego (domyślnie −20 dBFS, nigdy powyżej −6), zatrzymanie przy przesterowaniu mikrofonu lub SPL powyżej limitu + 3 dB, STOP i klawisz Esc z wyciszeniem w 10 ms, SUB dostaje szum do 200 Hz i sweep do 300 Hz, łagodny start i koniec sweepa, wtyczka milczy podczas pomiaru, szum wyłącza się po opuszczeniu strony | gotowe |
| **Zapis wyników**: %APPDATA%\Mateo\Pomiary\ostatnia sesja.json (kalibracja, plik mikrofonu, głośniki, pomiary) — dla korekcji w etapie M5. W DAW strona pokazuje zapisane wyniki tylko do odczytu | gotowe |
| Testy: **1080 sprawdzeń rdzenia + 226 sprawdzeń wtyczki**, wszystkie przechodzą | gotowe |

### M4.1 Pomiary (testy CI)

Symulowany pokój (tylko w testach): trzy głośniki o znanych charakterystykach, odległościach i odbiciach, mod pokoju
50 Hz, mikrofon z podbiciem +2 dB przy 10 kHz (to koryguje jego plik kalibracji), znane K = 124 dB.

| Test | Wynik |
|---|---|
| ważenie A i C wg IEC 61672 przy 44,1 / 48 / 96 kHz | do 2 kHz błąd ≤ 0,15 dB, 4–10 kHz ≤ 0,57 dB (w tolerancji klasy 1) |
| kalibrator 94 dB na symulowanym mikrofonie | K = 124,00 dB (prawda 124) |
| miernik SPL + szum różowy, ważenie C | K = 124,06 dB |
| odległość L / P (z kablem pętli) | 2,4005 / 2,4293 m (prawda 2,4010 / 2,4296) |
| druga pozycja mikrofonu, L | 2,5220 m (prawda 2,5225) |
| charakterystyka L i P względem prawdy, 40 Hz–15 kHz | największy błąd 0,18 dB |
| charakterystyka SUB, 22–200 Hz | największy błąd 0,44 dB |
| SPL przy 1 kHz, L | 78,33 dB (prawda 78,33) |
| znany układ w rdzeniu (opóźnienie, filtry, odbicie, mikrofon) | błąd ≤ 0,37 dB, odległość 2,4005 m |
| ktoś podkręca wzmacniacz o 30 dB w trakcie sweepa | stop: „Za głośno”, nic nie zapisane |
| wzmacniacz za głośno od początku | stop przy pierwszym cichym szumie: „Przesterowanie” |
| STOP w trakcie sweepa | liniowe wyciszenie 10 ms, potem cisza na wszystkich wyjściach |
| wyłączone wyjście głośnika / wejście mikrofonu | odmowa startu z nazwą kanału |
| bez kabla pętli | czas z ostatniego testu pętli |

### M4.2 Jak zmierzyć głośniki (Standalone)

1. *USTAWIENIA*: wybierz kartę, włącz wejście mikrofonu, wyjścia L / P / SUB i kanały kabla pętli (test pętli z M3).
2. *ACOUSTIC LAB*: wybierz wejście mikrofonu. Mierniki zaczną pokazywać poziom.
3. *WCZYTAJ PLIK MIKROFONU*: plik Sonarworks dla Twojego egzemplarza (do stereo plik 30°).
4. Kalibracja (jedna z trzech metod, opis kroków jest pod przyciskami).
5. Mikrofon w punkcie odsłuchu, na wysokości uszu. Zaznacz głośniki i ich wyjścia, kliknij *ZMIERZ ZAZNACZONE*.
6. Dla średniej: przesuń mikrofon o 10–30 cm, kliknij *+* przy *POZYCJA MIKROFONU* i zmierz jeszcze raz.

### M4.3 Kalibracja dB SPL

* **Kalibrator akustyczny**: najdokładniej (±0,3 dB). Kalibrator na kapsule, ton 1 kHz, pomiar 3 s w paśmie 1 kHz.
  Program odrzuca brak sygnału, przesterowanie i sygnał, który nie jest czystym tonem 1 kHz.
* **Miernik SPL + szum różowy**: miernik tuż obok mikrofonu, ważenie C (lub A) i wolny czas. Szum różowy z głośnika
  L lub P (−40…−15 dBFS, zawsze w limicie), wpisz odczyt, program uśredni 4 s mikrofonu tym samym ważeniem.
* **Obliczona z toru**: czułość mikrofonu, wzmocnienie preampu i poziom A16 przy 0 dBFS. Dokładność zależy
  od skali gałki preampu.

Kalibracja obowiązuje tylko dla tego wejścia i tej pozycji gałki preampu. Po każdej zmianie gałki kalibruj ponownie.

---

## M3. Co nowego w wersji 3.1

| Część | Stan |
|---|---|
| **USTAWIENIA** w MASZYNIE POMIAROWEJ (do tej pory wyszarzone) | gotowe |
| **Karta dźwiękowa po polsku** (Standalone): sterownik, urządzenie, częstotliwość, bufor, panel sterownika, reset, włączanie i wyłączanie pojedynczych kanałów wejść i wyjść (lista przewijana, np. dla RayDAT), podgląd opóźnień zgłaszanych przez sterownik, obciążenia CPU i przerw (dropouts) | gotowe |
| **Własne okno programu Standalone**: tytuł „M∞ Mateo Infinity Pro”, systemowy pasek okna, bez angielskiego paska „Options”; okno pamięta swoje położenie | gotowe |
| **WYCISZ WEJŚCIE** (Standalone): ochrona przed sprzężeniem mikrofon - głośniki; po starcie wejście jest wyciszone, wyłącz to w USTAWIENIACH, gdy chcesz słuchać wejść karty | gotowe |
| **Test pętli zwrotnej**: kabel z wolnego wyjścia A16 do wolnego wejścia A16. Sweep 20 Hz - 20 kHz, 3 s, poziom −40…−12 dBFS (nigdy powyżej −6). Wynik: opóźnienie w obiegu z dokładnością do ułamka próbki, porównanie z opóźnieniem zgłaszanym przez sterownik, wzmocnienie pętli, polaryzacja, szum wejścia, odstęp S/N, odpowiedź impulsowa. Wtyczka jest w tym czasie wyciszona. Wynik zapisuje się dla pomiarów akustycznych (M4) | gotowe |
| **Preferencje wspólne dla wszystkich instancji**: cel głośności na miernikach (EBU R128 −23, streaming −14 albo własny), próg ostrzeżenia True Peak | gotowe |
| **ASIO** w Standalone: opcja w GitHub Actions (patrz M3.3) | gotowe (do sprawdzenia na Twoim GitHubie) |
| Testy: **491 sprawdzeń rdzenia + 80 sprawdzeń wtyczki**, wszystkie przechodzą | gotowe |

Tryby **NAGRANIE / MIKS** (filtry o małym opóźnieniu kontra filtry FIR) przeniosłam do etapu **M6**, razem
z filtrami korekcji. Przed M6 nie byłoby czego nimi przełączać.

### M3.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| test pętli: opóźnienia 37 … 40 000 próbek, także ułamkowe, przy 44,1 / 48 / 96 kHz | największy błąd 0,073 próbki |
| wzmocnienie pętli −10 … +3 dB | największy błąd 0,005 dB |
| szum wejścia −80 dBFS, sweep −30 dBFS | szum −80,05 dBFS, S/N 46,8 dB |
| brak kabla / przesterowanie / urwane nagranie | czytelny komunikat zamiast liczby |
| test na karcie (symulator 16/16 kanałów, kabel 1000 próbek, −0,3 dB) | 1000,00 próbki, −0,30 dB |
| ten sam test przy 96 kHz (kabel 2400 próbek) | 2400,00 próbki |
| wyłączony kanał pętli | test odmawia startu i mówi, który kanał włączyć |
| wtyczka podczas testu | cisza na wyjściu |

### M3.2 Jak zrobić test pętli (Standalone)

1. Połącz kablem jedno wolne wyjście Ferrofish A16 z jednym wolnym wejściem A16 (nie wyjście monitorów!).
2. *MASZYNA POMIAROWA → USTAWIENIA*: wybierz kartę RME, a na listach kanałów włącz to wyjście i to wejście.
3. W polu *TEST PĘTLI ZWROTNEJ* wybierz te same kanały, zostaw −30 dBFS i kliknij *URUCHOM TEST PĘTLI*.
4. Po 3 s pojawi się opóźnienie w obiegu. Wynik zostaje zapisany i posłuży w etapie M4 do wyrównania pomiarów
   mikrofonem.

### M3.3 ASIO w Standalone

SDK ASIO Steinberga nie może leżeć w repozytorium. GitHub Actions może je pobrać przy każdej budowie z pakietu
MSYS2 `mingw-w64-ucrt-x86_64-asiosdk`, który rozpowszechnia SDK na licencji GPLv3:

1. W repozytorium: *Settings → Secrets and variables → Actions → Variables → New repository variable*.
2. Nazwa **MATEO_ASIO**, wartość **ON**.
3. Uruchom budowę ponownie (*Actions → Build M∞ Mateo Infinity Pro → Run workflow*).
4. W USTAWIENIACH pojawi się sterownik **ASIO** z kartą RME, a w okienku informacji „ASIO w tej kompilacji: TAK”.

Licencja GPLv3 wystarcza do użytku własnego. Jeśli kiedyś zechcesz rozpowszechniać program, trzeba
wybrać licencję SDK ASIO u Steinberga (nie jestem prawnikiem, to tylko orientacyjna uwaga). Lokalnie działa
też `cmake -DMATEO_ENABLE_ASIO=ON -DMATEO_ASIO_SDK_PATH=<folder SDK>`.

---

## M2. Co nowego w wersji 3.0

| Część | Stan |
|---|---|
| **Nowa nazwa i logo**: M∞ Mateo Infinity Pro, chromowane M nad niebieskim znakiem ∞ z falą dźwięku; to samo logo jest ikoną programu Standalone | gotowe |
| **Dwie maszyny**: przyciski ANALOG MACHINE i MASZYNA POMIAROWA; każdy otwiera tylko swoje strony. Strony kolejnych etapów (ACOUSTIC LAB · M4, HEADPHONE LAB · M7, ANALYZER LAB · M7, SPATIAL LAB · M9, USTAWIENIA · M3) są wyszarzone i się nie otwierają | gotowe |
| **Tryb instancji MIX / MONITOR**: osobny przełącznik w nagłówku, stan zawsze widoczny w okienku obok. Nowa instancja zawsze startuje w MIX. Tryb nie podlega automatyzacji i zapisuje się w projekcie | gotowe |
| **MIX**: działa ANALOG MACHINE i trafia do eksportu; wszystko, co służy tylko do odsłuchu, jest zablokowane. Wyjście jest **bit w bit takie jak w wersji 2.0** (sprawdzone testem) | gotowe |
| **MONITOR** (Control Room): działa maszyna pomiarowa, ANALOG MACHINE jest domyślnie pominięta. Przełącznik **ANALOG W ODSŁUCHU** ją włącza, a nagłówek mruga ostrzeżeniem „nie trafia do eksportu” | gotowe |
| **Eksport offline**: gdy Cubase renderuje offline, instancja w MONITOR przepuszcza sygnał bez żadnej obróbki odsłuchowej | gotowe |
| **Wielokanałowość**: mono, stereo i układy symetryczne do 9.1.6 (16 kanałów) z L i P. ANALOG MACHINE obrabia L/P, pozostałe kanały są opóźnione dokładnie o jej latencję | gotowe |
| **MONITORING**: tryb i ścieżka sygnału na żywo, 7 presetów „Jak zabrzmi gdzie indziej” (telefon, laptop, głośnik BT, telewizor, samochód, słuchawki douszne, kuchnia mono) z wykresem charakterystyki; mierniki BS.1770 / EBU R128 dla miksu i dla wyjścia: M, S, I, LRA, True Peak | gotowe |
| **REFERENCE MATCH**: wczytanie WAV/AIFF/FLAC/OGG/MP3, konwersja częstotliwości w tle, odsłuch wzorca wyrównany do LUFS miksu, płynne przejście 20 ms, pętla zaznaczana na przebiegu, synchronizacja z transportem DAW, korekta poziomu, porównanie głośności (I, LRA, TP), widma 1/6 oktawy i szerokości stereo | gotowe |
| Testy (stan na 3.0): **455 sprawdzeń rdzenia + 44 sprawdzenia wtyczki**, wszystkie przechodzą | gotowe |

Presety „Jak zabrzmi gdzie indziej” to **ogólne krzywe**, nie pomiary konkretnych modeli urządzeń.
Każdy jest wyrównany głośnością: szum różowy (korelacja L/P 0,5) ma przed i po presecie tę samą
głośność BS.1770.

### M2.1 Pomiary (testy CI)

| Test | Wynik |
|---|---|
| filtr K przy 48 kHz vs tabela ITU-R BS.1770 | zgodny do 1e-6 |
| EBU Tech 3341: sinus 1 kHz −23 dBFS stereo (44,1 / 48 / 96 kHz) | −22,99 / −22,99 / −23,01 LUFS (M, S i I w ±0,1) |
| EBU Tech 3341: bramkowanie, przypadki 3, 4, 5 | −23,01 / −23,01 / −22,98 LUFS |
| EBU Tech 3342: LRA, przypadki 1–4 (10 / 5 / 20 / 15 LU) | 10 / 5 / 20 / 15 LU |
| True Peak: sinusy 1–15 kHz przy 44,1 / 48 / 96 kHz, szczyt między próbkami | błąd od −0,17 do +0,001 dB (norma: −0,4 / +0,2) |
| presety „Jak zabrzmi” — zmiana głośności szumu różowego | od −0,004 do −0,033 LU (dopuszczalne ±0,2) |
| konwersja 44,1 → 48 kHz | THD+N −107,9 dB |
| MIX przez wtyczkę vs ANALOG MACHINE sama | 0 różnych próbek |
| MIX w wersji 3.0 vs nagranie z wersji 2.0 (ta sama sesja) | 0 różnych próbek (sprawdzone na Linuksie) |
| Reference Match: wzorzec ok. 6 dB głośniejszy od miksu | słyszany −6,81 LUFS przy miksie −6,83 LUFS |
| przełączanie miks/wzorzec, analogu i presetów | największy skok próbki 0,041 (sinus 100 Hz bez przełączania: 0,0065) |
| alokacje pamięci w wątku audio | 0 w 400 blokach |
| 16 kanałów: analog + preset + mierniki | ok. 50% jednego rdzenia (maszyna testowa) |

### M2.2 Jak używać w Cubase 15 Pro

1. **Na szynie miksu** (lub ścieżce) wstaw wtyczkę jak dotąd. Zostaje w trybie **MIX**: brzmienie
   ANALOG MACHINE trafia do eksportu.
2. **W Control Room**: *Studio → Audio Connections → Control Room*, dodaj monitor, potem
   w MixConsole w sekcji Control Room wstaw drugą instancję w **inserty monitora** i przełącz ją na
   **MONITOR**. Inserty monitora działają za tłumikiem Control Room i nie trafiają do eksportu.
3. W MASZYNIE POMIAROWEJ tej drugiej instancji wybierasz presety „Jak zabrzmi gdzie indziej”
   i porównujesz miks z wzorcem (REFERENCE MATCH).
4. Monitor 2.1 nie jest w Cubase dostępny; gdy dojdzie subwoofer (etap M6), użyj monitora 3.1 lub
   większego albo programu Standalone.

### M2.3 Aktualizacja z wersji 2.0

1. Usuń z `C:\Program Files\Common Files\VST3\` stary folder **Mateo Engineering Studio Pro.vst3**
   (nowy ma ten sam identyfikator, więc oba naraz to konflikt).
2. Skopiuj nowy **Mateo Infinity Pro.vst3** i zrób *Rescan* w VST Plug-in Manager.
3. W liście wtyczek Cubase nazwa to **Mateo Infinity Pro** (bez znaku ∞, który pokazuje się w oknie
   wtyczki). Stare projekty otwierają się z nią same.
4. Standalone (**Mateo Infinity Pro.exe**) raz zapyta o urządzenie audio, bo zmieniła się nazwa programu.
   Kartę wybierasz w *MASZYNA POMIAROWA → USTAWIENIA*. ASIO: patrz M3.3.

---

## 000. Etap 5 (wersja 2.0) — rozbudowane laboratorium i wygląd sprzętu

| Część | Stan |
|---|---|
| **Wygląd jak prawdziwy sprzęt**: pokrętła 3D liczone piksel po pikselu (oświetlenie studyjne, odbicia, toczone aluminium z anizotropowym połyskiem, radełkowanie, bakelitowe gałki z kołnierzem, czarne szkło ze świecącym wskaźnikiem, anodowane gałki z kolorową nasadką), cień kontaktowy, wieniec diod LED wokół każdego pokrętła | gotowe |
| **Mierniki w głębi pod szkłem**: VU z obudową, wnęką, papierową tarczą, podświetleniem żarówkami, cieniem wskazówki, osłoną osi ze śrubą zera i odbiciami szkła; balistyka mechaniczna drugiego rzędu (99% w 300 ms, ~1% przerzutu); tak samo miernik redukcji kompresora i woltomierz zasilacza; nowe drabinki LED wejścia/wyjścia z pamięcią szczytu i lampkami przesterowania | gotowe |
| **Panele**: tekstury szczotkowanego aluminium, malowanej stali i orzecha generowane proceduralnie, fazowane krawędzie, śruby krzyżakowe, grawerowane napisy, emaliowany znaczek M, okna wyświetlaczy z ramką i ciemnym szkłem, przyciski-klawisze podświetlane diodą, chromowane przełączniki dźwigienkowe w nakrętce, wyświetlacze LCD/VFD w listach, suwaki studyjne | gotowe |
| **Podobwody i parametry** w parserze SPICE: `.subckt`/`.ends` z parametrami (`PARAMS:`), zagnieżdżanie, `.param`, wyrażenia `{...}` (+ − × ÷, nawiasy, sqrt/exp/log10/abs) | gotowe |
| **Biblioteka modeli producentów** (34 części, dołączane automatycznie po nazwie): diody 1N4148, 1N914, 1N4001, 1N34A (german), BAT41, LED; tranzystory 2N3904, 2N2222A, BC549C, BC109C, 2N5088, 2N3906, BC559C, AC128 (german); JFET 2N5457, 2N5458, J201, 2SK30A, MPF102; MOSFET 2N7000, BS170, IRF510; lampy 6SN7, 6922, 12BH7, 5751, 12AY7; op-ampy TL072, NE5532, NE5534, LM741, RC4558, OPA2134, LM358 (piny jak u producentów: IN+ IN− V+ V− OUT) | gotowe |
| **Zakładka SCHEMAT**: graficzny edytor (17 narzędzi: elementy, przewód, masa, wyjście), obrót, przesuwanie, usuwanie, zasady połączeń jak w programach EDA (końce i piny łączą się, odgałęzienie T łączy, samo skrzyżowanie nie), 5 przykładów; **.OP** wypisuje napięcia węzłów na schemacie i **animuje przepływ prądu** (kierunek i natężenie z rozwiązanego punktu pracy), **.AC** charakterystyka i faza, **.TRAN** oscyloskop napięcia i **sondy prądu** (amperomierz 0 V w szeregu z wybranym elementem); schemat → CIRCUIT LAB i → audio w MATRYCY | gotowe |
| **Zakładka WARSZTAT — Projektant komponentów**: element z biblioteki, suwaki parametrów modelu (IS, N, RS, β, VAF, VTO, BETA, λ, μ, KG1, GBW, slew rate…), charakterystyki na żywo (I-U diody, Ic(Uce), Id(Uds), Ia(Ua), Aol(f) i pasmo mocy), zapis własnej części do biblioteki użytkownika (zapisywanej w projekcie, dostępnej w netlistach i na schemacie) | gotowe |
| **Laboratorium usterek**: wyschnięty elektrolit, upływ kondensatora, stary kondensator foliowy, dryf rezystora węglowego, przerwa, zimny lut, zużyta lampa (emisja), zmęczony tranzystor (β), przebita dioda — z regulowanym stopniem zużycia, porównanie .AC sprawny/uszkodzony i **tłumaczenie uszkodzonego układu na audio** | gotowe |
| **Pasożyty PCB**: pojemność węzłów do masy, pojemność między padami, indukcyjność i rezystancja ścieżek zasilania | gotowe |
| **Optymalizator wartości**: wybierasz elementy (z zakresami) i cele — wzmocnienie przy częstotliwości, napięcie DC węzła, dolna/górna częstotliwość graniczna — Nelder-Mead na symulacjach, potem zaokrąglenie do szeregu E12/E24/E96 z przeszukaniem sąsiednich wartości; ZASTOSUJ przenosi wartości do CIRCUIT LAB i na SCHEMAT | gotowe |
| **Zakładka KALIBRACJA — uczenie się prawdziwego urządzenia**: wtyczka zapisuje sygnał testowy WAV (chirp synchronizacji, sweep 20 Hz–20 kHz, 1 kHz na 7 poziomach, 100 Hz na 2 poziomach, cisza); nagranie z urządzenia jest wyrównywane korelacją (latencja, odwrócona faza), mierzone (charakterystyka, wzmocnienie vs poziom, H2/H3/THD, nasycenie basu, szum) i dopasowywane: optymalizator szuka WYSTEROWANIA, HARMONICZNYCH, OBCIĄŻENIA, TRANSFORMATORA, SPADKU ZASILANIA i trymu wyjścia, aż wtyczka daje te same pomiary | gotowe |
| **Identyfikacja obwodu**: nagranie porównywane z każdym modelem (przy kilku wysterowaniach), ranking podobieństwa, UŻYJ NAJLEPSZEGO MODELU | gotowe |
| **Benchmark silnika**: % rdzenia CPU dla stereo przy nadpróbkowaniu x1/x2/x4/x8 dla każdego modelu, pełnego toru z EQ i kompresorem oraz matrycy | gotowe |
| **Naprawiony stopień tranzystorowy w skrajnych ustawieniach** (znane ograniczenie z Etapu 4): przyczyną był predyktor liniowy w Newtonie, który przy ostrych uderzeniach przeskakiwał na inną gałąź rozwiązania; teraz Newton startuje z poprzedniego rozwiązania, ograniczenie kroku złącza jak w SPICE (tylko kierunek przewodzenia, powyżej napięcia krytycznego) i cofanie kroku, gdy błąd rośnie | gotowe |
| Testy: **388 sprawdzeń** (było 299), wszystkie przechodzą | gotowe |

### 000.1 Pomiary Etapu 5 (testy CI)

| Test | Wynik |
|---|---|
| podobwód z parametrem `{rtop*3}`, zagnieżdżone podobwody | 7,500 V / 3,333 V (dokładnie jak z teorii) |
| 2N3904 wtórnik — Ube; TL072 bufor; 1N4148 przy ~0,07 mA | 0,653 V; 2,000 V; 0,474 V |
| 6SN7 z biblioteki — prąd anody; model użytkownika (β = 50, VAF = 50 V) | 3,07 mA; β zmierzone 58,3 vs 58,95 z efektu Early'ego |
| 5 przykładowych schematów | 0 ostrzeżeń; klasa A: kolektor 5,41 V, 46,8 dB; 12AX7: anoda 170 V, 35,0 dB; TL072: 20,00 dB |
| amperomierze we wszystkich elementach | Ic 1,4025 mA, IRE 1,4057 mA (Kirchhoff), V(out) bez zmian |
| wyschnięty kondensator katodowy 12AX7 / zużyta lampa / zmęczony tranzystor | −2,5 dB przy 40 Hz / −2,3 dB / kolektor +0,30 V |
| pasożyty PCB, węzeł 1 MΩ | 20 kHz: −0,83 → −2,31 dB, 100 Hz bez zmian |
| optymalizator: RC na fg = 3,4 kHz | C = 4,665 nF → E12: 4,7 nF (fg 3375 Hz); RC kolektora na 6 V: 4,3 kΩ (5,97 V); razem 42 symulacje |
| kalibracja: nagranie z latencją 3217 próbek, −6 dB, odwróconą fazą i szumem | opóźnienie 3217 próbek dokładnie, wzmocnienie −6,02 dB, charakterystyka ±0,00005 dB |
| uczenie: ukryte urządzenie (lampa AX7, wysterowanie 78%, harmoniczne 70%, +4 dB) | znalezione 77% / 74% / +4,0 dB; błąd 44,7 → 0,16; THD przy −4 dBFS 40,2% vs 38,8% |
| identyfikacja: EF86, żelazo vintage, tranzystor dyskretny | wszystkie rozpoznane, drugi kandydat 30–50% |
| tranzystor: WYSTEROWANIE 100%, uderzenia ~0 dBFS, HARMONICZNE 70–100% | korelacja L/P ≥ 0,996 (w Etapie 4 od −0,3 do 0,8), poziom L/P ≤ 0,18 dB, bliźniaki z różnicą wejścia 1e-9: korelacja 1,000 |

### 000.2 Jak nauczyć wtyczkę prawdziwego urządzenia

1. KALIBRACJA → **ZAPISZ SYGNAŁ TESTOWY** (plik WAV w częstotliwości projektu).
2. Odtwórz plik przez urządzenie (preamp, kompresor wyłączony, bez innych efektów) i nagraj wyjście w tej samej
   częstotliwości próbkowania, bez normalizacji. Opóźnienie interfejsu i odwrócona faza nie przeszkadzają.
3. **WCZYTAJ NAGRANIE** → **ROZPOZNAJ OBWÓD** → **UŻYJ NAJLEPSZEGO MODELU** → **UCZ SIĘ URZĄDZENIA** (ok. 40–60 s)
   → **ZASTOSUJ DO WTYCZKI**. Wykresy pokazują urządzenie, wtyczkę przed i po uczeniu.

Bez sprzętu pod ręką: **NAGRANIE DEMONSTRACYJNE** tworzy nagranie ukrytego urządzenia, na którym widać, czy uczenie
znajduje jego ustawienia. Uczenie dopasowuje pokrętła istniejących modeli — to dopasowanie pomiarów (optymalizacja),
a nie sieć neuronowa i nie kopia konkretnego urządzenia komercyjnego.

---

## 00. Co nowego w Etapie 4 — Analog DNA i przestrzenność

| Część | Stan |
|---|---|
| **Analog DNA** (zakładka DNA): sześć genów — CIEPŁO, NASYCENIE, PRZESTRZEŃ, WIEK, STABILNOŚĆ, TRANSJENTY — generator zamienia je na wartości 16 parametrów obwodu i środowiska + numer egzemplarza (opcjonalnie rodzina układu: lampa, żelazo, tranzystor, scalak, pentoda) | gotowe |
| **Pełna lista zmian** przed zastosowaniem: parametr, było, będzie, zmiana i gen, który ją spowodował; kliknięcie wiersza blokuje parametr | gotowe |
| **Mutacja** (losowy rozrzut z ziarna, 0–100%), **KRZYŻUJ A × B** (każdy parametr dziedziczony z migawki A albo B, struktura toru z jednego rodzica) | gotowe |
| **Kod DNA** (np. `DNA-3232-3232-3232-0019-0001-67`): geny, rodzina, mutacja, ziarno i suma kontrolna — wklej kod, a dostaniesz dokładnie to samo brzmienie | gotowe |
| **Odcisk DNA**: pomiar sześciu genów na działającym obwodzie (harmoniczne parzyste/nieparzyste i nachylenie, THD, sygnał różnicowy dla wejścia mono, szum, różnica dwóch odtworzeń, zmiana współczynnika szczytu uderzeń) — radar cel vs pomiar | gotowe |
| **Silnik realizmu stereo** (pokrętło REALIZM STEREO): różnice biegunów HF między kanałami, różnica wysterowania kanałów (jeden nasyca się wcześniej, poziom wyrównany), **sprzężenie cieplne kanałów** | gotowe |
| **Zakładka PRZESTRZEŃ**: obraz stereo w trzech pasmach (bas / środek / góra) — korelacja, sygnał różnicowy, suma mono — wejście vs wyjście; wektoroskop | gotowe |
| **Panel transjentów**: wykrywanie uderzeń, obwiednia wejścia i wyjścia ostatniego uderzenia (43 ms), współczynnik szczytu, czas narastania, średnia zmiana | gotowe |
| Naprawione błędy stopnia tranzystorowego z Etapu 1: przy przeciążeniu +24 dBFS model liczył fizycznie niemożliwy prąd i temperatura „uciekała” (do ~10²⁴ K) — teraz prąd, kondensator wyjściowy i ciepło są ograniczone do możliwości obwodu (powrót BRYTYJSKIEGO po przeciążeniu: 1000 ms → 30 ms); przy mocnym wysterowaniu i wysokich HARMONICZNYCH całkowicie zwarty emiter dawał za duże wzmocnienie i kanały L/P rozjeżdżały się na głośnych uderzeniach — rezystor emitera ma teraz minimum 150 Ω (korelacja L/P 1,000 w teście) | gotowe |
| Testy: **299 sprawdzeń** (było 257), wszystkie przechodzą | gotowe |

> Ograniczenie z Etapu 4 (rozjeżdżanie się kanałów tranzystora w skrajnych ustawieniach) zostało
> naprawione w Etapie 5 — patrz tabela Etapu 5.

### 00.1 Jak działa generator DNA

Każdy parametr ma w tabeli zakres, wartość neutralną (wszystkie geny = 50) i wagi genów (np.
NASYCENIE podnosi wysterowanie, harmoniczne i obciążenie; TRANSJENTY usztywnia zasilacz i przyspiesza
powrót polaryzacji; WIEK podnosi starzenie, szum, dryft i rozrzut; STABILNOŚĆ działa przeciwnie).
Wartość = neutralna + suma wkładów genów + mutacja (rozkład normalny z ziarna). Na liście przy każdej
zmianie jest gen o największym wkładzie (albo MUTACJA). Wszystko jest deterministyczne: te same geny,
rodzina, mutacja i ziarno dają co do bitu te same ustawienia — stąd kod DNA.

**Odcisk** to pomiar brzmienia, nie ustawień: te same geny na różnych układach dają różne odciski.
Pomiar (kilka sekund, w tle) jest dostępny przyciskiem ZMIERZ DNA BRZMIENIA.

### 00.2 Realizm stereo i transjenty — pomiary (testy CI)

| Test | Wynik |
|---|---|
| REALIZM 0 %, wejście mono, parowanie elementów | L i P identyczne co do bitu |
| REALIZM 100 %: różnica fazy L/P | 0,53° przy 1 kHz, 4,9° przy 10 kHz (różnica poziomu < 0,001 dB) |
| REALIZM 100 %: różnica nasycenia przy −6 dBFS | 1,2% szczytu; suma mono, bypass bit w bit i determinizm zachowane |
| sprzężenie cieplne: lewy kanał wysterowany, prawy cichy (12AU7, 16 s) | cichy kanał +30,1 K bez sprzężenia, **+38,2 K** przy realizmie 100% |
| transjenty: 8 uderzeń w czystym torze | 8 wykrytych, zmiana współczynnika szczytu −0,04 dB |
| przesterowana 12AX7 / kompresor FET z atakiem 0,5 ms | −3,4 dB (zaokrąglenie) / +13,3 dB (podkreślenie uderzenia) |
| śpiewana samogłoska 3 s (bez uderzeń) | 1 fałszywe wykrycie (start dźwięku) |
| odcisk DNA: NASYCENIE dla wysterowania 20% / 85% | 74 / 100 |
| odcisk DNA: PRZESTRZEŃ płaski / szeroki układ | 8 / 92 |

## 0. Co nowego w Etapie 3 — Analog Matrix i własne konstrukcje

| Część | Stan |
|---|---|
| **Tryb MATRYCA ANALOGOWA** (nowy, trzeci tryb): 8 wolnych miejsc, w każdym dowolne urządzenie (3 transformatory, 2 triody, pentoda EF86, 2 tranzystory, 4 op-ampy, 2 korektory, 4 kompresory, **układ z CIRCUIT LAB**), w dowolnej kolejności | gotowe |
| **Prawdziwa interakcja impedancji**: każde urządzenie jest obciążane impedancją wejściową następnego i zasilane z impedancji wyjściowej poprzedniego (transformator przenosi obciążenie przez przekładnię) | gotowe |
| **Dwa tory równoległe**: tor A (miejsca 1-4) ‖ tor B (5-8) z jednego punktu podziału, suma na wzmacniaczu operacyjnym, UDZIAŁ TORU B; pusty tor = czysty sygnał (saturacja / kompresja równoległa) | gotowe |
| Każde miejsce: PRZEKAŹNIK (wyjmuje urządzenie z obwodu) i WYSTEROWANIE (−24…+24 dB w urządzenie, poziom za nim wraca) | gotowe |
| **Zapisywanie torów**: biblioteka 10 torów fabrycznych + własne pliki `.mtor` (Dokumenty/Mateo Engineering Studio Pro/Tory), KOPIUJ OBECNY TOR (z trybu pojedynczego / pełnego toru) | gotowe |
| **Tłumacz netlisty na audio (Circuit-to-Audio)**: dowolna netlista z CIRCUIT LAB staje się urządzeniem audio czasu rzeczywistego, które można wstawić w matrycę | gotowe |
| Zakładka MATRYCA: okablowanie na żywo, dla każdego połączenia Zwy / obciążenie, stosunek mostkowania i kolorowa ocena (mostkowanie / lekko / mocno obciążony / klasyczne 600 Ω), aktywność, czas DSP | gotowe |
| 6 nowych presetów „Matryca”, nazwy parametrów matrycy po polsku w automatyce Cubase | gotowe |
| Testy: **257 sprawdzeń** (było 211), wszystkie przechodzą | gotowe |

### 0.1 Jak działa interakcja impedancji

Silnik liczy dwa przejścia przez matrycę: od wyjścia do wejścia — jakie obciążenie widzi każde
urządzenie (impedancja wejściowa następnego; za transformatorem obciążenie / przekładnia²), oraz od
wejścia do wyjścia — z jakiej impedancji jest zasilane (impedancja wyjściowa poprzedniego). Te
wartości trafiają do modeli obwodów: rezystancja obciążenia anody lampy i kolektora tranzystora,
obciążenie op-ampa (prąd wyjściowy), rezystancja źródła transformatora (nasycenie i bas), rezystor
siatki lampy (biegun Millera). Poziom jest wyrównywany jak w każdym stopniu, więc zmienia się
**charakter**, a nie głośność. Zmierzone (testy CI):

| Połączenie | Wynik |
|---|---|
| 12AX7 obciążona buforem FET (1 MΩ) / wejściem korektora pasywnego (600 Ω) | THD 3,0% / **11,7%** przy −8 dBFS |
| transformator stalowy zasilany z op-ampa (47 Ω) / prosto z anody 12AX7 (38 kΩ) | 20 Hz: −1,2 dB / **−25,9 dB**, 15 kHz: 0,0 dB / **−7,1 dB** |
| impedancje odczytane z silnika | Zwy 12AX7 = 37,7 kΩ, obciążenie lampy przez nikiel 1:2 z op-ampem za nim = 2,43 kΩ, Zwy op-ampa = 47 Ω |
| tory równoległe (lampa ‖ czysty) | THD 10,1% (tylko A) → 4,9% (50%) → 0,003% (tylko B), czysty tor −0,0006 dB |
| 8 urządzeń szeregowo i 2 tory równolegle przy +24 dBFS | stabilne, bypass i MIKS 0% bit w bit, deterministyczne |

Wniosek jak w prawdziwym studiu: wyjście lampy (dziesiątki kΩ) wpięte prosto w transformator 600 Ω
traci bas i górę — między nimi wstaw bufor (NOWOCZESNY OP-AMP ma wejście FET 1 MΩ). Urządzenia
z transformatorem wyjściowym (korektor pasywny, opto, vari-mu) mają 600 Ω — połączenie 600 Ω → 600 Ω
oznaczone jest na niebiesko jako klasyczne dopasowanie.

### 0.2 Tłumacz netlisty na audio (Circuit-to-Audio)

W CIRCUIT LAB napisz albo wczytaj układ i naciśnij **TŁUMACZ NA AUDIO**. W tle (bez przerywania
dźwięku) netlista jest kompilowana: punkt pracy, analiza AC (wzmocnienie, impedancja wejściowa
i wyjściowa przy 1 kHz), bufory solvera — 16 instancji (8 miejsc × 2 kanały). Urządzenie
„Układ z Circuit Lab” pojawia się w pierwszym wolnym miejscu MATRYCY. Zasady:

* wejście audio = źródło `VIN` (albo pierwsze źródło SIN/AC), wyjście = pierwsze `.probe V(węzeł)`,
* opcjonalnie: `.audio in=VIN out=V(out) norm=on|off` (norm = wyrównanie poziomu),
* źródła zasilania DC idą za siecią zasilania wtyczki (spadki, tętnienia, napięcie sieci),
* w matrycy impedancja wyjściowa poprzedniego urządzenia jest wpinana szeregowo z `VIN`,
  a impedancja wejściowa następnego obciąża węzeł wyjściowy,
* netlista jest zapisywana w projekcie Cubase i w plikach torów `.mtor`.

W czasie rzeczywistym każda (nadpróbkowana) próbka to jeden krok tego samego solvera MNA co
`.TRAN` (trapezy, Newton z ograniczaniem złączy, predyktor ekstrapolacyjny), bez żadnej alokacji
pamięci w wątku audio; nowa netlista jest przekazywana do wątku audio bez blokad. Zgodność
(testy CI): filtr RC 1 kHz — 2,97 dB różnicy 100 Hz / 1 kHz (teoria 2,99); ogranicznik diodowy —
maks. różnica do `.TRAN` 0,9% szczytu; stopień 12AX7 — wzmocnienie 34,369 dB w czasie rzeczywistym
wobec 34,369 dB z `.AC`. Koszt: ok. 0,8–1 µs na krok dla układu z 10–11 niewiadomymi (stopień
lampowy ok. 17% rdzenia przy x2 stereo) — dla netlist zalecane nadpróbkowanie x2.

> Układ lampowy w netliście jest prawdziwym układem: +12 dBu na siatce 12AX7 to mocny przester.
> Do łagodnej pracy użyj WYSTEROWANIA miejsca (np. −20 dB) albo dzielnika na wejściu netlisty.

## 1. Co nowego w Etapie 2

| Część | Stan |
|---|---|
| **Cały interfejs po polsku** — zakładki, menu, pokrętła, opisy modeli, presety, raport LAB, CIRCUIT LAB, komunikaty solvera i **nazwy parametrów widoczne w Cubase** (automatyka) | gotowe |
| **Korektor pasywny LC** — sieć RLC rozwiązywana w czasie rzeczywistym (cewki z nasyceniem rdzenia) + lampowy stopień wyrównujący 12AU7 | gotowe |
| **Korektor konsolowy** — filtry aktywne na dwóch op-ampach konsolowych, HPF, półki, dwa dzwony z proporcjonalnym Q | gotowe |
| **Kompresory**: VCA (ogniwo wykładnicze), optyczny (panel EL + fotorezystor z pamięcią), FET (JFET jako rezystor sterowany), Vari-Mu (lampy remote-cutoff) | gotowe |
| Kolejność w torze: korektor → kompresor albo kompresor → korektor; połączenie stereo; kompresja równoległa | gotowe |
| **Pentoda EF86** (siatka ekranowa z uginaniem) — w silniku audio, w CIRCUIT LAB i jako nowy model PREAMP PENTODOWY EF86 | gotowe |
| **Sieć zasilania wielogałęziowa**: wysokie napięcie lamp (niestabilizowane), szyna klasy A, stabilizowana szyna op-ampów, wspólny transformator sieciowy, napięcie sieci ±10% | gotowe |
| **Pętla masy** (przydźwięk 50/60 Hz + harmoniczne + impulsy prostownika zależne od obciążenia) | gotowe |
| **Przesłuch audio między ścieżkami** na wspólnej magistrali zasilania | gotowe |
| Nowa zakładka **TOR**: schemat toru na żywo, panel korektora z charakterystyką obwodu, kompresor ze wskaźnikiem redukcji i historią, sieć zasilania z woltomierzami szyn | gotowe |
| LAB: krzywa kompresji, autoskala charakterystyki dla korektorów; CIRCUIT LAB: przykłady EF86 i MOSFET | gotowe |
| Testy: **211 sprawdzeń** (było 165), wszystkie przechodzą | gotowe |

Zgodność: identyfikatory parametrów z Etapu 1 nie zmieniły się, więc projekty Cubase z Etapu 1 otwierają
się poprawnie (zmieniły się tylko wyświetlane nazwy — teraz po polsku).

## 1a. Co jest z Etapu 1

| Część | Stan |
|---|---|
| Solver obwodów (MNA + Newton-Raphson, .OP / .TRAN / .AC, Monte Carlo) | gotowe, 14 testów porównanych z wynikami analitycznymi |
| Biblioteka komponentów (R, C z ESR / upływem / absorpcją dielektryczną, L z rezystancją uzwojenia, K, V, I, dioda, BJT NPN/PNP, JFET, MOSFET, triody 12AX7/12AU7/12AT7, op-amp z prawdziwymi szynami zasilania) | gotowe |
| Import / eksport SPICE | gotowe (`.subckt`, `.param` i biblioteka producentów od Etapu 5) |
| Silnik audio: lampa, tranzystor, op-amp, transformator z histerezą, impedancje wejścia/wyjścia | gotowe |
| Zasilacz (spadki, tętnienia, filtracja, regulator, powrót), wspólna magistrala między instancjami | gotowe |
| Termika, szumy (termiczny, 1/f, śrutowy zależny od prądu, przydźwięk), tolerancje, starzenie, dryft | gotowe |
| Analog Depth Engine (bez pogłosu i poszerzania) | gotowe |
| Oversampling x1…x32, latencja raportowana co do próbki, bypass bit-exact | gotowe |
| GUI: 5 motywów, kolor podświetlenia każdego urządzenia osobno, mierniki na żywym sygnale | gotowe |
| LAB (pomiary), CIRCUIT LAB (symulator), ENVIRONMENT (diagnostyka) | gotowe |
| System testów (uruchamiany w GitHub Actions przy każdym buildzie) | gotowe |

---

## 2. Budowanie przez GitHub (tak jak pozostałe wtyczki Mateo)

1. Wrzuć całą zawartość tego folderu do repozytorium (razem z ukrytym folderem `.github`),
   zastępując stare pliki.
2. GitHub sam uruchomi **Actions → Build M∞ Mateo Infinity Pro**.
   Workflow pobiera JUCE 8.0.9 oraz libmysofa 1.3.5 (BSD-3-Clause) i zlib 1.3.1 (do plików SOFA), kompiluje, **uruchamia testy rdzenia i testy wtyczki** i dopiero potem pakuje wtyczkę.
3. Po zakończeniu pobierz artefakt **Mateo-Infinity-Pro-Windows-x64** (VST3, .exe, README).
4. Folder `Mateo Infinity Pro.vst3` skopiuj do `C:\Program Files\Common Files\VST3\` (najpierw usuń stary
   `Mateo Engineering Studio Pro.vst3`, patrz M2.3).
5. W Cubase 15: *Studio → VST Plug-in Manager → Rescan*.

Wersja `Mateo Infinity Pro.exe` (Standalone) uruchamia się bez DAW.

Lokalnie: `cmake -B build -A x64` i `cmake --build build --config Release`.

libmysofa (licencja BSD-3-Clause, © Christian Hoene i współautorzy) i zlib (licencja zlib, © Jean-loup Gailly
i Mark Adler) są kompilowane z kodu źródłowego do wtyczki; obie licencje wymagają zachowania informacji
o prawach autorskich przy rozpowszechnianiu. Żaden zestaw HRTF nie jest dołączony — plik SOFA wczytujesz sam.
Bez plików SOFA: `-DMATEO_WITH_SOFA=OFF` (zostaje model głowy).

---

## 3. Architektura

```
ANALOG 3D ENGINE
├── ANALOG LABORATORY          Source/Core/Circuit
│   ├── Circuit.cpp            MNA, Newton-Raphson z ograniczaniem złączy (pnjlim),
│   │                          gmin- i source-stepping, całkowanie trapezowe / Euler
│   ├── Devices.h              biblioteka komponentów (stemplowanie macierzy, analiza AC)
│   ├── DeviceModels.h         równania elementów WSPÓLNE dla laboratorium i silnika audio
│   └── SpiceParser.cpp        import netlist SPICE
├── REAL-TIME AUDIO ENGINE     Source/Core/Engine
│   ├── Stages.h               stopnie obwodów rozwiązywane w każdej próbce (lampa, pentoda, BJT, op-amp, transformator)
│   ├── LinearCircuitRT.h      solver nodalny sieci R/L/C w czasie rzeczywistym (korektor pasywny)
│   ├── EqStages.h             korektor pasywny LC i konsolowy
│   ├── CompStages.h           kompresory VCA / opto / FET / vari-mu
│   ├── NetlistStage.h         tłumacz netlisty na urządzenie audio (Circuit-to-Audio)
│   ├── Environment.h          sieć zasilania (3 szyny + transformator sieciowy), magistrala, termika, dryft
│   ├── DepthEngine.h          Analog Depth Engine
│   ├── AnalogEngine.cpp       jedno środowisko: sygnał → prądy → zasilanie → punkty pracy
│   └── Measurement.cpp        laboratorium pomiarowe (LAB + testy CI)
├── DSP                        Source/Core/DSP: oversampling, filtry TPT, FFT
└── PLUGIN / GUI               Source/Plugin (JUCE)
```

Dwa solvery, dokładnie tak jak zakładałeś: **dokładny solver laboratoryjny** (dowolny netlist,
macierz pełna) i **zoptymalizowany solver audio** (stopnie o 1–3 niewiadomych, predyktor
ekstrapolacyjny, 1–3 iteracje Newtona na próbkę). Oba liczą z tych samych funkcji
`evalTriode`, `evalBjt`, `evalJfet`, `JilesAtherton`.

### 3.1 Spójny model środowiska (Analog Environment Engine)

Nie ma tu sześciu niezależnych efektów. Pętla wygląda tak:

1. sygnał (w woltach, wg kalibracji 0 dBFS = +18 dBu) wchodzi do obwodu,
2. każdy stopień pobiera z zasilacza prąd wynikający z jego aktualnego stanu,
3. zasilacz (rezystancja uzwojenia, kondensator rezerwuarowy, filtr RC, regulator) liczy napięcie szyny,
4. napięcie szyny (po lokalnym odsprzężeniu każdego stopnia) zmienia punkty pracy: napięcie anodowe
   lampy, polaryzację tranzystora, zakres wyjściowy op-ampa,
5. moc tracona w elementach grzeje złącza (model termiczny) → zmienia się Is(T) i Vt tranzystora,
6. to zmienia nasycenie, odpowiedź fazową (pojemności złączowe zależne od napięcia, efekt Millera
   zależny od chwilowego wzmocnienia) i szum (szum śrutowy zależy od chwilowego prądu).

Zasilacz jest **projektowany pod obciążenie spoczynkowe** (jak robi to konstruktor): POWER SAG
ustawia zaprojektowany spadek napięcia (2–25%) i tętnienia (0,4–4%), a rezystancje i pojemności
wynikają z prądu, który układ naprawdę pobiera.

### 3.2 Modele stopni

| Stopień | Model fizyczny |
|---|---|
| **Lampa 12AX7 / 12AU7** | wspólna katoda; model Korena + prąd siatki; Rgs+Cin (blokowanie siatki = pamięć), Rk ‖ (Rck+Ck) — przesunięcie polaryzacji katody, Cgp (Miller) i Cgk, B+ z zasilacza przez filtr odsprzęgający 22k/22µF („bloom”), Cout + obciążenie |
| **Tranzystor class-A** | wspólny emiter, Ebers-Moll z efektem Early'ego i temperaturą, emiter częściowo zablokowany kondensatorem, sprzężenie kolektor-baza, **Cbc zależne od napięcia** (faza zależna od amplitudy), dzielnik polaryzacji zasilany z szyny |
| **Op-amp** (konsola, dyskretny, nowoczesny, vintage) | makromodel: transkonduktancja z ograniczeniem (slew rate) → kondensator kompensacji (GBW, AOL) → wyjście ograniczone do **aktualnego** napięcia szyny, ograniczenie prądu w obciążenie, rezystancja wyjściowa; dyskretny ma asymetryczne wyjście class-A |
| **Transformator** (nikiel, stal krzemowa, stara stal) | rdzeń **Jiles-Atherton** (histereza, nasycenie, pamięć magnetyczna), indukcyjność magnesowania z geometrii rdzenia, interakcja z impedancją źródła i obciążenia, prądy wirowe, indukcyjność rozproszenia + pojemność uzwojeń z rezonansem zależnym od obciążenia |
| **Wejście / wyjście liniowe** | impedancja źródła, impedancja wejściowa (CIRCUIT LOAD), kondensator sprzęgający, pojemność kabla / pasożytnicza (PHASE) |

Każdy stopień normalizuje swoje wzmocnienie małosygnałowe (liczone z punktu pracy), więc przy
niskich poziomach wtyczka ma wzmocnienie 1, a cały charakter pochodzi z nieliniowości i dynamiki.

### 3.3 Analog Depth Engine

Bez pogłosu i bez poszerzania stereo. Głębia powstaje z tego, co robią prawdziwe kanały analogowe:

* węzeł z pojemnością złączową (waraktor pod polaryzacją zaporową) w każdym kanale — jego biegun
  przesuwa się z chwilowym napięciem → faza zależna od amplitudy, łagodna intermodulacja,
* różnice elementów L/R tego węzła (z ziarna egzemplarza, skalowane przez DEPTH i Mismatch),
* przesłuch pojemnościowy (rośnie 6 dB/okt., przesunięty o 90°),
* przesłuch przez wspólną impedancję masy, modulowany prądem powrotnym (przesłuch dynamiczny).

Wszystkie różnice są ograniczone — test CI sprawdza, że przy DEPTH 100% i Mismatch 100% suma mono
zmienia się o mniej niż 0,3 dB (zmierzone: 0,0005 dB). „Mono Safe” wyrównuje węzły L/R całkowicie.

### 3.4 Korektory (Etap 2)

**Korektor pasywny LC** to nie zestaw filtrów biquad, tylko prawdziwa sieć: impedancja źródła 600 Ω,
gałęzie szeregowe i równoległe z kondensatorami i cewką, obciążenie 10 kΩ. Sieć jest rozwiązywana
nodalnie w każdej próbce (całkowanie trapezowe z korekcją częstotliwości), a straty sieci (~−22 dB)
odrabia lampowy stopień 12AU7 — z własną nieliniowością i zasilaniem z szyny wysokiego napięcia.
Dzięki temu:

* podbicie i tłumienie basu działają jednocześnie i dają charakterystyczne „wcięcie” nad
  częstotliwością basu (zmierzone: boost 7 + atten 5 → +0,6 dB przy 30 Hz i −1,9 dB przy 100 Hz),
* podbicie góry to rezonans cewki z kondensatorem, szerokość = impedancja obwodu,
* **cewka nasyca się** prądem sygnału (pokrętło TRANSFORMATOR ustala rozmiar rdzenia): przy −10 dBFS
  podbicie 5 kHz spada z 15,2 do 12,6 dB.

**Korektor konsolowy**: dwa stopnie op-ampów konsolowych (z szyny ±16 V) + HPF 12 dB/okt., półki
i dwa dzwony. Q jest proporcjonalne: przy małym wzmocnieniu dzwon jest szeroki, przy dużym węższy
(stosunek oktawa/środek 0,60 → 0,35).

Zakładka TOR rysuje charakterystykę liczoną z tego samego modelu obwodu.

### 3.5 Kompresory (Etap 2)

| Typ | Element regulujący | Detektor | Charakter (zmierzony) |
|---|---|---|---|
| **VCA** | wykładnicze ogniwo tranzystorowe | feed-forward RMS, miękkie kolano | najczystszy: THD 0,017% przy 10 dB redukcji, nachylenie 0,25 przy 4:1 |
| **Optyczny** | panel elektroluminescencyjny + fotorezystor CdS z dwiema „pamięciami” | sprzężenie zwrotne | powrót zależny od programu: 0,8 s po krótkiej kompresji, 5,2 s po 6 s kompresji |
| **FET** | JFET jako rezystor sterowany napięciem (z liniaryzacją dren-bramka) | feed-forward, szczytowy | szybki, z własnymi harmonicznymi (THD 0,046% przy 10 dB redukcji); ratio > 20:1 = tryb „wszystkie przyciski” |
| **Vari-Mu** | przeciwsobne lampy remote-cutoff | sprzężenie zwrotne, prostownik RC | ratio rośnie z poziomem (nachylenie 0,34 → 0,22) |

Kompresor przetwarza oba kanały razem: POŁĄCZENIE STEREO daje wspólną redukcję (cichy kanał
dostaje tę samą redukcję co głośny: −27 dB w teście), bez połączenia kanały są niezależne.
MIKS RÓWNOL. = kompresja równoległa wewnątrz urządzenia. Opto i vari-mu pobierają prąd z szyny
lampowej, VCA i FET z szyny op-ampów.

### 3.6 Sieć zasilania (Etap 2)

Trzy szyny projektowane pod prąd spoczynkowy urządzeń, które są w torze, połączone wspólnym
transformatorem sieciowym (z żarzeniem lamp):

* **wysokie napięcie lamp** — niestabilizowane: idzie za siecią (przy −10% sieci 296,8 → 266,1 V),
* **szyna klasy A** (tranzystory) — filtr RC,
* **szyna op-ampów** — stabilizowana: przy −10% sieci 15,995 → 15,982 V (regulator ma zapas).

Obciążenie jednej szyny lekko ugina pozostałe przez rezystancję uzwojeń transformatora sieciowego.
**PĘTLA MASY**: przydźwięk 50/60 Hz z harmonicznymi i impulsami prostownika, których amplituda
zależy od aktualnego poboru prądu (przy 0% — całkowicie wyłączony, −200 dBFS).
**PRZESŁUCH ŚCIEŻEK**: instancje na tej samej magistrali słyszą się nawzajem (górnoprzepustowo,
jak przez wspólną masę): przy 80% ok. −50 dB.

### 3.7 Wspólna magistrala zasilania (Magistrala A–D)

Instancje ustawione na tę samą magistralę zachowują się jak kanały jednej konsoli: każda publikuje
pobieraną moc, każda symuluje zasilacz z sumarycznym obciążeniem. Głośna stopa na jednym śladzie
lekko „ugina” szynę wokalu na innym. Test CI: cicha instancja B na magistrali C traci 0,87 V szyny,
gdy instancja A gra głośno; na osobnych zasilaczach — zero zmian.

> Interakcja między instancjami zależy od kolejności przetwarzania w DAW, więc przy renderingu offline
> może minimalnie różnić się od odtwarzania. Do testów null używaj „Własny zasilacz”.

---

## 4. Pokrętła

| Pokrętło | Co fizycznie zmienia |
|---|---|
| **WYSTEROWANIE** | poziom w woltach na wejściu obwodu (−12…+24 dB); na wyjściu kompensowany (AUTO GAIN STATYCZNY) |
| **OBCIĄŻENIE** | impedancje, które obciążają stopnie i transformatory: 1 MΩ → 600 Ω |
| **SPADEK ZASIL.** | konstrukcja zasilacza: sztywny → miękki (spadek, tętnienia, czas powrotu) — dla wszystkich szyn |
| **GŁĘBIA** | Analog Depth Engine |
| **FAZA** | pojemności pasożytnicze i sprzęgające → faza wynika z układu, nie z obracania fazy |
| **HARMONICZNE** | lokalne sprzężenie zwrotne (Rck, Re2, Rf, wzmocnienie op-ampa) i punkt pracy |
| **PRZESŁUCH** | pojemność między kanałami + impedancja wspólnej masy |
| **SZUM** | 0% = wyłączony, 50% = poziom fizyczny, 100% = +30 dB (także przydźwięk zasilacza) |
| **DRYFT** | powolny dryft temperatury i wzmocnienia (deterministyczny, z ziarna) |
| **TRANSFORMATOR** | wielkość rdzenia i straty: duży i czysty → mały i nasycający się (także cewki korektora pasywnego) |
| **DYNAMIKA** | stałe czasowe przesunięcia polaryzacji: blokowanie siatki, katoda, emiter |
| **MIKS** | mokry/suchy; ścieżka sucha opóźniona o dokładną latencję |

ŚRODOWISKO: kalibracja analogowa (0 dBFS = +8…+28 dBu), temperatura układu, starzenie elementów,
różnice elementów L/P, losowość egzemplarza, numer seryjny (ziarno egzemplarza), parowanie elementów,
Analog Recall, magistrala zasilania, sieć 50/60 Hz, głębia bezpieczna dla mono, trymy wejścia/wyjścia.

TOR (Etap 2): korektor (pasywny LC: 8 regulacji, konsolowy: 11), kompresor (próg, ratio, atak,
powrót z AUTO, wzmocnienie, HPF toru bocznego, miks równoległy, połączenie stereo), kolejność
w torze, napięcie sieci, pętla masy, przesłuch ścieżek.

---

## 5. Funkcje studyjne

* **Tryb POJEDYNCZE URZĄDZENIE** — 10 modeli: BRYTYJSKI PREAMP KLASY A, KANAŁ KONSOLI,
  AMERYKAŃSKI DYSKRETNY, PREAMP LAMPOWY AX7, CIEPŁA LAMPA AU7, ŻELAZO VINTAGE, TRANZYSTOR DYSKRETNY,
  NOWOCZESNY OP-AMP, STARY UKŁAD SCALONY, **PREAMP PENTODOWY EF86** (nowy). Opisy mówią tylko
  o inspiracji topologią, nie o kopii sprzętu. Korektor i kompresor można dołączyć do każdego modelu.
* **Tryb MATRYCA ANALOGOWA** (Etap 3) — 8 wolnych miejsc, szeregowo albo dwa tory równoległe,
  z prawdziwą interakcją impedancji (opis w punkcie 0).
* **Tryb PEŁNY TOR ANALOGOWY** — własny tor: wejście → transformator wejściowy → wzmacniacz A →
  korektor / kompresor (w wybranej kolejności) → wzmacniacz B → transformator wyjściowy → wyjście
  (dowolne typy, w tym pentoda EF86).
* **A / B / X** — dwa zapamiętane stany, „X” wybiera losowo A lub B z dopasowaniem głośności,
  POKAŻ ujawnia, co słyszałeś. A>B kopiuje stan.
* **Analog Recall** — przy każdym starcie transportu szumy, dryft i stan obwodu startują
  deterministycznie z pozycji na osi czasu: dwa odtworzenia tego samego miejsca są identyczne
  (test CI sprawdza to bit w bit, także przy różnych rozmiarach bufora).
* **Numer seryjny** — ziarno „egzemplarza”: te same tolerancje przy każdym uruchomieniu,
  NOWY EGZEMPLARZ losuje nowy (losowość bez przypadkowych zmian brzmienia).
* **OBEJŚCIE** (bypass) — po przełączeniu wyjście = wejście opóźnione o latencję, bit w bit (test null).
* **Biblioteka presetów** — 26 fabrycznych po polsku (w tym 6 torów MATRYCY) (wokal — w tym pasywny LC + opto i konsola + FET,
  bus z VCA, mastering z vari-mu i pasywnym LC, perkusja z FET równoległym, bas, kreatywne z pętlą
  masy, pełne tory) + własne pliki `.mesp` w `Dokumenty/Mateo Engineering Studio Pro/Presets`.
* **Nadpróbkowanie** x1…x32 z raportowaną latencją; EKO / WYSOKA JAKOŚĆ (iteracje Newtona).

### Mierniki (wszystkie z prawdziwego sygnału)

VU L/R z podświetlaną skalą i wskaźnikiem szczytu, oscyloskop z wyzwalaniem, analizator widma
z kolorowymi pasmami i peak-hold, wektoroskop z korelacją i sumą mono, panel informacyjny
(nadpróbkowanie, latencja, CPU, iteracje Newtona, reszta null, korekcja głośności, węzły głębi,
redukcja kompresora), rack urządzeń (do 8 stopni + zasilacz) z drabinkami LED aktywności,
temperaturą, czasem DSP i strumieniem w rdzeniu; kompresor w racku pokazuje redukcję wzmocnienia;
zasilacz z woltomierzem szyny, diodą tętnień i napięciami pozostałych szyn.
Zakładka TOR: wskazówkowy miernik redukcji wzmocnienia (podświetlany), historia redukcji (8 s),
charakterystyka korektora z modelu obwodu, woltomierze trzech szyn, obciążenie transformatora
sieciowego, poziom przydźwięku.

**Kolor podświetlenia każdego urządzenia osobno**: kliknij kolorową kropkę w prawym górnym rogu
urządzenia w racku albo w miernik VU (mostek mierników).

**Motywy**: Vintage, Nowoczesny, Neon, Ciemny, Własny (własny kolor panelu i akcentu, drewno lub metal).

### LAB

Uruchamia offline kopię bieżącego obwodu: THD i THD+N, widmo harmonicznych H2–H10 na dwóch
poziomach, IMD SMPTE, charakterystyka amplitudowa i fazowa, szum własny, aliasing, stabilność
impulsowa, nadużycie +24 dBFS / DC i czas powrotu, bypass i MIKS 0% bit-exact, determinizm, suma
mono, obciążenie CPU, a gdy w torze jest kompresor — **krzywa kompresji** (wejście/wyjście/redukcja)
z wykresem. Charakterystyka amplitudowa skaluje się sama (±6 dB albo ±18 dB przy korektorach).
Odtwarzanie w DAW nie jest przerywane.

### CIRCUIT LAB

Edytor netlisty SPICE + symulator: .OP (napięcia, prądy, punkty pracy z gm, rp, mocą), .TRAN
(przebiegi), .AC (Bode z rozwiniętą fazą), Monte Carlo 8 egzemplarzy z tolerancji `TOL=`,
import/eksport SPICE, 9 przykładów (12AX7, NPN klasy A, op-amp na „miękkim” zasilaniu,
transformator 1:2, ogranicznik diodowy, wtórnik JFET, prostownik z tętnieniami, **pentoda EF86**,
**MOSFET**). Pentoda: `XV1 anoda siatka_ekranowa siatka katoda EF86` (zmierzone: Va 113 V, Vg2 166 V,
wzmocnienie 103×).

Rozszerzenia Mateo w składni:

```
C1 a b 22u ESR=0.5 RLEAK=10Meg DA=0.02 TOL=10%
R1 a b 4.7k TC1=200u TOL=1%
L1 a b 8 R=40
XV1 plate grid cathode 12AX7 EMISSION=0.8
XU1 in+ in- out vcc vee OPAMP_VINTAGE GBW=1Meg SR=0.5Meg
M1 d g s b NM W=100u L=1u
```

---

## 6. Wyniki pomiarów (z testów CI, 48 kHz, ustawienia domyślne)

| Model | THD −18 dBFS | THD −6 dBFS | IMD SMPTE | szum (NOISE 50%) |
|---|---|---|---|---|
| BRIT CLASS-A PRE | 0,15% | 0,85% | 0,76% | −102 dBFS |
| CONSOLE CHANNEL | 0,014% | 0,058% | 0,23% | −125 dBFS |
| TUBE PREAMP AX7 | 1,03% | 4,35% | 4,7% | −108 dBFS |
| TUBE WARM AU7 | 0,69% | 2,72% | 3,1% | −113 dBFS |
| VINTAGE IRON | 0,11% | 0,27% | 0,36% | — |
| MODERN OP-AMP | 0,014% | 0,058% | 0,23% | −129 dBFS |
| PREAMP PENTODOWY EF86 | 0,066% | 0,27% | 0,42% | −98 dBFS |

### Etap 2 — pomiary z testów

| Test | Wynik |
|---|---|
| Pasywny LC, podbicie basu 5 @ 60 Hz | +6,4 dB przy 30 Hz, +0,09 dB przy 1 kHz |
| Pasywny LC, podbicie 7 + tłumienie 5 | +0,6 dB przy 30 Hz, **−1,9 dB przy 100 Hz** (wcięcie) |
| Pasywny LC, podbicie góry 6 @ 10 kHz | +9,5 dB przy 10 kHz, +1,7 dB przy 5 kHz |
| Nasycenie cewki (podbicie 5 kHz) | 15,2 dB przy −40 dBFS → 12,6 dB przy −10 dBFS |
| Konsolowy dzwon +9 dB @ 1 kHz | 9,0 dB; Q proporcjonalne 0,60 → 0,35 |
| Konsolowy HPF 100 Hz | −3,0 dB przy 100 Hz, −23 dB przy 25 Hz |
| VCA 4:1 | nachylenie 0,25; THD 0,017% przy 10 dB redukcji |
| FET 8:1 | nachylenie 0,125; THD 0,046% przy 10 dB redukcji |
| Vari-Mu | nachylenie 0,34 → 0,22 (ratio rośnie z poziomem) |
| Opto — powrót | 0,81 s po 0,25 s kompresji, 5,24 s po 6 s |
| Połączenie stereo | cichy kanał −27 dB (połączone) / 0 dB (osobno) |
| Sieć −10% | HT lamp 296,8 → 266,1 V; szyna op-ampów 15,995 → 15,982 V |
| Pętla masy 70% | przydźwięk −70,4 dBFS (0% → −200 dBFS), 50 Hz +86 dB nad tłem |
| Przesłuch ścieżek 80% | −50 dB (0% → brak) |
| Pełny tor przy nadużyciu | stabilny, bypass i MIKS 0% bit w bit |

Inne zmierzone właściwości: transformator przy 30 Hz ma 23× więcej THD niż przy 1 kHz (nasycenie
zależne od częstotliwości) z przewagą nieparzystych harmonicznych; po głośnym impulsie 20 Hz rdzeń
zachowuje strumień szczątkowy 0,68 T (pamięć magnetyczna); aliasing −1 dBc przy x1 → −68 dBc przy x8;
latencja zmierzona = raportowana dla wszystkich współczynników.

Zasada „mierzyć i słuchać”: więcej harmonicznych nie oznacza większej głębi, więcej przesunięć
fazy nie oznacza lepszego stereo, więcej szumu nie oznacza bardziej analogowo. Dlatego każdy moduł
ma pomiar w LAB, a NOISE i DRIFT mają wyraźne 0%.

---

## 7. Wydajność

Na maszynie testowej (wolny procesor chmurowy) jedna instancja stereo przy x4 WYSOKA JAKOŚĆ:
NOWOCZESNY OP-AMP ok. 9%, BRYTYJSKI KLASY A ok. 24%, PREAMP LAMPOWY AX7 ok. 25% jednego rdzenia.
Etap 2 (ta sama maszyna, x4 WYSOKA JAKOŚĆ, model BRYTYJSKI KLASY A = 21%):

| Dodany moduł / tor | Obciążenie |
|---|---|
| + korektor pasywny LC | 32% |
| + korektor konsolowy | 31% |
| + kompresor VCA / opto / FET / vari-mu | 27% / 30% / 34% / 23% |
| PREAMP PENTODOWY EF86 | 28% |
| pełny tor: nikiel → EF86 → pasywny LC → opto → stara stal | 50% |
| pełny tor: stal → op-amp dyskretny → konsolowy → VCA → stara stal | 35% |
Na typowym komputerze studyjnym zwykle 2–3× mniej. ECO (x2, 2 iteracje) zmniejsza obciążenie
mniej więcej o połowę. **x16 i x32 są przeznaczone do miksdownu offline.**

MASZYNA POMIAROWA (etap M6, ta sama maszyna): korekcja FIR na 16 kanałach (9.1.6, każdy kanał korygowany)
— faza MIESZANA 5,9%, LINIOWA 7,3% jednego rdzenia; typowy układ L, P, SUB to mniej więcej jedna piąta tego.
Etap M7: wirtualna reżyserka w słuchawkach dla szyny 5.1 (5 głośników × 2 uszy, odbicia do 3. rzędu i ogon pogłosowy)
— 3,1% jednego rdzenia; analizatory liczą w wątku interfejsu, nie w wątku audio.
Etap M8: dźwięk Windows 44,1 → 48 kHz stereo (resampler 64-punktowy ze zmiennym krokiem) — 0,94% jednego rdzenia;
przechwytywanie WASAPI działa we własnym wątku, nie w wątku audio.
Etap M9: scena 3. rzędu binauralnie (splot MIMO 16 → 2, 4 partycje po 128 próbek) z obrotem zmienianym w każdym bloku
— 2,2% jednego rdzenia; dekodowanie na głośniki to sama macierz (ułamek procenta); mapa sceny liczona w wątku interfejsu.
Etap M10: scena 3. rzędu zdekodowana na 12 wyjść „Twojego systemu” z korekcją FIR każdego wyjścia i bass managementem
— 2,2% jednego rdzenia; lokalizacja i analiza systemu liczą się w wątku interfejsu po pomiarze.
Etap M11: program ADM o rozmiarze pełnego mastera Dolby Atmos (128 ścieżek) renderowany naraz do Ambisonics 3. rzędu
i bezpośrednio na 7.1.4 — 12,8% jednego rdzenia; plik czytany z dysku w osobnym wątku, plany wzmocnień liczone w tle.
Etap M12: cała wtyczka w siedmiu typowych konfiguracjach — tabela w sekcji M12.1.

---

## 8. Mapa dalszych etapów

| Etap | Zakres |
|---|---|
| **2. Pełne tory i zasilanie** | ✅ gotowe |
| **3. Analog Matrix i własne konstrukcje** | ✅ gotowe |
| **4. Analog DNA i przestrzenność** | ✅ gotowe |
| **5. Rozbudowane laboratorium i wygląd sprzętu** | ✅ gotowe (wersja 2.0): edytor schematów, `.subckt` i modele producentów, sondy prądu, Projektant komponentów, uczenie się urządzenia z nagrania, identyfikacja obwodu, benchmark, laboratorium usterek, pasożyty PCB, optymalizator, fotorealistyczny interfejs |

**M∞ Mateo Infinity Pro (specyfikacja v5):**

| Etap | Zakres |
|---|---|
| M1 | ✅ analiza projektu, plan integracji, ryzyka, lista plików |
| M2 | ✅ gotowe (wersja 3.0): nazwa i logo, dwie maszyny, MIX/MONITOR, MONITORING, presety „Jak zabrzmi gdzie indziej”, Reference Match, LUFS/True Peak |
| M3 | ✅ gotowe (wersja 3.1): USTAWIENIA, karta dźwiękowa po polsku, własne okno Standalone, ASIO przez GitHub Actions, test pętli zwrotnej, preferencje |
| M4 | ✅ gotowe (wersja 3.2): ACOUSTIC LAB stereo + sub, pomiar mikrofonem przez A16/RayDAT, plik kalibracji mikrofonu, kalibracja dB SPL trzema metodami, bezpieczeństwo pomiaru, kilka pozycji mikrofonu |
| M5 | ✅ gotowe (wersja 3.3): analiza pomieszczenia, szum tła NR, pogłos ISO 3382, odbicia, ocena EBU Tech 3276 / ITU-R BS.1116-3, krzywe docelowe, automatyczna korekcja z weryfikacją, profile korekcji w MONITORING |
| M6 | ✅ gotowe (wersja 3.4): FIR/IIR, tryby fazy (minimalna, mieszana, liniowa), NAGRANIE/MIKS z latencją zgłaszaną do DAW, bass management ze zgraniem subwoofera z pomiaru, wyjścia głośników w Standalone |
| M7 | ✅ gotowe (wersja 3.5): HEADPHONE LAB (profile AutoEQ / Equalizer APO), wirtualna reżyserka w słuchawkach (Twój pokój z pomiaru lub EBU, model głowy lub SOFA), ANALYZER LAB (FFT, RTA, spektrogram, stereo, dynamika) |
| M8 | ✅ gotowe (wersja 3.6): źródło programu Standalone (para wejść / TotalMix Loopback albo dźwięk Windows przez WASAPI z wyrównaniem zegarów), profile odsłuchu, presety fabryczne, przenoszenie profili |
| M9 | ✅ gotowe (wersja 3.7): Ambisonics 1.–3. rzędu, SPATIAL LAB — analiza sceny, obrót, dekodery AllRAD / mode matching na 9 układów z mapami jakości, binauralnie MagLS (model głowy lub SOFA), scena testowa i pliki Ambisonics |
| M10 | ✅ gotowe (wersja 3.8): IMMERSIVE LAB — system do 9.1.6, pomiar w 4 punktach, położenia głośników (trilateracja) wobec ITU-R BS.2051, wyrównanie czasu i poziomu, weryfikacja, profil po nazwach głośników, Standalone przez cały system, dekoder „Twój system” w Cubase |
| M11 | ✅ gotowe (wersja 3.9): OBIEKTY / ADM — pliki ADM BWF (RIFF/RF64/BW64) strumieniowane z dysku, model BS.2076, renderowanie bezpośrednio na głośniki systemu (VBAP, rozciągłość, channelLock) albo przez Ambisonics 3. rzędu, wzmocnienia jak w BS.2127, scena testowa ADM |
| M12 | ✅ gotowe (ta wersja, 4.0): testy systemowe prawdziwej wtyczki, sanitizery (ASan, UBSan, TSan), naprawa powtarzalności Analog Recall, instrukcja obsługi, opis architektury, historia zmian |

---

## 9. Testy

`mateo_tests` (uruchamiany automatycznie w GitHub Actions) — **2487 sprawdzeń, 0 błędów**,
oraz `mateo_plugin_tests` (Windows, z prawdziwą wtyczką) — **789 sprawdzeń, 0 błędów**:

* solver: odpowiedź RC (błąd < 0,2%), biegun −3 dB / −45°, rezonans RLC, przekładnia
  transformatora, ogranicznik diodowy, punkt pracy BJT/JFET/MOSFET/12AX7 i wzmocnienie stopnia,
  op-amp: wzmocnienie, pasmo, slew rate, spadek szyny pod obciążeniem, round-trip SPICE, Monte Carlo,
* silnik: stabilność wszystkich modeli przy +24 dBFS, szumie pełnej skali i DC, zanik odpowiedzi
  impulsowej, czas powrotu, bypass i MIX 0% bit-exact, determinizm Analog Recall, tabela
  THD/IMD/szumu, DRIVE i HARMONICS zwiększają zniekształcenia, nasycenie transformatora zależne od
  częstotliwości, pamięć magnetyczna, aliasing vs oversampling, płaskość charakterystyki,
  dokładna latencja dla x1…x32, kompatybilność mono, reakcja zasilania, sprzężenie instancji
  przez magistralę, kontrola szumu, kalibracja poziomu, CPU,
* Etap 2: korektor pasywny (podbicie, wcięcie, rezonans, nasycenie cewki), konsolowy (dzwon, Q
  proporcjonalne, HPF), krzywe kompresorów VCA/FET/vari-mu, THD FET vs VCA, powrót opto zależny od
  programu, połączenie stereo, pełny tor przy nadużyciu, sieć ±10% (szyny stabilizowane
  i niestabilizowane), pętla masy, przesłuch między ścieżkami, pentoda EF86 i MOSFET w solverze,
* Etap 3: obciążenie lampy przez następne urządzenie, transformator zasilany z wysokiej impedancji,
  odczyt impedancji z silnika, tory równoległe i udział toru B, 16 różnych urządzeń w matrycy
  przy nadużyciu (stabilność, bypass, MIKS 0%, determinizm), przekaźnik, tłumacz netlisty (RC vs teoria,
  ogranicznik vs `.TRAN`, 12AX7 vs `.AC`, błędy netlisty, praca w silniku, bezpieczne przekazanie
  netlisty między wątkami),
* Etap 4: realizm stereo (bliźniaki co do bitu przy 0%, faza i poziom L/P przy 100%, suma mono, determinizm),
  sprzężenie cieplne kanałów, analizator transjentów (wykrywanie, zaokrąglenie przez lampę, podkreślenie
  przez kompresor, brak fałszywych alarmów na wokalu), DNA (determinizm, granice, wpływ genów, blokady,
  kod z sumą kontrolną, krzyżowanie), odcisk DNA zmierzony na obwodzie,
* Etap 5: podobwody z parametrami i zagnieżdżaniem, biblioteka producentów i użytkownika, przykładowe schematy
  (punkt pracy i wzmocnienie), zasady połączeń, zapis/odczyt schematu, amperomierze (Kirchhoff), usterki (bas,
  emisja, β, przerwa), pasożyty PCB, optymalizator (RC, polaryzacja, szereg E), krzywe projektanta i nowe modele,
  analiza nagrania kalibracyjnego (latencja, faza, poziom), uczenie się urządzenia, identyfikacja trzech obwodów,
  benchmark, stopnie tranzystorowe w skrajnych ustawieniach (korelacja L/P, czułość na zaburzenia),
* Etap M2 (rdzeń): filtr K vs BS.1770, EBU Tech 3341 (stałe sinusy przy 44,1/48/96 kHz, bramkowanie), wagi kanałów
  surround, EBU Tech 3342 (LRA), True Peak między próbkami, presety wyrównane głośnością, jakość konwersji
  częstotliwości, analiza wzorca, łańcuch MIX bit w bit, opóźnienie kanałów surround, eksport offline bez obróbki
  odsłuchowej, dopasowanie głośności wzorca, przełączanie bez trzasków, zero alokacji w wątku audio, CPU 16 kanałów,
* Etap M2 (wtyczka): sesja z wersji 2.0 otwiera się bez zmian, nowa instancja w MIX, zapis trybu w projekcie
  (presety i migawki go nie zmieniają), obsługiwane układy szyn, latencja w każdym trybie, MIX przez wtyczkę
  bit w bit, opcjonalnie porównanie z nagraniem z wersji 2.0 (`MATEO_V2_RENDER`), wczytanie wzorca 44,1 kHz,
  konwersja do 48 kHz i odsłuch z dopasowaną głośnością,
* Etap M3: test pętli (opóźnienie ułamkowe, wzmocnienie, polaryzacja, szum, brak kabla, przesterowanie, kształt i limit
  poziomu sygnału), preferencje zapisywane we wspólnym pliku, test pętli na symulowanej karcie 16/16 kanałów przy
  48 i 96 kHz, odmowa startu przy wyłączonym kanale, cisza wtyczki w trakcie testu,
* Etap M4: ważenie A/C wg IEC 61672, pliki kalibracji mikrofonu (formaty, błędy), trzy metody kalibracji SPL,
  pomiar znanego układu (charakterystyka, faza, odległość, S/N, korekcja mikrofonu), przesterowanie i zbyt mały S/N,
  wygładzanie i średnia, szum różowy, rampa poziomu i monitor bezpieczeństwa; we wtyczce: zapis i odczyt sesji,
  kalibrator i miernik SPL na symulowanej karcie, pomiar trzech głośników w symulowanym pokoju, druga pozycja
  mikrofonu, zatrzymanie przy zbyt głośnym i przesterowanym sygnale, wyciszenie STOP w 10 ms, wyłączone kanały,
  czas z testu pętli, tryb tylko do odczytu w DAW,
* Etap M5: poziomy pasm i wygładzanie, czasy pogłosu ISO 3382 na odpowiedziach o znanym pogłosie (także przy szumie),
  wczesne odbicia, rezonanse i mody, szum tła NR, krzywe docelowe, dopasowanie filtrów, projekt korekcji (limity,
  wcięcia, poziomy, opóźnienia, zapas), korekcja w łańcuchu (EQ, opóźnienie, przejścia, ogranicznik, MIX i eksport
  nietknięte, zero alokacji), ocena EBU/ITU dobrego i trudnego pokoju; we wtyczce: sesja i pliki profili (także uszkodzone
  i niebezpieczne), szum tła na symulowanej karcie, cała droga pomiar → analiza → ocena → korekcja → weryfikacja
  w symulowanym pokoju z pogłosem, profil słyszany w MONITOR, nigdy w MIX, projekt pamiętający profil,
* Etap M6: rzeczywiste FFT i splot podzielony wobec sumy bezpośredniej, projekt FIR liniowofazowego (dokładność,
  symetria, stałe opóźnienie), tryby fazy w stopniu korekcji (charakterystyka, opóźnienie grupowe, faza minimalna
  poniżej 250 Hz, kanały bez korekcji, A/B, opóźnienie bez FIR, przełączanie bez alokacji), koszt 16 kanałów FIR,
  zwrotnica (suma płaska, LFE, mono, szyna bez LFE, zgranie z profilu), projekt zgrania subwoofera wobec dokładnego
  modelu, fizyki przesunięcia subwoofera i symulacji w czasie, latencja łańcucha; we wtyczce: profil ze zgraniem
  (i profil z wersji 3.3), poziomy przy tym samym sygnale elektrycznym, pomiar → korekcja → zgranie w symulowanym
  pokoju wobec jego dokładnego modelu, NAGRANIE/MIKS i latencja na szynie 3.1, MIX bit w bit, wyjścia Standalone,
* Etap M7: pliki profili słuchawek (APO, AutoEQ CSV, odrzucane pliki), model głowy (ITD wobec Woodwortha, ILD wobec
  rozwiązania analitycznego), plik SOFA MIT KEMAR, wirtualna reżyserka (pogłos ogona, spójność uszu, bezpośredni / pogłos
  wobec teorii), stopień słuchawkowy wobec splotu bezpośredniego, głośność, korekcja słuchawek, zero alokacji, łańcuch
  (latencja, MIX, eksport), analizatory (okna, pasma, szum, korelacja, dynamika, PSR, spektrogram); we wtyczce: import,
  zapis i odczyt profili, słuchawki z wirtualną reżyserką na szynie stereo i 5.1, pokój zmierzony w symulowanym
  ACOUSTIC LAB, plik SOFA, projekt pamiętający ustawienia, wyjścia słuchawkowe w Standalone, punkty analizatora.
* Etap M8: źródło z własnym zegarem (symulowane przechwytywanie z dryfem ±250 ppm, 44,1 / 48 / 96 kHz, łapanie zegara,
  brak zgubionych próbek, czystość sinusa, filtr antyaliasingowy, przerwa, zatrzymanie karty, spóźnione pakiety, zmiana
  formatu, pełny bufor, zero alokacji, dwa prawdziwe wątki); we wtyczce: para wejść w Standalone, blokada mikrofonu,
  dźwięk Windows przez procesor, zapamiętany wybór, profile odsłuchu (zapis, wczytanie, presety fabryczne, DAW a Standalone,
  eksport / import, złe pliki, stan projektu).
* Etap M9: harmoniczne sferyczne (wzory zamknięte, ortonormalność na dokładnej kwadraturze), FuMa / N3D / AmbiX, obrót
  (dokładność, ortogonalność, złożenie, zero alokacji), wagi max-rE wobec teorii, algebra liniowa, VBAP, dekodery dla 9 układów
  (energia, |rE|, błąd kierunku, symetria, LFE, źródło w głośniku, max-rE, mode matching), dekoder binauralny (symetria uszu,
  ITD, ILD, głośność; model głowy i MIT KEMAR), splot MIMO wobec splotu bezpośredniego, bufor wielokanałowy, sceny testowe
  i analizator (kierunek, mapa, ψ, poziom), odtwarzacz plików, stopień dekodera (MIX bit w bit, głośniki, obrót, FuMa,
  słuchawki wobec filtrów, korekcja słuchawek, ogranicznik, eksport offline, koszt, zero alokacji); we wtyczce: szyny
  Ambisonics, MIX bit w bit z analizą, MONITOR na 7.1.4 i 5.1, słuchawki z latencją, scena testowa tylko w odsłuchu,
  Standalone (stereo, słuchawki), pliki (przepróbkowanie, odrzucenie), stan projektu.
  Test `P2_BusLayouts` z etapu M2 zmieniony celowo: szyna Ambisonics 1. rzędu jest teraz obsługiwana (wyższe rzędy i różne
  formaty wejścia i wyjścia nadal odrzucane).
* Etap M10: czas przyjścia ułamkowy, trilateracja (dokładna i z błędami ustawienia), zakresy BS.2051 dla wszystkich układów
  i źle ustawiony system, AllRAD dla zmierzonych położeń, korekcja po nazwach głośników (kolejność, aliasy, role, stare profile);
  we wtyczce: zapis i odczyt systemu, pełna droga pomiar w 4 punktach → lokalizacja → sprawdzenie → wyrównanie → weryfikacja →
  profil w symulowanym pokoju 7.1.4 wobec jego prawdy, profil na szynie 7.1.4 w DAW, Standalone przez cały system (program,
  scena, zmierzone położenia, korekcja po nazwie, słuchawki, wyłączenie), dekoder „Twój system” na szynie Ambisonics
  (MIX bit w bit, opóźnienia i poziomy wyjść, kierunek, koszt, latencja).
* Etap M11: czytnik XML, pliki BW64 (RIFF + JUNK, BW64 + ds64, PCM i float) zapisane i odczytane, czasy ADM, przeliczenie
  kartezjańskie ↔ biegunowe, etykiety BS.2051, program pisany ręcznie (łoże z definicji wspólnych, obiekty kartezjańskie,
  biegunowe i zagnieżdżone, HOA, typ nieobsługiwany), zapis ADM odczytany z powrotem, VBAP (moc, kierunek, ciągłość),
  rozciągłość, channelLock, kanały łoża, koder Ambisonics, segmenty wzmocnień BS.2127 bez alokacji, strumień z konwersją
  częstotliwości, przewijaniem i pętlą, koszt 128 ścieżek; we wtyczce: Standalone L / P i słuchawki, cały system bezpośrednio
  (łoże, LFE, skoki, przewijanie, szeroki obiekt, przez Ambisonics), szyna Ambisonics w DAW przy 44,1 kHz, MIX i eksport,
  stan projektu, pliki, które nie są ADM.
* Etap M12: Analog Recall niezależny od historii (różnica 0); we wtyczce: 60 przebiegów systemowych (5 konfiguracji ×
  3 częstotliwości × 4 bufory, przełączanie 12 stanów, 0 alokacji w wątku audio), MIX bit w bit jak nowa instancja,
  losowa automatyzacja 95 parametrów, latencja zgłaszana = zmierzona, pełny stan i profile po zapisie, tabela kosztu.
  Poza CI: AddressSanitizer + UndefinedBehaviorSanitizer na całym rdzeniu, ThreadSanitizer na strumieniu ADM.

`Tools/GuiSnapshot.cpp` (opcja `-DMATEO_BUILD_SNAPSHOT=ON`) renderuje wszystkie strony GUI do PNG
z prawdziwym sygnałem audio — do sprawdzania interfejsu bez DAW.
