#ifndef CUE_SCREENS_SLIDE_CORE_H
#define CUE_SCREENS_SLIDE_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    ptrdiff_t group;
    ptrdiff_t slide;
} CSGroupSlide;

typedef struct {
    bool allowed;
    ptrdiff_t live_index;
} CSSlideRemoval;

typedef bool (*CSSlideEnabled)(const void *context, ptrdiff_t index);

static inline bool cs_valid_slide(ptrdiff_t count, ptrdiff_t index) {
    return index >= 0 && index < count;
}

static inline CSGroupSlide cs_group_slide(const size_t *group_sizes, size_t group_count, size_t index) {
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

static inline ptrdiff_t cs_first_enabled_slide(ptrdiff_t count, ptrdiff_t index, ptrdiff_t step,
                                              const void *context, CSSlideEnabled enabled) {
    while (cs_valid_slide(count, index)) {
        if (!enabled || enabled(context, index)) return index;
        if (step == 0 || step < -index || step >= count - index) break;
        index += step;
    }
    return -1;
}

static inline CSSlideRemoval cs_plan_slide_removal(ptrdiff_t count, ptrdiff_t index, ptrdiff_t live_index,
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

typedef struct {
    size_t start;
    size_t length;
} CSTextLine;

// The caller owns the input and starts the cursor at zero. A UTF-8 BOM is
// skipped on the first line. LF and CRLF delimit lines.
static inline bool cs_next_text_line(const uint8_t *bytes, size_t count, size_t *cursor, CSTextLine *line) {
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

#endif
