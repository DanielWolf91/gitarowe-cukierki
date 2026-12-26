#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace gc::desktop {

enum class StudioBlock : unsigned { gate = 1, amp, cab, drive, delay, reverb };
enum class StudioDelay : unsigned { digital, tape, pingPong };
enum class StudioReverb : unsigned { room, plate, hall };

struct StudioChain {
    struct Slot { StudioBlock block; bool enabled; };
    std::array<Slot, 6> slots{};
    unsigned size{0}, driveDb{14}, delayMs{350}, reverbPercent{25};
    StudioDelay delayMode{StudioDelay::digital};
    StudioReverb reverbMode{StudioReverb::room};
    unsigned delayFeedback{32}, delayEcho{32};

    static StudioChain defaults() noexcept {
        StudioChain chain;
        chain.slots = {{{StudioBlock::gate, true}, {StudioBlock::amp, true},
                        {StudioBlock::cab, true}, {StudioBlock::delay, false}}};
        chain.size = 4;
        return chain;
    }

    std::uint64_t pack() const noexcept {
        std::uint64_t bits = (std::uint64_t{driveDb} << 24) | (std::uint64_t{delayMs} << 29)
                           | (std::uint64_t{reverbPercent} << 39)
                           | (std::uint64_t{static_cast<unsigned>(delayMode)} << 46)
                           | (std::uint64_t{static_cast<unsigned>(reverbMode)} << 48)
                           | (std::uint64_t{delayFeedback} << 50) | (std::uint64_t{delayEcho} << 57);
        for (unsigned i = 0; i < size; ++i)
            bits |= std::uint64_t{static_cast<unsigned>(slots[i].block) | (slots[i].enabled ? 8u : 0u)} << (4 * i);
        return bits;
    }

    static StudioChain unpack(std::uint64_t bits) noexcept {
        StudioChain chain;
        chain.driveDb = static_cast<unsigned>((bits >> 24) & 31);
        chain.delayMs = static_cast<unsigned>((bits >> 29) & 1023);
        chain.reverbPercent = static_cast<unsigned>((bits >> 39) & 127);
        chain.delayMode = static_cast<StudioDelay>((bits >> 46) & 3);
        chain.reverbMode = static_cast<StudioReverb>((bits >> 48) & 3);
        chain.delayFeedback = static_cast<unsigned>((bits >> 50) & 127);
        chain.delayEcho = static_cast<unsigned>((bits >> 57) & 127);
        for (unsigned i = 0; i < chain.slots.size(); ++i) {
            const auto code = static_cast<unsigned>((bits >> (4 * i)) & 15);
            if (code == 0) break;
            chain.slots[chain.size++] = {static_cast<StudioBlock>(code & 7), (code & 8) != 0};
        }
        return chain;
    }

    static constexpr std::uint64_t topologyMask = 0xffffff | (std::uint64_t{15} << 46);
};

class StudioTimeEffects {
public:
    void prepare(double rate) noexcept {
        rate_ = rate;
        resetDelay();
        resetReverb();
        delayEnabled_ = reverbEnabled_ = false;
        tapeDamping_ = static_cast<float>(-std::expm1(-2.0 * std::numbers::pi * 2600.0 / rate));
        wow_.prepare(0.37, rate);
        flutter_.prepare(4.9, rate);
        delay_.prepare(rate, 25.0f);
        delay_.reset(0.35f);
        feedback_.prepare(rate, 12.0f);
        feedback_.reset(0.32f);
        echo_.prepare(rate, 12.0f);
        echo_.reset(0.32f);
        reverb_.prepare(rate, 10.0f);
        reverb_.reset(0.25f);
        prepareReverb();
    }

    void setTargets(const StudioChain& chain) noexcept {
        delay_.setTarget(static_cast<float>(std::max(1u, chain.delayMs)) * 0.001f);
        reverb_.setTarget(static_cast<float>(chain.reverbPercent) * 0.01f);
        feedback_.setTarget(static_cast<float>(chain.delayFeedback) * 0.01f);
        echo_.setTarget(static_cast<float>(chain.delayEcho) * 0.01f);
        const auto enabled = [&chain](StudioBlock block) {
            return std::any_of(chain.slots.begin(), chain.slots.begin() + chain.size,
                               [block](auto slot) { return slot.block == block && slot.enabled; });
        };
        const bool delayOn = enabled(StudioBlock::delay);
        const bool reverbOn = enabled(StudioBlock::reverb);
        if (chain.delayMode != delayMode_ || (delayOn && !delayEnabled_)) resetDelay();
        if (chain.reverbMode != reverbMode_ || (reverbOn && !reverbEnabled_)) {
            reverbMode_ = chain.reverbMode;
            resetReverb();
            prepareReverb();
        }
        delayMode_ = chain.delayMode;
        delayEnabled_ = delayOn;
        reverbEnabled_ = reverbOn;
    }

    void processDelay(float* left, float* right, std::size_t count) noexcept {
        const auto capacity = delayLines_[0].size();
        for (std::size_t i = 0; i < count; ++i) {
            const bool tape = delayMode_ == StudioDelay::tape;
            const bool pingPong = delayMode_ == StudioDelay::pingPong;
            const auto modulation = tape ? 0.0017f * wow_.next() + 0.00027f * flutter_.next() : 0.0f;
            const auto taps = std::clamp((delay_.getNextValue() + modulation) * static_cast<float>(rate_),
                                          1.0f, static_cast<float>(capacity - 2));
            const auto whole = static_cast<std::size_t>(taps);
            const auto near = (position_ + capacity - whole) % capacity;
            const auto far = (near + capacity - 1) % capacity;
            const auto fraction = taps - static_cast<float>(whole);
            const auto read = [&](std::size_t channel) {
                const auto& line = delayLines_[channel];
                return std::lerp(whole <= delayValid_ ? line[near] : 0.0f,
                                 whole < delayValid_ ? line[far] : 0.0f, fraction);
            };
            auto leftEcho = read(0);
            auto rightEcho = read(1);
            if (tape) {
                tapeState_[0] += tapeDamping_ * (leftEcho - tapeState_[0]);
                tapeState_[1] += tapeDamping_ * (rightEcho - tapeState_[1]);
                leftEcho = tapeState_[0];
                rightEcho = tapeState_[1];
            }
            const auto feedback = feedback_.getNextValue();
            const auto echo = echo_.getNextValue();
            delayLines_[0][position_] = (pingPong ? 0.5f * (left[i] + right[i]) : left[i]) +
                                         feedback * (pingPong ? rightEcho : leftEcho);
            delayLines_[1][position_] = (pingPong ? 0.0f : right[i]) +
                                         feedback * (pingPong ? leftEcho : rightEcho);
            left[i] += echo * leftEcho;
            right[i] += echo * rightEcho;
            position_ = (position_ + 1) % capacity;
            delayValid_ = std::min(delayValid_ + 1, capacity);
        }
    }

    void processReverb(float* left, float* right, std::size_t count) noexcept {
        const auto voicing = reverbVoicing();
        for (std::size_t i = 0; i < count; ++i) {
            const auto mix = reverb_.getNextValue();
            for (std::size_t channel = 0; channel < 2; ++channel) {
                auto& sample = (channel == 0 ? left : right)[i];
                const auto input = preDelay_[channel].process(sample, preDelayLength_[channel]);
                auto diffused = input;
                if (reverbMode_ != StudioReverb::room)
                    for (std::size_t j = 0; j < diffusion_[channel].size(); ++j)
                        diffused = diffusion_[channel][j].allpass(diffused, diffusionLength_[channel][j]);
                float tail = 0;
                for (std::size_t j = 0; j < voicing.taps.size(); ++j) {
                    auto& comb = combs_[channel][j];
                    const auto length = combLength_[channel][j];
                    const auto tap = comb.line.peek(length);
                    comb.damped += voicing.damping * (tap - comb.damped);
                    comb.line.write(diffused + voicing.feedback * comb.damped, length);
                    tail += tap;
                }
                sample = std::lerp(sample, tail * 0.25f, mix);
            }
        }
    }

private:
    struct Oscillator {
        double sine{}, cosine{1.0}, sinStep{}, cosStep{1.0};
        void prepare(double hz, double rate) noexcept {
            const auto step = 2.0 * std::numbers::pi * hz / rate;
            sinStep = std::sin(step);
            cosStep = std::cos(step);
        }
        float next() noexcept {
            const auto previous = sine;
            sine = previous * cosStep + cosine * sinStep;
            cosine = cosine * cosStep - previous * sinStep;
            return static_cast<float>(previous);
        }
    };
    template <std::size_t Capacity>
    struct Line {
        std::vector<float> samples = std::vector<float>(Capacity);
        std::size_t pos{}, valid{};
        void reset() noexcept { pos = valid = 0; }
        float peek(std::size_t length) const noexcept { return valid < length ? 0.0f : samples[pos]; }
        void write(float value, std::size_t length) noexcept {
            samples[pos] = value;
            if (++pos >= length) pos = 0;
            valid = std::min(valid + 1, length);
        }
        float process(float value, std::size_t length) noexcept {
            if (length == 0) return value;
            const auto result = peek(length);
            write(value, length);
            return result;
        }
        float allpass(float value, std::size_t length) noexcept {
            const auto tap = peek(length);
            const auto result = tap - 0.56f * value;
            write(value + 0.56f * result, length);
            return result;
        }
    };
    struct Comb {
        Line<17000> line;
        float damped{};
    };
    struct Voicing {
        std::array<double, 4> taps;
        double preDelay;
        float feedback, damping;
    };
    Voicing reverbVoicing() const noexcept {
        switch (reverbMode_) {
        case StudioReverb::plate: return {{0.0197, 0.0233, 0.0311, 0.0359}, 0.008, 0.79f, 0.58f};
        case StudioReverb::hall: return {{0.0437, 0.0531, 0.0677, 0.0781}, 0.025, 0.86f, 0.24f};
        default: return {{0.0297, 0.0371, 0.0411, 0.0437}, 0.0, 0.67f, 0.32f};
        }
    }
    void resetDelay() noexcept {
        position_ = delayValid_ = 0;
        tapeState_.fill(0.0f);
        wow_.sine = flutter_.sine = 0.0;
        wow_.cosine = flutter_.cosine = 1.0;
    }
    void resetReverb() noexcept {
        for (std::size_t channel = 0; channel < 2; ++channel) {
            preDelay_[channel].reset();
            for (auto& line : diffusion_[channel]) line.reset();
            for (auto& comb : combs_[channel]) {
                comb.line.reset();
                comb.damped = 0.0f;
            }
        }
    }
    void prepareReverb() noexcept {
        const auto voicing = reverbVoicing();
        const auto inSamples = [this](double seconds, std::size_t capacity, std::size_t minimum = 1) {
            return std::clamp(static_cast<std::size_t>(seconds * rate_), minimum, capacity);
        };
        for (std::size_t channel = 0; channel < 2; ++channel) {
            preDelayLength_[channel] = inSamples(voicing.preDelay, preDelay_[channel].samples.size(), 0);
            for (std::size_t j = 0; j < diffusion_[channel].size(); ++j)
                diffusionLength_[channel][j] = inSamples(0.0037 + j * 0.0023 + channel * 0.00034,
                                                        diffusion_[channel][j].samples.size());
            for (std::size_t j = 0; j < voicing.taps.size(); ++j)
                combLength_[channel][j] = inSamples(voicing.taps[j] + channel * 0.0013,
                                                     combs_[channel][j].line.samples.size());
        }
    }
    std::array<std::vector<float>, 2> delayLines_{std::vector<float>(192002), std::vector<float>(192002)};
    std::array<std::array<Comb, 4>, 2> combs_{};
    std::array<Line<5000>, 2> preDelay_{};
    std::array<std::array<Line<1400>, 2>, 2> diffusion_{};
    std::array<std::array<std::size_t, 4>, 2> combLength_{};
    std::array<std::array<std::size_t, 2>, 2> diffusionLength_{};
    std::array<std::size_t, 2> preDelayLength_{};
    std::array<float, 2> tapeState_{};
    Oscillator wow_, flutter_;
    std::size_t position_{};
    std::size_t delayValid_{};
    double rate_{48000};
    float tapeDamping_{};
    StudioDelay delayMode_{StudioDelay::digital};
    StudioReverb reverbMode_{StudioReverb::room};
    bool delayEnabled_{false}, reverbEnabled_{false};
    dsp::ParameterSmoother delay_, reverb_, feedback_, echo_;
};

} // namespace gc::desktop
