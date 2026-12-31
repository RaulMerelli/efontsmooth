#ifndef FONT_ENGINE_UNICODE_UPPER_H
#define FONT_ENGINE_UNICODE_UPPER_H

#include <stdint.h>

typedef struct FontEngineUpperRange {
    uint32_t first, last;
} FontEngineUpperRange;

extern const FontEngineUpperRange font_engine_upper_ranges_a[];
extern const uint32_t font_engine_upper_ranges_a_count;
extern const FontEngineUpperRange font_engine_upper_ranges_b[];
extern const uint32_t font_engine_upper_ranges_b_count;
int font_engine_unicode_is_lowercase(uint32_t scalar);

#endif
