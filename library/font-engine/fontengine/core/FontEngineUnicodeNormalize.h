#ifndef FONT_ENGINE_UNICODE_NORMALIZE_H
#define FONT_ENGINE_UNICODE_NORMALIZE_H

#include <stdint.h>

typedef struct FontEngineUnicodeClasses { uint32_t first, last, value; } FontEngineUnicodeClasses;
typedef struct FontEngineUnicodeDecompositions { uint32_t code, first, second; } FontEngineUnicodeDecompositions;
typedef struct FontEngineUnicodeCompositions { uint32_t first, second, code; } FontEngineUnicodeCompositions;

extern const FontEngineUnicodeClasses font_engine_unicode_classes_0[], font_engine_unicode_classes_1[];
extern const FontEngineUnicodeDecompositions font_engine_unicode_decompositions_0[],
    font_engine_unicode_decompositions_1[], font_engine_unicode_decompositions_2[],
    font_engine_unicode_decompositions_3[], font_engine_unicode_decompositions_4[],
    font_engine_unicode_decompositions_5[];
extern const FontEngineUnicodeCompositions font_engine_unicode_compositions_0[],
    font_engine_unicode_compositions_1[], font_engine_unicode_compositions_2[];
extern const uint32_t font_engine_unicode_classes_0_count, font_engine_unicode_classes_1_count;
extern const uint32_t font_engine_unicode_decompositions_0_count, font_engine_unicode_decompositions_1_count,
    font_engine_unicode_decompositions_2_count, font_engine_unicode_decompositions_3_count,
    font_engine_unicode_decompositions_4_count, font_engine_unicode_decompositions_5_count;
extern const uint32_t font_engine_unicode_compositions_0_count, font_engine_unicode_compositions_1_count,
    font_engine_unicode_compositions_2_count;

uint32_t font_engine_unicode_combining_class(uint32_t code);
int font_engine_unicode_decompose(uint32_t code, uint32_t *first, uint32_t *second);
uint32_t font_engine_unicode_compose(uint32_t first, uint32_t second);

#endif
