#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace gc::desktop {

enum class StudioBlock : unsigned { gate = 1, amp, cab, drive, delay, reverb };

struct StudioChain {
    struct Slot { StudioBlock block; bool enabled; };
    std::array<Slot, 6> slots{};
    unsigned size{0}, driveDb{14}, delayMs{350}, reverbPercent{25};

    static StudioChain defaults() noexcept {
        StudioChain chain;
        chain.slots = {{{StudioBlock::gate, true}, {StudioBlock::amp, true},
                        {StudioBlock::cab, true}, {StudioBlock::delay, false}}};
        chain.size = 4;
        return chain;
    }

    std::uint64_t pack() const noexcept {
        std::uint64_t bits = (std::uint64_t{driveDb} << 24) | (std::uint64_t{delayMs} << 29)
                           | (std::uint64_t{reverbPercent} << 39);
        for (unsigned i = 0; i < size; ++i)
            bits |= std::uint64_t{static_cast<unsigned>(slots[i].block) | (slots[i].enabled ? 8u : 0u)} << (4 * i);
        return bits;
    }

    static StudioChain unpack(std::uint64_t bits) noexcept {
        StudioChain chain;
        chain.driveDb = static_cast<unsigned>((bits >> 24) & 31);
        chain.delayMs = static_cast<unsigned>((bits >> 29) & 1023);
        chain.reverbPercent = static_cast<unsigned>((bits >> 39) & 127);
        for (unsigned i = 0; i < chain.slots.size(); ++i) {
            const auto code = static_cast<unsigned>((bits >> (4 * i)) & 15);
            if (code == 0) break;
            chain.slots[chain.size++] = {static_cast<StudioBlock>(code & 7), (code & 8) != 0};
        }
        return chain;
    }

    static constexpr std::uint64_t topologyMask = 0xffffff;
};

class StudioTimeEffects {
public:
    void prepare(double rate) noexcept {
        rate_ = rate;
        for (auto& channel : delayLines_) std::fill(channel.begin(), channel.end(), 0.0f);
        for (auto& channel : combs_)
            for (auto& comb : channel) comb = {};
        position_ = 0;
        delay_.prepare(rate, 25.0f);
        delay_.reset(0.35f);
        reverb_.prepare(rate, 10.0f);
        reverb_.reset(0.25f);
    }

    void setTargets(const StudioChain& chain) noexcept {
        delay_.setTarget(static_cast<float>(std::max(1u, chain.delayMs)) * 0.001f);
        reverb_.setTarget(static_cast<float>(chain.reverbPercent) * 0.01f);
    }

    void processDelay(float* left, float* right, std::size_t count) noexcept {
        const auto capacity = delayLines_[0].size();
        for (std::size_t i = 0; i < count; ++i) {
            const auto taps = std::clamp(delay_.getNextValue() * static_cast<float>(rate_),
                                         1.0f, static_cast<float>(capacity - 2));
            const auto whole = static_cast<std::size_t>(taps);
            const auto near = (position_ + capacity - whole) % capacity;
            const auto far = (near + capacity - 1) % capacity;
            const auto fraction = taps - static_cast<float>(whole);
            for (std::size_t channel = 0; channel < 2; ++channel) {
                auto& line = delayLines_[channel];
                auto& sample = (channel == 0 ? left : right)[i];
                const auto echo = std::lerp(line[near], line[far], fraction);
                line[position_] = sample + 0.32f * echo;
                sample += 0.32f * echo;
            }
            position_ = (position_ + 1) % capacity;
        }
    }

    void processReverb(float* left, float* right, std::size_t count) noexcept {
        constexpr std::array delays{0.0297, 0.0371, 0.0411, 0.0437};
        for (std::size_t i = 0; i < count; ++i) {
            const auto mix = reverb_.getNextValue();
            for (std::size_t channel = 0; channel < 2; ++channel) {
                auto& sample = (channel == 0 ? left : right)[i];
                float tail = 0;
                for (std::size_t j = 0; j < delays.size(); ++j) {
                    auto& comb = combs_[channel][j];
                    const auto length = std::clamp(
                        static_cast<std::size_t>((delays[j] + 0.0013 * channel) * rate_),
                        std::size_t{1}, comb.samples.size());
                    const auto tap = comb.samples[comb.pos];
                    comb.damped += 0.32f * (tap - comb.damped);
                    comb.samples[comb.pos] = sample + 0.67f * comb.damped;
                    if (++comb.pos >= length) comb.pos = 0;
                    tail += tap;
                }
                sample = std::lerp(sample, tail * 0.25f, mix);
            }
        }
    }

private:
    struct Comb {
        std::array<float, 8704> samples{};
        std::size_t pos{};
        float damped{};
    };
    std::array<std::vector<float>, 2> delayLines_{std::vector<float>(192002), std::vector<float>(192002)};
    std::array<std::array<Comb, 4>, 2> combs_{};
    std::size_t position_{};
    double rate_{48000};
    dsp::ParameterSmoother delay_, reverb_;
};

} // namespace gc::desktop
