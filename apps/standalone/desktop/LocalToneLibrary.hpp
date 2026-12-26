#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <optional>

namespace gc::desktop {

class LocalToneLibrary {
public:
    struct Item {
        juce::String name;
        double rate{};
        bool includesCab{};
    };

    explicit LocalToneLibrary(juce::File directory) : directory_(std::move(directory)) {}

    bool save(const juce::String& id, const Item& item, const std::string& data) const {
        if (!valid(id) || data.empty() || directory_.createDirectory().failed()) return false;
        auto model = file(id);
        juce::TemporaryFile tempModel(model);
        if (!tempModel.getFile().replaceWithData(data.data(), data.size())
            || !tempModel.overwriteTargetFileWithTemporary()) return false;
        auto record = juce::var(new juce::DynamicObject());
        record.getDynamicObject()->setProperty("name", item.name);
        record.getDynamicObject()->setProperty("rate", item.rate);
        record.getDynamicObject()->setProperty("includesCab", item.includesCab);
        const juce::TemporaryFile tempRecord(directory_.getChildFile(id + ".json"));
        return tempRecord.getFile().replaceWithText(juce::JSON::toString(record))
            && tempRecord.overwriteTargetFileWithTemporary();
    }

    std::optional<Item> load(const juce::String& id) const {
        if (!valid(id) || !file(id).existsAsFile()) return {};
        const auto record = directory_.getChildFile(id + ".json");
        if (!record.existsAsFile() || record.getSize() > 4096) return {};
        const auto json = juce::JSON::parse(record);
        const auto name = json.getProperty("name", {}).toString().substring(0, 100);
        const auto rate = static_cast<double>(json.getProperty("rate", 0.0));
        if (name.isEmpty() || !std::isfinite(rate) || rate <= 0.0) return {};
        return Item{name, rate, static_cast<bool>(json.getProperty("includesCab", false))};
    }

    juce::var list() const {
        juce::Array<juce::var> results;
        for (const auto& entry : directory_.findChildFiles(juce::File::findFiles, false, "*.json")) {
            const auto id = entry.getFileNameWithoutExtension();
            if (const auto item = load(id)) {
                auto row = juce::var(new juce::DynamicObject());
                row.getDynamicObject()->setProperty("id", id);
                row.getDynamicObject()->setProperty("name", item->name);
                row.getDynamicObject()->setProperty("rate", item->rate);
                results.add(row);
            }
        }
        return juce::var(results);
    }

    juce::File file(const juce::String& id) const {
        return valid(id) ? directory_.getChildFile(id + ".nam") : juce::File{};
    }

    static bool valid(const juce::String& id) {
        return id.length() > 0 && id.length() <= 20 && id.containsOnly("0123456789");
    }

private:
    juce::File directory_;
};

} // namespace gc::desktop
