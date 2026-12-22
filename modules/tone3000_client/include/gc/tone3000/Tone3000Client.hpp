#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gc::tone3000 {

/**
 * Dependency-free RFC 6234 SHA-256 + Base64URL implementation for:
 * 1) OAuth 2.0 PKCE (S256) code_challenge generation (Desktop & Android),
 * 2) TONE3000 content_hash computation ("ir-content-v1:<64hex>").
 */
class Sha256 {
public:
    static std::array<std::uint8_t, 32> digest(std::span<const std::uint8_t> data) noexcept {
        static constexpr std::array<std::uint32_t, 64> kTable{
            0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
            0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
            0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
            0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
            0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
            0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
            0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
            0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
        };

        std::array<std::uint32_t, 8> h{
            0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
            0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
        };

        const std::uint64_t bitLen = static_cast<std::uint64_t>(data.size()) * 8ULL;
        std::vector<std::uint8_t> padded(data.begin(), data.end());
        padded.push_back(0x80U);
        while ((padded.size() % 64U) != 56U) {
            padded.push_back(0x00U);
        }
        for (int shift = 56; shift >= 0; shift -= 8) {
            padded.push_back(static_cast<std::uint8_t>((bitLen >> shift) & 0xFFU));
        }

        auto rotr = [](std::uint32_t x, unsigned n) noexcept -> std::uint32_t {
            return (x >> n) | (x << (32U - n));
        };

        for (std::size_t chunk = 0; chunk < padded.size(); chunk += 64U) {
            std::array<std::uint32_t, 64> w{};
            for (std::size_t i = 0; i < 16U; ++i) {
                const std::size_t idx = chunk + i * 4U;
                w[i] = (static_cast<std::uint32_t>(padded[idx]) << 24U) |
                       (static_cast<std::uint32_t>(padded[idx + 1]) << 16U) |
                       (static_cast<std::uint32_t>(padded[idx + 2]) << 8U) |
                       (static_cast<std::uint32_t>(padded[idx + 3]));
            }
            for (std::size_t i = 16U; i < 64U; ++i) {
                const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3U);
                const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10U);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }

            std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
            std::uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];

            for (std::size_t i = 0; i < 64U; ++i) {
                const std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
                const std::uint32_t ch = (e & f) ^ ((~e) & g);
                const std::uint32_t temp1 = hh + S1 + ch + kTable[i] + w[i];
                const std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
                const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                const std::uint32_t temp2 = S0 + maj;

                hh = g;
                g = f;
                f = e;
                e = d + temp1;
                d = c;
                c = b;
                b = a;
                a = temp1 + temp2;
            }

            h[0] += a; h[1] += b; h[2] += c; h[3] += d;
            h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }

        std::array<std::uint8_t, 32> out{};
        for (std::size_t i = 0; i < 8U; ++i) {
            out[i * 4U]     = static_cast<std::uint8_t>((h[i] >> 24U) & 0xFFU);
            out[i * 4U + 1] = static_cast<std::uint8_t>((h[i] >> 16U) & 0xFFU);
            out[i * 4U + 2] = static_cast<std::uint8_t>((h[i] >> 8U) & 0xFFU);
            out[i * 4U + 3] = static_cast<std::uint8_t>(h[i] & 0xFFU);
        }
        return out;
    }

    static std::string toHex(std::span<const std::uint8_t> bytes) {
        static constexpr char kHex[] = "0123456789abcdef";
        std::string res;
        res.reserve(bytes.size() * 2U);
        for (std::uint8_t b : bytes) {
            res.push_back(kHex[(b >> 4U) & 0x0FU]);
            res.push_back(kHex[b & 0x0FU]);
        }
        return res;
    }

    static std::string base64UrlNoPadding(std::span<const std::uint8_t> bytes) {
        static constexpr char kAlphabet[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        std::string out;
        out.reserve(((bytes.size() + 2U) / 3U) * 4U);

        std::size_t i = 0;
        while (i + 3U <= bytes.size()) {
            const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16U) |
                                         (static_cast<std::uint32_t>(bytes[i + 1]) << 8U) |
                                         static_cast<std::uint32_t>(bytes[i + 2]);
            out.push_back(kAlphabet[(triple >> 18U) & 0x3FU]);
            out.push_back(kAlphabet[(triple >> 12U) & 0x3FU]);
            out.push_back(kAlphabet[(triple >> 6U) & 0x3FU]);
            out.push_back(kAlphabet[triple & 0x3FU]);
            i += 3U;
        }
        const std::size_t rem = bytes.size() - i;
        if (rem == 1U) {
            const std::uint32_t val = static_cast<std::uint32_t>(bytes[i]) << 16U;
            out.push_back(kAlphabet[(val >> 18U) & 0x3FU]);
            out.push_back(kAlphabet[(val >> 12U) & 0x3FU]);
        } else if (rem == 2U) {
            const std::uint32_t val = (static_cast<std::uint32_t>(bytes[i]) << 16U) |
                                      (static_cast<std::uint32_t>(bytes[i + 1]) << 8U);
            out.push_back(kAlphabet[(val >> 18U) & 0x3FU]);
            out.push_back(kAlphabet[(val >> 12U) & 0x3FU]);
            out.push_back(kAlphabet[(val >> 6U) & 0x3FU]);
        }
        return out;
    }
};

/**
 * Tone2Vec 128-dimensional embedding vector ("tone2vec-128-v1") for Search-by-Audio
 * and Related Tones similarity scoring on TONE3000.
 */
struct Tone2VecEmbedding {
    static constexpr std::size_t kDimensions = 128;
    std::array<float, kDimensions> values{};

    float cosineSimilarity(const Tone2VecEmbedding& other) const noexcept {
        double dot = 0.0;
        double normA = 0.0;
        double normB = 0.0;
        for (std::size_t i = 0; i < kDimensions; ++i) {
            dot += static_cast<double>(values[i]) * static_cast<double>(other.values[i]);
            normA += static_cast<double>(values[i]) * static_cast<double>(values[i]);
            normB += static_cast<double>(other.values[i]) * static_cast<double>(other.values[i]);
        }
        const double denom = std::sqrt(normA) * std::sqrt(normB);
        return (denom > 1e-12) ? static_cast<float>(dot / denom) : 0.0f;
    }
};

/**
 * TONE3000 API v1 OAuth 2.0 PKCE & Content Hash helper.
 * Never embeds t3k_cs_ secret keys; uses client_id (Publishable Key t3k_pub_...).
 */
class Tone3000ApiHelper {
public:
    static constexpr std::string_view kBaseApiUrl = "https://www.tone3000.com/api/v1";

    static std::string computePkceCodeChallengeS256(std::string_view codeVerifier) {
        std::span<const std::uint8_t> bytes(
            reinterpret_cast<const std::uint8_t*>(codeVerifier.data()), codeVerifier.size());
        const auto hash = Sha256::digest(bytes);
        return Sha256::base64UrlNoPadding(hash);
    }

    /**
     * Computes official TONE3000 IR content hash:
     * "ir-content-v1:" + hex(SHA-256("ir-content-v1\0" + wavDataChunkBytes))
     */
    static std::string computeIrContentHashV1(std::span<const std::uint8_t> wavDataChunkBytes) {
        static constexpr std::string_view kPrefix = "ir-content-v1";
        std::vector<std::uint8_t> buffer;
        buffer.reserve(kPrefix.size() + 1U + wavDataChunkBytes.size());
        buffer.insert(buffer.end(),
                      reinterpret_cast<const std::uint8_t*>(kPrefix.data()),
                      reinterpret_cast<const std::uint8_t*>(kPrefix.data() + kPrefix.size()));
        buffer.push_back(0x00U);
        buffer.insert(buffer.end(), wavDataChunkBytes.begin(), wavDataChunkBytes.end());

        const auto hash = Sha256::digest(buffer);
        return "ir-content-v1:" + Sha256::toHex(hash);
    }

    static std::string buildSelectToneAuthorizeUrl(std::string_view publishableClientId,
                                                   std::string_view redirectUri,
                                                   std::string_view codeChallenge,
                                                   std::string_view state,
                                                   std::string_view gears = "amp_amp-cab_pedal_cab",
                                                   bool calibratedOnly = false) {
        std::string url(kBaseApiUrl);
        url += "/oauth/authorize?client_id=";
        url += publishableClientId;
        url += "&redirect_uri=";
        url += redirectUri;
        url += "&response_type=code&code_challenge=";
        url += codeChallenge;
        url += "&code_challenge_method=S256&state=";
        url += state;
        url += "&prompt=select_tone&format=nam&architecture=2&preview=true&menubar=true&gears=";
        url += gears;
        if (calibratedOnly) {
            url += "&calibrated=true";
        }
        return url;
    }
};

} // namespace gc::tone3000
