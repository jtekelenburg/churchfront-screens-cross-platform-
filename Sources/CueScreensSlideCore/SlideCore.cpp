#include "CueScreensSlideCore.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

bool cs_valid_slide(ptrdiff_t count, ptrdiff_t index) {
    return index >= 0 && index < count;
}

ptrdiff_t cs_index_after_slide_move(ptrdiff_t index, ptrdiff_t from, ptrdiff_t to) {
    if (index == from) return to;
    if (from < index && index <= to) return index - 1;
    if (to <= index && index < from) return index + 1;
    return index;
}

CSGroupSlide cs_group_slide(const size_t *group_sizes, size_t group_count, size_t index) {
    for (size_t group = 0; group < group_count; ++group) {
        if (index < group_sizes[group]) {
            CSGroupSlide found = { (ptrdiff_t)group, (ptrdiff_t)index };
            return found;
        }
        index -= group_sizes[group];
    }
    CSGroupSlide missing = { -1, -1 };
    return missing;
}

ptrdiff_t cs_first_enabled_slide(ptrdiff_t count, ptrdiff_t index, ptrdiff_t step,
                                              const void *context, CSSlideEnabled enabled) {
    while (cs_valid_slide(count, index)) {
        if (!enabled || enabled(context, index)) return index;
        if (step == 0 || step < -index || step >= count - index) break;
        index += step;
    }
    return -1;
}

CSSlideRemoval cs_plan_slide_removal(ptrdiff_t count, ptrdiff_t index, ptrdiff_t live_index,
                                                   bool allow_empty, bool allow_live) {
    CSSlideRemoval result = {
        cs_valid_slide(count, index) && (allow_empty || count > 1) && (allow_live || index != live_index),
        live_index
    };
    if (result.allowed && index <= live_index) {
        result.live_index = index == live_index ? -1 : live_index - 1;
    }
    return result;
}

size_t cs_arranged_group_order(const uint8_t *group_bytes, const CSGroupKey *groups, size_t group_count,
                               const uint8_t *request_bytes, const CSGroupKey *requests, size_t request_count,
                               size_t *indices) {
    const auto key = [](const uint8_t *bytes, CSGroupKey entry) -> std::string_view {
        if (!entry.length) return {};
        return {reinterpret_cast<const char *>(bytes + entry.start), entry.length};
    };
    size_t written = 0;
    for (size_t i = 0; i < request_count; ++i) {
        if (!requests[i].length) continue;
        const auto wanted = key(request_bytes, requests[i]);
        for (size_t j = 0; j < group_count; ++j) {
            if (key(group_bytes, groups[j]) == wanted) {
                indices[written++] = j;
                break;
            }
        }
    }
    return written;
}

bool cs_next_text_line(const uint8_t *bytes, size_t count, size_t *cursor, CSTextLine *line) {
    size_t start = *cursor;
    if (start == 0 && count >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) start = 3;
    if (start >= count) return false;
    size_t end = start;
    while (end < count && bytes[end] != '\n') ++end;
    *cursor = end < count ? end + 1 : end;
    if (end < count && end > start && bytes[end - 1] == '\r') --end;
    line->start = start;
    line->length = end - start;
    return true;
}

namespace {
struct Section {
    std::string name;
    std::vector<std::string> slides;
};

const uint8_t *utf8(const std::string& text) {
    return reinterpret_cast<const uint8_t *>(text.data());
}
}

bool cs_build_lyrics(const uint8_t *bytes, const CSLyricToken *tokens, size_t token_count,
                     size_t lines_per_slide, bool default_verse, bool merge_repetitions,
                     void *context, CSLyricSlide emit, CSLyricEqual equal) {
    try {
        std::vector<Section> sections;
        Section section{default_verse ? "Verse 1" : "", {}};
        std::string stanza;
        size_t line_count = 0;
        const auto flush_stanza = [&] {
            if (line_count == 0) return;
            section.slides.push_back(std::move(stanza));
            stanza.clear();
            line_count = 0;
        };
        const auto flush_section = [&] {
            flush_stanza();
            if (!section.slides.empty()) sections.push_back(std::move(section));
            section = {};
        };
        for (size_t i = 0; i < token_count; ++i) {
            const auto& token = tokens[i];
            if (token.kind == CS_LYRIC_BLANK) {
                flush_stanza();
                continue;
            }
            const char *value = token.length ? reinterpret_cast<const char *>(bytes + token.start) : "";
            if (token.kind == CS_LYRIC_SECTION) {
                flush_section();
                section.name.assign(value, token.length);
                continue;
            }
            if (line_count) stanza += '\n';
            stanza.append(value, token.length);
            ++line_count;
            if (lines_per_slide && line_count == lines_per_slide) flush_stanza();
        }
        flush_section();

        const auto same = [&](const std::string& lhs, const std::string& rhs) {
            return equal ? equal(utf8(lhs), lhs.size(), utf8(rhs), rhs.size()) : lhs == rhs;
        };
        std::vector<const Section *> emitted;
        for (const auto& item : sections) {
            if (merge_repetitions) {
                const auto first = std::find_if(emitted.begin(), emitted.end(),
                    [&](const auto* previous) { return same(previous->name, item.name); });
                if (first != emitted.end() && item.slides.size() == (*first)->slides.size() &&
                    std::equal(item.slides.begin(), item.slides.end(), (*first)->slides.begin(), same)) continue;
            }
            for (const auto& slide : item.slides) {
                emit(context, emitted.size(), utf8(item.name), item.name.size(), utf8(slide), slide.size());
            }
            emitted.push_back(&item);
        }
        return true;
    } catch (...) {
        return false;
    }
}
