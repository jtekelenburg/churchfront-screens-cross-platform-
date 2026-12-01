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

inline Presentation readTextPresentation(std::istream& stream, std::string title) {
    Presentation presentation{std::move(title), {}};
    std::string section;
    std::string slide;
    const auto flushSlide = [&] {
        if (slide.empty()) return;
        presentation.slides.push_back({section, {}, std::move(slide)});
        slide.clear();
    };

    std::string line;
    bool firstLine = true;
    while (std::getline(stream, line)) {
        if (firstLine && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        firstLine = false;
        const auto start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos) {
            flushSlide();
            continue;
        }
        const auto end = line.find_last_not_of(" \t\r");
        auto words = line.substr(start, end - start + 1);
        if (words.size() > 2 && words.front() == '[' && words.back() == ']') {
            flushSlide();
            section = words.substr(1, words.size() - 2);
        } else {
            if (!slide.empty()) slide += '\n';
            slide += words;
        }
    }
    if (stream.bad()) throw std::runtime_error("Could not read the selected text file.");
    flushSlide();
    if (presentation.slides.empty()) throw std::runtime_error("The text file contains no slides.");
    return presentation;
}

template <typename MakeID>
nlohmann::json writeTextPresentation(const Presentation& presentation, MakeID makeID) {
    auto groups = nlohmann::json::array();
    for (const auto& slide : presentation.slides) {
        if (groups.empty() || groups.back().at("name") != slide.section) {
            groups.push_back({
                {"id", makeID()}, {"name", slide.section},
                {"color", {{"r", 139.0 / 255}, {"g", 147.0 / 255}, {"b", 156.0 / 255}, {"a", 1.0}}},
                {"slides", nlohmann::json::array()}
            });
        }
        groups.back().at("slides").push_back({
            {"id", makeID()}, {"label", slide.label},
            {"elements", nlohmann::json::array({{{"id", makeID()}, {"kind", "text"}, {"text", slide.text}}})}
        });
    }
    return {{"id", makeID()}, {"name", presentation.name}, {"kind", "song"}, {"groups", std::move(groups)}};
}
