# Gitarowe Cukierki — Master Backlog (TODO)

Statusy: `Todo` · `In Progress` · `Blocked` · `Done`

## P0 — Fundament Wieloplatformowy i Silnik Real-Time C++20
- [ ] P0-001 Zbudować modułową strukturę CMake (`dsp_core`, `ir_engine`, `neural_capture`, `tone3000_client`, `midi_engine`, `vst_host`) z testami `ctest`.
- [ ] P0-002 Wdrożyć bezpieczny wątkowo graf sygnałowy `SignalChainGraph`, wygładzanie parametrów `ParameterSmoother`, ochronę FTZ/DAZ oraz kalibrację wejścia w `dBu`.
- [ ] P0-003 Przygotować dwuslotowy mechanizm bezszwowego przełączania scen (*Gapless Scene Crossfade*) bez alokacji w wątku audio.
- [ ] P0-004 Podpiąć warstwę Audio I/O Desktop (ASIO/WASAPI/CoreAudio/ALSA/JACK) z panelem wyboru interfejsu, bufora (16–512 próbek) i miernikiem latencji round-trip.

## P1 — Efekty Gitarowe i Basowe Klasy Studio (`guitar-bass-dsp-fx`)
- [ ] P1-001 Wdrożyć adaptacyjną bramkę szumów z histerezą sterowaną bezpośrednio z surowego sygnału DI (sidechain przed przesterami).
- [ ] P1-002 Zaimplementować moduł Oversamplingu (2x/4x/8x, tryby Minimum-Phase Live i Linear-Phase Studio) oraz nieliniowe kostki Overdrive/Boost z ADAA 1./2. rzędu.
- [ ] P1-003 Wdrożyć spójny fazowo crossover basowy Linkwitz-Riley 4. rzędu (Split-Band Parallel Bass: czysty skompresowany sub + przesterowana góra).
- [ ] P1-004 Dodać kompresory studyjne (FET 76 Peak Catcher + Optical 2A Leveller) oraz precyzyjny 10-pasmowy/parametryczny korektor EQ.
- [ ] P1-005 Dodać Polifoniczny Pitch Shifter / Drop Tuner (-12 do +12 półtonów, niska latencja) oraz Wah sterowany pedałem ekspresji.
- [ ] P1-006 Dodać przestrzenne efekty stereo Post-FX (Delay z Tap Tempo/Ducking oraz Reverb Plate/Hall/Shimmer) z obsługą *Spillover*.

## P2 — Silnik Zewnętrznych IR i Studio Tworzenia Własnych IR (`ir-engine-and-creator`)
- [ ] P2-001 Wdrożyć loader plików `.wav` (16/24/32-bit float, 44.1–96 kHz) z wysokiej klasy resamplingiem Sinc.
- [ ] P2-002 Zaimplementować niejednorodną konwolucję partycjonowaną FFT o **zerowej latencji dodatkowej** (0 próbek opóźnienia bloku czołowego).
- [ ] P2-003 Zbudować mikser Dual IR z automatycznym wyrównaniem fazy i czasu przelotu (cross-correlation), filtrami HPF/LPF i rezonansem kolumny.
- [ ] P2-004 Wdrożyć **Kreator Własnych IR**: generator wykładniczego sweepu sinusoidalnego Fariny + filtr odwrotny i dekonwolucja FFT z odrzuceniem zniekształceń nieliniowych.
- [ ] P2-005 Dodać post-processing wygenerowanych IR (kontrola SNR, przycinanie ciszy czołowej, konwersja opcjonalna minimum-phase, okno zanikania Tukey/Hann, eksport `.wav` + hash `ir-content-v1:`).

## P3 — Moduł Uczenia Brzmienia AI Capture (`neural-capture-tone3000`)
- [ ] P3-001 Zintegrować silnik inferencji C++ `NeuralAmpModelerCore` (obsługa NAM A1, **A2** oraz **A2-Lite**) i `RTNeural` z optymalizacją SIMD (AVX2 / ARM NEON).
- [ ] P3-002 Zbudować kreator połączeń Re-Ampingu z automatycznym pomiarem latencji pętli co do ułamka próbki (sub-sample impulse cross-correlation) i walidacją poziomów.
- [ ] P3-003 Przygotować sygnał treningowy (sweep + transjenty + dynamika) oraz lokalny/zdalny pipeline uczenia PyTorch z raportowaniem krzywej straty na żywo przez IPC.
- [ ] P3-004 Dodać walidację jakości modelu: metryka **ESR (Error-to-Signal Ratio)** z pre-emfazą wysokich tonów oraz natychmiastowy ślepy odsłuch A/B (Wzmacniacz vs Model AI).
- [ ] P3-005 Wdrożyć parametryczne modele warunkowe (Conditioned Multi-Knob Capture dla kostek overdrive z płynną gałką Gain/Tone).

## P4 — Integracja z Portalem TONE3000 i Tone2Vec (`neural-capture-tone3000`)
- [ ] P4-001 Zaimplementować autoryzację OAuth 2.0 + PKCE (S256) z lokalnym callbackiem loopback na Desktopie, deep-linkiem na Androidzie oraz Device Flow (kod QR RFC 8628).
- [ ] P4-002 Wdrożyć przepływy `prompt=select_tone` (`architecture=2`, `calibrated=true`, `preview=true`) i `prompt=load_tone` (automatyczne zastępowanie usuniętych/prywatnych modeli w presetach).
- [ ] P4-003 Zsynchronizować bibliotekę użytkownika (`/tones/favorited`, `/downloaded`, `/created`, `/trending`, `/latest`) z lokalnym cache offline i bezpiecznym odświeżaniem tokenów.
- [ ] P4-004 Wdrożyć identyfikację lokalnych plików `.nam` i `.wav` po hashu zawartości (`GET /api/v1/models/lookup?content_hash=...`).
- [ ] P4-005 Wdrożyć **Wyszukiwanie Brzmienia Dźwiękiem (Tone2Vec Search-by-Audio)**: wysyłka 2–30 s próbki WAV do `POST /api/v1/embeddings` i dobór najbliższych brzmień z `POST /api/v1/models/similar`.

## P5 — Hosting Zewnętrznych Wtyczek VST3 i Most Portable (`midi-stage-performance`)
- [ ] P5-001 Wdrożyć skaner zewnętrznych wtyczek VST3 w odizolowanym procesie potomnym (crash wtyczki nie zamyka Gitarowych Cukierków).
- [ ] P5-002 Opakować instancje VST3 w węzeł `IAudioNode` z otwieraniem natywnego okna GUI wtyczki i automatyczną kompensacją opóźnienia PDC w ścieżkach równoległych.
- [ ] P5-003 Dodać funkcję **Freeze Block to Portable `.nam`** (offline re-amp bloku wzmacniacza/przesteru na użytek własny w celu przeniesienia presetu na Androida).

## P6 — Kontrolery MIDI, BLE-MIDI i Scena Live (`midi-stage-performance`)
- [ ] P6-001 Wdrożyć bezblokadowy router MIDI obsługujący wiele wejść jednocześnie, zegar MIDI Clock (Tap Tempo) oraz Program Change / Control Change.
- [ ] P6-002 Dodać błyskawiczny system **1-Click MIDI Learn** (tryby Toggle, Momentary, Continuous, zakresy Min/Max, krzywe ekspresji) dla parametrów natywnych i hostowanych VST3.
- [ ] P6-003 Dodać kalibrację pedałów ekspresji z funkcją Auto-Engage dla kaczki (Wah) i Pitch Whammy oraz dwukierunkowy feedback LED dla kontrolerów MIDI.
- [ ] P6-004 Wdrożyć tryb koncertowy **Stage Live & Safe Mode** (widok setlisty, wielkie przyciski scen A/B/C/D, blokada edycji na scenie).

## P7 — Nowoczesny Interfejs 60/120 FPS i Narzędzia Gitarzysty
- [ ] P7-001 Zaprojektować główny widok **Stage Rig** (poziomy łańcuch drag-and-drop, double-tap bypass, animowane mierniki wejścia/wyjścia i korelacji fazy).
- [ ] P7-002 Wdrożyć ultraszybki **Tuner Stroboskopowy / Polifoniczny** (+/- 0.1 centa, stroje alternatywne i Drop, kompensacja menzury/Buzz Feiten).
- [ ] P7-003 Dodać moduł ćwiczeniowy: **Stereo Looper** synchronizowany do metronomu/MIDI, inteligentny Metronom oraz odtwarzacz podkładów (zmiana tempa i tonacji bez zmiany barwy + separacja stemów).

## P8 — Aplikacja Mobilna Android
- [ ] P8-001 Skonfigurować build Android NDK (`arm64-v8a`) kompilujący wspólne moduły C++20 z flagami NEON i biblioteką Google **Oboe** (AAudio Low-Latency).
- [ ] P8-002 Wdrożyć obsługę zewnętrznych interfejsów audio USB-C (tryb ekskluzywny / niskolatencyjny) oraz bezprzewodowych kontrolerów nożnych **BLE-MIDI**.
- [ ] P8-003 Przygotować responsywny interfejs dotykowy Androida ze wspólnym formatem presetów `.gcpreset` i synchronizacją z TONE3000.

## P9 — Optymalizacja SIMD, Benchmarki Audio i Jakość Produkcyjna
- [ ] P9-001 Wprowadzić wektoryzację AVX2 / NEON w gorących pętlach konwolucji, oversamplingu i sieci neuronowych.
- [ ] P9-002 Zbudować zautomatyzowany zestaw testów jakości dźwięku (pomiar THD+N, tłumienia aliasingu > 80 dB, spójności fazowej crossovera i braku kliknięć przy zmianie scen).
- [ ] P9-003 Przeprowadzić testy obciążeniowe 24h (soak tests) pod kątem wycieków pamięci, stabilności hosta VST3 i odporności na odłączenie interfejsu audio / kabla MIDI w trakcie gry.
