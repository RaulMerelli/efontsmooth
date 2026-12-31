#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

static int sfn_utf8_name(const unsigned char *source, uint32_t length, uint16_t *destination,
                         uint16_t *out_length)
{
    uint32_t position = 0u, output = 0u;
    if (source == 0 || length == 0)
        return 0;
    while (position < length) {
        unsigned char first = source[position++];
        uint32_t codepoint, continuation, minimum;
        if (first < 0x80u) {
            codepoint = first;
            continuation = 0u;
            minimum = 0u;
        } else if ((first & 0xe0u) == 0xc0u) {
            codepoint = first & 0x1fu;
            continuation = 1u;
            minimum = 0x80u;
        } else if ((first & 0xf0u) == 0xe0u) {
            codepoint = first & 0x0fu;
            continuation = 2u;
            minimum = 0x800u;
        } else if ((first & 0xf8u) == 0xf0u) {
            codepoint = first & 7u;
            continuation = 3u;
            minimum = 0x10000u;
        } else {
            return 0;
        }
        if (continuation > length - position)
            return 0;
        while (continuation-- != 0u) {
            unsigned char next = source[position++];
            if ((next & 0xc0u) != 0x80u)
                return 0;
            codepoint = (codepoint << 6) | (next & 0x3fu);
        }
        if (codepoint < minimum || codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
            return 0;
        if (codepoint <= 0xffffu) {
            if (output >= FONT_ENGINE_READER_NAME_CAPACITY)
                return 0;
            destination[output++] = (uint16_t)codepoint;
        } else {
            if (output > FONT_ENGINE_READER_NAME_CAPACITY - 2u)
                return 0;
            codepoint -= 0x10000u;
            destination[output++] = (uint16_t)(0xd800u + (codepoint >> 10));
            destination[output++] = (uint16_t)(0xdc00u + (codepoint & 0x3ffu));
        }
    }
    *out_length = (uint16_t)output;
    return output != 0u;
}

static int sfn_style_is(const unsigned char *style, uint32_t length, const char *word)
{
    uint32_t index;
    size_t word_length = strlen(word);
    if (length != word_length)
        return 0;
    for (index = 0u; index < length; ++index) {
        unsigned char value = style[index];
        if (value >= 'A' && value <= 'Z')
            value = (unsigned char)(value + ('a' - 'A'));
        if (value != (unsigned char)word[index])
            return 0;
    }
    return 1;
}

static FontEngineStatus sfn_face_info(const FontEngineReaderAbi *reader, const unsigned char *bytes,
                                         uint32_t byte_count, uint32_t face_index,
                                         FontEngineCachedFace *face)
{
    FontEngineSfnView *view = 0;
    FontEngineSfnInfo info;
    const unsigned char *family, *style;
    uint32_t family_length, style_length, flags;
    FontEngineStatus status;
    status = reader->specialized.sfn.open(bytes, byte_count, face_index, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.sfn.info(view, &info);
    if (status != FONT_ENGINE_OK) {
        reader->specialized.sfn.close(view);
        return status;
    }
    family = info.family_name_length != 0u ? info.family_name : info.unique_name;
    family_length = info.family_name_length != 0u ? info.family_name_length : info.unique_name_length;
    style = info.subfamily_name;
    style_length = info.subfamily_name_length;
    if (!sfn_utf8_name(family, family_length, face->family, &face->family_length)) {
        reader->specialized.sfn.close(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (style_length != 0u && !sfn_utf8_name(style, style_length, face->style, &face->style_length)) {
        reader->specialized.sfn.close(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (face->style_length == 0) {
        static const uint16_t regular[] = {'R', 'e', 'g', 'u', 'l', 'a', 'r'};
        memcpy(face->style, regular, sizeof(regular));
        face->style_length = (uint16_t)(sizeof(regular) / sizeof(regular[0]));
    }
    memcpy(face->full_name, face->family, face->family_length * sizeof(uint16_t));
    face->full_name_length = face->family_length;
    if (face->style_length != 0u &&
        (uint32_t)face->full_name_length + 1u + face->style_length <= FONT_ENGINE_READER_NAME_CAPACITY) {
        face->full_name[face->full_name_length++] = ' ';
        memcpy(face->full_name + face->full_name_length, face->style, face->style_length * sizeof(uint16_t));
        face->full_name_length = (uint16_t)(face->full_name_length + face->style_length);
    }
    if (info.unique_name_length != 0u)
        (void)sfn_utf8_name(info.unique_name, info.unique_name_length, face->postscript_name,
                            &face->postscript_name_length);
    if (face->postscript_name_length == 0) {
        memcpy(face->postscript_name, face->family, face->family_length * sizeof(uint16_t));
        face->postscript_name_length = face->family_length;
    }
    flags = FONT_ENGINE_FACE_INFO_UNICODE | FONT_ENGINE_FACE_INFO_OUTLINE |
            FONT_ENGINE_FACE_INFO_BITMAP;
    if (info.color_count != 0u)
        flags |= FONT_ENGINE_FACE_INFO_COLOR;
    face->source_kind = FONT_ENGINE_SOURCE_SFN;
    face->info.struct_size = (uint32_t)sizeof(face->info);
    face->info.version = FONT_ENGINE_ABI_VERSION;
    face->info.flags = flags;
    face->info.weight = 400u;
    face->info.width = 1.0;
    face->info.style = sfn_style_is(style, style_length, "italic") ? FONT_ENGINE_STYLE_ITALIC
                                                                   : FONT_ENGINE_STYLE_NORMAL;
    face->info.units_per_em = info.height;
    face->info.glyph_count = info.glyph_count;
    face->info.ascent = info.baseline;
    face->info.descent = (double)info.height - info.baseline;
    face->info.line_gap = 0.0;
    reader->specialized.sfn.close(view);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count, FontEngineCachedFace **out_faces)
{
    uint32_t count, index;
    FontEngineCachedFace *faces;
    FontEngineStatus status;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (bytes == 0 || byte_count < 4u || (memcmp(bytes, "SFN2", 4u) != 0 && memcmp(bytes, "SFNC", 4u) != 0))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->specialized.sfn.collection_count == 0 || reader->specialized.sfn.open == 0 ||
        reader->specialized.sfn.close == 0 || reader->specialized.sfn.info == 0 ||
        reader->specialized.sfn.fragment_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.sfn.collection_count(bytes, byte_count, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    if (count == 0 || count > 1024u)
        return FONT_ENGINE_INVALID_FONT;
    faces = (FontEngineCachedFace *)calloc(count, sizeof(faces[0]));
    if (faces == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < count; ++index) {
        status = sfn_face_info(reader, bytes, byte_count, index, &faces[index]);
        if (status != FONT_ENGINE_OK) {
            free(faces);
            return status;
        }
    }
    *out_count = count;
    *out_faces = faces;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader)
{
    FontEngineStatus status;
    if (font == 0 || reader == 0 || reader->specialized.sfn.open == 0 || reader->specialized.sfn.close == 0 ||
        reader->specialized.sfn.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.sfn.open(font->source_bytes, font->source_byte_count, font->face_index,
                                          &font->sfn_view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&font->sfn_info, 0, sizeof(font->sfn_info));
    font->sfn_info.struct_size = (uint32_t)sizeof(font->sfn_info);
    font->sfn_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.sfn.info(font->sfn_view, &font->sfn_info);
    if (status != FONT_ENGINE_OK || font->sfn_info.glyph_count != font->face_info.glyph_count ||
        font->sfn_info.height == 0)
        return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_supports_character(const FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader,
                                                           uint32_t codepoint, int *out_supported)
{
    uint32_t glyph_index;
    FontEngineStatus status;
    if (font == 0 || reader == 0 || out_supported == 0 || font->sfn_view == 0 ||
        reader->specialized.sfn.find_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.sfn.find_glyph(font->sfn_view, codepoint, &glyph_index);
    if (status == FONT_ENGINE_NOT_FOUND) {
        *out_supported = 0;
        return FONT_ENGINE_OK;
    }
    if (status != FONT_ENGINE_OK)
        return status;
    *out_supported = 1;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_shape(const FontEngineFont *font,
                                              const FontEngineReaderAbi *reader, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              int liga_enabled, int kerning_enabled,
                                              FontEngineGlyphRun *run)
{
    FontEngineGlyph *glyphs, *temporary = 0;
    double scale;
    uint32_t index, output_count = 0u, previous_codepoint = 0u;
    int vertical;
    double flow_sign;
    if (font == 0 || reader == 0 || run == 0 || font->sfn_view == 0 ||
        reader->specialized.sfn.find_glyph == 0 || reader->specialized.sfn.glyph == 0 ||
        font->face_info.units_per_em <= 0.0 || (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_FONT;
    if (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL &&
        direction != FONT_ENGINE_DIRECTION_TTB && direction != FONT_ENGINE_DIRECTION_BTT)
        return FONT_ENGINE_UNSUPPORTED;
    vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    flow_sign = direction == FONT_ENGINE_DIRECTION_BTT ? -1.0 : 1.0;
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    glyphs = run->glyphs;
    if (run->glyph_capacity < text_length) {
        if ((size_t)text_length > ((size_t)-1) / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        temporary = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*glyphs));
        if (temporary == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        glyphs = temporary;
    }
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length;) {
        uint32_t input_index =
            direction == FONT_ENGINE_DIRECTION_RTL || direction == FONT_ENGINE_DIRECTION_BTT
                ? text_length - index - 1u
                : index;
        uint32_t glyph_index = 0u, shaped_codepoint = text[input_index], consumed = 1u;
        FontEngineSfnGlyphInfo info;
        FontEngineStatus status;
        if (liga_enabled != 0 && direction == FONT_ENGINE_DIRECTION_LTR &&
            reader->specialized.sfn.ligature_match != 0) {
            uint32_t ligature_codepoint = 0u;
            FontEngineStatus ligature_status = reader->specialized.sfn.ligature_match(
                font->sfn_view, text + index, text_length - index, &ligature_codepoint, &consumed);
            if (ligature_status == FONT_ENGINE_OK)
                shaped_codepoint = ligature_codepoint;
            else if (ligature_status != FONT_ENGINE_NOT_FOUND) {
                free(temporary);
                return ligature_status;
            } else {
                consumed = 1u;
            }
        }
        status = reader->specialized.sfn.find_glyph(font->sfn_view, shaped_codepoint, &glyph_index);
        if (status == FONT_ENGINE_NOT_FOUND && shaped_codepoint != text[input_index]) {
            shaped_codepoint = text[input_index];
            consumed = 1u;
            status = reader->specialized.sfn.find_glyph(font->sfn_view, shaped_codepoint, &glyph_index);
        }
        if (status == FONT_ENGINE_NOT_FOUND && font->sfn_info.glyph_count != 0u) {
            glyph_index = 0u;
            status = FONT_ENGINE_OK;
        }
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.sfn.glyph(font->sfn_view, glyph_index, &info);
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        if (kerning_enabled != 0 && output_count != 0u && reader->specialized.sfn.kerning != 0 &&
            (direction == FONT_ENGINE_DIRECTION_LTR || vertical != 0)) {
            int32_t adjustment = 0;
            status = reader->specialized.sfn.kerning(font->sfn_view, previous_codepoint, shaped_codepoint,
                                                     vertical != 0 ? 1u : 0u, &adjustment);
            if (status != FONT_ENGINE_OK) {
                free(temporary);
                return status;
            }
            if (vertical != 0) {
                glyphs[output_count - 1u].advance_y += flow_sign * (double)adjustment * scale;
                run->advance_y += flow_sign * (double)adjustment * scale;
            } else {
                glyphs[output_count - 1u].advance_x += (double)adjustment * scale;
                run->advance_x += (double)adjustment * scale;
            }
        }
        glyphs[output_count].glyph_id = glyph_index;
        glyphs[output_count].face_identity = font->face_identity;
        glyphs[output_count].cluster_start = input_index;
        glyphs[output_count].cluster_length = consumed;
        if (vertical != 0) {
            double spacing = (index + consumed < text_length ? font->letter_spacing : 0.0) +
                             (text[input_index] == 0x20u ? font->word_spacing : 0.0);
            if (info.advance_y == 0) {
                free(temporary);
                run->advance_x = 0.0;
                run->advance_y = 0.0;
                return FONT_ENGINE_UNSUPPORTED;
            }
            glyphs[output_count].advance_x = flow_sign * (double)info.advance_x * scale;
            glyphs[output_count].advance_y = flow_sign * ((double)info.advance_y * scale + spacing);
        } else {
            glyphs[output_count].advance_x =
                (double)(info.advance_x != 0u ? info.advance_x : font->sfn_info.width) * scale +
                (index + consumed < text_length ? font->letter_spacing : 0.0) +
                (text[input_index] == 0x20u ? font->word_spacing : 0.0);
            glyphs[output_count].advance_y = 0.0;
        }
        glyphs[output_count].offset_x = -(double)info.overlap * scale;
        glyphs[output_count].offset_y = 0.0;
        run->advance_x += glyphs[output_count].advance_x;
        run->advance_y += glyphs[output_count].advance_y;
        previous_codepoint = shaped_codepoint;
        ++output_count;
        index += consumed;
    }
    if (output_count > run->glyph_capacity) {
        run->glyph_count = output_count;
        run->advance_x = 0.0;
        free(temporary);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (temporary != 0 && output_count != 0u)
        memcpy(run->glyphs, temporary, (size_t)output_count * sizeof(*temporary));
    run->glyph_count = output_count;
    free(temporary);
    return FONT_ENGINE_OK;
}
