#include "fontengine/reader/ShpFontInternal.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus font_engine_open_shp(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineShpView **out_view)
{
    FontEngineShpView *view;
    int unicode = 0, bigfont = 0;
    int parsed;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEngineShpView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (fe_shp_header_kind(bytes, byte_count, &unicode, &bigfont))
        parsed = bigfont ? fe_shp_parse_bigfont(bytes, byte_count, view)
                         : fe_shp_parse_shx(bytes, byte_count, view);
    else
        parsed = fe_shp_parse_text(bytes, byte_count, view);
    if (!parsed) {
        fe_shp_release(view);
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    fe_shp_sort_glyph_indexes(view);
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_shp(FontEngineShpView *view)
{
    if (view == 0)
        return;
    fe_shp_release(view);
    free(view);
}

FontEngineStatus font_engine_shp_info(const FontEngineShpView *view, FontEngineShpInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->flags = view->flags;
    out_info->above = view->above;
    out_info->below = view->below;
    out_info->modes = view->modes;
    out_info->encoding = view->encoding;
    out_info->embedding_type = view->embedding_type;
    out_info->name_length = view->name_length;
    memcpy(out_info->name, view->name, view->name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_glyph(const FontEngineShpView *view, uint32_t index,
                                              FontEngineShpGlyphInfo *out_info)
{
    const ShpGlyph *glyph;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->index = index;
    out_info->code = glyph->code;
    out_info->name_length = glyph->name_length;
    out_info->instruction_count = glyph->instruction_count;
    memcpy(out_info->name, glyph->name, glyph->name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_instructions(const FontEngineShpView *view, uint32_t glyph_index,
                                                     uint16_t *items, uint32_t capacity,
                                                     uint32_t *out_required)
{
    const ShpGlyph *glyph;
    if (view == 0 || out_required == 0 || (items == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[glyph_index];
    *out_required = glyph->instruction_count;
    if (capacity < glyph->instruction_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (glyph->instruction_count != 0u)
        memcpy(items, glyph->instructions, (size_t)glyph->instruction_count * sizeof(*items));
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_map_packed_unicode(
    const FontEngineShpView *view, uint32_t code_page, FontEngineShpCodePageDecoder decoder,
    void *context, FontEngineShpUnicodeMapping *items, uint32_t capacity, uint32_t *out_required)
{
    uint32_t *seen;
    uint32_t seen_capacity = 1u, glyph_index;
    if (view == 0 || code_page == 0u || decoder == 0 || out_required == 0 || (items == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!((view->flags & FONT_ENGINE_SHP_FLAG_BIGFONT) != 0u ||
          ((view->flags & FONT_ENGINE_SHP_FLAG_UNICODE) != 0u && view->encoding == 1u)))
        return FONT_ENGINE_UNSUPPORTED;
    *out_required = view->glyph_count;
    if (capacity < view->glyph_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    while (seen_capacity < view->glyph_count * 2u)
        seen_capacity *= 2u;
    seen = (uint32_t *)malloc((size_t)seen_capacity * sizeof(*seen));
    if (seen == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    memset(seen, 0xff, (size_t)seen_capacity * sizeof(*seen));
    for (glyph_index = 0u; glyph_index < view->glyph_count; ++glyph_index) {
        const ShpGlyph *glyph = &view->glyphs[glyph_index];
        unsigned char packed[2];
        uint32_t packed_count, codepoint, slot;
        FontEngineStatus status;
        if (glyph->code <= 0xffu) {
            packed[0] = (unsigned char)glyph->code;
            packed_count = 1u;
        } else {
            packed[0] = (unsigned char)(glyph->code >> 8);
            packed[1] = (unsigned char)glyph->code;
            packed_count = 2u;
        }
        codepoint = 0xffffffffu;
        status = decoder(context, code_page, packed, packed_count, &codepoint);
        if (status != FONT_ENGINE_OK) {
            free(seen);
            return status;
        }
        if (codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu)) {
            free(seen);
            return FONT_ENGINE_INVALID_FONT;
        }
        slot = (codepoint * 2654435761u) & (seen_capacity - 1u);
        while (seen[slot] != 0xffffffffu && seen[slot] != codepoint)
            slot = (slot + 1u) & (seen_capacity - 1u);
        if (seen[slot] == codepoint) {
            free(seen);
            return FONT_ENGINE_INVALID_FONT;
        }
        seen[slot] = codepoint;
        items[glyph_index].codepoint = codepoint;
        items[glyph_index].glyph_index = glyph_index;
    }
    free(seen);
    return FONT_ENGINE_OK;
}
