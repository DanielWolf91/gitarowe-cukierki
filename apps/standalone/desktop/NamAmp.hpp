#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include <NAM/get_dsp.h>
#include <array>
#include <cmath>
#include <stdexcept>

namespace gc::desktop {

class NamAmp final : public dsp::IAudioNode {
public:
    static constexpr int blockSize = 256;

    NamAmp(const char* json, std::size_t length, double deviceRate) : source(json, length) {
        model_ = nam::get_dsp(nlohmann::json::parse(json, json + length));
        if (!model_ || model_->NumInputChannels() != 1 || model_->NumOutputChannels() != 1)
            throw std::runtime_error("Mono .nam required");
        const auto expected = model_->GetExpectedSampleRate();
        rate = expected > 0.0 ? expected : 48000.0;
        if (rate == deviceRate) model_->Reset(rate, blockSize);
    }

    void prepare(double, std::size_t) noexcept override {}
    void reset() noexcept override {}
    void process(dsp::AudioBlockView block) noexcept override {
        float* input = block.channels[0];
        float* output = scratch_.data();
        model_->process(&input, &output, static_cast<int>(block.numSamples));
        for (std::size_t i = 0; i < block.numSamples; ++i)
            block.channels[0][i] = std::isfinite(output[i]) ? output[i] : 0.0f;
    }

    double rate{};
    const std::string source;

private:
    std::unique_ptr<nam::DSP> model_;
    std::array<float, blockSize> scratch_{};
};

} // namespace gc::desktop
