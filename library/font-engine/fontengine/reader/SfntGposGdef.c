#include "fontengine/reader/SfntGpos.h"

FontEngineStatus fe_sfnt_gpos_validate_glyph_classes(const SfntGposPlan *plan)
{
    if (plan == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_gdef_validate_classes(&plan->gdef);
}

FontEngineStatus fe_sfnt_gpos_glyph_class(const SfntGposPlan *plan, uint32_t glyph_id,
                                              uint16_t *out_class)
{
    if (plan == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_gdef_glyph_class(&plan->gdef, glyph_id, out_class);
}

FontEngineStatus fe_sfnt_gpos_mark_attachment_class(const SfntGposPlan *plan, uint32_t glyph_id,
                                                        uint16_t *out_class)
{
    if (plan == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_gdef_mark_attachment_class(&plan->gdef, glyph_id, out_class);
}

FontEngineStatus fe_sfnt_gpos_mark_filtering_set_contains(const SfntGposPlan *plan, uint16_t set_index,
                                                              uint32_t glyph_id, int *out_contains)
{
    if (plan == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_gdef_mark_filtering_set_contains(&plan->gdef, set_index, glyph_id, out_contains);
}
