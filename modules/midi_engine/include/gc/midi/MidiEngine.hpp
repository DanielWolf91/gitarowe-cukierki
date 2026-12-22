#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace gc::midi {

struct MidiEvent {
    std::uint8_t status{0};
    std::uint8_t data1{0};
    std::uint8_t data2{0};
    std::uint32_t sampleOffset{0};

    bool isControlChange() const noexcept { return (status & 0xF0U) == 0xB0U; }
    bool isProgramChange() const noexcept { return (status & 0xF0U) == 0xC0U; }
    std::uint8_t channel() const noexcept { return status & 0x0FU; }
};

/**
 * Lock-Free Single-Producer Single-Consumer (SPSC) MIDI Ring Buffer for
 * USB MIDI, DIN-5, and Android Bluetooth LE MIDI (BLE-MIDI) controllers.
 */
template <std::size_t CapacityPow2 = 256>
class LockFreeMidiQueue {
    static_assert((CapacityPow2 & (CapacityPow2 - 1)) == 0, "Capacity must be a power of 2");

public:
    bool push(const MidiEvent& ev) noexcept {
        const std::size_t write = writeIdx_.load(std::memory_order_relaxed);
        const std::size_t next = (write + 1U) & (CapacityPow2 - 1U);
        if (next == readIdx_.load(std::memory_order_acquire)) {
            return false; // Queue full
        }
        buffer_[write] = ev;
        writeIdx_.store(next, std::memory_order_release);
        return true;
    }

    bool pop(MidiEvent& outEv) noexcept {
        const std::size_t read = readIdx_.load(std::memory_order_relaxed);
        if (read == writeIdx_.load(std::memory_order_acquire)) {
            return false; // Queue empty
        }
        outEv = buffer_[read];
        readIdx_.store((read + 1U) & (CapacityPow2 - 1U), std::memory_order_release);
        return true;
    }

private:
    std::array<MidiEvent, CapacityPow2> buffer_{};
    std::atomic<std::size_t> writeIdx_{0};
    std::atomic<std::size_t> readIdx_{0};
};

enum class MidiSwitchMode {
    ToggleLatching,
    Momentary,
    ExplicitThreshold,
    ContinuousExpression
};

struct MidiParameterBinding {
    std::uint8_t ccNumber{0};
    std::uint8_t rawMin{0};
    std::uint8_t rawMax{127};
    float targetMin{0.0f};
    float targetMax{1.0f};
    MidiSwitchMode mode{MidiSwitchMode::ContinuousExpression};
    bool currentToggleState{false};

    float applyCcValue(std::uint8_t ccValue) noexcept {
        switch (mode) {
            case MidiSwitchMode::ToggleLatching:
                if (ccValue >= 64U) {
                    currentToggleState = !currentToggleState;
                }
                return currentToggleState ? targetMax : targetMin;

            case MidiSwitchMode::Momentary:
            case MidiSwitchMode::ExplicitThreshold:
                currentToggleState = (ccValue >= 64U);
                return currentToggleState ? targetMax : targetMin;

            case MidiSwitchMode::ContinuousExpression: {
                const float lo = static_cast<float>(std::min(rawMin, rawMax));
                const float hi = static_cast<float>(std::max<int>(rawMax, rawMin + 1));
                const float norm = std::clamp((static_cast<float>(ccValue) - lo) / (hi - lo), 0.0f, 1.0f);
                return targetMin + norm * (targetMax - targetMin);
            }
        }
        return targetMin;
    }
};

/**
 * Expression Pedal Auto-Engage controller for Wah / Pitch Whammy.
 * Automatically activates effect above heel threshold and smoothly disengages
 * after resting at heel position for releaseHoldSamples.
 */
class ExpressionAutoEngage {
public:
    void prepare(double sampleRate, float releaseHoldMs = 250.0f) noexcept {
        releaseHoldSamples_ = static_cast<std::size_t>((releaseHoldMs * 0.001) * sampleRate);
        reset();
    }

    void reset() noexcept {
        engaged_ = false;
        heelRestCounter_ = 0;
    }

    bool update(float normalizedPedalPosition, std::size_t elapsedSamples) noexcept {
        if (normalizedPedalPosition >= engageThreshold_) {
            engaged_ = true;
            heelRestCounter_ = 0;
        } else if (engaged_ && normalizedPedalPosition <= disengageThreshold_) {
            heelRestCounter_ += elapsedSamples;
            if (heelRestCounter_ >= releaseHoldSamples_) {
                engaged_ = false;
                heelRestCounter_ = 0;
            }
        }
        return engaged_;
    }

    bool isEngaged() const noexcept { return engaged_; }

private:
    float engageThreshold_{0.05f};
    float disengageThreshold_{0.03f};
    std::size_t releaseHoldSamples_{12000};
    std::size_t heelRestCounter_{0};
    bool engaged_{false};
};

} // namespace gc::midi
