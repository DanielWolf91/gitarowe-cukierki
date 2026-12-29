# Gitarowe Cukierki

**Aktualny kierunek: aplikacja na Windows.** Android i iOS rozważymy później. Bieżące funkcje i weryfikacja dotyczą Windows; przenośny rdzeń C++20 zachowuje możliwość przyszłego portu.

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

## Pierwsza wersja desktopowa

Propozycję uproszczonego ekranu z gałkami na wzmacniaczu i stałym torem u dołu można obejrzeć jako
[podgląd](docs/assets/gc_simple_studio_preview.jpg) lub otworzyć
[interaktywną makietę HTML](docs/studio-simple-mockup.html) z lokalnej kopii repozytorium.
Makieta służy do akceptacji układu przed wdrożeniem w aplikacji Windows.

Aktualna wersja testowa to [EXE dla Windows x64](downloads/Gitarowe-Cukierki-Windows-x64.exe).
Uruchom pobrany plik bez instalatora. Główny widok wymaga WebView2 Runtime.
Plik zbudowano z commita `6313ede`. Zawiera grafiki Overdrive, Delay i Reverb z ruchomymi gałkami obsługiwanych parametrów oraz przełącznikami nożnymi w ustawieniach efektów. Plik testowy jest bez podpisu Authenticode. [Poprzedni ZIP z edytorem toru](downloads/gitarowe-cukierki-windows-chain-preview.zip) pozostaje dostępny.

Główny ekran Windows ładuje `docs/ui-mockup.html` z zasobów aplikacji przez
Microsoft Edge WebView2 Runtime. Połączenie internetowe do wyświetlenia makiety
jest zbędne. Gdy WebView2 jest niedostępny, otwiera się podstawowy ekran JUCE.
Przy zmianach klas Tailwind w makiecie odśwież dołączony arkusz:

```bash
npx --yes tailwindcss@3.4.17 --content docs/ui-mockup.html --minify --output apps/standalone/desktop/studio.css
```

Studio Crunch przetwarza jedno wejście instrumentu i wysyła miks na wybrane wyjścia.
Tor zawiera bramkę szumów, overdrive ADAA i kolumnę z dwoma wirtualnymi mikrofonami.
W widoku makiety z torem połączone są Input, Gate, Gain wzmacniacza (Drive),
Output, bypass, odsłuch oraz mierniki. Ustawienia otwierają wybór urządzenia
w JUCE. Zmiana wzmacniacza w makiecie wybiera jego wygląd i
wartość Drive, a tor korzysta ze wspólnej symulacji Studio Crunch.

W widoku kolumny wyłącz **Bypass** i przeciągnij mikrofon albo przesuń jego
suwak **Position**. Przy pozycji 0 słychać jaśniejszy środek membrany, a przy
pozycji 1 ciemniejszą krawędź. **Distance** osłabia i zmiękcza sygnał. Oba
mikrofony mają niezależne włączanie, poziom, panoramę i odwrócenie polaryzacji.
Do porównania charakterystyk wycisz drugi mikrofon jego przyciskiem zasilania.

Odpowiedzi IR są wbudowanymi modelami syntetycznymi. Import WAV, automatyczne
wyrównanie fazy i pozostałe efekty są opisane w `TODO.md`.

W kodzie Windows dostępne są narzędzia do ćwiczeń. **TUNER** czyta sygnał
z wejścia instrumentu przed efektami i pokazuje nutę, częstotliwość oraz
odchyłkę w centach względem A4 = 440 Hz. Zagraj pojedynczą strunę.
**METRONOM** włącza lub wyłącza klik 4/4 na wybranym wyjściu, także przy
wyciszonej gitarze. **TAP** ustawia tempo, które jest początkowo równe 120 BPM.
Te funkcje są dostępne w aktualnym EXE.

Kliknij **Bramka szumów** w torze, aby zmienić próg, atak, podtrzymanie,
zamykanie, tłumienie i histerezę. Miernik pokazuje aktualną redukcję.
Bramka wykrywa nutę z surowego wejścia DI, nawet jeśli ustawisz jej blok
za przesterem. Nowe presety zapisują cały zestaw parametrów, a starsze
zachowują dotychczasowy próg i stan bloku.

W aktualnym EXE przycisk **Zaloguj się w przeglądarce** otwiera
oficjalną stronę TONE3000. Przy pierwszej konfiguracji podaj **Publishable Key**
(`t3k_pub_…`) z ustawień TONE3000. Można go też ustawić zmienną
`GC_TONE3000_CLIENT_ID`. Zaloguj się na stronie i potwierdź dostęp. Jeżeli
przeglądarka się nie otworzy, skopiuj kod i kliknij **Otwórz TONE3000**.
Aplikacja odnawia sesję po ponownym uruchomieniu za pomocą tokenu z
Menedżera poświadczeń Windows. **Wyloguj z aplikacji** usuwa zapamiętany token.

Wybierz brzmienie i kliknij **Pokaż modele**. Przycisk **Pobierz** zapisuje NAM
w katalogu `PobraneBrzmienia` obok ustawień aplikacji w profilu Windows. W sekcji
**Pobrane brzmienia** kliknij **Dodaj do toru**, również po wylogowaniu lub
bez internetu. **Wczytaj do toru** ładuje model bezpośrednio z katalogu online.
Włącz ponownie odsłuch, gdy pojawi się nazwa aktywnego modelu. Model mono NAM
zastępuje Studio Crunch między bramką a kolumną. Modele typu amp-cab mają już
kolumnę i omijają Dual IR. Przycisk **Przywróć Studio Crunch** usuwa model z toru.
Częstotliwość urządzenia musi być zgodna z modelem, zwykle 48 kHz. Wyszukiwanie
nagraniem jest w przygotowaniu.

Zaktualizowany tuner odczytuje słabszy sygnał DI i analizuje
dłuższe, nakładające się okna, aby dokładniej rozpoznawać niskie nuty oraz
struny z silnymi harmonicznymi.

Aktualny EXE rozszerza tuner o skalę ±50 ct,
przełączanie odczytu Hz i centów, wyciszenie gitary na czas strojenia
i zapisywaną kalibrację A4 w zakresie 400–480 Hz. Po zamknięciu tunera wraca
dotychczasowe ustawienie odsłuchu.

**Tor sygnałowy** to główna zakładka. Przeciągnij blok za uchwyt lub użyj
strzałek. Przełącznik każdego bloku omija go w dźwięku, zachowując pozycję
i ustawienia. **Dodaj efekt** udostępnia Overdrive, Delay i Reverb. Kliknij
nazwę efektu, aby otworzyć jego ustawienia. Kliknięcie nazwy wzmacniacza lub
kolumny otwiera ich widok. Bypass na dole okna omija cały tor.

W ustawieniach efektu wybierz pole **Charakter**. Delay oferuje **Digital**
z czystymi powtórkami, **Tape** z ciemniejszym echem i modulacją oraz
**Ping-Pong** z naprzemiennymi powtórkami stereo. Możesz ustawić czas,
feedback i poziom echa. Reverb oferuje **Room** z krótszymi odbiciami,
gęstszy **Plate** i **Hall** z dłuższym ogonem. Typy i parametry zapisują
się w presetach. Starsze presety używają ustawień Digital i Room.
Te warianty są dostępne w aktualnym EXE.

Wejście i wyjście są stałe. NAM oraz Dual IR sumują wejście stereo do mono na
wejściu danego bloku. Dual IR tworzy stereo na wyjściu. Przy aktywnym modelu
amp-cab blok Dual IR jest automatycznie omijany.

**SAVE AS** tworzy nazwany preset, a **SAVE** aktualizuje wybrany zapis.
Wybór zapisanych presetów jest w rozwijanym menu pod ich nazwą. Zapis obejmuje
kolejność, przełączniki, parametry efektów i kopię aktywnego NAM w lokalnym katalogu `Presets`
obok ustawień aplikacji w profilu Windows. Po uruchomieniu aplikacja odtwarza
ostatni zapisany lub wybrany preset z tego katalogu bez logowania do TONE3000.
Odsłuch trzeba włączyć ręcznie.

Inferencję wykonuje [NeuralAmpModelerCore v0.6.2](https://github.com/sdatkinson/NeuralAmpModelerCore/tree/v0.6.2)
z [Eigen 3.4.0](https://gitlab.com/libeigen/eigen/-/tree/3.4.0).

Do kompilacji potrzebne są CMake 3.22 lub nowszy, kompilator C++20 i JUCE 8.0.12. CMake pobiera przypiętą
wersję JUCE przy pierwszej konfiguracji. Można wskazać lokalną kopię źródeł przez
`-DFETCHCONTENT_SOURCE_DIR_JUCE=/ścieżka/do/JUCE`.

### Windows x64

Zainstaluj Visual Studio 2022 lub Build Tools 2022 z pakietem **Desktop development with C++**
i Windows SDK. W terminalu, w katalogu repozytorium, uruchom:

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64 --parallel
ctest --preset windows-x64
```

Plik `Gitarowe Cukierki.exe` znajdziesz w
`build/windows-x64/apps/standalone/desktop/gitarowe_cukierki_artefacts/Release`.
W **Ustawieniach audio** wybierz **Windows Audio** (WASAPI), wejście interfejsu i wyjście
słuchawkowe. Jeśli wejście jest niedostępne, sprawdź dostęp aplikacji klasycznych do
mikrofonu w ustawieniach prywatności systemu Windows.

Nowy panel pozwala wybrać wejście instrumentu, kanały wyjściowe
i wejścia MIDI. **Test** wysyła ton bezpośrednio na wybrane wyjścia.
Odczyt **Wejście DI** pokazuje, czy sygnał dociera z instrumentu. Bufor podaje
rozmiar w próbkach i czas w milisekundach. **Uruchom ponownie** ponownie otwiera
urządzenie z aktualną konfiguracją.

Dotychczasowe EXE korzysta z domyślnych backendów JUCE, gdzie ASIO jest
wyłączone. Preset `windows-x64-asio` włącza `GC_ENABLE_ASIO` i używa
nagłówków ASIO dostarczonych z JUCE. W systemie musi być zainstalowany
64-bitowy sterownik ASIO producenta interfejsu. W tym wariancie przycisk
**Panel sterownika** otwiera ustawienia sterownika, jeśli je udostępnia.
Dystrybucja wariantu ASIO podlega warunkom [licencji ASIO SDK dołączonej do JUCE](https://github.com/juce-framework/JUCE/blob/8.0.12/modules/juce_audio_devices/native/asio/LICENSE.txt).

### Linux

Na Debianie i Ubuntu przygotuj zależności:

```bash
sudo apt install build-essential cmake pkg-config libasound2-dev libfreetype-dev \
  libfontconfig1-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev \
  libxcursor-dev libxrender-dev
```

```bash
cmake -S . -B build -DGC_BUILD_DESKTOP_APP=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target gitarowe_cukierki --parallel
```

W typowej kompilacji na Linuksie plik wykonywalny to
`build/apps/standalone/desktop/gitarowe_cukierki_artefacts/Release/Gitarowe Cukierki`.
Na Linuksie można włączyć też JACK przez `-DGC_DESKTOP_JACK=ON`.
Potrzebne są nagłówki JACK, np. z pakietu `libjack-jackd2-dev`, i działający serwer JACK.
Rdzeń i demo konsolowe nadal można budować bez JUCE, pozostawiając domyślne
`GC_BUILD_DESKTOP_APP=OFF`.

Podłącz gitarę do wejścia Hi-Z i słuchawki do interfejsu. W **Ustawieniach audio**
wybierz urządzenie, kanał wejściowy oraz wyjścia. Ustaw częstotliwość na 48 kHz
i bufor na 128 próbek, jeśli urządzenie oferuje te wartości. Wróć do presetu i kliknij
**Włącz odsłuch**. Odsłuch startuje wyciszony i wycisza się przy zmianie urządzenia.
Na pasku stanu zobaczysz aktualny czas bufora oraz, gdy sterownik dostarcza te dane,
zgłoszone opóźnienie wejścia i wyjścia. Pomiar fizycznej pętli audio nadal jest w planie.

Build desktopowy korzysta z JUCE. Warunki jego dystrybucji opisuje
[licencja JUCE](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md).

## Budowanie i weryfikacja rdzenia (`CMake` + `CTest`)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/gc_standalone_demo
```
