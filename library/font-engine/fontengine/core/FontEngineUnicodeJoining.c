#include "fontengine/core/FontEngineUnicodeJoining.h"

static int find_joining_range(const FontEngineJoiningRange *ranges, uint32_t count, uint32_t codepoint)

{
    uint32_t low = 0u;
    uint32_t high = count;

    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;

        if (codepoint < ranges[middle].first)
            high = middle;
        else if (codepoint > ranges[middle].last)
            low = middle + 1u;
        else
            return ranges[middle].joining_type;
    }
    return FONT_ENGINE_JOINING_U;
}

FontEngineJoiningType font_engine_unicode_joining_type(uint32_t codepoint)

{
    int joining_type = find_joining_range(font_engine_unicode_joining_ranges_a,
                                          font_engine_unicode_joining_ranges_a_count, codepoint);

    if (joining_type == FONT_ENGINE_JOINING_U)
        joining_type = find_joining_range(font_engine_unicode_joining_ranges_b,
                                          font_engine_unicode_joining_ranges_b_count, codepoint);
    return (FontEngineJoiningType)joining_type;
}

int font_engine_unicode_is_arabic_script_character(uint32_t codepoint)

{
    return (codepoint >= 0x0600u && codepoint <= 0x08ffu) || (codepoint >= 0xfb50u && codepoint <= 0xfdffu) ||
           (codepoint >= 0xfe70u && codepoint <= 0xfeffu);
}
