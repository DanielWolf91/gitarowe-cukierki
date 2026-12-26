#pragma once

#include <juce_core/juce_core.h>
#include "NamAmp.hpp"
#include "LocalToneLibrary.hpp"
#include "ToneSessionStore.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <optional>
#include <utility>

namespace gc::desktop {

// OAuth Device Authorization stays in native code. The studio view receives only
// the short user code, status and display fields from the catalog.
class Tone3000Access {
public:
    static constexpr auto activationUrl = "https://www.tone3000.com/activate";

    explicit Tone3000Access(juce::File library) : library_(std::move(library)), downloaded_(library_.list()) {}

    void configure(juce::String key) {
        knownClient_ = validClient(key) ? key : juce::String{};
        dirty_ = true;
    }

    void resume() {
        if (busy() || connected()) return;
        const auto session = ToneSessionStore::read();
        if (!validClient(session.clientId) || session.refreshToken.isEmpty()) return;
        clientId_ = knownClient_ = session.clientId;
        refreshToken_ = session.refreshToken;
        refresh();
    }

    juce::String publicClientId() const { return knownClient_; }

    void connect(juce::String key) {
        if (busy() || connected() || deviceCode_.isNotEmpty()) return;
        key = key.trim();
        if (key.isEmpty()) key = knownClient_;
        if (!validClient(key)) {
            setStatus(u8"Potrzebny jest Publishable Key zaczynający się od t3k_pub_.");
            return;
        }
        refreshToken_.clear();
        clientId_ = knownClient_ = std::move(key);
        setStatus(u8"Pobieram kod logowania…");
        start(Operation::device, "/oauth/device_authorization",
              "client_id=" + formValue(clientId_));
    }

    void disconnect() {
        ToneSessionStore::erase();
        refreshToken_.clear();
        resetOnline();
        setStatus(u8"Rozłączono TONE3000. Pobrana biblioteka pozostaje dostępna.");
    }

    void resetOnline() {
        discardResult_ = busy();
        clientId_.clear();
        deviceCode_.clear();
        userCode_.clear();
        activationPending_ = false;
        activationUri_.clear();
        accessToken_.clear();
        results_.clear();
        models_.clear();
        modelUrls_.clear();
        modelIds_.clear();
    }

    void search(juce::String query) {
        if (!connected() || busy()) return;
        query = query.trim().substring(0, 100);
        results_.clear();
        models_.clear();
        modelUrls_.clear();
        modelIds_.clear();
        setStatus(u8"Pobieram brzmienia…");
        const auto path = query.isEmpty() ? juce::String{"/tones/trending"}
            : "/tones/search?format=nam&architecture=2&page_size=12&query=" + formValue(query);
        start(Operation::catalog, path, {}, accessToken_);
    }

    void listModels(int id) {
        if (!connected() || busy() || id <= 0) return;
        const auto* tone = std::find_if(results_.begin(), results_.end(), [id](const auto& entry) {
            return static_cast<int>(entry.getProperty("id", 0)) == id;
        });
        if (tone == results_.end()) return;
        catalogCab_ = tone->getProperty("gear", {}).toString() == "amp-cab";
        catalogTitle_ = tone->getProperty("title", {}).toString();
        models_.clear();
        modelUrls_.clear();
        modelIds_.clear();
        setStatus(u8"Pobieram listę modeli NAM A2…");
        start(Operation::models, "/models?tone_id=" + juce::String(id) + "&architecture=2", {}, accessToken_);
    }

    void loadModel(int index, double deviceRate) {
        if (!connected() || busy() || !juce::isPositiveAndBelow(index, modelUrls_.size())) return;
        if (deviceRate <= 0) { setStatus(u8"Najpierw wybierz urządzenie w ustawieniach audio."); return; }
        operation_ = Operation::load;
        includesCab_ = catalogCab_;
        pendingName_ = models_[index].toString();
        auto url = modelUrls_[index];
        auto token = accessToken_;
        setStatus(u8"Pobieram i przygotowuję model NAM…");
        request_ = std::async(std::launch::async, [url, token, deviceRate] {
            return downloadModel(url, token, deviceRate);
        });
    }

    void download(int index) {
        if (!connected() || busy() || !juce::isPositiveAndBelow(index, modelIds_.size())) return;
        const auto id = modelIds_[index];
        if (!LocalToneLibrary::valid(id)) {
            setStatus(u8"Nieprawidłowy identyfikator modelu TONE3000.");
            return;
        }
        operation_ = Operation::download;
        const auto name = (catalogTitle_ + " / " + models_[index].toString()).substring(0, 100);
        const auto url = modelUrls_[index];
        const auto token = accessToken_;
        const auto includesCab = catalogCab_;
        const auto library = library_;
        setStatus(u8"Pobieram model do biblioteki offline…");
        request_ = std::async(std::launch::async, [library, id, name, url, token, includesCab] {
            auto reply = fetchModel(url, token);
            if (reply.bytes.getSize() == 0) return reply;
            try {
                NamAmp model(static_cast<const char*>(reply.bytes.getData()), reply.bytes.getSize(), 0.0);
                reply.message = library.save(id, {name, model.rate, includesCab}, model.source)
                    ? u8"Model zapisany w pobranych brzmieniach." : u8"Nie udało się zapisać modelu na dysku.";
            } catch (const std::exception&) {
                reply.message = u8"Nie udało się odczytać tego pliku jako modelu mono NAM.";
            }
            return reply;
        });
    }

    bool loadDownloaded(const juce::String& id, double rate) {
        if (busy()) return false;
        const auto item = library_.load(id);
        if (!item) {
            setStatus(u8"Brak lokalnego pliku NAM w bibliotece.");
            return false;
        }
        if (rate <= 0.0) {
            setStatus(u8"Najpierw wybierz urządzenie w ustawieniach audio.");
            return false;
        }
        if (rate != item->rate) {
            setStatus(juce::String{u8"Ustaw urządzenie audio na "} + juce::String(item->rate, 0) + " Hz.");
            return false;
        }
        return loadLocal(library_.file(id), item->name, rate, item->includesCab);
    }

    std::unique_ptr<NamAmp> takeModel() { return std::move(readyModel_); }
    bool isBusy() const noexcept { return busy(); }
    juce::String activeName() const { return activeName_; }
    bool loadLocal(juce::File file, juce::String name, double rate, bool includesCab) {
        if (busy() || rate <= 0.0) return false;
        pendingName_ = std::move(name);
        includesCab_ = includesCab;
        operation_ = Operation::load;
        setStatus(u8"Odtwarzam zapisany model NAM…");
        request_ = std::async(std::launch::async, [file, rate] {
            juce::MemoryBlock data;
            if (!file.existsAsFile() || file.getSize() > maxModelBytes || !file.loadFileAsData(data)) {
                Reply reply;
                reply.message = u8"Brak lokalnego pliku NAM dla tego presetu.";
                return reply;
            }
            return decodeModel(data, rate);
        });
        return true;
    }
    bool includesCab() const noexcept { return includesCab_; }
    void deviceChanged() { setStatus(u8"Zmieniono częstotliwość urządzenia. Załaduj model ponownie."); }
    void setLoaded(bool loaded, bool includesCab) {
        activeName_ = loaded ? pendingName_ : juce::String{};
        activeCab_ = loaded && includesCab;
        setStatus(loaded ? u8"Model w torze. Włącz ponownie odsłuch." : u8"Przywrócono Studio Crunch.");
    }

    void tick() {
        if (busy()) {
            if (request_.wait_for(std::chrono::seconds{0}) != std::future_status::ready) return;
            const auto operation = operation_;
            auto reply = request_.get();
            if (!std::exchange(discardResult_, false)) complete(std::move(reply));
            if (operation == Operation::download) downloaded_ = library_.list();
            dirty_ = true;
            return;
        }

        const auto now = Clock::now();
        if (accessToken_.isNotEmpty() && now >= expiresAt_) {
            accessToken_.clear();
            dirty_ = true;
        }
        if (busy() || readyModel_) return;
        if (deviceCode_.isEmpty()) {
            if (refreshToken_.isNotEmpty() && now >= refreshAt_) refresh();
            return;
        }
        if (now >= expiresAt_) {
            finishDevice(u8"Kod logowania wygasł. Połącz ponownie.");
        } else if (now >= nextPoll_) {
            start(Operation::token, "/oauth/token",
                  "grant_type=" + formValue("urn:ietf:params:oauth:grant-type:device_code")
                    + "&client_id=" + formValue(clientId_) + "&device_code=" + formValue(deviceCode_));
        }
    }

    std::optional<juce::var> takeUpdate() {
        if (!dirty_) return {};
        dirty_ = false;
        auto* state = new juce::DynamicObject();
        state->setProperty("status", status_);
        state->setProperty("code", userCode_);
        state->setProperty("connected", connected());
        state->setProperty("pending", deviceCode_.isNotEmpty());
        state->setProperty("busy", busy());
        state->setProperty("results", juce::var(results_));
        state->setProperty("models", juce::var(models_));
        state->setProperty("active", activeName_);
        state->setProperty("activeCab", activeCab_);
        state->setProperty("configured", validClient(knownClient_));
        state->setProperty("canDisconnect", connected() || deviceCode_.isNotEmpty() || refreshToken_.isNotEmpty());
        state->setProperty("downloaded", downloaded_);
        return juce::var(state);
    }

    void requestUpdate() noexcept { dirty_ = true; }
    bool hasUserCode() const noexcept { return userCode_.isNotEmpty(); }
    juce::String userCode() const { return userCode_; }
    juce::URL activationLink() const {
        return juce::URL{activationUri_.isEmpty() ? juce::String{activationUrl} : activationUri_};
    }
    bool takeActivationRequest() { return std::exchange(activationPending_, false); }

private:
    using Clock = std::chrono::steady_clock;
    enum class Operation { device, token, refresh, catalog, models, load, download };
    struct Reply {
        int status = 0;
        juce::var body;
        std::unique_ptr<NamAmp> model;
        juce::String message;
        juce::MemoryBlock bytes;
    };
    static constexpr int maxModelBytes = 8 * 1024 * 1024;

    bool busy() const noexcept { return request_.valid(); }
    bool connected() const noexcept { return accessToken_.isNotEmpty(); }
    static bool validClient(const juce::String& key) {
        return key.startsWith("t3k_pub_") && key.length() > 8 && key.length() <= 256
            && key.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
    }

    void refresh() {
        setStatus(u8"Odnawiam sesję TONE3000…");
        start(Operation::refresh, "/oauth/token",
              "grant_type=refresh_token&client_id=" + formValue(clientId_)
                  + "&refresh_token=" + formValue(refreshToken_));
        refreshAt_ = Clock::now() + std::chrono::seconds{60};
    }
    static juce::String formValue(const juce::String& value) {
        return juce::URL::addEscapeChars(value, true);
    }

    static Reply fetch(const juce::String& path, const juce::String& form,
                       const juce::String& bearer) {
        Reply reply;
        auto url = juce::URL{"https://www.tone3000.com/api/v1" + path};
        juce::String headers = "Accept: application/json\r\n";
        const bool post = form.isNotEmpty();
        if (post) {
            url = url.withPOSTData(form);
            headers += "Content-Type: application/x-www-form-urlencoded\r\n";
        }
        if (bearer.isNotEmpty())
            headers += "Authorization: Bearer " + bearer + "\r\n";
        auto stream = url.createInputStream(juce::URL::InputStreamOptions{juce::URL::ParameterHandling::inAddress}
            .withHttpRequestCmd(post ? "POST" : "GET")
            .withExtraHeaders(headers).withStatusCode(&reply.status)
            .withNumRedirectsToFollow(0).withConnectionTimeoutMs(5000));
        if (!stream) return reply;
        constexpr int maxBytes = 512 * 1024;
        juce::MemoryBlock data;
        if (stream->readIntoMemoryBlock(data, maxBytes + 1) <= maxBytes && data.getSize() > 0) {
            const auto body = juce::String::fromUTF8(static_cast<const char*>(data.getData()),
                                                     static_cast<int>(data.getSize()));
            juce::JSON::parse(body, reply.body);
        }
        return reply;
    }

    static Reply fetchModel(juce::String url, const juce::String& token) {
        Reply reply;
        for (int attempts = 0; attempts < 3; ++attempts) {
            if (url.startsWithChar('/')) url = "https://www.tone3000.com" + url;
            if (!url.startsWith("https://") || url.containsAnyOf("\r\n")) break;
            // Credentials only go to the documented API origin, even across a redirect.
            const auto headers = url.startsWith("https://www.tone3000.com/")
                ? "Authorization: Bearer " + token + "\r\n" : juce::String{};
            juce::StringPairArray response;
            auto stream = juce::URL{url}.createInputStream(
                juce::URL::InputStreamOptions{juce::URL::ParameterHandling::inAddress}
                    .withExtraHeaders(headers).withStatusCode(&reply.status).withResponseHeaders(&response)
                    .withNumRedirectsToFollow(0).withConnectionTimeoutMs(8000));
            if (reply.status >= 300 && reply.status < 400) {
                url = response.getValue("Location", {});
                continue;
            }
            if (!stream || reply.status != 200) break;
            juce::MemoryBlock data;
            if (stream->readIntoMemoryBlock(data, maxModelBytes + 1) > maxModelBytes || data.getSize() == 0) break;
            reply.bytes = std::move(data);
            return reply;
        }
        reply.message = reply.status == 200 ? u8"Plik NAM jest pusty lub za duży." : errorStatus(reply.status);
        return reply;
    }

    static Reply downloadModel(const juce::String& url, const juce::String& token, double rate) {
        auto reply = fetchModel(url, token);
        if (reply.bytes.getSize() != 0) return decodeModel(reply.bytes, rate);
        return reply;
    }

    static Reply decodeModel(const juce::MemoryBlock& data, double rate) {
        Reply reply;
        if (data.getSize() == 0 || data.getSize() > maxModelBytes) {
            reply.message = u8"Plik NAM jest pusty lub za duży.";
            return reply;
        }
        try {
            auto model = std::make_unique<NamAmp>(static_cast<const char*>(data.getData()), data.getSize(), rate);
            if (model->rate == rate) reply.model = std::move(model);
            else reply.message = juce::String{u8"Ten model wymaga ustawienia urządzenia na "}
                + juce::String(model->rate, 0) + " Hz.";
        } catch (const std::exception&) {
            reply.message = u8"Nie udało się odczytać tego pliku jako modelu mono NAM.";
        }
        return reply;
    }

    void start(Operation operation, juce::String path, juce::String form, juce::String bearer = {}) {
        operation_ = operation;
        request_ = std::async(std::launch::async,
                              [path = std::move(path), form = std::move(form), bearer = std::move(bearer)] {
            return fetch(path, form, bearer);
        });
        dirty_ = true;
    }

    void complete(Reply reply) {
        const auto& body = reply.body;
        const auto error = body.getProperty("error", {}).toString();
        const bool ok = reply.status == 200;
        if (operation_ == Operation::load) {
            readyModel_ = std::move(reply.model);
            setStatus(readyModel_ ? u8"Model gotowy. Włącz ponownie odsłuch." : reply.message);
        } else if (operation_ == Operation::download) {
            setStatus(reply.message);
        } else if (operation_ == Operation::device) {
            const auto secret = body.getProperty("device_code", {}).toString();
            const auto code = body.getProperty("user_code", {}).toString();
            const auto expires = static_cast<int>(body.getProperty("expires_in", 0));
            if (error == "invalid_client") {
                finishDevice(u8"TONE3000 nie rozpoznaje tego Publishable Key. Sprawdź klucz w ustawieniach konta.");
                return;
            }
            if (!ok || secret.isEmpty() || code.isEmpty() || code.length() > 32 || expires <= 0) {
                finishDevice(ok ? u8"Nieprawidłowa odpowiedź logowania TONE3000." : errorStatus(reply.status));
                return;
            }
            deviceCode_ = secret;
            userCode_ = code;
            const auto verification = body.getProperty("verification_uri_complete", {}).toString();
            if (verification.startsWith(juce::String{activationUrl} + "?")
                && !verification.containsAnyOf("\r\n")) activationUri_ = verification;
            activationPending_ = true;
            pollInterval_ = std::chrono::seconds{std::clamp(static_cast<int>(body.getProperty("interval", 5)), 5, 600)};
            expiresAt_ = Clock::now() + std::chrono::seconds{std::min(expires, 3600)};
            nextPoll_ = Clock::now() + pollInterval_;
            setStatus(u8"Otwórz TONE3000, wpisz kod i zatwierdź dostęp.");
        } else if (operation_ == Operation::token || operation_ == Operation::refresh) {
            const bool renewing = operation_ == Operation::refresh;
            const auto token = body.getProperty("access_token", {}).toString();
            const auto newRefreshToken = body.getProperty("refresh_token", {}).toString();
            const auto expires = static_cast<int>(body.getProperty("expires_in", 0));
            if (ok && expires > 0 && token.isNotEmpty()
                && !token.containsAnyOf("\r\n \t")) {
                const bool openCatalog = !renewing || !connected();
                accessToken_ = token;
                const auto now = Clock::now();
                expiresAt_ = now + std::chrono::seconds{expires};
                refreshAt_ = now + std::chrono::seconds{std::max(expires / 2, expires - 60)};
                finishDevice(u8"Połączono z TONE3000.");
                if (newRefreshToken.isNotEmpty()) {
                    refreshToken_ = newRefreshToken;
                    if (!ToneSessionStore::save(clientId_, refreshToken_)) {
                        ToneSessionStore::erase();
                        setStatus(u8"Połączono. Windows nie zapisał sesji.");
                        return;
                    }
                } else if (!renewing) {
                    ToneSessionStore::erase();
                    setStatus(u8"Połączono. TONE3000 nie udostępniło tokenu odnowienia.");
                    return;
                }
                if (openCatalog) search({});
            } else if (renewing) {
                if (error == "invalid_grant" || error == "invalid_client" || reply.status == 401) {
                    disconnect();
                    setStatus(u8"Sesja TONE3000 wygasła. Zaloguj się ponownie.");
                } else {
                    setStatus(errorStatus(reply.status));
                }
            } else if (error == "authorization_pending" || error == "slow_down"
                       || reply.status == 429 || reply.status == 0 || reply.status >= 500) {
                if (error != "authorization_pending")
                    pollInterval_ = std::min(pollInterval_ + std::chrono::seconds{5}, std::chrono::seconds{600});
                nextPoll_ = Clock::now() + pollInterval_;
            } else {
                finishDevice(error == "access_denied" ? u8"Odmówiono dostępu."
                             : error == "expired_token" ? u8"Kod logowania wygasł." : errorStatus(reply.status));
            }
        } else if (reply.status == 401) {
            accessToken_.clear();
            refreshAt_ = Clock::now();
            setStatus(u8"Sesja TONE3000 jest nieaktywna.");
        } else if (!ok) {
            setStatus(errorStatus(reply.status));
        } else if (operation_ == Operation::models) {
            const auto data = body.getProperty("data", {});
            if (const auto* items = data.getArray()) {
                for (const auto& item : *items) {
                    if (models_.size() == 24) break;
                    const auto url = item.getProperty("model_url", {}).toString();
                    if (url.isEmpty()) continue;
                    const auto name = item.getProperty("name", {}).toString().substring(0, 100);
                    models_.add(name.isEmpty() ? "NAM " + item.getProperty("id", {}).toString() : name);
                    modelUrls_.add(url);
                    modelIds_.add(item.getProperty("id", {}).toString());
                }
            }
            setStatus(models_.isEmpty() ? u8"Brak modeli NAM A2." : u8"Wybierz model do pobrania lub dodania do toru.");
        } else {
            const auto data = body.getProperty("data", {});
            if (const auto* items = data.getArray()) {
                for (const auto& item : *items) {
                    if (results_.size() == 12) break;
                    const auto title = item.getProperty("title", {}).toString().substring(0, 200);
                    const auto id = item.getProperty("id", 0);
                    if (title.isEmpty() || static_cast<int>(id) <= 0) continue;
                    auto row = std::make_unique<juce::DynamicObject>();
                    row->setProperty("id", id);
                    row->setProperty("title", title);
                    row->setProperty("gear", item.getProperty("gear", {}));
                    results_.add(juce::var(row.release()));
                }
                setStatus(results_.isEmpty() ? u8"Nie znaleziono brzmień." : u8"Połączono z katalogiem TONE3000.");
            } else {
                setStatus(u8"Nieprawidłowa odpowiedź katalogu TONE3000.");
            }
        }
    }

    static juce::String errorStatus(int code) {
        if (code == 0) return u8"Nie można połączyć się z TONE3000.";
        if (code == 429) return u8"Limit zapytań TONE3000. Spróbuj za chwilę.";
        return juce::String{u8"TONE3000 zwróciło błąd HTTP "} + juce::String(code) + ".";
    }
    void setStatus(juce::String status) {
        status_ = std::move(status);
        dirty_ = true;
    }
    void finishDevice(juce::String status) {
        deviceCode_.clear();
        userCode_.clear();
        activationUri_.clear();
        activationPending_ = false;
        setStatus(std::move(status));
    }

    juce::String knownClient_, clientId_, deviceCode_, userCode_, activationUri_, accessToken_, refreshToken_;
    juce::String status_{u8"Połącz konto, aby przeglądać katalog TONE3000."};
    juce::Array<juce::var> results_, models_;
    juce::StringArray modelUrls_, modelIds_;
    juce::String catalogTitle_, pendingName_, activeName_;
    std::unique_ptr<NamAmp> readyModel_;
    bool includesCab_{false};
    bool activeCab_{false};
    bool catalogCab_{false}, activationPending_{false};
    Clock::time_point expiresAt_{}, nextPoll_{}, refreshAt_{};
    std::chrono::seconds pollInterval_{5};
    std::future<Reply> request_;
    Operation operation_{Operation::device};
    bool discardResult_{false}, dirty_{true};
    LocalToneLibrary library_;
    juce::var downloaded_;
};

} // namespace gc::desktop
