#pragma once

#include "gc/dsp/GuitarBassEffects.hpp"
#include "gc/ir/IrEngine.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <span>

namespace gc::desktop {

// Mono instrument input, mirrored to the selected output channels.
class DesktopRig {
public:
    static constexpr float defaultDriveDb = 14.0f;
    static constexpr float defaultOutputDb = -18.0f;

    void setDriveDb(float value) noexcept { driveDb_.store(value, std::memory_order_relaxed); }
    void setInputDb(float value) noexcept { inputDb_.store(value, std::memory_order_relaxed); }
    void setGateDb(float value) noexcept { gateDb_.store(value, std::memory_order_relaxed); }
    void setGateEnabled(bool value) noexcept { gateEnabled_.store(value, std::memory_order_relaxed); }
    void setOutputDb(float value) noexcept { outputDb_.store(value, std::memory_order_relaxed); }
    void setBypass(bool value) noexcept { bypass_.store(value, std::memory_order_relaxed); }
    void setMonitoring(bool value) noexcept { monitoring_.store(value, std::memory_order_relaxed); }
    bool isMonitoring() const noexcept { return monitoring_.load(std::memory_order_relaxed); }
    float inputPeak() const noexcept { return inputPeak_.load(std::memory_order_relaxed); }
    float outputPeak() const noexcept { return outputPeak_.load(std::memory_order_relaxed); }

    // Called at device start, before any render callbacks.
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        appliedGateDb_ = gateDb_.load(std::memory_order_relaxed);
        gate_.setThresholds(appliedGateDb_, 8.0f);
        gate_.prepare(sampleRate, blockSize);
        drive_.setParameters(driveDb_.load(std::memory_order_relaxed), 120.0f, 5300.0f, 0.05f);
        drive_.prepare(sampleRate, blockSize);
        cab_.prepare(sampleRate, blockSize);
        loadStudioCabinet();

        mix_.prepare(sampleRate, 4.0f);
        mix_.reset(bypass_.load(std::memory_order_relaxed) ? 0.0f : 1.0f);
        level_.prepare(sampleRate, 8.0f);
        level_.reset(dsp::dbToLinear(outputDb_.load(std::memory_order_relaxed)));
        inputLevel_.prepare(sampleRate, 8.0f);
        inputLevel_.reset(dsp::dbToLinear(inputDb_.load(std::memory_order_relaxed)));
        gateMix_.prepare(sampleRate, 4.0f);
        gateMix_.reset(gateEnabled_.load(std::memory_order_relaxed) ? 1.0f : 0.0f);
        monitor_.prepare(sampleRate, 3.0f);
        monitor_.reset(0.0f);
        stop();
    }

    void stop() noexcept {
        setMonitoring(false);
        publishPeaks(0.0f, 0.0f);
    }

    void render(const float* input, float* const* outputs, std::size_t channelCount,
                std::size_t sampleCount) noexcept {
        if (input == nullptr) {
            for (std::size_t channel = 0; channel < channelCount; ++channel) {
                if (outputs[channel] != nullptr)
                    std::fill_n(outputs[channel], sampleCount, 0.0f);
            }
            monitor_.reset(0.0f);
            publishPeaks(0.0f, 0.0f);
            return;
        }

        const dsp::ScopedDenormalGuard noDenormals;
        drive_.setDriveDb(driveDb_.load(std::memory_order_relaxed));
        const auto gateDb = gateDb_.load(std::memory_order_relaxed);
        if (gateDb != appliedGateDb_) {
            gate_.setThresholds(gateDb);
            appliedGateDb_ = gateDb;
        }
        gateMix_.setTarget(gateEnabled_.load(std::memory_order_relaxed) ? 1.0f : 0.0f);
        inputLevel_.setTarget(dsp::dbToLinear(inputDb_.load(std::memory_order_relaxed)));
        level_.setTarget(dsp::dbToLinear(outputDb_.load(std::memory_order_relaxed)));
        mix_.setTarget(bypass_.load(std::memory_order_relaxed) ? 0.0f : 1.0f);
        monitor_.setTarget(isMonitoring() ? 1.0f : 0.0f);

        // Keep short transients visible between UI repaints.
        const auto decay = static_cast<float>(std::exp(-static_cast<double>(sampleCount) / (sampleRate_ * 0.3)));
        auto inPeak = inputPeak() * decay;
        auto outPeak = outputPeak() * decay;

        for (std::size_t offset = 0; offset < sampleCount; offset += blockSize) {
            const auto count = std::min(blockSize, sampleCount - offset);
            for (std::size_t i = 0; i < count; ++i) {
                const auto sample = input[offset + i];
                dry_[i] = std::isfinite(sample) ? std::clamp(sample, -1.0f, 1.0f) : 0.0f;
                wet_[i] = dry_[i];
                inPeak = std::max(inPeak, std::abs(dry_[i]));
            }

            float* wetChannel = wet_.data();
            const dsp::AudioBlockView block{&wetChannel, 1, count, dry_.data()};
            gate_.process(block);
            for (std::size_t i = 0; i < count; ++i)
                wet_[i] = std::lerp(dry_[i], wet_[i], gateMix_.getNextValue()) * inputLevel_.getNextValue();
            drive_.process(block);
            cab_.process(block);

            for (std::size_t i = 0; i < count; ++i) {
                const auto blended = std::lerp(dry_[i], wet_[i], mix_.getNextValue());
                const auto monitor = monitor_.getNextValue();
                const auto level = level_.getNextValue();
                const auto output = monitor < 0.0001f
                    ? 0.0f : std::clamp(blended * level * monitor, -1.0f, 1.0f);
                outPeak = std::max(outPeak, std::abs(output));
                wet_[i] = output;
            }
            for (std::size_t channel = 0; channel < channelCount; ++channel) {
                if (outputs[channel] != nullptr)
                    std::copy_n(wet_.data(), count, outputs[channel] + offset);
            }
        }
        publishPeaks(inPeak, outPeak);
    }

private:
    void publishPeaks(float input, float output) noexcept {
        inputPeak_.store(input, std::memory_order_relaxed);
        outputPeak_.store(output, std::memory_order_relaxed);
    }

    void loadStudioCabinet() noexcept {
        // An original, analytic cabinet response. The coefficients are rebuilt for each device rate.
        dsp::TptSvfFilter lowCut, highCut, presence;
        lowCut.prepare(sampleRate_, 95.0f, 0.8f, dsp::TptSvfFilter::Mode::HighPass);
        highCut.prepare(sampleRate_, 4200.0f, 0.8f, dsp::TptSvfFilter::Mode::LowPass);
        presence.prepare(sampleRate_, 2100.0f, 0.9f, dsp::TptSvfFilter::Mode::BandPass);

        std::array<float, ir::ZeroLatencyCabIrNode::kMaxHeadTaps> taps{};
        const auto count = std::clamp(static_cast<std::size_t>(sampleRate_ * 0.006), std::size_t{16}, taps.size());
        const auto fadeSamples = count / 4;
        for (std::size_t i = 0; i < count; ++i) {
            const auto filtered = highCut.processSample(lowCut.processSample(i == 0 ? 1.0 : 0.0));
            const auto fade = i < count - fadeSamples ? 1.0
                : static_cast<double>(count - 1 - i) / static_cast<double>(fadeSamples - 1);
            taps[i] = static_cast<float>((filtered + 0.28 * presence.processSample(filtered)) * fade);
        }
        cab_.loadNormalizedImpulse(std::span(taps).first(count));
    }

    static constexpr std::size_t blockSize = 256;
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
    double sampleRate_{48000.0};
    std::array<float, blockSize> dry_{}, wet_{};
    dsp::DiHysteresisNoiseGate gate_;
    dsp::OverdriveAdaaNode drive_;
    ir::ZeroLatencyCabIrNode cab_;
    dsp::ParameterSmoother mix_, level_, monitor_, inputLevel_, gateMix_;
    float appliedGateDb_{-55.0f};
    std::atomic<float> inputDb_{0.0f}, gateDb_{-55.0f};
    std::atomic<bool> gateEnabled_{true};
    std::atomic<float> driveDb_{defaultDriveDb}, outputDb_{defaultOutputDb};
    std::atomic<float> inputPeak_{0.0f}, outputPeak_{0.0f};
    std::atomic<bool> monitoring_{false}, bypass_{false};
};

} // namespace gc::desktop
