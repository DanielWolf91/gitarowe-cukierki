#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <numbers>

namespace gc::dsp {

/**
 * Dual-Scene Real-Time Signal Chain Graph supporting Zero-Allocation Gapless
 * Scene Switching (equal-power cos/sin crossfade) and raw DI sidechain preservation.
 */
class SignalChainGraph {
public:
    static constexpr std::size_t kMaxNodesPerScene = 12;
    static constexpr std::size_t kMaxChannels = 2;
    static constexpr std::size_t kMaxInternalBlockSize = 2048;
    static constexpr std::size_t kNumScenes = 4;

    struct SceneSlot {
        std::array<IAudioNode*, kMaxNodesPerScene> nodes{};
        std::size_t nodeCount{0};
        float outputGainLinear{1.0f};

        void clear() noexcept {
            nodes.fill(nullptr);
            nodeCount = 0;
            outputGainLinear = 1.0f;
        }

        bool addNode(IAudioNode* node) noexcept {
            if (node == nullptr || nodeCount >= kMaxNodesPerScene) {
                return false;
            }
            nodes[nodeCount++] = node;
            return true;
        }
    };

    void prepare(double sampleRate, std::size_t maxBlockSize, float crossfadeMs = 6.0f) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = std::min(maxBlockSize, kMaxInternalBlockSize);
        crossfadeTotalSamples_ = std::max<std::size_t>(
            16, static_cast<std::size_t>((crossfadeMs * 0.001) * sampleRate));

        for (auto& scene : scenes_) {
            for (std::size_t i = 0; i < scene.nodeCount; ++i) {
                scene.nodes[i]->prepare(sampleRate_, maxBlockSize_);
            }
        }
    }

    SceneSlot& getScene(std::size_t index) noexcept {
        return scenes_[index % kNumScenes];
    }

    InputCalibratorDbu& getInputCalibrator() noexcept { return inputCalibrator_; }

    /**
     * Thread-safe lock-free scene switch trigger (can be called from MIDI or UI).
     */
    void requestSceneSwitch(std::size_t newSceneIndex) noexcept {
        requestedScene_.store(newSceneIndex % kNumScenes, std::memory_order_release);
    }

    std::size_t getActiveSceneIndex() const noexcept { return activeScene_; }

    void processBlock(float* const* ioChannels, std::size_t numChannels, std::size_t numSamples) noexcept {
        ScopedDenormalGuard denormalGuard;
        if (numChannels == 0 || numSamples == 0) {
            return;
        }

        const std::size_t chCount = std::min(numChannels, kMaxChannels);
        std::size_t offset = 0;
        while (offset < numSamples) {
            const std::size_t chunk = std::min(numSamples - offset, kMaxInternalBlockSize);
            processChunk(ioChannels, chCount, offset, chunk);
            offset += chunk;
        }
    }

private:
    void processChunk(float* const* ioChannels, std::size_t chCount,
                      std::size_t sampleOffset, std::size_t chunkSamples) noexcept {
        // 1. Capture immutable raw DI sidechain BEFORE calibration or drives
        for (std::size_t i = 0; i < chunkSamples; ++i) {
            rawDiBuffer_[i] = ioChannels[0][sampleOffset + i];
        }

        // 2. Apply dBu interface calibration into working buffers
        for (std::size_t ch = 0; ch < chCount; ++ch) {
            for (std::size_t i = 0; i < chunkSamples; ++i) {
                activeWorkBuf_[ch][i] = ioChannels[ch][sampleOffset + i];
            }
            inputCalibrator_.processChannel(activeWorkBuf_[ch].data(), chunkSamples);
        }

        // Check for pending gapless scene switch
        const std::size_t targetScene = requestedScene_.load(std::memory_order_acquire);
        if (!isCrossfading_ && targetScene != activeScene_) {
            previousScene_ = activeScene_;
            activeScene_ = targetScene;
            crossfadeProgress_ = 0;
            isCrossfading_ = true;
            for (std::size_t ch = 0; ch < chCount; ++ch) {
                for (std::size_t i = 0; i < chunkSamples; ++i) {
                    fadeOutWorkBuf_[ch][i] = activeWorkBuf_[ch][i];
                }
            }
        } else if (isCrossfading_) {
            for (std::size_t ch = 0; ch < chCount; ++ch) {
                for (std::size_t i = 0; i < chunkSamples; ++i) {
                    fadeOutWorkBuf_[ch][i] = activeWorkBuf_[ch][i];
                }
            }
        }

        // 3. Process active scene
        std::array<float*, kMaxChannels> activePtrs{activeWorkBuf_[0].data(), activeWorkBuf_[1].data()};
        runScene(scenes_[activeScene_], AudioBlockView{activePtrs.data(), chCount, chunkSamples, rawDiBuffer_.data()});

        // 4. If crossfading, process outgoing scene and apply equal-power cos/sin crossfade
        if (isCrossfading_) {
            std::array<float*, kMaxChannels> prevPtrs{fadeOutWorkBuf_[0].data(), fadeOutWorkBuf_[1].data()};
            runScene(scenes_[previousScene_], AudioBlockView{prevPtrs.data(), chCount, chunkSamples, rawDiBuffer_.data()});

            for (std::size_t i = 0; i < chunkSamples; ++i) {
                float gainIn = 1.0f;
                float gainOut = 0.0f;
                if (crossfadeProgress_ < crossfadeTotalSamples_) {
                    const float t = static_cast<float>(crossfadeProgress_) /
                                    static_cast<float>(crossfadeTotalSamples_);
                    const float angle = t * (0.5f * std::numbers::pi_v<float>);
                    gainOut = std::cos(angle);
                    gainIn = std::sin(angle);
                    ++crossfadeProgress_;
                } else {
                    isCrossfading_ = false;
                }

                for (std::size_t ch = 0; ch < chCount; ++ch) {
                    ioChannels[ch][sampleOffset + i] =
                        gainOut * fadeOutWorkBuf_[ch][i] + gainIn * activeWorkBuf_[ch][i];
                }
            }
        } else {
            for (std::size_t ch = 0; ch < chCount; ++ch) {
                for (std::size_t i = 0; i < chunkSamples; ++i) {
                    ioChannels[ch][sampleOffset + i] = activeWorkBuf_[ch][i];
                }
            }
        }
    }

    static void runScene(SceneSlot& scene, AudioBlockView view) noexcept {
        for (std::size_t n = 0; n < scene.nodeCount; ++n) {
            scene.nodes[n]->process(view);
        }
        if (scene.outputGainLinear != 1.0f) {
            for (std::size_t ch = 0; ch < view.numChannels; ++ch) {
                for (std::size_t i = 0; i < view.numSamples; ++i) {
                    view.channels[ch][i] *= scene.outputGainLinear;
                }
            }
        }
    }

    double sampleRate_{48000.0};
    std::size_t maxBlockSize_{512};
    InputCalibratorDbu inputCalibrator_{};
    std::array<SceneSlot, kNumScenes> scenes_{};

    std::atomic<std::size_t> requestedScene_{0};
    std::size_t activeScene_{0};
    std::size_t previousScene_{0};
    std::size_t crossfadeTotalSamples_{288};
    std::size_t crossfadeProgress_{0};
    bool isCrossfading_{false};

    alignas(64) std::array<float, kMaxInternalBlockSize> rawDiBuffer_{};
    alignas(64) std::array<std::array<float, kMaxInternalBlockSize>, kMaxChannels> activeWorkBuf_{};
    alignas(64) std::array<std::array<float, kMaxInternalBlockSize>, kMaxChannels> fadeOutWorkBuf_{};
};

} // namespace gc::dsp
