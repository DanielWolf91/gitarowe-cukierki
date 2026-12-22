#include "gc/dsp/GuitarBassEffects.hpp"
#include "gc/dsp/RealTimeDefs.hpp"
#include "gc/dsp/SignalChainGraph.hpp"
#include "gc/ir/IrEngine.hpp"
#include "gc/midi/MidiEngine.hpp"
#include "gc/neural/NeuralCaptureEngine.hpp"
#include "gc/tone3000/Tone3000Client.hpp"
#include "gc/vst/ExternalVstHostNode.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>

int main() {
    constexpr double kSampleRate = 48000.0;
    constexpr std::size_t kBufferSize = 64; // Ultra-low latency 1.33 ms audio buffer
    constexpr std::size_t kNumBlocks = 750; // 1.0 second of real-time audio

    gc::dsp::SignalChainGraph graph;
    graph.getInputCalibrator().setInterfaceMaxInputDbu(12.5f); // Scarlett 3rd Gen
    graph.getInputCalibrator().setModelReferenceDbu(12.0f);    // Calibrated NAM A2 model

    gc::dsp::DiHysteresisNoiseGate gate;
    gate.setThresholds(-48.0f, 8.0f);

    gc::dsp::OverdriveAdaaNode rhythmDrive;
    rhythmDrive.setParameters(14.0f, 140.0f, 4500.0f, 0.1f);

    gc::dsp::OverdriveAdaaNode leadDrive;
    leadDrive.setParameters(24.0f, 220.0f, 5200.0f, 0.0f);

    gc::ir::ZeroLatencyCabIrNode cabIr;
    std::array<float, 64> syntheticCab{};
    for (std::size_t i = 0; i < syntheticCab.size(); ++i) {
        const float env = std::exp(-static_cast<float>(i) * 0.09f);
        syntheticCab[i] = env * std::cos(0.45f * static_cast<float>(i));
    }
    cabIr.loadNormalizedImpulse(syntheticCab);

    // Scene 0: Tight Crunch Rhythm
    auto& scene0 = graph.getScene(0);
    scene0.addNode(&gate);
    scene0.addNode(&rhythmDrive);
    scene0.addNode(&cabIr);

    // Scene 1: High-Gain Solo Lead
    auto& scene1 = graph.getScene(1);
    scene1.addNode(&gate);
    scene1.addNode(&leadDrive);
    scene1.addNode(&cabIr);
    scene1.outputGainLinear = gc::dsp::dbToLinear(2.5f);

    graph.prepare(kSampleRate, kBufferSize, 6.0f);

    std::array<float, kBufferSize> left{};
    std::array<float, kBufferSize> right{};
    std::array<float*, 2> channels{left.data(), right.data()};

    const auto start = std::chrono::steady_clock::now();
    double phase = 0.0;
    const double phaseInc = 2.0 * std::numbers::pi * 110.0 / kSampleRate; // Low A2 guitar string

    for (std::size_t b = 0; b < kNumBlocks; ++b) {
        if (b == kNumBlocks / 2) {
            // Simulate MIDI footswitch triggering gapless Scene 1 Solo switch mid-riff
            graph.requestSceneSwitch(1);
        }
        for (std::size_t i = 0; i < kBufferSize; ++i) {
            const float sample = 0.35f * static_cast<float>(std::sin(phase));
            left[i] = sample;
            right[i] = sample;
            phase += phaseInc;
        }
        graph.processBlock(channels.data(), 2, kBufferSize);
    }
    const auto end = std::chrono::steady_clock::now();
    const double elapsedMs = std::chrono::duration<double, std::milli>(end - start).count();
    const double realTimeBudgetMs = (static_cast<double>(kNumBlocks * kBufferSize) / kSampleRate) * 1000.0;
    const double cpuUsagePercent = (elapsedMs / realTimeBudgetMs) * 100.0;

    std::cout << "=== Gitarowe Cukierki DSP Core Benchmark ===\n"
              << "Sample Rate / Buffer : 48000 Hz / 64 samples (1.33 ms)\n"
              << "Active Scene         : Scene " << graph.getActiveSceneIndex() << " (Gapless Crossfade)\n"
              << "1.0s Audio Processed : " << std::fixed << std::setprecision(3) << elapsedMs << " ms\n"
              << "Real-Time CPU Load   : " << std::setprecision(2) << cpuUsagePercent << "% of single core\n";
    return 0;
}
