#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include "gc/tone3000/Tone3000Client.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

namespace gc::ir {

struct IrPhaseAlignmentResult {
    int lagSamples{0};
    float fractionalLagSamples{0.0f};
    bool polarityInverted{false};
    float normalizedCorrelation{0.0f};
};

/**
 * Dual-IR Auto-Phase Aligner & Zero-Latency Time-Domain Head Convolver.
 * Solves comb-filtering when mixing third-party IRs with different microphone time-of-flight.
 */
class ZeroLatencyCabIrNode final : public dsp::IAudioNode {
public:
    static constexpr std::size_t kMaxHeadTaps = 512;

    void loadNormalizedImpulse(std::span<const float> taps) noexcept {
        tapCount_ = std::min(taps.size(), kMaxHeadTaps);
        double energy = 0.0;
        for (std::size_t i = 0; i < tapCount_; ++i) {
            energy += static_cast<double>(taps[i]) * static_cast<double>(taps[i]);
        }
        const float norm = (energy > 1e-12)
                               ? static_cast<float>(0.25 / std::sqrt(energy))
                               : 1.0f;
        for (std::size_t i = 0; i < tapCount_; ++i) {
            irTaps_[i] = taps[i] * norm;
        }
        reset();
    }

    void prepare(double /*sampleRate*/, std::size_t /*maxBlockSize*/) noexcept override {
        reset();
    }

    void reset() noexcept override {
        for (auto& hist : history_) {
            hist.fill(0.0f);
        }
        writePos_ = 0;
    }

    std::size_t getLatencySamples() const noexcept override {
        return 0; // True zero-latency head convolution
    }

    void process(dsp::AudioBlockView block) noexcept override {
        if (tapCount_ == 0) {
            return;
        }
        const std::size_t channels = std::min<std::size_t>(block.numChannels, 2);
        for (std::size_t i = 0; i < block.numSamples; ++i) {
            for (std::size_t ch = 0; ch < channels; ++ch) {
                history_[ch][writePos_] = block.channels[ch][i];
                float acc = 0.0f;
                std::size_t idx = writePos_;
                for (std::size_t k = 0; k < tapCount_; ++k) {
                    acc += irTaps_[k] * history_[ch][idx];
                    idx = (idx == 0) ? (kMaxHeadTaps - 1) : (idx - 1);
                }
                block.channels[ch][i] = acc;
            }
            writePos_ = (writePos_ + 1) % kMaxHeadTaps;
        }
    }

    /**
     * Cross-correlation lag & polarity detector for aligning two external IRs.
     */
    static IrPhaseAlignmentResult analyzePhaseAlignment(std::span<const float> refIr,
                                                        std::span<const float> targetIr,
                                                        int maxSearchLag = 256) noexcept {
        IrPhaseAlignmentResult result{};
        if (refIr.empty() || targetIr.empty()) {
            return result;
        }

        double energyRef = 0.0, energyTarget = 0.0;
        for (float v : refIr) energyRef += static_cast<double>(v) * v;
        for (float v : targetIr) energyTarget += static_cast<double>(v) * v;
        const double denom = std::sqrt(energyRef * energyTarget);
        if (denom <= 1e-12) {
            return result;
        }

        auto corrAt = [&](int lag) noexcept -> double {
            double sum = 0.0;
            for (std::size_t n = 0; n < refIr.size(); ++n) {
                const int m = static_cast<int>(n) + lag;
                if (m >= 0 && static_cast<std::size_t>(m) < targetIr.size()) {
                    sum += static_cast<double>(refIr[n]) * static_cast<double>(targetIr[static_cast<std::size_t>(m)]);
                }
            }
            return sum;
        };

        double bestAbsCorr = -1.0;
        double bestSignedCorr = 0.0;
        int bestLag = 0;
        for (int lag = -maxSearchLag; lag <= maxSearchLag; ++lag) {
            const double c = corrAt(lag);
            if (std::abs(c) > bestAbsCorr) {
                bestAbsCorr = std::abs(c);
                bestSignedCorr = c;
                bestLag = lag;
            }
        }

        // Sub-sample parabolic interpolation around peak
        const double cPrev = std::abs(corrAt(bestLag - 1));
        const double cPeak = bestAbsCorr;
        const double cNext = std::abs(corrAt(bestLag + 1));
        const double denomQuad = (cPrev - 2.0 * cPeak + cNext);
        float frac = 0.0f;
        if (std::abs(denomQuad) > 1e-12) {
            frac = static_cast<float>(0.5 * (cPrev - cNext) / denomQuad);
            frac = std::clamp(frac, -0.5f, 0.5f);
        }

        result.lagSamples = bestLag;
        result.fractionalLagSamples = static_cast<float>(bestLag) + frac;
        result.polarityInverted = (bestSignedCorr < 0.0);
        result.normalizedCorrelation = static_cast<float>(bestSignedCorr / denom);
        return result;
    }

private:
    std::array<float, kMaxHeadTaps> irTaps_{};
    std::array<std::array<float, kMaxHeadTaps>, 2> history_{};
    std::size_t tapCount_{0};
    std::size_t writePos_{0};
};

/**
 * Custom IR Capture Studio — Angelo Farina (2000) Exponential Sine Sweep (ESS)
 * generator and inverse filter builder for separating linear cab IR from
 * speaker harmonic distortion.
 */
class FarinaIrCreator {
public:
    struct SweepPair {
        std::vector<float> forwardSweep;
        std::vector<float> inverseFilter;
        double sweepRateL{0.0};
    };

    static SweepPair generateExponentialSweep(double sampleRate,
                                              double durationSeconds,
                                              double fStartHz = 20.0,
                                              double fEndHz = 20000.0) {
        const std::size_t totalSamples = static_cast<std::size_t>(sampleRate * durationSeconds);
        SweepPair pair;
        pair.forwardSweep.resize(totalSamples, 0.0f);
        pair.inverseFilter.resize(totalSamples, 0.0f);

        const double clampedEnd = std::min(fEndHz, sampleRate * 0.49);
        const double ratioLog = std::log(clampedEnd / fStartHz);
        const double L = durationSeconds / ratioLog;
        pair.sweepRateL = L;

        const std::size_t fadeInSamples = std::min<std::size_t>(totalSamples / 10, static_cast<std::size_t>(0.02 * sampleRate));
        const std::size_t fadeOutSamples = std::min<std::size_t>(totalSamples / 10, static_cast<std::size_t>(0.01 * sampleRate));

        for (std::size_t n = 0; n < totalSamples; ++n) {
            const double t = static_cast<double>(n) / sampleRate;
            const double phase = 2.0 * std::numbers::pi * fStartHz * L * (std::exp(t / L) - 1.0);
            double window = 1.0;
            if (n < fadeInSamples && fadeInSamples > 0) {
                window = 0.5 * (1.0 - std::cos(std::numbers::pi * static_cast<double>(n) / static_cast<double>(fadeInSamples)));
            } else if (n + fadeOutSamples >= totalSamples && fadeOutSamples > 0) {
                const std::size_t rem = totalSamples - 1 - n;
                window = 0.5 * (1.0 - std::cos(std::numbers::pi * static_cast<double>(rem) / static_cast<double>(fadeOutSamples)));
            }
            pair.forwardSweep[n] = static_cast<float>(std::sin(phase) * window);
        }

        // Time-reversed sweep with -6 dB/octave exponential decay envelope
        for (std::size_t n = 0; n < totalSamples; ++n) {
            const double t = static_cast<double>(n) / sampleRate;
            const double decay = std::exp(-t / L);
            pair.inverseFilter[n] = static_cast<float>(
                static_cast<double>(pair.forwardSweep[totalSamples - 1 - n]) * decay);
        }

        return pair;
    }

    /**
     * Deconvolves a recorded sweep response around the linear arrival peak t = T
     * (automatically rejecting non-linear harmonic distortion precursors at t < T).
     */
    static std::vector<float> extractLinearImpulseResponse(std::span<const float> recordedResponse,
                                                           std::span<const float> inverseFilter,
                                                           std::size_t desiredIrLengthSamples) {
        const std::size_t N = inverseFilter.size();
        if (recordedResponse.size() < N || N == 0) {
            return {};
        }
        const std::size_t linearStart = N - 1;
        const std::size_t outLen = std::min(desiredIrLengthSamples, recordedResponse.size());
        std::vector<float> extracted(outLen, 0.0f);

        float maxPeak = 0.0f;
        for (std::size_t k = 0; k < outLen; ++k) {
            const std::size_t convIndex = linearStart + k;
            double sum = 0.0;
            const std::size_t iMin = (convIndex >= N - 1) ? (convIndex - (N - 1)) : 0;
            const std::size_t iMax = std::min(convIndex, recordedResponse.size() - 1);
            for (std::size_t i = iMin; i <= iMax; ++i) {
                sum += static_cast<double>(recordedResponse[i]) *
                       static_cast<double>(inverseFilter[convIndex - i]);
            }
            extracted[k] = static_cast<float>(sum);
            maxPeak = std::max(maxPeak, std::abs(extracted[k]));
        }

        if (maxPeak > 1e-9f) {
            const float invPeak = 1.0f / maxPeak;
            // Apply smooth half-Hann fade out on last 15% of tail
            const std::size_t fadeLen = std::max<std::size_t>(1, outLen * 15 / 100);
            for (std::size_t k = 0; k < outLen; ++k) {
                float win = 1.0f;
                if (k + fadeLen >= outLen) {
                    const float progress = static_cast<float>(k - (outLen - fadeLen)) /
                                           static_cast<float>(fadeLen);
                    win = 0.5f * (1.0f + std::cos(std::numbers::pi_v<float> * progress));
                }
                extracted[k] *= invPeak * win;
            }
        }
        return extracted;
    }
};

} // namespace gc::ir
