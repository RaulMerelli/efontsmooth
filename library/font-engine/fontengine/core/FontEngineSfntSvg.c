#include "fontengine/core/FontEngineSfntSvg.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/ZlibInflate.h"

#include <stdlib.h>
#include <string.h>

static uint32_t svg_u16(const unsigned char *p)
{
    return ((uint32_t)p[0] << 8) | p[1];
}

static uint32_t svg_u32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

FontEngineStatus font_engine_sfnt_svg_glyph_image(const FontEngineFont *font, uint32_t glyph_id,
                                                         const FontEngineGlyphRenderOptions *options,
                                                         FontEngineGlyphImageInfo *info,
                                                         unsigned char *rgba, uint32_t capacity)
{
    const SfntTable *table, *cpal;
    const unsigned char *bytes, *list, *document;
    unsigned char *inflated = 0;
    uint32_t offset, count, i, start = 0u, size = 0u, previous = 0u, found = 0u;
    FontEngineStatus status;
    if (font == 0 || font->sfnt_view == 0 || info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    table = fe_sfnt_directory_find(&font->sfnt_view->directory, 0x53564720u);
    if (table == 0)
        return FONT_ENGINE_NOT_FOUND;
    bytes = font->sfnt_view->directory.bytes + table->offset;
    if (table->length < 10u || svg_u16(bytes) != 0u || svg_u32(bytes + 6u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    offset = svg_u32(bytes + 2u);
    if (offset < 10u || offset > table->length || table->length - offset < 2u)
        return FONT_ENGINE_INVALID_FONT;
    list = bytes + offset;
    count = svg_u16(list);
    if (count == 0u || count > (table->length - offset - 2u) / 12u)
        return FONT_ENGINE_INVALID_FONT;
    for (i = 0u; i < count; ++i) {
        const unsigned char *record = list + 2u + i * 12u;
        uint32_t first = svg_u16(record), last = svg_u16(record + 2u);
        uint32_t at = svg_u32(record + 4u), length = svg_u32(record + 8u);
        if (first > last || (i != 0u && first <= previous) || last >= font->face_info.glyph_count ||
            at < 2u + count * 12u || at > table->length - offset || length == 0u ||
            length > table->length - offset - at)
            return FONT_ENGINE_INVALID_FONT;
        previous = last;
        if (glyph_id >= first && glyph_id <= last) {
            start = at;
            size = length;
            found = 1u;
        }
    }
    if (!found)
        return FONT_ENGINE_NOT_FOUND;
    document = list + start;
    if (size >= 3u && document[0] == 0x1fu && document[1] == 0x8bu && document[2] == 8u) {
        uint32_t decoded = 0u;
        if (!fe_gzip_inflate(document, size, &inflated, &decoded, FE_SVG_DOCUMENT_LIMIT))
            return FONT_ENGINE_INVALID_FONT;
        document = inflated;
        size = decoded;
    } else if (size > FE_SVG_DOCUMENT_LIMIT) {
        return FONT_ENGINE_INVALID_FONT;
    }
    cpal = fe_sfnt_directory_find(&font->sfnt_view->directory, 0x4350414cu);
    status = fe_ot_svg_render(document, size, glyph_id,
                               cpal == 0 ? 0 : font->sfnt_view->directory.bytes + cpal->offset,
                               cpal == 0 ? 0u : cpal->length, font->face_info.units_per_em, font->em_size,
                               options, info, rgba, capacity);
    free(inflated);
    return status;
}
