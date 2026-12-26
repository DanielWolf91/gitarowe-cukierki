#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <utility>

namespace gc::desktop {

struct TunerFrame {
    std::array<float, 3072> samples{};
    double sampleRate{};
};

struct TunerPitch {
    double frequency{};
    double cents{};
    int note{};
};

inline TunerPitch pitchForReference(double frequency, double reference) noexcept {
    const auto midi = 69.0 + 12.0 * std::log2(frequency / reference);
    const auto note = static_cast<int>(std::lround(midi));
    return {frequency, 100.0 * (midi - note), note};
}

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
        for (std::size_t i = 0; i < count; ++i) {
            const auto sample = samples ? samples[i] : 0.0f;
            sum_ += std::isfinite(sample) ? std::clamp(sample, -1.0f, 1.0f) : 0.0f;
            if (++group_ != decimation_) continue;
            history_[position_] = sum_ / static_cast<float>(decimation_);
            position_ = (position_ + 1) % history_.size();
            group_ = 0;
            sum_ = 0.0f;
            if (--untilFrame_ == 0) {
                untilFrame_ = history_.size() / 4;
                if (ready_.load(std::memory_order_acquire)) continue;
                const auto tail = history_.size() - position_;
                std::copy_n(history_.begin() + position_, tail, frame_.samples.begin());
                std::copy_n(history_.begin(), position_, frame_.samples.begin() + tail);
                frame_.sampleRate = rate_;
                ready_.store(true, std::memory_order_release);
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
        untilFrame_ = history_.size();
        group_ = 0;
        sum_ = 0.0f;
    }
    TunerFrame frame_;
    std::array<float, TunerFrame{}.samples.size()> history_{};
    std::atomic<bool> enabled_{false}, ready_{false};
    double rate_{12000};
    std::size_t position_{}, untilFrame_{history_.size()};
    int decimation_{4}, group_{};
    float sum_{};
};

inline std::optional<TunerPitch> detectPitch(const TunerFrame& frame) noexcept {
    if (frame.sampleRate <= 0.0) return {};
    constexpr auto window = TunerFrame{}.samples.size() / 2;
    const auto minimum = std::max(2, static_cast<int>(frame.sampleRate / 1200.0));
    const auto maximum = std::min(static_cast<int>(window - 2), static_cast<int>(frame.sampleRate / 23.0));
    double mean = 0.0, sumSquares = 0.0;
    for (const auto sample : frame.samples) {
        mean += sample;
        sumSquares += static_cast<double>(sample) * sample;
    }
    const auto length = static_cast<double>(frame.samples.size());
    const auto variance = sumSquares / length - (mean / length) * (mean / length);
    if (variance < 1e-8) return {};

    // YIN: search for the first reliable minimum of the normalized difference.
    std::array<double, window> difference{};
    std::array<double, window> squaredError{};
    double running = 0.0;
    difference[0] = 1.0;
    for (int lag = 1; lag <= maximum + 1; ++lag) {
        double sum = 0.0;
        for (std::size_t i = 0; i < window; ++i) {
            const auto delta = frame.samples[i] - frame.samples[i + static_cast<std::size_t>(lag)];
            sum += static_cast<double>(delta) * delta;
        }
        running += sum;
        squaredError[static_cast<std::size_t>(lag)] = sum;
        difference[static_cast<std::size_t>(lag)] = running > 0.0 ? sum * lag / running : 1.0;
    }
    int period = minimum;
    for (; period <= maximum; ++period) {
        if (difference[period] < 0.16 && difference[period] < difference[period + 1]
            && difference[period] <= difference[period - 1]) break;
    }
    if (period > maximum) return {};

    const auto refine = [&](int lag) {
        const auto left = squaredError[lag - 1], centre = squaredError[lag], right = squaredError[lag + 1];
        const auto curvature = left + right - 2.0 * centre;
        if (lag > 70 || centre == 0.0) {
            const auto shift = curvature > 0.0 ? std::clamp(0.5 * (left - right) / curvature, -0.5, 0.5) : 0.0;
            return std::pair{lag + shift, difference[lag]};
        }

        // Integer lags are too coarse for high notes. Measure the error at
        // fractional lags using a six-sample interpolation of the waveform.
        const auto errorAt = [&](double offset) {
            const auto shift = static_cast<int>(std::floor(offset));
            const auto fraction = offset - shift;
            std::array<double, 6> weights{};
            for (int j = 0; j < 6; ++j) {
                weights[j] = 1.0;
                for (int k = 0; k < 6; ++k)
                    if (k != j) weights[j] *= (fraction + 2.0 - k) / (j - k);
            }
            double sum = 0.0;
            for (std::size_t i = 0; i < window; ++i) {
                double interpolated = 0.0;
                for (int tap = 0; tap < 6; ++tap)
                    interpolated += weights[tap] * frame.samples[i + lag + shift + tap - 2];
                const auto delta = frame.samples[i] - interpolated;
                sum += delta * delta;
            }
            return sum;
        };
        double low = -0.85, high = 0.85;
        for (int step = 0; step < 15; ++step) {
            const auto a = (2.0 * low + high) / 3.0, b = (low + 2.0 * high) / 3.0;
            if (errorAt(a) < errorAt(b)) high = b;
            else low = a;
        }
        const auto offset = (low + high) / 2.0;
        return std::pair{lag + offset, errorAt(offset) * difference[lag] / centre};
    };

    // A strong second or third harmonic can produce an early minimum.
    // Compare fractional-lag errors so an integer lag cannot decide an octave.
    const int first = period;
    auto [precisePeriod, score] = refine(first);
    const auto firstPeriod = precisePeriod;
    for (int multiple = 2; multiple <= 3 && score > 0.018; ++multiple) {
        const auto target = static_cast<int>(std::lround(firstPeriod * multiple));
        const auto tolerance = std::max(multiple, target / 30);
        for (int lag = target - tolerance; lag <= std::min(target + tolerance, maximum); ++lag) {
            if (difference[lag] >= difference[lag + 1] || difference[lag] > difference[lag - 1]) continue;
            const auto [candidate, candidateScore] = refine(lag);
            if (candidateScore + 0.018 >= score || candidateScore >= 0.30 * score) continue;
            precisePeriod = candidate;
            score = candidateScore;
        }
    }

    return pitchForReference(frame.sampleRate / precisePeriod, 440.0);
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
