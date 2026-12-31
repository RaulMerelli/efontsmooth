#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

static FontEngineGlyph *shape_storage(FontEngineGlyphRun *run, uint32_t count,
                                         FontEngineGlyph **temporary)
{
    *temporary = 0;
    if (count <= run->glyph_capacity)
        return run->glyphs;
    if ((size_t)count > ((size_t)-1) / sizeof(*run->glyphs))
        return 0;
    *temporary = (FontEngineGlyph *)malloc((size_t)count * sizeof(*run->glyphs));
    return *temporary;
}

static FontEngineStatus finish_shape(FontEngineGlyphRun *run, FontEngineGlyph *temporary,
                                        uint32_t count)
{
    free(temporary);
    if (count > run->glyph_capacity) {
        run->glyph_count = count;
        run->advance_x = 0.0;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    run->glyph_count = count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus shape_bdf(const FontEngineFont *font, const uint32_t *text,
                                     uint32_t text_length, FontEngineTextDirection direction,
                                     FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    if (font->bdf_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->bdf_glyph_at == 0 || reader->bdf_find_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index =
            direction == FONT_ENGINE_DIRECTION_RTL || direction == FONT_ENGINE_DIRECTION_BTT
                ? text_length - index - 1u
                : index;
        uint32_t required = 0u, glyph_id;
        FontEngineBdfGlyphInfo info;
        FontEngineStatus status;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->bdf_find_glyph(font->bdf_view, text[input_index], &glyph_id);
        if (status == FONT_ENGINE_OK)
            status = reader->bdf_glyph_at(font->bdf_view, glyph_id, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        if (!vertical && info.metrics_set == 1u) {
            free(temporary);
            run->advance_x = run->advance_y = 0.0;
            return FONT_ENGINE_UNSUPPORTED;
        }
        /* Core glyph zero is reserved for a missing glyph. */
        glyphs[index].glyph_id = glyph_id + 1u;
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        if (vertical) {
            double sign = direction == FONT_ENGINE_DIRECTION_TTB ? 1.0 : -1.0;
            double spacing = (index + 1u < text_length ? font->letter_spacing : 0.0) +
                             (text[input_index] == 0x20u ? font->word_spacing : 0.0);
            if (info.metrics_set == 0u) {
                free(temporary);
                run->advance_x = run->advance_y = 0.0;
                return FONT_ENGINE_UNSUPPORTED;
            }
            glyphs[index].advance_x = sign * (double)info.vertical_advance_x * scale;
            glyphs[index].advance_y = sign * ((double)info.vertical_advance_y * scale - spacing);
            glyphs[index].offset_x = -(double)info.vertical_origin_x * scale;
            glyphs[index].offset_y = -(double)info.vertical_origin_y * scale;
        } else {
            glyphs[index].advance_x = (double)info.advance * scale +
                                      (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                      (text[input_index] == 0x20u ? font->word_spacing : 0.0);
            glyphs[index].advance_y = (double)info.advance_y * scale;
            glyphs[index].offset_x = glyphs[index].offset_y = 0.0;
        }
        run->advance_x += glyphs[index].advance_x;
        run->advance_y += glyphs[index].advance_y;
    }
    return finish_shape(run, temporary, text_length);
}

static FontEngineStatus shape_os2_fnt(const FontEngineFont *font, const uint32_t *text,
                                         uint32_t text_length, FontEngineTextDirection direction,
                                         FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->os2_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if ((font->os2_info.definition_flags & 1u) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->os2_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        uint32_t codepoint = text[input_index], required = 0u;
        FontEngineOs2GlyphInfo info;
        FontEngineStatus status;
        if (codepoint < font->os2_info.first_character || codepoint > font->os2_info.last_character) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return FONT_ENGINE_NOT_FOUND;
        }
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->os2_glyph(font->os2_view, codepoint - font->os2_info.first_character, &info, 0, 0u,
                                   &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyphs[index].glyph_id = codepoint;
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (double)info.advance * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (codepoint == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    return finish_shape(run, temporary, text_length);
}

static FontEngineStatus shape_dwf(const FontEngineFont *font, const uint32_t *text,
                                     uint32_t text_length, FontEngineTextDirection direction,
                                     FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->dwf_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->dwf_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        uint32_t glyph_index, low = 0u, high = font->dwf_info.glyph_count, required = 0u;
        FontEngineDwfGlyphInfo info;
        FontEngineStatus status = FONT_ENGINE_NOT_FOUND;
        while (low < high) {
            glyph_index = low + (high - low) / 2u;
            memset(&info, 0, sizeof(info));
            info.struct_size = (uint32_t)sizeof(info);
            info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->dwf_glyph(font->dwf_view, glyph_index, &info, 0, 0u, &required);
            if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
                status = FONT_ENGINE_OK;
            if (status != FONT_ENGINE_OK)
                break;
            if (info.codepoint < text[input_index])
                low = glyph_index + 1u;
            else
                high = glyph_index;
        }
        if (status == FONT_ENGINE_OK && low < font->dwf_info.glyph_count) {
            glyph_index = low;
            memset(&info, 0, sizeof(info));
            info.struct_size = (uint32_t)sizeof(info);
            info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->dwf_glyph(font->dwf_view, glyph_index, &info, 0, 0u, &required);
            if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
                status = FONT_ENGINE_OK;
            if (status == FONT_ENGINE_OK && info.codepoint != text[input_index])
                status = FONT_ENGINE_NOT_FOUND;
        }
        if (status != FONT_ENGINE_OK || low >= font->dwf_info.glyph_count) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status == FONT_ENGINE_OK ? FONT_ENGINE_NOT_FOUND : status;
        }
        glyphs[index].glyph_id = text[input_index];
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (double)info.advance * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    return finish_shape(run, temporary, text_length);
}

static FontEngineStatus shape_fzx(const FontEngineFont *font, const uint32_t *text,
                                     uint32_t text_length, FontEngineTextDirection direction,
                                     FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->fzx_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->fzx_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        uint32_t required = 0u;
        FontEngineFzxGlyphInfo info;
        FontEngineStatus status;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->fzx_glyph(font->fzx_view, text[input_index], &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyphs[index].glyph_id = text[input_index];
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (double)info.advance * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        /* FZX moves the pen left before drawing and then advances from there. */
        glyphs[index].offset_x = (double)info.bearing_x * scale;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    return finish_shape(run, temporary, text_length);
}

static FontEngineStatus shape_pk(const FontEngineFont *font, const uint32_t *text, uint32_t text_length,
                                    FontEngineTextDirection direction, FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->pk_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->pk_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        uint32_t required = 0u;
        FontEnginePkGlyphInfo info;
        FontEngineStatus status;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->pk_glyph(font->pk_view, text[input_index], &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyphs[index].glyph_id = text[input_index];
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (double)info.advance * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    return finish_shape(run, temporary, text_length);
}

static FontEngineStatus shape_pcf(const FontEngineFont *font, const uint32_t *text,
                                     uint32_t text_length, FontEngineTextDirection direction,
                                     FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->pcf_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->pcf_find_glyph == 0 || reader->pcf_glyph_at == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        uint32_t required = 0u, glyph_id;
        FontEnginePcfGlyphInfo info;
        FontEngineStatus status;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->pcf_find_glyph(font->pcf_view, text[input_index], &glyph_id);
        if (status == FONT_ENGINE_OK)
            status = reader->pcf_glyph_at(font->pcf_view, glyph_id - 1u, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyphs[index].glyph_id = glyph_id;
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (double)info.advance * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    return finish_shape(run, temporary, text_length);
}

static FontEngineStatus shape_vfont(const FontEngineFont *font, const uint32_t *text,
                                       uint32_t text_length, FontEngineTextDirection direction,
                                       FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->vfont_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->vfont_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        uint32_t required = 0u;
        FontEngineVfontGlyphInfo info;
        FontEngineStatus status;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->vfont_glyph(font->vfont_view, text[input_index], &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyphs[index].glyph_id = text[input_index];
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (double)info.advance * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    return finish_shape(run, temporary, text_length);
}

FontEngineStatus font_engine_shape_bitmap_extended(const FontEngineFont *font, const uint32_t *text,
                                                          uint32_t text_length,
                                                          FontEngineTextDirection direction,
                                                          int kerning_enabled, FontEngineGlyphRun *run)
{
    if (font->source_kind == FONT_ENGINE_SOURCE_PSF)
        return font_engine_shape_psf(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT)
        return font_engine_shape_mac_nfnt(font, text, text_length, direction, kerning_enabled, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_BDF)
        return shape_bdf(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT)
        return font_engine_shape_windows_fnt(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_PCF)
        return shape_pcf(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_OS2_FNT)
        return shape_os2_fnt(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_DWF)
        return shape_dwf(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_FZX)
        return shape_fzx(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_PK)
        return shape_pk(font, text, text_length, direction, run);
    if (font->source_kind == FONT_ENGINE_SOURCE_VFONT)
        return shape_vfont(font, text, text_length, direction, run);
    return FONT_ENGINE_UNSUPPORTED;
}
