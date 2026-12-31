#ifndef FONT_ENGINE_UNICODE_FOLD_H
#define FONT_ENGINE_UNICODE_FOLD_H

#include <stdint.h>

typedef struct FontEngineUnicodeFoldRange {
    uint32_t first;
    uint32_t last;
    int32_t delta;
} FontEngineUnicodeFoldRange;

typedef struct FontEngineUnicodeExpansion {
    uint32_t source;
    uint8_t length;
    uint32_t values[3];
} FontEngineUnicodeExpansion;

extern const FontEngineUnicodeFoldRange font_engine_fold_ranges_a[];
extern const uint32_t font_engine_fold_ranges_a_count;
extern const FontEngineUnicodeFoldRange font_engine_fold_ranges_b[];
extern const uint32_t font_engine_fold_ranges_b_count;
extern const FontEngineUnicodeExpansion font_engine_fold_expansions[];
extern const uint32_t font_engine_fold_expansions_count;

int font_engine_family_name_equal(const uint16_t *left, uint32_t left_length, const uint16_t *right,
                                      uint32_t right_length);

#endif
