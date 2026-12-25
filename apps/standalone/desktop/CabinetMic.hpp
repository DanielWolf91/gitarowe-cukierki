#pragma once

#include "gc/dsp/GuitarBassEffects.hpp"
#include "gc/ir/IrEngine.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <span>

namespace gc::desktop {

// Two precomputed IRs represent the centre and edge of the same speaker.
// Blending their outputs is equivalent to interpolating the IR coefficients.
template <std::size_t BlockSize>
class CabinetMic {
public:
    struct Settings {
        float position, distance, levelDb, pan;
        bool enabled, inverted;
    };

    explicit CabinetMic(Settings settings) noexcept { set(settings); }

    void set(Settings settings) noexcept {
        position_.store(settings.position, std::memory_order_relaxed);
        distance_.store(settings.distance, std::memory_order_relaxed);
        levelDb_.store(settings.levelDb, std::memory_order_relaxed);
        pan_.store(settings.pan, std::memory_order_relaxed);
        enabled_.store(settings.enabled, std::memory_order_relaxed);
        inverted_.store(settings.inverted, std::memory_order_relaxed);
    }

    void prepare(double sampleRate, bool condenser) noexcept {
        makeImpulse(centreIr_, sampleRate, condenser ? 6100.0f : 5450.0f,
                    condenser ? 2800.0f : 2450.0f, condenser ? 0.18f : 0.42f);
        makeImpulse(edgeIr_, sampleRate, condenser ? 2450.0f : 1900.0f,
                    condenser ? 1500.0f : 1150.0f, 0.20f);
        distant_.prepare(sampleRate, 1600.0f, 0.7071f, dsp::TptSvfFilter::Mode::LowPass);
        for (auto* smoother : {&position, &distance, &gain, &pan})
            smoother->prepare(sampleRate, 10.0f);
        updateTargets();
        for (auto* smoother : {&position, &distance, &gain, &pan})
            smoother->reset(smoother->getTarget());
    }

    void updateTargets() noexcept {
        position.setTarget(position_.load(std::memory_order_relaxed));
        distance.setTarget(distance_.load(std::memory_order_relaxed));
        pan.setTarget(pan_.load(std::memory_order_relaxed));
        const auto sign = inverted_.load(std::memory_order_relaxed) ? -1.0f : 1.0f;
        gain.setTarget(enabled_.load(std::memory_order_relaxed)
                           ? sign * dsp::dbToLinear(levelDb_.load(std::memory_order_relaxed)) : 0.0f);
    }

    void addTo(std::span<const float> input, float* left, float* right) noexcept {
        render(centreIr_, input, centreSamples_);
        render(edgeIr_, input, edgeSamples_);
        for (std::size_t i = 0; i < input.size(); ++i) {
            const auto response = std::lerp(centreSamples_[i], edgeSamples_[i], position.getNextValue());
            const auto depth = distance.getNextValue();
            const auto far = static_cast<float>(distant_.processSample(response));
            const auto sample = std::lerp(response, far, 0.65f * depth) * (1.0f - 0.45f * depth)
                              * gain.getNextValue();
            const auto balance = pan.getNextValue();
            left[i] += sample * (1.0f - std::max(balance, 0.0f));
            right[i] += sample * (1.0f + std::min(balance, 0.0f));
        }
    }

private:
    static void render(ir::ZeroLatencyCabIrNode& node, std::span<const float> input,
                       std::array<float, BlockSize>& scratch) noexcept {
        std::copy(input.begin(), input.end(), scratch.begin());
        float* channel = scratch.data();
        node.process({&channel, 1, input.size()});
    }

    static void makeImpulse(ir::ZeroLatencyCabIrNode& node, double sampleRate,
                            float cutoff, float resonance, float presenceGain) noexcept {
        dsp::TptSvfFilter lowCut, highCut, presence;
        lowCut.prepare(sampleRate, 95.0f, 0.8f, dsp::TptSvfFilter::Mode::HighPass);
        highCut.prepare(sampleRate, cutoff, 0.8f, dsp::TptSvfFilter::Mode::LowPass);
        presence.prepare(sampleRate, resonance, 0.9f, dsp::TptSvfFilter::Mode::BandPass);
        std::array<float, ir::ZeroLatencyCabIrNode::kMaxHeadTaps> taps{};
        const auto count = std::clamp(static_cast<std::size_t>(sampleRate * 0.004),
                                      std::size_t{16}, taps.size());
        const auto fadeSamples = count / 4;
        for (std::size_t i = 0; i < count; ++i) {
            const auto filtered = highCut.processSample(lowCut.processSample(i == 0 ? 1.0 : 0.0));
            const auto fade = i < count - fadeSamples ? 1.0
                : static_cast<double>(count - 1 - i) / static_cast<double>(fadeSamples - 1);
            taps[i] = static_cast<float>((filtered + presenceGain * presence.processSample(filtered)) * fade);
        }
        node.loadNormalizedImpulse(std::span(taps).first(count));
    }

    ir::ZeroLatencyCabIrNode centreIr_, edgeIr_;
    dsp::TptSvfFilter distant_;
    std::array<float, BlockSize> centreSamples_{}, edgeSamples_{};
    dsp::ParameterSmoother position, distance, gain, pan;
    std::atomic<float> position_{}, distance_{}, levelDb_{}, pan_{};
    std::atomic<bool> enabled_{}, inverted_{};
};

} // namespace gc::desktop
