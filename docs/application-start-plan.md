# Start aplikacji — decyzje i otwarte pytania

## Uzgodnione

- Pierwsze wydanie ma być dostarczane jako **build folderowy**: katalog z aplikacją i wymaganymi plikami, bez instalatora.
- Repozytorium wskazuje JUCE 8 jako docelową warstwę aplikacji desktopowej i Audio I/O.
- Makiety interfejsu są w `docs/ui-mockup.html` i `docs/amp-library.html`.

## Proponowany zakres pierwszego działającego buildu

1. Aplikacja standalone desktop z oknem i widokiem Stage Rig / biblioteki wzmacniaczy.
2. Wybór urządzenia audio i bufora oraz czytelny status wejścia/wyjścia.
3. Podstawowy działający tor audio oparty o istniejący `SignalChainGraph`.
4. Zapis i odczyt podstawowych ustawień/presetu.
5. Budowanie do katalogu, który można skopiować i uruchomić na innym komputerze zgodnym z platformą.

Zakres ten jest propozycją do potwierdzenia. Istniejące makiety HTML są referencją wizualną, nie gotową aplikacją.

## Otwarte decyzje przed implementacją UI i Audio I/O

- **Platforma pierwszego buildu:** potwierdzić Windows jako pierwszy cel; macOS/Linux mogą wejść później.
- **Framework UI:** potwierdzić JUCE 8, już wskazane w backlogu, albo wybrać inną technologię.
- **Pierwsza funkcja audio:** czy MVP ma od razu przepuszczać gitarę przez tor DSP, czy najpierw dostarczyć UI i konfigurację urządzeń.
- **Format presetów:** określić minimalny zestaw parametrów i lokalizację plików.
- **Zasoby i licencje:** zdecydować, które modele NAM, IR, fonty i grafiki można rozprowadzać razem z buildem; na start można użyć zasobów własnych lub pobieranych przez użytkownika.
- **Dystrybucja buildu folderowego:** określić, czy paczka ma zawierać tylko pliki aplikacji i runtime, czy również przykładowe presety / modele.

## Stan techniczny repozytorium

- Rdzeń C++20 i demo DSP istnieją.
- Aktualny `CMakeLists.txt` buduje `gc_standalone_demo` oraz testy; nie definiuje jeszcze aplikacji JUCE ani targetu GUI.
- Warstwa Desktop Audio I/O jest oznaczona jako P0-004 w `TODO.md`.
- Dostępność JUCE 8 i kompilatora na maszynie developerskiej trzeba sprawdzić przed implementacją.

## Proponowana kolejność prac po zamknięciu decyzji

1. Dodać zależność JUCE 8 i target aplikacji standalone w CMake.
2. Zbudować minimalne okno oraz konfigurację urządzenia audio.
3. Podłączyć callback Audio I/O do istniejącego grafu DSP z bezpieczną komunikacją UI/audio.
4. Przenieść uzgodniony ekran makiety do aplikacji natywnej.
5. Skonfigurować eksport buildu folderowego i udokumentować uruchomienie.
