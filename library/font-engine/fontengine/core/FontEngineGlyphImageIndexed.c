#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

#define DEFINE_INDEXED_BITMAP_LOADER(name, view_type, info_type, glyph_type, open_op, close_op, info_op,     \
                                     glyph_op)                                                               \
    static FontEngineStatus name(const FontEngineFont *font, const FontEngineReaderAbi *reader,     \
                                    uint32_t codepoint, int load_samples,                                    \
                                    FontEngineBitmapGlyph *out_glyph)                                     \
    {                                                                                                        \
        view_type *view = 0;                                                                                 \
        info_type font_info;                                                                                 \
        glyph_type glyph_info;                                                                               \
        FontEngineStatus status;                                                                          \
        uint32_t index, required = 0u, found = 0u;                                                           \
        if (reader->open_op == 0 || reader->close_op == 0 || reader->info_op == 0 || reader->glyph_op == 0)  \
            return FONT_ENGINE_UNSUPPORTED;                                                              \
        status = reader->open_op(font->source_bytes, font->source_byte_count, &view);                        \
        if (status != FONT_ENGINE_OK)                                                                    \
            return status;                                                                                   \
        memset(&font_info, 0, sizeof(font_info));                                                            \
        font_info.struct_size = (uint32_t)sizeof(font_info);                                                 \
        font_info.version = FONT_ENGINE_READER_ABI_VERSION;                                              \
        status = reader->info_op(view, &font_info);                                                          \
        if (status != FONT_ENGINE_OK) {                                                                  \
            reader->close_op(view);                                                                          \
            return status;                                                                                   \
        }                                                                                                    \
        for (index = 0u; index < font_info.glyph_count; ++index) {                                           \
            memset(&glyph_info, 0, sizeof(glyph_info));                                                      \
            glyph_info.struct_size = (uint32_t)sizeof(glyph_info);                                           \
            glyph_info.version = FONT_ENGINE_READER_ABI_VERSION;                                         \
            status = reader->glyph_op(view, index, &glyph_info, 0, 0u, &required);                           \
            if (status == FONT_ENGINE_BUFFER_TOO_SMALL)                                                  \
                status = FONT_ENGINE_OK;                                                                 \
            if (status != FONT_ENGINE_OK) {                                                              \
                reader->close_op(view);                                                                      \
                return status;                                                                               \
            }                                                                                                \
            if (glyph_info.codepoint == codepoint) {                                                         \
                found = 1u;                                                                                  \
                break;                                                                                       \
            }                                                                                                \
        }                                                                                                    \
        if (!found) {                                                                                        \
            reader->close_op(view);                                                                          \
            return FONT_ENGINE_NOT_FOUND;                                                                \
        }                                                                                                    \
        if (glyph_info.width < 0 || glyph_info.height < 0 ||                                                 \
            (uint64_t)(uint32_t)glyph_info.width * (uint64_t)(uint32_t)glyph_info.height != required ||      \
            required > 67108864u) {                                                                          \
            reader->close_op(view);                                                                          \
            return FONT_ENGINE_INVALID_FONT;                                                             \
        }                                                                                                    \
        out_glyph->width = glyph_info.width;                                                                 \
        out_glyph->height = glyph_info.height;                                                               \
        out_glyph->bearing_x = glyph_info.bearing_x;                                                         \
        out_glyph->bearing_y = glyph_info.bearing_y;                                                         \
        out_glyph->sample_count = required;                                                                  \
        if (required != 0u && load_samples) {                                                                \
            out_glyph->samples = (unsigned char *)malloc(required);                                          \
            if (out_glyph->samples == 0) {                                                                   \
                reader->close_op(view);                                                                      \
                return FONT_ENGINE_OUT_OF_MEMORY;                                                        \
            }                                                                                                \
            status = reader->glyph_op(view, index, &glyph_info, out_glyph->samples, required, &required);    \
            if (status != FONT_ENGINE_OK) {                                                              \
                free(out_glyph->samples);                                                                    \
                out_glyph->samples = 0;                                                                      \
                reader->close_op(view);                                                                      \
                return status;                                                                               \
            }                                                                                                \
        }                                                                                                    \
        reader->close_op(view);                                                                              \
        return FONT_ENGINE_OK;                                                                           \
    }

static FontEngineStatus load_sun_news(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                         uint32_t codepoint, int load_samples,
                                         FontEngineBitmapGlyph *out_glyph)
{
    FontEngineSunNewsGlyphInfo info;
    FontEngineStatus status;
    uint32_t index, required;
    status = font_engine_sun_news_find_glyph(font, reader, codepoint, &index, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    required = info.required_pixel_count;
    if (info.codepoint != codepoint || info.width < 0 || info.height < 0 ||
        (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required || required > 67108864u)
        return FONT_ENGINE_INVALID_FONT;
    out_glyph->width = info.width;
    out_glyph->height = info.height;
    out_glyph->bearing_x = info.bearing_x;
    out_glyph->bearing_y = info.bearing_y;
    out_glyph->sample_count = required;
    if (required != 0u && load_samples) {
        out_glyph->samples = (unsigned char *)malloc(required);
        if (out_glyph->samples == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        status = reader->sun_news_glyph(font->sun_news_view, index, &info, out_glyph->samples, required,
                                        &required);
        if (status != FONT_ENGINE_OK) {
            free(out_glyph->samples);
            out_glyph->samples = 0;
            return status;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus load_dwf(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                    uint32_t codepoint, int load_samples, FontEngineBitmapGlyph *out_glyph)
{
    FontEngineDwfGlyphInfo info;
    FontEngineStatus status;
    uint32_t low = 0u, high, index, required = 0u;
    if (font->dwf_view == 0 || reader->dwf_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    high = font->dwf_info.glyph_count;
    while (low < high) {
        index = low + (high - low) / 2u;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->dwf_glyph(font->dwf_view, index, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        if (info.codepoint < codepoint)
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
    if (info.codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    if (info.width < 0 || info.height < 0 ||
        (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required || required > 67108864u)
        return FONT_ENGINE_INVALID_FONT;
    out_glyph->width = info.width;
    out_glyph->height = info.height;
    out_glyph->bearing_x = info.bearing_x;
    out_glyph->bearing_y = info.bearing_y;
    out_glyph->sample_count = required;
    if (required != 0u && load_samples) {
        out_glyph->samples = (unsigned char *)malloc(required);
        if (out_glyph->samples == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        status = reader->dwf_glyph(font->dwf_view, low, &info, out_glyph->samples, required, &required);
        if (status != FONT_ENGINE_OK) {
            free(out_glyph->samples);
            out_glyph->samples = 0;
            return status;
        }
    }
    return FONT_ENGINE_OK;
}

#define DEFINE_CACHED_BITMAP_LOADER(name, view_type, glyph_type, view_field, glyph_op)                       \
    static FontEngineStatus name(const FontEngineFont *font, const FontEngineReaderAbi *reader,     \
                                    uint32_t codepoint, int load_samples,                                    \
                                    FontEngineBitmapGlyph *out_glyph)                                     \
    {                                                                                                        \
        glyph_type info;                                                                                     \
        FontEngineStatus status;                                                                          \
        uint32_t required = 0u;                                                                              \
        view_type *view = font->view_field;                                                                  \
        if (view == 0 || reader->glyph_op == 0)                                                              \
            return FONT_ENGINE_INVALID_FONT;                                                             \
        memset(&info, 0, sizeof(info));                                                                      \
        info.struct_size = (uint32_t)sizeof(info);                                                           \
        info.version = FONT_ENGINE_READER_ABI_VERSION;                                                   \
        status = reader->glyph_op(view, codepoint, &info, 0, 0u, &required);                                 \
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)                                    \
            status = FONT_ENGINE_OK;                                                                     \
        if (status != FONT_ENGINE_OK)                                                                    \
            return status;                                                                                   \
        if (info.width < 0 || info.height < 0 ||                                                             \
            (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required ||                  \
            required > 67108864u)                                                                            \
            return FONT_ENGINE_INVALID_FONT;                                                             \
        out_glyph->width = info.width;                                                                       \
        out_glyph->height = info.height;                                                                     \
        out_glyph->bearing_x = info.bearing_x;                                                               \
        out_glyph->bearing_y = info.bearing_y;                                                               \
        out_glyph->sample_count = required;                                                                  \
        if (required == 0u || !load_samples)                                                                 \
            return FONT_ENGINE_OK;                                                                       \
        out_glyph->samples = (unsigned char *)malloc(required);                                              \
        if (out_glyph->samples == 0)                                                                         \
            return FONT_ENGINE_OUT_OF_MEMORY;                                                            \
        status = reader->glyph_op(view, codepoint, &info, out_glyph->samples, required, &required);          \
        if (status != FONT_ENGINE_OK) {                                                                  \
            free(out_glyph->samples);                                                                        \
            out_glyph->samples = 0;                                                                          \
            return status;                                                                                   \
        }                                                                                                    \
        return FONT_ENGINE_OK;                                                                           \
    }

DEFINE_CACHED_BITMAP_LOADER(load_vfont_cached, FontEngineVfontView, FontEngineVfontGlyphInfo,
                            vfont_view, vfont_glyph)
DEFINE_CACHED_BITMAP_LOADER(load_psf_cached, FontEnginePsfView, FontEnginePsfGlyphInfo, psf_view,
                            psf_glyph)
DEFINE_CACHED_BITMAP_LOADER(load_mac_nfnt_cached, FontEngineMacNfntView, FontEngineMacNfntGlyphInfo,
                            mac_nfnt_view, mac.nfnt_glyph)
DEFINE_CACHED_BITMAP_LOADER(load_fzx_cached, FontEngineFzxView, FontEngineFzxGlyphInfo, fzx_view,
                            fzx_glyph)
DEFINE_CACHED_BITMAP_LOADER(load_pcf_cached, FontEnginePcfView, FontEnginePcfGlyphInfo, pcf_view,
                            pcf_glyph_at)
DEFINE_CACHED_BITMAP_LOADER(load_pk_cached, FontEnginePkView, FontEnginePkGlyphInfo, pk_view, pk_glyph)

FontEngineStatus font_engine_load_indexed_bitmap(const FontEngineFont *font,
                                                        const FontEngineReaderAbi *reader,
                                                        uint32_t codepoint, int load_samples,
                                                        FontEngineBitmapGlyph *out_glyph)
{
    memset(out_glyph, 0, sizeof(*out_glyph));
    if (font->source_kind == FONT_ENGINE_SOURCE_SUN_NEWS)
        return load_sun_news(font, reader, codepoint, load_samples, out_glyph);
    if (font->source_kind == FONT_ENGINE_SOURCE_DWF)
        return load_dwf(font, reader, codepoint, load_samples, out_glyph);
    if (font->source_kind == FONT_ENGINE_SOURCE_PCF)
        return codepoint == 0u ? FONT_ENGINE_NOT_FOUND
                               : load_pcf_cached(font, reader, codepoint - 1u, load_samples, out_glyph);
    if (font->source_kind == FONT_ENGINE_SOURCE_PSF)
        return load_psf_cached(font, reader, codepoint, load_samples, out_glyph);
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT) {
        if (codepoint < font->mac_nfnt_info.first_character || codepoint > font->mac_nfnt_info.last_character)
            return FONT_ENGINE_NOT_FOUND;
        return load_mac_nfnt_cached(font, reader, codepoint - font->mac_nfnt_info.first_character,
                                    load_samples, out_glyph);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_VFONT)
        return load_vfont_cached(font, reader, codepoint, load_samples, out_glyph);
    if (font->source_kind == FONT_ENGINE_SOURCE_FZX) {
        FontEngineStatus status = load_fzx_cached(font, reader, codepoint, load_samples, out_glyph);
        /* The shaper already applies the overlap to the pen origin. */
        if (status == FONT_ENGINE_OK)
            out_glyph->bearing_x = 0;
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_PK)
        return load_pk_cached(font, reader, codepoint, load_samples, out_glyph);
    return FONT_ENGINE_UNSUPPORTED;
}
