---
name: ir-engine-and-creator
description: >-
  Implementacja silnika odpowiedzi impulsowych IR o zerowej latencji
  (partitioned FFT convolution), miksera Dual/Quad IR z automatycznym
  wyrównaniem fazy, resamplingu WAV oraz wbudowanego studia tworzenia własnych
  IR metodą wykładniczego sweepu sinusoidalnego Fariny i haszowania TONE3000.
  Używaj przy obsłudze kolumn głośnikowych, ładowaniu zewnętrznych IR i
  kreatorze własnych IR.
---

# IR Engine & Custom IR Creator Skill

## Kiedy Używać
- Rozwój modułu `modules/ir_engine` (ładowanie zewnętrznych plików `.wav` IR, miksowanie wielu kolumn/mikrofonów).
- Optymalizacja konwolucji czasu rzeczywistego o zerowej latencji na Desktopie i Androidzie.
- Budowa kreatora tworzenia własnych IR (pomiar kolumny gitarowej/basowej mikrofonem lub re-amp przestrzeni).
- Generowanie hashy zawartości `ir-content-v1:` kompatybilnych z ekosystemem TONE3000.

## Kroki Implementacji

### 1. Ładowanie, Resampling i Normalizacja Zewnętrznych IR
- Obsługuj pliki `.wav` PCM `16-bit`, `24-bit`, `32-bit int` oraz `32-bit IEEE float` w częstotliwościach `44.1 / 48 / 88.2 / 96 kHz` (mono oraz true-stereo).
- Jeśli częstotliwość pliku IR różni się od sesji audio interfejsu, wykonaj **offline resampling okienkowanym filtrem Sinc** (Kaiser/Blackman-Harris, tłumienie pasma zaporowego > 90 dB) w wątku roboczym podczas ładowania pliku — nigdy nie resampluj IR w wątku audio!
- **Normalizacja energii**: zewnętrzne paczki IR różnych firm różnią się głośnością nawet o 18 dB. Oblicz energię impulsu $E = \sqrt{\sum h[n]^2}$ i znormalizuj do referencyjnego poziomu wzmocnienia kolumny (`-12 dB` headroom), zachowując przełącznik *Raw Gain* dla zaawansowanych użytkowników.

### 2. Konwolucja Partycjonowana Zero-Latency (Non-Uniform Partitioned Convolution)
- Kolumna gitarowa nie może dodawać opóźnienia wyczuwalnego pod palcami:
  - **Czoło impulsu (Head, pierwsze `64–256` próbek)**: przetwarzaj bezpośrednio w dziedzinie czasu (SIMD FIR AVX2/NEON) lub małym blokiem równym rozmiarowi bufora hosta -> **0 próbek dodatkowej latencji**!
  - **Ogon impulsu (Tail, do `20–500 ms`)**: podziel na rosnące bloki FFT (`256`, `1024`, `4096` próbek) metodą Overlap-Add / Overlap-Save.
  - **Tryby długości IR**:
    - *Cab Live (`20.5 ms` / 1024 próbki @ 48 kHz lub `42.6 ms` / 2048 próbek)* — pełna charakterystyka kolumny gitarowej i wczesnych odbić mikrofonu przy minimalnym zużyciu CPU/baterii na Androidzie.
    - *Full Room / Studio (`200–500 ms`)* — z naturalnym pogłosem pomieszczenia studyjnego.

### 3. Mikser Dual IR i Automatyczne Wyrównanie Fazy (Auto-Phase Alignment)
- Najczęstszy błąd gitarzystów przy mieszaniu dwóch zewnętrznych IR różnych firm to filtr grzebieniowy (*comb filtering*) wynikający z różnej ilości ciszy przed pikiem impulsu (czas przelotu fali do mikrofonu).
- Przy włączonej opcji **Auto-Align Phase**:
  1. Wyznacz opóźnienie między IR A oraz IR B przez maksimum funkcji korelacji wzajemnej $R_{AB}[\tau] = \sum_n h_A[n]\,h_B[n+\tau]$ z interpolacją paraboliczną ułamka próbki (filtr ułamkowego opóźnienia Thiran/Lagrange).
  2. Sprawdź znak korelacji w maksimum — jeśli $R_{AB}[\tau_{\max}] < 0$, ostrzeż o odwróconej polaryzacji mikrofonu i zaoferuj przycisk `Invert Phase (180°)`.
  3. Udostępnij także ręczny suwak `Micro-Delay (+/- 5.0 ms)` do kreatywnego efektu odległości mikrofonu od membrany.

### 4. Tworzenie Własnych IR w Aplikacji (Metoda Sweepu Wykładniczego Fariny)
Stosuj **Exponential Sine Sweep (ESS, Angelo Farina 2000)** zamiast szumu białego/MLS lub strzału impulsowego — daje najwyższy odstęp sygnału od szumu (SNR) i matematycznie oddziela zniekształcenia nieliniowe głośnika!

1. **Generacja sygnału pomiarowego $x(t)$** o czasie trwania $T$ (np. `3–8 s`) od $f_1 = 20\text{ Hz}$ do $f_2 = f_s / 2$:
   $$L = \frac{T}{\ln(f_2 / f_1)}, \qquad x(t) = \sin\!\left(2\pi f_1 L \left(e^{t/L} - 1\right)\right)$$
   Nałóż łagodne okno fade-in (`50 ms`) i fade-out (`20 ms`), aby uniknąć trzasku w głośniku.
2. **Konstrukcja filtra odwrotnego $f_{\text{inv}}(t)$**:
   Odwróć sweep w czasie $x(T - t)$ i pomnóż przez obwiednię kompensującą przyrost energii niskich częstotliwości (`-6 dB/oktawę`):
   $$f_{\text{inv}}(t) = x(T - t) \cdot e^{-t / L}$$
   (Z regularyzacją Kirkeby'ego w dziedzinie częstotliwości poza pasmem $[f_1, f_2]$, by nie wzmacniać szumu subsonicznego poniżej 20 Hz).
3. **Dekonwolucja FFT i separacja harmonicznych**:
   - Oblicz $h_{\text{raw}} = \text{IFFT}(\text{FFT}(y_{\text{recorded}}) \cdot \text{FFT}(f_{\text{inv}}))$.
   - Główna, **liniowa odpowiedź impulsowa** pojawia się dokładnie w punkcie $t = T$, natomiast **zniekształcenia harmoniczne 2., 3., $k$-tego rzędu** lądują przed nią w chwilach $t_k = T - L \ln(k)$!
   - Wytnij czyste okno liniowej odpowiedzi impulsowej zaczynając tuż przed głównym pikiem (`-0.5 ms` guard window).
4. **Walidacja, Okienkowanie i Eksport**:
   - Sprawdź clipping wejścia (`peak < -0.5 dBFS`) i SNR (`> 45 dB`).
   - Przytnij długość docelową (`20.5 ms`, `42.6 ms`, `100 ms`, `500 ms`) z miękkim oknem wygaszania (pół-okno Hanna lub Tukeya na ostatnich `15%` próbek).
   - Opcjonalnie udostępnij eksport w wariancie **Minimum-Phase** (przez cepstrum/transformację Hilberta log-widma), gwarantujący idealną zgodność fazową z każdym innym IR minimum-phase!
   - Oblicz hash zawartości TONE3000: `"ir-content-v1:" + hex(SHA256("ir-content-v1\0" + rawWavDataChunkBytes))`.

## Weryfikacja
- Test jednostkowy pętli Fariny: przepuszczenie wygenerowanego sweepu przez znany syntetyczny filtr FIR/IIR z dodaną nieliniowością $0.05 x^2$ musi po dekonwolucji odtworzyć liniową odpowiedź impulsową z błędem względnym **< -60 dB**.
- Podmiana IR podczas odtwarzania ciągłego sinusa nie może wygenerować skoku próbki większego niż nachylenie sygnału (crossfade między konwolwerem A i B).
