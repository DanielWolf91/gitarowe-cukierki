#include "gc/dsp/GuitarBassEffects.hpp"
#include "gc/dsp/RealTimeDefs.hpp"
#include "gc/dsp/SignalChainGraph.hpp"
#include "gc/ir/IrEngine.hpp"
#include "gc/midi/MidiEngine.hpp"
#include "gc/neural/NeuralCaptureEngine.hpp"
#include "gc/tone3000/Tone3000Client.hpp"
#include "gc/vst/ExternalVstHostNode.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

void expectTrue(bool condition, const char* expr, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << " (" << expr << ")\n";
        ++gFailures;
    }
}

void expectNear(double actual, double expected, double tolerance, const char* message) {
    if (std::abs(actual - expected) > tolerance) {
        std::cerr << "[FAIL] " << message << ": actual=" << actual
                  << ", expected=" << expected << " (+/-" << tolerance << ")\n";
        ++gFailures;
    }
}

void testDbuInputCalibration() {
    gc::dsp::InputCalibratorDbu cal;
    cal.setInterfaceMaxInputDbu(18.0f);
    cal.setModelReferenceDbu(12.0f); // +6 dB difference -> ~1.99526x
    expectNear(cal.getScaleFactor(), std::pow(10.0, 6.0 / 20.0), 1e-4,
               "dBu input calibrator +6 dB interface headroom compensation");
}

void testDiSidechainHysteresisGate() {
    gc::dsp::DiHysteresisNoiseGate gate;
    gate.setThresholds(-40.0f, 10.0f); // Open at -40 dB (0.01), close below -50 dB (~0.00316)
    gate.prepare(48000.0, 256);

    std::vector<float> audio(256, 0.2f);
    std::vector<float> quietDi(256, 0.0005f); // -66 dBFS background pickup hum
    float* chPtr = audio.data();
    gate.process(gc::dsp::AudioBlockView{&chPtr, 1, 256, quietDi.data()});
    expectTrue(!gate.isGateOpen(), "!gate.isGateOpen()", "Gate stays closed on -66 dBFS DI hum");
    expectNear(audio.back(), 0.0f, 1e-4, "Noise floor muted when gate closed");

    // Pluck transient (-20 dBFS = 0.1) opens gate
    std::vector<float> pluckDi(256, 0.1f);
    std::fill(audio.begin(), audio.end(), 0.5f);
    gate.process(gc::dsp::AudioBlockView{&chPtr, 1, 256, pluckDi.data()});
    expectTrue(gate.isGateOpen(), "gate.isGateOpen()", "Gate opens immediately on DI pluck");

    // Sustain decaying into hysteresis zone (-45 dBFS = ~0.0056, between open -40 and close -50)
    std::vector<float> sustainDi(256, 0.0056f);
    gate.process(gc::dsp::AudioBlockView{&chPtr, 1, 256, sustainDi.data()});
    expectTrue(gate.isGateOpen(), "gate.isGateOpen()",
               "Hysteresis keeps gate open during natural string decay without chatter");
}

void testGateTimingAndRange() {
    constexpr unsigned rate = 48000;
    constexpr std::size_t chunk = 256;
    gc::dsp::DiHysteresisNoiseGate gate;
    gate.setThresholds(-40.0f, 8.0f);
    gate.setTiming({0.8f, 120, 45, 18});
    gate.prepare(rate, chunk);
    std::array<float, chunk> di{}, left{}, right{};
    std::array<float*, 2> channels{left.data(), right.data()};
    std::size_t index = 0;
    auto render = [&](float level, unsigned blocks) {
        for (unsigned block = 0; block < blocks; ++block) {
            for (auto& sample : di) {
                sample = level * std::sin(2.0 * std::numbers::pi * 41.2
                                          * static_cast<double>(index++) / rate);
            }
            left.fill(1.0f);
            right.fill(0.5f);
            gate.process({channels.data(), 2, chunk, di.data()});
        }
        return left.back();
    };

    const auto floor = gc::dsp::dbToLinear(-18.0f);
    expectNear(render(0.002f, 16), floor, 1e-4, "Quiet DI keeps stereo gate at configured attenuation");
    expectNear(render(0.15f, 16), 1.0, 0.01, "Low bass notes open the gate");
    expectNear(render(0.007f, 20), 1.0, 0.01, "Hysteresis keeps a quieter note open");
    expectNear(render(0.0f, 12), 1.0, 0.01, "Hold preserves gain during short pauses");
    const auto closing = render(0.0f, 25);
    expectTrue(closing < 0.95f && closing > floor + 0.02f, "smooth release", "Gate closes gradually after hold");
    expectNear(right.back(), left.back() * 0.5f, 1e-5, "Stereo gain tracks both channels together");
    expectNear(render(0.0f, 90), floor, 0.0002, "Sustained silence reaches the configured floor");
}

void testOverdriveAdaaNumericalSafetyAndDcRejection() {
    gc::dsp::OverdriveAdaaNode drive;
    drive.prepare(48000.0, 512);
    drive.setParameters(36.0f, 120.0f, 5000.0f, 0.0f); // Extreme +36 dB high-gain boost

    std::vector<float> sig(4800, 0.0f);
    for (std::size_t i = 0; i < sig.size(); ++i) {
        sig[i] = 0.8f * std::sin(2.0f * std::numbers::pi_v<float> * 220.0f *
                                 static_cast<float>(i) / 48000.0f);
    }
    float* ptr = sig.data();
    drive.process(gc::dsp::AudioBlockView{&ptr, 1, sig.size(), nullptr});

    bool allFinite = true;
    double meanTail = 0.0;
    const std::size_t tailStart = 2400;
    for (std::size_t i = 0; i < sig.size(); ++i) {
        if (!std::isfinite(sig[i])) {
            allFinite = false;
        }
        if (i >= tailStart) {
            meanTail += sig[i];
        }
    }
    meanTail /= static_cast<double>(sig.size() - tailStart);

    expectTrue(allFinite, "allFinite", "ADAA Overdrive produces zero NaN/Inf at +36 dB drive");
    expectTrue(std::abs(meanTail) < 0.01, "abs(meanTail) < 0.01",
               "DC Blocker removes asymmetric clipping DC offset");
}

void testBassLinkwitzRileyLr4PhaseCoherence() {
    constexpr double fs = 48000.0;
    gc::dsp::BassLinkwitzRileyCrossover xover;
    xover.prepare(fs, 180.0f);

    // Test at sub-bass (55 Hz), exact crossover frequency (180 Hz), and upper harmonic (1800 Hz)
    for (double freq : {55.0, 180.0, 1800.0}) {
        xover.reset();
        double inEnergy = 0.0;
        double sumEnergy = 0.0;
        constexpr std::size_t total = 9600;
        constexpr std::size_t measureStart = 4800; // After filter transient settles

        for (std::size_t n = 0; n < total; ++n) {
            const float x = static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * static_cast<double>(n) / fs));
            float low = 0.0f, high = 0.0f;
            xover.splitSample(x, low, high);
            const float reconstructed = low + high;
            if (n >= measureStart) {
                inEnergy += static_cast<double>(x) * x;
                sumEnergy += static_cast<double>(reconstructed) * reconstructed;
            }
        }
        const double gainDb = 10.0 * std::log10(sumEnergy / inEnergy);
        expectNear(gainDb, 0.0, 0.02, "LR4 Bass Crossover unity magnitude reconstruction (0.00 dB)");
    }
}

void testGaplessSceneSwitchingZeroClick() {
    constexpr double fs = 48000.0;
    constexpr std::size_t blockSize = 64;

    class GainNode final : public gc::dsp::IAudioNode {
    public:
        explicit GainNode(float g) : gain_(g) {}
        void prepare(double, std::size_t) noexcept override {}
        void reset() noexcept override {}
        void process(gc::dsp::AudioBlockView b) noexcept override {
            for (std::size_t ch = 0; ch < b.numChannels; ++ch) {
                for (std::size_t i = 0; i < b.numSamples; ++i) {
                    b.channels[ch][i] *= gain_;
                }
            }
        }
    private:
        float gain_;
    };

    GainNode cleanGain(0.4f);
    GainNode soloGain(0.9f);

    gc::dsp::SignalChainGraph graph;
    graph.getInputCalibrator().setInterfaceMaxInputDbu(12.0f);
    graph.getInputCalibrator().setModelReferenceDbu(12.0f);
    graph.getScene(0).addNode(&cleanGain);
    graph.getScene(1).addNode(&soloGain);
    graph.prepare(fs, blockSize, 5.0f);

    std::vector<float> rendered;
    rendered.reserve(blockSize * 10);
    double phase = 0.0;
    const double inc = 2.0 * std::numbers::pi * 440.0 / fs;

    for (int block = 0; block < 10; ++block) {
        if (block == 4) {
            graph.requestSceneSwitch(1); // Trigger scene change mid-note
        }
        std::array<float, blockSize> buf{};
        for (std::size_t i = 0; i < blockSize; ++i) {
            buf[i] = static_cast<float>(std::sin(phase));
            phase += inc;
        }
        float* ptr = buf.data();
        graph.processBlock(&ptr, 1, blockSize);
        rendered.insert(rendered.end(), buf.begin(), buf.end());
    }

    // Verify no abrupt sample-to-sample step jump exceeds max natural slope of 0.9*sin(2*pi*440*t)
    float maxDelta = 0.0f;
    for (std::size_t i = 1; i < rendered.size(); ++i) {
        maxDelta = std::max(maxDelta, std::abs(rendered[i] - rendered[i - 1]));
    }
    expectTrue(maxDelta < 0.08f, "maxDelta < 0.08f",
               "Gapless scene crossfade switches without click or step discontinuity");
}

void testDualIrAutoPhaseAndFarinaSweepDeconvolution() {
    // 1. Dual IR Phase & Polarity Alignment
    std::vector<float> irA(128, 0.0f);
    std::vector<float> irB(128, 0.0f);
    for (int i = 0; i < 40; ++i) {
        const float val = std::exp(-static_cast<float>(i) * 0.12f) * std::cos(0.5f * static_cast<float>(i));
        irA[static_cast<std::size_t>(10 + i)] = val;
        irB[static_cast<std::size_t>(27 + i)] = -val; // Delayed by +17 samples and 180-deg phase inverted
    }
    const auto align = gc::ir::ZeroLatencyCabIrNode::analyzePhaseAlignment(irA, irB, 64);
    expectTrue(align.lagSamples == 17, "align.lagSamples == 17", "Detects exact 17-sample mic delay between IRs");
    expectTrue(align.polarityInverted, "align.polarityInverted", "Detects inverted 180-degree microphone polarity");

    // 2. Farina Exponential Sine Sweep Custom IR Extraction
    const auto sweep = gc::ir::FarinaIrCreator::generateExponentialSweep(24000.0, 0.25, 40.0, 10000.0);
    // Convolve sweep with known 2-tap impulse [1.0, 0, 0, 0, -0.4] + quadratic speaker distortion 0.04*x^2
    std::vector<float> recorded(sweep.forwardSweep.size() + 32, 0.0f);
    for (std::size_t n = 0; n < sweep.forwardSweep.size(); ++n) {
        const float x = sweep.forwardSweep[n];
        const float distorted = x + 0.04f * (x * x);
        recorded[n] += 1.0f * distorted;
        if (n + 4 < recorded.size()) {
            recorded[n + 4] += -0.4f * distorted;
        }
    }
    const auto extractedIr = gc::ir::FarinaIrCreator::extractLinearImpulseResponse(
        recorded, sweep.inverseFilter, 32);
    expectTrue(!extractedIr.empty(), "!extractedIr.empty()", "Farina IR deconvolution produces impulse");
    // Peak should sit right near sample 0 (normalized to ~1.0)
    float peakVal = 0.0f;
    std::size_t peakIdx = 0;
    for (std::size_t i = 0; i < extractedIr.size(); ++i) {
        if (std::abs(extractedIr[i]) > peakVal) {
            peakVal = std::abs(extractedIr[i]);
            peakIdx = i;
        }
    }
    expectTrue(peakIdx <= 1, "peakIdx <= 1", "Farina deconvolution isolates linear impulse peak at t = T");
}

void testNeuralEsrAndTone3000PkceAndTone2Vec() {
    // 1. Official IETF RFC 7636 Appendix B OAuth 2.0 PKCE S256 test vector!
    const std::string verifier = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk";
    const std::string challenge = gc::tone3000::Tone3000ApiHelper::computePkceCodeChallengeS256(verifier);
    expectTrue(challenge == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM",
               "RFC 7636 PKCE S256 vector",
               "PKCE S256 code_challenge matches official IETF RFC 7636 vector bit-for-bit");

    // 2. TONE3000 Authorize URL enforces explicit architecture=2
    const std::string authUrl = gc::tone3000::Tone3000ApiHelper::buildSelectToneAuthorizeUrl(
        "t3k_pub_demo", "http://127.0.0.1:49152/callback", challenge, "state123", "amp_amp-cab", true);
    expectTrue(authUrl.find("architecture=2") != std::string::npos,
               "architecture=2 present", "TONE3000 URL explicitly requests NAM Architecture 2");
    expectTrue(authUrl.find("calibrated=true") != std::string::npos,
               "calibrated=true present", "TONE3000 URL supports calibrated dBu filtering");

    // 3. TONE3000 ir-content-v1:<64hex> content hash format
    const std::array<std::uint8_t, 4> dummyWavData{0x01, 0x02, 0x03, 0x04};
    const std::string irHash = gc::tone3000::Tone3000ApiHelper::computeIrContentHashV1(dummyWavData);
    expectTrue(irHash.starts_with("ir-content-v1:") && irHash.size() == 14 + 64,
               "ir-content-v1:<64hex>", "TONE3000 IR content hash has valid prefix and 64-char SHA-256 hex");

    // 4. Tone2Vec 128-dim cosine similarity
    gc::tone3000::Tone2VecEmbedding embA{}, embB{};
    embA.values[0] = 0.8f; embA.values[1] = 0.6f;
    embB.values[0] = 0.8f; embB.values[1] = 0.6f;
    expectNear(embA.cosineSimilarity(embB), 1.0, 1e-6, "Tone2Vec identical tone vectors score 1.0");

    // 5. AI Tone Capture ESR metric
    std::vector<float> hw(512, 0.0f), model(512, 0.0f);
    for (std::size_t i = 0; i < 512; ++i) {
        hw[i] = std::sin(0.1f * static_cast<float>(i));
        model[i] = hw[i] * 0.98f; // 2% gain error -> ESR = 0.02^2 = 0.0004
    }
    const auto esr = gc::neural::ToneCaptureAnalyzer::evaluateCaptureEsr(hw, model);
    expectNear(esr.rawEsr, 0.0004, 1e-5, "ESR metric accurately evaluates neural capture error");
    expectTrue(esr.isStudioReferenceQuality(), "esr.isStudioReferenceQuality()",
               "Capture with 0.0004 ESR qualifies as Studio Reference");
}

void testLockFreeMidiAndAutoEngageWah() {
    gc::midi::LockFreeMidiQueue<16> queue;
    expectTrue(queue.push(gc::midi::MidiEvent{0xB0, 11, 100, 12}), "queue.push", "Pushes MIDI CC event");

    gc::midi::MidiEvent popped{};
    expectTrue(queue.pop(popped) && popped.isControlChange() && popped.data1 == 11 && popped.data2 == 100,
               "queue.pop", "Pops exact MIDI CC event lock-free");

    gc::midi::MidiParameterBinding toggleBinding{64, 0, 127, 0.0f, 1.0f, gc::midi::MidiSwitchMode::ToggleLatching, false};
    expectNear(toggleBinding.applyCcValue(127), 1.0, 1e-6, "Footswitch press 1 latches effect ON");
    expectNear(toggleBinding.applyCcValue(127), 0.0, 1e-6, "Footswitch press 2 latches effect OFF");

    gc::midi::ExpressionAutoEngage autoWah;
    autoWah.prepare(48000.0, 100.0f); // 4800 samples release hold
    expectTrue(!autoWah.update(0.01f, 64), "heel rest", "Wah stays bypassed at heel rest");
    expectTrue(autoWah.update(0.25f, 64), "pedal moved", "Wah auto-engages when pedal moves > 5%");
    expectTrue(autoWah.update(0.01f, 2000), "short heel pause", "Wah stays engaged during brief heel dip");
    expectTrue(!autoWah.update(0.01f, 3000), "full heel park", "Wah auto-bypasses after resting at heel");
}

} // namespace

int main() {
    testDbuInputCalibration();
    testDiSidechainHysteresisGate();
    testGateTimingAndRange();
    testOverdriveAdaaNumericalSafetyAndDcRejection();
    testBassLinkwitzRileyLr4PhaseCoherence();
    testGaplessSceneSwitchingZeroClick();
    testDualIrAutoPhaseAndFarinaSweepDeconvolution();
    testNeuralEsrAndTone3000PkceAndTone2Vec();
    testLockFreeMidiAndAutoEngageWah();

    if (gFailures == 0) {
        std::cout << "[PASS] All 8 Gitarowe Cukierki DSP, IR, Neural Capture, TONE3000 & MIDI test suites passed!\n";
        return EXIT_SUCCESS;
    }
    std::cerr << "[ERROR] " << gFailures << " test expectation(s) failed.\n";
    return EXIT_FAILURE;
}
