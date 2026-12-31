#include "fontengine/reader/SfntGsub.h"

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

FontEngineStatus fe_sfnt_gsub_lookup_ignores_glyph(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                       uint32_t glyph_id, int *out_ignored)
{
    uint32_t lookup, subtable_count, mark_set_field;
    uint16_t flags;
    uint16_t glyph_class;
    FontEngineStatus status;
    if (plan == 0 || out_ignored == 0 || lookup_index >= plan->lookup_count ||
        !has_bytes(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_ignored = 0;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    flags = read_be16(plan->bytes + lookup + 2u);
    subtable_count = read_be16(plan->bytes + lookup + 4u);
    if ((flags & (uint16_t)~0xff1fu) != 0u || subtable_count > (plan->length - lookup - 6u) / 2u)
        return (flags & (uint16_t)~0xff1fu) != 0u ? FONT_ENGINE_UNSUPPORTED
                                                  : FONT_ENGINE_INVALID_FONT;
    if ((flags & 0xff1eu) == 0u)
        return FONT_ENGINE_OK;
    status = fe_sfnt_gdef_glyph_class(&plan->gdef, glyph_id, &glyph_class);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_ignored = ((flags & 0x0002u) != 0u && glyph_class == 1u) ||
                   ((flags & 0x0004u) != 0u && glyph_class == 2u) ||
                   ((flags & 0x0008u) != 0u && glyph_class == 3u);
    if (*out_ignored)
        return FONT_ENGINE_OK;
    if ((flags & 0x0010u) != 0u) {
        uint16_t mark_set;
        int contains;
        mark_set_field = lookup + 6u + subtable_count * 2u;
        if (!has_bytes(plan->length, mark_set_field, 2u))
            return FONT_ENGINE_INVALID_FONT;
        mark_set = read_be16(plan->bytes + mark_set_field);
        status = fe_sfnt_gdef_mark_filtering_set_contains(&plan->gdef, mark_set, glyph_id, &contains);
        if (status != FONT_ENGINE_OK)
            return status;
        if (glyph_class == 3u && contains == 0)
            *out_ignored = 1;
        return FONT_ENGINE_OK;
    }
    if (glyph_class != 3u || (flags & 0xff00u) == 0u)
        return FONT_ENGINE_OK;
    {
        uint16_t attachment_class;
        status = fe_sfnt_gdef_mark_attachment_class(&plan->gdef, glyph_id, &attachment_class);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_ignored = attachment_class != (flags >> 8);
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_lookup_flags(const SfntGsubPlan *plan, uint16_t lookup_index,
                                               uint16_t *out_flags)
{
    uint32_t lookup, subtable_count, mark_set_field;
    uint16_t flags;
    if (plan == 0 || out_flags == 0 || lookup_index >= plan->lookup_count ||
        !has_bytes(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    flags = read_be16(plan->bytes + lookup + 2u);
    subtable_count = read_be16(plan->bytes + lookup + 4u);
    if ((flags & (uint16_t)~0xff1fu) != 0u || subtable_count > (plan->length - lookup - 6u) / 2u)
        return (flags & (uint16_t)~0xff1fu) != 0u ? FONT_ENGINE_UNSUPPORTED
                                                  : FONT_ENGINE_INVALID_FONT;
    if ((flags & 0x0010u) != 0u) {
        mark_set_field = lookup + 6u + subtable_count * 2u;
        if (!has_bytes(plan->length, mark_set_field, 2u))
            return FONT_ENGINE_INVALID_FONT;
    }
    *out_flags = flags;
    return FONT_ENGINE_OK;
}
