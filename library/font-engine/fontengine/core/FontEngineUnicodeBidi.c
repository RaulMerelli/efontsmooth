/* Unicode 17.0.0 bidi classes from DerivedBidiClass.txt. */
#include "fontengine/core/FontEngineUnicodeBidi.h"
#include "fontengine/core/FontEngineUnicodeBidiPairs.h"
extern const FontEngineBidiRange font_engine_unicode_bidi_ranges_A[];
extern const uint32_t font_engine_unicode_bidi_ranges_A_count;
extern const FontEngineBidiRange font_engine_unicode_bidi_ranges_B[];
extern const uint32_t font_engine_unicode_bidi_ranges_B_count;
static int find_range(const FontEngineBidiRange *ranges, uint32_t count, uint32_t cp,
                      FontEngineBidiClass *result)
{
    uint32_t low = 0u, high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (cp < ranges[middle].first) high = middle;
        else if (cp > ranges[middle].last) low = middle + 1u;
        else { *result = (FontEngineBidiClass)ranges[middle].bidi_class; return 1; }
    }
    return 0;
}
FontEngineBidiClass font_engine_unicode_bidi_class(uint32_t cp)
{
    FontEngineBidiClass result;
    if (cp > 0x10ffffu) return FONT_ENGINE_BIDI_L;
    if (find_range(font_engine_unicode_bidi_ranges_A, font_engine_unicode_bidi_ranges_A_count, cp, &result) ||
        find_range(font_engine_unicode_bidi_ranges_B, font_engine_unicode_bidi_ranges_B_count, cp, &result))
        return result;
    return FONT_ENGINE_BIDI_L;
}

int font_engine_unicode_bidi_bracket(uint32_t scalar, uint32_t *paired, int *is_open)
{
    uint32_t low = 0u;
    uint32_t high = font_engine_bidi_bracket_count;
    if (paired == 0 || is_open == 0)
        return 0;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (scalar < font_engine_bidi_brackets[middle].scalar)
            high = middle;
        else if (scalar > font_engine_bidi_brackets[middle].scalar)
            low = middle + 1u;
        else {
            *paired = font_engine_bidi_brackets[middle].paired;
            *is_open = font_engine_bidi_brackets[middle].type == 1u;
            return font_engine_bidi_brackets[middle].type != 0u;
        }
    }
    return 0;
}

uint32_t font_engine_unicode_bidi_mirror(uint32_t scalar)
{
    uint32_t low = 0u;
    uint32_t high = font_engine_bidi_mirror_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (scalar < font_engine_bidi_mirrors[middle].scalar)
            high = middle;
        else if (scalar > font_engine_bidi_mirrors[middle].scalar)
            low = middle + 1u;
        else
            return font_engine_bidi_mirrors[middle].mirrored;
    }
    return scalar;
}
