#pragma once

#include <juce_core/juce_core.h>

namespace gc::desktop {

class StudioPresets {
public:
    explicit StudioPresets(const juce::File& directory) : directory_(directory) {}

    static bool validId(const juce::String& id) {
        return id.length() == 32 && id.containsOnly("0123456789abcdef");
    }

    juce::File modelFile(const juce::String& id) const {
        return validId(id) ? directory_.getChildFile(id + ".nam") : juce::File{};
    }

    juce::var list() const {
        juce::Array<juce::var> result;
        auto files = directory_.findChildFiles(juce::File::findFiles, false, "*.gcpreset");
        for (const auto& file : files) {
            const auto id = file.getFileNameWithoutExtension();
            auto snapshot = load(id);
            if (!snapshot.isObject()) continue;
            auto* item = new juce::DynamicObject();
            item->setProperty("id", id);
            item->setProperty("name", snapshot.getProperty("name", {}));
            result.add(juce::var(item));
        }
        return juce::var(result);
    }

    juce::var load(const juce::String& id) const {
        if (!validId(id)) return {};
        const auto file = directory_.getChildFile(id + ".gcpreset");
        if (!file.existsAsFile() || file.getSize() > 32768) return {};
        const auto snapshot = juce::JSON::parse(file);
        if (static_cast<int>(snapshot.getProperty("version", 0)) != 1
            || !snapshot.getProperty("controls", {}).isObject()) return {};
        return snapshot;
    }

    bool saveModel(const juce::String& id, const std::string& data) const {
        if (!validId(id) || data.empty() || directory_.createDirectory().failed()) return false;
        auto file = modelFile(id);
        if (file.existsAsFile()) return true;
        juce::TemporaryFile temp(file);
        return temp.getFile().replaceWithData(data.data(), data.size())
            && temp.overwriteTargetFileWithTemporary();
    }

    bool save(const juce::String& id, const juce::var& snapshot) const {
        if (!validId(id) || directory_.createDirectory().failed()) return false;
        juce::TemporaryFile temp(directory_.getChildFile(id + ".gcpreset"));
        return temp.getFile().replaceWithText(juce::JSON::toString(snapshot))
            && temp.overwriteTargetFileWithTemporary();
    }

private:
    juce::File directory_;
};

} // namespace gc::desktop
