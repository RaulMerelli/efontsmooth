#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/core/FontEngineSfntSvgBuild.h"

#include <stdlib.h>

FontEngineStatus font_engine_retain_font(FontEngine *engine, FontEngineFont *font)
{
    if (!engine || !font || font->extra_references == (uint32_t)-1)
        return FONT_ENGINE_INVALID_ARGUMENT;
    ++font->extra_references;
    return FONT_ENGINE_OK;
}

void font_engine_release_font(FontEngine *engine, FontEngineFont *font)
{
    const FontEngineReaderAbi *reader;
    uint32_t index;
    if (font == 0)
        return;
    if (font->extra_references) {
        --font->extra_references;
        return;
    }
    if (font->eudc_font != 0) {
        FontEngineFont *eudc_font = font->eudc_font;
        font->eudc_font = 0;
        font_engine_release_font(engine, eudc_font);
    }
    font_engine_fallback_release(engine, font);
    for (index = 0u; index < font->glyph_image_cache_size; ++index)
        free(font->glyph_image_cache[index].rgba);
    free(font->glyph_image_cache);
    free(font->pending_outline.commands);
    free(font->glyph_metrics_cache.entries);
    free(font->horizontal_cache);
    fe_sfnt_gsub_plan_dispose(&font->gsub_plan);
    fe_sfnt_gpos_plan_dispose(&font->gpos_plan);
    for (index = 0u; index < FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY; ++index) {
        if (font->script_plan_cache.entries[index].valid != 0) {
            fe_sfnt_gsub_plan_dispose(&font->script_plan_cache.entries[index].gsub);
            fe_sfnt_gpos_plan_dispose(&font->script_plan_cache.entries[index].gpos);
        }
    }
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (font->sfnt_view != 0 && reader != 0 && reader->close_sfnt != 0)
        reader->close_sfnt(font->sfnt_view);
    if (font->sfnt_default_view != 0 && reader != 0 && reader->close_sfnt != 0)
        reader->close_sfnt(font->sfnt_default_view);
    if (font->eot_view != 0 && reader != 0 && reader->specialized.eot.close != 0)
        reader->specialized.eot.close(font->eot_view);
    font_engine_svg_paint_release(font);
    if (font->svg_font_view != 0 && reader != 0 && reader->specialized.svg_font.close != 0)
        reader->specialized.svg_font.close(font->svg_font_view);
    if (font->type1_view != 0 && reader != 0 && reader->type1.close != 0)
        reader->type1.close(font->type1_view);
    if (font->type3_view != 0 && reader != 0 && reader->type3.close != 0)
        reader->type3.close(font->type3_view);
    if (font->shp_view != 0 && reader != 0 && reader->shp.close != 0)
        reader->shp.close(font->shp_view);
    if (font->afm_view != 0 && reader != 0 && reader->close_afm != 0)
        reader->close_afm(font->afm_view);
    free(font->type1_afm_bytes);
    free(font->type1_afm_indices);
    free(font->type1_afm_glyphs);
    if (font->pfm_view != 0 && reader != 0 && reader->close_pfm != 0)
        reader->close_pfm(font->pfm_view);
    free(font->afm_map);
    free(font->afm_sequence_map.entries);
    free(font->afm_sequence_map.scalars);
    free(font->afm_ligatures);
    if (font->bdf_view != 0 && reader != 0 && reader->close_bdf != 0)
        reader->close_bdf(font->bdf_view);
    if (font->psf_view != 0 && reader != 0 && reader->close_psf != 0)
        reader->close_psf(font->psf_view);
    if (font->mac_nfnt_view != 0 && reader != 0 && reader->mac.close_nfnt != 0)
        reader->mac.close_nfnt(font->mac_nfnt_view);
    if (font->vfont_view != 0 && reader != 0 && reader->close_vfont != 0)
        reader->close_vfont(font->vfont_view);
    if (font->bmf_view != 0 && reader != 0 && reader->close_bmf != 0)
        reader->close_bmf(font->bmf_view);
    if (font->pcf_view != 0 && reader != 0 && reader->close_pcf != 0)
        reader->close_pcf(font->pcf_view);
    if (font->windows_fnt_view != 0 && reader != 0 && reader->close_windows_fnt != 0)
        reader->close_windows_fnt(font->windows_fnt_view);
    if (font->os2_view != 0 && reader != 0 && reader->close_os2 != 0)
        reader->close_os2(font->os2_view);
    if (font->dwf_view != 0 && reader != 0 && reader->close_dwf != 0)
        reader->close_dwf(font->dwf_view);
    if (font->sun_news_view != 0 && reader != 0 && reader->close_sun_news != 0)
        reader->close_sun_news(font->sun_news_view);
    if (font->fzx_view != 0 && reader != 0 && reader->close_fzx != 0)
        reader->close_fzx(font->fzx_view);
    if (font->pk_view != 0 && reader != 0 && reader->close_pk != 0)
        reader->close_pk(font->pk_view);
    if (font->snf_view != 0 && reader != 0 && reader->close_snf != 0)
        reader->close_snf(font->snf_view);
    if (font->amiga_view != 0 && reader != 0 && reader->specialized.amiga.strike.close != 0)
        reader->specialized.amiga.strike.close(font->amiga_view);
    if (font->amiga_anim_view != 0 && reader != 0 && reader->specialized.amiga.animation.close != 0)
        reader->specialized.amiga.animation.close(font->amiga_anim_view);
    if (font->amiga_animfont_map_view != 0 && reader != 0 &&
        reader->specialized.amiga.animfont_map.close != 0)
        reader->specialized.amiga.animfont_map.close(font->amiga_animfont_map_view);
    if (font->sfn_view != 0 && reader != 0 && reader->specialized.sfn.close != 0)
        reader->specialized.sfn.close(font->sfn_view);
    (void)engine;
    free(font->mac_nfnt_color_table_bytes);
    free(font->mac_fond_pairs);
    font_engine_core_release_font_source_bytes(font);
    free(font->type1_map);
    free(font->type1_sequence_map.entries);
    free(font->type1_sequence_map.scalars);
    free(font->type3_map);
    free(font->shp_map);
    free(font->codepoint_ranges);
    free(font);
}
