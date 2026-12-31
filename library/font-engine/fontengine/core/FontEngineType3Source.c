#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

static int compare_type3_map(const void *left, const void *right)
{
    const FontEngineType3MapEntry *a = (const FontEngineType3MapEntry *)left;
    const FontEngineType3MapEntry *b = (const FontEngineType3MapEntry *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    return 0;
}

static int type3_candidate(const unsigned char *bytes, uint32_t byte_count)
{
    uint32_t index;
    if (bytes == 0 || byte_count < 8u || memcmp(bytes, "%!PS-", 5u) != 0)
        return 0;
    for (index = 0u; index + 9u <= byte_count; ++index) {
        uint32_t position;
        if (bytes[index] != '/' || memcmp(bytes + index + 1u, "FontType", 8u) != 0)
            continue;
        position = index + 9u;
        while (position < byte_count &&
               (bytes[position] == ' ' || bytes[position] == '\t' || bytes[position] == '\r' ||
                bytes[position] == '\n' || bytes[position] == '\f'))
            ++position;
        if (position < byte_count && bytes[position] == '3' &&
            (position + 1u == byte_count || bytes[position + 1u] == ' ' || bytes[position + 1u] == '\t' ||
             bytes[position + 1u] == '\r' || bytes[position + 1u] == '\n' || bytes[position + 1u] == '/' ||
             bytes[position + 1u] == '%'))
            return 1;
    }
    return 0;
}

static int type3_name_to_utf16(const unsigned char *name, uint32_t length, uint16_t *out_name,
                               uint16_t *out_length)
{
    uint32_t index;
    if (name == 0 || length == 0u || length > FONT_ENGINE_READER_NAME_CAPACITY)
        return 0;
    for (index = 0u; index < length; ++index) {
        if (name[index] < 0x20u || name[index] == 0x7fu)
            return 0;
        out_name[index] = name[index];
    }
    *out_length = (uint16_t)length;
    return 1;
}

FontEngineStatus font_engine_type3_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t *out_count,
                                                       FontEngineCachedFace **out_faces)
{
    static const uint16_t regular_style[] = {'R', 'e', 'g', 'u', 'l', 'a', 'r'};
    FontEngineType3View *view = 0;
    FontEngineType3Info info;
    FontEngineCachedFace *face;
    FontEngineStatus status;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (!type3_candidate(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->type3.open == 0 || reader->type3.close == 0 || reader->type3.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->type3.open(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type3.info(view, &info);
    reader->type3.close(view);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.glyph_count == 0u || !(info.units_per_em > 0.0) || info.name_length == 0u ||
        info.name_length > sizeof(info.name))
        return FONT_ENGINE_INVALID_FONT;
    face = (FontEngineCachedFace *)calloc(1u, sizeof(*face));
    if (face == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (!type3_name_to_utf16(info.name, info.name_length, face->family, &face->family_length)) {
        free(face);
        return FONT_ENGINE_UNSUPPORTED;
    }
    memcpy(face->style, regular_style, sizeof(regular_style));
    face->style_length = (uint16_t)(sizeof(regular_style) / sizeof(regular_style[0]));
    memcpy(face->full_name, face->family, face->family_length * sizeof(uint16_t));
    face->full_name_length = face->family_length;
    memcpy(face->postscript_name, face->family, face->family_length * sizeof(uint16_t));
    face->postscript_name_length = face->family_length;
    face->source_kind = FONT_ENGINE_SOURCE_TYPE3;
    face->info.struct_size = (uint32_t)sizeof(face->info);
    face->info.version = FONT_ENGINE_ABI_VERSION;
    face->info.flags = FONT_ENGINE_FACE_INFO_OUTLINE | FONT_ENGINE_FACE_INFO_UNICODE;
    if (info.has_color) face->info.flags |= FONT_ENGINE_FACE_INFO_COLOR;
    face->info.weight = 400u;
    face->info.width = 1.0;
    face->info.style = FONT_ENGINE_STYLE_NORMAL;
    face->info.units_per_em = info.units_per_em;
    face->info.glyph_count = info.glyph_count;
    face->info.ascent = info.ascent;
    face->info.descent = info.descent;
    *out_count = 1u;
    *out_faces = face;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type3_open_resolved_font(FontEngineFont *font,
                                                             const FontEngineReaderAbi *reader)
{
    if (font == 0 || reader == 0 || reader->type3.open == 0)
        return FONT_ENGINE_UNSUPPORTED;
    return reader->type3.open(font->source_bytes, font->source_byte_count, &font->type3_view);
}

FontEngineStatus font_engine_type3_prepare_map(FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader)
{
    FontEngineType3Info info;
    FontEngineType3GlyphInfo glyph;
    FontEngineStatus status;
    uint32_t index;
    if (font == 0 || font->type3_view == 0 || reader == 0 || reader->type3.info == 0 ||
        reader->type3.glyph == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type3.info(font->type3_view, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.glyph_count == 0u || info.glyph_count > 65536u)
        return FONT_ENGINE_INVALID_FONT;
    font->type3_map =
        (FontEngineType3MapEntry *)malloc((size_t)info.glyph_count * sizeof(*font->type3_map));
    if (font->type3_map == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < info.glyph_count; ++index) {
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->type3.glyph(font->type3_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        if (glyph.name_length == 7u && memcmp(glyph.name, ".notdef", 7u) == 0) {
            font->type3_notdef_index = index;
            font->type3_notdef_advance = glyph.advance;
            font->type3_notdef_advance_y = glyph.advance_y;
            font->type3_notdef_secondary_advance_x = glyph.secondary_advance_x;
            font->type3_notdef_secondary_advance_y = glyph.secondary_advance_y;
            font->type3_notdef_secondary_origin_x = glyph.secondary_origin_x;
            font->type3_notdef_secondary_origin_y = glyph.secondary_origin_y;
        }
        if (glyph.codepoint == 0u || glyph.codepoint > 0x10ffffu ||
            (glyph.codepoint >= 0xd800u && glyph.codepoint <= 0xdfffu))
            continue;
        font->type3_map[font->type3_map_count].codepoint = glyph.codepoint;
        font->type3_map[font->type3_map_count].glyph_index = index;
        font->type3_map[font->type3_map_count].advance = glyph.advance;
        font->type3_map[font->type3_map_count].advance_y = glyph.advance_y;
        font->type3_map[font->type3_map_count].secondary_advance_x = glyph.secondary_advance_x;
        font->type3_map[font->type3_map_count].secondary_advance_y = glyph.secondary_advance_y;
        font->type3_map[font->type3_map_count].secondary_origin_x = glyph.secondary_origin_x;
        font->type3_map[font->type3_map_count].secondary_origin_y = glyph.secondary_origin_y;
        ++font->type3_map_count;
    }
    qsort(font->type3_map, font->type3_map_count, sizeof(*font->type3_map), compare_type3_map);
    for (index = 1u; index < font->type3_map_count; ++index) {
        if (font->type3_map[index - 1u].codepoint == font->type3_map[index].codepoint)
            return FONT_ENGINE_INVALID_FONT;
    }
    return FONT_ENGINE_OK;
}
