#include "fontengine/reader/SfntGsub.h"

#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static FontEngineStatus apply_ligature_match(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                uint32_t glyph_index, uint32_t matched, uint32_t replacement)
{
    uint32_t cursor = glyph_index + 1u, remaining = matched - 1u, cluster_length = 0u;
    uint32_t cluster_start = glyphs[glyph_index].cluster_start;
    while (remaining != 0u && cursor < *glyph_count) {
        int ignored;
        FontEngineStatus status =
            fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored) {
            ++cursor;
            continue;
        }
        if (glyphs[cursor].cluster_start < cluster_start)
            cluster_start = glyphs[cursor].cluster_start;
        if (glyphs[cursor].cluster_length > (uint32_t)-1 - cluster_length)
            return FONT_ENGINE_INVALID_FONT;
        cluster_length += glyphs[cursor].cluster_length;
        memmove(glyphs + cursor, glyphs + cursor + 1u,
                (size_t)(*glyph_count - cursor - 1u) * sizeof(*glyphs));
        --*glyph_count;
        --remaining;
    }
    if (remaining != 0u)
        return FONT_ENGINE_INVALID_FONT;
    glyphs[glyph_index].glyph_id = replacement;
    glyphs[glyph_index].cluster_start = cluster_start;
    if (glyphs[glyph_index].cluster_length > (uint32_t)-1 - cluster_length)
        return FONT_ENGINE_INVALID_FONT;
    glyphs[glyph_index].cluster_length += cluster_length;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_ligature_subtable_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                       uint32_t subtable, FontEngineGlyph *glyphs,
                                                       uint32_t *glyph_count, uint32_t glyph_index,
                                                       uint32_t *out_removed, int *out_matched)
{
    uint32_t coverage, set;
    uint16_t format, coverage_id, set_count, lig_count, ligature_index;
    FontEngineStatus status;
    int ignored;
    if (plan == 0 || glyphs == 0 || glyph_count == 0 || out_removed == 0 || out_matched == 0 ||
        glyph_index >= *glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_removed = 0u;
    *out_matched = 0;
    status = fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[glyph_index].glyph_id, &ignored);
    if (status != FONT_ENGINE_OK || ignored)
        return status;
    if (!has_bytes(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(plan->bytes + subtable);
    coverage = subtable + read_be16(plan->bytes + subtable + 2u);
    if (format != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage, glyphs[glyph_index].glyph_id,
                                          &coverage_id);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    set_count = read_be16(plan->bytes + subtable + 4u);
    if (coverage_id >= set_count || set_count > (plan->length - subtable - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    set = subtable + read_be16(plan->bytes + subtable + 6u + (uint32_t)coverage_id * 2u);
    if (!has_bytes(plan->length, set, 2u))
        return FONT_ENGINE_INVALID_FONT;
    lig_count = read_be16(plan->bytes + set);
    if (lig_count > (plan->length - set - 2u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (ligature_index = 0u; ligature_index < lig_count; ++ligature_index) {
        uint32_t ligature = set + read_be16(plan->bytes + set + 2u + (uint32_t)ligature_index * 2u);
        uint32_t component, cursor;
        uint16_t component_count;
        uint16_t replacement;
        int matched = 1;
        if (!has_bytes(plan->length, ligature, 4u))
            return FONT_ENGINE_INVALID_FONT;
        replacement = read_be16(plan->bytes + ligature);
        component_count = read_be16(plan->bytes + ligature + 2u);
        if (component_count == 0u || component_count > (plan->length - ligature - 4u) / 2u + 1u)
            continue;
        cursor = glyph_index + 1u;
        for (component = 1u; component < component_count; ++component) {
            while (cursor < *glyph_count) {
                status =
                    fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (!ignored)
                    break;
                ++cursor;
            }
            if (cursor >= *glyph_count ||
                fe_sfnt_gsub_feature_value_at(plan, glyphs[cursor].cluster_start) == 0u ||
                read_be16(plan->bytes + ligature + 2u + component * 2u) != glyphs[cursor].glyph_id) {
                matched = 0;
                break;
            }
            ++cursor;
        }
        if (!matched)
            continue;
        status = apply_ligature_match(plan, lookup_index, glyphs, glyph_count, glyph_index, component_count,
                                      replacement);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_removed = component_count - 1u;
        *out_matched = 1;
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_ligature_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                           FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                           uint32_t glyph_index, uint32_t *out_removed)
{
    uint32_t lookup, suboffsets;
    uint16_t type, flags, subcount, index;
    if (plan == 0 || glyphs == 0 || glyph_count == 0 || out_removed == 0 || glyph_index >= *glyph_count ||
        lookup_index >= plan->lookup_count ||
        !has_bytes(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_removed = 0u;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = read_be16(plan->bytes + lookup);
    flags = read_be16(plan->bytes + lookup + 2u);
    subcount = read_be16(plan->bytes + lookup + 4u);
    if (type != 4u && type != 7u)
        return FONT_ENGINE_UNSUPPORTED;
    if ((flags & (uint16_t)~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (subcount > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    suboffsets = lookup + 6u;
    for (index = 0u; index < subcount; ++index) {
        uint32_t subtable = lookup + read_be16(plan->bytes + suboffsets + (uint32_t)index * 2u);
        int matched = 0;
        FontEngineStatus status;
        if (type == 7u) {
            uint32_t extension_offset;
            if (!has_bytes(plan->length, subtable, 8u) || read_be16(plan->bytes + subtable) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(plan->bytes + subtable + 2u) != 4u)
                return FONT_ENGINE_UNSUPPORTED;
            extension_offset = ((uint32_t)plan->bytes[subtable + 4u] << 24) |
                               ((uint32_t)plan->bytes[subtable + 5u] << 16) |
                               ((uint32_t)plan->bytes[subtable + 6u] << 8) | plan->bytes[subtable + 7u];
            if (extension_offset > plan->length - subtable)
                return FONT_ENGINE_INVALID_FONT;
            subtable += extension_offset;
        }
        status = fe_sfnt_gsub_ligature_subtable_at(plan, lookup_index, subtable, glyphs, glyph_count,
                                                    glyph_index, out_removed, &matched);
        if (status != FONT_ENGINE_OK || matched)
            return status;
    }
    return FONT_ENGINE_OK;
}
