---
name: gitarowe-cukierki
description: >-
  Projektuj, rozwijaj, optymalizuj i testuj wieloplatformową aplikację
  gitarowo-basową Gitarowe Cukierki (Standalone + Host VST3 + Android)
  inspirowaną jakością Neural DSP i ekosystemem TONEX 2. Używaj przy
  architekturze silnika audio C++20/JUCE/Oboe, torze sygnałowym, UX/UI
  60/120 FPS, strategii rynkowej problem-solver, roadmapie modułów oraz
  koordynacji podsystemów DSP, IR, AI Capture, TONE3000 i MIDI.
---

# Gitarowe Cukierki — Master Architecture & Product Skill

## Bieżący kierunek

Najpierw rozwijaj aplikację na **Windows** i sprawdzaj jej działanie na tej platformie. Android i iOS są odłożone do osobnej decyzji. Zachowuj możliwość późniejszego wykorzystania przenośnego rdzenia C++20, lecz nie traktuj implementacji mobilnej jako wymagania bieżących zadań.

## Misja Produktu

Tworzysz flagową, nowoczesną i bezkompromisową brzmieniowo platformę dla gitarzystów i basistów (**Desktop Standalone + VST3 Host/Plugin + docelowo Android**).
Poziomem odniesienia są:
- **Neural DSP** — natychmiastowa odpowiedź dynamiczna („czucie pod palcami”), studyjna czystość przesterów bez cyfrowego aliasingu, bocznikowana z surowego DI bramka szumów, dopracowany w każdym pikselu nowoczesny interfejs 60/120 FPS.
- **TONEX 2** — kompletny ekosystem AI Tone Models, czytelny poziomy łańcuch sygnałowy *Stage Rig*, przełączanie scen ze *spilloverem* ogonów pogłosu/delaya, *Safe Mode* na scenę oraz błyskawiczne odkrywanie brzmień społeczności.

Nie kopiuj zastrzeżonych znaków towarowych, chronionych grafik ani zamkniętego kodu innych firm. Twórz autorskie, lepsze inżynieryjnie rozwiązania i stosuj bezpieczne nazewnictwo modeli inspirowanych sprzętem (np. *Green Drive 808*, *Brit 800 Lead*, *Dark Sub B7*).

## Jak Podbijamy Rynek — 5 Filarów „Problem Solver” (Nasze Nisze)

Każda funkcja musi rozwiązywać realną frustrację współczesnych gitarzystów i basistów:

1. **Precyzyjna Kalibracja Gain-Staging w dBu (Koniec ze złym wysterowaniem modeli)**
   - Największa bolączka użytkowników NAM i profili AI: ten sam model na różnych interfejsach audio ma zupełnie inny gain.
   - Aplikacja przechowuje bazę maksymalnego poziomu wejściowego popularnych interfejsów (np. Focusrite Scarlett +12.5 dBu, Audient iD +12 dBu, Motu M2 +16 dBu, UA Apollo +20.2 dBu) i automatycznie kompensuje wzmocnienie przed modelem AI (`input_calibration_dbu`).
2. **Hybrydowy Standalone bez otwierania DAW**
   - Łączymy w jednym ultraniskolatencyjnym grafie: autorskie bloki C++ DSP + otwarte modele `.nam` (Architektura A2 i A2-Lite) + mikser Dual IR + **zewnętrzne wtyczki VST3 innych producentów** z automatyczną kompensacją opóźnień (PDC).
3. **Tone2Vec „Znajdź Brzmienie z Nagrania” + Porządek w Bibliotece**
   - Zamiast przekopywać tysiące plików o nieczytelnych nazwach, użytkownik wrzuca 4–15 sekund nagrania gitary/basu, a integracja z **TONE3000 Tone2Vec** (`tone2vec-128-v1`) znajduje najbliższe brzmieniowo modele NAM A2. Lokalne pliki `.nam` i `.wav` są automatycznie rozpoznawane po `content_hash`.
4. **Bas jako Obywatel Pierwszej Kategorii + Automatyczna Faza**
   - Natywny, spójny fazowo podział pasma **Linkwitz-Riley 4. rzędu (Split-Band Crossover)** dla basu (żelazny, skompresowany dół + lampowy/neuralny grit na górze) oraz automatyczne wyrównanie fazy (cross-correlation) przy miksowaniu dwóch zewnętrznych IR.
5. **Most Desktop → Android („Freeze Rig to Portable Capture”)**
   - Cały rdzeń `dsp_core` działa natywnie na Desktopie i Androidzie (Oboe + kontrolery BLE-MIDI, np. bezprzewodowe listwy nożne). Bloki wyłącznie desktopowe (zewnętrzne VST3) można zamrozić offline do lekkiego profilu `.nam` A2-Lite na użytek własny, by zabrać identyczne brzmienie na próbę w telefonie lub tablecie.

Szczegóły strategii, licencjonowania i architektury wieloplatformowej znajdują się w pliku [architecture-and-niches.md](./references/architecture-and-niches.md).

## Powiązane Skille Specjalistyczne

Przy pracy nad konkretnym podsystemem **aktywuj odpowiedni skill domenowy**:
- **`guitar-bass-dsp-fx`** — projektowanie efektów gitarowych i basowych, oversampling, ADAA, WDF, bramka z DI, crossover basowy LR4, testy jakości audio (THD, aliasing).
- **`ir-engine-and-creator`** — konwolucja zero-latency (partitioned FFT), mikser Dual IR, auto-faza oraz **kreator własnych IR** metodą wykładniczego sweepu Fariny.
- **`neural-capture-tone3000`** — inferencja C++ (`NeuralAmpModelerCore` A2/A2-Lite, `RTNeural`), moduł trenowania/re-ampingu na podstawie próbki brzmieniowej (ESR, auto-latencja pętli) oraz pełna integracja z portalem **TONE3000** (OAuth2 PKCE, Device Flow, Tone2Vec Audio Search).
- **`midi-stage-performance`** — obsługa kontrolerów MIDI (USB, DIN, Android BLE-MIDI), MIDI Learn, kalibracja pedałów ekspresji, bezszwowe przełączanie scen (*gapless switching + spillover*) i hosting VST3.

## Żelazne Zasady Inżynieryjne (Real-Time Audio & Performance)

1. **Świętość Wątku Audio (`processBlock`)**:
   - **ZERO** alokacji na stercie (`new`, `malloc`, `std::vector::push_back`, `std::string`), **ZERO** mutexów (`std::mutex`, `lock_guard`), **ZERO** I/O dyskowego lub sieciowego, **ZERO** rzucania wyjątków.
   - Komunikacja Audio ↔ UI/MIDI/Loader wyłącznie przez kolejki lock-free SPSC oraz atomową podmianę wskaźników stanu (zwalnianie starych buforów odbywa się na wątku tła, nigdy w wątku audio).
2. **Przenośny rdzeń C++20 przy priorytecie Windows**:
   - Moduły `dsp_core`, `ir_engine`, `neural_capture`, `tone3000_client`, `midi_engine` nie mogą zależeć od desktopowego API okienkowego ani hosta VST3.
   - Hosting zewnętrznych wtyczek VST3 izoluj w `modules/vst_host` za flagą kompilacji `GC_ENABLE_DESKTOP_VST_HOST` i wspólnym interfejsem węzła `IAudioNode`.
3. **Eliminacja artefaktów cyfrowych**:
   - Zawsze włączaj ochronę przed liczbami zdenormalizowanymi (FTZ/DAZ) na wejściu do callbacku audio.
   - Każdy parametr ciągły (Gain, Mix, Cutoff, Delay Time, Expression) musi przechodzić przez `ParameterSmoother` (brak *zipper noise*).
   - Każdy nieliniowy przester/waveshaper wymaga ADAA (Antiderivative Antialiasing) i/lub oversamplingu (2x/4x/8x).
4. **Budżet Latencji i CPU**:
   - Cel latencji wewnętrznej silnika (bez bufora karty): **< 1.5 ms** w trybie Live (konwolucja IR zero-latency + minimum-phase oversampling) oraz tryb Linear-Phase Studio do renderowania/miksu.
   - Pełny łańcuch (Gate + Drive + NAM A2 + Dual IR + EQ + Delay + Reverb) przy 48 kHz / 64 próbkach musi zużywać **< 25% pojedynczego rdzenia desktopowego** i **< 45% rdzenia ARM64 (A2-Lite)** na Androidzie.
5. **UI/UX 60/120 FPS**:
   - Renderowanie widma FFT, tunera stroboskopowego (+/- 0.1 centa), mierników dBu/LUFS i animacji pokręteł nigdy nie blokuje audio — dane płyną przez lock-free ring buffer.
   - Układ *Stage Rig* musi być równie wygodny dla myszy na monitorze 4K, jak i dla palca na tablecie/telefonie z Androidem (duże strefy dotyku, double-tap bypass, *Safe Mode* blokujący przypadkowe zmiany na koncercie).

## Docelowa Struktura Modułów Projektu

- `modules/dsp_core` — graf sygnałowy `SignalChainGraph`, kalibracja dBu, wygładzanie parametrów, efekty gitarowe i basowe, tuner stroboskopowy, looper.
- `modules/ir_engine` — ładowanie zewnętrznych IR (`.wav`), resampling Sinc, auto-wyrównanie fazy, konwolucja partycjonowana zero-latency, generator sweepu Fariny i dekonwolucja własnych IR.
- `modules/neural_capture` — odtwarzacz modeli `.nam` (A1/A2/A2-Lite) i `RTNeural`, kalibracja pętli re-ampingu, obliczanie ESR, pipeline trenowania PyTorch/IPC.
- `modules/tone3000_client` — klient OAuth 2.0 + PKCE / Device Flow, cache biblioteki, haszowanie `nam-content-v1:` i `ir-content-v1:`, wyszukiwanie dźwiękiem Tone2Vec.
- `modules/midi_engine` — router MIDI 1.0/2.0 i BLE-MIDI, MIDI Learn, krzywe pedałów ekspresji, kontrola scen i dwukierunkowy feedback LED.
- `modules/vst_host` — *(tylko Desktop)* skaner wtyczek VST3 w osobnym procesie (ochrona przed crashem zewnętrznej wtyczki), wrapper `IAudioNode`, kompensacja PDC i offline *Freeze-to-Capture*.
- `apps/standalone` — główna aplikacja desktopowa (ASIO / CoreAudio / WASAPI / ALSA / JACK) z nowoczesnym UI 60/120 FPS.
- `apps/android` — klient mobilny (AAudio / Oboe C++ + UI dotykowy + USB-C Audio & BLE-MIDI).
- `tests/` — automatyczne testy jednostkowe, testy fazowe, testy anty-aliasingowe i benchmarki czasu wykonania (`ctest`).

## Workflow dla Każdego Zadania

1. **Poznaj stan projektu**: sprawdź istniejące moduły, CMake, `TODO.md` i testy przed pisaniem kodu.
2. **Dobierz skill domenowy**: aktywuj `guitar-bass-dsp-fx`, `ir-engine-and-creator`, `neural-capture-tone3000` lub `midi-stage-performance`, jeśli zadanie wchodzi w dany obszar.
3. **Zdefiniuj mierzalne kryteria jakości**: brak alokacji RT, brak NaN/Inf/denormali, odpowiedź fazowa/częstotliwościowa, koszt CPU.
4. **Implementuj iteracyjnie i czysto**: zachowuj separację C++20 `dsp_core` od platformy.
5. **Weryfikuj automatycznie**: skompiluj projekt i uruchom `ctest` (nie deklaruj jakości brzmienia ani poprawy wydajności bez testu lub pomiaru).
6. **Zaktualizuj `TODO.md`**: oznacz zadanie jako ukończone dopiero po przejściu kompilacji i testów.

## Format Raportu Końcowego

- **Cel** — jakie wyzwanie muzyczne / techniczne rozwiązano.
- **Stan obecny i Plan** — punkt wyjścia i wybrane podejście DSP/architektoniczne.
- **Wprowadzone zmiany** — zmodyfikowane i dodane pliki z klikalnymi linkami.
- **Weryfikacja (Audio / RT / Testy)** — wyniki `ctest`, bezpieczeństwo wątku audio, metryki latencji/jakości.
- **Ryzyka / Ograniczenia** — uczciwe wskazanie uproszczeń i granic obecnej iteracji.
- **Następny krok** — kolejna rekomendowana pozycja z `TODO.md`.
