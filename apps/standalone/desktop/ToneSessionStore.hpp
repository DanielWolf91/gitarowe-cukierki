#pragma once

#include <juce_core/juce_core.h>
#include <cstring>
#include <memory>
#include <vector>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincred.h>

namespace gc::desktop {

class ToneSessionStore {
public:
    struct Session { juce::String clientId, refreshToken; };

    static Session read() {
        PCREDENTIALW raw = nullptr;
        if (!CredReadW(target(), CRED_TYPE_GENERIC, 0, &raw)) return {};
        const auto freeCredential = [](CREDENTIALW* credential) { CredFree(credential); };
        const std::unique_ptr<CREDENTIALW, decltype(freeCredential)> value(raw, freeCredential);
        if (!value->UserName || !value->CredentialBlob || !value->CredentialBlobSize) return {};
        return {juce::String(value->UserName),
                juce::String::fromUTF8(reinterpret_cast<const char*>(value->CredentialBlob),
                                       static_cast<int>(value->CredentialBlobSize))};
    }

    static bool save(const juce::String& clientId, const juce::String& refreshToken) {
        auto user = clientId.toWideCharPointer();
        const auto size = refreshToken.getNumBytesAsUTF8();
        if (size == 0 || size > CRED_MAX_CREDENTIAL_BLOB_SIZE) return false;
        // CredWrite copies the credential synchronously.
        std::vector<BYTE> bytes(size);
        std::memcpy(bytes.data(), refreshToken.toRawUTF8(), size);
        CREDENTIALW item{};
        item.Type = CRED_TYPE_GENERIC;
        item.TargetName = const_cast<wchar_t*>(target());
        item.UserName = const_cast<wchar_t*>(user);
        item.Persist = CRED_PERSIST_LOCAL_MACHINE;
        item.CredentialBlob = bytes.data();
        item.CredentialBlobSize = static_cast<DWORD>(size);
        const bool ok = CredWriteW(&item, 0) != FALSE;
        SecureZeroMemory(bytes.data(), bytes.size());
        return ok;
    }

    static void erase() { CredDeleteW(target(), CRED_TYPE_GENERIC, 0); }

private:
    static constexpr const wchar_t* target() { return L"Gitarowe Cukierki:TONE3000 OAuth"; }
};

} // namespace gc::desktop
