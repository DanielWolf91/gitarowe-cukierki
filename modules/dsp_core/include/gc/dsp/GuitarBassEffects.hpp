#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include <cmath>
#include <numbers>

namespace gc::dsp {

/**
 * Studio DI-Sidechained Hysteresis Noise Gate (inspired by Neural DSP / Zuul workflow).
 * Detects string envelope from raw unamplified DI before high-gain pedals while
 * gating noise cleanly without chattering on decaying lead notes.
 */
class DiHysteresisNoiseGate final : public IAudioNode {
public:
    struct Timing {
        float attackMs{0.8f};
        unsigned holdMs{30}, releaseMs{70}, rangeDb{90};
    };

    void setThresholds(float openDb, float hysteresisDb = 8.0f) noexcept {
        openThresholdLinear_ = dbToLinear(openDb);
        closeThresholdLinear_ = dbToLinear(openDb - std::max(1.0f, hysteresisDb));
    }

    void setTiming(Timing timing) noexcept {
        timing_ = timing;
        const auto coefficient = [this](double ms) {
            return static_cast<float>(-std::expm1(-1.0 / (ms * 0.001 * sampleRate_)));
        };
        attackCoeff_ = coefficient(std::clamp(timing.attackMs, 0.1f, 20.0f));
        releaseCoeff_ = coefficient(std::clamp(timing.releaseMs, 5u, 500u));
        holdSamplesMax_ = static_cast<std::size_t>(std::min(timing.holdMs, 300u) * 0.001 * sampleRate_);
        holdCounter_ = std::min(holdCounter_, holdSamplesMax_);
        floorGain_ = dbToLinear(-static_cast<float>(std::min(timing.rangeDb, 100u)));
    }

    void prepare(double sampleRate, std::size_t /*maxBlockSize*/) noexcept override {
        sampleRate_ = sampleRate;
        envAttackCoeff_ = static_cast<float>(-std::expm1(-1.0 / (0.00025 * sampleRate)));
        envReleaseCoeff_ = static_cast<float>(-std::expm1(-1.0 / (0.012 * sampleRate)));
        dcCoeff_ = static_cast<float>(std::exp(-2.0 * std::numbers::pi * 12.0 / sampleRate));
        setTiming(timing_);
        reset();
    }

    void reset() noexcept override {
        envelope_ = 0.0f;
        gateGain_ = floorGain_;
        previousInput_ = dcState_ = 0.0f;
        holdCounter_ = 0;
        isOpen_ = false;
    }

    void process(AudioBlockView block) noexcept override {
        if (block.numChannels == 0 || block.numSamples == 0) {
            return;
        }
        const float* detectorInput = (block.rawDiSidechain != nullptr)
                                         ? block.rawDiSidechain
                                         : block.channels[0];

        for (std::size_t i = 0; i < block.numSamples; ++i) {
            const auto sample = std::isfinite(detectorInput[i]) ? detectorInput[i] : 0.0f;
            dcState_ = (sample - previousInput_) + dcCoeff_ * dcState_;
            previousInput_ = sample;
            const auto rectified = std::abs(dcState_);
            const auto detectorCoefficient = rectified > envelope_ ? envAttackCoeff_ : envReleaseCoeff_;
            envelope_ += detectorCoefficient * (rectified - envelope_);

            if (!isOpen_ && envelope_ >= openThresholdLinear_) {
                isOpen_ = true;
                holdCounter_ = holdSamplesMax_;
            } else if (isOpen_) {
                if (envelope_ >= closeThresholdLinear_) {
                    holdCounter_ = holdSamplesMax_;
                } else if (holdCounter_ > 0) {
                    --holdCounter_;
                } else {
                    isOpen_ = false;
                }
            }

            const float targetGain = isOpen_ ? 1.0f : floorGain_;
            const float coeff = (targetGain > gateGain_) ? attackCoeff_ : releaseCoeff_;
            gateGain_ += coeff * (targetGain - gateGain_);

            for (std::size_t ch = 0; ch < block.numChannels; ++ch) {
                block.channels[ch][i] *= gateGain_;
            }
        }
    }

    bool isGateOpen() const noexcept { return isOpen_; }
    float gain() const noexcept { return gateGain_; }

private:
    double sampleRate_{48000.0};
    Timing timing_;
    float openThresholdLinear_{dbToLinear(-48.0f)};
    float closeThresholdLinear_{dbToLinear(-56.0f)};
    float attackCoeff_{0.1f};
    float releaseCoeff_{0.005f};
    float envAttackCoeff_{0.08f}, envReleaseCoeff_{0.002f};
    float dcCoeff_{0.998f}, previousInput_{}, dcState_{};
    float floorGain_{dbToLinear(-90.0f)};
    float envelope_{0.0f};
    float gateGain_{0.0f};
    std::size_t holdSamplesMax_{960};
    std::size_t holdCounter_{0};
    bool isOpen_{false};
};

/**
 * Topology-Preserving Transform State Variable Filter (Cytomic / Andy Simper).
 * Stable under fast audio-rate modulation (Wah, Envelope Filter, Bass Crossover).
 */
class TptSvfFilter {
public:
    enum class Mode { LowPass, BandPass, HighPass };

    void prepare(double sampleRate, float cutoffHz, float q, Mode mode) noexcept {
        sampleRate_ = sampleRate;
        mode_ = mode;
        setParameters(cutoffHz, q);
    }

    void setParameters(float cutoffHz, float q) noexcept {
        const float clampedHz = std::clamp(cutoffHz, 15.0f, static_cast<float>(sampleRate_ * 0.48));
        const double g = std::tan(std::numbers::pi * static_cast<double>(clampedHz) / sampleRate_);
        const double k = 1.0 / std::max(0.05, static_cast<double>(q));
        a1_ = 1.0 / (1.0 + g * (g + k));
        a2_ = g * a1_;
        a3_ = g * a2_;
        k_ = k;
    }

    void reset() noexcept {
        ic1eq_ = 0.0;
        ic2eq_ = 0.0;
    }

    double processSample(double v0) noexcept {
        const double v3 = v0 - ic2eq_;
        const double v1 = a1_ * ic1eq_ + a2_ * v3;
        const double v2 = ic2eq_ + a2_ * ic1eq_ + a3_ * v3;
        ic1eq_ = 2.0 * v1 - ic1eq_;
        ic2eq_ = 2.0 * v2 - ic2eq_;

        switch (mode_) {
            case Mode::LowPass:  return v2;
            case Mode::BandPass: return v1;
            case Mode::HighPass: return v0 - k_ * v1 - v2;
        }
        return v2;
    }

private:
    double sampleRate_{48000.0};
    Mode mode_{Mode::LowPass};
    double a1_{0.0}, a2_{0.0}, a3_{0.0}, k_{1.0};
    double ic1eq_{0.0}, ic2eq_{0.0};
};

/**
 * Boutique Guitar/Bass Overdrive with 1st-Order ADAA (Antiderivative Antialiasing),
 * Pre-Tight HPF, Tone Filter, Clean Blend, and DC Blocker.
 * Uses overflow-proof F1(x) = ln(cosh(x)) = |x| + ln(1 + exp(-2|x|)) - ln(2).
 */
class OverdriveAdaaNode final : public IAudioNode {
public:
    OverdriveAdaaNode() noexcept { makeupGain_.reset(0.5f); }

    void setParameters(float driveDb, float tightHz, float toneHz, float cleanBlend = 0.0f) noexcept {
        setDriveDb(driveDb);
        tightHz_ = tightHz;
        toneHz_ = toneHz;
        cleanBlend_ = std::clamp(cleanBlend, 0.0f, 1.0f);
        if (prepared_) {
            for (std::size_t ch = 0; ch < 2; ++ch) {
                preTightHpf_[ch].setParameters(tightHz_, 0.7071f);
                postToneLpf_[ch].setParameters(toneHz_, 0.7071f);
            }
        }
    }

    void setDriveDb(float driveDb) noexcept {
        driveGain_.setTarget(dbToLinear(std::clamp(driveDb, 0.0f, 36.0f)));
        makeupGain_.setTarget(1.0f / std::sqrt(std::max(1.0f, dbToLinear(driveDb * 0.5f))));
    }

    void prepare(double sampleRate, std::size_t /*maxBlockSize*/) noexcept override {
        driveGain_.prepare(sampleRate, 8.0f);
        driveGain_.reset(driveGain_.getTarget() > 0.0f ? driveGain_.getTarget() : dbToLinear(12.0f));
        makeupGain_.prepare(sampleRate, 8.0f);
        makeupGain_.reset(makeupGain_.getTarget());
        dcCoeff_ = 1.0 - (2.0 * std::numbers::pi * 15.0 / sampleRate);
        for (std::size_t ch = 0; ch < 2; ++ch) {
            preTightHpf_[ch].prepare(sampleRate, tightHz_, 0.7071f, TptSvfFilter::Mode::HighPass);
            postToneLpf_[ch].prepare(sampleRate, toneHz_, 0.7071f, TptSvfFilter::Mode::LowPass);
        }
        prepared_ = true;
        reset();
    }

    void reset() noexcept override {
        for (std::size_t ch = 0; ch < 2; ++ch) {
            preTightHpf_[ch].reset();
            postToneLpf_[ch].reset();
            prevX_[ch] = 0.0;
            prevF1_[ch] = antiderivativeTanh(0.0);
            dcPrevIn_[ch] = 0.0;
            dcPrevOut_[ch] = 0.0;
        }
    }

    void process(AudioBlockView block) noexcept override {
        const std::size_t channels = std::min<std::size_t>(block.numChannels, 2);
        for (std::size_t i = 0; i < block.numSamples; ++i) {
            const double gain = static_cast<double>(driveGain_.getNextValue());
            const double makeup = static_cast<double>(makeupGain_.getNextValue());
            for (std::size_t ch = 0; ch < channels; ++ch) {
                const double dry = static_cast<double>(block.channels[ch][i]);
                const double tight = preTightHpf_[ch].processSample(dry);
                // Mild tube-like asymmetry bias (+0.08) cleaned up by DC blocker
                const double x = tight * gain + 0.08;
                const double f1 = antiderivativeTanh(x);
                const double dx = x - prevX_[ch];

                double clipped = 0.0;
                if (std::abs(dx) > 1e-5) {
                    clipped = (f1 - prevF1_[ch]) / dx;
                } else {
                    clipped = std::tanh(0.5 * (x + prevX_[ch]));
                }
                prevX_[ch] = x;
                prevF1_[ch] = f1;

                // DC blocker
                const double dcFree = clipped - dcPrevIn_[ch] + dcCoeff_ * dcPrevOut_[ch];
                dcPrevIn_[ch] = clipped;
                dcPrevOut_[ch] = dcFree;

                const double shaped = postToneLpf_[ch].processSample(dcFree) * makeup;
                const double mixed = static_cast<double>(cleanBlend_) * dry +
                                     (1.0 - static_cast<double>(cleanBlend_)) * shaped;
                block.channels[ch][i] = static_cast<float>(mixed);
            }
        }
    }

private:
    static double antiderivativeTanh(double x) noexcept {
        // Overflow-safe ln(cosh(x)) = |x| + ln(1 + exp(-2|x|)) - ln(2)
        const double ax = std::abs(x);
        return ax + std::log1p(std::exp(-2.0 * ax)) - std::numbers::ln2;
    }

    ParameterSmoother driveGain_;
    ParameterSmoother makeupGain_;
    float tightHz_{140.0f};
    float toneHz_{4200.0f};
    float cleanBlend_{0.0f};
    double dcCoeff_{0.998};
    bool prepared_{false};

    std::array<TptSvfFilter, 2> preTightHpf_{};
    std::array<TptSvfFilter, 2> postToneLpf_{};
    std::array<double, 2> prevX_{0.0, 0.0};
    std::array<double, 2> prevF1_{0.0, 0.0};
    std::array<double, 2> dcPrevIn_{0.0, 0.0};
    std::array<double, 2> dcPrevOut_{0.0, 0.0};
};

/**
 * 4th-Order Linkwitz-Riley (24 dB/oct) Phase-Coherent Bass Split-Band Crossover.
 * Guarantees exact all-pass flat magnitude reconstruction (Low + High == 0.00 dB ripple)
 * so parallel bass Sub DI compression + High-Band grit never suffer phase cancellation.
 */
class BassLinkwitzRileyCrossover {
public:
    static constexpr float kButterworthQ = 0.70710678f;

    void prepare(double sampleRate, float crossoverHz = 180.0f) noexcept {
        lpStage1_.prepare(sampleRate, crossoverHz, kButterworthQ, TptSvfFilter::Mode::LowPass);
        lpStage2_.prepare(sampleRate, crossoverHz, kButterworthQ, TptSvfFilter::Mode::LowPass);
        hpStage1_.prepare(sampleRate, crossoverHz, kButterworthQ, TptSvfFilter::Mode::HighPass);
        hpStage2_.prepare(sampleRate, crossoverHz, kButterworthQ, TptSvfFilter::Mode::HighPass);
        reset();
    }

    void setCrossoverFrequency(float crossoverHz) noexcept {
        lpStage1_.setParameters(crossoverHz, kButterworthQ);
        lpStage2_.setParameters(crossoverHz, kButterworthQ);
        hpStage1_.setParameters(crossoverHz, kButterworthQ);
        hpStage2_.setParameters(crossoverHz, kButterworthQ);
    }

    void reset() noexcept {
        lpStage1_.reset();
        lpStage2_.reset();
        hpStage1_.reset();
        hpStage2_.reset();
    }

    void splitSample(float input, float& outLowSub, float& outHighGrit) noexcept {
        const double x = static_cast<double>(input);
        const double low = lpStage2_.processSample(lpStage1_.processSample(x));
        const double high = hpStage2_.processSample(hpStage1_.processSample(x));
        outLowSub = static_cast<float>(low);
        outHighGrit = static_cast<float>(high);
    }

private:
    TptSvfFilter lpStage1_, lpStage2_;
    TptSvfFilter hpStage1_, hpStage2_;
};

} // namespace gc::dsp
