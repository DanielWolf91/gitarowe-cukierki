#include "DesktopRig.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

bool check(bool condition, const char* message) {
    if (!condition) std::cerr << message << '\n';
    return condition;
}

bool isSilent(const auto& block) {
    return std::all_of(block.begin(), block.end(), [](float sample) { return sample == 0.0f; });
}

struct AudioBuffers {
    // Deliberately larger than the DSP's scratch block, with a disabled output slot.
    std::array<float, 4097> input{}, left{}, right{};
    std::array<float*, 3> outputs{left.data(), nullptr, right.data()};

    void render(gc::desktop::DesktopRig& rig, const float* source) {
        rig.render(source, outputs.data(), outputs.size(), input.size());
    }
};

bool checkRoutingAndMonitoring() {
    gc::desktop::DesktopRig rig;
    AudioBuffers audio;
    audio.input.fill(0.25f);
    rig.setBypass(true);
    rig.prepare(48000.0);
    audio.render(rig, audio.input.data());
    bool ok = check(isSilent(audio.left) && isSilent(audio.right), "Monitoring must start muted.");
    ok &= check(rig.inputPeak() == 0.25f && rig.outputPeak() == 0.0f, "Meters should show input with monitoring off.");

    rig.setOutputDb(-6.0f);
    rig.setMonitoring(true);
    audio.render(rig, audio.input.data());
    ok &= check(audio.left == audio.right, "The selected outputs should reproduce the same mono guitar signal.");
    ok &= check(audio.left.front() < 0.01f, "Monitoring should fade in.");
    ok &= check(std::abs(audio.left.back() - 0.25f * gc::dsp::dbToLinear(-6.0f)) < 0.0001f,
                "Bypass should preserve the dry signal and respect output gain.");

    rig.setMonitoring(false);
    audio.render(rig, audio.input.data());
    ok &= check(audio.left.front() > 0.05f && audio.left.back() == 0.0f, "Turning monitoring off should fade to silence.");
    audio.render(rig, nullptr);
    ok &= check(isSilent(audio.left) && isSilent(audio.right) && rig.inputPeak() == 0.0f && rig.outputPeak() == 0.0f,
                "Missing input should clear all active outputs and meters.");

    rig.setMonitoring(true);
    rig.prepare(96000.0);
    audio.render(rig, audio.input.data());
    ok &= check(!rig.isMonitoring() && isSilent(audio.left), "Reopening an audio device should restore a muted output.");
    return ok;
}

bool checkCrunchAndInvalidSamples() {
    gc::desktop::DesktopRig rig;
    AudioBuffers audio;
    for (std::size_t i = 0; i < audio.input.size(); ++i)
        audio.input[i] = (i / 91 % 2 == 0) ? 0.15f : -0.15f;
    audio.input[256] = std::numeric_limits<float>::quiet_NaN();
    audio.input[4096] = std::numeric_limits<float>::infinity();

    rig.prepare(44100.0);
    rig.setOutputDb(0.0f);
    rig.setMonitoring(true);
    audio.render(rig, audio.input.data());
    bool ok = check(rig.outputPeak() > 0.01f && rig.outputPeak() <= 1.0f,
                    "The live preset should deliver an audible output without exceeding full scale.");
    ok &= check(std::all_of(audio.left.begin(), audio.left.end(), [](float x) { return std::isfinite(x); }),
                "Invalid input samples must not propagate into the outputs.");

    const auto crunch = audio.left;
    rig.setDriveDb(28.0f);
    audio.render(rig, audio.input.data());
    audio.render(rig, audio.input.data());
    float difference = 0.0f;
    for (std::size_t i = 1024; i < crunch.size(); ++i)
        difference = std::max(difference, std::abs(audio.left[i] - crunch[i]));
    ok &= check(difference > 0.01f, "The drive control should change the processed signal.");
    return ok;
}

bool checkInputAndGateControls() {
    gc::desktop::DesktopRig rig;
    AudioBuffers audio;
    for (std::size_t i = 0; i < audio.input.size(); ++i)
        audio.input[i] = 0.02f * std::sin(static_cast<float>(i) * 0.11f);
    rig.setOutputDb(0.0f);
    rig.setGateDb(-20.0f);
    rig.prepare(48000.0);
    rig.setMonitoring(true);
    audio.render(rig, audio.input.data());
    audio.render(rig, audio.input.data());
    bool ok = check(std::all_of(audio.left.begin(), audio.left.end(),
                                [](float sample) { return std::abs(sample) < 0.00001f; }),
                    "A closed gate should suppress a quiet instrument after the amp settles.");

    rig.setGateEnabled(false);
    audio.render(rig, audio.input.data());
    const auto untrimmed = rig.outputPeak();
    ok &= check(untrimmed > 0.001f, "Disabling the gate should let a quiet instrument through.");
    rig.setInputDb(-12.0f);
    for (int block = 0; block < 16; ++block)
        audio.render(rig, audio.input.data());
    ok &= check(rig.outputPeak() < untrimmed * 0.65f, "Input trim should attenuate the processed signal.");
    return ok;
}

bool checkDualMicMix() {
    gc::desktop::DesktopRig rig;
    AudioBuffers audio;
    for (std::size_t i = 0; i < audio.input.size(); ++i)
        audio.input[i] = 0.1f * std::sin(static_cast<float>(i) * 0.6f);
    rig.setOutputDb(0.0f);
    rig.prepare(48000.0);
    rig.setMonitoring(true);
    auto render = [&](std::size_t mic, gc::desktop::DesktopRig::MicSettings settings) {
        rig.setMic(mic, settings);
        for (int block = 0; block < 3; ++block) audio.render(rig, audio.input.data());
    };
    auto power = [](const auto& channel) {
        double sum = 0.0;
        for (std::size_t i = channel.size() / 2; i < channel.size(); ++i) sum += channel[i] * channel[i];
        return sum;
    };
    const gc::desktop::DesktopRig::MicSettings muted{0, 0, 0, 0, false, false};
    bool ok = true;
    for (std::size_t mic = 0; mic < 2; ++mic) {
        render(1 - mic, muted);
        render(mic, {0, 0, 0, 0, true, false});
        const auto centre = power(audio.left);
        render(mic, {1, 0, 0, 0, true, false});
        const auto edge = power(audio.left);
        ok &= check(centre > 0.001 && edge < centre * 0.8,
                    "Moving either solo microphone toward the speaker edge should cut high frequencies.");
        render(mic, {1, 1, 0, 0, true, false});
        ok &= check(power(audio.left) < edge * 0.75, "Moving the microphone away should attenuate it.");
        render(mic, {0, 0, 0, 1, true, false});
        ok &= check(power(audio.left) < power(audio.right) * 0.001,
                    "Hard right pan should respect the active outputs even with a gap in device channels.");
    }

    render(0, {0, 0, 0, 0, true, false});
    render(1, {0, 0, 0, 0, true, false});
    const auto both = power(audio.left);
    render(1, {0, 0, 0, 0, true, true});
    ok &= check(power(audio.left) < both * 0.8, "Inverting one microphone should change the parallel mix.");
    render(0, muted);
    render(1, muted);
    ok &= check(power(audio.left) < 1e-8 && power(audio.right) < 1e-8,
                "Muting both microphone paths should silence the wet signal.");
    return ok;
}

bool checkEditableChain() {
    using gc::desktop::StudioBlock;
    using gc::desktop::StudioChain;
    auto chain = StudioChain::defaults();
    chain.slots[0].enabled = chain.slots[1].enabled = chain.slots[2].enabled = false;
    chain.slots[3].enabled = true;
    chain.delayMs = 25;

    gc::desktop::DesktopRig rig;
    AudioBuffers audio;
    rig.setChain(chain);
    rig.setOutputDb(0.0f);
    rig.prepare(48000.0);
    rig.setMonitoring(true);
    for (int i = 0; i < 8; ++i) audio.render(rig, audio.input.data());
    audio.input[0] = 0.25f;
    audio.render(rig, audio.input.data());
    bool ok = check(std::abs(audio.left[1200]) > 0.035f, "Enabled delay should create an echo at the chosen time.");

    chain.slots[3].enabled = false;
    rig.setChain(chain);
    audio.input[0] = 0.0f;
    audio.render(rig, audio.input.data());
    audio.input[0] = 0.25f;
    audio.render(rig, audio.input.data());
    ok &= check(std::abs(audio.left[0] - 0.25f) < 0.001f && std::abs(audio.left[1200]) < 0.0001f,
                "Bypassed delay should leave the dry signal and omit the echo.");

    auto ordered = [&](bool pedalFirst) {
        auto route = StudioChain::defaults();
        route.slots[0].enabled = route.slots[1].enabled = false;
        route.slots[3] = {StudioBlock::drive, true};
        route.driveDb = 29;
        if (pedalFirst) std::swap(route.slots[2], route.slots[3]);
        gc::desktop::DesktopRig fresh;
        fresh.setChain(route);
        fresh.setOutputDb(0.0f);
        fresh.prepare(48000.0);
        fresh.setMonitoring(true);
        for (std::size_t i = 0; i < audio.input.size(); ++i)
            audio.input[i] = 0.25f * std::sin(static_cast<float>(i) * 0.41f);
        audio.render(fresh, audio.input.data());
        return audio.left;
    };
    const auto pedalFirst = ordered(true);
    const auto cabFirst = ordered(false);
    double difference = 0.0;
    for (std::size_t i = 1024; i < pedalFirst.size(); ++i)
        difference += std::abs(pedalFirst[i] - cabFirst[i]);
    ok &= check(difference > 0.25, "Changing the order of drive and cabinet should change the audio.");

    chain.slots[3] = {StudioBlock::reverb, true};
    chain.reverbPercent = 100;
    rig.setChain(chain);
    audio.input.fill(0.0f);
    for (int i = 0; i < 5; ++i) audio.render(rig, audio.input.data());
    audio.input[0] = 0.25f;
    audio.render(rig, audio.input.data());
    ok &= check(std::abs(audio.left[0]) < 0.001f && std::abs(audio.left[1425]) > 0.03f,
                "Fully wet reverb should replace the dry impulse with a tail.");
    return ok;
}

bool checkPracticeTools() {
    gc::desktop::DesktopRig rig;
    AudioBuffers audio;
    rig.prepare(48000.0);
    rig.tuner.enable(true);
    gc::desktop::TunerFrame frame;
    bool ok = true;
    for (const auto& [hz, midi] : {std::pair{82.4069, 40}, std::pair{30.8677, 23}, std::pair{445.0, 69}}) {
        rig.tuner.enable(false);
        rig.tuner.capture(nullptr, 1);
        rig.tuner.enable(true);
        std::optional<gc::desktop::TunerPitch> pitch;
        std::size_t sampleIndex = 0;
        for (int pass = 0; pass < 3 && !pitch; ++pass) {
            for (auto& sample : audio.input) {
                const double angle = 2.0 * std::numbers::pi * hz * static_cast<double>(sampleIndex++) / 48000.0;
                sample = static_cast<float>(0.12 * std::sin(angle) + 0.15 * std::sin(2.0 * angle));
            }
            audio.render(rig, audio.input.data());
            if (rig.tuner.take(frame)) pitch = gc::desktop::detectPitch(frame);
        }
        ok &= check(pitch && pitch->note == midi && std::abs(1200.0 * std::log2(pitch->frequency / hz)) < 0.5,
                    "Tuner should identify guitar E2, bass B0 and sharp A4 from muted DI.");
        ok &= check(isSilent(audio.left), "Tuner should work with monitoring off.");
    }
    // Test a quiet signal with DC offset and a second harmonic louder than the fundamental.
    for (const double sampleRate : {12000.0, 14700.0, 16000.0}) {
        frame.sampleRate = sampleRate;
        for (const double hz : {24.5, 82.4, 329.63, 1172.0}) {
            for (std::size_t i = 0; i < frame.samples.size(); ++i) {
                const double angle = 2.0 * std::numbers::pi * hz * static_cast<double>(i) / sampleRate;
                frame.samples[i] = static_cast<float>(0.01 + 0.00010 * std::sin(angle) + 0.00038 * std::sin(2.0 * angle));
            }
            const auto pitch = gc::desktop::detectPitch(frame);
            const auto accurate = pitch && std::abs(1200.0 * std::log2(pitch->frequency / hz)) < 1.0;
            if (!accurate) std::cerr << "Expected " << hz << " Hz at " << sampleRate
                                     << " Hz, got " << (pitch ? pitch->frequency : 0.0) << " Hz\n";
            ok &= check(accurate, "Tuner should identify quiet notes with strong harmonics within one cent.");
        }
    }
    std::uint32_t noise = 42;
    for (auto& sample : frame.samples) {
        noise = noise * 1664525u + 1013904223u;
        sample = static_cast<float>(static_cast<double>(noise) / 4294967296.0 - 0.5) * 0.001f;
    }
    ok &= check(!gc::desktop::detectPitch(frame), "Broadband background noise should not report a note.");
    frame.samples.fill(0.0f);
    ok &= check(!gc::desktop::detectPitch(frame), "Silence should not report a note.");
    const auto calibrated = gc::desktop::pitchForReference(432.0, 432.0);
    const auto standard = gc::desktop::pitchForReference(432.0, 440.0);
    ok &= check(calibrated.note == 69 && calibrated.cents == 0.0 && standard.cents < -30.0,
                "Changing A4 should recalibrate cents without changing the measured frequency.");

    rig.setBypass(true);
    rig.setMonitoring(true);
    rig.tuner.enable(true);
    rig.setTunerMuted(true);
    audio.input.fill(0.10f);
    audio.render(rig, audio.input.data());
    ok &= check(isSilent(audio.left) && rig.isMonitoring() && rig.inputPeak() > 0.09f,
                "Tuner mute should silence the guitar output while preserving DI and the monitor setting.");
    rig.setTunerMuted(false);
    audio.render(rig, audio.input.data());
    ok &= check(!isSilent(audio.left), "Releasing tuner mute should restore the guitar output.");
    rig.setMonitoring(false);

    rig.metronome.setBpm(120);
    rig.metronome.setEnabled(true);
    std::array<float, 24004> clicks{};
    float* channel = clicks.data();
    rig.render(nullptr, &channel, 1, clicks.size());
    ok &= check(std::abs(clicks[1]) > 0.01f
                    && std::any_of(clicks.begin() + 24000, clicks.end(), [](float x) { return std::abs(x) > 0.01f; })
                    && clicks[10000] == 0.0f && rig.metronome.beat() == 2,
                "120 BPM should produce clicks half a second apart without a guitar input.");
    rig.metronome.setEnabled(false);
    rig.render(nullptr, &channel, 1, clicks.size());
    ok &= check(isSilent(clicks), "Stopping the metronome should silence its output.");
    rig.metronome.setBpm(150);
    rig.metronome.setEnabled(true);
    rig.render(nullptr, &channel, 1, clicks.size());
    ok &= check(std::any_of(clicks.begin() + 19200, clicks.begin() + 19204,
                            [](float x) { return std::abs(x) > 0.01f; })
                    && clicks[24000] == 0.0f, "Changing BPM should change the audio clock.");
    return ok;
}

bool checkEffectVoicings() {
    using gc::desktop::StudioBlock;
    using gc::desktop::StudioChain;
    using gc::desktop::StudioDelay;
    using gc::desktop::StudioReverb;
    using gc::desktop::StudioTimeEffects;
    using Stereo = std::array<std::vector<float>, 2>;
    auto chain = StudioChain::defaults();
    chain.slots[3].enabled = true;
    chain.delayMs = 25;
    chain.delayFeedback = 53;
    chain.delayEcho = 70;
    StudioTimeEffects effects;
    auto impulse = [&](const StudioChain& settings, bool delay) {
        Stereo response{std::vector<float>(48000), std::vector<float>(48000)};
        effects.prepare(48000);
        effects.setTargets(settings);
        auto process = [&] {
            if (delay) effects.processDelay(response[0].data(), response[1].data(), response[0].size());
            else effects.processReverb(response[0].data(), response[1].data(), response[0].size());
        };
        process(); // Settle the parameter smoothers before measuring the impulse.
        response[0][0] = response[1][0] = 1.0f;
        process();
        return response;
    };
    const auto digital = impulse(chain, true);
    chain.delayMode = StudioDelay::tape;
    const auto tape = impulse(chain, true);
    chain.delayMode = StudioDelay::pingPong;
    const auto pingPong = impulse(chain, true);
    const auto peak = [](const auto& channel, std::size_t first, std::size_t last) {
        float result = 0;
        for (auto i = first; i < last; ++i) result = std::max(result, std::abs(channel[i]));
        return result;
    };
    const auto packed = StudioChain::unpack(chain.pack());
    bool ok = check(packed.delayMode == StudioDelay::pingPong && packed.delayMs == 25 &&
                    packed.delayFeedback == 53 && packed.delayEcho == 70,
                    "Packed route preserves delay type, feedback and echo level.");
    const auto echoArea = [](const auto& channel, std::size_t sample) {
        float result = 0.0f;
        for (auto i = sample - 2; i <= sample + 2; ++i) result += channel[i];
        return result;
    };
    ok &= check(std::abs(echoArea(digital[0], 1200) - 0.70f) < 0.01f
                    && std::abs(echoArea(digital[0], 2400) - 0.70f * 0.53f) < 0.01f
                    && std::abs(digital[1][1200] - digital[0][1200]) < 0.0001f,
                "Digital delay preserves the impulse, echo level, feedback and stereo placement.");
    ok &= check(peak(tape[0], 1090, 1310) > 0.04f && peak(tape[0], 1090, 1310) < 0.5f,
                "Tape delay should spread and soften the echo.");
    ok &= check(pingPong[0][1200] > 0.6f && std::abs(pingPong[1][1200]) < 0.001f
                    && pingPong[1][2400] > 0.3f && std::abs(pingPong[0][2400]) < 0.001f,
                "Ping-Pong should produce alternating left and right repeats.");

    chain.slots[3] = {StudioBlock::reverb, true};
    chain.reverbPercent = 100;
    const auto room = impulse(chain, false);
    chain.reverbMode = StudioReverb::plate;
    const auto plate = impulse(chain, false);
    chain.reverbMode = StudioReverb::hall;
    const auto hall = impulse(chain, false);
    ok &= check(StudioChain::unpack(chain.pack()).reverbMode == StudioReverb::hall,
                "Packed route preserves reverb type.");
    ok &= check(room[0][1425] > 0.20f && peak(plate[0], 1250, 1425) > 0.05f
                    && peak(hall[0], 0, 3200) < 0.001f && peak(hall[0], 3200, 5800) > 0.03f,
                "Room, Plate and Hall should have distinct onset and diffusion.");
    for (const auto* response : {&digital, &tape, &pingPong, &room, &plate, &hall})
        for (const auto& channel : *response)
            ok &= check(std::all_of(channel.begin(), channel.end(), [](float x) {
                return std::isfinite(x) && std::abs(x) < 2.0f;
            }), "All delay and reverb modes should produce finite, bounded outputs.");
    return ok;
}

} // namespace

int main() {
    const bool routingOk = checkRoutingAndMonitoring();
    const bool crunchOk = checkCrunchAndInvalidSamples();
    const bool inputAndGateOk = checkInputAndGateControls();
    const bool dualMicOk = checkDualMicMix();
    const bool chainOk = checkEditableChain();
    const bool practiceOk = checkPracticeTools();
    const bool voicingsOk = checkEffectVoicings();
    if (routingOk && crunchOk && inputAndGateOk && dualMicOk && chainOk && practiceOk && voicingsOk) {
        std::cout << "Desktop rig, time effects, tuner and metronome checks passed.\n";
        return EXIT_SUCCESS;
    }
    return EXIT_FAILURE;
}
