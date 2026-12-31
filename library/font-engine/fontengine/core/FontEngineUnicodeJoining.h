#ifndef FONT_ENGINE_UNICODE_JOINING_H
#define FONT_ENGINE_UNICODE_JOINING_H

#include <stdint.h>

typedef enum FontEngineJoiningType {
    FONT_ENGINE_JOINING_U = 0,
    FONT_ENGINE_JOINING_R = 1,
    FONT_ENGINE_JOINING_L = 2,
    FONT_ENGINE_JOINING_D = 3,
    FONT_ENGINE_JOINING_C = 4,
    FONT_ENGINE_JOINING_T = 5
} FontEngineJoiningType;

typedef struct FontEngineJoiningRange {
    uint32_t first;
    uint32_t last;
    unsigned char joining_type;
} FontEngineJoiningRange;

extern const FontEngineJoiningRange font_engine_unicode_joining_ranges_a[];
extern const uint32_t font_engine_unicode_joining_ranges_a_count;
extern const FontEngineJoiningRange font_engine_unicode_joining_ranges_b[];
extern const uint32_t font_engine_unicode_joining_ranges_b_count;

FontEngineJoiningType font_engine_unicode_joining_type(uint32_t codepoint);
int font_engine_unicode_is_arabic_script_character(uint32_t codepoint);

#endif
