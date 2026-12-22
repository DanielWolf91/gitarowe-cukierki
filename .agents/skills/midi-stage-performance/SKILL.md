---
name: midi-stage-performance
description: >-
  Obsługa zewnętrznych kontrolerów MIDI (USB, DIN, Android BLE-MIDI), systemu
  1-Click MIDI Learn, pedałów ekspresji, zegara MIDI Clock / Tap Tempo,
  bezszwowego przełączania scen (gapless switching + spillover) oraz
  izolowanego hostingu zewnętrznych wtyczek VST3 z kompensacją PDC i zamrażaniem
  do przenośnego capture. Używaj przy funkcjach koncertowych, MIDI i VST3.
---

# MIDI Controllers, Live Stage & Hybrid VST3 Host Skill

## Kiedy Używać
- Rozwój `modules/midi_engine` (mapowanie kontrolerów nożnych MIDI, pedałów ekspresji, Tap Tempo, dwukierunkowy feedback LED, BLE-MIDI na Androidzie).
- Implementacja przełączania presetów i scen na żywo bez przerw i trzasków (*Gapless Switching + Spillover*).
- Rozwój `modules/vst_host` (bezpieczne skanowanie i uruchamianie zewnętrznych wtyczek VST3 innych producentów na Desktopie oraz funkcja *Freeze to Portable Capture* pod Androida).

## Kroki Implementacji

### 1. Bezblokadowy Silnik MIDI i BLE-MIDI (Desktop + Android)
- Zbieraj komunikaty ze wszystkich aktywnych wejść MIDI (USB, interfejs audio DIN-5, bezprzewodowe listwy Bluetooth LE MIDI, np. M-VAVE Chocolate, Morningstar MC6/MC8, MIDI Captain) i wpisuj je ze znacznikiem czasu do **kolejki lock-free SPSC**.
- Wewnątrz `processBlock()` przetwarzaj zdarzenia MIDI z dokładnością co do próbki (`sampleOffset` w obrębie bufora), dzięki czemu szybkie uderzenia Whammy/Wah i przełączanie kostek mają minimalny jitter.
- **Zegar MIDI Clock i Tap Tempo**:
  - Filtruj przychodzące impulsy `0xF8` (24 PPQN) filtrem ruchomej średniej / pętlą PLL, aby wahania transmisji BLE-MIDI nie powodowały odstrajania („pływania” wysokości dźwięku) w analogowym/taśmowym Delayu.
  - Przycisk *Tap Tempo* zliczaj z ostatnich 3–4 uderzeń z automatycznym resetem okna po `2.5 s` bezczynności.

### 2. System 1-Click MIDI Learn i Pedały Ekspresji
- Każdy parametr w grafie (natywny oraz wyeksponowany parametr hostowanej wtyczki VST3), bypass bloku, wybór Sceny (`A–H`), Tuner Mute oraz transport Loopera (`Rec / Play / Overdub / Undo / Stop`) można uzbroić w tryb **MIDI Learn**:
  - **Tryby przełączników CC**:
    - *Toggle (Latching)* — kontrolery wysyłające `CC=127` przy każdym naciśnięciu zmieniają stan ON/OFF.
    - *Momentary* — efekt aktywny tylko podczas trzymania przycisku nożnego (np. chwilowy * Pitch Dive*, *Freeze Reverb* lub *Killswitch*).
    - *Explicit Value* — standardowe `0–63 = OFF`, `64–127 = ON`.
  - **Kalibracja Pedału Ekspresji i Auto-Engage**:
    - Kreator zapisuje fizyczne `rawMin` i `rawMax` pedału (wiele pedałów osiąga tylko zakres `8–119`), dodaje martwą strefę `2%` na krańcach oraz krzywą odpowiedzi (`Linear`, `Audio Log`, `S-Curve`) i zakres docelowy parametru (`minVal` ↔ `maxVal`).
    - **Auto-Engage dla Wah/Whammy**: poruszenie pedału powyżej pozycji pięty (`> 5%`) automatycznie włącza kostkę Wah; zatrzymanie pedału w pozycji spoczynkowej (`< 3%`) na konfigurowalny czas (`150–600 ms`) płynnie ją omija (crossfade 10 ms).
  - **Dwukierunkowy Feedback MIDI Out**:
    - Po zmianie presetu lub kliknięciu kostki myszą/dotykiem wyślij zmapowane komunikaty CC/PC na wyjście MIDI kontrolera, aby diody LED na fizycznym sterowniku na podłodze zawsze pokazywały prawdziwy stan rigu!

### 3. Bezszwowe Przełączanie Scen i Presetów (Zero-Gap & Spillover)
- **Sceny wewnątrz Presetu (zalecane na koncert — 0.0 ms narzutu)**:
  - Jeden preset ma **4–8 Scen** (np. *1: Clean Intro, 2: Crunch Rhythm, 3: Heavy Riff, 4: Solo Lead*).
  - Zmiana sceny nie niszczy ani nie alokuje węzłów — atomowo przełącza stany bypassu (z rampą crossfade `5 ms`) oraz docelowe wartości dowolnych parametrów (Gain, Delay Mix, Master Boost +3 dB na solo), zachowując pełny *Spillover* pogłosów i delayów!
- **Zmiana Całego Presetu (`Program Change`)**:
  - Ładowanie nowego modelu `.nam`, plików IR czy stanu wtyczki odbywa się na wątku tła do drugiego slotu grafu (`StagingGraph`).
  - Dopiero po zakończeniu `prepare()` i rozgrzaniu buforów wątek audio wykonuje **equal-power crossfade (`5–10 ms`)** ze starego grafu na nowy — gitarzysta nigdy nie słyszy ciszy ani trzasku!
- **Stage Safe Mode**:
  - Przytrzymanie kłódki przez `2 s` blokuje przeciąganie kostek, kręcenie gałkami na ekranie dotykowym i otwieranie menu, zostawiając wyłącznie wielkie przyciski Scen, Tuner oraz reakcję na MIDI.

### 4. Izolowany Hosting Zewnętrznych Wtyczek VST3 i Most Android
- Cały kod hosta VST3 musi znajdować się w `modules/vst_host` pod warunkiem `#if GC_ENABLE_DESKTOP_VST_HOST`, tak aby kompilacja Android NDK nie widziała żadnych zależności od formatu VST3.
- **Skanowanie Out-of-Process**: skanuj zainstalowane na dysku wtyczki VST3 w osobnym procesie roboczym — jeśli wadliwa wtyczka zewnętrzna ulegnie awarii (segfault / problem z iLok), główna aplikacja zapisuje ją na czarnej liście i działa dalej bez zakłóceń.
- **Kompensacja Opóźnień (PDC)**: odczytuj `getLatencySamples()` z hostowanej wtyczki VST3; jeśli wtyczka pracuje w jednej z dwóch równoległych ścieżek (np. Ścieżka A: zewnętrzny wzmacniacz VST3 o latencji `32` próbek, Ścieżka B: natywny tor basowy `0` próbek), automatycznie wstaw linię opóźniającą `32` próbki w Ścieżce B, by zachować spójność fazową!
- **Freeze VST3 Block to Portable `.nam`**: umożliw wyrenderowanie offline sygnału pobudzającego przez pojedynczy blok wzmacniacza/przesteru VST3 (na prywatny użytek posiadacza licencji), wytrenowanie modelu `A2-Lite` i automatyczne podpięcie go jako fallbacku mobilnego przy eksporcie presetu na Androida.

## Weryfikacja
- Test zmiany scen pod obciążeniem ciągłej fali sinusoidalnej `440 Hz`: różnica drugiej pochodnej sygnału na granicy przełączenia nie może wykazać skoku nieciągłości (brak kliknięcia > `-70 dBFS`).
- Test kolejki MIDI: wysłanie 1000 komunikatów CC pedału ekspresji w losowych offsetach próbek nie może wywołać żadnej alokacji pamięci ani wyścigu danych (TSan / testy wielowątkowe).
