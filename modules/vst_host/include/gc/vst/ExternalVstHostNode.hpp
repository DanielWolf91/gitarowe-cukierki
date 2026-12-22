#pragma once

#include "gc/dsp/RealTimeDefs.hpp"
#include <string>

namespace gc::vst {

struct PortableCaptureFallbackInfo {
    bool hasFrozenPortableNam{false};
    std::string frozenNamRelativePath{}; // Used automatically when preset opens on Android
};

#if GC_ENABLE_DESKTOP_VST_HOST

/**
 * Desktop-only external 3rd-party VST3 plugin host node wrapper.
 * Cleanly isolated behind GC_ENABLE_DESKTOP_VST_HOST so Android NDK builds
 * compile the shared dsp_core without any desktop VST3 binary dependencies.
 */
class ExternalVst3HostNode final : public dsp::IAudioNode {
public:
    explicit ExternalVst3HostNode(std::string pluginIdentifier, std::size_t reportedLatencySamples = 0)
        : pluginIdentifier_(std::move(pluginIdentifier)),
          reportedLatencySamples_(reportedLatencySamples) {}

    void prepare(double sampleRate, std::size_t maxBlockSize) noexcept override {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;
    }

    void reset() noexcept override {}

    void process(dsp::AudioBlockView /*block*/) noexcept override {
        // Transparent pass-through until bound to a live JUCE AudioPluginInstance
    }

    std::size_t getLatencySamples() const noexcept override {
        return reportedLatencySamples_; // Reported to SignalChainGraph for parallel PDC alignment
    }

    const std::string& getPluginIdentifier() const noexcept { return pluginIdentifier_; }
    PortableCaptureFallbackInfo& portableFallback() noexcept { return fallback_; }
    const PortableCaptureFallbackInfo& portableFallback() const noexcept { return fallback_; }

private:
    std::string pluginIdentifier_;
    std::size_t reportedLatencySamples_{0};
    double sampleRate_{48000.0};
    std::size_t maxBlockSize_{512};
    PortableCaptureFallbackInfo fallback_{};
};

#endif // GC_ENABLE_DESKTOP_VST_HOST

} // namespace gc::vst
