#ifndef CUE_SCREENS_SLIDE_CORE_H
#define CUE_SCREENS_SLIDE_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    ptrdiff_t group;
    ptrdiff_t slide;
} CSGroupSlide;

typedef struct {
    bool allowed;
    ptrdiff_t live_index;
} CSSlideRemoval;

typedef bool (*CSSlideEnabled)(const void *context, ptrdiff_t index);

bool cs_valid_slide(ptrdiff_t count, ptrdiff_t index);
// Returns the new position of index after moving from to the destination to.
ptrdiff_t cs_index_after_slide_move(ptrdiff_t index, ptrdiff_t from, ptrdiff_t to);
CSGroupSlide cs_group_slide(const size_t *group_sizes, size_t group_count, size_t index);
ptrdiff_t cs_first_enabled_slide(ptrdiff_t count, ptrdiff_t index, ptrdiff_t step,
                                const void *context, CSSlideEnabled enabled);
CSSlideRemoval cs_plan_slide_removal(ptrdiff_t count, ptrdiff_t index, ptrdiff_t live_index,
                                    bool allow_empty, bool allow_live);

typedef struct {
    size_t start;
    size_t length;
} CSGroupKey;

// Output has room for request_count indices. Missing keys are skipped and
// repeated keys keep their occurrence. Duplicate source keys use the first.
size_t cs_arranged_group_order(const uint8_t *group_bytes, const CSGroupKey *groups, size_t group_count,
                               const uint8_t *request_bytes, const CSGroupKey *requests, size_t request_count,
                               size_t *indices);

typedef struct {
    size_t start;
    size_t length;
} CSTextLine;

// The caller owns the input and starts the cursor at zero. A UTF-8 BOM is
// skipped on the first line. LF and CRLF delimit lines.
bool cs_next_text_line(const uint8_t *bytes, size_t count, size_t *cursor, CSTextLine *line);

typedef enum {
    CS_LYRIC_BLANK,
    CS_LYRIC_TEXT,
    CS_LYRIC_SECTION
} CSLyricTokenKind;

typedef struct {
    size_t start;
    size_t length;
    CSLyricTokenKind kind;
} CSLyricToken;

typedef void (*CSLyricSlide)(void *context, size_t section, const uint8_t *name, size_t name_length,
                            const uint8_t *text, size_t text_length);
typedef bool (*CSLyricEqual)(const uint8_t *lhs, size_t lhs_length, const uint8_t *rhs, size_t rhs_length);

// Tokens refer to slices of bytes. Callbacks borrow strings only for the
// duration of the call. No output is emitted until grouping finishes.
bool cs_build_lyrics(const uint8_t *bytes, const CSLyricToken *tokens, size_t token_count,
                     size_t lines_per_slide, bool default_verse, bool merge_repetitions,
                     void *context, CSLyricSlide emit, CSLyricEqual equal);

#ifdef __cplusplus
}
#endif

#endif
