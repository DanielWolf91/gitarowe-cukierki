#include "DesktopRig.hpp"
#include "DeviceSettings.hpp"

#include <BinaryData.h>

namespace gc::desktop {
namespace {

const juce::Colour background{0xff111011};
const juce::Colour panel{0xff211d1c};
const juce::Colour border{0xff403631};
const juce::Colour ink{0xfff6eee7};
const juce::Colour subdued{0xffbeaea4};
const juce::Colour brass{0xffe6b07f};

class DeviceCallback final : public juce::AudioIODeviceCallback {
public:
    DesktopRig rig;

    void audioDeviceAboutToStart(juce::AudioIODevice* device) override {
        rig.prepare(device->getCurrentSampleRate());
        failed_.store(false, std::memory_order_relaxed);
    }

    void audioDeviceStopped() override { rig.stop(); }

    void audioDeviceError(const juce::String&) override {
        failed_.store(true, std::memory_order_relaxed);
        rig.stop();
    }

    bool hasFailed() const noexcept { return failed_.load(std::memory_order_relaxed); }

    void audioDeviceIOCallbackWithContext(const float* const* inputs, int inputChannels,
                                         float* const* outputs, int outputChannels, int samples,
                                         const juce::AudioIODeviceCallbackContext&) override {
        const float* instrument = nullptr;
        // Some backends preserve null slots for channels disabled in the selector.
        for (int channel = 0; channel < inputChannels && instrument == nullptr; ++channel)
            instrument = inputs[channel];
        rig.render(instrument, outputs, static_cast<std::size_t>(outputChannels), static_cast<std::size_t>(samples));
    }

private:
    std::atomic<bool> failed_{false};
};

class LevelMeter final : public juce::Component {
public:
    explicit LevelMeter(juce::String label) : label_(std::move(label)) {}

    void update(float peak) {
        const auto db = juce::Decibels::gainToDecibels(peak, -60.0f);
        if (std::abs(db_ - db) >= 0.1f || (db == -60.0f && db_ != db)) {
            db_ = db;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        auto bounds = getLocalBounds();
        auto top = bounds.removeFromTop(20);
        g.setColour(subdued);
        g.setFont(juce::FontOptions{13.0f});
        g.drawText(label_, top, juce::Justification::centredLeft);
        const auto reading = db_ <= -60.0f ? juce::String{u8"—"} : juce::String(db_, 1) + " dBFS";
        g.drawText(reading, top, juce::Justification::centredRight);
        bounds.removeFromTop(6);
        const auto track = bounds.removeFromTop(8).toFloat();
        g.setColour(border);
        g.fillRoundedRectangle(track, 4.0f);
        const auto width = track.getWidth() * (db_ + 60.0f) / 60.0f;
        if (width > 0.0f) {
            g.setColour(db_ > -1.0f ? juce::Colour{0xffee7866} : brass);
            g.fillRoundedRectangle(track.withWidth(width), 4.0f);
        }
    }

private:
    juce::String label_;
    float db_{-60.0f};
};

class DesktopPanel final : public juce::Component, private juce::Timer {
public:
    explicit DesktopPanel(juce::PropertiesFile& properties)
        : properties_(properties),
          settings_(devices_),
          ampArt_(juce::ImageFileFormat::loadFrom(DesktopArt::gc_amp_head_jpg, DesktopArt::gc_amp_head_jpgSize)) {
        theme_.setColour(juce::ResizableWindow::backgroundColourId, background);
        theme_.setColour(juce::Label::textColourId, ink);
        theme_.setColour(juce::Slider::rotarySliderFillColourId, brass);
        theme_.setColour(juce::Slider::rotarySliderOutlineColourId, border);
        theme_.setColour(juce::Slider::thumbColourId, ink);
        theme_.setColour(juce::Slider::textBoxTextColourId, ink);
        theme_.setColour(juce::Slider::textBoxBackgroundColourId, background);
        theme_.setColour(juce::Slider::textBoxOutlineColourId, border);
        theme_.setColour(juce::ComboBox::backgroundColourId, panel);
        theme_.setColour(juce::ToggleButton::textColourId, ink);
        setLookAndFeel(&theme_);

        addAndMakeVisible(title_);
        title_.setText("Gitarowe Cukierki", juce::dontSendNotification);
        title_.setFont(juce::FontOptions{31.0f, juce::Font::bold});
        addAndMakeVisible(audioButton_);
        styleButton(audioButton_);
        audioButton_.onClick = [this] {
            showSettings(!showingSettings_);
            if (showingSettings_ && !initialised_) openAudio();
        };

        addAndMakeVisible(presetTitle_);
        presetTitle_.setText("Studio Crunch", juce::dontSendNotification);
        presetTitle_.setFont(juce::FontOptions{25.0f, juce::Font::bold});
        addAndMakeVisible(chain_);
        chain_.setText(u8"Bramka  ›  Overdrive  ›  Kolumna 2×12", juce::dontSendNotification);
        chain_.setColour(juce::Label::textColourId, subdued);

        configureKnob(drive_, driveLabel_, "Drive", 0.0, 30.0, DesktopRig::defaultDriveDb);
        configureKnob(output_, outputLabel_, u8"Wyjście", -60.0, 0.0, DesktopRig::defaultOutputDb);
        drive_.onValueChange = [this] { callback_.rig.setDriveDb(static_cast<float>(drive_.getValue())); };
        output_.onValueChange = [this] { callback_.rig.setOutputDb(static_cast<float>(output_.getValue())); };

        addAndMakeVisible(bypass_);
        bypass_.setClickingTogglesState(true);
        styleButton(bypass_);
        bypass_.onClick = [this] { callback_.rig.setBypass(bypass_.getToggleState()); };

        addAndMakeVisible(monitor_);
        styleButton(monitor_);
        monitor_.setEnabled(false);
        monitor_.onClick = [this] {
            callback_.rig.setMonitoring(!callback_.rig.isMonitoring());
            refreshStatus();
        };

        addAndMakeVisible(inputMeter_);
        addAndMakeVisible(outputMeter_);
        addAndMakeVisible(status_);
        status_.setColour(juce::Label::textColourId, subdued);
        status_.setFont(juce::FontOptions{13.0f});
        status_.setMinimumHorizontalScale(0.75f);
        addAndMakeVisible(format_);
        format_.setColour(juce::Label::textColourId, subdued);
        format_.setFont(juce::FontOptions{13.0f});

        addChildComponent(settings_);

        setSize(980, 600);
        startTimerHz(30);
    }

    ~DesktopPanel() override {
        stopTimer();
        if (const auto config = devices_.createStateXml())
            properties_.setValue("audioDevice", config.get());
        devices_.removeAudioCallback(&callback_);
        setLookAndFeel(nullptr);
    }

    void openAudio() {
        if (initialised_) return;
        initialised_ = true;
        auto savedDevice = properties_.getXmlValue("audioDevice");
        openError_ = devices_.initialise(1, 2, savedDevice.get(), true);
        if (openError_.isNotEmpty() && savedDevice != nullptr)
            openError_ = devices_.initialiseWithDefaultDevices(1, 2);
        devices_.addAudioCallback(&callback_);
        if (showingSettings_) {
            settings_.setEnabled(true);
            settings_.refresh(true);
        }
        refreshStatus();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(background);
        g.setColour(border);
        g.drawHorizontalLine(76, 24.0f, static_cast<float>(getWidth() - 24));
        if (showingSettings_) return;

        g.setColour(panel);
        g.fillRoundedRectangle(controlsBounds_.toFloat(), 18.0f);
        g.setColour(border);
        g.drawRoundedRectangle(controlsBounds_.toFloat().reduced(0.5f), 18.0f, 1.0f);

        juce::Path frame;
        frame.addRoundedRectangle(artBounds_.toFloat(), 18.0f);
        g.saveState();
        g.reduceClipRegion(frame);
        g.setColour(panel);
        g.fillRect(artBounds_);
        if (ampArt_.isValid())
            g.drawImage(ampArt_, artBounds_.toFloat(), juce::RectanglePlacement::fillDestination);
        g.restoreState();
        g.setColour(border);
        g.strokePath(frame, juce::PathStrokeType{1.0f});
    }

    void resized() override {
        auto layout = getLocalBounds().reduced(24, 16);
        auto header = layout.removeFromTop(46);
        audioButton_.setBounds(header.removeFromRight(158).reduced(0, 5));
        title_.setBounds(header);
        layout.removeFromTop(32);
        auto footer = layout.removeFromBottom(40);
        format_.setBounds(footer.removeFromBottom(20));
        status_.setBounds(footer);
        layout.removeFromBottom(14);

        if (showingSettings_) {
            settings_.setBounds(layout);
            return;
        }

        auto meters = layout.removeFromBottom(54);
        inputMeter_.setBounds(meters.removeFromLeft((meters.getWidth() - 26) / 2));
        meters.removeFromLeft(26);
        outputMeter_.setBounds(meters);
        layout.removeFromBottom(10);
        controlsBounds_ = layout.removeFromRight(std::clamp(layout.getWidth() * 42 / 100, 300, 410));
        layout.removeFromRight(16);
        artBounds_ = layout;

        auto controls = controlsBounds_.reduced(22, 18);
        presetTitle_.setBounds(controls.removeFromTop(33));
        chain_.setBounds(controls.removeFromTop(26));
        controls.removeFromTop(14);
        monitor_.setBounds(controls.removeFromBottom(40));
        controls.removeFromBottom(8);
        bypass_.setBounds(controls.removeFromBottom(34));
        auto driveArea = controls.removeFromLeft(controls.getWidth() / 2).reduced(6, 0);
        auto outputArea = controls.reduced(6, 0);
        driveLabel_.setBounds(driveArea.removeFromTop(21));
        outputLabel_.setBounds(outputArea.removeFromTop(21));
        drive_.setBounds(driveArea);
        output_.setBounds(outputArea);
    }

private:
    static void styleButton(juce::TextButton& button) {
        button.setColour(juce::TextButton::buttonColourId, border);
        button.setColour(juce::TextButton::buttonOnColourId, brass);
        button.setColour(juce::TextButton::textColourOffId, ink);
        button.setColour(juce::TextButton::textColourOnId, background);
    }

    void configureKnob(juce::Slider& knob, juce::Label& label, const juce::String& name,
                       double minimum, double maximum, double initial) {
        knob.setName(name);
        knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 82, 22);
        knob.setRange(minimum, maximum, 0.1);
        knob.setTextValueSuffix(" dB");
        knob.setValue(initial, juce::dontSendNotification);
        knob.setDoubleClickReturnValue(true, initial);
        addAndMakeVisible(knob);
        label.setText(name, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, subdued);
        addAndMakeVisible(label);
    }

    void showSettings(bool visible) {
        showingSettings_ = visible;
        if (visible) {
            callback_.rig.setMonitoring(false);
            if (initialised_) settings_.refresh(true);
        }
        audioButton_.setButtonText(visible ? u8"Wróć do presetu" : u8"Ustawienia audio");
        settings_.setVisible(visible);
        settings_.setEnabled(initialised_);
        for (auto* control : std::array<juce::Component*, 10>{
                 &presetTitle_, &chain_, &drive_, &driveLabel_, &output_, &outputLabel_,
                 &bypass_, &monitor_, &inputMeter_, &outputMeter_})
            control->setVisible(!visible);
        resized();
        repaint();
    }

    void refreshStatus() {
        auto* device = devices_.getCurrentAudioDevice();
        const auto ready = device != nullptr && device->isPlaying() && !callback_.hasFailed()
            && !device->getActiveInputChannels().isZero() && !device->getActiveOutputChannels().isZero();
        const auto monitoring = ready && callback_.rig.isMonitoring();
        monitor_.setEnabled(ready);
        monitor_.setToggleState(monitoring, juce::dontSendNotification);
        monitor_.setButtonText(monitoring ? u8"Wyłącz odsłuch" : u8"Włącz odsłuch");

        if (ready) {
            openError_.clear();
            const juce::String monitorStatus = monitoring ? u8"  ·  Odsłuch włączony" : u8"  ·  Odsłuch wyciszony";
            status_.setText(device->getName() + monitorStatus, juce::dontSendNotification);
            const auto rate = device->getCurrentSampleRate();
            const auto frames = device->getCurrentBufferSizeSamples();
            auto format = juce::String(rate, 0) + juce::String{u8" Hz  ·  "} + juce::String(frames)
                + juce::String{u8" próbek  ·  Bufor "} + juce::String(1000.0 * frames / rate, 2) + " ms";
            const auto reportedLatency = device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();
            if (reportedLatency > 0)
                format += juce::String{u8"  ·  Sterownik I/O "} + juce::String(1000.0 * reportedLatency / rate, 2) + " ms";
            format_.setText(format, juce::dontSendNotification);
        } else {
            auto message = initialised_ ? juce::String{u8"Wybierz wejście i wyjście w ustawieniach audio."}
                                        : juce::String{u8"Otwórz ustawienia audio, aby wybrać interfejs."};
            if (callback_.hasFailed())
                message = u8"Urządzenie audio przestało odpowiadać. Otwórz ustawienia audio.";
            status_.setText(message, juce::dontSendNotification);
            format_.setText(openError_, juce::dontSendNotification);
        }
    }

    void timerCallback() override {
        inputMeter_.update(callback_.rig.inputPeak());
        outputMeter_.update(callback_.rig.outputPeak());
        refreshStatus();
    }

    juce::PropertiesFile& properties_;
    juce::LookAndFeel_V4 theme_;
    DeviceCallback callback_;
    juce::AudioDeviceManager devices_;
    DeviceSettings settings_;
    juce::Image ampArt_;
    juce::Label title_, presetTitle_, chain_, driveLabel_, outputLabel_, status_, format_;
    juce::TextButton audioButton_{"Ustawienia audio"}, bypass_{"Bypass toru"}, monitor_{u8"Włącz odsłuch"};
    juce::Slider drive_, output_;
    LevelMeter inputMeter_{u8"Wejście DI"}, outputMeter_{u8"Wyjście"};
    juce::Rectangle<int> artBounds_, controlsBounds_;
    juce::String openError_;
    bool showingSettings_{false};
    bool initialised_{false};
};

class DesktopWindow final : public juce::DocumentWindow {
public:
    explicit DesktopWindow(juce::PropertiesFile& properties)
        : juce::DocumentWindow("Gitarowe Cukierki", background, allButtons, false) {
        setUsingNativeTitleBar(true);
        auto* panel = new DesktopPanel(properties);
        setContentOwned(panel, true);
        setResizable(true, false);
        setResizeLimits(720, 550, 1700, 1100);
        centreWithSize(getWidth(), getHeight());
        addToDesktop();
       #if JUCE_WINDOWS
        // This interface does not require hardware acceleration.
        if (auto* peer = getPeer()) {
            const auto software = peer->getAvailableRenderingEngines().indexOf("Software Renderer");
            if (software >= 0) peer->setCurrentRenderingEngine(software);
        }
       #endif
        setVisible(true);

       #if ! JUCE_WINDOWS
        panel->openAudio();
       #endif
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class DesktopApplication final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "Gitarowe Cukierki"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String&) override {
        juce::PropertiesFile::Options options;
        options.applicationName = "Gitarowe Cukierki";
        options.filenameSuffix = "settings";
        options.osxLibrarySubFolder = "Application Support";
        properties_.setStorageParameters(options);
        window_ = std::make_unique<DesktopWindow>(*properties_.getUserSettings());
    }

    void shutdown() override {
        window_.reset();
        properties_.closeFiles();
    }

    void systemRequestedQuit() override { quit(); }

private:
    juce::ApplicationProperties properties_;
    std::unique_ptr<DesktopWindow> window_;
};

} // namespace
} // namespace gc::desktop

START_JUCE_APPLICATION(gc::desktop::DesktopApplication)
