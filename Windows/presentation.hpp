#pragma once

#include <algorithm>
#include <istream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct Slide {
    std::string section;
    std::string label;
    std::string text;
};

struct Presentation {
    std::string name;
    std::vector<Slide> slides;
};

inline const nlohmann::json& field(const nlohmann::json& object, const char* key) {
    static const nlohmann::json empty;
    auto found = object.find(key);
    return found == object.end() ? empty : *found;
}

inline std::string textField(const nlohmann::json& object, const char* key) {
    const auto& value = field(object, key);
    return value.is_string() ? value.get<std::string>() : std::string{};
}

inline std::string identifier(std::string value) {
    for (char& character : value) {
        if (character >= 'A' && character <= 'Z') character += 'a' - 'A';
    }
    return value;
}

inline Presentation readPresentation(std::istream& stream) {
    auto document = nlohmann::json::parse(stream);
    const auto& groups = field(document, "groups");
    if (!field(document, "name").is_string() || !groups.is_array()) {
        throw std::runtime_error("Choose a Churchfront Screens presentation JSON file.");
    }

    std::vector<const nlohmann::json*> groupOrder;
    const auto selected = identifier(textField(document, "arrangementID"));
    const auto& arrangements = field(document, "arrangements");
    const auto arrangement = std::find_if(arrangements.begin(), arrangements.end(), [&](const auto& entry) {
        return !selected.empty() && identifier(textField(entry, "id")) == selected;
    });
    if (arrangements.is_array() && arrangement != arrangements.end()) {
        const auto& groupIDs = field(*arrangement, "groupIDs");
        if (groupIDs.is_array()) {
            for (const auto& id : groupIDs) {
                if (!id.is_string()) continue;
                const auto key = identifier(id.get<std::string>());
                if (key.empty()) continue;
                const auto group = std::find_if(groups.begin(), groups.end(), [&](const auto& entry) {
                    return identifier(textField(entry, "id")) == key;
                });
                if (group != groups.end()) groupOrder.push_back(&*group);
            }
        }
    } else {
        for (const auto& group : groups) groupOrder.push_back(&group);
    }

    Presentation presentation{textField(document, "name"), {}};
    for (const auto* group : groupOrder) {
        const auto& slides = field(*group, "slides");
        if (!slides.is_array()) continue;
        const auto section = textField(*group, "name");
        for (const auto& slide : slides) {
            if (!slide.is_object() || field(slide, "enabled") == false) continue;
            Slide output{section, textField(slide, "label"), {}};
            const auto& elements = field(slide, "elements");
            bool firstText = true;
            if (elements.is_array()) {
                for (const auto& element : elements) {
                    if (!element.is_object()) continue;
                    const auto kind = textField(element, "kind");
                    if (kind == "image" || kind == "shape" || kind == "media") continue;
                    if (!firstText) output.text += '\n';
                    output.text += textField(element, "text");
                    firstText = false;
                }
            }
            presentation.slides.push_back(std::move(output));
        }
    }

    if (presentation.slides.empty()) throw std::runtime_error("This presentation has no enabled slides.");
    return presentation;
}
