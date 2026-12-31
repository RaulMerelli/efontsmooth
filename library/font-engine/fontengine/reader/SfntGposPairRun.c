#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGposFlags.h"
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

static uint32_t read_tag(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

FontEngineStatus fe_sfnt_gpos_pair_run_adjustments(const SfntGposPlan *plan,
                                                       const FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                       int vertical,
                                                       SfntGposGlyphAdjustment *out_adjustments)
{
    const uint16_t *lookup_indices;
    uint16_t lookup_count;
    uint32_t lookup_position;
    if (plan == 0 || (glyph_count != 0u && (glyphs == 0 || out_adjustments == 0)))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((size_t)glyph_count > (size_t)-1 / sizeof(*out_adjustments))
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (glyph_count == 0u)
        return FONT_ENGINE_OK;
    memset(out_adjustments, 0, (size_t)glyph_count * sizeof(*out_adjustments));
    if (vertical != 0) {
        if (plan->vertical_active == 0u)
            return FONT_ENGINE_OK;
        lookup_indices = plan->vertical_lookup_indices;
        lookup_count = plan->vertical_lookup_count;
    } else {
        if (plan->active == 0u)
            return FONT_ENGINE_OK;
        lookup_indices = plan->lookup_indices;
        lookup_count = plan->feature_lookup_count;
    }
    if (lookup_count == 0u)
        return FONT_ENGINE_OK;
    {
        FontEngineStatus status = fe_sfnt_gpos_validate_glyph_classes(plan);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    for (lookup_position = 0u; lookup_position < lookup_count; ++lookup_position) {
        uint32_t lookup, first_index;
        uint16_t lookup_flags, lookup_type;
        if (lookup_indices[lookup_position] >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        lookup = plan->lookup_list_offset + read_be16(plan->bytes + plan->lookup_list_offset + 2u +
                                                      (uint32_t)lookup_indices[lookup_position] * 2u);
        if (!has_bytes(plan->length, lookup, 4u))
            return FONT_ENGINE_INVALID_FONT;
        lookup_type = read_be16(plan->bytes + lookup);
        lookup_flags = read_be16(plan->bytes + lookup + 2u);
        if ((lookup_flags & ~0xff1fu) != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        if (lookup_type == 1u || lookup_type == 9u) {
            uint16_t single_type = lookup_type;
            if (lookup_type == 9u) {
                uint32_t first_subtable;
                if (!has_bytes(plan->length, lookup, 8u))
                    return FONT_ENGINE_INVALID_FONT;
                first_subtable = lookup + read_be16(plan->bytes + lookup + 6u);
                if (!has_bytes(plan->length, first_subtable, 8u) ||
                    read_be16(plan->bytes + first_subtable) != 1u)
                    return FONT_ENGINE_INVALID_FONT;
                single_type = read_be16(plan->bytes + first_subtable + 2u);
            }
            if (single_type == 7u || single_type == 8u)
                continue;
            if (single_type == 1u) {
                FontEngineStatus status = fe_sfnt_gpos_single_run_adjustments(
                    plan, lookup_indices[lookup_position], glyphs, glyph_count, out_adjustments);
                if (status != FONT_ENGINE_OK)
                    return status;
                continue;
            }
        }
        if (lookup_type == 7u || lookup_type == 8u)
            continue;
        /* Validate the lookup header once. With no filtering flags, every
           glyph participates and no GDEF query is needed for each pair. */
        if (glyph_count > 1u) {
            uint32_t subtable_count;
            if (!has_bytes(plan->length, lookup, 6u))
                return FONT_ENGINE_INVALID_FONT;
            subtable_count = read_be16(plan->bytes + lookup + 4u);
            if (subtable_count > (plan->length - lookup - 6u) / 2u)
                return FONT_ENGINE_INVALID_FONT;
        }
        for (first_index = 0u; first_index < glyph_count && glyph_count - first_index > 1u; ++first_index) {
            uint32_t second_index = (uint32_t)first_index + 1u;
            SfntGposAdjustment pair_adjustment;
            FontEngineStatus status;
            int ignored, consume_second;
            if ((lookup_flags & 0xff1eu) != 0u) {
                status = fe_sfnt_gpos_lookup_ignores_glyph(plan, lookup_indices[lookup_position],
                                                            glyphs[first_index].glyph_id, &ignored);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (ignored)
                    continue;
                while (second_index < glyph_count) {
                    status = fe_sfnt_gpos_lookup_ignores_glyph(plan, lookup_indices[lookup_position],
                                                                glyphs[second_index].glyph_id, &ignored);
                    if (status != FONT_ENGINE_OK)
                        return status;
                    if (!ignored)
                        break;
                    ++second_index;
                }
            }
            if (second_index >= glyph_count)
                continue;
            memset(&pair_adjustment, 0, sizeof(pair_adjustment));
            status = fe_sfnt_gpos_pair_lookup_adjustment_next(
                plan, lookup_indices[lookup_position], glyphs[first_index].glyph_id, glyphs[second_index].glyph_id,
                &pair_adjustment, &consume_second);
            if (status != FONT_ENGINE_OK)
                return status;
            out_adjustments[first_index].x_placement += pair_adjustment.x_placement[0];
            out_adjustments[first_index].y_placement += pair_adjustment.y_placement[0];
            out_adjustments[first_index].x_advance += pair_adjustment.x_advance[0];
            out_adjustments[first_index].y_advance += pair_adjustment.y_advance[0];
            out_adjustments[second_index].x_placement += pair_adjustment.x_placement[1];
            out_adjustments[second_index].y_placement += pair_adjustment.y_placement[1];
            out_adjustments[second_index].x_advance += pair_adjustment.x_advance[1];
            out_adjustments[second_index].y_advance += pair_adjustment.y_advance[1];
            if (consume_second)
                first_index = second_index;
        }
    }
    return FONT_ENGINE_OK;
}
