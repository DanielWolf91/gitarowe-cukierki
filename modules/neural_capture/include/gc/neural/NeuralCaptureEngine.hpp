#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include <algorithm>
#include <cmath>
#include <span>
#include <string>

namespace gc::neural {

enum class NamArchitecture {
    A1,
    A2,
    A2_Lite, // Ideal for Android ARM64 & multi-model desktop rigs
    CustomParametric
};

struct NamModelMetadata {
    std::string name{"Init Studio Amp"};
    NamArchitecture architecture{NamArchitecture::A2};
    double trainedSampleRate{48000.0};
    float inputCalibrationDbu{12.0f};
    float outputCalibrationDbu{12.0f};
    std::string weightsHash{}; // "nam-content-v1:<64hex>"
};

struct CaptureQualityMetrics {
    double rawEsr{0.0};
    double preEmphasizedEsr{0.0};

    bool isStudioReferenceQuality() const noexcept {
        return preEmphasizedEsr < 0.005;
    }
    bool isAcceptableQuality() const noexcept {
        return preEmphasizedEsr < 0.025;
    }
};

/**
 * Validator & calibration toolkit for the AI Tone Capture (Sound-Sample Learning) module.
 * Computes raw and pre-emphasized Error-to-Signal Ratio (ESR) matching NAM/TONEX standards.
 */
class ToneCaptureAnalyzer {
public:
    static CaptureQualityMetrics evaluateCaptureEsr(std::span<const float> targetHardwareAudio,
                                                    std::span<const float> predictedModelAudio,
                                                    float preEmphasisCoeff = 0.85f) noexcept {
        CaptureQualityMetrics metrics{};
        const std::size_t n = std::min(targetHardwareAudio.size(), predictedModelAudio.size());
        if (n == 0) {
            return metrics;
        }

        double errEnergy = 0.0;
        double sigEnergy = 0.0;
        double preErrEnergy = 0.0;
        double preSigEnergy = 0.0;

        double prevTarget = 0.0;
        double prevPred = 0.0;

        for (std::size_t i = 0; i < n; ++i) {
            const double y = static_cast<double>(targetHardwareAudio[i]);
            const double yHat = static_cast<double>(predictedModelAudio[i]);
            const double diff = y - yHat;

            errEnergy += diff * diff;
            sigEnergy += y * y;

            // High-frequency perceptual pre-emphasis filter H(z) = 1 - 0.85 * z^-1
            const double yPre = y - static_cast<double>(preEmphasisCoeff) * prevTarget;
            const double yHatPre = yHat - static_cast<double>(preEmphasisCoeff) * prevPred;
            const double diffPre = yPre - yHatPre;

            preErrEnergy += diffPre * diffPre;
            preSigEnergy += yPre * yPre;

            prevTarget = y;
            prevPred = yHat;
        }

        metrics.rawEsr = errEnergy / (sigEnergy + 1e-12);
        metrics.preEmphasizedEsr = preErrEnergy / (preSigEnergy + 1e-12);
        return metrics;
    }
};

} // namespace gc::neural
