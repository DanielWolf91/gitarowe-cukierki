#include "DesktopRig.hpp"
#include "DeviceSettings.hpp"

#include <BinaryData.h>
#if JUCE_WINDOWS
#include "StudioView.hpp"
#include "StudioPresets.hpp"
#include "Tone3000Access.hpp"
#endif

namespace gc::desktop {
namespace {

const juce::Colour background{0xff0b0c0e};
const juce::Colour panel{0xff17181b};
const juce::Colour border{0xff3a3b3e};
const juce::Colour ink{0xfff6eee7};
const juce::Colour subdued{0xffa4a5aa};
const juce::Colour brass{0xffe8b37c};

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
          ampArt_(juce::ImageFileFormat::loadFrom(DesktopArt::gc_amp_head_jpg, DesktopArt::gc_amp_head_jpgSize)),
          cabArt_(juce::ImageFileFormat::loadFrom(DesktopArt::gc_speaker_cab_jpg, DesktopArt::gc_speaker_cab_jpgSize)) {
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
        title_.setText("GITAROWE  CUKIERKI", juce::dontSendNotification);
        title_.setFont(juce::FontOptions{16.0f, juce::Font::bold});
        addAndMakeVisible(audioButton_);
        styleButton(audioButton_);
        audioButton_.onClick = [this] {
            showSettings(!showingSettings_);
            if (showingSettings_ && !initialised_) openAudio();
        };

        addAndMakeVisible(presetTitle_);
        presetTitle_.setText("Studio Crunch  ▾", juce::dontSendNotification);
        presetTitle_.setFont(juce::FontOptions{19.0f, juce::Font::bold});
        presetTitle_.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(chain_);
        chain_.setText(u8"BRAMKA   ›   OVERDRIVE   ›   KOLUMNA 2×12", juce::dontSendNotification);
        chain_.setColour(juce::Label::textColourId, subdued);
        chain_.setJustificationType(juce::Justification::centred);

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
        settings_.onClose = [this] { showSettings(false); };

#if JUCE_WINDOWS
        tunerReference_ = std::clamp(properties_.getDoubleValue("tunerReference", 440.0), 400.0, 480.0);
        tunerMute_ = properties_.getBoolValue("tunerMute", true);
        if (StudioView::isSupported()) {
            studio_ = std::make_unique<StudioView>([this](const juce::var& message) {
                handleStudioCommand(message);
            });
            addAndMakeVisible(*studio_);
            setRigControlsVisible(false);
            studio_->load();
        }
#endif
        setSize(1280, 820);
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
            settings_.reportError(openError_);
            settings_.grabKeyboardFocus();
        }
        refreshStatus();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(background);
        g.setColour(juce::Colour{0xff15161a});
        g.fillRect(0, 0, getWidth(), 50);
        g.setColour(border);
        g.drawHorizontalLine(50, 0.0f, static_cast<float>(getWidth()));
        if (showingSettings_) return;

        g.setColour(border);
        g.drawHorizontalLine(177, 0.0f, static_cast<float>(getWidth()));
        g.drawHorizontalLine(getHeight() - 114, 0.0f, static_cast<float>(getWidth()));

        g.setFont(juce::FontOptions{13.0f, juce::Font::bold});
        g.setColour(subdued);
        g.drawFittedText("KOSTKI     WZMACNIACZ     KOLUMNA / IR     EQ     FX", navBounds_,
                         juce::Justification::centred, 1);
        g.setColour(brass);
        g.fillRoundedRectangle(static_cast<float>(navBounds_.getCentreX() - 27), 43.0f, 54.0f, 3.0f, 1.5f);

        auto drawCard = [&g](juce::Rectangle<int> area) {
            g.setColour(panel);
            g.fillRoundedRectangle(area.toFloat(), 12.0f);
            g.setColour(border);
            g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 12.0f, 1.0f);
        };
        drawCard(leftCard_);
        drawCard(rightCard_);
        g.setColour(ink);
        g.setFont(juce::FontOptions{17.0f, juce::Font::bold});
        g.drawText("MIC A", leftCard_.reduced(16).removeFromTop(34), juce::Justification::centredLeft);
        g.drawText("MIC B", rightCard_.reduced(16).removeFromTop(34), juce::Justification::centredLeft);
        g.setColour(subdued);
        g.setFont(juce::FontOptions{13.0f});
        g.drawFittedText("Dynamic 57", leftCard_.reduced(16).translated(0, 42).removeFromTop(28),
                         juce::Justification::centredLeft, 1);
        g.drawFittedText("Condenser 414", rightCard_.reduced(16).translated(0, 42).removeFromTop(28),
                         juce::Justification::centredLeft, 1);
        auto drawPreviewControls = [&g](juce::Rectangle<int> card) {
            const auto inner = card.reduced(15).withTrimmedTop(88).withTrimmedBottom(76);
            const auto columns = 2;
            const auto rowHeight = std::min(130, inner.getHeight() / 2);
            const auto labels = std::array<juce::String, 4>{"POSITION", "DISTANCE", "MIC LEVEL", "PAN"};
            for (int i = 0; i < 4; ++i) {
                const auto x = inner.getX() + (i % columns) * inner.getWidth() / columns;
                const auto y = inner.getY() + (i / columns) * rowHeight;
                const auto cx = static_cast<float>(x + inner.getWidth() / 4);
                const auto cy = static_cast<float>(y + 34);
                g.setColour(juce::Colour{0xff27282b});
                g.fillEllipse(cx - 24.0f, cy - 24.0f, 48.0f, 48.0f);
                g.setColour(border);
                g.drawEllipse(cx - 24.0f, cy - 24.0f, 48.0f, 48.0f, 2.0f);
                g.setColour(brass);
                g.drawLine(cx, cy - 17.0f, cx + 7.0f, cy - 10.0f, 2.0f);
                g.setColour(subdued);
                g.setFont(juce::FontOptions{10.0f, juce::Font::bold});
                g.drawFittedText(labels[static_cast<std::size_t>(i)],
                                 {x, y + 67, inner.getWidth() / columns, 24},
                                 juce::Justification::centred, 1);
            }
        };
        drawPreviewControls(leftCard_);
        drawPreviewControls(rightCard_);
        g.setColour(brass);
        g.drawFittedText("USTAWIENIA IR W PRZYGOTOWANIU", leftCard_.reduced(16).removeFromBottom(42),
                         juce::Justification::centred, 2);
        g.drawFittedText("DUAL IR W PRZYGOTOWANIU", rightCard_.reduced(16).removeFromBottom(42),
                         juce::Justification::centred, 2);

        auto drawArt = [&g, &drawCard](juce::Rectangle<int> bounds, const juce::Image& art) {
            drawCard(bounds);
            juce::Path clip;
            clip.addRoundedRectangle(bounds.toFloat().reduced(1.0f), 11.0f);
            g.saveState();
            g.reduceClipRegion(clip);
            if (art.isValid())
                g.drawImage(art, bounds.toFloat(), juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
            g.restoreState();
        };
        drawArt(ampBounds_, ampArt_);
        drawArt(cabBounds_, cabArt_);
        g.setColour(subdued);
        g.setFont(juce::FontOptions{12.0f});
        g.drawText(u8"2×12  ·  ORZECH", selectorBounds_, juce::Justification::centred);
    }

    void resized() override {
        if (showingSettings_) {
            settings_.setBounds(getLocalBounds().withSizeKeepingCentre(630, 640));
            return;
        }
#if JUCE_WINDOWS
        if (studio_ != nullptr) {
            studio_->setBounds(getLocalBounds());
            return;
        }
#endif
        auto layout = getLocalBounds().reduced(20, 0);
        auto header = layout.removeFromTop(50);
        title_.setBounds(header.removeFromRight(185));
        navBounds_ = header.withTrimmedLeft(185).withTrimmedRight(20);
        auto strip = layout.removeFromTop(126);
        audioButton_.setBounds(strip.removeFromRight(168).reduced(4, 43));
        auto outputArea = strip.removeFromRight(160);
        auto driveArea = strip.removeFromLeft(160);
        auto presetArea = strip.reduced(10, 10);
        presetTitle_.setBounds(presetArea.removeFromTop(44));
        chain_.setBounds(presetArea.removeFromTop(26));
        driveLabel_.setBounds(driveArea.removeFromTop(22));
        outputLabel_.setBounds(outputArea.removeFromTop(22));
        drive_.setBounds(driveArea.reduced(12, 0));
        output_.setBounds(outputArea.reduced(12, 0));

        auto footer = layout.removeFromBottom(114);
        auto meters = footer.removeFromTop(48);
        inputMeter_.setBounds(meters.removeFromLeft((meters.getWidth() - 20) / 2));
        meters.removeFromLeft(20);
        outputMeter_.setBounds(meters);
        bypass_.setBounds(footer.removeFromLeft(180).reduced(5, 15));
        monitor_.setBounds(footer.removeFromLeft(180).reduced(5, 15));
        status_.setBounds(footer.removeFromTop(32));
        format_.setBounds(footer);

        auto stage = layout.reduced(0, 12);
        const auto sideWidth = std::clamp(stage.getWidth() / 6, 155, 215);
        leftCard_ = stage.removeFromLeft(sideWidth);
        rightCard_ = stage.removeFromRight(sideWidth);
        stage.reduce(18, 0);
        selectorBounds_ = stage.removeFromBottom(24);
        const auto ampHeight = std::min(stage.getHeight() * 38 / 100, stage.getWidth() * 9 / 16);
        ampBounds_ = stage.removeFromTop(ampHeight);
        stage.removeFromTop(10);
        cabBounds_ = stage;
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
        if (visible && initialised_) settings_.refresh(true);
        audioButton_.setButtonText(visible ? u8"Wróć do presetu" : u8"Ustawienia audio");
        settings_.setVisible(visible);
        settings_.setEnabled(initialised_);
        setRigControlsVisible(!visible);
        for (auto* control : { static_cast<juce::Component*>(&audioButton_),
                              static_cast<juce::Component*>(&title_),
                              static_cast<juce::Component*>(&status_),
                              static_cast<juce::Component*>(&format_) })
            control->setVisible(!visible);
#if JUCE_WINDOWS
        if (studio_ != nullptr) {
            studio_->setVisible(!visible);
            tone3000_.requestUpdate();
            setRigControlsVisible(false);
            for (auto* control : { static_cast<juce::Component*>(&audioButton_),
                                  static_cast<juce::Component*>(&title_),
                                  static_cast<juce::Component*>(&status_),
                                  static_cast<juce::Component*>(&format_) })
                control->setVisible(false);
        }
#endif
        resized();
        if (visible && initialised_) settings_.grabKeyboardFocus();
        repaint();
    }

    void setRigControlsVisible(bool visible) {
        for (auto* control : std::array<juce::Component*, 10>{
                 &presetTitle_, &chain_, &drive_, &driveLabel_, &output_, &outputLabel_,
                 &bypass_, &monitor_, &inputMeter_, &outputMeter_})
            control->setVisible(visible);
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
#if JUCE_WINDOWS
        if (studio_ != nullptr && studioReady_ && !showingSettings_) {
            auto state = std::make_unique<juce::DynamicObject>();
            state->setProperty("ready", ready && ampPlaying_ && !localLoading_);
            state->setProperty("monitoring", monitoring);
            state->setProperty("inputPeak", callback_.rig.inputPeak());
            state->setProperty("outputPeak", callback_.rig.outputPeak());
            state->setProperty("gateGain", callback_.rig.gateGain());
            const auto runningDevice = device && device->isPlaying() && !callback_.hasFailed();
            const auto tunerReady = runningDevice && !device->getActiveInputChannels().isZero();
            state->setProperty("tunerReady", tunerReady);
            state->setProperty("tunerReference", tunerReference_);
            state->setProperty("tunerMute", tunerMute_);
            if (tunerReady && tunerPitch_) {
                state->setProperty("tunerHz", tunerPitch_->frequency);
                state->setProperty("tunerCents", tunerPitch_->cents);
                state->setProperty("tunerNote", tunerPitch_->note);
            }
            state->setProperty("metroOn", callback_.rig.metronome.isEnabled());
            state->setProperty("metroBeat", callback_.rig.metronome.beat());
            const auto audioStatus = !ready ? status_.getText()
                : monitoring && callback_.rig.inputPeak() < 0.000032f
                    ? juce::String{u8"Nie wykryto sygnału DI · sprawdź kanał wejściowy"}
                    : presetPending_.isObject()
                        ? juce::String{u8"Studio Crunch · zapisany NAM czeka na zgodną częstotliwość"}
                        : format_.getText();
            state->setProperty("status", audioStatus);
            studio_->emitEventIfBrowserIsVisible("studioState", juce::var(state.release()));
        }
#endif
    }

#if JUCE_WINDOWS
    void handleStudioCommand(const juce::var& message) {
        const auto command = message.getProperty("command", {}).toString();
        const auto value = message.getProperty("value", {});
        if (command == "chain") {
            if (const auto chain = parseStudioChain(value)) callback_.rig.setChain(*chain);
        } else if (command == "gateResponse" && value.isObject()) {
            const auto read = [&value](const char* key, double fallback, double min, double max) {
                const auto raw = value.getProperty(key, fallback);
                const auto number = (raw.isInt() || raw.isDouble()) ? static_cast<double>(raw) : fallback;
                return std::isfinite(number) ? std::clamp(number, min, max) : fallback;
            };
            const auto rounded = [](double number) { return static_cast<unsigned>(std::lround(number)); };
            callback_.rig.setGateResponse({rounded(read("attack", 0.8, 0.1, 20.0) * 10.0),
                                            rounded(read("hold", 30, 0, 300)),
                                            rounded(read("release", 70, 5, 500)),
                                            rounded(read("range", 90, 0, 100)),
                                            rounded(read("hysteresis", 8, 1, 18))});
        } else if (command == "presetSave" && value.isObject()) {
            savePreset(value);
        } else if (command == "presetLoad" && value.isString()) {
            loadPreset(value.toString());
        } else if (command == "toneConnect" && value.isString()) {
            toneResumePending_ = false;
            tone3000_.connect(value.toString());
            if (const auto key = tone3000_.publicClientId(); key.isNotEmpty()) {
                properties_.setValue("tone3000ClientId", key);
                properties_.saveIfNeeded();
            }
        } else if (command == "toneDisconnect") {
            toneResumePending_ = false;
            tone3000_.disconnect();
        } else if (command == "toneActivate" && tone3000_.hasUserCode()) {
            tone3000_.activationLink().launchInDefaultBrowser();
        } else if (command == "toneCopyCode" && tone3000_.hasUserCode()) {
            juce::SystemClipboard::copyTextToClipboard(tone3000_.userCode());
        } else if (command == "toneSearch" && value.isString()) {
            tone3000_.search(value.toString());
        } else if (command == "toneModels" && value.isInt()) {
            tone3000_.listModels(static_cast<int>(value));
        } else if (command == "toneDownload" && value.isInt()) {
            tone3000_.download(static_cast<int>(value));
        } else if (command == "toneLibraryLoad" && value.isString()) {
            const auto id = value.toString();
            if (LocalToneLibrary::valid(id)) queuedLibraryId_ = id;
        } else if (command == "toneLoad" && value.isInt() && !presetPending_.isObject() && !localLoading_) {
            auto* device = devices_.getCurrentAudioDevice();
            tone3000_.loadModel(static_cast<int>(value), device ? device->getCurrentSampleRate() : 0.0);
        } else if (command == "toneUnload" && !localLoading_ && !tone3000_.isBusy()) {
            presetPending_ = juce::var{};
            installNam({}, false);
        } else if (command == "cabMic") {
            const auto index = value.getProperty("index", {});
            const auto enabled = value.getProperty("enabled", {});
            const auto inverted = value.getProperty("inverted", {});
            if (!index.isInt() || !enabled.isBool() || !inverted.isBool()) return;
            const auto mic = static_cast<int>(index);
            if (mic < 0 || mic > 1) return;
            const auto read = [&value](const char* key, float minimum, float maximum) -> std::optional<float> {
                const auto field = value.getProperty(key, {});
                if (!field.isInt() && !field.isDouble()) return {};
                const auto number = static_cast<float>(field);
                if (!std::isfinite(number)) return {};
                return std::clamp(number, minimum, maximum);
            };
            const auto position = read("position", 0.0f, 1.0f);
            const auto distance = read("distance", 0.0f, 1.0f);
            const auto level = read("levelDb", -24.0f, 6.0f);
            const auto pan = read("pan", -1.0f, 1.0f);
            if (position && distance && level && pan)
                callback_.rig.setMic(static_cast<std::size_t>(mic),
                                     {*position, *distance, *level, *pan,
                                      static_cast<bool>(enabled), static_cast<bool>(inverted)});
        } else if (command == "ready") {
            if (!studioReady_) {
                tone3000_.configure(properties_.getValue("tone3000ClientId",
                    juce::SystemStats::getEnvironmentVariable("GC_TONE3000_CLIENT_ID", {})));
                toneResumePending_ = true;
            }
            studioReady_ = true;
            tone3000_.requestUpdate();
            const auto last = properties_.getValue("lastStudioPreset");
            if (last.isNotEmpty()) {
                loadPreset(last);
            }
            if (properties_.getXmlValue("audioDevice") != nullptr) openAudio();
            publishPresets();
        } else if (command == "settings") {
            audioButton_.triggerClick();
        } else if (command == "tuner" && value.isBool()) {
            tunerOpen_ = static_cast<bool>(value);
            tunerPitch_.reset();
            callback_.rig.tuner.enable(tunerOpen_);
            callback_.rig.setTunerMuted(tunerOpen_ && tunerMute_);
            if (tunerOpen_ && !initialised_) openAudio();
        } else if (command == "tunerMute" && value.isBool() && tunerOpen_) {
            tunerMute_ = static_cast<bool>(value);
            callback_.rig.setTunerMuted(tunerMute_);
            properties_.setValue("tunerMute", tunerMute_);
        } else if (command == "metroToggle") {
            if (!initialised_) openAudio();
            auto* device = devices_.getCurrentAudioDevice();
            auto& metronome = callback_.rig.metronome;
            if (metronome.isEnabled()) {
                metronome.setEnabled(false);
            } else if (device && device->isPlaying() && !callback_.hasFailed()
                       && !device->getActiveOutputChannels().isZero()) {
                metronome.setEnabled(true);
            } else if (studio_ && !showingSettings_) {
                studio_->emitEventIfBrowserIsVisible("practiceMessage", juce::var(juce::String{
                    u8"Metronom potrzebuje wyjścia audio. Sprawdź ustawienia."}));
            }
        } else if (command == "monitor" && monitor_.isEnabled() && ampPlaying_ && !localLoading_) {
            callback_.rig.setMonitoring(!callback_.rig.isMonitoring());
        } else if (command == "bypass" && value.isBool()) {
            callback_.rig.setBypass(static_cast<bool>(value));
        } else if (command == "gateEnabled" && value.isBool()) {
            callback_.rig.setGateEnabled(static_cast<bool>(value));
        } else if (command == "ampPlaying" && value.isBool()) {
            ampPlaying_ = static_cast<bool>(value);
            if (!ampPlaying_) callback_.rig.setMonitoring(false);
        } else if (value.isDouble() || value.isInt()) {
            const auto number = static_cast<float>(value);
            if (!std::isfinite(number)) return;
            if (command == "drive") callback_.rig.setDriveDb(std::clamp(number, 0.0f, 30.0f));
            if (command == "input") callback_.rig.setInputDb(std::clamp(number, -12.0f, 12.0f));
            if (command == "gate") callback_.rig.setGateDb(std::clamp(number, -90.0f, -20.0f));
            if (command == "output") callback_.rig.setOutputDb(std::clamp(number, -60.0f, 0.0f));
            if (command == "metroBpm") callback_.rig.metronome.setBpm(number);
            if (command == "tunerReference" && tunerOpen_) {
                tunerReference_ = std::round(10.0 * std::clamp(static_cast<double>(number), 400.0, 480.0)) / 10.0;
                properties_.setValue("tunerReference", tunerReference_);
                if (tunerPitch_) tunerPitch_ = pitchForReference(tunerPitch_->frequency, tunerReference_);
            }
        }
    }

    static std::optional<StudioChain> parseStudioChain(const juce::var& value) {
        const auto* blocks = value.getArray();
        if (!blocks || blocks->size() < 3 || blocks->size() > 6) return {};
        const std::array<juce::String, 6> ids{"gate", "amp", "cab", "drive", "delay", "reverb"};
        StudioChain chain;
        unsigned seen = 0;
        for (const auto& entry : *blocks) {
            const auto name = entry.getProperty("id", {}).toString();
            const auto match = std::find(ids.begin(), ids.end(), name);
            if (match == ids.end()) return {};
            const auto index = static_cast<unsigned>(std::distance(ids.begin(), match));
            const auto enabled = entry.getProperty("on", {});
            if (!enabled.isBool() || (seen & (1u << index))) return {};
            seen |= 1u << index;
            chain.slots[chain.size++] = {static_cast<StudioBlock>(index + 1), static_cast<bool>(enabled)};
            if (index >= 3) {
                const auto param = entry.getProperty("value", {});
                if (!param.isInt() && !param.isDouble()) return {};
                const auto number = static_cast<double>(param);
                if (!std::isfinite(number)) return {};
                constexpr std::array maxima{30.0, 1000.0, 100.0};
                const auto bounded = static_cast<unsigned>(std::lround(std::clamp(number, 0.0, maxima[index - 3])));
                if (index == 3) chain.driveDb = bounded;
                const auto mode = entry.getProperty("mode", {}).toString();
                if (index == 4) {
                    chain.delayMs = bounded;
                    if (mode == "tape") chain.delayMode = StudioDelay::tape;
                    if (mode == "ping-pong") chain.delayMode = StudioDelay::pingPong;
                    const auto amount = [&entry](const char* key, unsigned fallback, double maximum) {
                        const auto raw = entry.getProperty(key, {});
                        if (!raw.isInt() && !raw.isDouble()) return fallback;
                        const double value = static_cast<double>(raw);
                        return std::isfinite(value)
                            ? static_cast<unsigned>(std::lround(std::clamp(value, 0.0, maximum))) : fallback;
                    };
                    chain.delayFeedback = amount("feedback", 32, 85);
                    chain.delayEcho = amount("echo", 32, 100);
                }
                if (index == 5) {
                    chain.reverbPercent = bounded;
                    if (mode == "plate") chain.reverbMode = StudioReverb::plate;
                    if (mode == "hall") chain.reverbMode = StudioReverb::hall;
                }
            }
        }
        if ((seen & 7u) != 7u) return {};
        return chain;
    }

    void publishPresets(juce::String message = {}, juce::var controls = {}) {
        auto* state = new juce::DynamicObject();
        state->setProperty("items", presets_.list());
        state->setProperty("selected", presetId_);
        state->setProperty("message", message);
        state->setProperty("controls", controls);
        studio_->emitEventIfBrowserIsVisible("presets", juce::var(state));
    }

    void savePreset(const juce::var& request) {
        const auto controls = request.getProperty("controls", {});
        const auto name = request.getProperty("name", {}).toString().trim().substring(0, 64);
        if (!controls.isObject() || name.isEmpty() || juce::JSON::toString(controls).length() > 4096) return;
        if (presetPending_.isObject() || localLoading_ || tone3000_.isBusy()) {
            publishPresets(u8"Poczekaj na zakończenie ładowania modelu.");
            return;
        }
        const auto id = static_cast<bool>(request.getProperty("replace", false)) && !presetId_.isEmpty()
            ? presetId_ : juce::Uuid{}.toString();
        auto* snapshot = new juce::DynamicObject();
        juce::var record(snapshot);
        snapshot->setProperty("version", 1);
        snapshot->setProperty("name", name);
        snapshot->setProperty("controls", controls);
        if (activeNam_) {
            if (activeModelId_.isEmpty()) activeModelId_ = juce::Uuid{}.toString();
            if (!presets_.saveModel(activeModelId_, activeNam_->source)) {
                publishPresets(u8"Nie udało się zapisać lokalnego modelu NAM.");
                return;
            }
            snapshot->setProperty("model", activeModelId_);
            snapshot->setProperty("modelName", tone3000_.activeName());
            snapshot->setProperty("rate", activeNam_->rate);
            snapshot->setProperty("includesCab", activeIncludesCab_);
        }
        if (!presets_.save(id, record)) {
            publishPresets(u8"Nie udało się zapisać presetu.");
            return;
        }
        selectPreset(id);
        publishPresets(u8"Zapisano preset.");
    }

    void loadPreset(const juce::String& id) {
        if (localLoading_ || tone3000_.isBusy()) {
            publishPresets(u8"Poczekaj na zakończenie bieżącej operacji.");
            return;
        }
        const auto preset = presets_.load(id);
        if (!preset.isObject()) {
            publishPresets(u8"Nie udało się otworzyć presetu.");
            return;
        }
        installNam({}, false);
        selectPreset(id);
        const auto model = preset.getProperty("model", {}).toString();
        const bool hasModel = StudioPresets::validId(model);
        presetPending_ = hasModel ? preset : juce::var{};
        lastPresetRate_ = -1.0;
        publishPresets(hasModel ? u8"Odtwarzam preset z modelem NAM." : u8"Wczytano preset.",
                       preset.getProperty("controls", {}));
    }

    void selectPreset(const juce::String& id) {
        presetId_ = id;
        properties_.setValue("lastStudioPreset", id);
        properties_.saveIfNeeded();
    }

    void installNam(std::unique_ptr<NamAmp> model, bool includesCab) {
        devices_.removeAudioCallback(&callback_);
        const auto rate = model ? model->rate : 0.0;
        callback_.rig.setAmp(model.get(), rate, includesCab);
        activeNam_ = std::move(model);
        activeIncludesCab_ = includesCab;
        activeModelId_.clear();
        tone3000_.setLoaded(activeNam_ != nullptr, includesCab);
        devices_.addAudioCallback(&callback_);
    }
#endif

    void timerCallback() override {
#if JUCE_WINDOWS
        if (tunerOpen_) {
            TunerFrame frame;
            const auto now = juce::Time::getMillisecondCounter();
            if (callback_.rig.tuner.take(frame)) {
                auto pitch = detectPitch(frame);
                if (pitch) *pitch = pitchForReference(pitch->frequency, tunerReference_);
                if (pitch && tunerPitch_ && pitch->note == tunerPitch_->note
                    && std::abs(pitch->cents - tunerPitch_->cents) < 10.0) {
                    pitch->cents = 0.70 * pitch->cents + 0.30 * tunerPitch_->cents;
                    pitch->frequency = tunerReference_ * std::exp2((pitch->note - 69 + pitch->cents / 100.0) / 12.0);
                }
                tunerPitch_ = pitch;
                lastTunerFrame_ = now;
            } else if (now - lastTunerFrame_ > 350) {
                tunerPitch_.reset();
            }
        }
        tone3000_.tick();
        if (tone3000_.takeActivationRequest()) tone3000_.activationLink().launchInDefaultBrowser();
        auto* device = devices_.getCurrentAudioDevice();
        if (presetPending_.isObject() && !tone3000_.isBusy()) {
            const double rate = static_cast<double>(presetPending_.getProperty("rate", 0.0));
            const auto currentRate = device ? device->getCurrentSampleRate() : 0.0;
            if (currentRate > 0.0 && rate == currentRate) {
                pendingModelId_ = presetPending_.getProperty("model", {}).toString();
                localLoading_ = tone3000_.loadLocal(presets_.modelFile(pendingModelId_),
                    presetPending_.getProperty("modelName", "NAM").toString(), rate,
                    static_cast<bool>(presetPending_.getProperty("includesCab", false)));
                if (localLoading_) presetPending_ = juce::var{};
            } else if (lastPresetRate_ != currentRate && studioReady_ && !showingSettings_) {
                lastPresetRate_ = currentRate;
                publishPresets(juce::String{u8"Ustaw urządzenie audio na "} + juce::String(rate, 0) + " Hz.");
            }
        }
        if (activeNam_ && device && device->getCurrentSampleRate() != activeNam_->rate) {
            installNam({}, false);
            tone3000_.deviceChanged();
        }
        if (auto model = tone3000_.takeModel()) {
            if (device != nullptr && device->getCurrentSampleRate() == model->rate) {
                installNam(std::move(model), tone3000_.includesCab());
                if (localLoading_) activeModelId_ = pendingModelId_;
            } else
                tone3000_.deviceChanged();
        }
        const bool finishedLocal = localLoading_ && !tone3000_.isBusy();
        if (finishedLocal) localLoading_ = false;
        if (queuedLibraryId_.isNotEmpty() && !tone3000_.isBusy()) {
            if (!initialised_) openAudio();
            auto* audio = devices_.getCurrentAudioDevice();
            if (tone3000_.loadDownloaded(std::exchange(queuedLibraryId_, juce::String{}),
                                         audio ? audio->getCurrentSampleRate() : 0.0))
                presetPending_ = juce::var{};
        }
        if (toneResumePending_ && !tone3000_.isBusy()) {
            toneResumePending_ = false;
            tone3000_.resume();
        }
        if (studio_ != nullptr && studioReady_ && !showingSettings_) {
            if (const auto update = tone3000_.takeUpdate()) {
                studio_->emitEventIfBrowserIsVisible("toneState", *update);
                if (finishedLocal) publishPresets(update->getProperty("status", {}).toString());
            }
        }
#endif
        inputMeter_.update(callback_.rig.inputPeak());
        if (showingSettings_) settings_.updateSignal(callback_.rig.inputPeak());
        outputMeter_.update(callback_.rig.outputPeak());
        refreshStatus();
    }

    juce::PropertiesFile& properties_;
    juce::LookAndFeel_V4 theme_;
    DeviceCallback callback_;
    juce::AudioDeviceManager devices_;
    DeviceSettings settings_;
    juce::Image ampArt_, cabArt_;
    juce::Label title_, presetTitle_, chain_, driveLabel_, outputLabel_, status_, format_;
    juce::TextButton audioButton_{"Ustawienia audio"}, bypass_{"Bypass toru"}, monitor_{u8"Włącz odsłuch"};
    juce::Slider drive_, output_;
    LevelMeter inputMeter_{u8"Wejście DI"}, outputMeter_{u8"Wyjście"};
    juce::Rectangle<int> navBounds_, leftCard_, rightCard_, ampBounds_, cabBounds_, selectorBounds_;
    juce::String openError_;
    bool showingSettings_{false};
    bool initialised_{false};
#if JUCE_WINDOWS
    Tone3000Access tone3000_{properties_.getFile().getSiblingFile("PobraneBrzmienia")};
    StudioPresets presets_{properties_.getFile().getSiblingFile("Presets")};
    juce::String presetId_, activeModelId_, pendingModelId_, queuedLibraryId_;
    juce::var presetPending_;
    double lastPresetRate_{-1.0};
    bool activeIncludesCab_{false}, localLoading_{false};
    std::unique_ptr<NamAmp> activeNam_;
    std::unique_ptr<StudioView> studio_;
    bool studioReady_{false}, toneResumePending_{false};
    bool ampPlaying_{true};
    bool tunerOpen_{false}, tunerMute_{true};
    double tunerReference_{440.0};
    std::optional<TunerPitch> tunerPitch_;
    juce::uint32 lastTunerFrame_{};
#endif
};

class DesktopWindow final : public juce::DocumentWindow {
public:
    explicit DesktopWindow(juce::PropertiesFile& properties)
        : juce::DocumentWindow("Gitarowe Cukierki", background, allButtons, false) {
        setUsingNativeTitleBar(true);
        auto* panel = new DesktopPanel(properties);
        setContentOwned(panel, true);
        setResizable(true, false);
        setResizeLimits(1000, 700, 1700, 1100);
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
