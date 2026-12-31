#include "fontengine/reader/SvgFontReader.h"
#include "fontengine/reader/SvgFontReaderInternal.h"
#include "fontengine/abi/FontEngineSvgCollectionAbi.h"

#include <stdlib.h>
#include <string.h>

static int compare_unicode_bytes(const unsigned char *left, uint32_t left_length, const unsigned char *right,
                                 uint32_t right_length)
{
    uint32_t common_length = left_length < right_length ? left_length : right_length;
    int order = common_length == 0u ? 0 : memcmp(left, right, common_length);
    if (order != 0)
        return order;
    if (left_length < right_length)
        return -1;
    if (left_length > right_length)
        return 1;
    return 0;
}

static int compare_glyph_index_entries(const void *left, const void *right)
{
    const SvgGlyphIndexEntry *left_entry = (const SvgGlyphIndexEntry *)left;
    const SvgGlyphIndexEntry *right_entry = (const SvgGlyphIndexEntry *)right;
    int order = compare_unicode_bytes(left_entry->unicode, left_entry->unicode_length, right_entry->unicode,
                                      right_entry->unicode_length);
    if (order != 0)
        return order;
    if (left_entry->glyph_index < right_entry->glyph_index)
        return -1;
    if (left_entry->glyph_index > right_entry->glyph_index)
        return 1;
    return 0;
}

static FontEngineStatus build_unicode_index(FontEngineSvgFontView *view)
{
    uint32_t index;
    for (index = 0u; index < view->glyph_count; ++index) {
        if (view->glyphs[index].unicode_length != 0u &&
            fe_svg_font_glyph_in_range(view, view->glyphs[index].unicode,
                                        view->glyphs[index].unicode_length))
            ++view->unicode_index_count;
    }
    if (view->unicode_index_count == 0u)
        return FONT_ENGINE_OK;
    if ((size_t)view->unicode_index_count > (size_t)-1 / sizeof(view->unicode_index[0]))
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->unicode_index =
        (SvgGlyphIndexEntry *)malloc((size_t)view->unicode_index_count * sizeof(view->unicode_index[0]));
    if (view->unicode_index == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->unicode_index_count = 0u;
    for (index = 0u; index < view->glyph_count; ++index) {
        const SvgStoredGlyph *glyph = &view->glyphs[index];
        SvgGlyphIndexEntry *entry;
        if (glyph->unicode_length == 0u ||
            !fe_svg_font_glyph_in_range(view, glyph->unicode, glyph->unicode_length))
            continue;
        entry = &view->unicode_index[view->unicode_index_count++];
        entry->unicode = glyph->unicode;
        entry->unicode_length = glyph->unicode_length;
        entry->glyph_index = index;
    }
    qsort(view->unicode_index, view->unicode_index_count, sizeof(view->unicode_index[0]),
          compare_glyph_index_entries);
    return FONT_ENGINE_OK;
}

static FontEngineStatus open_index(const unsigned char *bytes, uint32_t byte_count, uint32_t index,
                                      FontEngineSvgFontView **out_view)
{
    FontEngineSvgFontView *view;
    FontEngineStatus status;
    const unsigned char *xml;
    unsigned char *owned;
    uint32_t xml_length;
    int encoding;
    if (bytes == 0 || byte_count == 0u || out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (byte_count > SVG_FONT_MAX_BYTES)
        return FONT_ENGINE_UNSUPPORTED;
    encoding = fe_svg_xml_utf8(bytes, byte_count, &xml, &xml_length, &owned);
    if (encoding <= 0)
        return encoding < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
    view = (FontEngineSvgFontView *)calloc(1u, sizeof(*view));
    if (view == 0) {
        free(owned);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    status = fe_svg_font_parse_xml(xml, xml_length, index, view);
    fe_svg_font_clear_references(view);
    free(owned);
    if (status == FONT_ENGINE_OK)
        status = build_unicode_index(view);
    if (status != FONT_ENGINE_OK) {
        font_engine_close_svg_font(view);
        return status;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_svg_font(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineSvgFontView **out_view)
{
    return open_index(bytes, byte_count, 0u, out_view);
}

static FontEngineStatus count_utf8_fonts(const unsigned char *bytes, uint32_t length, uint32_t *out_count)
{
    SvgXmlScanner scanner;
    SvgXmlToken token;
    uint32_t count = 0u, font_depth = 0u, foreign_depth = 0u;
    int result, saw_svg = 0;
    if (bytes == 0 || length == 0u || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    if (length > SVG_FONT_MAX_BYTES)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&scanner, 0, sizeof(scanner));
    scanner.bytes = bytes;
    scanner.length = length;
    if (length >= 3u && bytes[0] == 0xefu && bytes[1] == 0xbbu && bytes[2] == 0xbfu)
        scanner.position = 3u;
    while ((result = fe_svg_xml_next(&scanner, &token)) > 0) {
        if (foreign_depth != 0u) {
            if (token.kind == 2u && scanner.depth < foreign_depth)
                foreign_depth = 0u;
            continue;
        }
        if (token.kind == 1u && token.name.length == 0u && saw_svg) {
            if (!token.self_closing)
                foreign_depth = scanner.depth;
            continue;
        }
        if (!saw_svg) {
            if (token.kind != 1u || !fe_svg_xml_name_equals(token.name, "svg"))
                return FONT_ENGINE_INVALID_FONT;
            saw_svg = 1;
        } else if (token.kind == 1u && font_depth == 0u && fe_svg_xml_name_equals(token.name, "font")) {
            if (count >= 256u)
                return FONT_ENGINE_UNSUPPORTED;
            ++count;
            if (!token.self_closing)
                font_depth = scanner.depth;
        } else if (token.kind == 2u && font_depth != 0u && scanner.depth < font_depth) {
            font_depth = 0u;
        }
    }
    if (result < 0 || !saw_svg || count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    *out_count = count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus count_fonts(const unsigned char *bytes, uint32_t length, uint32_t *out_count)
{
    const unsigned char *xml;
    unsigned char *owned;
    uint32_t xml_length;
    int encoding;
    FontEngineStatus status;
    if (bytes == 0 || length == 0u || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    if (length > SVG_FONT_MAX_BYTES)
        return FONT_ENGINE_UNSUPPORTED;
    encoding = fe_svg_xml_utf8(bytes, length, &xml, &xml_length, &owned);
    if (encoding <= 0)
        return encoding < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
    status = count_utf8_fonts(xml, xml_length, out_count);
    free(owned);
    return status;
}

const FontEngineSvgCollectionAbi *font_engine_svg_collection_get_abi(uint32_t version)
{
    static const FontEngineSvgCollectionAbi abi = {(uint32_t)sizeof(FontEngineSvgCollectionAbi),
                                                      FONT_ENGINE_SVG_COLLECTION_ABI_VERSION, count_fonts,
                                                      open_index};
    return version == FONT_ENGINE_SVG_COLLECTION_ABI_VERSION ? &abi : 0;
}

void font_engine_close_svg_font(FontEngineSvgFontView *view)
{
    uint32_t index;
    if (view == 0)
        return;
    free(view->family);
    free(view->style);
    free(view->unicode_ranges);
    free(view->font_sizes);
    fe_svg_font_clear_references(view);
    free(view->missing_commands);
    fe_svg_font_clear_kern(view);
    free(view->unicode_index);
    for (index = 0u; index < view->glyph_count; ++index) {
        free(view->glyphs[index].unicode);
        free(view->glyphs[index].name);
        free(view->glyphs[index].id);
        free(view->glyphs[index].languages);
        free(view->glyphs[index].commands);
    }
    free(view->glyphs);
    free(view);
}

FontEngineStatus font_engine_svg_font_info(const FontEngineSvgFontView *view,
                                                  FontEngineSvgFontInfo *out_info)
{
    FontEngineSvgFontInfo info;
    if (view == 0 || out_info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = 1u;
    info.glyph_count = view->glyph_count;
    info.units_per_em = view->units_per_em;
    info.ascent = view->ascent;
    info.descent = view->descent;
    info.default_advance = view->default_advance;
    info.missing_advance = view->missing_advance;
    info.missing_command_count = view->missing_command_count;
    info.family_utf8 = view->family;
    info.family_length = view->family_length;
    info.style_utf8 = view->style;
    info.style_length = view->style_length;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_svg_font_glyph(const FontEngineSvgFontView *view, uint32_t index,
                                                   FontEngineSvgGlyphInfo *out_info)
{
    const SvgStoredGlyph *glyph;
    FontEngineSvgGlyphInfo info;
    if (view == 0 || out_info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = 1u;
    info.unicode_utf8 = glyph->unicode;
    info.unicode_length = glyph->unicode_length;
    info.name_utf8 = glyph->name;
    info.name_length = glyph->name_length;
    info.advance = glyph->advance;
    info.command_count = glyph->command_count;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_svg_font_find_glyph(const FontEngineSvgFontView *view,
                                                        const unsigned char *unicode_utf8,
                                                        uint32_t unicode_length, uint32_t *out_index)
{
    uint32_t low, high;
    if (view == 0 || unicode_utf8 == 0 || unicode_length == 0u || out_index == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    low = 0u;
    high = view->unicode_index_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const SvgGlyphIndexEntry *entry = &view->unicode_index[middle];
        if (compare_unicode_bytes(entry->unicode, entry->unicode_length, unicode_utf8, unicode_length) < 0)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low < view->unicode_index_count &&
        compare_unicode_bytes(view->unicode_index[low].unicode, view->unicode_index[low].unicode_length,
                              unicode_utf8, unicode_length) == 0) {
        *out_index = view->unicode_index[low].glyph_index;
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_NOT_FOUND;
}

FontEngineStatus font_engine_svg_font_glyph_command(const FontEngineSvgFontView *view,
                                                           uint32_t glyph_index, uint32_t command_index,
                                                           FontEngineSvgPathCommand *out_command)
{
    if (view == 0 || out_command == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_index >= view->glyph_count || command_index >= view->glyphs[glyph_index].command_count)
        return FONT_ENGINE_NOT_FOUND;
    *out_command = view->glyphs[glyph_index].commands[command_index];
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_svg_font_missing_command(const FontEngineSvgFontView *view,
                                                             uint32_t command_index,
                                                             FontEngineSvgPathCommand *out_command)
{
    if (view == 0 || out_command == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (command_index >= view->missing_command_count)
        return FONT_ENGINE_NOT_FOUND;
    *out_command = view->missing_commands[command_index];
    return FONT_ENGINE_OK;
}

int fe_svg_font_has_graphics(const FontEngineSvgFontView *view, uint32_t glyph_id)
{
    if (view == 0)
        return 0;
    if (glyph_id == 0u)
        return view->missing_has_graphics;
    return glyph_id <= view->glyph_count && view->glyphs[glyph_id - 1u].has_graphics;
}
