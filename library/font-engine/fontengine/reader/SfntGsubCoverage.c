#include "fontengine/reader/SfntGsub.h"

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus fe_sfnt_gsub_coverage_index(const unsigned char *bytes, uint32_t length, uint32_t offset,
                                                 uint32_t glyph, uint16_t *out_index)
{
    uint16_t format, count, index;
    if (bytes == 0 || out_index == 0 || !range(length, offset, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = u16(bytes + offset);
    count = u16(bytes + offset + 2u);
    if (format == 1u) {
        if (count > (length - offset - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index)
            if (u16(bytes + offset + 4u + index * 2u) == glyph) {
                *out_index = index;
                return FONT_ENGINE_OK;
            }
        return FONT_ENGINE_NOT_FOUND;
    }
    if (format == 2u) {
        if (count > (length - offset - 4u) / 6u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index) {
            const unsigned char *record = bytes + offset + 4u + index * 6u;
            uint16_t first = u16(record), last = u16(record + 2u), start = u16(record + 4u);
            if (first > last)
                return FONT_ENGINE_INVALID_FONT;
            if (glyph >= first && glyph <= last) {
                *out_index = (uint16_t)(start + glyph - first);
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    return FONT_ENGINE_INVALID_FONT;
}
