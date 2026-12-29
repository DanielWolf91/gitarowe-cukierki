# Zaakceptowany wygląd efektów gitarowych

Użytkownik zaakceptował w rozmowie zestaw trzech fotorealistycznych efektów widzianych z góry.

| Efekt | Kolor obudowy | Napisy na gałkach |
| --- | --- | --- |
| Overdrive | Miedziany, wypalony pomarańcz | DRIVE, TONE, LEVEL |
| Delay | Ciemny, przygaszony niebieski | TIME, FEEDBACK, MIX |
| Reverb | Śliwkowy fiolet | DECAY, TONE, MIX |

Wspólne elementy to metalowe obudowy z zaokrąglonymi rogami, trzy metalowe gałki z oznaczeniem pozycji, kremowe napisy, subtelne grafiki fal, śruby w narożnikach, ciepła dioda i metalowy przełącznik nożny. Tło grafiki jest przezroczyste.

## Sterowanie

Gałki na grafice stanowią miejsca regulacji parametrów. Przełącznik nożny włącza lub omija efekt, a dioda pokazuje jego stan. Wartości liczbowe należy pokazywać poza grafiką urządzenia, zgodnie z zaakceptowanym kierunkiem interfejsu.

W edytorze toru w Windows działają gałka Drive w Overdrive, Time, Feedback i Mix w Delay oraz Mix w Reverb. Przełącznik nożny omija dany efekt. Pozostałe gałki na obrazie są częścią grafiki i oczekują na odpowiednie parametry DSP.

## Stan plików

Zasób `assets/gc_effects.png` przygotowano narzędziem graficznym na podstawie zaakceptowanego obrazu z rozmowy. Zachowuje układ trzech efektów, kolory oraz napisy. Jest to ponownie przygotowany obraz referencyjny, więc szczegóły tekstur mogą różnić się od podglądu w rozmowie.

Arkusz jest osadzany w zasobach aplikacji Windows i dostępny offline. Każdy pedał jest wyświetlany z odpowiedniej jednej trzeciej arkusza. Grafiki są też widoczne w uproszczonej makiecie po wybraniu efektu. EXE w katalogu `downloads` zbudowany z commita `6313ede` zawiera te zmiany.

Weryfikacja zmian pozostaje ograniczona do smoke testów zgodnie z AGENTS.md.
