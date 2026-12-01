#ifndef CUE_SCREENS_SLIDE_CORE_H
#define CUE_SCREENS_SLIDE_CORE_H

#include <stdbool.h>
#include <stddef.h>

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

#endif
