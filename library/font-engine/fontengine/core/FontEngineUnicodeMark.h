#ifndef FONT_ENGINE_UNICODE_MARK_H
#define FONT_ENGINE_UNICODE_MARK_H

#include <stdint.h>

typedef struct FontEngineMarkRange {
    uint32_t first;
    uint32_t last;
    unsigned char mark_class;
} FontEngineMarkRange;

extern const FontEngineMarkRange font_engine_unicode_mark_ranges_a[];
extern const uint32_t font_engine_unicode_mark_ranges_a_count;
extern const FontEngineMarkRange font_engine_unicode_mark_ranges_b[];
extern const uint32_t font_engine_unicode_mark_ranges_b_count;

/* Unicode General_Category mark class: 0 none, 1 Mn/Me, 2 Mc. */
int font_engine_unicode_mark_class(uint32_t codepoint);

#endif
