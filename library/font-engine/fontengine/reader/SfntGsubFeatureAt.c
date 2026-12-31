#include "fontengine/reader/SfntGsub.h"
#include "fontengine/reader/SfntFeatureVariations.h"

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t tag(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus fe_sfnt_gsub_apply_feature_at(const SfntGsubPlan *plan, uint32_t wanted_tag,
                                                   FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                   uint32_t glyph_capacity, uint32_t glyph_index)
{
    uint32_t feature_count, index, feature_index, feature, lookup_count, lookup;
    uint16_t required, langsys_count;
    FontEngineStatus status;
    if (plan == 0 || glyphs == 0 || glyph_count == 0 || *glyph_count > glyph_capacity ||
        glyph_index >= *glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (plan->bytes == 0)
        return FONT_ENGINE_OK;
    if (!range(plan->length, plan->feature_list_offset, 2u) || !range(plan->length, plan->langsys_offset, 6u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    feature_count = u16(plan->bytes + plan->feature_list_offset);
    if (feature_count > (plan->length - plan->feature_list_offset - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    required = u16(plan->bytes + plan->langsys_offset + 2u);
    langsys_count = u16(plan->bytes + plan->langsys_offset + 4u);
    if (langsys_count > (plan->length - plan->langsys_offset - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index <= (uint32_t)langsys_count; ++index) {
        uint16_t selected =
            index == 0u ? required : u16(plan->bytes + plan->langsys_offset + 4u + index * 2u);
        uint32_t lookup_index;
        if (selected == 0xffffu)
            continue;
        if (selected >= feature_count)
            return FONT_ENGINE_INVALID_FONT;
        feature_index = plan->feature_list_offset + 2u + (uint32_t)selected * 6u;
        if (tag(plan->bytes + feature_index) != wanted_tag)
            continue;
        {
            uint32_t alternate;
            status = fe_sfnt_feature_variation_alternate(plan->bytes, plan->length,
                                                          plan->feature_substitution_offset, selected,
                                                          (uint16_t)feature_count, &alternate);
            if (status != FONT_ENGINE_OK)
                return status;
            feature = alternate != 0u ? alternate
                                      : plan->feature_list_offset + u16(plan->bytes + feature_index + 4u);
        }
        if (!range(plan->length, feature, 4u))
            return FONT_ENGINE_INVALID_FONT;
        lookup_count = u16(plan->bytes + feature + 2u);
        if (lookup_count > (plan->length - feature - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (lookup_index = 0u; lookup_index < lookup_count; ++lookup_index) {
            lookup = u16(plan->bytes + feature + 4u + lookup_index * 2u);
            if (lookup >= plan->lookup_count)
                return FONT_ENGINE_INVALID_FONT;
            {
                int32_t delta;
                status = fe_sfnt_gsub_apply_record_lookup_at(plan, (uint16_t)lookup, glyphs, glyph_count,
                                                              glyph_capacity, glyph_index, &delta);
            }
            if (status != FONT_ENGINE_OK)
                return status;
        }
    }
    return FONT_ENGINE_OK;
}
