# M∞ Mateo Infinity Pro 4.0 — instrukcja obsługi

Ta instrukcja prowadzi od instalacji do codziennej pracy: najpierw ustawienie toru, potem pomiar pomieszczenia,
korekcja, odsłuch w Cubase, słuchawki, Ambisonics, system immersyjny i programy Dolby Atmos (ADM).
Szczegóły techniczne i wyniki pomiarów każdego etapu są w [README](../README.md), budowa programu
w [ARCHITEKTURA](ARCHITEKTURA.md), zmiany wersji w [CHANGELOG](../CHANGELOG.md).

---

## 1. Co to jest

Jedna wtyczka (VST3) i ten sam program jako **Standalone** (`Mateo Infinity Pro.exe`), dwie maszyny:

| Maszyna | Do czego |
|---|---|
| **ANALOG MACHINE** | brzmienie elektroniki analogowej: 11 stron (dawny Mateo Engineering Studio Pro) |
| **MASZYNA POMIAROWA** | odsłuch: MONITORING, REFERENCE MATCH, ACOUSTIC LAB, HEADPHONE LAB, ANALYZER LAB, SPATIAL LAB, USTAWIENIA |

Każda instancja ma **tryb**:

* **MIX** — dźwięk ANALOG MACHINE trafia do miksu i do eksportu. Odsłuch (korekcja pomieszczenia, słuchawki, presety
  „Jak zabrzmi gdzie indziej”, scena SPATIAL LAB, program ADM) jest wyłączony. Na torach Ambisonics w MIX wtyczka niczego
  nie zmienia, pokazuje tylko mapę sceny.
* **MONITOR** — tylko odsłuch: korekcja, słuchawki, presety, dekodery. Nic z tego nie trafia do eksportu; przy eksporcie
  offline (Cubase wywołuje wtyczkę poza czasem rzeczywistym) odsłuch jest wyłączony także w MONITOR.

Zasada: **jedna instancja w MIX na szynie miksu, druga w MONITOR w insertach Control Room**.

Pomiar akustyczny (ACOUSTIC LAB, IMMERSIVE LAB) działa tylko w **Standalone**. Wtyczka w Cubase wczytuje gotowe profile.

---

## 2. Instalacja

1. Wgraj cały folder projektu do repozytorium GitHub (z ukrytym folderem `.github`). *Actions → Build M∞ Mateo Infinity Pro*
   buduje program, uruchamia wszystkie testy i dopiero wtedy pakuje artefakt **Mateo-Infinity-Pro-Windows-x64**.
2. Z `C:\Program Files\Common Files\VST3\` usuń stary folder **Mateo Engineering Studio Pro.vst3**, jeśli jeszcze jest
   (ten sam identyfikator wtyczki — oba naraz to konflikt).
3. Skopiuj **Mateo Infinity Pro.vst3** do tego folderu. W Cubase: *Studio → VST Plug-in Manager → Rescan*.
4. **Mateo Infinity Pro.exe** (Standalone) uruchamiasz bez DAW. Za pierwszym razem wybierz kartę w
   *MASZYNA POMIAROWA → USTAWIENIA*.
5. **ASIO**: kompilacja z GitHub działa z Windows Audio (WASAPI). Sterownik ASIO dla RME: w repozytorium
   *Settings → Secrets and variables → Actions → Variables*, zmienna **MATEO_ASIO** = **ON**, i budowa od nowa (SDK pobiera się
   z pakietu MSYS2 na licencji GPLv3 — wystarcza do użytku własnego). W USTAWIENIACH pojawi się „ASIO w tej kompilacji: TAK”.

Stare projekty Cubase z wersją 1.x / 2.x otwierają się same; nowe funkcje startują wyłączone, instancja jest w MIX.

---

## 3. Twój tor

```
Sonarworks (mikrofon pomiarowy) → przedwzmacniacz z 48 V → Ferrofish A16 (wejście) ─ADAT→ RME RayDAT
RME RayDAT ─ADAT→ Ferrofish A16 (wyjścia) → monitory L / P   (+ SUB i kolejne głośniki, gdy dojdą)
Ferrofish A16: kabel z jednego wolnego wyjścia do jednego wolnego wejścia (pętla zwrotna)
```

* **Pętla zwrotna** daje programowi dokładne opóźnienie karty. Bez niej działa pomiar charakterystyki i wyrównanie
  względne, ale nie ma odległości głośników ani ich położeń w IMMERSIVE LAB.
* **Plik mikrofonu**: pobierz po numerze swojego egzemplarza Sonarworks pliki TXT; do stereo i systemów użyj pliku 30°.
* **Gałka przedwzmacniacza**: kalibracja dB SPL obowiązuje tylko dla jednego ustawienia gałki. Po każdej zmianie kalibruj ponownie.

---

## 4. Pierwsze uruchomienie (Standalone)

1. *USTAWIENIA*: karta RME (ASIO albo Windows Audio), włącz kanały wejścia mikrofonu, wyjścia monitorów i kanały pętli.
2. *TEST PĘTLI ZWROTNEJ*: wybierz kanały kabla, zostaw −30 dBFS, *URUCHOM TEST PĘTLI*. Po 3 s widzisz opóźnienie w obiegu;
   wynik jest zapamiętany.
3. *USTAWIENIA → DŹWIĘK SYSTEMOWY*: skąd gra program Standalone —
   **wejścia karty** (zalecane z RME: w Windows wybierz jako wyjście parę RayDAT, która nie gra na monitory, a w TotalMix FX
   w rzędzie *Hardware Outputs* włącz dla niej *Loopback*), albo **dźwięk Windows** (WASAPI; wtedy wyjście Windows nie może
   grać bezpośrednio na monitory, bo usłyszysz dźwięk dwa razy; treści chronionych DRM Windows nie oddaje).
4. Wyjścia L / P / SUB ustawiasz w *ACOUSTIC LAB → POMIAR*, słuchawki w *HEADPHONE LAB*, system immersyjny w
   *SPATIAL LAB → IMMERSIVE LAB*.

---

## 5. Pomiar i korekcja pomieszczenia (L / P, później SUB)

### 5.1 Pomiar — *ACOUSTIC LAB → POMIAR* (Standalone)

1. Wybierz wejście mikrofonu (mierniki pokazują poziom) i *WCZYTAJ PLIK MIKROFONU*.
2. **Kalibracja dB SPL**, jedna z trzech metod:
   * kalibrator akustyczny 94 dB / 1 kHz — najdokładniej (±0,3 dB);
   * miernik SPL obok mikrofonu i szum różowy z głośnika (ważenie C lub A, czas wolny) — wpisujesz odczyt;
   * obliczona z toru (czułość mikrofonu, wzmocnienie preampu, poziom A16 przy 0 dBFS) — najmniej dokładna.
3. Mikrofon w miejscu odsłuchu, na wysokości uszu. Zaznacz głośniki, *ZMIERZ ZAZNACZONE*.
   Sygnał narasta stopniowo i nie przekroczy ustawionych limitów; **STOP (Esc)** wycisza go w 10 ms.
4. Średnia: przesuń mikrofon o 10–30 cm, *+* przy *POZYCJA MIKROFONU*, zmierz znowu (najlepiej 3–5 pozycji).

### 5.2 Analiza i ocena

* *ANALIZA*: wymiary pokoju (mody), w ciszy *ZMIERZ SZUM TŁA*.
* *OCENA EBU / ITU*: co poprawić akustyką i ustawieniem, zanim zrobisz korekcję — korekcja nie naprawi odbić, wcięć
  i pogłosu.

### 5.3 Korekcja — *ACOUSTIC LAB → KOREKCJA*

1. Krzywa docelowa i zakres (zalecany: tylko bas 20–500 Hz).
2. *OBLICZ KOREKCJĘ*, potem *POMIAR WERYFIKACYJNY* (mikrofon w tym samym miejscu).
3. *ZAPISZ PROFIL* — profil ma nazwę; projekty Cubase odwołują się do niego po nazwie.
4. Z subwooferem: zmierz L, P i SUB z kablem pętli; zakładka *PODZIAŁ SUB* pokazuje, jak SUB i monitory sumują się
   na podziale.

### 5.4 Odsłuch z korekcją — *MONITORING*

| Ustawienie | Kiedy |
|---|---|
| profil i *KOREKCJA POMIESZCZENIA* | zawsze w MONITOR |
| *A/B: BEZ KOREKCJI* | porównanie z tą samą głośnością |
| *TRYB PRACY* **NAGRANIE** | nagrania: zero opóźnienia (filtry IIR) |
| *TRYB PRACY* **MIKS** | miks: FIR, Cubase kompensuje opóźnienie; faza MIESZANA (48 ms, zalecana) albo LINIOWA (363 ms, mastering) |
| *BASS MANAGEMENT* | z subwooferem; podział najczęściej 80 Hz |

Wspólny zapas korekcji (np. −3 dB) oddaj gałką odsłuchu, nie wtyczką.

---

## 6. Cubase 15 Pro

### 6.1 Miks i odsłuch

1. **Szyna miksu**: instancja w **MIX** — ANALOG MACHINE, trafia do eksportu.
2. **Control Room**: *Studio → Audio Connections → Control Room*, dodaj monitor, w MixConsole w sekcji Control Room
   wstaw drugą instancję w **inserty monitora**, tryb **MONITOR**. Control Room nie trafia do eksportu miksu.
3. W tej instancji: profil korekcji, presety „Jak zabrzmi gdzie indziej” (telefon, laptop, głośnik BT, TV, samochód,
   słuchawki douszne, kuchnia mono), REFERENCE MATCH (utwór wzorcowy z wyrównaną głośnością LUFS).
4. **Subwoofer**: Cubase nie ma monitora 2.1. Użyj monitora **3.1** lub większego (tylko szyna z kanałem LFE wysyła bas
   do SUB) albo Standalone. Na szynie stereo działa korekcja L i P, bass management jest nieaktywny.
5. **Słuchawki**: trzecia instancja na wyjściu **Phones**, MONITOR, *HEADPHONE LAB* (rozdział 7).
6. **Profile odsłuchu**: *USTAWIENIA → PROFILE ODSŁUCHU* zapisuje cały odsłuch pod nazwą (*ZAPISZ OBECNE*); wczytujesz
   go tam albo z listy *PROFIL ODSŁUCHU…* w MONITORING. Wczytanie nie zmienia trybu MIX / MONITOR.

### 6.2 Dolby Atmos i ADM

Cubase Pro eksportuje miks Dolby Atmos jako ADM BWF (*Project → ADM Authoring for Dolby Atmos → Export ADM File*), ale go
nie importuje (import ma tylko Nuendo). Taki plik odsłuchasz w Mateo — rozdział 10.

---

## 7. Słuchawki — *HEADPHONE LAB*

1. Pobierz profil swoich słuchawek z AutoEQ (`… ParametricEQ.txt`, ten sam co dla Equalizer APO) albo plik `.csv`.
   Mikrofonem w studiu nie da się zmierzyć słuchawek tak, jak słyszy je ucho — potrzebny jest symulator ucha.
2. *ODSŁUCH NA SŁUCHAWKACH*, *IMPORTUJ PLIK…*, *KOREKCJA SŁUCHAWEK*.
3. *WIRTUALNA REŻYSERKA*: pomieszczenie (najlepiej *Twoja reżyserka*: wymiary i pomiar głośników z ACOUSTIC LAB),
   HRTF (model głowy albo własny plik SOFA), kąt głośników. Cubase kompensuje opóźnienie 2,7 ms.
4. Standalone: w *HEADPHONE LAB* wybierz parę wyjść słuchawek.

---

## 8. Analizator — *ANALYZER LAB*

Punkt pomiaru (MIKS albo WYJŚCIE), tryb FFT / RTA, okno i uśrednianie. Flat-top do odczytu poziomu sinusa,
Blackman-Harris do ogólnego widma. Projekt pamięta ustawienia. LUFS, LRA i True Peak (BS.1770) są w MONITORING
i REFERENCE MATCH.

---

## 9. SPATIAL LAB

### 9.1 AMBISONICS · SCENA I DEKODER

* **Cubase**: kanał Control Room (Main Mix albo monitor) w formacie Ambisonics (AmbiX, 1.–3. rząd), preset downmixu na
  ten sam format, M∞ jako insert, tryb **MONITOR**. Wyjścia: kanały układu w kolejności z SPATIAL LAB (np. 7.1.4:
  L P C LFE Lss Pss Lrs Prs Ltf Ptf Ltr Ptr) od pierwszego kanału — podłącz je w tej kolejności do wyjść karty.
  Słuchawki: przycisk **SŁUCHAWKI** (binauralnie, MagLS).
* **Dekoder**: *AllRAD* + *max-rE* to dobre ustawienie dla każdego układu; mapy pokazują, gdzie układ słabnie.
  Układ **Twój system (IMMERSIVE LAB)** dekoduje na zmierzone położenia głośników z profilu.
* **Scena testowa** (*SCENA TESTOWA ZAMIAST WEJŚCIA*, tylko MONITOR / Standalone): *Kierunki po kolei* sprawdza, czy każdy
  głośnik gra tam, gdzie powinien; *Pole rozproszone* — czy głośność jest równa ze wszystkich stron.
* **Plik Ambisonics** (4, 9 albo 16 kanałów; AmbiX, N3D albo FuMa) albo **program ADM** jako źródło sceny.
* Model głowy nie ma małżowiny; do oceny przód / tył i góry na słuchawkach wczytaj plik SOFA (np. SADIE II, MIT KEMAR).

### 9.2 IMMERSIVE LAB · KALIBRACJA (Standalone)

Do systemu ponad stereo (2.0 + SUB, 5.1 … 9.1.6).

1. Pętla zwrotna i kalibracja mikrofonu jak w rozdziale 5 (bez pętli nie ma odległości ani położeń).
2. Układ i wyjście każdego głośnika. Dziś: **2.0** (i **+ SUB**, gdy dojdzie). Po dokupieniu głośników zmień układ —
   ustawione wyjścia zostaną.
3. Mikrofon pionowo na wysokości uszu → **ZMIERZ: ŚRODEK**. Potem przesuń go o odstęp (domyślnie 25 cm; zmierz miarką
   i wpisz dokładnie) **w lewo**, **do przodu** i **w górę** (nad środkiem) — po każdym przesunięciu jeden klik.
4. Mapa: gdzie naprawdę stoją głośniki na tle zakresów ITU-R BS.2051; tabela: odległości, kąty, opóźnienia, poziomy.
   **WERYFIKACJA PRZEZ KALIBRACJĘ** sprawdza wynik (cel: ≤ 100 µs i ≤ 1 dB).
5. **UTWÓRZ PROFIL SYSTEMU** zapisuje i włącza profil (korekcja każdego głośnika po nazwie + położenia).
   **GRAJ PRZEZ CAŁY SYSTEM** — Standalone gra przez wszystkie głośniki (program na L / P, scena na cały system).
6. Głośnika, którego nie da się zlokalizować, położenie wpisujesz ręcznie (*RĘCZNIE*). Subwoofera się nie lokalizuje.

### 9.3 OBIEKTY / ADM · PROGRAM

1. *WCZYTAJ ADM BWF...* (eksport z Cubase, Nuendo albo renderera Dolby Atmos) i *ODSŁUCH PROGRAMU ADM*.
   Bez własnego pliku: *ZAPISZ SCENĘ TESTOWĄ ADM...* (16 s; od razu się wczytuje).
2. Plik gra z dysku na bieżąco (do 128 ścieżek), z każdą częstotliwością (przeliczenie w locie).
3. Gdzie gra:
   * Standalone z **GRAJ PRZEZ CAŁY SYSTEM** — obiekty bezpośrednio na zmierzone głośniki (przełącznik
     *BEZPOŚREDNIO NA GŁOŚNIKI SYSTEMU*; wyłączony = przez Ambisonics i dekoder systemu);
   * słuchawki — binauralnie; same L / P — przez dwa kardioidy;
   * Cubase — na kanale Ambisonics w Control Room (MONITOR).
4. Lista: pozycja każdego obiektu i kanału teraz, poziom, rozciągłość; **M** wycisza, **S** zostawia tylko wybrane.
   Mapa pokazuje ostatnie 2 s ruchu, pokój — widok z góry.
5. Opisane na liście, ale nie renderowane: wykluczenie stref, odniesienie do ekranu, rozbieżność, głębokość; *diffuse*
   gra jako dźwięk bezpośredni; typy Matrix i Binaural nie grają.

---

## 10. Bezpieczeństwo głośników

* Sygnał pomiarowy narasta stopniowo i nie przekracza ustawionych limitów poziomu (dB SPL i dBFS); **STOP (Esc)** wycisza go w 10 ms.
* Korekcja ma limit wzmocnienia i ogranicznik ochronny; profil z błędnymi wartościami nie wczyta się (komunikat po polsku).
* Zanim pierwszy raz włączysz korekcję albo cały system, ścisz odsłuch o 10–15 dB i podgłaśniaj stopniowo.

---

## 11. Sprawdzenie na Twoim sprzęcie

Testy programu przechodzą na symulowanej karcie i w symulowanych pokojach; tych rzeczy nie da się sprawdzić bez
Twojego sprzętu. Warto je zrobić raz, w tej kolejności:

| # | Sprawdzenie | Gdzie | Dobrze, gdy |
|---|---|---|---|
| 1 | RME przez ASIO (zmienna MATEO_ASIO) albo WASAPI | USTAWIENIA | karta widoczna, dźwięk bez trzasków przy Twoim zwykłym buforze |
| 2 | Test pętli przez A16 | USTAWIENIA | wynik powtarza się co do próbki w 3 próbach |
| 3 | Plik Sonarworks TXT | ACOUSTIC LAB | wczytuje się, krzywa wygląda jak w programie Sonarworks |
| 4 | Kalibracja dB SPL | ACOUSTIC LAB | po kalibracji szum różowy na innym poziomie: program i miernik SPL różnią się o ≤ 1 dB |
| 5 | Pomiar L / P w 3–5 pozycjach | ACOUSTIC LAB | pomiar weryfikacyjny bliżej krzywej docelowej niż przed korekcją |
| 6 | Cubase: insert Control Room w MONITOR | MONITORING | eksport miksu identyczny z korekcją i bez niej |
| 7 | TotalMix Loopback | USTAWIENIA → DŹWIĘK SYSTEMOWY | dźwięk z Windows gra w Standalone raz, z korekcją |
| 8 | Słuchawki z AutoEQ | HEADPHONE LAB | plik się wczytuje, korekcja słyszalna i bez przesterowań |
| 9 | Eksport ADM z Cubase | OBIEKTY / ADM | wczytuje się; obiekty i łoże na liście; kanały łoża mają etykiety (tabela definicji wspólnych nie była jeszcze sprawdzona na pliku z Cubase) |
| 10 | Gdy dojdzie SUB / kolejne głośniki | IMMERSIVE LAB | weryfikacja ≤ 100 µs i ≤ 1 dB |

---

## 12. Gdy coś nie działa

| Objaw | Przyczyna i rada |
|---|---|
| Cubase widzi dwie wtyczki albo starą nazwę | usuń *Mateo Engineering Studio Pro.vst3*, *Rescan* |
| W Standalone brak ASIO | kompilacja bez SDK — zmienna MATEO_ASIO = ON (rozdział 2) albo Windows Audio |
| Odsłuch nic nie zmienia | instancja w MIX — przełącz na MONITOR; przy eksporcie offline odsłuch jest wyłączony celowo |
| Brak basu w SUB w Cubase | szyna stereo — potrzebny monitor 3.1+ (rozdział 6.1) albo Standalone |
| „Brak testu pętli” w IMMERSIVE LAB | bez pętli nie ma odległości i położeń — zrób test (rozdział 4) |
| Dźwięk Windows słychać podwójnie | wyjście Windows gra na monitory — wybierz parę, która na nie nie gra |
| Plik ADM: „brak bloku axml - to nie jest plik ADM BWF” | to zwykły WAV — w Cubase użyj *Export ADM File* |
| Plik ADM: „kanał … nie jest opisany w pliku” | plik odwołuje się do definicji wspólnej spoza tabeli programu — ten kanał nie gra; prześlij fragment pliku (sam blok axml), dopiszę definicję |
| Licznik „niedobory” w OBIEKTY / ADM rośnie | dysk nie nadąża z odczytem — skopiuj plik na dysk SSD |
| Projekt nie znajduje profilu | profile zapisują się po nazwie na tym komputerze; na innym użyj *EKSPORTUJ KOREKCJĘ… / SŁUCHAWKI… / EKSPORTUJ…* i na drugim komputerze *IMPORTUJ…* (*USTAWIENIA → PROFILE ODSŁUCHU*) |

---

## 13. Słowniczek

| Pojęcie | Znaczenie |
|---|---|
| MIX / MONITOR | tryb instancji: dźwięk do eksportu / tylko odsłuch |
| NAGRANIE / MIKS | korekcja bez opóźnienia (IIR) / dokładniejsza z opóźnieniem (FIR) |
| pętla zwrotna (loopback) | kabel wyjście → wejście karty; mierzy opóźnienie karty |
| profil korekcji | zapisana korekcja głośników (po nazwach), opcjonalnie z ich położeniami |
| AllRAD, max-rE | sposób dekodowania Ambisonics na głośniki i wagi rzędów, które skupiają energię |
| MagLS | dekoder binauralny dopasowujący fazę nisko, a wysoko tylko amplitudę |
| ADM BWF | plik WAV / BW64 z metadanymi obiektów (ITU-R BS.2076 / BS.2088), np. eksport Dolby Atmos |
| VBAP | panoramowanie obiektu między trzema najbliższymi głośnikami |
| BS.2051 | norma ITU układów głośników (zakresy położeń) |
