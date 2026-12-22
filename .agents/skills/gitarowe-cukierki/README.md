# Pakiet Skilli: Gitarowe Cukierki

Kompletny zestaw 5 wyspecjalizowanych skilli inżynieryjnych i produktowych do budowy nowoczesnej aplikacji gitarowo-basowej **Gitarowe Cukierki** (Standalone + Host VST3 + Android), projektowanej z myślą o konkurencji z **Neural DSP** i **TONEX 2**:

1. **`gitarowe-cukierki`** — główny skill architektoniczny, produktowy i rynkowy (*Problem Solver*, standard wątku Real-Time Audio, UI/UX 60/120 FPS, most Desktop → Android, backlog `TODO.md`).
2. **`guitar-bass-dsp-fx`** — projektowanie studyjnych efektów gitarowych i basowych (ADAA, oversampling, WDF, bramka z surowego DI, crossover basowy Linkwitz-Riley LR4, kompresja 76/2A, pitch/spatial FX).
3. **`ir-engine-and-creator`** — konwolucja partycjonowana zero-latency, mikser Dual IR z auto-fazą oraz wbudowane studio tworzenia własnych odpowiedzi impulsowych (sweep wykładniczy Fariny + dekonwolucja FFT).
4. **`neural-capture-tone3000`** — moduł AI Tone Capture (kalibracja pętli re-ampingu, dBu gain-staging, trenowanie PyTorch/NAM A2 i A2-Lite, metryka ESR) oraz pełna integracja z **TONE3000 API v1** i wyszukiwaniem dźwiękiem **Tone2Vec**.
5. **`midi-stage-performance`** — kontrolery MIDI i Android BLE-MIDI, 1-Click MIDI Learn, pedały ekspresji, bezszwowe przełączanie scen ze *spilloverem* oraz izolowany hosting zewnętrznych wtyczek VST3.
