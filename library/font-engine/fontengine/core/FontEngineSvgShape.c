#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineShapeArabic.h"
#include "fontengine/core/FontEngineGrapheme.h"
#include "fontengine/abi/FontEngineSvgKerningAbi.h"
#include "fontengine/abi/FontEngineSvgMetricsAbi.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

static uint32_t encode_scalar(uint32_t codepoint, unsigned char *output)
{
    if (codepoint <= 0x7fu) {
        output[0] = (unsigned char)codepoint;
        return 1u;
    }
    if (codepoint <= 0x7ffu) {
        output[0] = (unsigned char)(0xc0u | (codepoint >> 6));
        output[1] = (unsigned char)(0x80u | (codepoint & 0x3fu));
        return 2u;
    }
    if (codepoint <= 0xffffu) {
        output[0] = (unsigned char)(0xe0u | (codepoint >> 12));
        output[1] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
        output[2] = (unsigned char)(0x80u | (codepoint & 0x3fu));
        return 3u;
    }
    output[0] = (unsigned char)(0xf0u | (codepoint >> 18));
    output[1] = (unsigned char)(0x80u | ((codepoint >> 12) & 0x3fu));
    output[2] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
    output[3] = (unsigned char)(0x80u | (codepoint & 0x3fu));
    return 4u;
}

FontEngineStatus font_engine_svg_supports_character(const FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader,
                                                           uint32_t codepoint, int *out_supported)
{
    unsigned char encoded[4];
    uint32_t glyph_index;
    FontEngineStatus status;

    if (font == 0 || font->svg_font_view == 0 || reader == 0 ||
        reader->specialized.svg_font.find_glyph == 0 || out_supported == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_supported = 0;
    status = reader->specialized.svg_font.find_glyph(font->svg_font_view, encoded,
                                                     encode_scalar(codepoint, encoded), &glyph_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status == FONT_ENGINE_OK)
        *out_supported = 1;
    return status;
}

FontEngineStatus font_engine_svg_shape(const FontEngineFont *font,
                                              const FontEngineReaderAbi *reader, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              int kerning_enabled, int vertical_kerning_enabled, int ligatures_enabled,
                                              const char *language, uint32_t language_length,
                                              FontEngineGlyphRun *run)
{
    FontEngineSvgFontInfo font_info;
    FontEngineSvgGlyphInfo glyph_info;
    FontEngineGlyph *glyphs;
    uint32_t *byte_offsets, *boundaries = 0, boundary_count = 0u, boundary_index = 0u;
    unsigned char *encoded_text;
    double scale;
    uint32_t index, glyph_count, encoded_length;
    FontEngineStatus status;
    const FontEngineSvgMetricsAbi *metrics;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;

    if (font == 0 || font->svg_font_view == 0 || reader == 0 || run == 0 ||
        reader->specialized.svg_font.info == 0 || reader->specialized.svg_font.find_glyph == 0 ||
        reader->specialized.svg_font.glyph == 0 || (run->glyphs == 0 && run->glyph_capacity != 0u) ||
        font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_UNSUPPORTED;
    metrics = font_engine_svg_metrics_get_abi(FONT_ENGINE_SVG_METRICS_ABI_VERSION);
    if (metrics == 0)
        return FONT_ENGINE_UNSUPPORTED;
    run->glyph_count = 0u;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    memset(&font_info, 0, sizeof(font_info));
    font_info.struct_size = (uint32_t)sizeof(font_info);
    font_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.svg_font.info(font->svg_font_view, &font_info);
    if (status != FONT_ENGINE_OK)
        return status;
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (text_length == 0u)
        return FONT_ENGINE_OK;
    if (text_length > 0x3fffffffu || (size_t)text_length > ((size_t)-1) / sizeof(*glyphs) ||
        ((size_t)text_length + 1u) > ((size_t)-1) / sizeof(*byte_offsets))
        return FONT_ENGINE_OUT_OF_MEMORY;
    encoded_text = (unsigned char *)malloc((size_t)text_length * 4u);
    byte_offsets = (uint32_t *)malloc(((size_t)text_length + 1u) * sizeof(*byte_offsets));
    glyphs = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*glyphs));
    if (encoded_text == 0 || byte_offsets == 0 || glyphs == 0) {
        free(encoded_text);
        free(byte_offsets);
        free(glyphs);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    if (!ligatures_enabled && font->svg_max_unicode_scalars > 1u) {
        boundaries = (uint32_t *)malloc(((size_t)text_length + 1u) * sizeof(*boundaries));
        if (boundaries == 0) {
            free(encoded_text);
            free(byte_offsets);
            free(glyphs);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        status = font_engine_grapheme_boundaries(text, text_length, boundaries, text_length + 1u, &boundary_count);
        if (status != FONT_ENGINE_OK) {
            free(boundaries);
            free(encoded_text);
            free(byte_offsets);
            free(glyphs);
            return status;
        }
    }
    encoded_length = 0u;
    byte_offsets[0] = 0u;
    for (index = 0u; index < text_length; ++index) {
        encoded_length += encode_scalar(text[index], encoded_text + encoded_length);
        byte_offsets[index + 1u] = encoded_length;
    }
    glyph_count = 0u;
    index = 0u;
    while (index < text_length) {
        uint32_t span = text_length - index;
        uint32_t glyph_index = 0u, selected_index = 0xffffffffu, selected_span = 0u;
        uint32_t glyph_id = 0u, spaces = 0u, scalar_index;
        double advance = font_info.missing_advance;
        if (span > font->svg_max_unicode_scalars)
            span = font->svg_max_unicode_scalars;
        if (boundaries != 0) {
            while (boundary_index + 1u < boundary_count && boundaries[boundary_index + 1u] <= index)
                ++boundary_index;
            if (boundary_index + 1u < boundary_count && span > boundaries[boundary_index + 1u] - index)
                span = boundaries[boundary_index + 1u] - index;
        }
        while (span > 0u) {
            uint32_t start_byte = byte_offsets[index];
            uint32_t end_byte = byte_offsets[index + span];
            status = metrics->find_oriented(font->svg_font_view, encoded_text + start_byte,
                                            end_byte - start_byte, vertical, language, language_length,
                                            font_engine_arabic_form(text, text_length, index),
                                            &glyph_index);
            if (status == FONT_ENGINE_OK && glyph_index < selected_index) {
                selected_index = glyph_index;
                selected_span = span;
            } else if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND) {
                free(boundaries);
                free(encoded_text);
                free(byte_offsets);
                free(glyphs);
                return status;
            }
            --span;
        }
        span = selected_span;
        if (span != 0u) {
            memset(&glyph_info, 0, sizeof(glyph_info));
            glyph_info.struct_size = (uint32_t)sizeof(glyph_info);
            glyph_info.version = FONT_ENGINE_READER_ABI_VERSION;
            glyph_index = selected_index;
            status = reader->specialized.svg_font.glyph(font->svg_font_view, glyph_index, &glyph_info);
            if (status != FONT_ENGINE_OK) {
                free(boundaries);
                free(encoded_text);
                free(byte_offsets);
                free(glyphs);
                return status;
            }
            glyph_id = glyph_index + 1u;
            advance = glyph_info.advance;
        } else {
            span = 1u;
        }
        if (!(advance <= DBL_MAX && advance >= -DBL_MAX)) {
            free(boundaries);
            free(encoded_text);
            free(byte_offsets);
            free(glyphs);
            return FONT_ENGINE_INVALID_FONT;
        }
        for (scalar_index = index; scalar_index < index + span; ++scalar_index)
            if (text[scalar_index] == 0x20u)
                ++spaces;
        glyphs[glyph_count].glyph_id = glyph_id;
        glyphs[glyph_count].face_identity = font->face_identity;
        glyphs[glyph_count].cluster_start = index;
        glyphs[glyph_count].cluster_length = span;
        glyphs[glyph_count].advance_x = advance * scale + font->word_spacing * spaces;
        glyphs[glyph_count].advance_y = 0.0;
        glyphs[glyph_count].offset_x = 0.0;
        glyphs[glyph_count].offset_y = 0.0;
        ++glyph_count;
        index += span;
    }
    if (direction == FONT_ENGINE_DIRECTION_RTL || direction == FONT_ENGINE_DIRECTION_BTT) {
        for (index = 0u; index < glyph_count / 2u; ++index) {
            FontEngineGlyph temporary = glyphs[index];
            glyphs[index] = glyphs[glyph_count - index - 1u];
            glyphs[glyph_count - index - 1u] = temporary;
        }
    }
    for (index = 0u; index < glyph_count; ++index) {
        double hx, hy, advance, vx, vy;
        uint32_t glyph_index = glyphs[index].glyph_id ? glyphs[index].glyph_id - 1u : 0xffffffffu;
        if (metrics->metrics(font->svg_font_view, glyph_index, &hx, &hy, &advance, &vx, &vy) !=
            FONT_ENGINE_OK) {
            free(boundaries);
            free(encoded_text);
            free(byte_offsets);
            free(glyphs);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (vertical) {
            double sign = direction == FONT_ENGINE_DIRECTION_TTB ? -1.0 : 1.0;
            double spacing = (index + 1u < glyph_count ? font->letter_spacing : 0.0);
            uint32_t start = glyphs[index].cluster_start, end = start + glyphs[index].cluster_length, j;
            for (j = start; j < end; ++j)
                if (text[j] == 0x20u)
                    spacing += font->word_spacing;
            glyphs[index].advance_x = 0.0;
            glyphs[index].advance_y = sign * (advance * scale + spacing);
            glyphs[index].offset_x = -(vx - hx) * scale;
            glyphs[index].offset_y = -(vy - hy) * scale;
        }
        if ((vertical ? vertical_kerning_enabled : kerning_enabled) && index + 1u < glyph_count &&
            glyphs[index].glyph_id && glyphs[index + 1u].glyph_id) {
            const FontEngineSvgKerningAbi *kerning =
                font_engine_svg_kerning_get_abi(FONT_ENGINE_SVG_KERNING_ABI_VERSION);
            double adjustment = 0.0;
            if (kerning == 0 || kerning->pair(font->svg_font_view, glyphs[index].glyph_id - 1u,
                                              glyphs[index + 1u].glyph_id - 1u, vertical,
                                              &adjustment) != FONT_ENGINE_OK) {
                free(boundaries);
                free(encoded_text);
                free(byte_offsets);
                free(glyphs);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (vertical)
                glyphs[index].advance_y -=
                    (direction == FONT_ENGINE_DIRECTION_TTB ? -1.0 : 1.0) * adjustment * scale;
            else
                glyphs[index].advance_x -= adjustment * scale;
        }
        if (!vertical && index + 1u < glyph_count)
            glyphs[index].advance_x += font->letter_spacing;
        run->advance_x += glyphs[index].advance_x;
        run->advance_y += glyphs[index].advance_y;
    }
    run->glyph_count = glyph_count;
    if (glyph_count > run->glyph_capacity) {
        free(boundaries);
        free(encoded_text);
        free(byte_offsets);
        free(glyphs);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (glyph_count != 0u)
        memcpy(run->glyphs, glyphs, (size_t)glyph_count * sizeof(*glyphs));
    free(boundaries);
    free(encoded_text);
    free(byte_offsets);
    free(glyphs);
    return FONT_ENGINE_OK;
}
