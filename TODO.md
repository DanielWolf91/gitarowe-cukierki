# Gitarowe Cukierki — Master Backlog (TODO)

Statusy: `Todo` · `In Progress` · `Blocked` · `Done`

**Priorytet: Windows.** Zadania Androida i ewentualnego iOS są odłożone do osobnej decyzji; bieżące prace i testy skupiają się na aplikacji Windows.

## P0 — Aplikacja Windows i silnik Real-Time C++20
- [x] P0-001 Zbudować modułową strukturę CMake (`dsp_core`, `ir_engine`, `neural_capture`, `tone3000_client`, `midi_engine`, `vst_host`) z testami `ctest`. *(Done — zweryfikowano kompilację Desktop i wariant Portable Android bez hosta VST3)*
- [x] P0-002 Wdrożyć bezpieczny wątkowo graf sygnałowy `SignalChainGraph`, wygładzanie parametrów `ParameterSmoother`, ochronę FTZ/DAZ oraz kalibrację wejścia w `dBu`. *(Done — 1.40% CPU @ 48 kHz / 64 próbki)*
- [x] P0-003 Przygotować dwuslotowy mechanizm bezszwowego przełączania scen (*Gapless Scene Crossfade*) bez alokacji w wątku audio. *(Done — test ciągłości 440 Hz bez kliknięć zaliczony)*
- [ ] P0-004 Podpiąć warstwę Audio I/O Windows (JUCE 8: WASAPI, ewentualnie ASIO) z panelem wyboru interfejsu, bufora (16–512 próbek) i miernikiem latencji round-trip. *(W toku — aplikacja JUCE z wyborem urządzenia i bufora, presetem Studio Crunch, miernikami oraz danymi o latencji ze sterownika. Pozostały pomiar pętli i weryfikacja na Windows.)*
- [ ] P0-005 Doprowadzić aplikację Windows do pełnej zgodności z `docs/ui-mockup.html`. *(W toku — działają ustawienia urządzeń, podstawowy tor, Dual IR, pasek toru, lokalne presety z NAM, tuner i metronom. Pozostały import własnych IR, dodatkowe efekty, MIDI i AI Capture.)*
- [x] P0-006 Udostępnić główną zakładkę Tor sygnałowy. [Zaakceptowany edytor](docs/signal-chain-editor-mockup.html) działa w Windows z kolejnością, omijaniem bloków, efektami Overdrive, Delay i Reverb oraz zapisem w presetach. Kompilację Windows x64 i działanie toru sprawdzono automatycznie. Odsłuch przez fizyczny interfejs pozostaje do sprawdzenia.
- [x] P0-007 Podłączyć tuner do surowego wejścia i metronom do wyjścia audio z tempem TAP. *(Testy wykrywania nut, odstępów kliku i panelu oraz kompilacja Windows x64 przeszły. Zmiany czekają na kolejną paczkę.)*
- [x] P0-008 Rozbudować bramkę DI o regulację reakcji, tłumienia i histerezy oraz miernik redukcji. *(Testy DSP i panelu wraz z odczytem starszych presetów przeszły. Kompilacja aplikacji i paczka czekają na zgodę użytkownika.)*
- [x] P0-009 Dodać Delay Digital, Tape i Ping-Pong oraz Reverb Room, Plate i Hall. *(Sprawdzono reakcję na impuls, panoramę echa, panel i zgodność presetów. Kompilacja aplikacji i paczka czekają na zgodę użytkownika.)*

## P1 — Efekty Gitarowe i Basowe Klasy Studio (`guitar-bass-dsp-fx`)
- [x] P1-001 Wdrożyć adaptacyjną bramkę szumów z histerezą sterowaną bezpośrednio z surowego sygnału DI (sidechain przed przesterami). *(Done — `DiHysteresisNoiseGate` + testy jednostkowe)*
- [ ] P1-002 Rozszerzyć moduł `OverdriveAdaaNode` (ADAA 1. rzędu już działa) o wielokrotny Oversampling (2x/4x/8x Minimum-Phase Live i Linear-Phase Studio) oraz ADAA 2. rzędu.
- [x] P1-003 Wdrożyć spójny fazowo crossover basowy Linkwitz-Riley 4. rzędu (Split-Band Parallel Bass: 0.00 dB odchyłki rekonstrukcji). *(Done — `BassLinkwitzRileyCrossover`)*
- [ ] P1-004 Dodać kompresory studyjne (FET 76 Peak Catcher + Optical 2A Leveller) oraz precyzyjny 10-pasmowy/parametryczny korektor EQ.
- [ ] P1-005 Dodać Polifoniczny Pitch Shifter / Drop Tuner (-12 do +12 półtonów, niska latencja) oraz Wah sterowany pedałem ekspresji.
- [ ] P1-006 Dodać przestrzenne efekty stereo Post-FX (Delay z Tap Tempo/Ducking oraz Reverb Plate/Hall/Shimmer) z obsługą *Spillover*.

## P2 — Silnik Zewnętrznych IR i Studio Tworzenia Własnych IR (`ir-engine-and-creator`)
- [ ] P2-001 Wdrożyć loader plików `.wav` (16/24/32-bit float, 44.1–96 kHz) z wysokiej klasy resamplingiem Sinc.
- [ ] P2-002 Rozbudować `ZeroLatencyCabIrNode` o długi ogon FFT (Non-Uniform Partitioned Convolution do 500 ms przy 0 próbek latencji).
- [ ] P2-003 Zbudować kompletny mikser Dual IR wykorzystujący detektor `analyzePhaseAlignment`. *(W toku — oba wbudowane mikrofony mają własne IR, płynne przejście środek–krawędź, odległość, poziom, panoramę, wyciszenie i zmianę polaryzacji. Pozostało automatyczne wyrównanie fazy, import IR i weryfikacja przez fizyczny interfejs Windows.)*
- [ ] P2-004 Podpiąć wdrożony silnik `FarinaIrCreator` (sweep wykładniczy + filtr odwrotny + ekstrakcja liniowego IR) pod pełną dekonwolucję FFT i interfejs kreatora pomiarowego.
- [ ] P2-005 Dodać post-processing wygenerowanych IR (kontrola SNR, konwersja minimum-phase, eksport `.wav` z hashem `ir-content-v1:`).

## P3 — Moduł Uczenia Brzmienia AI Capture (`neural-capture-tone3000`)
- [ ] P3-001 Zintegrować silniki `NeuralAmpModelerCore` i `RTNeural`. *(W toku — Windows używa NeuralAmpModelerCore z obsługą NAM A2 w torze mono przy zgodnej częstotliwości urządzenia. Pozostały resampling, kalibracja wejścia i dalsze silniki.)*
- [ ] P3-002 Zbudować kreator połączeń Re-Ampingu z automatycznym pomiarem latencji pętli i walidacją poziomów.
- [ ] P3-003 Przygotować sygnał treningowy oraz pipeline uczenia PyTorch z raportowaniem metryki `ToneCaptureAnalyzer::evaluateCaptureEsr` na żywo przez IPC.
- [ ] P3-004 Dodać ślepy odsłuch A/B na żywo (Wzmacniacz w pętli vs Wytrenowany Model AI z wyrównaniem LUFS).
- [ ] P3-005 Wdrożyć parametryczne modele warunkowe (Conditioned Multi-Knob Capture dla kostek overdrive z płynną gałką Gain/Tone).

## P4 — Integracja z Portalem TONE3000 i Tone2Vec (`neural-capture-tone3000`)
- [ ] P4-001 Podpiąć logowanie i katalog TONE3000. *(W toku — aplikacja Windows używa Device Flow z Publishable Key, otwiera aktywację w przeglądarce i wyszukuje brzmienia NAM A2. Sesja działa w pamięci. Pozostały weryfikacja z rzeczywistym kontem, wznowienie sesji i osobny przepływ z PKCE.)*
- [ ] P4-002 Wdrożyć wybór i ładowanie modeli TONE3000. *(W toku — Windows pobiera model NAM A2 do toru, zapisuje go lokalnie z presetem i przywraca bez logowania. Pozostał test pobierania na koncie TONE3000 oraz przepływy `prompt=select_tone` i `prompt=load_tone`.)*
- [ ] P4-003 Zsynchronizować bibliotekę użytkownika (`/tones/favorited`, `/downloaded`, `/created`, `/trending`, `/latest`) z lokalnym cache offline.
- [ ] P4-004 Wdrożyć skaner dyskowy rozpoznający lokalne pliki `.nam` i `.wav` po hashu zawartości (`GET /api/v1/models/lookup?content_hash=...`).
- [ ] P4-005 Wdrożyć **Wyszukiwanie Brzmienia Dźwiękiem (Tone2Vec Search-by-Audio)**: wysyłka 2–30 s próbki WAV do `POST /api/v1/embeddings` i dobór najbliższych brzmień z `POST /api/v1/models/similar`.

## P5 — Hosting Zewnętrznych Wtyczek VST3 i Most Portable (`midi-stage-performance`)
- [ ] P5-001 Wdrożyć skaner zewnętrznych wtyczek VST3 w odizolowanym procesie potomnym.
- [ ] P5-002 Podpiąć `juce::AudioPluginInstance` do `ExternalVst3HostNode` wraz z kompensacją opóźnienia PDC w ścieżkach równoległych.
- [ ] P5-003 Dodać funkcję **Freeze Block to Portable `.nam`** (offline re-amp bloku VST3 na prywatny użytek do przeniesienia presetu na Androida).

## P6 — Kontrolery MIDI, BLE-MIDI i Scena Live (`midi-stage-performance`)
- [ ] P6-001 Podpiąć fizyczne wejścia/wyjścia OS MIDI i Android BLE-MIDI pod bezblokadową kolejkę `LockFreeMidiQueue` oraz zegar MIDI Clock.
- [ ] P6-002 Połączyć system **1-Click MIDI Learn** (`MidiParameterBinding`) i `ExpressionAutoEngage` z drzewem parametrów UI oraz hostowanymi wtyczkami VST3.
- [ ] P6-003 Dodać dwukierunkowy feedback LED na wyjścia MIDI kontrolerów podłogowych.
- [ ] P6-004 Wdrożyć tryb koncertowy **Stage Live & Safe Mode**.

## P7 — Nowoczesny Interfejs 60/120 FPS i Narzędzia Gitarzysty
- [ ] P7-001 Zbudować widok **Stage Rig** 60/120 FPS (poziomy łańcuch drag-and-drop, double-tap bypass, animowane mierniki dBu/LUFS i fazy).
- [ ] P7-002 Wdrożyć ultraszybki **Tuner Stroboskopowy / Polifoniczny** (+/- 0.1 centa).
- [ ] P7-003 Dodać **Stereo Looper**, inteligentny Metronom oraz odtwarzacz podkładów ze zmianą tempa i tonacji.

## P8 — Aplikacja Mobilna Android (odłożona; wymaga osobnej decyzji)
- [ ] P8-001 Skonfigurować build Android NDK (`arm64-v8a`) z biblioteką Google **Oboe** (AAudio Low-Latency).
- [ ] P8-002 Wdrożyć obsługę interfejsów audio USB-C oraz bezprzewodowych kontrolerów nożnych **BLE-MIDI**.
- [ ] P8-003 Przygotować dotykowy interfejs Androida ze wspólnym formatem presetów `.gcpreset`.

## P9 — Optymalizacja SIMD, Benchmarki Audio i Jakość Produkcyjna
- [ ] P9-001 Wprowadzić wektoryzację AVX2 / ARM NEON w konwolucji, oversamplingu i inferencji neuronowej.
- [ ] P9-002 Rozszerzyć zestaw `ctest` o pomiar THD+N i tłumienia aliasingu > 80 dB.
- [ ] P9-003 Przeprowadzić testy obciążeniowe 24h (soak tests) i odporności na hot-unplug interfejsu audio/MIDI.
