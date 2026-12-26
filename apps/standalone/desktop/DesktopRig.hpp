#pragma once

#include "gc/dsp/GuitarBassEffects.hpp"
#include "CabinetMic.hpp"
#include "StudioChain.hpp"
#include "PracticeTools.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <span>

namespace gc::desktop {

// Mono instrument input with a stereo cabinet mix.
class DesktopRig {
    static constexpr std::size_t blockSize = 256;

public:
    TunerInput tuner;
    Metronome metronome;
    using MicSettings = CabinetMic<blockSize>::Settings;
    struct GateResponse {
        unsigned attackTenths{8}, holdMs{30}, releaseMs{70}, rangeDb{90}, hysteresisDb{8};
        std::uint64_t pack() const noexcept {
            return std::uint64_t{attackTenths} | (std::uint64_t{holdMs} << 8)
                | (std::uint64_t{releaseMs} << 17) | (std::uint64_t{rangeDb} << 26)
                | (std::uint64_t{hysteresisDb} << 33);
        }
        static GateResponse unpack(std::uint64_t bits) noexcept {
            return {static_cast<unsigned>(bits & 255), static_cast<unsigned>((bits >> 8) & 511),
                    static_cast<unsigned>((bits >> 17) & 511), static_cast<unsigned>((bits >> 26) & 127),
                    static_cast<unsigned>((bits >> 33) & 31)};
        }
    };
    void setChain(const StudioChain& chain) noexcept { requestedChain_.store(chain.pack(), std::memory_order_relaxed); }
    // Install while the device callback is detached.
    void setAmp(dsp::IAudioNode* amp, double rate, bool includesCab) noexcept {
        amp_ = amp;
        ampRate_ = rate;
        ampIncludesCab_ = includesCab;
    }
    static constexpr float defaultDriveDb = 14.0f;
    static constexpr float defaultOutputDb = -18.0f;

    void setDriveDb(float value) noexcept { driveDb_.store(value, std::memory_order_relaxed); }
    void setInputDb(float value) noexcept { inputDb_.store(value, std::memory_order_relaxed); }
    void setGateDb(float value) noexcept { gateDb_.store(value, std::memory_order_relaxed); }
    void setGateEnabled(bool value) noexcept { gateEnabled_.store(value, std::memory_order_relaxed); }
    void setGateResponse(GateResponse value) noexcept { gateResponse_.store(value.pack(), std::memory_order_relaxed); }
    float gateGain() const noexcept { return gateGain_.load(std::memory_order_relaxed); }
    void setOutputDb(float value) noexcept { outputDb_.store(value, std::memory_order_relaxed); }
    void setBypass(bool value) noexcept { bypass_.store(value, std::memory_order_relaxed); }
    void setMic(std::size_t mic, MicSettings settings) noexcept {
        if (mic >= mics_.size()) return;
        mics_[mic].set(settings);
    }
    void setMonitoring(bool value) noexcept { monitoring_.store(value, std::memory_order_relaxed); }
    bool isMonitoring() const noexcept { return monitoring_.load(std::memory_order_relaxed); }
    void setTunerMuted(bool value) noexcept { tunerMuted_.store(value, std::memory_order_relaxed); }
    float inputPeak() const noexcept { return inputPeak_.load(std::memory_order_relaxed); }
    float outputPeak() const noexcept { return outputPeak_.load(std::memory_order_relaxed); }

    // Called at device start, before any render callbacks.
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        tuner.prepare(sampleRate);
        metronome.prepare(sampleRate);
        updateGate(true);
        gate_.prepare(sampleRate, blockSize);
        drive_.setParameters(driveDb_.load(std::memory_order_relaxed), 120.0f, 5300.0f, 0.05f);
        drive_.prepare(sampleRate, blockSize);
        pedal_.setParameters(14.0f, 190.0f, 6400.0f, 0.18f);
        pedal_.prepare(sampleRate, blockSize);
        timeEffects_.prepare(sampleRate);
        activeChain_ = requestedChain_.load(std::memory_order_relaxed);
        topologyGain_ = 1.0f;
        mics_[0].prepare(sampleRate, false);
        mics_[1].prepare(sampleRate, true);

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
        metronome.setEnabled(false);
        gateGain_.store(1.0f, std::memory_order_relaxed);
        publishPeaks(0.0f, 0.0f);
    }

    void render(const float* input, float* const* outputs, std::size_t channelCount,
                std::size_t sampleCount) noexcept {
        tuner.capture(input, sampleCount);
        metronome.beginBlock();
        if (input == nullptr) {
            gateGain_.store(1.0f, std::memory_order_relaxed);
            float peak = 0.0f;
            for (std::size_t i = 0; i < sampleCount; ++i) {
                const auto click = metronome.sample();
                for (std::size_t channel = 0; channel < channelCount; ++channel)
                    if (outputs[channel] != nullptr) {
                        outputs[channel][i] = click;
                        peak = std::max(peak, std::abs(click));
                    }
            }
            monitor_.reset(0.0f);
            publishPeaks(0.0f, peak);
            return;
        }

        const dsp::ScopedDenormalGuard noDenormals;
        drive_.setDriveDb(driveDb_.load(std::memory_order_relaxed));
        updateGate(false);
        gateMix_.setTarget(gateEnabled_.load(std::memory_order_relaxed) ? 1.0f : 0.0f);
        inputLevel_.setTarget(dsp::dbToLinear(inputDb_.load(std::memory_order_relaxed)));
        level_.setTarget(dsp::dbToLinear(outputDb_.load(std::memory_order_relaxed)));
        mix_.setTarget(bypass_.load(std::memory_order_relaxed) ? 0.0f : 1.0f);
        monitor_.setTarget(isMonitoring() && !tunerMuted_.load(std::memory_order_relaxed) ? 1.0f : 0.0f);
        for (auto& mic : mics_) mic.updateTargets();
        std::size_t activeOutputs = 0;
        for (std::size_t channel = 0; channel < channelCount; ++channel)
            if (outputs[channel] != nullptr) ++activeOutputs;

        // Keep short transients visible between UI repaints.
        const auto decay = static_cast<float>(std::exp(-static_cast<double>(sampleCount) / (sampleRate_ * 0.3)));
        auto inPeak = inputPeak() * decay;
        auto outPeak = outputPeak() * decay;

        for (std::size_t offset = 0; offset < sampleCount; offset += blockSize) {
            const auto count = std::min(blockSize, sampleCount - offset);
            const auto requested = requestedChain_.load(std::memory_order_relaxed);
            const auto orderChanged = ((requested ^ activeChain_) & StudioChain::topologyMask) != 0;
            if (!orderChanged || topologyGain_ == 0.0f) activeChain_ = requested;
            const auto fadingOut = ((requested ^ activeChain_) & StudioChain::topologyMask) != 0;
            for (std::size_t i = 0; i < count; ++i) {
                const auto sample = input[offset + i];
                dry_[i] = std::isfinite(sample) ? std::clamp(sample, -1.0f, 1.0f) : 0.0f;
                left_[i] = right_[i] = dry_[i] * inputLevel_.getNextValue();
                inPeak = std::max(inPeak, std::abs(dry_[i]));
            }

            processChain(StudioChain::unpack(activeChain_), count);

            const auto transition = static_cast<float>(1.0 / (0.008 * sampleRate_));
            for (std::size_t i = 0; i < count; ++i) {
                topologyGain_ = std::clamp(topologyGain_ + (fadingOut ? -transition : transition), 0.0f, 1.0f);
                const auto mix = mix_.getNextValue() * topologyGain_;
                const auto monitor = monitor_.getNextValue();
                const auto level = level_.getNextValue();
                const auto click = metronome.sample();
                const auto output = [&](float wet) {
                    const auto guitar = monitor < 0.0001f ? 0.0f : std::lerp(dry_[i], wet, mix) * level * monitor;
                    return std::clamp(guitar + click, -1.0f, 1.0f);
                };
                if (activeOutputs == 1) left_[i] = right_[i] = (left_[i] + right_[i]) * 0.5f;
                left_[i] = output(left_[i]);
                right_[i] = output(right_[i]);
                if (activeOutputs > 0)
                    outPeak = std::max({outPeak, std::abs(left_[i]), std::abs(right_[i])});
            }
            std::size_t outputIndex = 0;
            for (std::size_t channel = 0; channel < channelCount; ++channel) {
                if (outputs[channel] != nullptr) {
                    const auto& samples = outputIndex++ % 2 == 0 ? left_ : right_;
                    std::copy_n(samples.data(), count, outputs[channel] + offset);
                }
            }
        }
        publishPeaks(inPeak, outPeak);
    }

private:
    void updateGate(bool force) noexcept {
        const auto threshold = gateDb_.load(std::memory_order_relaxed);
        const auto packed = gateResponse_.load(std::memory_order_relaxed);
        const auto response = GateResponse::unpack(packed);
        if (force || packed != appliedGateResponse_)
            gate_.setTiming({static_cast<float>(response.attackTenths) * 0.1f, response.holdMs,
                             response.releaseMs, response.rangeDb});
        if (force || threshold != appliedGateDb_ || packed != appliedGateResponse_)
            gate_.setThresholds(threshold, static_cast<float>(response.hysteresisDb));
        appliedGateResponse_ = packed;
        appliedGateDb_ = threshold;
    }

    void processChain(const StudioChain& chain, std::size_t count) noexcept {
        std::array<float*, 2> stereo{left_.data(), right_.data()};
        const dsp::AudioBlockView block{stereo.data(), 2, count, dry_.data()};
        const auto useNam = amp_ != nullptr && ampRate_ == sampleRate_;
        const auto hasFullRig = useNam && ampIncludesCab_ &&
            std::any_of(chain.slots.begin(), chain.slots.begin() + chain.size,
                        [](auto slot) { return slot.enabled && slot.block == StudioBlock::amp; });
        pedal_.setDriveDb(static_cast<float>(chain.driveDb));
        timeEffects_.setTargets(chain);
        float effectiveGateGain = 1.0f;
        for (unsigned index = 0; index < chain.size; ++index) {
            const auto slot = chain.slots[index];
            if (!slot.enabled) continue;
            switch (slot.block) {
            case StudioBlock::gate:
                std::copy_n(left_.data(), count, wet_.data());
                std::copy_n(right_.data(), count, scratchRight_.data());
                gate_.process(block);
                for (std::size_t i = 0; i < count; ++i) {
                    const auto mix = gateMix_.getNextValue();
                    left_[i] = std::lerp(wet_[i], left_[i], mix);
                    right_[i] = std::lerp(scratchRight_[i], right_[i], mix);
                }
                effectiveGateGain = std::lerp(1.0f, gate_.gain(), gateMix_.getCurrent());
                break;
            case StudioBlock::amp:
                if (!useNam) { drive_.process(block); break; }
                for (std::size_t i = 0; i < count; ++i) wet_[i] = (left_[i] + right_[i]) * 0.5f;
                {
                    float* mono = wet_.data();
                    amp_->process({&mono, 1, count, dry_.data()});
                }
                for (std::size_t i = 0; i < count; ++i)
                    left_[i] = right_[i] = wet_[i] * (ampIncludesCab_ ? 0.6f : 1.0f);
                break;
            case StudioBlock::cab:
                if (hasFullRig) break;
                for (std::size_t i = 0; i < count; ++i) wet_[i] = (left_[i] + right_[i]) * 0.5f;
                std::fill_n(left_.data(), count, 0.0f);
                std::fill_n(right_.data(), count, 0.0f);
                for (auto& mic : mics_)
                    mic.addTo(std::span(wet_).first(count), left_.data(), right_.data());
                for (std::size_t i = 0; i < count; ++i) {
                    left_[i] *= 0.6f;
                    right_[i] *= 0.6f;
                }
                break;
            case StudioBlock::drive: pedal_.process(block); break;
            case StudioBlock::delay: timeEffects_.processDelay(left_.data(), right_.data(), count); break;
            case StudioBlock::reverb: timeEffects_.processReverb(left_.data(), right_.data(), count); break;
            }
        }
        gateGain_.store(effectiveGateGain, std::memory_order_relaxed);
    }

    void publishPeaks(float input, float output) noexcept {
        inputPeak_.store(input, std::memory_order_relaxed);
        outputPeak_.store(output, std::memory_order_relaxed);
    }

    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
    double sampleRate_{48000.0};
    std::array<float, blockSize> dry_{}, wet_{}, scratchRight_{}, left_{}, right_{};
    dsp::DiHysteresisNoiseGate gate_;
    dsp::OverdriveAdaaNode drive_;
    dsp::OverdriveAdaaNode pedal_;
    StudioTimeEffects timeEffects_;
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::atomic<std::uint64_t> requestedChain_{StudioChain::defaults().pack()};
    std::uint64_t activeChain_{StudioChain::defaults().pack()};
    float topologyGain_{1.0f};
    dsp::IAudioNode* amp_{nullptr};
    double ampRate_{};
    bool ampIncludesCab_{};
    std::array<CabinetMic<blockSize>, 2> mics_{
        CabinetMic<blockSize>{MicSettings{0.30f, 0.08f, 0.0f, 0.0f, true, false}},
        CabinetMic<blockSize>{MicSettings{0.36f, 0.0f, -2.4f, 0.0f, true, false}}
    };
    dsp::ParameterSmoother mix_, level_, monitor_, inputLevel_, gateMix_;
    float appliedGateDb_{-55.0f};
    std::uint64_t appliedGateResponse_{};
    std::atomic<std::uint64_t> gateResponse_{GateResponse{}.pack()};
    std::atomic<float> gateGain_{1.0f};
    std::atomic<float> inputDb_{0.0f}, gateDb_{-55.0f};
    std::atomic<bool> gateEnabled_{true};
    std::atomic<float> driveDb_{defaultDriveDb}, outputDb_{defaultOutputDb};
    std::atomic<float> inputPeak_{0.0f}, outputPeak_{0.0f};
    std::atomic<bool> monitoring_{false}, bypass_{false}, tunerMuted_{false};
};

} // namespace gc::desktop
