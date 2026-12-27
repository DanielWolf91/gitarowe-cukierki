# Gitarowe Cukierki — Workspace Engineering Rules (`AGENTS.md`)

Ten projekt to wieloplatformowa aplikacja gitarowo-basowa **Gitarowe Cukierki** (Desktop Standalone + Host VST3 + docelowo Android Low-Latency), projektowana z myślą o jakości brzmienia i płynności przewyższającej standardy rynkowe (inspiracje: **Neural DSP**, **TONEX 2**).

## Aktualny priorytet platform

Rozwijamy i weryfikujemy najpierw aplikację na **Windows**. Android i iOS pozostają możliwymi kierunkami na później; nie są bieżącym zakresem prac. Zachowuj sensowną przenośność rdzenia C++20, ale nie odkładaj funkcji Windows ani nie rozszerzaj bieżących zadań o implementację mobilną bez osobnej decyzji.

## Aktywacja Skilli Projektowych

Przed podjęciem prac w danym obszarze **zawsze wczytaj odpowiedni skill** z `.agents/skills/` (lub przez `lookup_skill`):
- **`gitarowe-cukierki`** — architektura ogólna, strategia niszowa *Problem Solver*, standard UI 60/120 FPS, most Desktop → Android oraz zarządzanie backlogiem `TODO.md`.
- **`guitar-bass-dsp-fx`** — efekty gitarowe i basowe, ADAA, oversampling, TPT SVF, bramka z surowego DI, crossover basowy Linkwitz-Riley LR4, testy jakości audio.
- **`ir-engine-and-creator`** — ładowanie zewnętrznych IR, konwolucja partycjonowana zero-latency, auto-faza Dual IR oraz kreator własnych IR metodą wykładniczego sweepu Fariny.
- **`neural-capture-tone3000`** — modele `.nam` (A2 / A2-Lite) i `RTNeural`, kalibracja wejścia w `dBu`, moduł uczenia AI Capture (re-amping, ESR) oraz integracja z **TONE3000 API v1** i **Tone2Vec**.
- **`midi-stage-performance`** — kontrolery MIDI / BLE-MIDI, 1-Click MIDI Learn, pedały ekspresji, bezszwowe przełączanie scen (*gapless switching + spillover*) i izolowany host VST3.

## Bezwzględne Reguły Kodu (Always-On)

1. **Real-Time Audio Safety**: W metodach `process()` / `processBlock()` obowiązuje całkowity zakaz alokacji na stercie (`new`, `malloc`, `std::vector::push_back`), blokad (`std::mutex`), I/O dyskowego/sieciowego oraz wyjątków.
2. **Przenośny rdzeń, priorytet Windows**: Moduły `modules/dsp_core`, `modules/ir_engine`, `modules/neural_capture`, `modules/tone3000_client` i `modules/midi_engine` pisz w czystym C++20 bez zbędnych zależności platformowych. Kod hosta zewnętrznych wtyczek VST3 trzymaj wyłącznie w `modules/vst_host` za flagą `GC_ENABLE_DESKTOP_VST_HOST`. Wsparcie Androida i iOS wdrażaj dopiero po osobnej decyzji.
3. **Jakość Brzmienia Bez Kompromisów**:
   - Stosuj ochronę FTZ/DAZ przed denormalami na wejściu wątku audio.
   - Każdy ciągły parametr audio wygładzaj przez `ParameterSmoother`.
   - Każdy nieliniowy przester zabezpieczaj przez ADAA i/lub oversampling oraz filtr DC-Blocker.
   - Stosuj kalibrację gain-stagingu w `dBu` przed modelami neuronowymi.
4. **Bezpieczeństwo Kluczy i Prawa Autorskie**:
   - W integracji z TONE3000 używaj wyłącznie klucza publicznego (`Publishable Key` + OAuth 2.0 PKCE / Device Flow). Nigdy nie zapisuj `t3k_cs_...` w repozytorium.
   - Nie używaj zastrzeżonych znaków towarowych innych producentów sprzętu w nazwach własnych modułów.
5. **Weryfikacja Testami**: Do odwołania przez użytkownika uruchamiaj wyłącznie krótkie smoke testy dotyczące bieżącej zmiany. Sprawdzaj podstawowe uruchomienie i główną ścieżkę użycia. Rozszerzenie testów wymaga nowej decyzji użytkownika. Ta zasada ma pierwszeństwo przed szerszym zakresem testów opisanym w skillach projektu.
6. **Kompilacja aplikacji i paczki**: Wymagana jest uprzednia zgoda użytkownika na kompilację aplikacji lub przygotowanie paczki ZIP. Do weryfikacji zmian można kompilować samodzielne cele testowe bez budowania aplikacji.
