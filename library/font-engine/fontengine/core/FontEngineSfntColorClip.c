#include "fontengine/core/FontEngineSfntColorClip.h"
#include "fontengine/core/FontEngineSfntColorVariation.h"

#include <math.h>
#include <string.h>

static uint16_t colr_clip_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t colr_clip_u24(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
}

static uint32_t colr_clip_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int32_t colr_clip_s16(const unsigned char *bytes)
{
    uint32_t value = colr_clip_u16(bytes);
    return value >= 0x8000u ? (int32_t)value - 0x10000 : (int32_t)value;
}

static int colr_clip_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus font_engine_colr_clip_box_parse(const unsigned char *colr, uint32_t colr_length,
                                                        const SfntHvar *variation_store, uint32_t glyph_id,
                                                        FontEngineColorClipBox *out_clip_box)
{
    uint32_t list_offset;
    uint32_t record_count;
    uint32_t records_end;
    uint32_t low;
    uint32_t high;
    uint32_t selected = 0xffffffffu;
    uint32_t clip_offset;
    uint32_t clip_box_offset;
    uint32_t var_index_base;
    uint32_t coordinate;
    uint32_t values_offset;
    uint32_t value_count;
    int32_t values[4];
    uint8_t format;
    if (colr == 0 || out_clip_box == 0 || colr_length < 34u || glyph_id > 0xffffu)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_clip_box, 0, sizeof(*out_clip_box));
    list_offset = colr_clip_u32(colr + 22u);
    if (list_offset == 0u)
        return FONT_ENGINE_OK;
    if (!colr_clip_range(colr_length, list_offset, 5u) || colr[list_offset] != 1u)
        return FONT_ENGINE_INVALID_FONT;
    record_count = colr_clip_u32(colr + list_offset + 1u);
    if (record_count > (colr_length - list_offset - 5u) / 7u)
        return FONT_ENGINE_INVALID_FONT;
    records_end = 5u + record_count * 7u;
    low = 0u;
    high = record_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const unsigned char *record = colr + list_offset + 5u + middle * 7u;
        uint32_t start_glyph = colr_clip_u16(record);
        uint32_t end_glyph = colr_clip_u16(record + 2u);
        if (start_glyph > end_glyph)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph_id < start_glyph)
            high = middle;
        else if (glyph_id > end_glyph)
            low = middle + 1u;
        else {
            selected = middle;
            break;
        }
    }
    if (selected == 0xffffffffu)
        return FONT_ENGINE_OK;
    if (selected != 0u) {
        const unsigned char *previous = colr + list_offset + 5u + (selected - 1u) * 7u;
        const unsigned char *current = colr + list_offset + 5u + selected * 7u;
        if (colr_clip_u16(previous) > colr_clip_u16(previous + 2u) ||
            colr_clip_u16(previous + 2u) >= colr_clip_u16(current))
            return FONT_ENGINE_INVALID_FONT;
    }
    if (selected + 1u < record_count) {
        const unsigned char *current = colr + list_offset + 5u + selected * 7u;
        const unsigned char *next = colr + list_offset + 5u + (selected + 1u) * 7u;
        if (colr_clip_u16(next) > colr_clip_u16(next + 2u) ||
            colr_clip_u16(current + 2u) >= colr_clip_u16(next))
            return FONT_ENGINE_INVALID_FONT;
    }
    {
        const unsigned char *record = colr + list_offset + 5u + selected * 7u;
        clip_offset = colr_clip_u24(record + 4u);
    }
    if (clip_offset < records_end || clip_offset > colr_length - list_offset)
        return FONT_ENGINE_INVALID_FONT;
    clip_box_offset = list_offset + clip_offset;
    if (!colr_clip_range(colr_length, clip_box_offset, 1u))
        return FONT_ENGINE_INVALID_FONT;
    format = colr[clip_box_offset];
    if (format == 1u) {
        if (!colr_clip_range(colr_length, clip_box_offset, 9u))
            return FONT_ENGINE_INVALID_FONT;
        values_offset = clip_box_offset + 1u;
        value_count = 4u;
        var_index_base = 0xffffffffu;
    } else if (format == 2u) {
        if (!colr_clip_range(colr_length, clip_box_offset, 13u) || variation_store == 0)
            return FONT_ENGINE_INVALID_FONT;
        values_offset = clip_box_offset + 1u;
        value_count = 4u;
        var_index_base = colr_clip_u32(colr + clip_box_offset + 9u);
    } else
        return FONT_ENGINE_INVALID_FONT;
    for (coordinate = 0u; coordinate < value_count; ++coordinate) {
        int32_t value = colr_clip_s16(colr + values_offset + coordinate * 2u);
        double varied;
        FontEngineStatus status = font_engine_colr_var_coordinate(
            colr, colr_length, variation_store, var_index_base, coordinate, value, &varied);
        if (status != FONT_ENGINE_OK)
            return status;
        /* Expand the clip in design units before scaling to device pixels. */
        varied = coordinate < 2u ? floor(varied) : ceil(varied);
        if (!(varied >= -2147483648.0 && varied <= 2147483647.0))
            return FONT_ENGINE_INVALID_FONT;
        values[coordinate] = (int32_t)varied;
    }
    out_clip_box->x_min = values[0];
    out_clip_box->y_min = values[1];
    out_clip_box->x_max = values[2];
    out_clip_box->y_max = values[3];
    if (out_clip_box->x_min >= out_clip_box->x_max || out_clip_box->y_min >= out_clip_box->y_max)
        return FONT_ENGINE_INVALID_FONT;
    out_clip_box->present = 1;
    return FONT_ENGINE_OK;
}
