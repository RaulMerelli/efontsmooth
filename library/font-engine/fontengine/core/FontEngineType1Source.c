#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

/* Type 1 FontInfo supplies names rather than OpenType style classes. */
static void type1_normalize_name(const unsigned char *name, uint32_t length, char *out, size_t capacity)
{
    uint32_t i;
    size_t n = 0u;
    for (i = 0u; i < length && n + 1u < capacity; ++i) {
        unsigned char c = name[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 'a' - 'A');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[n++] = (char)c;
    }
    out[n] = '\0';
}

static uint32_t type1_weight_class(const char *weight)
{
    if (strstr(weight, "extrablack") || strstr(weight, "ultrablack") ||
        strstr(weight, "black") || strstr(weight, "heavy")) return 900u;
    if (strstr(weight, "extrabold") || strstr(weight, "ultrabold")) return 800u;
    if (strstr(weight, "semibold") || strstr(weight, "demibold") || strstr(weight, "demi")) return 600u;
    if (strstr(weight, "bold")) return 700u;
    if (strstr(weight, "extralight") || strstr(weight, "ultralight")) return 200u;
    if (strstr(weight, "thin") || strstr(weight, "hairline")) return 100u;
    if (strstr(weight, "light")) return 300u;
    if (strstr(weight, "medium")) return 500u;
    return 400u;
}

static int compare_type1_map(const void *left, const void *right)
{
    const FontEngineType1MapEntry *a = (const FontEngineType1MapEntry *)left;
    const FontEngineType1MapEntry *b = (const FontEngineType1MapEntry *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    if (a->glyph_index > b->glyph_index)
        return -1;
    if (a->glyph_index < b->glyph_index)
        return 1;
    return 0;
}

static int type1_signature(const unsigned char *bytes, uint32_t byte_count)
{
    if (bytes == 0 || byte_count < 8u)
        return 0;
    if (byte_count >= 10u && bytes[0] == 1u && bytes[1] == 0u &&
        (memcmp(bytes + 2u, "%!PS-", 5u) == 0 ||
         (byte_count >= 14u && memcmp(bytes + 2u, "%!FontType1-", 12u) == 0)))
        return 1;
    return memcmp(bytes, "%!PS-", 5u) == 0 ||
           (byte_count >= 12u && memcmp(bytes, "%!FontType1-", 12u) == 0) ||
           (bytes[0] == 0x80u && bytes[1] == 0x01u);
}

static int type1_name_to_utf16(const unsigned char *name, uint32_t length, uint16_t *out_name,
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

FontEngineStatus font_engine_type1_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t *out_count,
                                                       FontEngineCachedFace **out_faces)
{
    static const uint16_t regular_style[] = {'R', 'e', 'g', 'u', 'l', 'a', 'r'};
    FontEngineType1View *view = 0;
    FontEngineType1Info info;
    FontEngineCachedFace *face;
    FontEngineStatus status;
    const unsigned char *family_name;
    uint32_t family_name_length;
    char weight_name[257], full_name[257];
    const unsigned char *style_name;
    uint32_t style_name_length;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (!type1_signature(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->type1.open == 0 || reader->type1.close == 0 || reader->type1.info == 0 ||
        reader->type1.glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->type1.open(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type1.info(view, &info);
    reader->type1.close(view);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.glyph_count == 0u || !(info.units_per_em > 0.0) || info.name_length == 0u ||
        info.name_length > sizeof(info.name) || info.family_name_length > sizeof(info.family_name) ||
        info.full_name_length > sizeof(info.full_name) || info.weight_name_length > sizeof(info.weight_name))
        return FONT_ENGINE_INVALID_FONT;
    face = (FontEngineCachedFace *)calloc(1u, sizeof(*face));
    if (face == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    family_name = info.family_name_length ? info.family_name : info.name;
    family_name_length = info.family_name_length ? info.family_name_length : info.name_length;
    if (!type1_name_to_utf16(family_name, family_name_length, face->family, &face->family_length)) {
        free(face);
        return FONT_ENGINE_UNSUPPORTED;
    }
    type1_normalize_name(info.weight_name, info.weight_name_length, weight_name, sizeof(weight_name));
    type1_normalize_name(info.full_name, info.full_name_length, full_name, sizeof(full_name));
    style_name = info.weight_name;
    style_name_length = info.weight_name_length;
    if (!style_name_length || !type1_name_to_utf16(style_name, style_name_length, face->style, &face->style_length)) {
        memcpy(face->style, regular_style, sizeof(regular_style));
        face->style_length = (uint16_t)(sizeof(regular_style) / sizeof(regular_style[0]));
    }
    if (info.full_name_length) {
        if (!type1_name_to_utf16(info.full_name, info.full_name_length, face->full_name,
                                 &face->full_name_length)) {
            free(face);
            return FONT_ENGINE_UNSUPPORTED;
        }
    } else {
        memcpy(face->full_name, face->family, face->family_length * sizeof(uint16_t));
        face->full_name_length = face->family_length;
    }
    if (!type1_name_to_utf16(info.name, info.name_length, face->postscript_name,
                             &face->postscript_name_length)) {
        free(face);
        return FONT_ENGINE_UNSUPPORTED;
    }
    face->source_kind = FONT_ENGINE_SOURCE_TYPE1;
    face->info.struct_size = (uint32_t)sizeof(face->info);
    face->info.version = FONT_ENGINE_ABI_VERSION;
    face->info.flags = FONT_ENGINE_FACE_INFO_OUTLINE | FONT_ENGINE_FACE_INFO_UNICODE;
    face->info.weight = type1_weight_class(weight_name);
    face->info.width = 1.0;
    face->info.style = strstr(full_name, "oblique") ? FONT_ENGINE_STYLE_OBLIQUE
                       : (strstr(full_name, "italic") || info.italic_angle != 0.0)
                             ? FONT_ENGINE_STYLE_ITALIC : FONT_ENGINE_STYLE_NORMAL;
    face->info.units_per_em = info.units_per_em;
    face->info.glyph_count = info.glyph_count;
    face->info.ascent = info.ascent;
    face->info.descent = info.descent;
    *out_count = 1u;
    *out_faces = face;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type1_open_resolved_font(FontEngineFont *font,
                                                             const FontEngineReaderAbi *reader)
{
    if (font == 0 || reader == 0 || reader->type1.open == 0)
        return FONT_ENGINE_UNSUPPORTED;
    return reader->type1.open(font->source_bytes, font->source_byte_count, &font->type1_view);
}

FontEngineStatus font_engine_type1_prepare_map(FontEngine *engine, FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader)
{
    FontEngineType1Info info;
    FontEngineType1GlyphInfo glyph;
    FontEngineStatus status;
    uint32_t index;
    if (font == 0 || font->type1_view == 0 || reader == 0 || reader->type1.info == 0 ||
        reader->type1.glyph == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type1.info(font->type1_view, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    font->type1_paint_type = info.paint_type;
    font->type1_stroke_width = info.stroke_width;
    if (info.glyph_count == 0u || info.glyph_count > 65536u)
        return FONT_ENGINE_INVALID_FONT;
    font->type1_map =
        (FontEngineType1MapEntry *)malloc((size_t)info.glyph_count * sizeof(*font->type1_map));
    if (font->type1_map == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < info.glyph_count; ++index) {
        uint32_t scalars[FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX], scalar_count;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->type1.glyph(font->type1_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        if (glyph.name_length == 7u && memcmp(glyph.name, ".notdef", 7u) == 0) {
            font->type1_notdef_index = index;
            font->type1_notdef_advance = glyph.advance;
            font->type1_notdef_advance_y = glyph.advance_y;
        }
        scalar_count = fe_postscript_glyph_name_sequence(glyph.name, glyph.name_length, scalars,
                                                          FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX);
        if (scalar_count == 0u)
            continue;
        if (scalar_count == 1u) {
            font->type1_map[font->type1_map_count].codepoint = scalars[0];
            font->type1_map[font->type1_map_count].glyph_index = index;
            font->type1_map[font->type1_map_count].advance = glyph.advance;
            font->type1_map[font->type1_map_count].advance_y = glyph.advance_y;
            ++font->type1_map_count;
        } else {
            status = font_engine_postscript_sequence_add(&font->type1_sequence_map, scalars, scalar_count,
                                                             index, glyph.advance);
            if (status != FONT_ENGINE_OK)
                return status;
            font->type1_sequence_map.entries[font->type1_sequence_map.count - 1u].advance_y = glyph.advance_y;
        }
    }
    qsort(font->type1_map, font->type1_map_count, sizeof(*font->type1_map), compare_type1_map);
    if (font->type1_map_count > 1u) {
        uint32_t write_index = 1u;
        for (index = 1u; index < font->type1_map_count; ++index) {
            if (font->type1_map[index].codepoint != font->type1_map[write_index - 1u].codepoint)
                font->type1_map[write_index++] = font->type1_map[index];
        }
        font->type1_map_count = write_index;
    }
    font_engine_postscript_sequence_sort(&font->type1_sequence_map);
    if (font_engine_postscript_sequence_has_duplicates(&font->type1_sequence_map))
        return FONT_ENGINE_INVALID_FONT;
    return font_engine_type1_prepare_kerning(engine, font, reader);
}
