#include "fontengine/reader/SfntGdef.h"

#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static FontEngineStatus validate_class_definition(const SfntGdef *gdef, uint32_t offset,
                                                     uint16_t max_class)
{
    uint32_t count, index;
    uint16_t format;
    if (gdef->bytes == 0 || offset == 0u)
        return FONT_ENGINE_OK;
    if (!has_bytes(gdef->length, offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(gdef->bytes + offset);
    if (format == 1u) {
        if (!has_bytes(gdef->length, offset, 6u))
            return FONT_ENGINE_INVALID_FONT;
        count = read_be16(gdef->bytes + offset + 4u);
        if (count > (gdef->length - offset - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index)
            if (read_be16(gdef->bytes + offset + 6u + index * 2u) > max_class)
                return FONT_ENGINE_INVALID_FONT;
        return FONT_ENGINE_OK;
    }
    if (format == 2u) {
        uint16_t previous_end = 0u;
        if (!has_bytes(gdef->length, offset, 4u))
            return FONT_ENGINE_INVALID_FONT;
        count = read_be16(gdef->bytes + offset + 2u);
        if (count > (gdef->length - offset - 4u) / 6u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index) {
            const unsigned char *range = gdef->bytes + offset + 4u + index * 6u;
            uint16_t first = read_be16(range), last = read_be16(range + 2u);
            if (first > last || (index != 0u && first <= previous_end) || read_be16(range + 4u) > max_class)
                return FONT_ENGINE_INVALID_FONT;
            previous_end = last;
        }
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_UNSUPPORTED;
}

FontEngineStatus fe_sfnt_gdef_view_init(const SfntDirectory *directory, SfntGdef *out_gdef)
{
    const SfntTable *table;
    const unsigned char *bytes;
    uint16_t major, minor;
    if (directory == 0 || out_gdef == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_gdef, 0, sizeof(*out_gdef));
    table = fe_sfnt_directory_find(directory, 0x47444546u);
    if (table == 0)
        return FONT_ENGINE_OK;
    if (table->length < 12u)
        return FONT_ENGINE_INVALID_FONT;
    bytes = directory->bytes + table->offset;
    major = read_be16(bytes);
    minor = read_be16(bytes + 2u);
    if (major != 1u || minor > 3u || (minor >= 2u && table->length < 14u) ||
        (minor >= 3u && table->length < 18u))
        return FONT_ENGINE_INVALID_FONT;
    out_gdef->bytes = bytes;
    out_gdef->length = table->length;
    out_gdef->glyph_class_offset = read_be16(bytes + 4u);
    out_gdef->mark_attach_class_offset = read_be16(bytes + 10u);
    if (minor >= 2u)
        out_gdef->mark_glyph_sets_offset = read_be16(bytes + 12u);
    if (minor >= 3u)
        out_gdef->item_variation_store_offset = read_be32(bytes + 14u);
    if ((out_gdef->glyph_class_offset != 0u &&
         !has_bytes(out_gdef->length, out_gdef->glyph_class_offset, 2u)) ||
        (out_gdef->mark_attach_class_offset != 0u &&
         !has_bytes(out_gdef->length, out_gdef->mark_attach_class_offset, 2u)) ||
        (out_gdef->mark_glyph_sets_offset != 0u &&
         !has_bytes(out_gdef->length, out_gdef->mark_glyph_sets_offset, 4u)) ||
        (out_gdef->item_variation_store_offset != 0u &&
         !has_bytes(out_gdef->length, out_gdef->item_variation_store_offset, 8u)))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gdef_validate_classes(const SfntGdef *gdef)
{
    FontEngineStatus status;
    if (gdef == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = validate_class_definition(gdef, gdef->glyph_class_offset, 4u);
    if (status != FONT_ENGINE_OK)
        return status;
    return validate_class_definition(gdef, gdef->mark_attach_class_offset, 0xffffu);
}

static FontEngineStatus class_value(const SfntGdef *gdef, uint32_t offset, uint32_t glyph_id,
                                       uint16_t max_class, uint16_t *out_class)
{
    uint16_t format;
    if (gdef == 0 || out_class == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_class = 0u;
    if (gdef->bytes == 0 || offset == 0u)
        return FONT_ENGINE_OK;
    if (!has_bytes(gdef->length, offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(gdef->bytes + offset);
    if (format == 1u) {
        uint32_t start, count;
        if (!has_bytes(gdef->length, offset, 6u))
            return FONT_ENGINE_INVALID_FONT;
        start = read_be16(gdef->bytes + offset + 2u);
        count = read_be16(gdef->bytes + offset + 4u);
        if (count > (gdef->length - offset - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph_id >= start && glyph_id - start < count)
            *out_class = read_be16(gdef->bytes + offset + 6u + (glyph_id - start) * 2u);
    } else if (format == 2u) {
        uint32_t low = 0u, high;
        if (!has_bytes(gdef->length, offset, 4u) ||
            read_be16(gdef->bytes + offset + 2u) > (gdef->length - offset - 4u) / 6u)
            return FONT_ENGINE_INVALID_FONT;
        high = read_be16(gdef->bytes + offset + 2u);
        while (low < high) {
            uint32_t middle = low + (high - low) / 2u;
            const unsigned char *range = gdef->bytes + offset + 4u + middle * 6u;
            uint32_t first = read_be16(range), last = read_be16(range + 2u);
            if (glyph_id < first)
                high = middle;
            else if (glyph_id > last)
                low = middle + 1u;
            else {
                *out_class = read_be16(range + 4u);
                break;
            }
        }
    } else
        return FONT_ENGINE_UNSUPPORTED;
    return *out_class > max_class ? FONT_ENGINE_INVALID_FONT : FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gdef_glyph_class(const SfntGdef *gdef, uint32_t glyph_id, uint16_t *out_class)
{
    return class_value(gdef, gdef != 0 ? gdef->glyph_class_offset : 0u, glyph_id, 4u, out_class);
}

FontEngineStatus fe_sfnt_gdef_mark_attachment_class(const SfntGdef *gdef, uint32_t glyph_id,
                                                        uint16_t *out_class)
{
    return class_value(gdef, gdef != 0 ? gdef->mark_attach_class_offset : 0u, glyph_id, 0xffffu, out_class);
}

FontEngineStatus fe_sfnt_gdef_mark_filtering_set_contains(const SfntGdef *gdef, uint16_t set_index,
                                                              uint32_t glyph_id, int *out_contains)
{
    uint32_t sets, coverage, coverage_offset, count, index;
    uint16_t format, set_count;
    if (gdef == 0 || out_contains == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_contains = 0;
    if (gdef->bytes == 0 || gdef->mark_glyph_sets_offset == 0u)
        return FONT_ENGINE_INVALID_FONT;
    sets = gdef->mark_glyph_sets_offset;
    if (!has_bytes(gdef->length, sets, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(gdef->bytes + sets);
    set_count = read_be16(gdef->bytes + sets + 2u);
    if (format != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    if (set_count > (gdef->length - sets - 4u) / 4u || set_index >= set_count)
        return FONT_ENGINE_INVALID_FONT;
    coverage_offset = read_be32(gdef->bytes + sets + 4u + (uint32_t)set_index * 4u);
    if (coverage_offset == 0u || coverage_offset > gdef->length - sets)
        return FONT_ENGINE_INVALID_FONT;
    coverage = sets + coverage_offset;
    if (!has_bytes(gdef->length, coverage, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(gdef->bytes + coverage);
    count = read_be16(gdef->bytes + coverage + 2u);
    if (format == 1u) {
        if (count > (gdef->length - coverage - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index)
            if (read_be16(gdef->bytes + coverage + 4u + index * 2u) == glyph_id) {
                *out_contains = 1;
                break;
            }
        return FONT_ENGINE_OK;
    }
    if (format != 2u || count > (gdef->length - coverage - 4u) / 6u)
        return format == 2u ? FONT_ENGINE_INVALID_FONT : FONT_ENGINE_UNSUPPORTED;
    for (index = 0u; index < count; ++index) {
        const unsigned char *range = gdef->bytes + coverage + 4u + index * 6u;
        uint32_t first = read_be16(range), last = read_be16(range + 2u);
        if (first > last)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph_id >= first && glyph_id <= last) {
            *out_contains = 1;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_OK;
}
