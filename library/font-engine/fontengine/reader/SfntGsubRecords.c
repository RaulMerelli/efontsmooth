#include "fontengine/reader/SfntGsub.h"

#include <stdlib.h>

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

FontEngineStatus fe_sfnt_gsub_apply_records_mapped_depth_at(
    const SfntGsubPlan *plan, uint32_t record_offset, uint16_t record_count, uint16_t input_count,
    FontEngineGlyph *glyphs, uint32_t at, const uint32_t *input_positions, uint32_t *glyph_count,
    uint32_t glyph_capacity, uint32_t target_glyph_index, uint16_t nesting_depth)
{
    uint16_t index;
    uint32_t *positions;
    if (plan == 0 || glyphs == 0 || glyph_count == 0 || at > *glyph_count ||
        (input_positions == 0 && input_count > *glyph_count - at) || record_offset > plan->length ||
        record_count > (plan->length - record_offset) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    if (input_positions != 0) {
        for (index = 0u; index < input_count; ++index)
            if (input_positions[index] >= *glyph_count ||
                (index != 0u && input_positions[index] <= input_positions[index - 1u]))
                return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < record_count; ++index)
        if (u16(plan->bytes + record_offset + index * 4u) >= input_count ||
            u16(plan->bytes + record_offset + index * 4u + 2u) >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
    if (record_count == 0u)
        return FONT_ENGINE_OK;
    positions = (uint32_t *)malloc((size_t)input_count * sizeof(*positions));
    if (positions == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < input_count; ++index)
        positions[index] = input_positions == 0 ? at + index : input_positions[index];
    for (index = 0u; index < record_count; ++index) {
        uint16_t sequence = u16(plan->bytes + record_offset + index * 4u);
        uint16_t lookup = u16(plan->bytes + record_offset + index * 4u + 2u);
        int32_t delta = 0;
        uint32_t before_count = *glyph_count;
        uint32_t target = positions[sequence];
        uint32_t mapped;
        FontEngineStatus status;
        if (target_glyph_index != 0xffffffffu && target != target_glyph_index)
            continue;
        status = fe_sfnt_gsub_apply_record_lookup_depth_at(plan, lookup, glyphs, glyph_count, glyph_capacity,
                                                            target, &delta, nesting_depth);
        if (status != FONT_ENGINE_OK) {
            free(positions);
            return status;
        }
        if (delta > 0) {
            for (mapped = 0u; mapped < input_count; ++mapped) {
                if (positions[mapped] > target)
                    positions[mapped] += (uint32_t)delta;
            }
        } else if (*glyph_count < before_count) {
            uint32_t removed = before_count - *glyph_count;
            for (mapped = 0u; mapped < input_count; ++mapped) {
                if (positions[mapped] > target && positions[mapped] <= target + removed)
                    positions[mapped] = target;
                else if (positions[mapped] > target + removed)
                    positions[mapped] -= removed;
            }
        }
    }
    free(positions);
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_records_depth_at(const SfntGsubPlan *plan, uint32_t record_offset,
                                                         uint16_t record_count, uint16_t input_count,
                                                         FontEngineGlyph *glyphs, uint32_t at,
                                                         uint32_t *glyph_count, uint32_t glyph_capacity,
                                                         uint32_t target_glyph_index, uint16_t nesting_depth)
{
    if (plan == 0 || glyph_count == 0 || at > *glyph_count || input_count > *glyph_count - at)
        return FONT_ENGINE_INVALID_FONT;
    return fe_sfnt_gsub_apply_records_mapped_depth_at(plan, record_offset, record_count, input_count, glyphs,
                                                       at, 0, glyph_count, glyph_capacity, target_glyph_index,
                                                       nesting_depth);
}

FontEngineStatus fe_sfnt_gsub_apply_records_at(const SfntGsubPlan *plan, uint32_t record_offset,
                                                   uint16_t record_count, uint16_t input_count,
                                                   FontEngineGlyph *glyphs, uint32_t at,
                                                   uint32_t *glyph_count, uint32_t glyph_capacity,
                                                   uint32_t target_glyph_index)
{
    return fe_sfnt_gsub_apply_records_depth_at(plan, record_offset, record_count, input_count, glyphs, at,
                                                glyph_count, glyph_capacity, target_glyph_index, 0u);
}

FontEngineStatus fe_sfnt_gsub_apply_records(const SfntGsubPlan *plan, uint32_t record_offset,
                                                uint16_t record_count, uint16_t input_count,
                                                FontEngineGlyph *glyphs, uint32_t at,
                                                uint32_t *glyph_count, uint32_t glyph_capacity)
{
    return fe_sfnt_gsub_apply_records_at(plan, record_offset, record_count, input_count, glyphs, at,
                                          glyph_count, glyph_capacity, 0xffffffffu);
}
