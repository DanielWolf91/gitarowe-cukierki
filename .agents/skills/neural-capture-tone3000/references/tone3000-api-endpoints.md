# TONE3000 API v1 — Referencja Techniczna dla Gitarowych Cukierków

Bazowy URL: `https://www.tone3000.com/api/v1`

## 1. Przepływy OAuth 2.0 + PKCE (`S256`)

- **Autoryzacja / Przeglądarka Brzmień**:
  `GET /oauth/authorize`
  - Wymagane: `client_id` (`t3k_pub_...`), `redirect_uri`, `response_type=code`, `code_challenge`, `code_challenge_method=S256`, `state`.
  - Opcjonalne sterowanie przepływem:
    - brak `prompt` — czyste logowanie konta,
    - `prompt=select_tone` — otwiera katalog TONE3000 i zwraca wybrane `tone_id` w callbacku,
    - `prompt=load_tone&tone_id=<ID>` — weryfikuje dostęp do tonu lub pozwala wskazać zamiennik.
  - Kluczowe filtry katalogu:
    - `architecture=2` (**zawsze przekazuj jawnie dla NAM A2!**),
    - `gears=amp_amp-cab_pedal_cab_outboard` (wartości łączone podkreślnikiem `_`; unikaj przestarzałych `full-rig` i `ir` w polu `gears`),
    - `format=nam` lub `format=ir` (nie używaj przestarzałego `platform`),
    - `calibrated=true` (filtruje do modeli ze skalibrowanym dBu),
    - `preview=true` & `menubar=true` (odsłuch AudioWorklet i pasek nawigacji w WebView).
  - Obsługa zamknięcia okna: callback może zawierać `canceled=true` *wraz z ważnym `code`* (gdy użytkownik zalogował się, ale zamknął wybór tonu) — wymień wtedy `code` na tokeny sesji!

- **Wymiana i Odświeżanie Tokenu**:
  `POST /oauth/token` (`application/x-www-form-urlencoded`)
  - Wymiana kodu: `grant_type=authorization_code`, `code`, `code_verifier`, `redirect_uri`, `client_id`.
  - Odświeżenie (wykonuj ~60 s przed `expires_in`, z mutexem single-flight po stronie klienta HTTP): `grant_type=refresh_token`, `refresh_token`, `client_id`.

- **Device Authorization (RFC 8628 — tryb sceniczny / Linux / bez przeglądarki)**:
  1. `POST /oauth/device_authorization` z `client_id` -> zwraca `device_code`, `user_code` (`XXXX-XXXX`), `verification_uri` (`https://www.tone3000.com/activate`), `verification_uri_complete` (do wyrenderowania jako kod QR!), `interval` (5 s).
  2. Odpytuj `POST /oauth/token` z `grant_type=urn:ietf:params:oauth:grant-type:device_code`, `device_code`, `client_id` (obsłuż `authorization_pending` oraz `slow_down` zwiększające odstęp o +5 s).

## 2. Kluczowe Endpointy Katalogu i Pobierania

Wszystkie zapytania wymagają nagłówka `Authorization: Bearer <access_token>` (w tym pobieranie samego pliku spod `model_url`!). Limit domyślny: `100 req/min`.

| Endpoint | Zastosowanie |
| :--- | :--- |
| `GET /user` | Profil zalogowanego użytkownika |
| `GET /tones/trending?gear=amp-cab` | Top 10 popularnych brzmień |
| `GET /tones/latest` | 10 najnowszych brzmień (`nam` i `ir`) |
| `GET /tones/favorited`, `/downloaded`, `/created` | Synchronizacja kolekcji użytkownika (`page`, `page_size`, `gear`, `query`) |
| `GET /tones/{id}?architecture=2` | Szczegóły tonu i liczniki modeli (`a1_models_count`, `a2_models_count`, `custom_models_count`) |
| `GET /models?tone_id={id}&architecture=2` | Lista plików modeli w ramach tonu; każdy obiekt zawiera `model_url` oraz `content_hash` |
| `PUT /tones/{id}/favorite` / `DELETE` | Dodawanie / usuwanie z ulubionych z poziomu aplikacji |
| `GET /models/lookup?content_hash={hash}` | Identyfikacja lokalnego pliku na dysku (`nam-content-v1:<64hex>` lub `ir-content-v1:<64hex>`) |

> **Uwaga**: Nie używaj `GET /tones/{id}/download` (ZIP) w standardowym kliencie (zwraca `403` bez statusu partnera) — zawsze pobieraj wybrane modele pojedynczo przez `model_url` z `GET /models?tone_id={id}`! Monitoruj też nagłówek odpowiedzi `X-Tone3000-Deprecations`.

## 3. Wyszukiwanie Dźwiękiem Tone2Vec (`tone2vec-128-v1`)

- `GET /models/{id}/embedding` — pobiera znormalizowany wektor `128 float` (L2 = 1.0) dla danego modelu NAM A2.
- `POST /embeddings` — przyjmuje nagranie audio (`2–60 s`, mono `48 kHz` `24-bit WAV`) oraz opcjonalnie odpowiadający mu ślad `DI`; zwraca 128-wymiarowy wektor barwy niezależny od zagranych nut.
- `POST /models/similar` — przyjmuje ID modelu lub wektor `128 float` oraz opcjonalne filtry (`gears`, `creators`, `makes`, `tags`) i zwraca do 25 najbliższych brzmieniowo modeli NAM A2 (iloczyn skalarny = podobieństwo cosinusowe; `> 0.85` oznacza bardzo bliskie brzmienie, `> 0.90` w 95% ten sam typ wzmacniacza).
