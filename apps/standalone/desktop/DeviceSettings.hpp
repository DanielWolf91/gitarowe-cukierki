#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace gc::desktop {

class DeviceSettings final : public juce::Component, private juce::ChangeListener {
public:
    explicit DeviceSettings(juce::AudioDeviceManager& devices) : devices_(devices) {
        const std::array names{u8"Sterownik", u8"Urządzenie wejściowe", u8"Urządzenie wyjściowe",
                               u8"Wejście gitary", u8"Kanały wyjściowe", u8"Częstotliwość", u8"Bufor"};
        for (std::size_t index = 0; index < names.size(); ++index) {
            labels_[index].setText(names[index], juce::dontSendNotification);
            addAndMakeVisible(labels_[index]);
            if (index != inputChannel && index != outputChannel) {
                choices_[index].setName(names[index]);
                addAndMakeVisible(choices_[index]);
            }
        }
        title_.setText(u8"Ustawienia audio", juce::dontSendNotification);
        title_.setFont(juce::FontOptions{20.0f, juce::Font::bold});
        addAndMakeVisible(title_);
        addAndMakeVisible(close_);
        close_.setTitle(u8"Zamknij ustawienia audio");
        close_.onClick = [this] { if (onClose) onClose(); };
        setWantsKeyboardFocus(true);
        for (auto* component : std::array<juce::Component*, 8>{
                 &test_, &controlPanel_, &reset_, &midiLabel_, &inputList_, &outputList_, &midiList_, &signal_})
            addAndMakeVisible(*component);
        midiLabel_.setText(u8"Wejścia MIDI", juce::dontSendNotification);
        midiList_.setTitle(u8"Wejścia MIDI");
        inputList_.setTitle(u8"Wejście instrumentu");
        outputList_.setTitle(u8"Kanały wyjściowe");
        test_.onClick = [this] { devices_.playTestSound(); };
        controlPanel_.onClick = [this] {
            if (auto* device = devices_.getCurrentAudioDevice())
                if (device->hasControlPanel()) device->showControlPanel();
            refresh(true);
        };
        reset_.onClick = [this] {
            const auto previous = devices_.getAudioDeviceSetup();
            devices_.closeAudioDevice();
            const auto message = devices_.setAudioDeviceSetup(previous, true);
            error_.setText(message, juce::dontSendNotification);
            refresh(true);
        };
        addAndMakeVisible(error_);
        error_.setMinimumHorizontalScale(0.65f);

        choices_[driver].onChange = [this] {
            if (choices_[driver].getSelectedId() == 0) return;
            devices_.setCurrentAudioDeviceType(choices_[driver].getText(), true);
            refresh(true);
            error_.setText(devices_.getCurrentAudioDevice() ? juce::String{} :
                (choices_[driver].getText() == "ASIO" ? juce::String{u8"Nie znaleziono działającego sterownika ASIO producenta."}
                                                     : juce::String{u8"Nie udało się otworzyć urządzenia."}),
                juce::dontSendNotification);
        };
        choices_[inputDevice].onChange = [this] { changeDevice(true); };
        choices_[outputDevice].onChange = [this] { changeDevice(false); };
        choices_[sampleRate].onChange = [this] {
            const auto index = choices_[sampleRate].getSelectedItemIndex();
            if (index < 0) return;
            auto setup = devices_.getAudioDeviceSetup();
            setup.sampleRate = rates_[index];
            setup.bufferSize = 0;
            apply(setup);
        };
        choices_[bufferSize].onChange = [this] {
            const auto index = choices_[bufferSize].getSelectedItemIndex();
            if (index < 0) return;
            auto setup = devices_.getAudioDeviceSetup();
            setup.bufferSize = sizes_[index];
            apply(setup);
        };
        devices_.addChangeListener(this);
    }

    ~DeviceSettings() override { devices_.removeChangeListener(this); }

    std::function<void()> onClose;
    void reportError(const juce::String& message) { error_.setText(message, juce::dontSendNotification); }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey && onClose) {
            onClose();
            return true;
        }
        return false;
    }

    void updateSignal(float peak) {
        const auto db = juce::Decibels::gainToDecibels(peak, -90.0f);
        signal_.setText(db <= -90.0f ? juce::String{u8"Wejście DI: brak sygnału"}
            : juce::String{u8"Wejście DI: "} + juce::String(db, 0) + " dBFS", juce::dontSendNotification);
    }

    void paint(juce::Graphics& g) override {
        const auto card = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(juce::Colour{0xff17181b});
        g.fillRoundedRectangle(card, 14.0f);
        g.setColour(juce::Colour{0xff625242});
        g.drawRoundedRectangle(card, 14.0f, 1.0f);
    }

    void refresh(bool scan = false) {
        juce::StringArray drivers;
        for (auto* type : devices_.getAvailableDeviceTypes())
            drivers.add(type->getTypeName());
        populateNames(choices_[driver], drivers, devices_.getCurrentAudioDeviceType());

        const auto setup = devices_.getAudioDeviceSetup();
        juce::StringArray inputs, outputs;
        bool separateDevices = true;
        if (auto* type = devices_.getCurrentDeviceTypeObject()) {
            if (scan) type->scanForDevices();
            separateDevices = type->hasSeparateInputsAndOutputs();
            if (separateDevices) inputs = type->getDeviceNames(true);
            outputs = type->getDeviceNames(false);
        }
        labels_[outputDevice].setText(separateDevices ? u8"Urządzenie wyjściowe" : u8"Interfejs audio",
                                     juce::dontSendNotification);
        labels_[inputDevice].setVisible(separateDevices);
        choices_[inputDevice].setVisible(separateDevices);
        populateNames(choices_[inputDevice], inputs, setup.inputDeviceName);
        populateNames(choices_[outputDevice], outputs, setup.outputDeviceName);

        for (auto index : {sampleRate, bufferSize})
            choices_[index].clear(juce::dontSendNotification);
        rates_.clear();
        sizes_.clear();
        auto* device = devices_.getCurrentAudioDevice();
        inputList_.update(device ? device->getInputChannelNames() : juce::StringArray{},
                          device ? device->getActiveInputChannels() : juce::BigInteger{},
                          [this](int channel, bool enabled) { applyChannel(channel, enabled, true); });
        outputList_.update(device ? device->getOutputChannelNames() : juce::StringArray{},
                           device ? device->getActiveOutputChannels() : juce::BigInteger{},
                           [this](int channel, bool enabled) { applyChannel(channel, enabled, false); });
        const auto midiDevices = juce::MidiInput::getAvailableDevices();
        juce::StringArray midiNames;
        juce::BigInteger midiEnabled;
        for (const auto& midi : midiDevices) {
            midiEnabled.setBit(midiNames.size(), devices_.isMidiInputDeviceEnabled(midi.identifier));
            midiNames.add(midi.name);
        }
        midiList_.update(midiNames, midiEnabled, [this, midiDevices](int index, bool enabled) {
            devices_.setMidiInputDeviceEnabled(midiDevices[index].identifier, enabled);
            refresh();
        });
        test_.setEnabled(device && device->isPlaying() && !device->getActiveOutputChannels().isZero());
        controlPanel_.setEnabled(device && device->hasControlPanel());
        reset_.setEnabled(setup.inputDeviceName.isNotEmpty() || setup.outputDeviceName.isNotEmpty());
        if (device) {
            rates_ = device->getAvailableSampleRates();
            sizes_ = device->getAvailableBufferSizes();
            for (int i = 0; i < rates_.size(); ++i)
                choices_[sampleRate].addItem(juce::String(rates_[i], 0) + " Hz", i + 1);
            for (int i = 0; i < sizes_.size(); ++i) {
                const auto rate = device->getCurrentSampleRate();
                auto label = juce::String(sizes_[i]) + juce::String{u8" próbek"};
                if (rate > 0) label += " (" + juce::String(1000.0 * sizes_[i] / rate, 2) + " ms)";
                choices_[bufferSize].addItem(label, i + 1);
            }
            choices_[sampleRate].setSelectedItemIndex(rates_.indexOf(device->getCurrentSampleRate()), juce::dontSendNotification);
            choices_[bufferSize].setSelectedItemIndex(sizes_.indexOf(device->getCurrentBufferSizeSamples()), juce::dontSendNotification);
        }
        for (auto& choice : choices_)
            choice.setEnabled(choice.getNumItems() > 0);
        resized();
    }

    void resized() override {
        auto area = getLocalBounds().reduced(24, 16);
        auto header = area.removeFromTop(44);
        close_.setBounds(header.removeFromRight(36).reduced(2, 6));
        title_.setBounds(header);
        const auto labelWidth = 162;
        for (const auto index : {driver, inputDevice, outputDevice, outputChannel, inputChannel, sampleRate, bufferSize}) {
            if (!labels_[index].isVisible()) continue;
            const bool channelList = index == inputChannel || index == outputChannel;
            auto row = area.removeFromTop(channelList ? 75 : 40);
            labels_[index].setBounds(row.removeFromLeft(labelWidth).removeFromTop(36));
            if (index == outputDevice) test_.setBounds(row.removeFromRight(66).reduced(4, 5));
            if (channelList)
                (index == inputChannel ? inputList_ : outputList_).setBounds(row.reduced(0, 4));
            else
                choices_[index].setBounds(row.reduced(0, 5));
        }
        auto actions = area.removeFromTop(40).withTrimmedLeft(labelWidth);
        controlPanel_.setBounds(actions.removeFromLeft(142).reduced(0, 5));
        actions.removeFromLeft(8);
        reset_.setBounds(actions.removeFromLeft(140).reduced(0, 5));
        auto midi = area.removeFromTop(72);
        midiLabel_.setBounds(midi.removeFromLeft(labelWidth).removeFromTop(36));
        midiList_.setBounds(midi.reduced(0, 4));
        signal_.setBounds(area.removeFromTop(24));
        error_.setBounds(area.removeFromTop(44));
    }

private:
    enum Field { driver, inputDevice, outputDevice, inputChannel, outputChannel, sampleRate, bufferSize, fieldCount };

    static void populateNames(juce::ComboBox& box, const juce::StringArray& names, const juce::String& selected) {
        box.clear(juce::dontSendNotification);
        box.addItemList(names, 1);
        box.setTextWhenNothingSelected(names.isEmpty() ? u8"Niedostępne" : u8"Wybierz");
        box.setSelectedItemIndex(names.indexOf(selected), juce::dontSendNotification);
    }

    class ChoiceList final : public juce::Component {
    public:
        ChoiceList() {
            viewport_.setViewedComponent(&body_, false);
            viewport_.setScrollBarsShown(true, false);
            addAndMakeVisible(viewport_);
        }

        void update(const juce::StringArray& names, const juce::BigInteger& selected,
                    std::function<void(int, bool)> change) {
            change_ = std::move(change);
            if (names != names_) {
                buttons_.clear();
                names_ = names;
                for (int index = 0; index < names.size(); ++index) {
                    auto* button = buttons_.add(new juce::ToggleButton(names[index]));
                    body_.addAndMakeVisible(button);
                    button->onClick = [this, index, button] {
                        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<ChoiceList>(this),
                                                        index, name = names_[index], selected = button->getToggleState()] {
                            if (safe && safe->names_[index] == name) {
                                const auto change = safe->change_;
                                change(index, selected);
                            }
                        });
                    };
                }
            }
            for (int index = 0; index < buttons_.size(); ++index)
                buttons_[index]->setToggleState(selected[index], juce::dontSendNotification);
            resized();
            repaint();
        }

        void resized() override {
            viewport_.setBounds(getLocalBounds().reduced(5, 2));
            body_.setSize(viewport_.getMaximumVisibleWidth(), buttons_.size() * 25);
            for (int index = 0; index < buttons_.size(); ++index)
                buttons_[index]->setBounds(2, index * 25, body_.getWidth() - 4, 25);
        }

        void paint(juce::Graphics& g) override {
            g.setColour(juce::Colour{0xff232428});
            g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
            if (buttons_.isEmpty()) {
                g.setColour(juce::Colour{0xffa4a5aa});
                g.drawText(u8"Brak dostępnych wejść lub kanałów", getLocalBounds().reduced(10),
                           juce::Justification::centredLeft);
            }
        }

    private:
        juce::Component body_;
        juce::Viewport viewport_;
        juce::OwnedArray<juce::ToggleButton> buttons_;
        juce::StringArray names_;
        std::function<void(int, bool)> change_;
    };

    void changeDevice(bool isInput) {
        auto* type = devices_.getCurrentDeviceTypeObject();
        auto& box = choices_[isInput ? inputDevice : outputDevice];
        if (type == nullptr || box.getSelectedId() == 0) return;
        auto setup = devices_.getAudioDeviceSetup();
        const auto name = box.getText();
        if (isInput || !type->hasSeparateInputsAndOutputs()) {
            setup.inputDeviceName = name;
            setup.useDefaultInputChannels = true;
        }
        if (!isInput) {
            setup.outputDeviceName = name;
            setup.useDefaultOutputChannels = true;
        }
        setup.sampleRate = 0.0;
        setup.bufferSize = 0;
        apply(setup);
    }

    void applyChannel(int channel, bool enabled, bool isInput) {
        auto* device = devices_.getCurrentAudioDevice();
        if (!device) return;
        auto setup = devices_.getAudioDeviceSetup();
        if (isInput) {
            setup.inputChannels.clear();
            if (enabled) setup.inputChannels.setBit(channel);
            setup.useDefaultInputChannels = false;
        } else {
            setup.outputChannels = device->getActiveOutputChannels();
            setup.outputChannels.setBit(channel, enabled);
            setup.useDefaultOutputChannels = false;
        }
        apply(setup);
    }

    void apply(const juce::AudioDeviceManager::AudioDeviceSetup& setup) {
        const auto previous = devices_.getAudioDeviceSetup();
        const auto message = devices_.setAudioDeviceSetup(setup, true);
        if (message.isNotEmpty())
            devices_.setAudioDeviceSetup(previous, true);
        error_.setText(message, juce::dontSendNotification);
        refresh();
    }

    void changeListenerCallback(juce::ChangeBroadcaster*) override { refresh(); }

    juce::AudioDeviceManager& devices_;
    std::array<juce::Label, fieldCount> labels_;
    std::array<juce::ComboBox, fieldCount> choices_;
    juce::Label title_, error_, midiLabel_, signal_;
    juce::TextButton close_{u8"✕"}, test_{"Test"}, controlPanel_{"Panel sterownika"}, reset_{u8"Uruchom ponownie"};
    ChoiceList inputList_, outputList_, midiList_;
    juce::Array<double> rates_;
    juce::Array<int> sizes_;
};

} // namespace gc::desktop
