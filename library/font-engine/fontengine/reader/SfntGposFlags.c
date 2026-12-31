#include "fontengine/reader/SfntGposFlags.h"

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

FontEngineStatus fe_sfnt_gpos_lookup_ignores_glyph(const SfntGposPlan *plan,
                                                      uint16_t lookup_index, uint32_t glyph_id,
                                                      int *out_ignored)
{
    uint32_t lookup, subtable_count, mark_set_field;
    uint16_t flags, glyph_class;
    FontEngineStatus status;
    if (plan == 0 || out_ignored == 0 || lookup_index >= plan->lookup_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_ignored = 0;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    flags = read_be16(plan->bytes + lookup + 2u);
    subtable_count = read_be16(plan->bytes + lookup + 4u);
    if ((flags & ~0xff1fu) != 0u || subtable_count > (plan->length - lookup - 6u) / 2u)
        return (flags & ~0xff1fu) != 0u ? FONT_ENGINE_UNSUPPORTED : FONT_ENGINE_INVALID_FONT;
    if ((flags & 0xff1eu) == 0u)
        return FONT_ENGINE_OK;
    status = fe_sfnt_gpos_glyph_class(plan, glyph_id, &glyph_class);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((glyph_class == 1u && (flags & 0x0002u) != 0u) ||
        (glyph_class == 2u && (flags & 0x0004u) != 0u) ||
        (glyph_class == 3u && (flags & 0x0008u) != 0u)) {
        *out_ignored = 1;
        return FONT_ENGINE_OK;
    }
    if ((flags & 0x0010u) != 0u) {
        uint16_t mark_set;
        int contains;
        mark_set_field = lookup + 6u + subtable_count * 2u;
        if (!has_bytes(plan->length, mark_set_field, 2u))
            return FONT_ENGINE_INVALID_FONT;
        mark_set = read_be16(plan->bytes + mark_set_field);
        status = fe_sfnt_gpos_mark_filtering_set_contains(plan, mark_set, glyph_id, &contains);
        if (status != FONT_ENGINE_OK)
            return status;
        if (glyph_class == 3u && contains == 0)
            *out_ignored = 1;
        return FONT_ENGINE_OK;
    }
    if (glyph_class == 3u && (flags & 0xff00u) != 0u) {
        uint16_t attachment_class;
        status = fe_sfnt_gpos_mark_attachment_class(plan, glyph_id, &attachment_class);
        if (status != FONT_ENGINE_OK)
            return status;
        if (attachment_class != (flags >> 8))
            *out_ignored = 1;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_pair_check_consumption(const SfntGposPlan *plan, const uint16_t *indices,
                                                          uint16_t count, uint16_t *out_active)
{
    uint32_t i;
    *out_active = 0u;
    for (i = 0u; i < count; ++i) {
        uint32_t lookup, sub_count, j;
        uint16_t type;
        if (indices[i] >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        lookup = plan->lookup_list_offset + read_be16(plan->bytes + plan->lookup_list_offset + 2u + indices[i] * 2u);
        if (!has_bytes(plan->length, lookup, 6u))
            return FONT_ENGINE_INVALID_FONT;
        type = read_be16(plan->bytes + lookup);
        if (type != 2u && type != 9u)
            continue;
        sub_count = read_be16(plan->bytes + lookup + 4u);
        if (sub_count > (plan->length - lookup - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (j = 0u; j < sub_count; ++j) {
            uint32_t sub = lookup + read_be16(plan->bytes + lookup + 6u + j * 2u);
            if (type == 9u) {
                uint32_t offset;
                if (!has_bytes(plan->length, sub, 8u) || read_be16(plan->bytes + sub) != 1u)
                    return FONT_ENGINE_INVALID_FONT;
                if (read_be16(plan->bytes + sub + 2u) != 2u)
                    continue;
                offset = ((uint32_t)read_be16(plan->bytes + sub + 4u) << 16) | read_be16(plan->bytes + sub + 6u);
                if (offset > plan->length - sub)
                    return FONT_ENGINE_INVALID_FONT;
                sub += offset;
            }
            if (!has_bytes(plan->length, sub, 8u))
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(plan->bytes + sub + 6u) != 0u)
                *out_active = 1u;
        }
    }
    return FONT_ENGINE_OK;
}

