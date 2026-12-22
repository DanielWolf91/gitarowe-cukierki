#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
#include <xmmintrin.h>
#endif

namespace gc::dsp {

/**
 * RAII guard disabling denormalized floating-point numbers (FTZ / DAZ) on the
 * real-time audio thread to prevent massive CPU spikes during reverb/filter tails.
 */
class ScopedDenormalGuard {
public:
    ScopedDenormalGuard() noexcept {
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
        previousMxcsr_ = _mm_getcsr();
        // Flush-To-Zero (0x8000) | Denormals-Are-Zero (0x0040)
        _mm_setcsr(previousMxcsr_ | 0x8040U);
#elif defined(__aarch64__)
        std::uint64_t fpcr = 0;
        asm volatile("mrs %0, fpcr" : "=r"(fpcr));
        previousFpcr_ = fpcr;
        fpcr |= (1ULL << 24); // FZ bit on ARM64
        asm volatile("msr fpcr, %0" : : "r"(fpcr));
#endif
    }

    ~ScopedDenormalGuard() noexcept {
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
        _mm_setcsr(previousMxcsr_);
#elif defined(__aarch64__)
        asm volatile("msr fpcr, %0" : : "r"(previousFpcr_));
#endif
    }

    ScopedDenormalGuard(const ScopedDenormalGuard&) = delete;
    ScopedDenormalGuard& operator=(const ScopedDenormalGuard&) = delete;

private:
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
    unsigned int previousMxcsr_{0};
#elif defined(__aarch64__)
    std::uint64_t previousFpcr_{0};
#endif
};

inline float dbToLinear(float db) noexcept {
    return std::pow(10.0f, db * 0.05f);
}

inline float linearToDb(float linear, float floorDb = -120.0f) noexcept {
    const float mag = std::abs(linear);
    if (mag <= 1e-6f) {
        return floorDb;
    }
    return std::max(floorDb, 20.0f * std::log10(mag));
}

/**
 * Non-owning zero-allocation view over an audio buffer block, carrying an
 * immutable pointer to the raw unamplified Guitar/Bass DI input for sidechaining.
 */
struct AudioBlockView {
    float* const* channels{nullptr};
    std::size_t numChannels{0};
    std::size_t numSamples{0};
    const float* rawDiSidechain{nullptr};
};

/**
 * Zipper-noise-free 1-pole parameter smoother for continuous controls
 * (Gain, Mix, Filter Cutoff, Expression Pedal).
 */
class ParameterSmoother {
public:
    void prepare(double sampleRate, float smoothingTimeMs = 10.0f) noexcept {
        const double tau = std::max(0.0001, static_cast<double>(smoothingTimeMs) * 0.001);
        coeff_ = static_cast<float>(1.0 - std::exp(-1.0 / (tau * sampleRate)));
    }

    void reset(float initialValue) noexcept {
        current_ = initialValue;
        target_ = initialValue;
    }

    void setTarget(float targetValue) noexcept {
        target_ = targetValue;
    }

    float getNextValue() noexcept {
        current_ += coeff_ * (target_ - current_);
        return current_;
    }

    float getCurrent() const noexcept { return current_; }
    float getTarget() const noexcept { return target_; }

private:
    float current_{0.0f};
    float target_{0.0f};
    float coeff_{1.0f};
};

/**
 * Solves the #1 neural amp modeling pain point: calibrates interface instrument
 * headroom (dBu at 0 dBFS) to the captured model's reference input dBu.
 */
struct AudioInterfaceProfile {
    std::string_view name;
    float maxInstrumentInputDbu;
};

class InputCalibratorDbu {
public:
    static constexpr std::array<AudioInterfaceProfile, 6> kKnownInterfaces{{
        {"Focusrite Scarlett 4th Gen (Inst)", 12.0f},
        {"Focusrite Scarlett 3rd Gen (Inst)", 12.5f},
        {"Audient iD4 / iD14 MkII (JFET DI)", 12.0f},
        {"IK Multimedia AXE I/O", 13.0f},
        {"MOTU M2 / M4 (Inst)", 16.0f},
        {"Universal Audio Apollo Twin (Hi-Z)", 20.2f},
    }};

    void setInterfaceMaxInputDbu(float dbu) noexcept {
        interfaceMaxDbu_ = dbu;
        updateScale();
    }

    void setModelReferenceDbu(float dbu) noexcept {
        modelReferenceDbu_ = dbu;
        updateScale();
    }

    void setUserTrimDb(float trimDb) noexcept {
        userTrimDb_ = trimDb;
        updateScale();
    }

    float getScaleFactor() const noexcept { return scaleFactor_; }

    void processChannel(float* samples, std::size_t numSamples) const noexcept {
        for (std::size_t i = 0; i < numSamples; ++i) {
            samples[i] *= scaleFactor_;
        }
    }

private:
    void updateScale() noexcept {
        const float deltaDb = (interfaceMaxDbu_ - modelReferenceDbu_) + userTrimDb_;
        scaleFactor_ = dbToLinear(deltaDb);
    }

    float interfaceMaxDbu_{12.5f};
    float modelReferenceDbu_{12.0f};
    float userTrimDb_{0.0f};
    float scaleFactor_{dbToLinear(0.5f)};
};

/**
 * Base real-time DSP node contract shared across native effects, IR cabinets,
 * NAM A2 neural amps, and desktop VST3 wrappers.
 */
class IAudioNode {
public:
    virtual ~IAudioNode() = default;
    virtual void prepare(double sampleRate, std::size_t maxBlockSize) noexcept = 0;
    virtual void reset() noexcept = 0;
    virtual void process(AudioBlockView block) noexcept = 0;
    virtual std::size_t getLatencySamples() const noexcept { return 0; }
    virtual void setSpilloverInputMuted(bool /*muted*/) noexcept {}
};

} // namespace gc::dsp
