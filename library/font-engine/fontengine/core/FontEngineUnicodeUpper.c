#include "fontengine/core/FontEngineUnicodeUpper.h"

static int contains(const FontEngineUpperRange *ranges, uint32_t count, uint32_t scalar)
{
    uint32_t low = 0u;
    while (low < count) {
        uint32_t mid = low + (count - low) / 2u;
        if (scalar < ranges[mid].first)
            count = mid;
        else if (scalar > ranges[mid].last)
            low = mid + 1u;
        else
            return 1;
    }
    return 0;
}

int font_engine_unicode_is_lowercase(uint32_t scalar)
{
    return contains(font_engine_upper_ranges_a, font_engine_upper_ranges_a_count, scalar) ||
           contains(font_engine_upper_ranges_b, font_engine_upper_ranges_b_count, scalar);
}
