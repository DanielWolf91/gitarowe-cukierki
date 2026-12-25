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
            choices_[index].setName(names[index]);
            addAndMakeVisible(labels_[index]);
            addAndMakeVisible(choices_[index]);
        }
        addAndMakeVisible(error_);
        error_.setMinimumHorizontalScale(0.65f);

        choices_[driver].onChange = [this] {
            if (choices_[driver].getSelectedId() == 0) return;
            devices_.setCurrentAudioDeviceType(choices_[driver].getText(), true);
            refresh(true);
            error_.setText({}, juce::dontSendNotification);
        };
        choices_[inputDevice].onChange = [this] { changeDevice(true); };
        choices_[outputDevice].onChange = [this] { changeDevice(false); };
        choices_[inputChannel].onChange = [this] {
            applyChannel(inputChannel, true);
        };
        choices_[outputChannel].onChange = [this] {
            applyChannel(outputChannel, false);
        };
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

        for (auto index : {inputChannel, outputChannel, sampleRate, bufferSize})
            choices_[index].clear(juce::dontSendNotification);
        inputMasks_.clear();
        outputMasks_.clear();
        rates_.clear();
        sizes_.clear();
        if (auto* device = devices_.getCurrentAudioDevice()) {
            populateChannels(choices_[inputChannel], device->getInputChannelNames(),
                             device->getActiveInputChannels(), inputMasks_, false);
            populateChannels(choices_[outputChannel], device->getOutputChannelNames(),
                             device->getActiveOutputChannels(), outputMasks_, true);
            rates_ = device->getAvailableSampleRates();
            sizes_ = device->getAvailableBufferSizes();
            for (int i = 0; i < rates_.size(); ++i)
                choices_[sampleRate].addItem(juce::String(rates_[i], 0) + " Hz", i + 1);
            for (int i = 0; i < sizes_.size(); ++i)
                choices_[bufferSize].addItem(juce::String(sizes_[i]) + juce::String{u8" próbek"}, i + 1);
            choices_[sampleRate].setSelectedItemIndex(rates_.indexOf(device->getCurrentSampleRate()), juce::dontSendNotification);
            choices_[bufferSize].setSelectedItemIndex(sizes_.indexOf(device->getCurrentBufferSizeSamples()), juce::dontSendNotification);
        }
        for (auto& choice : choices_)
            choice.setEnabled(choice.getNumItems() > 0);
        resized();
    }

    void resized() override {
        auto area = getLocalBounds().withTrimmedTop(8);
        area.setWidth(std::min(area.getWidth(), 660));
        for (std::size_t index = 0; index < labels_.size(); ++index) {
            if (!labels_[index].isVisible()) continue;
            auto row = area.removeFromTop(44);
            labels_[index].setBounds(row.removeFromLeft(178));
            choices_[index].setBounds(row.reduced(0, 5));
        }
        error_.setBounds(area.removeFromTop(34));
    }

private:
    enum Field { driver, inputDevice, outputDevice, inputChannel, outputChannel, sampleRate, bufferSize, fieldCount };

    static void populateNames(juce::ComboBox& box, const juce::StringArray& names, const juce::String& selected) {
        box.clear(juce::dontSendNotification);
        box.addItemList(names, 1);
        box.setTextWhenNothingSelected(names.isEmpty() ? u8"Niedostępne" : u8"Wybierz");
        box.setSelectedItemIndex(names.indexOf(selected), juce::dontSendNotification);
    }

    static void populateChannels(juce::ComboBox& box, const juce::StringArray& names,
                                 const juce::BigInteger& selected, juce::Array<juce::BigInteger>& masks,
                                 bool allowStereo) {
        for (int channel = 0; channel < names.size(); ++channel) {
            juce::BigInteger mono;
            mono.setBit(channel);
            masks.add(mono);
            box.addItem(names[channel], masks.size());
            if (allowStereo && channel + 1 < names.size()) {
                auto stereo = mono;
                stereo.setBit(channel + 1);
                masks.add(stereo);
                box.addItem(names[channel] + " + " + names[channel + 1], masks.size());
            }
        }
        box.setSelectedItemIndex(masks.indexOf(selected), juce::dontSendNotification);
    }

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

    void applyChannel(Field field, bool isInput) {
        const auto index = choices_[field].getSelectedItemIndex();
        if (index < 0) return;
        auto setup = devices_.getAudioDeviceSetup();
        if (isInput) {
            setup.inputChannels = inputMasks_[index];
            setup.useDefaultInputChannels = false;
        } else {
            setup.outputChannels = outputMasks_[index];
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
    juce::Label error_;
    juce::Array<double> rates_;
    juce::Array<int> sizes_;
    juce::Array<juce::BigInteger> inputMasks_, outputMasks_;
};

} // namespace gc::desktop
