#include "fontengine/abi/FontEngineSfntVariationAbi.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntVariation.h"

static FontEngineStatus sfnt_hvar_rsb_delta(const FontEngineSfntView *view, uint32_t glyph_id,
                                               double *out_delta)
{
    if (view == 0 || out_delta == 0 || glyph_id >= view->info.glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_hvar_rsb_delta(view->hvar, glyph_id, out_delta);
}

static FontEngineStatus sfnt_vvar_bsb_delta(const FontEngineSfntView *view, uint32_t glyph_id,
                                               double *out_delta)
{
    if (view == 0 || out_delta == 0 || glyph_id >= view->info.glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_vvar_bsb_delta(view->vvar, glyph_id, out_delta);
}

static const FontEngineSfntVariationAbi g_sfnt_variation_abi = {
    (uint32_t)sizeof(FontEngineSfntVariationAbi), FONT_ENGINE_SFNT_VARIATION_ABI_VERSION,
    sfnt_hvar_rsb_delta, sfnt_vvar_bsb_delta};

const FontEngineSfntVariationAbi *font_engine_sfnt_variation_get_abi(uint32_t requested_version)
{
    if (requested_version != FONT_ENGINE_SFNT_VARIATION_ABI_VERSION)
        return 0;
    return &g_sfnt_variation_abi;
}
