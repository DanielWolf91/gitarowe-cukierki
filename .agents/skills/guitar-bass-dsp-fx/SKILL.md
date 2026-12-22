---
name: guitar-bass-dsp-fx
description: >-
  Projektowanie i implementacja studyjnej jakości efektów DSP dla gitary i basu
  w C++20 (bramka szumów z DI, przestery z ADAA i oversamplingiem, kompresory
  FET/Optical, pitch shifter/drop tuner, spójny fazowo crossover basowy
  Linkwitz-Riley LR4, efekty przestrzenne ze spilloverem) oraz testy jakości
  brzmienia. Używaj przy tworzeniu nowych kostek, wzmacniaczy, toru basowego
  i optymalizacji brzmienia.
---

# Guitar & Bass Studio DSP FX Skill

## Kiedy Używać
- Dodawanie lub ulepszanie efektów gitarowych i basowych w `modules/dsp_core`.
- Eliminacja cyfrowego aliasingu („piasku” w górze pasma), szumu suwaków (*zipper noise*), przesunięć fazowych i problemów z dynamiką.
- Projektowanie dedykowanego, równoległego toru basowego (Split-Band Crossover).
- Pisanie testów jakości sygnału (aliasing, THD, spójność fazowa, brak DC offsetu).

## Kroki Projektowania i Implementacji Efektu

### 1. Bramka Szumów Sterowana z Surowego DI (Studio Sidechain Hysteresis Gate)
- **Nigdy** nie mierz progu otwarcia bramki po przesterze — szum wzmocniony o +60 dB zatrze granicę między ciszą a wybrzmiewaniem struny.
- Detektor obwiedni (RMS/Peak z szybkim atakiem `0.2–1.0 ms`) musi czytać **surowy bufor wejściowy DI** sprzed kostek overdrive, a tłumik (`gain`) może działać przed wzmacniaczem lub po nim (tryb *4-Cable Virtual Gate*).
- Zawsze stosuj **podwójny próg z histerezą**:
  - `openThresholdDb` (np. `-48 dBFS`) — otwiera bramkę natychmiast przy ataku kostki.
  - `closeThresholdDb = openThresholdDb - hysteresisDb` (np. `-56 dBFS`, histereza `6–10 dB`) — pozwala długim nutom solo wybrzmieć naturalnie bez szarpania (*chatter*).

### 2. Nieliniowe Przestery (Overdrive, Distortion, Fuzz) bez Aliasingu
- **Kształtowanie pasma przed i po nieliniowości**:
  - *Pre-EQ*: filtr górnoprzepustowy (np. `80–720 Hz`, regulowany parametrem *Tight / Attack*) przed stopniem przesterowania zapobiega „zamulaniu” strun basowych (E6, B7, F#8).
  - *Waveshaper z ADAA 1. lub 2. rzędu (Antiderivative Antialiasing)*:
    - Dla funkcji nieliniowej $f(x)$ o funkcji pierwotnej $F_1(x) = \int f(x)\,dx$:
      $$y[n] = \frac{F_1(x[n]) - F_1(x[n-1])}{x[n] - x[n-1]}$$
    - **Krytyczne zabezpieczenie numeryczne**: gdy $|x[n] - x[n-1]| < 10^{-5}$, przełącz się na wartość w punkcie środkowym $f\left(\frac{x[n] + x[n-1]}{2}\right)$, aby uniknąć dzielenia przez zero i utraty precyzji `float`/`double`.
  - *Oversampling*: łącz ADAA z 2x lub 4x polifazowym oversamplingiem (tryb *Minimum-Phase IIR* dla gry na żywo < 0.3 ms latencji, *Linear-Phase FIR* do eksportu studyjnego).
  - *DC Blocker*: asymetryczne obcinanie (symulacja lamp i diod mieszanych) generuje składową stałą — zawsze zakończ blok filtrem DC (`y[n] = x[n] - x[n-1] + R * y[n-1]`, częstotliwość odcięcia ~10–20 Hz).

### 3. Architektura Basowa Klasy Premium (Split-Band Linkwitz-Riley LR4)
- Bas wymaga pełnej kontroli nad fundamentem `30–200 Hz`:
  - Zastosuj **Crossover Linkwitz-Riley 4. rzędu (24 dB/okt)** w punkcie podziału `crossoverHz` (`100–350 Hz`), zbudowany z kaskady dwóch filtrów Butterwortha 2. rzędu ($Q = 1/\sqrt{2} \approx 0.7071$) w topologii **TPT/Cytomic SVF** (stabilnej przy szybkiej modulacji częstotliwości!).
  - Własność LR4: suma wyjścia dolnoprzepustowego i górnoprzepustowego daje **idealnie płaską odpowiedź amplitudową (0 dB)** w całym paśmie i pełną zgodność fazy w punkcie podziału (uwaga: w wersji dyskretnej upewnij się co do znaków gałęzi LP i HP — zweryfikuj testem sumowania!).
  - **Gałąź Low (Sub Foundation)**: kompresor FET/Optical o wysokim ratio, brak przesteru, zwarty dół mono.
  - **Gałąź High (Grit & Attack)**: przester typu Dark/CMOS/Tube + dedykowana kolumna basowa IR + kompensacja opóźnienia gałęzi Low o dokładnie tyle próbek, ile wnosi oversampling/konwolucja gałęzi High!

### 4. Kompresja, Pitch i Przestrzeń (Post-FX ze Spilloverem)
- **Kompresory Studyjne**:
  - *FET 76*: ultraszybki atak (`20–800 µs`), idealny do łapania transjentów slapu i funkowego ataku.
  - *Optical 2A*: nieliniowy czas powrotu zależny od historii sygnału, ocieplający clean i leady.
- **Pitch Shifter / Virtual Drop Tuner**:
  - Dla przestrajania całej gitary w dół (-1 do -7 półtonów) priorytetem jest latencja **< 12–15 ms** oraz zachowanie transjentu kostki.
- **Delay i Reverb (Spillover-Ready)**:
  - Każdy efekt czasowy musi posiadać flagę `inputMutedForSpillover`: po wyłączeniu kostki lub zmianie sceny wejście do linii opóźniającej jest wyciszane rampą 5 ms, a wyjście nadal oddaje wybrzmiewający ogon aż spadnie poniżej `-90 dBFS`.

## Weryfikacja i Testy Jakości Audio
1. **Test Anty-Aliasingu**: podaj sinus `5300 Hz` przy `48 kHz` z wysterowaniem `+24 dB` — składowe odbite (aliasing poniżej częstotliwości podstawowej) muszą być stłumione skuteczniej niż zwykły `tanh` (docelowo < `-75 dBFS` przy 4x OS + ADAA).
2. **Test Spójności Fazowej LR4**: przy wyłączonym przesterze i gainie `1.0` na obu pasmach basowych suma `Low + High` musi mieć płaską charakterystykę amplitudową z odchyłką **< 0.05 dB** od `20 Hz` do `20 kHz`.
3. **Test Bezpieczeństwa RT**: przetwórz blok ciszy, impuls Diraca, pełny sygnał `+/- 1.0` oraz nagły skok parametrów — wyjście nie może zawierać `NaN`, `Inf`, składowej stałej (`|mean| < 1e-4`) ani kliknięć na granicach bloków.

## Pułapki (Gotchas)
- **Klasyczny Biquad Direct Form I/II przy modulacji**: powoduje trzaski i niestabilność przy szybkim ruchu pedałem Wah lub zmianie EQ — zawsze używaj **TPT State Variable Filter (Andy Simper / Cytomic SVF)**.
- **Brak kompensacji głośności (*Auto-Gain*)**: podniesienie parametru `Drive` o +20 dB nie powinno rozrywać bębenków — skaluj wyjście odwrotnie logarytmicznie względem wzmocnienia wejściowego z ręcznym korektorem `Level`.
