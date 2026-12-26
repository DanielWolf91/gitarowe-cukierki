#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>

namespace gc::desktop {

struct TunerFrame {
    std::array<float, 1536> samples{};
    double sampleRate{};
};

struct TunerPitch {
    double frequency{};
    double cents{};
    int note{};
};

// The audio thread averages and downsamples the DI. The UI thread performs
// the more expensive pitch analysis on a completed frame.
class TunerInput {
public:
    void prepare(double rate) noexcept {
        decimation_ = std::max(1, static_cast<int>(rate / 12000.0));
        rate_ = rate / decimation_;
        resetInput();
    }

    void enable(bool enabled) noexcept {
        if (enabled) ready_.store(false, std::memory_order_release);
        enabled_.store(enabled, std::memory_order_release);
    }

    void capture(const float* samples, std::size_t count) noexcept {
        if (!enabled_.load(std::memory_order_acquire)) {
            resetInput();
            return;
        }
        if (ready_.load(std::memory_order_acquire)) return;
        for (std::size_t i = 0; i < count; ++i) {
            const auto sample = samples ? samples[i] : 0.0f;
            sum_ += std::isfinite(sample) ? std::clamp(sample, -1.0f, 1.0f) : 0.0f;
            if (++group_ != decimation_) continue;
            frame_.samples[position_++] = sum_ / static_cast<float>(decimation_);
            group_ = 0;
            sum_ = 0.0f;
            if (position_ == frame_.samples.size()) {
                frame_.sampleRate = rate_;
                position_ = 0;
                ready_.store(true, std::memory_order_release);
                break;
            }
        }
    }

    bool take(TunerFrame& result) noexcept {
        if (!ready_.load(std::memory_order_acquire)) return false;
        result = frame_;
        ready_.store(false, std::memory_order_release);
        return true;
    }

private:
    void resetInput() noexcept {
        position_ = 0;
        group_ = 0;
        sum_ = 0.0f;
    }
    TunerFrame frame_;
    std::atomic<bool> enabled_{false}, ready_{false};
    double rate_{12000};
    std::size_t position_{};
    int decimation_{4}, group_{};
    float sum_{};
};

inline std::optional<TunerPitch> detectPitch(const TunerFrame& frame) noexcept {
    if (frame.sampleRate <= 0.0) return {};
    constexpr auto window = TunerFrame{}.samples.size() / 2;
    const auto minimum = std::max(2, static_cast<int>(frame.sampleRate / 1200.0));
    const auto maximum = std::min(static_cast<int>(window - 2), static_cast<int>(frame.sampleRate / 27.0));
    double mean = 0.0, sumSquares = 0.0;
    for (const auto sample : frame.samples) {
        mean += sample;
        sumSquares += static_cast<double>(sample) * sample;
    }
    const auto length = static_cast<double>(frame.samples.size());
    const auto variance = sumSquares / length - (mean / length) * (mean / length);
    if (variance < 1e-6) return {};

    // YIN: search for the first reliable minimum of the normalized difference.
    std::array<double, window> difference{};
    double running = 0.0;
    difference[0] = 1.0;
    for (int lag = 1; lag <= maximum + 1; ++lag) {
        double sum = 0.0;
        for (std::size_t i = 0; i < window; ++i) {
            const auto delta = frame.samples[i] - frame.samples[i + static_cast<std::size_t>(lag)];
            sum += static_cast<double>(delta) * delta;
        }
        running += sum;
        difference[static_cast<std::size_t>(lag)] = running > 0.0 ? sum * lag / running : 1.0;
    }
    for (int lag = minimum; lag <= maximum; ++lag) {
        const auto i = static_cast<std::size_t>(lag);
        if (difference[i] >= 0.16 || difference[i] >= difference[i + 1]) continue;
        if (difference[i] > difference[i - 1]) continue;
        const auto curvature = difference[i - 1] + difference[i + 1] - 2.0 * difference[i];
        const auto shift = curvature > 1e-12
            ? std::clamp(0.5 * (difference[i - 1] - difference[i + 1]) / curvature, -0.5, 0.5) : 0.0;
        const auto hz = frame.sampleRate / (lag + shift);
        const auto midi = 69.0 + 12.0 * std::log2(hz / 440.0);
        const auto note = static_cast<int>(std::lround(midi));
        return TunerPitch{hz, 100.0 * (midi - note), note};
    }
    return {};
}

class Metronome {
public:
    void prepare(double rate) noexcept {
        rate_ = rate;
        ordinaryStep_ = 2.0 * std::numbers::pi * 1050.0 / rate_;
        accentStep_ = 2.0 * std::numbers::pi * 1550.0 / rate_;
        decay_ = std::exp(-1.0 / (0.0045 * rate_));
        reset();
    }

    void setBpm(float bpm) noexcept { bpm_.store(std::clamp(bpm, 30.0f, 300.0f), std::memory_order_relaxed); }
    void setEnabled(bool value) noexcept { enabled_.store(value, std::memory_order_relaxed); }
    bool isEnabled() const noexcept { return enabled_.load(std::memory_order_relaxed); }
    int beat() const noexcept { return publishedBeat_.load(std::memory_order_relaxed); }

    void beginBlock() noexcept {
        const bool enabled = isEnabled();
        if (enabled != running_) reset();
        running_ = enabled;
        increment_ = bpm_.load(std::memory_order_relaxed) / (60.0 * rate_);
    }

    float sample() noexcept {
        if (!running_) return 0.0f;
        if (phase_ >= 1.0) {
            phase_ -= 1.0;
            const bool accented = nextBeat_ == 0;
            publishedBeat_.store(nextBeat_ + 1, std::memory_order_relaxed);
            nextBeat_ = (nextBeat_ + 1) % 4;
            envelope_ = accented ? 0.16 : 0.105;
            angle_ = 0.0;
            step_ = accented ? accentStep_ : ordinaryStep_;
        }
        phase_ += increment_;
        if (envelope_ < 0.001) return 0.0f;
        const auto result = static_cast<float>(std::sin(angle_) * envelope_);
        angle_ += step_;
        envelope_ *= decay_;
        return result;
    }

private:
    void reset() noexcept {
        phase_ = 1.0;
        nextBeat_ = 0;
        envelope_ = 0.0;
        publishedBeat_.store(0, std::memory_order_relaxed);
    }

    std::atomic<float> bpm_{120.0f};
    std::atomic<bool> enabled_{false};
    std::atomic<int> publishedBeat_{0};
    bool running_{false};
    int nextBeat_{};
    double rate_{48000}, increment_{}, phase_{1}, envelope_{}, angle_{}, step_{};
    double ordinaryStep_{}, accentStep_{}, decay_{};
};

} // namespace gc::desktop
