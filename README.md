# Gitarowe Cukierki

Nowoczesna, wieloplatformowa aplikacja gitarowo-basowa (**Desktop Standalone + Host VST3 + docelowo Android Low-Latency**) inspirowana standardem brzmienia **Neural DSP** oraz ekosystemem **TONEX 2**, zaprojektowana jako kompletne narzędzie typu *Problem Solver*.

## Kluczowe Filary i Wyróżniki Rynkowe

1. **Kalibracja Gain-Stagingu w `dBu` pod konkretny interfejs audio** (`InputCalibratorDbu`) — koniec z przesterowanymi lub zbyt słabymi profilami wzmacniaczy między Scarlett, Audient, MOTU i Apollo.
2. **Studyjne Efekty Gitarowe i Basowe** (`modules/dsp_core`) — bramka szumów z histerezą sterowana z surowego DI, przestery z anty-aliasingiem **ADAA**, filtry TPT SVF oraz spójny fazowo crossover basowy **Linkwitz-Riley 4. rzędu (0.00 dB odchyłki fazowej)**.
3. **Zewnętrzne IR + Kreator Własnych IR** (`modules/ir_engine`) — konwolucja zero-latency, automatyczne wyrównanie fazy i polaryzacji między dwoma IR (cross-correlation) oraz wbudowany generator wykładniczego sweepu sinusoidalnego **Fariny** z dekonwolucją odrzucającą zniekształcenia nieliniowe głośnika.
4. **AI Tone Capture + Portal TONE3000 & Tone2Vec** (`modules/neural_capture`, `modules/tone3000_client`) — uczenie brzmienia na podstawie próbki z pomiarem percepcyjnego **ESR**, natywna obsługa otwartych modeli **NAM A2 / A2-Lite**, autoryzacja OAuth 2.0 PKCE (`S256`), hashe `ir-content-v1:` / `nam-content-v1:` oraz wyszukiwanie brzmień po nagraniu audio (**Tone2Vec**).
5. **Kontrolery MIDI, BLE-MIDI i Bezszwowe Sceny Live** (`modules/midi_engine`, `modules/vst_host`) — kolejka lock-free SPSC, 1-Click MIDI Learn, Auto-Engage Wah dla pedałów ekspresji, przełączanie scen bez kliknięć (*equal-power crossfade*) oraz odizolowany pod Desktop warstwa hostingu zewnętrznych wtyczek VST3 z myślą o łatwym porcie rdzenia C++20 na **Androida (Oboe)**.

## Wdrożone Skille Projektowe (`.agents/skills/`)

- `gitarowe-cukierki` — główny skill architektoniczny, produktowy i roadmapa `TODO.md`.
- `guitar-bass-dsp-fx` — algorytmy DSP gitary i basu oraz testy jakości brzmienia.
- `ir-engine-and-creator` — silnik odpowiedzi impulsowych i studio pomiarowe własnych IR.
- `neural-capture-tone3000` — profilowanie AI oraz integracja z API TONE3000 i Tone2Vec.
- `midi-stage-performance` — kontrolery MIDI/BLE-MIDI, tryb sceniczny i host VST3.

## Budowanie i Weryfikacja (`CMake` + `CTest`)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/gc_standalone_demo
```
