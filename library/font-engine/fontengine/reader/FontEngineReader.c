#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntFontInfo.h"
#include "fontengine/reader/SfntVerticalMetrics.h"
#include "fontengine/reader/SfntFaceSelect.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/SfntTrueTypeOutline.h"
#include "fontengine/reader/SfntVariation.h"
#include "fontengine/reader/SfntKern.h"
#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/Os2FontReader.h"
#include "fontengine/reader/MacNfntReader.h"
#include "fontengine/reader/MacFondReader.h"
#include "fontengine/reader/MacResourceForkReader.h"
#include "fontengine/reader/BdfFontReader.h"
#include "fontengine/reader/PsfFontReader.h"
#include "fontengine/reader/VfontReader.h"
#include "fontengine/reader/BmfFontReader.h"
#include "fontengine/reader/FzxFontReader.h"
#include "fontengine/reader/PcfFontReader.h"
#include "fontengine/reader/PcfFontReaderInternal.h"
#include "fontengine/reader/SnfFontReader.h"
#include "fontengine/reader/AfmFontReader.h"
#include "fontengine/reader/PfmFontReader.h"
#include "fontengine/reader/PkFontReader.h"
#include "fontengine/reader/WindowsFntReader.h"
#include "fontengine/reader/WindowsFonReader.h"
#include "fontengine/reader/DwfFontReader.h"
#include "fontengine/reader/SunNewsReader.h"
#include "fontengine/reader/AmigaContentsReader.h"
#include "fontengine/reader/AmigaStrikeReader.h"
#include "fontengine/reader/AmigaAnimReader.h"
#include "fontengine/reader/AmigaAnimFontMapReader.h"
#include "fontengine/reader/SfnFontReader.h"
#include "fontengine/reader/SvgFontReader.h"
#include "fontengine/reader/EotFontReader.h"
#include "fontengine/reader/Woff1Reader.h"
#include "fontengine/reader/Type3FontInternal.h"
#include "fontengine/reader/ShpFontInternal.h"
#include "fontengine/reader/Woff2Reader.h"
#include "fontengine/reader/Type1FontReader.h"
#include "fontengine/reader/Type1Hints.h"

#include <stdlib.h>
#include <string.h>

#define FE_FONT_MAX_BYTES (64u * 1024u * 1024u)

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static FontEngineStatus open_sfnt(const unsigned char *bytes, uint32_t byte_count, uint32_t face_index,
                                     FontEngineSfntView **out_view)
{
    FontEngineSfntView *view;
    uint32_t face_offset;
    unsigned char *normalized_bytes;
    uint32_t normalized_size;
    Woff1Result woff_result;
    Woff2Result woff2_result;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u || byte_count > FE_FONT_MAX_BYTES) {
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    normalized_bytes = 0;
    normalized_size = 0u;
    if (byte_count >= 4u && read_be32(bytes) == 0x774f4646u) {
        if (face_index != 0u)
            return FONT_ENGINE_INVALID_FONT;
        woff_result = fe_woff1_decode(bytes, byte_count, &normalized_bytes, &normalized_size);
        if (woff_result == FE_WOFF1_OUT_OF_MEMORY)
            return FONT_ENGINE_OUT_OF_MEMORY;
        if (woff_result != FE_WOFF1_OK)
            return FONT_ENGINE_INVALID_FONT;
        bytes = normalized_bytes;
        byte_count = normalized_size;
    } else if (byte_count >= 4u && read_be32(bytes) == 0x774f4632u) {
        woff2_result = fe_woff2_decode(bytes, byte_count, &normalized_bytes, face_index, &normalized_size);
        if (woff2_result == FE_WOFF2_OUT_OF_MEMORY)
            return FONT_ENGINE_OUT_OF_MEMORY;
        if (woff2_result == FE_WOFF2_UNSUPPORTED)
            return FONT_ENGINE_UNSUPPORTED;
        if (woff2_result != FE_WOFF2_OK)
            return FONT_ENGINE_INVALID_FONT;
        bytes = normalized_bytes;
        byte_count = normalized_size;
        face_index = 0u;
    }
    if (!fe_sfnt_select_face_offset(bytes, byte_count, face_index, &face_offset)) {
        free(normalized_bytes);
        return FONT_ENGINE_INVALID_FONT;
    }
    view = (FontEngineSfntView *)malloc(sizeof(*view));
    if (view == 0) {
        free(normalized_bytes);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    memset(view, 0, sizeof(*view));
    view->truetype_hint_cache =
        (SfntTrueTypeHintCacheSlot *)calloc(1u, sizeof(*view->truetype_hint_cache));
    if (view->truetype_hint_cache == 0) {
        free(normalized_bytes);
        free(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->owned_bytes = normalized_bytes;
    if (!fe_sfnt_directory_parse(bytes, byte_count, face_offset, &view->directory) ||
        !fe_sfnt_font_info_parse(&view->directory, &view->info) ||
        fe_sfnt_gasp_validate(&view->directory) != FONT_ENGINE_OK) {
        free(view->truetype_hint_cache);
        free(normalized_bytes);
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (view->info.has_glyf)
        fe_sfnt_truetype_overlap_init(&view->directory, &view->overlap);
    view->has_cff2 = fe_sfnt_directory_find(&view->directory, 0x43464632u) != 0;
    *out_view = view;
    return FONT_ENGINE_OK;
}

static void close_sfnt(FontEngineSfntView *view)
{
    if (view == 0)
        return;
    fe_sfnt_truetype_hint_cache_close(view->truetype_hint_cache);
    free(view->truetype_hint_cache);
    fe_sfnt_hvar_close(view->hvar);
    fe_sfnt_hvar_close(view->vvar);
    fe_sfnt_mvar_close(view->mvar);
    free(view->normalized_axes);
    free(view->gvar_advance_deltas);
    free(view->gvar_advance_status);
    free(view->gvar_horizontal_phantoms);
    free(view->gvar_vertical_advance_deltas);
    free(view->gvar_vertical_advance_status);
    free(view->owned_bytes);
    free(view);
}

static FontEngineStatus sfnt_set_variation_axes(FontEngineSfntView *view,
                                                   const FontEngineVariationAxis *axes,
                                                   uint32_t axis_count)
{
    double *normalized;
    uint16_t normalized_axis_count;
    double *gvar_advance_deltas = 0;
    unsigned char *gvar_advance_status = 0;
    double *gvar_horizontal_phantoms = 0;
    double *gvar_vertical_advance_deltas = 0;
    unsigned char *gvar_vertical_advance_status = 0;
    FontEngineStatus status;

    if (view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = fe_sfnt_variation_normalize(&view->directory, view->bytes, axes, axis_count, &normalized,
                                          &normalized_axis_count);
    if (status != FONT_ENGINE_OK)
        return status;
    {
        SfntHvar *hvar = 0;
        SfntHvar *vvar = 0;
        SfntMvar *mvar = 0;
        status = fe_sfnt_hvar_open(&view->directory, view->bytes, normalized, normalized_axis_count,
                                    view->info.glyph_count, &hvar);
        if (status == FONT_ENGINE_OK)
            status = fe_sfnt_vvar_open(&view->directory, view->bytes, normalized, normalized_axis_count,
                                        view->info.glyph_count, &vvar);
        if (status == FONT_ENGINE_OK)
            status =
                fe_sfnt_mvar_open(&view->directory, view->bytes, normalized, normalized_axis_count, &mvar);
        if (status != FONT_ENGINE_OK) {
            free(normalized);
            fe_sfnt_hvar_close(hvar);
            fe_sfnt_hvar_close(vvar);
            fe_sfnt_mvar_close(mvar);
            return status;
        }
        if (normalized_axis_count != 0u && fe_sfnt_directory_find(&view->directory, 0x67766172u) != 0 &&
            fe_sfnt_directory_find(&view->directory, 0x676c7966u) != 0) {
            if (hvar == 0) {
                gvar_advance_deltas = (double *)calloc(view->info.glyph_count, sizeof(*gvar_advance_deltas));
                gvar_advance_status =
                    (unsigned char *)calloc(view->info.glyph_count, sizeof(*gvar_advance_status));
                gvar_horizontal_phantoms =
                    (double *)calloc((size_t)view->info.glyph_count * 2u, sizeof(*gvar_horizontal_phantoms));
            }
            if (vvar == 0) {
                gvar_vertical_advance_deltas =
                    (double *)calloc(view->info.glyph_count, sizeof(*gvar_vertical_advance_deltas));
                gvar_vertical_advance_status =
                    (unsigned char *)calloc(view->info.glyph_count, sizeof(*gvar_vertical_advance_status));
            }
            if ((hvar == 0 &&
                 (gvar_advance_deltas == 0 || gvar_advance_status == 0 || gvar_horizontal_phantoms == 0)) ||
                (vvar == 0 && (gvar_vertical_advance_deltas == 0 || gvar_vertical_advance_status == 0))) {
                free(normalized);
                free(gvar_advance_deltas);
                free(gvar_advance_status);
                free(gvar_horizontal_phantoms);
                free(gvar_vertical_advance_deltas);
                free(gvar_vertical_advance_status);
                fe_sfnt_hvar_close(hvar);
                fe_sfnt_hvar_close(vvar);
                fe_sfnt_mvar_close(mvar);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
        }
        fe_sfnt_hvar_close(view->hvar);
        fe_sfnt_hvar_close(view->vvar);
        fe_sfnt_mvar_close(view->mvar);
        view->hvar = hvar;
        view->vvar = vvar;
        view->mvar = mvar;
    }
    free(view->normalized_axes);
    free(view->gvar_advance_deltas);
    free(view->gvar_advance_status);
    free(view->gvar_horizontal_phantoms);
    free(view->gvar_vertical_advance_deltas);
    free(view->gvar_vertical_advance_status);
    view->normalized_axes = normalized;
    view->normalized_axis_count = normalized_axis_count;
    view->gvar_advance_deltas = gvar_advance_deltas;
    view->gvar_advance_status = gvar_advance_status;
    view->gvar_horizontal_phantoms = gvar_horizontal_phantoms;
    view->gvar_vertical_advance_deltas = gvar_vertical_advance_deltas;
    view->gvar_vertical_advance_status = gvar_vertical_advance_status;
    fe_sfnt_truetype_hint_cache_reset(view->truetype_hint_cache);
    return FONT_ENGINE_OK;
}

static FontEngineStatus glyph(const FontEngineSfntView *view, uint32_t codepoint, uint32_t *out_glyph,
                                 double *out_advance)
{
    uint16_t glyph_id;
    uint16_t advance;
    double delta;

    if (view == 0 || out_glyph == 0 || out_advance == 0 || codepoint > 0x10ffffu ||
        (codepoint >= 0xd800u && codepoint <= 0xdfffu)) {
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    if (!fe_sfnt_cmap_glyph_for_codepoint(&view->directory, &view->info, codepoint, &glyph_id)) {
        return FONT_ENGINE_UNSUPPORTED;
    }
    if (glyph_id == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (!fe_sfnt_advance_for_glyph(&view->directory, &view->info, glyph_id, &advance)) {
        return FONT_ENGINE_INVALID_FONT;
    }
    if (font_engine_sfnt_view_advance_delta(view, glyph_id, &delta) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    *out_glyph = glyph_id;
    *out_advance = (double)advance + delta;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_view_glyph_outline(const FontEngineSfntView *view,
                                                            uint32_t glyph_id,
                                                            FontEngineOutlineCommand *commands,
                                                            uint32_t capacity, uint32_t *out_count)
{
    if (view == 0 || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    return fe_sfnt_outline_from_directory(&view->directory, glyph_id, view->normalized_axes,
                                           view->normalized_axis_count, commands, capacity, out_count);
}

FontEngineStatus font_engine_sfnt_view_notdef_advance(const FontEngineSfntView *view,
                                                             double *out_advance)
{
    uint16_t advance;
    double delta;
    if (view == 0 || out_advance == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!fe_sfnt_advance_for_glyph(&view->directory, &view->info, 0u, &advance))
        return FONT_ENGINE_INVALID_FONT;
    if (font_engine_sfnt_view_advance_delta(view, 0u, &delta) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    *out_advance = (double)advance + delta;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_view_glyph_advance(const FontEngineSfntView *view,
                                                            uint32_t glyph_id, double *out_advance)
{
    uint16_t advance;
    double delta;
    if (view == 0 || out_advance == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_id >= view->info.glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!fe_sfnt_advance_for_glyph(&view->directory, &view->info, (uint16_t)glyph_id, &advance))
        return FONT_ENGINE_INVALID_FONT;
    if (font_engine_sfnt_view_advance_delta(view, glyph_id, &delta) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    *out_advance = (double)advance + delta;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_view_lsb_delta(const FontEngineSfntView *view, uint32_t glyph_id,
                                                        double *out_delta)
{
    if (view == 0 || out_delta == 0 || glyph_id >= view->info.glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_hvar_lsb_delta(view->hvar, glyph_id, out_delta);
}

FontEngineStatus font_engine_sfnt_view_kern_adjustment(const FontEngineSfntView *view,
                                                              uint32_t left_glyph, uint32_t right_glyph,
                                                              int32_t *out_adjustment)
{
    if (view == 0 || out_adjustment == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_kern_adjustment(&view->directory, left_glyph, right_glyph, out_adjustment);
}

FontEngineStatus font_engine_sfnt_view_gpos_plan_init(const FontEngineSfntView *view,
                                                             uint32_t script_tag, uint32_t language_tag,
                                                             SfntGposPlan *out_plan)
{
    if (view == 0 || out_plan == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_gpos_plan_init(&view->directory, view->normalized_axes, view->normalized_axis_count,
                                   script_tag, language_tag, out_plan);
}

FontEngineStatus font_engine_sfnt_view_gsub_plan_init(const FontEngineSfntView *view,
                                                             uint32_t script_tag, uint32_t language_tag,
                                                             SfntGsubPlan *out_plan)
{
    if (view == 0 || out_plan == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_gsub_plan_init(&view->directory, view->normalized_axes, view->normalized_axis_count,
                                   script_tag, language_tag, out_plan);
}

static const FontEngineReaderAbi g_reader_abi = {
    (uint32_t)sizeof(FontEngineReaderAbi),
    FONT_ENGINE_READER_ABI_VERSION,
    open_sfnt,
    close_sfnt,
    font_engine_sfnt_info,
    sfnt_set_variation_axes,
    font_engine_sfnt_mvar_delta,
    glyph,
    font_engine_open_os2,
    font_engine_close_os2,
    font_engine_os2_info,
    font_engine_os2_glyph,
    font_engine_open_bdf,
    font_engine_close_bdf,
    font_engine_bdf_info,
    font_engine_bdf_glyph,
    font_engine_open_psf,
    font_engine_close_psf,
    font_engine_psf_info,
    font_engine_psf_glyph,
    font_engine_open_vfont,
    font_engine_close_vfont,
    font_engine_vfont_info,
    font_engine_vfont_glyph,
    font_engine_open_bmf,
    font_engine_close_bmf,
    font_engine_bmf_info,
    font_engine_bmf_glyph,
    font_engine_bmf_kerning,
    font_engine_open_fzx,
    font_engine_close_fzx,
    font_engine_fzx_info,
    font_engine_fzx_glyph,
    font_engine_open_pcf,
    font_engine_close_pcf,
    font_engine_pcf_info,
    font_engine_pcf_glyph,
    font_engine_open_snf,
    font_engine_close_snf,
    font_engine_snf_info,
    font_engine_snf_glyph,
    font_engine_open_afm,
    font_engine_close_afm,
    font_engine_afm_info,
    font_engine_afm_glyph_at,
    font_engine_afm_ligature_at,
    font_engine_afm_find_glyph,
    font_engine_open_pk,
    font_engine_close_pk,
    font_engine_pk_info,
    font_engine_pk_glyph,
    font_engine_open_windows_fnt,
    font_engine_close_windows_fnt,
    font_engine_windows_fnt_info,
    font_engine_windows_fnt_glyph,
    font_engine_windows_fnt_vector_outline,
    font_engine_os2_outline,
    {font_engine_open_mac_nfnt, font_engine_close_mac_nfnt, font_engine_mac_nfnt_info,
     font_engine_mac_nfnt_glyph, font_engine_open_mac_fond, font_engine_close_mac_fond,
     font_engine_mac_fond_info, font_engine_mac_fond_association,
     font_engine_open_mac_resource_fork, font_engine_close_mac_resource_fork,
     font_engine_mac_resource_fork_info, font_engine_mac_resource_fork_entry,
     font_engine_open_mac_nfnt_with_color_table, font_engine_mac_nfnt_color_table,
     font_engine_mac_fond_width_entry, font_engine_mac_fond_kern_entry},
    font_engine_open_dwf,
    font_engine_close_dwf,
    font_engine_dwf_info,
    font_engine_dwf_glyph,
    font_engine_open_sun_news,
    font_engine_close_sun_news,
    font_engine_sun_news_info,
    font_engine_sun_news_glyph,
    {{{font_engine_open_amiga_contents, font_engine_close_amiga_contents,
       font_engine_amiga_contents_info, font_engine_amiga_contents_strike},
      {font_engine_open_amiga_strike, font_engine_close_amiga_strike,
       font_engine_amiga_strike_info, font_engine_amiga_strike_glyph},
      {font_engine_open_amiga_anim, font_engine_close_amiga_anim, font_engine_amiga_anim_info,
       font_engine_amiga_anim_frame_info, font_engine_amiga_anim_frame_pixels},
      {font_engine_open_amiga_animfont_map, font_engine_close_amiga_animfont_map,
       font_engine_amiga_animfont_map_info, font_engine_amiga_animfont_map_glyph_at,
       font_engine_amiga_animfont_map_find_glyph}},
     {font_engine_sfn_collection_count, font_engine_open_sfn, font_engine_close_sfn,
      font_engine_sfn_info, font_engine_sfn_glyph, font_engine_sfn_find_glyph,
      font_engine_sfn_layer, font_engine_sfn_fragment_info, font_engine_sfn_fragment_command,
      font_engine_sfn_fragment_pixels, font_engine_sfn_color, font_engine_sfn_ligature_match,
      font_engine_sfn_kerning},
     {font_engine_open_svg_font, font_engine_close_svg_font, font_engine_svg_font_info,
      font_engine_svg_font_glyph, font_engine_svg_font_find_glyph,
      font_engine_svg_font_glyph_command, font_engine_svg_font_missing_command},
     {font_engine_open_eot, font_engine_close_eot, font_engine_eot_info}},
    {font_engine_open_type1, font_engine_close_type1, font_engine_type1_info,
     font_engine_type1_glyph, font_engine_type1_glyph_outline, font_engine_open_type1_instance,
     fe_type1_hinted_outline},
    {font_engine_open_type3, font_engine_close_type3, font_engine_type3_info,
     font_engine_type3_glyph, font_engine_type3_command, font_engine_type3_text_run},
    {font_engine_open_shp, font_engine_close_shp, font_engine_shp_info, font_engine_shp_glyph,
     font_engine_shp_instructions, font_engine_shp_map_packed_unicode,
     font_engine_shp_glyph_vector, font_engine_shp_glyph_vector_oriented},
    font_engine_open_pfm,
    font_engine_close_pfm,
    font_engine_pfm_info,
    font_engine_pfm_glyph_at,
    fe_sfnt_vertical_advance,
    fe_sfnt_vertical_origin_y,
    font_engine_afm_kerning,
    font_engine_pfm_kerning,
    {font_engine_windows_fon_open, font_engine_windows_fon_close, font_engine_windows_fon_info,
     font_engine_windows_fon_resource},
    font_engine_snf_glyph_pixels,
    font_engine_psf_find_glyph,
    font_engine_psf_match_sequence,
    font_engine_psf_glyph_index,
    font_engine_afm_track_kern_count,
    font_engine_afm_track_kern_at,
    font_engine_afm_track_kern_value,
    font_engine_afm_composite_count,
    font_engine_afm_composite_at,
    font_engine_afm_composite_part_at,
    font_engine_bdf_glyph_at,
    font_engine_bdf_find_glyph,
    font_engine_pcf_glyph_at,
    font_engine_pcf_glyph_details,
    font_engine_pcf_find_glyph,
    font_engine_windows_fnt_glyph_rgba,
    font_engine_amiga_anim_frame_rgba,
    font_engine_shp_glyph_vector_vertical,
    {font_engine_pfm_extended_metrics, font_engine_pfm_origin, font_engine_pfm_track,
     font_engine_pfm_track_value}};

const FontEngineReaderAbi *font_engine_reader_get_abi(uint32_t requested_version)
{
    if (requested_version != FONT_ENGINE_READER_ABI_VERSION)
        return 0;
    return &g_reader_abi;
}
