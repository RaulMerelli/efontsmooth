#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/abi/FontEngineSvgCollectionAbi.h"
#include "fontengine/abi/FontEngineSvgMetricsAbi.h"
#include "fontengine/reader/SvgFontXml.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

static int svg_utf8_element_present(const unsigned char *bytes, uint32_t length)
{
    const unsigned char *scan;
    const unsigned char *valid_start_end;

    /* A NUL cannot occur in UTF-8 XML. UTF-16 input is decoded before
       this probe. Reject binary headers before searching the entire font. */
    if (bytes == 0 || length < 6u || memchr(bytes, 0, length < 16u ? length : 16u) != 0)
        return 0;
    scan = bytes;
    valid_start_end = bytes + (size_t)length - 5u;
    while (scan < valid_start_end) {
        const unsigned char *marker = (const unsigned char *)memchr(
            scan, '<', (size_t)(valid_start_end - scan));
        uint32_t index, start, end;
        if (marker == 0)
            return 0;
        index = (uint32_t)(marker - bytes);
        scan = marker + 1;
        start = end = index + 1u;
        while (end < length) {
            unsigned char c = bytes[end];
            if (c == ':')
                start = end + 1u;
            else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                       c == '_' || c == '-' || c == '.'))
                break;
            ++end;
        }
        if (end < length && end - start == 4u && memcmp(bytes + start, "font", 4u) == 0 &&
            (bytes[end] == '>' || bytes[end] == '/' || bytes[end] == ' ' || bytes[end] == '\t' ||
             bytes[end] == '\r' || bytes[end] == '\n'))
            return 1;
    }
    return 0;
}

static int svg_element_present(const unsigned char *bytes, uint32_t length)
{
    const unsigned char *xml;
    unsigned char *owned;
    uint32_t xml_length;
    int encoding, present;
    if (bytes == 0 || length < 6u || length > 64u * 1024u * 1024u)
        return 0;
    if (!((bytes[0] == 0xffu && bytes[1] == 0xfeu) || (bytes[0] == 0xfeu && bytes[1] == 0xffu) ||
          (bytes[0] == '<' && bytes[1] == 0u) || (bytes[0] == 0u && bytes[1] == '<')))
        return svg_utf8_element_present(bytes, length);
    encoding = fe_svg_xml_utf8(bytes, length, &xml, &xml_length, &owned);
    if (encoding <= 0)
        return 0;
    present = svg_utf8_element_present(xml, xml_length);
    free(owned);
    return present;
}

static int svg_to_utf16(const unsigned char *source, uint32_t source_length, uint16_t *destination,
                        uint16_t *out_length)
{
    uint32_t position = 0u;
    uint32_t output = 0u;

    if (source == 0 || source_length == 0u)
        return 0;
    while (position < source_length) {
        unsigned char first = source[position++];
        uint32_t codepoint;
        uint32_t continuation;
        uint32_t minimum;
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
            codepoint = first & 0x07u;
            continuation = 3u;
            minimum = 0x10000u;
        } else {
            return 0;
        }
        if (continuation > source_length - position)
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

static int svg_finite(double value)
{
    return value == value && value >= -DBL_MAX && value <= DBL_MAX;
}

static FontEngineStatus svg_source_face(const unsigned char *bytes, uint32_t byte_count,
                                           const FontEngineReaderAbi *reader, uint32_t index,
                                           FontEngineCachedFace *out_face)
{
    FontEngineSvgFontView *view = 0;
    FontEngineSvgFontInfo info;
    FontEngineCachedFace face;
    const FontEngineSvgCollectionAbi *collection;
    FontEngineStatus status;

    if (out_face == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (reader == 0 || reader->specialized.svg_font.open == 0 || reader->specialized.svg_font.close == 0 ||
        reader->specialized.svg_font.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    collection = font_engine_svg_collection_get_abi(FONT_ENGINE_SVG_COLLECTION_ABI_VERSION);
    if (collection == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = collection->open(bytes, byte_count, index, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.svg_font.info(view, &info);
    if (status != FONT_ENGINE_OK) {
        reader->specialized.svg_font.close(view);
        return status;
    }
    if (!(info.units_per_em > 0.0) || info.units_per_em > 1000000.0 || !svg_finite(info.ascent) ||
        !svg_finite(info.descent)) {
        reader->specialized.svg_font.close(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    memset(&face, 0, sizeof(face));
    if ((info.family_length != 0u &&
         !svg_to_utf16(info.family_utf8, info.family_length, face.family, &face.family_length)) ||
        (info.style_length != 0u &&
         !svg_to_utf16(info.style_utf8, info.style_length, face.style, &face.style_length))) {
        reader->specialized.svg_font.close(view);
        return FONT_ENGINE_UNSUPPORTED;
    }
    face.source_kind = FONT_ENGINE_SOURCE_SVG_FONT;
    face.info.struct_size = (uint32_t)sizeof(face.info);
    face.info.version = FONT_ENGINE_ABI_VERSION;
    face.info.flags = FONT_ENGINE_FACE_INFO_OUTLINE | FONT_ENGINE_FACE_INFO_UNICODE |
                      FONT_ENGINE_FACE_INFO_COLOR;
    face.info.weight = 400u;
    face.info.width = 1.0;
    face.info.style = FONT_ENGINE_STYLE_NORMAL;
    face.info.units_per_em = info.units_per_em;
    face.info.glyph_count = info.glyph_count;
    face.info.ascent = info.ascent;
    face.info.descent = info.descent;
    {
        const FontEngineSvgMetricsAbi *metrics =
            font_engine_svg_metrics_get_abi(FONT_ENGINE_SVG_METRICS_ABI_VERSION);
        const double *sizes;
        uint32_t size_count;
        face.sfnt_metrics.struct_size = (uint32_t)sizeof(face.sfnt_metrics);
        face.sfnt_metrics.version = FONT_ENGINE_ABI_VERSION;
        if (metrics == 0 ||
            metrics->descriptors(view, &face.svg_style_mask, &face.svg_weight_mask, &face.svg_width_mask) !=
                FONT_ENGINE_OK ||
            metrics->variants(view, &face.svg_variant_mask) != FONT_ENGINE_OK ||
            metrics->sizes(view, &sizes, &size_count) != FONT_ENGINE_OK ||
            metrics->face_metrics(view, &face.sfnt_metrics) != FONT_ENGINE_OK) {
            reader->specialized.svg_font.close(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (size_count != 0u) {
            face.svg_sizes = (double *)malloc((size_t)size_count * sizeof(*face.svg_sizes));
            if (face.svg_sizes == 0) {
                reader->specialized.svg_font.close(view);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            memcpy(face.svg_sizes, sizes, (size_t)size_count * sizeof(*face.svg_sizes));
            face.svg_size_count = size_count;
        }
        face.has_sfnt_metrics = 1;
    }
    {
        static const uint32_t weight_order[] = {3u, 4u, 2u, 1u, 0u, 5u, 6u, 7u, 8u};
        static const uint32_t width_order[] = {4u, 3u, 2u, 1u, 0u, 5u, 6u, 7u, 8u};
        static const double widths[] = {0.5, 0.625, 0.75, 0.875, 1.0, 1.125, 1.25, 1.5, 2.0};
        uint32_t i;
        for (i = 0u; i < 3u; ++i)
            if (face.svg_style_mask & (1u << i)) {
                face.info.style = (FontEngineFontStyle)i;
                break;
            }
        for (i = 0u; i < 9u; ++i)
            if (face.svg_weight_mask & (1u << weight_order[i])) {
                face.info.weight = (weight_order[i] + 1u) * 100u;
                break;
            }
        for (i = 0u; i < 9u; ++i)
            if (face.svg_width_mask & (1u << width_order[i])) {
                face.info.width = widths[width_order[i]];
                break;
            }
    }
    reader->specialized.svg_font.close(view);
    *out_face = face;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_svg_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count, FontEngineCachedFace **out_faces)
{
    const FontEngineSvgCollectionAbi *collection;
    FontEngineCachedFace *faces;
    FontEngineStatus status;
    uint32_t count, i;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (!svg_element_present(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    collection = font_engine_svg_collection_get_abi(FONT_ENGINE_SVG_COLLECTION_ABI_VERSION);
    if (collection == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = collection->count(bytes, byte_count, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    faces = (FontEngineCachedFace *)calloc(count, sizeof(*faces));
    if (faces == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (i = 0u; i < count; ++i) {
        status = svg_source_face(bytes, byte_count, reader, i, &faces[i]);
        if (status != FONT_ENGINE_OK) {
            uint32_t previous;
            for (previous = 0u; previous < i; ++previous)
                free(faces[previous].svg_sizes);
            free(faces);
            return status;
        }
    }
    *out_count = count;
    *out_faces = faces;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_svg_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader)
{
    FontEngineSvgFontInfo info;
    FontEngineSvgGlyphInfo glyph;
    FontEngineStatus status;
    uint32_t index;
    if (font == 0 || reader == 0 || reader->specialized.svg_font.open == 0 ||
        reader->specialized.svg_font.close == 0)
        return FONT_ENGINE_UNSUPPORTED;
    {
        const FontEngineSvgCollectionAbi *collection =
            font_engine_svg_collection_get_abi(FONT_ENGINE_SVG_COLLECTION_ABI_VERSION);
        if (collection == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = collection->open(font->source_bytes, font->source_byte_count, font->face_index,
                                  &font->svg_font_view);
    }
    if (status != FONT_ENGINE_OK)
        return status;
    if (reader->specialized.svg_font.info == 0 || reader->specialized.svg_font.glyph == 0) {
        reader->specialized.svg_font.close(font->svg_font_view);
        font->svg_font_view = 0;
        return FONT_ENGINE_UNSUPPORTED;
    }
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.svg_font.info(font->svg_font_view, &info);
    if (status != FONT_ENGINE_OK)
        goto fail;
    font->svg_max_unicode_scalars = 1u;
    for (index = 0u; index < info.glyph_count; ++index) {
        uint32_t position, scalar_count;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.svg_font.glyph(font->svg_font_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            goto fail;
        scalar_count = 0u;
        for (position = 0u; position < glyph.unicode_length; ++position)
            if ((glyph.unicode_utf8[position] & 0xc0u) != 0x80u)
                ++scalar_count;
        if (scalar_count > font->svg_max_unicode_scalars)
            font->svg_max_unicode_scalars = scalar_count;
    }
    return FONT_ENGINE_OK;

fail:
    reader->specialized.svg_font.close(font->svg_font_view);
    font->svg_font_view = 0;
    font->svg_max_unicode_scalars = 0u;
    return status;
}
