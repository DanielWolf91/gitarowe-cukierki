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

} // namespace

int main() {
    const bool routingOk = checkRoutingAndMonitoring();
    const bool crunchOk = checkCrunchAndInvalidSamples();
    const bool inputAndGateOk = checkInputAndGateControls();
    if (routingOk && crunchOk && inputAndGateOk) {
        std::cout << "Desktop rig routing, monitor, bypass, meters, drive, input and gate checks passed.\n";
        return EXIT_SUCCESS;
    }
    return EXIT_FAILURE;
}
