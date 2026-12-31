#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntCompositeMetrics.h"

FontEngineStatus font_engine_sfnt_view_glyph_for_variation(const FontEngineSfntView *view,
                                                                 uint32_t codepoint, uint32_t selector,
                                                                 uint32_t *out_glyph, double *out_advance)
{
    uint16_t glyph;
    uint16_t advance;
    double delta;

    if (view == 0 || out_glyph == 0 || out_advance == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!fe_sfnt_cmap_glyph_for_variation(&view->directory, &view->info, codepoint, selector, &glyph))
        return FONT_ENGINE_NOT_FOUND;
    if (!fe_sfnt_advance_for_glyph(&view->directory, &view->info, glyph, &advance))
        return FONT_ENGINE_INVALID_FONT;
    if (font_engine_sfnt_view_advance_delta(view, glyph, &delta) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    *out_glyph = glyph;
    *out_advance = (double)advance + delta;
    return FONT_ENGINE_OK;
}
