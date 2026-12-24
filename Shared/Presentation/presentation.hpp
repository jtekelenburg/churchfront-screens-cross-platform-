#pragma once

#include "CueScreensSlideCore.h"

#include <algorithm>
#include <optional>
#include <initializer_list>
#include <istream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct ElementBox {
    double x = 120, y = 90, w = 1680, h = 900;
};

enum class ElementKind { Text, Image, Shape, Media, Unknown };

struct ElementColor {
    double r = 1, g = 1, b = 1, a = 1;
};

struct ElementTextStyle {
    std::string font = "Figtree", hAlign = "center", vAlign = "middle";
    double size = 88, lineSpacing = 8, tracking = 0;
    int weight = 700;
    bool italic = false, uppercase = false, shrinkToFit = true;
    ElementColor color;
};

struct SlideElement {
    ElementKind kind = ElementKind::Text;
    std::string id, text, imagePath, shape = "rectangle";
    ElementBox box;
    std::optional<ElementTextStyle> style;
    std::optional<ElementColor> fill, stroke;
    double strokeWidth = 0, cornerRadius = 0;
    double opacity = 1, rotation = 0;
    nlohmann::json source;
};

struct Slide {
    std::string section;
    std::string label;
    std::string text;
    // Preserve non-text elements and future fields.
    nlohmann::json source = nullptr;
    std::vector<SlideElement> elements;
};

struct Presentation {
    std::string name;
    std::vector<Slide> slides;
    // Original document, independent of flattened playback order.
    nlohmann::json source = nullptr;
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

inline double numberField(const nlohmann::json& object, const char* key, double fallback) {
    const auto& value = field(object, key);
    return value.is_number() ? value.get<double>() : fallback;
}

inline bool boolField(const nlohmann::json& object, const char* key, bool fallback) {
    const auto& value = field(object, key);
    return value.is_boolean() ? value.get<bool>() : fallback;
}

inline ElementColor readColor(const nlohmann::json& value) {
    auto channel = [&](const char* key) { return std::clamp(numberField(value,key,1),0.0,1.0); };
    return {channel("r"),channel("g"),channel("b"),channel("a")};
}

inline ElementTextStyle readTextStyle(const nlohmann::json& value) {
    ElementTextStyle s;
    auto font = textField(value,"font");
    if (!font.empty()) s.font = font;
    auto h = textField(value,"hAlign"), v = textField(value,"vAlign");
    if (h == "leading" || h == "center" || h == "trailing") s.hAlign = h;
    if (v == "top" || v == "middle" || v == "bottom") s.vAlign = v;
    s.size = std::max(1.0,numberField(value,"size",88));
    s.weight = static_cast<int>(std::clamp(numberField(value,"weight",700),100.0,900.0));
    s.lineSpacing = numberField(value,"lineSpacing",8);
    s.tracking = numberField(value,"tracking",0);
    s.italic = boolField(value,"italic",false);
    s.uppercase = boolField(value,"uppercase",false);
    s.shrinkToFit = boolField(value,"shrinkToFit",true);
    s.color = readColor(field(value,"color"));
    return s;
}

inline SlideElement readElement(const nlohmann::json& value) {
    SlideElement e;
    e.source = value;
    const auto kind = textField(value, "kind");
    e.kind = kind.empty() || kind == "text" ? ElementKind::Text :
        kind == "image" ? ElementKind::Image : kind == "shape" ? ElementKind::Shape :
        kind == "media" ? ElementKind::Media : ElementKind::Unknown;
    e.id = textField(value, "id");
    e.text = textField(value, "text");
    e.imagePath = textField(value, "imagePath");
    const auto shape = textField(value, "shape");
    if (!shape.empty()) e.shape = shape;
    const auto& box = field(value, "box");
    e.box = {numberField(box,"x",120), numberField(box,"y",90),
             numberField(box,"w",1680), numberField(box,"h",900)};
    e.opacity = std::clamp(numberField(value,"opacity",1),0.0,1.0);
    e.rotation = numberField(value,"rotation",0);
    if (field(value,"style").is_object()) e.style = readTextStyle(field(value,"style"));
    if (field(value,"fill").is_object()) e.fill = readColor(field(value,"fill"));
    if (field(value,"stroke").is_object()) e.stroke = readColor(field(value,"stroke"));
    e.strokeWidth = std::max(0.0,numberField(value,"strokeWidth",0));
    e.cornerRadius = std::max(0.0,numberField(value,"cornerRadius",0));
    return e;
}

inline std::string identifier(std::string value) {
    for (char& character : value) {
        if (character >= 'A' && character <= 'Z') character += 'a' - 'A';
    }
    return value;
}

inline Presentation readPresentation(const nlohmann::json& document) {
    const auto& groups = field(document, "groups");
    if (!field(document, "name").is_string() || !groups.is_array()) {
        throw std::runtime_error("Choose a Churchfront Screens presentation JSON file.");
    }

    const auto selected = identifier(textField(document, "arrangementID"));
    const auto& arrangements = field(document, "arrangements");
    const auto arrangement = std::find_if(arrangements.begin(), arrangements.end(), [&](const auto& entry) {
        return !selected.empty() && identifier(textField(entry, "id")) == selected;
    });
    std::vector<size_t> groupOrder;
    if (arrangements.is_array() && arrangement != arrangements.end()) {
        const auto& groupIDs = field(*arrangement, "groupIDs");
        if (groupIDs.is_array() && !groupIDs.empty()) {
            struct Keys {
                std::string bytes;
                std::vector<CSGroupKey> entries;
                void append(std::string value) {
                    entries.push_back({bytes.size(), value.size()});
                    bytes += value;
                }
                const uint8_t* data() const { return reinterpret_cast<const uint8_t*>(bytes.data()); }
            } available, requested;
            for (const auto& group : groups) available.append(identifier(textField(group, "id")));
            for (const auto& id : groupIDs) {
                requested.append(id.is_string() ? identifier(id.get<std::string>()) : std::string{});
            }
            groupOrder.resize(requested.entries.size());
            const auto count = cs_arranged_group_order(available.data(), available.entries.data(), available.entries.size(),
                requested.data(), requested.entries.data(), requested.entries.size(), groupOrder.data());
            groupOrder.resize(count);
        }
    } else {
        for (size_t index = 0; index < groups.size(); ++index) groupOrder.push_back(index);
    }

    Presentation presentation{textField(document, "name"), {}, document};
    for (const auto index : groupOrder) {
        const auto& group = groups[index];
        const auto& slides = field(group, "slides");
        if (!slides.is_array()) continue;
        const auto section = textField(group, "name");
        for (const auto& slide : slides) {
            if (!slide.is_object() || field(slide, "enabled") == false) continue;
            Slide output{section, textField(slide, "label"), {}, slide};
            const auto& elements = field(slide, "elements");
            bool firstText = true;
            if (elements.is_array()) {
                for (const auto& element : elements) {
                    if (!element.is_object()) continue;
                    output.elements.push_back(readElement(element));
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

inline Presentation readPresentation(std::istream& stream) {
    return readPresentation(nlohmann::json::parse(stream));
}

inline bool hasExactly(const nlohmann::json& value, std::initializer_list<const char*> keys) {
    return value.is_object() && value.size() == keys.size() &&
        std::all_of(keys.begin(), keys.end(), [&](const auto* key) { return value.contains(key); });
}

inline bool isEditableTextExport(const nlohmann::json& document) {
    if (!hasExactly(document, {"id", "name", "kind", "groups"}) ||
        !document["id"].is_string() || !document["name"].is_string() || document["kind"] != "song") return false;
    const auto& groups = document["groups"];
    if (!groups.is_array() || groups.empty()) return false;
    for (const auto& group : groups) {
        if (!hasExactly(group, {"id", "name", "color", "slides"}) ||
            !group["id"].is_string() || !group["name"].is_string() ||
            !group["color"].is_object() || !group["slides"].is_array() || group["slides"].empty()) return false;
        for (const auto& slide : group["slides"]) {
            if (!hasExactly(slide, {"id", "label", "elements"}) ||
                !slide["id"].is_string() || !slide["label"].is_string() ||
                !slide["elements"].is_array() || slide["elements"].size() != 1) return false;
            const auto& element = slide["elements"].front();
            if (!hasExactly(element, {"id", "kind", "text"}) ||
                !element["id"].is_string() || element["kind"] != "text" || !element["text"].is_string()) return false;
        }
    }
    return true;
}

inline Presentation readTextPresentation(std::istream& stream, std::string title) {
    Presentation presentation{std::move(title), {}};
    const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    if (stream.bad()) throw std::runtime_error("Could not read the selected text file.");
    const auto* bytes = reinterpret_cast<const uint8_t*>(text.data());
    size_t cursor = 0;
    CSTextLine range{};
    std::vector<CSLyricToken> tokens;
    while (cs_next_text_line(bytes, text.size(), &cursor, &range)) {
        const std::string_view line{text.data() + range.start, range.length};
        const auto start = line.find_first_not_of(" \t\r");
        if (start == std::string_view::npos) {
            tokens.push_back({0, 0, CS_LYRIC_BLANK});
            continue;
        }
        const auto end = line.find_last_not_of(" \t\r");
        const bool heading = end - start >= 2 && line[start] == '[' && line[end] == ']';
        tokens.push_back(heading
            ? CSLyricToken{range.start + start + 1, end - start - 1, CS_LYRIC_SECTION}
            : CSLyricToken{range.start + start, end - start + 1, CS_LYRIC_TEXT});
    }

    const bool succeeded = cs_build_lyrics(bytes, tokens.data(), tokens.size(), 0, false, false, &presentation,
        [](void* context, size_t, const uint8_t* name, size_t nameLength, const uint8_t* slide, size_t slideLength) {
            auto& output = *static_cast<Presentation*>(context);
            output.slides.push_back({std::string(reinterpret_cast<const char*>(name), nameLength), {},
                                     std::string(reinterpret_cast<const char*>(slide), slideLength)});
        }, nullptr);
    if (!succeeded) throw std::runtime_error("Could not build slides from the text file.");
    if (presentation.slides.empty()) throw std::runtime_error("The text file contains no slides.");
    return presentation;
}

template <typename MakeID>
nlohmann::json makeTextExportSlide(const Slide& slide, MakeID makeID) {
    return {
        {"id", makeID()}, {"label", slide.label},
        {"elements", nlohmann::json::array({{{"id", makeID()}, {"kind", "text"}, {"text", slide.text}}})}
    };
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
        groups.back().at("slides").push_back(makeTextExportSlide(slide, makeID));
    }
    return {{"id", makeID()}, {"name", presentation.name}, {"kind", "song"}, {"groups", std::move(groups)}};
}

inline std::pair<size_t, size_t> textExportSlidePosition(const nlohmann::json& document, size_t index) {
    const auto& groups = document.at("groups");
    std::vector<size_t> sizes;
    sizes.reserve(groups.size());
    for (const auto& group : groups) sizes.push_back(group.at("slides").size());
    const auto found = cs_group_slide(sizes.data(), sizes.size(), index);
    if (found.group < 0) throw std::out_of_range("Could not find the slide in the saved presentation.");
    return {static_cast<size_t>(found.group), static_cast<size_t>(found.slide)};
}

template <typename MakeID>
void insertTextExportSlide(nlohmann::json& document, size_t after, const Slide& slide, MakeID makeID) {
    const auto [group, row] = textExportSlidePosition(document, after);
    auto& slides = document.at("groups")[group].at("slides");
    slides.insert(slides.begin() + row + 1, makeTextExportSlide(slide, makeID));
}

inline void removeTextExportSlide(nlohmann::json& document, size_t index) {
    const auto [group, row] = textExportSlidePosition(document, index);
    auto& groups = document.at("groups");
    auto& slides = groups[group].at("slides");
    if (slides.size() == 1) groups.erase(group);
    else slides.erase(row);
}

inline bool canSwapTextExportSlides(const nlohmann::json& document, size_t first, size_t second) {
    return textExportSlidePosition(document, first).first == textExportSlidePosition(document, second).first;
}

inline void swapTextExportSlides(nlohmann::json& document, size_t first, size_t second) {
    const auto [group, firstRow] = textExportSlidePosition(document, first);
    const auto [otherGroup, secondRow] = textExportSlidePosition(document, second);
    if (group != otherGroup) throw std::invalid_argument("Slides can only move within their section.");
    auto& slides = document.at("groups")[group].at("slides");
    std::swap(slides[firstRow], slides[secondRow]);
}
