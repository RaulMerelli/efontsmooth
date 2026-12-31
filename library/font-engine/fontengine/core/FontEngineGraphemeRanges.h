#ifndef FONT_ENGINE_GRAPHEME_RANGES_H
#define FONT_ENGINE_GRAPHEME_RANGES_H

#include <stdint.h>

typedef struct FontEngineGraphemeRange {
    uint32_t first;
    uint32_t last;
} FontEngineGraphemeRange;

#define FE_GRAPHEME_RANGE_DECL(name)                                                                        \
    extern const FontEngineGraphemeRange fe_grapheme_##name[];                                           \
    extern const uint32_t fe_grapheme_##name##_count

FE_GRAPHEME_RANGE_DECL(control);
FE_GRAPHEME_RANGE_DECL(extend);
FE_GRAPHEME_RANGE_DECL(prepend);
FE_GRAPHEME_RANGE_DECL(spacing_mark);
FE_GRAPHEME_RANGE_DECL(regional_indicator);
FE_GRAPHEME_RANGE_DECL(zwj);
FE_GRAPHEME_RANGE_DECL(extended_pictographic);
FE_GRAPHEME_RANGE_DECL(incb_consonant);
FE_GRAPHEME_RANGE_DECL(incb_extend);
FE_GRAPHEME_RANGE_DECL(incb_linker);

#undef FE_GRAPHEME_RANGE_DECL

#endif
