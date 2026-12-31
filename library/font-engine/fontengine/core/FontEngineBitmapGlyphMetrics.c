#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineBitmapGlyphMetrics.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"

#include <string.h>

static FontEngineStatus store_bitmap_metrics(int32_t width, int32_t height, double bearing_x,
                                                int32_t bearing_y, double advance, double scale,
                                                FontEngineGlyphMetrics *out_metrics)
{
    if (width < 0 || height < 0)
        return FONT_ENGINE_INVALID_FONT;
    out_metrics->advance_x = advance * scale;
    out_metrics->side_bearing_left = bearing_x * scale;
    out_metrics->bounds_left = bearing_x * scale;
    out_metrics->bounds_top = (double)bearing_y * scale;
    out_metrics->bounds_right = (bearing_x + (double)width) * scale;
    out_metrics->bounds_bottom = ((double)bearing_y - (double)height) * scale;
    out_metrics->side_bearing_right = out_metrics->advance_x - out_metrics->bounds_right;
    out_metrics->flags |= FONT_ENGINE_GLYPH_METRICS_HORIZONTAL | FONT_ENGINE_GLYPH_METRICS_BOUNDS |
                          FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS;
    return FONT_ENGINE_OK;
}

#define FE_READ_BITMAP_METRICS(kind_value, view_field, reader_field, info_type, glyph_value)                \
    case kind_value: {                                                                                       \
        info_type info;                                                                                      \
        uint32_t required = 0u;                                                                              \
        memset(&info, 0, sizeof(info));                                                                      \
        info.struct_size = (uint32_t)sizeof(info);                                                           \
        info.version = FONT_ENGINE_READER_ABI_VERSION;                                                   \
        if (font->view_field == 0 || reader->reader_field == 0)                                              \
            return FONT_ENGINE_UNSUPPORTED;                                                              \
        status = reader->reader_field(font->view_field, (glyph_value), &info, 0, 0u, &required);             \
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL)                                                      \
            status = required != 0u ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;                     \
        if (status != FONT_ENGINE_OK)                                                                    \
            return status;                                                                                   \
        return store_bitmap_metrics(info.width, info.height, info.bearing_x, info.bearing_y, info.advance,   \
                                    scale, out_metrics);                                                     \
    }

FontEngineStatus font_engine_sun_news_find_glyph(const FontEngineFont *font,
                                                        const FontEngineReaderAbi *reader,
                                                        uint32_t codepoint, uint32_t *out_index,
                                                        FontEngineSunNewsGlyphInfo *out_info)
{
    uint32_t low = 0u, high, required = 0u;
    if (font->sun_news_view == 0 || reader->sun_news_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    high = font->sun_news_info.glyph_count;
    while (low < high) {
        uint32_t index = low + (high - low) / 2u;
        FontEngineStatus status;
        memset(out_info, 0, sizeof(*out_info));
        out_info->struct_size = (uint32_t)sizeof(*out_info);
        out_info->version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->sun_news_glyph(font->sun_news_view, index, out_info, 0, 0u, &required);
        /* Nonempty bitmap metadata queries report BUFFER_TOO_SMALL. */
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        if (out_info->codepoint == codepoint) {
            if (out_index != 0)
                *out_index = index;
            return FONT_ENGINE_OK;
        }
        if (out_info->codepoint < codepoint)
            low = index + 1u;
        else
            high = index;
    }
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus sun_news_metrics(const FontEngineFont *font,
                                            const FontEngineReaderAbi *reader, uint32_t codepoint,
                                            double scale, FontEngineGlyphMetrics *out_metrics)
{
    FontEngineSunNewsGlyphInfo info;
    FontEngineStatus status = font_engine_sun_news_find_glyph(font, reader, codepoint, 0, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    return store_bitmap_metrics(info.width, info.height, info.bearing_x, info.bearing_y, info.advance, scale,
                                out_metrics);
}

static FontEngineStatus bdf_metrics(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                       uint32_t glyph_id, double scale, FontEngineGlyphMetrics *metrics)
{
    FontEngineBdfGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;
    if (font->bdf_view == 0 || reader->bdf_glyph_at == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (glyph_id == 0u)
        return FONT_ENGINE_NOT_FOUND;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->bdf_glyph_at(font->bdf_view, glyph_id - 1u, &info, 0, 0u, &required);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
        status = FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    metrics->bounds_left = (double)info.bearing_x * scale;
    metrics->bounds_top = (double)info.bearing_y * scale;
    metrics->bounds_right = ((double)info.bearing_x + info.width) * scale;
    metrics->bounds_bottom = ((double)info.bearing_y - info.height) * scale;
    metrics->flags |= FONT_ENGINE_GLYPH_METRICS_BOUNDS;
    if (info.metrics_set != 1u) {
        metrics->advance_x = (double)info.advance * scale;
        metrics->side_bearing_left = metrics->bounds_left;
        metrics->side_bearing_right = metrics->advance_x - metrics->bounds_right;
        metrics->flags |=
            FONT_ENGINE_GLYPH_METRICS_HORIZONTAL | FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS;
    }
    if (info.metrics_set != 0u) {
        metrics->advance_y = -(double)info.vertical_advance_y * scale;
        metrics->side_bearing_top = ((double)info.vertical_origin_y - info.bearing_y) * scale;
        metrics->side_bearing_bottom =
            metrics->advance_y - metrics->side_bearing_top - (double)info.height * scale;
        metrics->flags |=
            FONT_ENGINE_GLYPH_METRICS_VERTICAL | FONT_ENGINE_GLYPH_METRICS_VERTICAL_BEARINGS;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_bitmap_glyph_metrics(const FontEngineFont *font,
                                                         const FontEngineReaderAbi *reader,
                                                         uint32_t glyph_id, double scale,
                                                         FontEngineGlyphMetrics *out_metrics)
{
    FontEngineStatus status;
    if (font == 0 || reader == 0 || out_metrics == 0 || !(scale > 0.0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT &&
        glyph_id < font->mac_nfnt_info.first_character)
        return FONT_ENGINE_NOT_FOUND;
    if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT &&
        (font->face_info.flags & FONT_ENGINE_FACE_INFO_OUTLINE) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    switch (font->source_kind) {
    case FONT_ENGINE_SOURCE_BDF:
        return bdf_metrics(font, reader, glyph_id, scale, out_metrics);
    case FONT_ENGINE_SOURCE_PSF: {
        FontEnginePsfGlyphInfo info;
        uint32_t required = 0u;
        if (font->psf_view == 0 || reader->psf_glyph_index == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->psf_glyph_index(font->psf_view, glyph_id, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
            status = required != 0u ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
        if (status != FONT_ENGINE_OK)
            return status;
        return store_bitmap_metrics(info.width, info.height, info.bearing_x, info.bearing_y, info.advance,
                                    scale, out_metrics);
    }
    case FONT_ENGINE_SOURCE_PCF: {
        FontEnginePcfGlyphInfo info;
        uint32_t required = 0u;
        if (font->pcf_view == 0 || reader->pcf_glyph_at == 0)
            return FONT_ENGINE_UNSUPPORTED;
        if (glyph_id == 0u)
            return FONT_ENGINE_NOT_FOUND;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->pcf_glyph_at(font->pcf_view, glyph_id - 1u, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        return store_bitmap_metrics(info.width, info.height, info.bearing_x, info.bearing_y, info.advance,
                                    scale, out_metrics);
    }
        FE_READ_BITMAP_METRICS(FONT_ENGINE_SOURCE_VFONT, vfont_view, vfont_glyph,
                                FontEngineVfontGlyphInfo, glyph_id)
        FE_READ_BITMAP_METRICS(FONT_ENGINE_SOURCE_BMF, bmf_view, bmf_glyph, FontEngineBmfGlyphInfo,
                                glyph_id)
        FE_READ_BITMAP_METRICS(FONT_ENGINE_SOURCE_PK, pk_view, pk_glyph, FontEnginePkGlyphInfo,
                                glyph_id)
    case FONT_ENGINE_SOURCE_FZX: {
        FontEngineFzxGlyphInfo info;
        uint32_t required = 0u;
        if (font->fzx_view == 0 || reader->fzx_glyph == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->fzx_glyph(font->fzx_view, glyph_id, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        /* The FZX shaper moves the pen before drawing the bitmap. */
        return store_bitmap_metrics(info.width, info.height, 0.0, info.bearing_y, info.advance, scale,
                                    out_metrics);
    }
    case FONT_ENGINE_SOURCE_WINDOWS_FNT: {
        FontEngineWindowsFntGlyphInfo info;
        uint32_t required = 0u;
        if (font->windows_fnt_view == 0 || reader->windows_fnt_glyph == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->windows_fnt_glyph(font->windows_fnt_view, glyph_id, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        return store_bitmap_metrics(info.width, info.height, info.bearing_x_exact, info.bearing_y,
                                    info.advance_exact, scale, out_metrics);
    }
    case FONT_ENGINE_SOURCE_MAC_NFNT: {
        FontEngineMacNfntGlyphInfo info;
        uint32_t required = 0u;
        if (font->mac_nfnt_view == 0 || reader->mac.nfnt_glyph == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.nfnt_glyph(font->mac_nfnt_view, glyph_id - font->mac_nfnt_info.first_character,
                                        &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
            status = required != 0u ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
        if (status != FONT_ENGINE_OK)
            return status;
        return store_bitmap_metrics(info.width, info.height, info.bearing_x, info.bearing_y,
                                    (double)info.advance_8_8 / 256.0, scale, out_metrics);
    }
        FE_READ_BITMAP_METRICS(FONT_ENGINE_SOURCE_AMIGA_STRIKE, amiga_view,
                                specialized.amiga.strike.glyph, FontEngineAmigaGlyphInfo, glyph_id)
    case FONT_ENGINE_SOURCE_OS2_FNT: {
        FontEngineOs2GlyphInfo info;
        uint32_t required = 0u;
        if ((font->os2_info.definition_flags & 1u) != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        if (glyph_id < font->os2_info.first_character || glyph_id > font->os2_info.last_character)
            return FONT_ENGINE_NOT_FOUND;
        if (font->os2_view == 0 || reader->os2_glyph == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->os2_glyph(font->os2_view, glyph_id - font->os2_info.first_character, &info, 0, 0u,
                                   &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        if (info.width < 0 || info.height < 0)
            return FONT_ENGINE_INVALID_FONT;
        out_metrics->advance_x = (double)info.advance * scale;
        out_metrics->side_bearing_left = (double)info.bearing_x * scale;
        out_metrics->side_bearing_right =
            ((double)info.advance - (double)info.bearing_x - (double)info.width) * scale;
        out_metrics->flags |=
            FONT_ENGINE_GLYPH_METRICS_HORIZONTAL | FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS;
        return FONT_ENGINE_OK;
    }
    case FONT_ENGINE_SOURCE_DWF: {
        FontEngineDwfGlyphInfo info;
        uint32_t low = 0u, high = font->dwf_info.glyph_count, required = 0u;
        if (font->dwf_view == 0 || reader->dwf_glyph == 0)
            return FONT_ENGINE_UNSUPPORTED;
        while (low < high) {
            uint32_t index = low + (high - low) / 2u;
            memset(&info, 0, sizeof(info));
            info.struct_size = (uint32_t)sizeof(info);
            info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->dwf_glyph(font->dwf_view, index, &info, 0, 0u, &required);
            if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
                status = FONT_ENGINE_OK;
            if (status != FONT_ENGINE_OK)
                return status;
            if (info.codepoint < glyph_id)
                low = index + 1u;
            else
                high = index;
        }
        if (low >= font->dwf_info.glyph_count)
            return FONT_ENGINE_NOT_FOUND;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->dwf_glyph(font->dwf_view, low, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        if (info.codepoint != glyph_id)
            return FONT_ENGINE_NOT_FOUND;
        return store_bitmap_metrics(info.width, info.height, info.bearing_x, info.bearing_y, info.advance,
                                    scale, out_metrics);
    }
    case FONT_ENGINE_SOURCE_SUN_NEWS:
        return sun_news_metrics(font, reader, glyph_id, scale, out_metrics);
    case FONT_ENGINE_SOURCE_SNF: {
        FontEngineSnfGlyphInfo info;
        if (font->snf_view == 0 || reader->snf_glyph == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->snf_glyph(font->snf_view, glyph_id, &info);
        if (status != FONT_ENGINE_OK)
            return status;
        if (info.right_bearing < info.left_bearing || info.ascent < 0 || info.descent < 0)
            return FONT_ENGINE_INVALID_FONT;
        out_metrics->advance_x = (double)info.advance * scale;
        out_metrics->side_bearing_left = (double)info.left_bearing * scale;
        out_metrics->side_bearing_right = (double)(info.advance - info.right_bearing) * scale;
        out_metrics->bounds_left = (double)info.left_bearing * scale;
        out_metrics->bounds_top = (double)info.ascent * scale;
        out_metrics->bounds_right = (double)info.right_bearing * scale;
        out_metrics->bounds_bottom = -(double)info.descent * scale;
        out_metrics->flags |= FONT_ENGINE_GLYPH_METRICS_HORIZONTAL |
                              FONT_ENGINE_GLYPH_METRICS_BOUNDS |
                              FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS;
        return FONT_ENGINE_OK;
    }
    case FONT_ENGINE_SOURCE_AMIGA_ANIM:
        if (glyph_id >= font->amiga_anim_info.frame_count)
            return FONT_ENGINE_NOT_FOUND;
        if (font->amiga_anim_info.width > 0x7fffffffu || font->amiga_anim_info.height > 0x7fffffffu)
            return FONT_ENGINE_INVALID_FONT;
        return store_bitmap_metrics(
            (int32_t)font->amiga_anim_info.width, (int32_t)font->amiga_anim_info.height, 0,
            (int32_t)font->amiga_anim_info.height, (int32_t)font->amiga_anim_info.width, scale, out_metrics);
    case FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT: {
        FontEngineMacBitmapSfntView view;
        FontEngineMacBitmapGlyph glyph;
        status = font_engine_mac_bitmap_sfnt_open(font->source_bytes, font->source_byte_count, &view);
        if (status == FONT_ENGINE_OK)
            status = font_engine_mac_bitmap_sfnt_view_glyph(&view, glyph_id, font->em_size, &glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        if (glyph.ppem == 0u || glyph.width > 0x7fffffffu || glyph.height > 0x7fffffffu ||
            glyph.advance > 0x7fffffffu)
            return FONT_ENGINE_INVALID_FONT;
        scale = font->em_size / (double)glyph.ppem;
        if (!(scale > 0.0) || scale > 1000000.0)
            return FONT_ENGINE_INVALID_FONT;
        return store_bitmap_metrics((int32_t)glyph.width, (int32_t)glyph.height, glyph.bearing_x,
                                    glyph.bearing_y, (int32_t)glyph.advance, scale, out_metrics);
    }
    default:
        return FONT_ENGINE_UNSUPPORTED;
    }
}

#undef FE_READ_BITMAP_METRICS
