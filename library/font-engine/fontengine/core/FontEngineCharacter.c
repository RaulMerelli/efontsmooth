#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/core/FontEnginePfmCodepage.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"

#include <string.h>

FontEngineStatus font_engine_map_character(FontEngine *engine, const FontEngineFont *font,
                                                uint32_t codepoint, uint32_t *out_glyph_id)
{
    const FontEngineReaderAbi *reader;
    FontEngineStatus status;
    double advance;
    uint32_t code;
    if (!engine || !font || !out_glyph_id || codepoint > 0x10ffffu ||
        (codepoint >= 0xd800u && codepoint <= 0xdfffu))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_glyph_id = 0;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (!reader)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->sfnt_view && reader->glyph) {
        status = reader->glyph(font->sfnt_view, codepoint, out_glyph_id, &advance);
        if (status == FONT_ENGINE_OK && !*out_glyph_id)
            return FONT_ENGINE_NOT_FOUND;
        return status;
    }
    if (font->windows_fnt_view) {
        for (code = font->windows_fnt_info.first_codepoint;
             code <= font->windows_fnt_info.last_codepoint; ++code) {
            if (font_engine_windows_fnt_codepoint(font->windows_fnt_info.character_set,
                                                       font->code_page, code) == codepoint) {
                *out_glyph_id = code;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    return FONT_ENGINE_UNSUPPORTED;
}

static FontEngineStatus map_glyph_status(FontEngineStatus status, int *out_supported)
{
    if (status == FONT_ENGINE_NOT_FOUND) {
        *out_supported = 0;
        return FONT_ENGINE_OK;
    }
    if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL) {
        *out_supported = 1;
        return FONT_ENGINE_OK;
    }
    return status;
}

static FontEngineStatus supports_sfnt(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                         uint32_t codepoint, int *out_supported)
{
    FontEngineSfntView *view = 0;
    uint32_t glyph = 0u;
    double advance = 0.0;
    FontEngineStatus status;

    if (reader->open_sfnt == 0 || reader->close_sfnt == 0 || reader->glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->sfnt_view != 0) {
        view = font->sfnt_view;
    } else {
        status = reader->open_sfnt(font->source_bytes, font->source_byte_count, font->face_index, &view);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    status = reader->glyph(view, codepoint, &glyph, &advance);
    if (font->sfnt_view == 0)
        reader->close_sfnt(view);
    if (status == FONT_ENGINE_NOT_FOUND) {
        *out_supported = 0;
        return FONT_ENGINE_OK;
    }
    if (status == FONT_ENGINE_OK) {
        *out_supported = glyph != 0u;
        return FONT_ENGINE_OK;
    }
    return status;
}

static FontEngineStatus supports_bdf(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                        uint32_t codepoint, int *out_supported)
{
    uint32_t glyph_id;
    FontEngineStatus status;
    if (font->bdf_view == 0 || reader->bdf_find_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->bdf_find_glyph(font->bdf_view, codepoint, &glyph_id);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_psf(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                        uint32_t codepoint, int *out_supported)
{
    FontEnginePsfGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;

    if (font->psf_view == 0 || reader->psf_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->psf_glyph(font->psf_view, codepoint, &info, 0, 0u, &required);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_sun_news(const FontEngineFont *font,
                                             const FontEngineReaderAbi *reader, uint32_t codepoint,
                                             int *out_supported)
{
    FontEngineSunNewsGlyphInfo info;
    FontEngineStatus status = font_engine_sun_news_find_glyph(font, reader, codepoint, 0, &info);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_vfont(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                          uint32_t codepoint, int *out_supported)
{
    FontEngineVfontGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;

    if (font->vfont_view == 0 || reader->vfont_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->vfont_glyph(font->vfont_view, codepoint, &info, 0, 0u, &required);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_bmf(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                        uint32_t codepoint, int *out_supported)
{
    FontEngineBmfGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;

    if (font->bmf_view == 0 || reader->bmf_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->bmf_glyph(font->bmf_view, codepoint, &info, 0, 0u, &required);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_fzx(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                        uint32_t codepoint, int *out_supported)
{
    FontEngineFzxGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;

    if (font->fzx_view == 0 || reader->fzx_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->fzx_glyph(font->fzx_view, codepoint, &info, 0, 0u, &required);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_pk(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                       uint32_t codepoint, int *out_supported)
{
    FontEnginePkGlyphInfo info;
    uint32_t required = 0u;
    FontEngineStatus status;
    if (font->pk_view == 0 || reader->pk_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->pk_glyph(font->pk_view, codepoint, &info, 0, 0u, &required);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_pcf(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                        uint32_t codepoint, int *out_supported)
{
    FontEngineStatus status;
    uint32_t glyph_id = 0u;
    if (font->pcf_view == 0 || reader->pcf_find_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->pcf_find_glyph(font->pcf_view, codepoint, &glyph_id);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_windows_fnt(const FontEngineFont *font,
                                                const FontEngineReaderAbi *reader, uint32_t codepoint,
                                                int *out_supported)
{
    FontEngineWindowsFntGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;
    uint32_t code;
    uint32_t character_code = 0xffffffffu;

    if (font->windows_fnt_view == 0)
        return FONT_ENGINE_UNSUPPORTED;
    for (code = font->windows_fnt_info.first_codepoint; code <= font->windows_fnt_info.last_codepoint;
         ++code) {
        if (font_engine_windows_fnt_codepoint(font->windows_fnt_info.character_set, font->code_page,
                                                  code) == codepoint) {
            character_code = code;
            break;
        }
    }
    if (character_code == 0xffffffffu) {
        *out_supported = 0;
        return FONT_ENGINE_OK;
    }
    if ((font->face_info.flags & FONT_ENGINE_FACE_INFO_OUTLINE) != 0u) {
        int32_t advance = 0;
        if (reader->windows_fnt_vector_outline == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->windows_fnt_vector_outline(font->windows_fnt_view, character_code, 0, 0u, &required,
                                                    &advance);
        return map_glyph_status(status, out_supported);
    }
    if (reader->windows_fnt_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->windows_fnt_glyph(font->windows_fnt_view, character_code, &info, 0, 0u, &required);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_os2(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                        uint32_t codepoint, int *out_supported)
{
    FontEngineOs2GlyphInfo glyph_info;
    FontEngineStatus status;
    uint32_t required = 0u;
    uint32_t index;
    const FontEngineOs2Info *info = &font->os2_info;

    if (font->os2_view == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (codepoint < info->first_character || codepoint > info->last_character) {
        *out_supported = 0;
        return FONT_ENGINE_OK;
    }
    index = codepoint - info->first_character;
    if ((info->definition_flags & 1u) != 0u) {
        int32_t advance = 0;
        if (reader->os2_outline == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->os2_outline(font->os2_view, index, 0, 0u, &required, &advance);
        return map_glyph_status(status, out_supported);
    }
    if (reader->os2_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&glyph_info, 0, sizeof(glyph_info));
    glyph_info.struct_size = (uint32_t)sizeof(glyph_info);
    glyph_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->os2_glyph(font->os2_view, index, &glyph_info, 0, 0u, &required);
    return map_glyph_status(status, out_supported);
}

static FontEngineStatus supports_indexed_bitmap(const FontEngineFont *font,
                                                   const FontEngineReaderAbi *reader, uint32_t codepoint,
                                                   int *out_supported)
{
    FontEngineBitmapGlyph glyph;
    FontEngineStatus status = font_engine_load_indexed_bitmap(font, reader, codepoint, 0, &glyph);
    if (status == FONT_ENGINE_NOT_FOUND) {
        *out_supported = 0;
        return FONT_ENGINE_OK;
    }
    if (status == FONT_ENGINE_OK) {
        *out_supported = 1;
        return FONT_ENGINE_OK;
    }
    return status;
}

static FontEngineStatus supports_amiga(const FontEngineFont *font, uint32_t codepoint,
                                          int *out_supported)
{
    if (font->amiga_view == 0 || font->amiga_info.glyph_count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    *out_supported =
        codepoint >= font->amiga_info.first_codepoint && codepoint <= font->amiga_info.last_codepoint;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_supports_character(FontEngine *engine, const FontEngineFont *font,
                                                       uint32_t codepoint, int *out_supported)
{
    const FontEngineReaderAbi *reader;
    uint32_t low;
    uint32_t high;

    if (engine == 0 || font == 0 || out_supported == 0 ||
        (font->source_bytes == 0 &&
         (font->source_kind != FONT_ENGINE_SOURCE_SFNT || font->sfnt_view == 0)) ||
        codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_supported = 0;
    if (font->has_codepoint_range_override) {
        low = 0u;
        high = font->codepoint_range_count;
        while (low < high) {
            uint32_t middle = low + (high - low) / 2u;
            const FontEngineCodepointRange *range = &font->codepoint_ranges[middle];
            if (codepoint < range->first_codepoint)
                high = middle;
            else if (codepoint > range->last_codepoint)
                low = middle + 1u;
            else {
                *out_supported = 1;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_OK;
    }
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0)
        return FONT_ENGINE_UNSUPPORTED;
    switch (font->source_kind) {
    case FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT: {
        FontEngineMacBitmapSfntView view;
        uint32_t glyph_id;
        uint32_t advance;
        uint32_t ppem;
        FontEngineStatus status =
            font_engine_mac_bitmap_sfnt_open(font->source_bytes, font->source_byte_count, &view);
        if (status != FONT_ENGINE_OK)
            return status;
        status = font_engine_mac_bitmap_sfnt_view_map(&view, codepoint, 0.0, &glyph_id, &advance, &ppem);
        if (status == FONT_ENGINE_NOT_FOUND) {
            *out_supported = 0;
            return FONT_ENGINE_OK;
        }
        if (status == FONT_ENGINE_OK)
            *out_supported = 1;
        return status;
    }
    case FONT_ENGINE_SOURCE_SFNT:
        return supports_sfnt(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_BDF:
        return supports_bdf(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_PSF:
        return supports_psf(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_MAC_NFNT:
        if (font->mac_nfnt_view == 0)
            return FONT_ENGINE_INVALID_FONT;
        codepoint = font_engine_mac_nfnt_byte(codepoint, font->mac_nfnt_script, font->mac_nfnt_symbol);
        if (codepoint < font->mac_nfnt_info.first_character ||
            codepoint > font->mac_nfnt_info.last_character) {
            *out_supported = 0;
            return FONT_ENGINE_OK;
        }
        {
            FontEngineMacNfntGlyphInfo info;
            uint32_t required = 0u;
            FontEngineStatus status;
            memset(&info, 0, sizeof(info));
            info.struct_size = (uint32_t)sizeof(info);
            info.version = FONT_ENGINE_READER_ABI_VERSION;
            status =
                reader->mac.nfnt_glyph(font->mac_nfnt_view, codepoint - font->mac_nfnt_info.first_character,
                                       &info, 0, 0u, &required);
            return map_glyph_status(status, out_supported);
        }
    case FONT_ENGINE_SOURCE_PCF:
        return supports_pcf(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_VFONT:
        return supports_vfont(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_BMF:
        return supports_bmf(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_FZX:
        return supports_fzx(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_PK:
        return supports_pk(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_WINDOWS_FNT:
        return supports_windows_fnt(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_OS2_FNT:
        return supports_os2(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_SUN_NEWS:
        return supports_sun_news(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_SFN:
        return font_engine_sfn_supports_character(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_SNF: {
        FontEngineSnfGlyphInfo info;
        FontEngineStatus status;
        if (font->snf_view == 0 || reader->snf_glyph == 0)
            return FONT_ENGINE_INVALID_FONT;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->snf_glyph(font->snf_view, codepoint, &info);
        return map_glyph_status(status, out_supported);
    }
    case FONT_ENGINE_SOURCE_DWF:
        return supports_indexed_bitmap(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_AMIGA_STRIKE:
        return supports_amiga(font, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_AMIGA_ANIM:
        if (font->amiga_anim_view == 0)
            return FONT_ENGINE_INVALID_FONT;
        *out_supported = codepoint < font->amiga_anim_info.frame_count;
        return FONT_ENGINE_OK;
    case FONT_ENGINE_SOURCE_AMIGA_ANIMFONT:
        return font_engine_amiga_animfont_supports_character(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_SVG_FONT:
        return font_engine_svg_supports_character(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_TYPE1:
        return font_engine_type1_supports_character(font, reader, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_TYPE3:
        return font_engine_type3_supports_character(font, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_SHP:
        return font_engine_shp_supports_character(font, codepoint, out_supported);
    case FONT_ENGINE_SOURCE_AFM:
    case FONT_ENGINE_SOURCE_PFM:
        return font_engine_afm_supports_character(font, codepoint, out_supported);
    default:
        return FONT_ENGINE_UNSUPPORTED;
    }
}
