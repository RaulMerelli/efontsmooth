#include "fontengine/reader/SfntGsub.h"

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus fe_sfnt_gsub_class_value(const SfntGsubPlan *plan, uint32_t class_def,
                                              uint32_t glyph_id, uint16_t *out_class)
{
    uint16_t format, count, index;
    if (plan == 0 || out_class == 0 || !range(plan->length, class_def, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = u16(plan->bytes + class_def);
    *out_class = 0u;
    if (format == 1u) {
        uint16_t first, count;
        if (!range(plan->length, class_def, 6u))
            return FONT_ENGINE_INVALID_FONT;
        first = u16(plan->bytes + class_def + 2u);
        count = u16(plan->bytes + class_def + 4u);
        if (count > (plan->length - class_def - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph_id >= first && glyph_id - first < count)
            *out_class = u16(plan->bytes + class_def + 6u + (glyph_id - first) * 2u);
        return FONT_ENGINE_OK;
    }
    if (format != 2u)
        return FONT_ENGINE_INVALID_FONT;
    count = u16(plan->bytes + class_def + 2u);
    if (count > (plan->length - class_def - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = plan->bytes + class_def + 4u + index * 6u;
        uint16_t first = u16(record), last = u16(record + 2u);
        if (first > last)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph_id >= first && glyph_id <= last)
            *out_class = u16(record + 4u);
    }
    return FONT_ENGINE_OK;
}
