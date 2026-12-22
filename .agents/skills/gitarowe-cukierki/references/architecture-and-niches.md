# Gitarowe Cukierki — Architektura Wieloplatformowa, Strategia i Licencje

## 1. Przepływ Sygnału w Podwójnym Grafie (Dual-Path Stage Rig)

```text
[Gitara / Bas Wejście Fizyczne]
       │
       ▼
[Kalibracja Wejścia dBu + Pomiar Poziomu DI] ──► (Sidechain surowego DI do Bramki i Tunera!)
       │
       ├──► [Tuner Stroboskopowy +/- 0.1 ct] (Lock-free SPSC do UI, opcja Mute)
       │
       ▼
[Bramka Szumów z Histerezą sterowana z DI]
       │
       ▼
[Pre-FX: Pitch/Drop Tuner -> Wah -> Kompresor 1176/LA-2A -> Overdrive/Boost ADAA]
       │
       ▼
[Splitter: Single / Dual Stereo / Bass Linkwitz-Riley LR4 Crossover (80–400 Hz)]
       ├─── Ścieżka A: [NAM A2 / Wzmacniacz / Hostowany VST3] ──► [Dual IR Cab + Auto-Faza]
       │
       └─── Ścieżka B: [Bas Sub Kompresor DI  LUB  Drugi Wzmacniacz Stereo]
       │
       ▼
[Mikser Ścieżek z Korekcją Fazy i Opóźnień PDC]
       │
       ▼
[Post-FX: Studio EQ -> Chorus/Mod -> Stereo Delay (MIDI Sync) -> Reverb (Spillover)]
       │
       ▼
[Master Limiter / Cabinet Room / Looper / Wyjście Audio + Wyjście Re-Amp DI]
```

## 2. Architektura Przełączania Scen Bez Przerw (Gapless Scene Switching)

Aby przełączenie presetu z *Clean Ambient* na *High-Gain Lead* kontrolerem MIDI nie powodowało żadnego kliknięcia ani ucięcia pogłosu:
- Silnik utrzymuje **dwa sloty wykonawcze grafu** (`ActiveGraph` i `StagingGraph`) lub współdzielone węzły Post-FX w trybie *Spillover*.
- Wątek roboczy ładuje nowy model `.nam` i plik `.wav` IR do `StagingGraph`, wywołuje `prepare()` oraz rozgrzewa bufory (warm-up na zerach).
- Po gotowości atomowo zleca wątkowi audio wykonanie **3–10 ms equal-power crossfade** (`sin`/`cos`), podczas gdy bufor wejściowy starego Delaya/Reverbu jest wyciszany (ogon wybrzmiewa naturalnie równolegle do nowego brzmienia!).

## 3. Strategia Desktop vs Android (Wspólny Kod C++20)

| Warstwa | Desktop (Windows / macOS / Linux) | Android (Telefon / Tablet USB-C) |
| :--- | :--- | :--- |
| **Audio I/O** | JUCE `AudioDeviceManager` (ASIO, CoreAudio, WASAPI Exclusive, JACK/PipeWire) | Google **Oboe** (AAudio Low-Latency Exclusive Mode, fallback OpenSL ES) |
| **Rdzeń DSP i FX** | Wspólny `modules/dsp_core` (SIMD AVX2 / Apple Silicon NEON) | Wspólny `modules/dsp_core` (ARM64 NEON + `-O3 -fno-math-errno`) |
| **Modele AI (NAM)** | `NeuralAmpModelerCore` — Architektura A2 Standard / Studio | `NeuralAmpModelerCore` — preferowane **A2-Lite / Feather** (automatyczny dobór przy synchronizacji) |
| **IR Engine** | Wspólny `modules/ir_engine` (konwolucja partycjonowana zero-latency) | Wspólny `modules/ir_engine` (skrócony ogon 45–100 ms w trybie Live Battery Saver) |
| **Zewnętrzne Wtyczki** | `modules/vst_host` (pełny hosting VST3 z izolacją procesu skanera) | Niedostępne binarnie na ARM Android — zastępowane przez funkcję **Freeze VST3 to Portable `.nam` Capture** na Desktopie |
| **MIDI** | USB MIDI / DIN / Wirtualne porty OS | Android MIDI API: USB-OTG MIDI + **Bluetooth LE MIDI (BLE-MIDI)** |
| **TONE3000 Auth** | OAuth2 PKCE przez `http://127.0.0.1:<port>/callback` lub Device Flow QR | OAuth2 PKCE przez Chrome Custom Tabs + deep link `gitarowecukierki://oauth/callback` |

## 4. Wytyczne Licencyjne i Prawne (Clean-Room Commercial Readiness)

- **Silnik `dsp_core` powinien pozostać w 100% niezależny od licencji GPL/AGPL**:
  - `NeuralAmpModelerCore` (MIT), `RTNeural` (BSD-3-Clause), `xsimd` (BSD-3-Clause), `Oboe` (Apache 2.0), `PFFFT` / `KissFFT` (BSD) pozwalają na pełną komercjalizację zamkniętego i otwartego produktu.
  - Przy korzystaniu z **JUCE 8** pamiętaj o warunkach licencyjnych (Starter / Indie / Pro vs AGPLv3) — trzymanie rdzenia DSP poza klasami JUCE chroni wartość intelektualną algorytmów i ułatwia natywny build Android NDK.
- **TONE3000 API**:
  - Nigdy nie umieszczaj klucza sekretnego `t3k_cs_...` w kodzie aplikacji klienckiej; używaj wyłącznie Publishable Key (`t3k_pub_...`) z OAuth 2.0 PKCE.
  - Przestrzegaj wymogów atrybucji twórców modeli (wyświetlanie autora capture, nazwy tonu i linku zwrotnego do TONE3000) oraz rozróżnienia planu *Free* (przepływy `select_tone`/`load_tone` + listy użytkownika/trending) od planu *Commercial* (pełne API wyszukiwania i Tone2Vec w produkcie płatnym — wymaga umowy partnerskiej z TONE3000 przed premierą komercyjną).
- **Nazewnictwo Sprzętu i Funkcja Freeze**:
  - Nie używaj zastrzeżonych znaków towarowych producentów wzmacniaczy i efektów w nazwach fabrycznych modułów bez licencji.
  - Funkcja offline re-ampingu (*Freeze Rig Block*) musi informować użytkownika, że służy wyłącznie do prywatnego użytku własnych posiadanych brzmień zgodnie z licencjami zewnętrznych wtyczek.
