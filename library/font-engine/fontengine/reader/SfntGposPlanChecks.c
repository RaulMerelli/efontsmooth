#include "fontengine/reader/SfntGposPlanChecks.h"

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

static uint32_t read_tag(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

FontEngineStatus fe_sfnt_gpos_selected_lookups_have_context(const SfntGposPlan *plan,
                                                         const uint16_t *lookup_indices, uint16_t count,
                                                         uint16_t *out_active)
{
    uint32_t index;
    *out_active = 0u;
    for (index = 0u; index < count; ++index) {
        uint32_t lookup, subtable_count, subtable_index;
        uint16_t lookup_type;
        if (lookup_indices[index] >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        lookup = plan->lookup_list_offset + read_be16(plan->bytes + plan->lookup_list_offset + 2u +
                                                      (uint32_t)lookup_indices[index] * 2u);
        if (!has_bytes(plan->length, lookup, 6u))
            return FONT_ENGINE_INVALID_FONT;
        lookup_type = read_be16(plan->bytes + lookup);
        subtable_count = read_be16(plan->bytes + lookup + 4u);
        if (subtable_count > (plan->length - lookup - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        if (lookup_type == 7u || lookup_type == 8u) {
            *out_active = 1u;
            continue;
        }
        if (lookup_type != 9u)
            continue;
        for (subtable_index = 0u; subtable_index < subtable_count; ++subtable_index) {
            uint32_t subtable = lookup + read_be16(plan->bytes + lookup + 6u + subtable_index * 2u);
            uint32_t extension_offset;
            if (!has_bytes(plan->length, subtable, 8u))
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(plan->bytes + subtable) != 1u)
                return FONT_ENGINE_UNSUPPORTED;
            if (read_be16(plan->bytes + subtable + 2u) != 7u && read_be16(plan->bytes + subtable + 2u) != 8u)
                continue;
            extension_offset = read_be32(plan->bytes + subtable + 4u);
            if (extension_offset > plan->length - subtable ||
                !has_bytes(plan->length, subtable + extension_offset, 2u))
                return FONT_ENGINE_INVALID_FONT;
            *out_active = 1u;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_selected_lookups_have_single_position(const SfntGposPlan *plan,
                                                                 const uint16_t *lookup_indices,
                                                                 uint16_t count, uint16_t *out_active)
{
    uint32_t index;
    *out_active = 0u;
    for (index = 0u; index < count; ++index) {
        uint32_t lookup, subtable_count, subtable_index;
        uint16_t type;
        if (lookup_indices[index] >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        lookup = plan->lookup_list_offset + read_be16(plan->bytes + plan->lookup_list_offset + 2u +
                                                      (uint32_t)lookup_indices[index] * 2u);
        if (!has_bytes(plan->length, lookup, 6u))
            return FONT_ENGINE_INVALID_FONT;
        type = read_be16(plan->bytes + lookup);
        if (type == 1u) {
            *out_active = 1u;
            continue;
        }
        if (type != 9u)
            continue;
        subtable_count = read_be16(plan->bytes + lookup + 4u);
        if (subtable_count > (plan->length - lookup - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (subtable_index = 0u; subtable_index < subtable_count; ++subtable_index) {
            uint32_t subtable = lookup + read_be16(plan->bytes + lookup + 6u + subtable_index * 2u);
            uint32_t extension_offset;
            if (!has_bytes(plan->length, subtable, 8u))
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(plan->bytes + subtable) != 1u)
                return FONT_ENGINE_UNSUPPORTED;
            if (read_be16(plan->bytes + subtable + 2u) != 1u)
                continue;
            extension_offset = read_be32(plan->bytes + subtable + 4u);
            if (extension_offset > plan->length - subtable ||
                !has_bytes(plan->length, subtable + extension_offset, 2u))
                return FONT_ENGINE_INVALID_FONT;
            *out_active = 1u;
        }
    }
    return FONT_ENGINE_OK;
}

