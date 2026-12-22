---
name: neural-capture-tone3000
description: >-
  Budowa modułu uczenia brzmienia wzmacniaczy i efektów na podstawie próbki
  dźwiękowej (AI Tone Capture / NAM A2 & A2-Lite / RTNeural), kalibracja
  gain-stagingu w dBu, pomiar ESR oraz integracja z portalem TONE3000 API v1
  (OAuth 2.0 PKCE, Device Flow, hashe modeli i wyszukiwanie dźwiękiem Tone2Vec).
  Używaj przy obsłudze plików .nam, trenowaniu profili sprzętu i połączeniu z
  TONE3000.
---

# AI Tone Capture & TONE3000 Integration Skill

## Kiedy Używać
- Integracja i optymalizacja silników sieci neuronowych C++ (`NeuralAmpModelerCore`, `RTNeural`) w `modules/neural_capture`.
- Budowa kreatora przechwytywania własnego wzmacniacza, kostki lub całego rigu na podstawie próbki audio (re-amping, trenowanie, pomiar ESR, odsłuch A/B).
- Kalibracja poziomu wejściowego gitary/basu w `dBu` pod różne interfejsy audio.
- Integracja z portalem **TONE3000** (`modules/tone3000_client`), w tym logowanie OAuth 2.0 PKCE / Device Flow, pobieranie modeli A2/IR oraz wyszukiwanie brzmienia nagraniem (**Tone2Vec**).

## Część A — Inferencja Czasu Rzeczywistego i Kalibracja dBu

### 1. Obsługa Architektur NAM (A1, A2, A2-Lite) i RTNeural
- Wspieraj natywnie otwarty format `.nam` poprzez bibliotekę `NeuralAmpModelerCore` (licencja MIT):
  - **NAM Architecture 2 (`A2`)** — domyślny, najwyższej wierności standard modelowania; preferuj wariant **`A2-Lite` / `Feather`** na urządzeniach mobilnych Android oraz przy łączeniu kilku modeli w jednym presecie (np. *Neural Drive Pedal → Neural Amp Head*).
  - Dla własnych, lekkich modeli parametrycznych (np. kostka overdrive z ruchomymi gałkami `Gain` i `Tone` wytrenowanymi jako sieć warunkowa LSTM/GRU) stosuj `RTNeural` z backendem SIMD (`xsimd` AVX2 / ARM NEON).
- **Resampling dla modeli o stałym `sample_rate`**: jeśli model `.nam` został wytrenowany w `48 kHz`, a interfejs użytkownika działa w `44.1 kHz` lub `96 kHz`, otocz węzeł sieci lekkim blokiem konwersji częstotliwości próbkowania.

### 2. Kalibracja Gain-Staging w dBu (Rozwiązanie Problemu Różnych Interfejsów)
- Odczytuj z metadanych pliku `.nam` pola `input_calibration_dbu` (domyślnie `12.0 dBu` dla nieskalibrowanych modeli) oraz `output_calibration_dbu` / `loudness`.
- Dla wybranego przez użytkownika interfejsu audio o maksymalnym poziomie wejścia instrumentalnego `interfaceMaxInputDbu` (co odpowiada `0 dBFS`, np. `+12.5 dBu` dla Scarlett 4th Gen, `+12.0 dBu` dla Audient iD14, `+16.0 dBu` dla MOTU M2):
  $$\text{inputScale} = 10^{(\text{interfaceMaxInputDbu} - \text{modelInputDbu}) / 20.0}$$
- Mnóż sygnał wejściowy przed siecią neuronową przez `inputScale * userInputTrimLinear`, zapewniając identyczne nasycenie lamp jak w oryginalnym wzmacniaczu!

## Część B — Moduł Uczenia Brzmienia na Podstawie Próbki (AI Tone Capture Studio)

1. **Krok 1: Automatyczna Kalibracja Pętli Re-Ampingu**
   - Wyślij na wyjście `Re-Amp Out` krótki sygnał testowy (seria impulsów + krótki chirp).
   - Zmierz:
     - **Latencję round-trip z dokładnością sub-próbkową** (maksimum korelacji wzajemnej z interpolacją paraboliczną) — brak konieczności ręcznego przesuwania ścieżek!
     - **Polaryzację (Fazę)**: automatycznie wykryj, czy wzmacniacz odwraca fazę o 180° (nieparzysta liczba stopni triodowych) i uwzględnij znak podczas obliczania funkcji straty ESR!
     - **Poziom powrotu**: ostrzeż przy przesterowaniu przetwornika ADC (`> -0.5 dBFS`) lub zbyt niskim sygnale (`< -30 dBFS`).
2. **Krok 2: Nagranie Próbki Treningowej**
   - Odtwórz wzorcowy sygnał pobudzający (`2–3 minuty`: uderzenia transjentowe, przebiegi chromatyczne, akordy, wygaszenia dynamiczne, niskie częstotliwości basowe, fragment ciszy do profilowania szumu własnego) i nagraj powrót w `48 kHz / 24-bit lub 32-bit float`.
   - Wyrównaj automatycznie parę `(x_di, y_target)` o zmierzoną latencję pętli.
3. **Krok 3: Trenowanie Modelu i Walidacja ESR**
   - Uruchom proces trenowania PyTorch (CUDA / Apple MPS / ROCm / CPU) w tle przez IPC (JSON-lines ze statusem epoki, aktualnym ESR i ETA), oferując 3 profile szybkości/jakości: *Quick / Mobile Lite*, *Standard*, *Studio Reference*.
   - Obliczaj zarówno surowy **ESR (Error-to-Signal Ratio)**, jak i percepcyjny **Pre-Emphasized ESR** (filtr górnoprzepustowy $H(z) = 1 - 0.85 z^{-1}$ uwypuklający górne harmoniczne gitary):
     $$\text{ESR} = \frac{\sum_n (y[n] - \hat{y}[n])^2}{\sum_n y[n]^2 + \epsilon}$$
     - `< 0.005` — jakość referencyjna (praktycznie nieodróżnialna w ślepym teście),
     - `0.005 – 0.02` — bardzo dobra (typowe dla mocnych fuzzów i modulowanych wzmacniaczy),
     - `> 0.04` — ostrzeż o przesterowaniu interfejsu, bramce szumów w torze lub modulacji czasowej (chorus/reverb nie powinien być częścią statycznego capture wzmacniacza!).
4. **Krok 4: Ślepy Odsłuch A/B na Żywo i Zapis `.nam`**
   - Pozwól gitarzyście grać na żywo i przełączać 1 kliknięciem (lub pedałem MIDI): **Prawdziwy Wzmacniacz w Pętli vs Wytrenowany Model AI** z wyrównaną głośnością LUFS.
   - Zapisz model `.nam` z obliczonym `metadata.weights_hash` (`nam-content-v1:...`) i kalibracją `dBu`.

## Część C — Integracja z Portalem TONE3000 i Tone2Vec

Szczegółowa specyfikacja endpointów, parametrów OAuth 2.0 PKCE i hashy znajduje się w pliku [tone3000-api-endpoints.md](./references/tone3000-api-endpoints.md).

1. **Autoryzacja Bez Sekretów w Kliencie**:
   - Używaj wyłącznie `Publishable Key` (`client_id` postaci `t3k_pub_...`) oraz **OAuth 2.0 z PKCE (`S256`)** i weryfikacją `state`. Nigdy nie umieszczaj `t3k_cs_...` w kodzie aplikacji!
   - Na Desktopie używaj lokalnego odbiornika `http://127.0.0.1:<port>/callback` (akceptowanego bez wcześniejszej rejestracji portu) lub przepływu **Device Authorization (RFC 8628)** z kodem QR do `https://www.tone3000.com/activate`.
   - Na Androidzie używaj Chrome Custom Tabs / WebView z deep linkiem `gitarowecukierki://oauth/callback`.
2. **Przepływy Odkrywania i Niezawodność Presetów**:
   - Do przeglądania katalogu wywołuj `prompt=select_tone` z jawnie podanym `architecture=2` (pominięcie parametru zwraca starszy zbiór bez A2!) oraz `preview=true`.
   - Przy otwieraniu udostępnionego presetu zawierającego `tone_id`, którego brak w cache lub stał się prywatny/usunięty, wywołaj `prompt=load_tone` — TONE3000 zweryfikuje dostęp lub pozwoli użytkownikowi wybrać zamiennik i zwróci nowe `tone_id`.
3. **Rozpoznawanie Lokalnych Plików (`content_hash`)**:
   - Skanując folder dyskowy użytkownika z plikami `.nam` i `.wav`, odczytuj lub wyliczaj `nam-content-v1:<sha256>` / `ir-content-v1:<sha256>` i odpytuj `GET /api/v1/models/lookup?content_hash=...`, automatycznie uzupełniając zdjęcie wzmacniacza, autora, tagi i link do twórcy!
4. **Killer-Feature: Wyszukiwanie Brzmienia Nagraniem (`Tone2Vec`)**:
   - Daj użytkownikowi strefę *„Upuść 4–15 s nagrania gitary / Nagraj swój wzmacniacz”*:
     1. Skonwertuj wycinek do mono `48 kHz`, `24-bit WAV` (`2–60 s`).
     2. Wyślij plik do `POST /api/v1/embeddings` (z opcjonalnym śladem DI, jeśli dostępny -> trafność top-1 rośnie do ~99%!) i odbierz 128-wymiarowy znormalizowany wektor `tone2vec-128-v1`.
     3. Przekaż wektor do `POST /api/v1/models/similar` (z filtrami `gears`, `makes`, `tags`) i wyświetl listę najbliższych brzmieniowo modeli NAM A2 wraz ze współczynnikiem podobieństwa cosinusowego!
     4. Dla aktualnie wybranego modelu pobieraj `GET /api/v1/models/{id}/embedding` / sąsiadów, budując funkcję *„Brzmienia Pokrewne (Tone Radar)”*.
