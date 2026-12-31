#include "fontengine/core/FontEngineInternal.h"

#include <string.h>

FontEngineStatus font_engine_open_cached_bitmap_view(FontEngineFont *font)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineStatus status;

    if (font == 0 || reader == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (font->source_kind == FONT_ENGINE_SOURCE_SUN_NEWS) {
        if (reader->open_sun_news == 0 || reader->close_sun_news == 0 || reader->sun_news_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->open_sun_news(font->source_bytes, font->source_byte_count, &font->sun_news_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->sun_news_info, 0, sizeof(font->sun_news_info));
        font->sun_news_info.struct_size = (uint32_t)sizeof(font->sun_news_info);
        font->sun_news_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->sun_news_info(font->sun_news_view, &font->sun_news_info);
        if (status != FONT_ENGINE_OK || font->sun_news_info.glyph_count != font->face_info.glyph_count) {
            reader->close_sun_news(font->sun_news_view);
            font->sun_news_view = 0;
            return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
        }
        return FONT_ENGINE_OK;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_PSF) {
        if (reader->open_psf == 0 || reader->close_psf == 0 || reader->psf_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->open_psf(font->source_bytes, font->source_byte_count, &font->psf_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->psf_info, 0, sizeof(font->psf_info));
        font->psf_info.struct_size = (uint32_t)sizeof(font->psf_info);
        font->psf_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->psf_info(font->psf_view, &font->psf_info);
        if (status != FONT_ENGINE_OK) {
            reader->close_psf(font->psf_view);
            font->psf_view = 0;
        }
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT) {
        if (reader->mac.open_nfnt == 0 || reader->mac.close_nfnt == 0 || reader->mac.nfnt_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        if (font->mac_nfnt_color_table_bytes != 0 && reader->mac.open_nfnt_with_color_table != 0)
            status = reader->mac.open_nfnt_with_color_table(
                font->source_bytes, font->source_byte_count, font->mac_nfnt_color_table_bytes,
                font->mac_nfnt_color_table_byte_count, &font->mac_nfnt_view);
        else
            status = reader->mac.open_nfnt(font->source_bytes, font->source_byte_count, &font->mac_nfnt_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->mac_nfnt_info, 0, sizeof(font->mac_nfnt_info));
        font->mac_nfnt_info.struct_size = (uint32_t)sizeof(font->mac_nfnt_info);
        font->mac_nfnt_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.nfnt_info(font->mac_nfnt_view, &font->mac_nfnt_info);
        if (status != FONT_ENGINE_OK || font->mac_nfnt_info.glyph_count != font->face_info.glyph_count) {
            reader->mac.close_nfnt(font->mac_nfnt_view);
            font->mac_nfnt_view = 0;
            return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
        }
        if ((font->face_info.flags & FONT_ENGINE_FACE_INFO_COLOR) == 0u)
            font->mac_nfnt_info.has_color_table = 0u;
        if (reader->mac.nfnt_color_table != 0) {
            status = reader->mac.nfnt_color_table(font->mac_nfnt_view, font->mac_nfnt_color_rgba, 256u,
                                                   font->mac_nfnt_color_present, 32u,
                                                   &font->mac_nfnt_color_count);
            if (status != FONT_ENGINE_OK) {
                reader->mac.close_nfnt(font->mac_nfnt_view);
                font->mac_nfnt_view = 0;
                return status;
            }
        }
        return FONT_ENGINE_OK;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_PCF) {
        if (reader->open_pcf == 0 || reader->close_pcf == 0 || reader->pcf_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->open_pcf(font->source_bytes, font->source_byte_count, &font->pcf_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->pcf_info, 0, sizeof(font->pcf_info));
        font->pcf_info.struct_size = (uint32_t)sizeof(font->pcf_info);
        font->pcf_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->pcf_info(font->pcf_view, &font->pcf_info);
        if (status != FONT_ENGINE_OK) {
            reader->close_pcf(font->pcf_view);
            font->pcf_view = 0;
        }
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_VFONT) {
        if (reader->open_vfont == 0 || reader->close_vfont == 0 || reader->vfont_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->open_vfont(font->source_bytes, font->source_byte_count, &font->vfont_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->vfont_info, 0, sizeof(font->vfont_info));
        font->vfont_info.struct_size = (uint32_t)sizeof(font->vfont_info);
        font->vfont_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->vfont_info(font->vfont_view, &font->vfont_info);
        if (status != FONT_ENGINE_OK) {
            reader->close_vfont(font->vfont_view);
            font->vfont_view = 0;
        }
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_FZX) {
        if (reader->open_fzx == 0 || reader->close_fzx == 0 || reader->fzx_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->open_fzx(font->source_bytes, font->source_byte_count, &font->fzx_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->fzx_info, 0, sizeof(font->fzx_info));
        font->fzx_info.struct_size = (uint32_t)sizeof(font->fzx_info);
        font->fzx_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->fzx_info(font->fzx_view, &font->fzx_info);
        if (status != FONT_ENGINE_OK) {
            reader->close_fzx(font->fzx_view);
            font->fzx_view = 0;
        }
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_PK) {
        if (reader->open_pk == 0 || reader->close_pk == 0 || reader->pk_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->open_pk(font->source_bytes, font->source_byte_count, &font->pk_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->pk_info, 0, sizeof(font->pk_info));
        font->pk_info.struct_size = (uint32_t)sizeof(font->pk_info);
        font->pk_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->pk_info(font->pk_view, &font->pk_info);
        if (status != FONT_ENGINE_OK) {
            reader->close_pk(font->pk_view);
            font->pk_view = 0;
        }
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SNF) {
        if (reader->open_snf == 0 || reader->close_snf == 0 || reader->snf_info == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->open_snf(font->source_bytes, font->source_byte_count, &font->snf_view);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&font->snf_info, 0, sizeof(font->snf_info));
        font->snf_info.struct_size = (uint32_t)sizeof(font->snf_info);
        font->snf_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->snf_info(font->snf_view, &font->snf_info);
        if (status != FONT_ENGINE_OK || font->snf_info.glyph_count != font->face_info.glyph_count) {
            reader->close_snf(font->snf_view);
            font->snf_view = 0;
            return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
        }
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_UNSUPPORTED;
}
