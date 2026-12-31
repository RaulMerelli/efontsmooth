/* Unicode mark classification uses generated Unicode 17.0.0 ranges. */
#include "fontengine/core/FontEngineUnicodeMark.h"

static int find_mark_range(const FontEngineMarkRange *ranges, uint32_t count, uint32_t codepoint)
{
    uint32_t low = 0u;
    uint32_t high = count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        if (codepoint < ranges[middle].first)
            high = middle;
        else if (codepoint > ranges[middle].last)
            low = middle + 1u;
        else
            return ranges[middle].mark_class;
    }
    return 0;
}

int font_engine_unicode_mark_class(uint32_t codepoint)
{
    int mark_class;
    /* The first Unicode 17 mark is U+0300. */
    if (codepoint < 0x0300u)
        return 0;
    mark_class = find_mark_range(font_engine_unicode_mark_ranges_a,
                                     font_engine_unicode_mark_ranges_a_count, codepoint);
    if (mark_class == 0)
        mark_class = find_mark_range(font_engine_unicode_mark_ranges_b,
                                     font_engine_unicode_mark_ranges_b_count, codepoint);
    return mark_class;
}
