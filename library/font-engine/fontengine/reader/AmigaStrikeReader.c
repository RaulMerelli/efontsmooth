#include "fontengine/reader/AmigaStrikeReader.h"
#include "fontengine/reader/AmigaHunkReader.h"

#include <stdlib.h>
#include <string.h>

#define AMIGA_MAX_BYTES (64u * 1024u * 1024u)
#define AMIGA_MAX_METRIC 4096u
#define AMIGA_MAX_MODULO 8192u
#define AMIGA_MAX_GLYPHS 257u

struct FontEngineAmigaStrikeView {
    const unsigned char *code;
    uint32_t code_length;
    uint32_t glyph_count;
    uint32_t height;
    uint32_t nominal_width;
    uint32_t first_character;
    uint32_t last_character;
    uint32_t bitmap_offset;
    uint32_t modulo;
    uint32_t location_offset;
    uint32_t spacing_offset;
    uint32_t kerning_offset;
    uint32_t format;
    uint32_t fixed_width;
    int32_t baseline;
    uint32_t plane_count;
    uint32_t plane_offsets[8];
    uint32_t plane_pick;
    uint32_t plane_on_off;
    uint32_t low_color;
    uint32_t high_color;
    uint32_t palette_count;
    uint32_t foreground_palette_index;
    uint32_t palette[256];
    uint32_t name_length;
    unsigned char name[32];
};

static uint16_t read_be16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
}

static uint32_t read_be32(const unsigned char *bytes, uint32_t offset)
{
    return ((uint32_t)bytes[offset] << 24) | ((uint32_t)bytes[offset + 1u] << 16) |
           ((uint32_t)bytes[offset + 2u] << 8) | bytes[offset + 3u];
}

static int range_fits(uint32_t offset, uint64_t length, uint32_t limit)
{
    return (uint64_t)offset + length <= limit;
}

static int ranges_overlap(uint64_t first_start, uint64_t first_end, uint64_t second_start,
                          uint64_t second_end)
{
    return first_start < second_end && second_start < first_end;
}

static int validate_tables(FontEngineAmigaStrikeView *view)
{
    uint64_t bitmap_bytes, locations_bytes, location_end, bitmap_end;
    uint64_t spacing_end, kerning_end;
    const uint32_t header_start = view->format == FONT_ENGINE_AMIGA_STRIKE_COLOR ? 110u : 0u;
    if (view->bitmap_offset < (view->format == FONT_ENGINE_AMIGA_STRIKE_COLOR ? 154u : 110u) ||
        view->location_offset < 110u || (view->spacing_offset != 0u && view->spacing_offset < 110u) ||
        (view->kerning_offset != 0u && view->kerning_offset < 110u))
        return 0;
    bitmap_bytes = (uint64_t)view->modulo * view->height;
    locations_bytes = (uint64_t)view->glyph_count * 4u;
    location_end = (uint64_t)view->location_offset + locations_bytes;
    bitmap_end = (uint64_t)view->bitmap_offset + bitmap_bytes;
    spacing_end = (uint64_t)view->spacing_offset + (uint64_t)view->glyph_count * 2u;
    kerning_end = (uint64_t)view->kerning_offset + (uint64_t)view->glyph_count * 2u;
    if (!range_fits(view->bitmap_offset, bitmap_bytes, view->code_length) ||
        !range_fits(view->location_offset, locations_bytes, view->code_length) ||
        (view->spacing_offset != 0u &&
         !range_fits(view->spacing_offset, (uint64_t)view->glyph_count * 2u, view->code_length)) ||
        (view->kerning_offset != 0u &&
         !range_fits(view->kerning_offset, (uint64_t)view->glyph_count * 2u, view->code_length)) ||
        ranges_overlap(view->bitmap_offset, bitmap_end, view->location_offset, location_end) ||
        (view->spacing_offset != 0u &&
         ranges_overlap(view->bitmap_offset, bitmap_end, view->spacing_offset, spacing_end)) ||
        (view->kerning_offset != 0u &&
         ranges_overlap(view->bitmap_offset, bitmap_end, view->kerning_offset, kerning_end)) ||
        (view->spacing_offset != 0u &&
         ranges_overlap(view->location_offset, location_end, view->spacing_offset, spacing_end)) ||
        (view->kerning_offset != 0u &&
         ranges_overlap(view->location_offset, location_end, view->kerning_offset, kerning_end)) ||
        (view->spacing_offset != 0u && view->kerning_offset != 0u &&
         ranges_overlap(view->spacing_offset, spacing_end, view->kerning_offset, kerning_end)))
        return 0;
    return header_start == 0u || view->code_length >= 154u;
}

static int parse_color_extension(FontEngineAmigaStrikeView *view)
{
    const unsigned char *code = view->code;
    uint16_t color_flags, color_count;
    uint32_t depth, foreground, colors_offset, values_offset, index;
    uint64_t color_header_end, values_end, bitmap_bytes;
    if (view->code_length < 154u)
        return 0;
    color_flags = read_be16(code, 110u);
    depth = code[112u];
    foreground = code[113u];
    view->low_color = code[114u];
    view->high_color = code[115u];
    view->plane_pick = code[116u];
    view->plane_on_off = code[117u];
    colors_offset = read_be32(code, 118u);
    if ((color_flags != 1u && color_flags != 2u) || depth == 0u || depth > 8u ||
        view->low_color > view->high_color || colors_offset < 154u ||
        !range_fits(colors_offset, 8u, view->code_length))
        return 0;
    {
        uint32_t mask = view->plane_pick, selected = 0u;
        while (mask != 0u) {
            selected += mask & 1u;
            mask >>= 1;
        }
        if (selected > depth)
            return 0;
    }
    view->plane_count = depth;
    if (foreground != 0xffu) {
        if (foreground < view->low_color || foreground > view->high_color)
            return 0;
        view->foreground_palette_index = foreground - view->low_color;
    }
    if (read_be16(code, colors_offset) != 0u)
        return 0;
    color_count = read_be16(code, colors_offset + 2u);
    values_offset = read_be32(code, colors_offset + 4u);
    if (color_count == 0u || color_count > 256u || color_count < view->high_color - view->low_color + 1u ||
        values_offset < colors_offset + 8u ||
        !range_fits(values_offset, (uint64_t)color_count * 2u, view->code_length))
        return 0;
    view->palette_count = color_count;
    color_header_end = (uint64_t)colors_offset + 8u;
    values_end = (uint64_t)values_offset + (uint64_t)color_count * 2u;
    if (ranges_overlap(colors_offset, color_header_end, values_offset, values_end) ||
        ranges_overlap(colors_offset, color_header_end, 110u, 154u) ||
        ranges_overlap(values_offset, values_end, 110u, 154u) ||
        ranges_overlap(colors_offset, color_header_end, view->location_offset,
                       (uint64_t)view->location_offset + view->glyph_count * 4u) ||
        ranges_overlap(values_offset, values_end, view->location_offset,
                       (uint64_t)view->location_offset + view->glyph_count * 4u) ||
        (view->spacing_offset != 0u &&
         (ranges_overlap(colors_offset, color_header_end, view->spacing_offset,
                         (uint64_t)view->spacing_offset + view->glyph_count * 2u) ||
          ranges_overlap(values_offset, values_end, view->spacing_offset,
                         (uint64_t)view->spacing_offset + view->glyph_count * 2u))) ||
        (view->kerning_offset != 0u &&
         (ranges_overlap(colors_offset, color_header_end, view->kerning_offset,
                         (uint64_t)view->kerning_offset + view->glyph_count * 2u) ||
          ranges_overlap(values_offset, values_end, view->kerning_offset,
                         (uint64_t)view->kerning_offset + view->glyph_count * 2u))))
        return 0;
    bitmap_bytes = (uint64_t)view->modulo * view->height;
    for (index = 0u; index < 8u; ++index) {
        uint32_t offset = read_be32(code, 122u + index * 4u);
        if (index < depth) {
            if (offset < 154u || !range_fits(offset, bitmap_bytes, view->code_length) ||
                (index == 0u && offset != view->bitmap_offset))
                return 0;
            view->plane_offsets[index] = offset;
        }
    }
    for (index = 0u; index < depth; ++index) {
        uint32_t previous;
        uint64_t plane_end = (uint64_t)view->plane_offsets[index] + bitmap_bytes;
        if (ranges_overlap(view->plane_offsets[index], plane_end, view->location_offset,
                           (uint64_t)view->location_offset + view->glyph_count * 4u) ||
            ranges_overlap(view->plane_offsets[index], plane_end, colors_offset, color_header_end) ||
            ranges_overlap(view->plane_offsets[index], plane_end, values_offset, values_end) ||
            (view->spacing_offset != 0u &&
             ranges_overlap(view->plane_offsets[index], plane_end, view->spacing_offset,
                            (uint64_t)view->spacing_offset + view->glyph_count * 2u)) ||
            (view->kerning_offset != 0u &&
             ranges_overlap(view->plane_offsets[index], plane_end, view->kerning_offset,
                            (uint64_t)view->kerning_offset + view->glyph_count * 2u)))
            return 0;
        for (previous = 0u; previous < index; ++previous) {
            uint64_t previous_end = (uint64_t)view->plane_offsets[previous] + bitmap_bytes;
            if (ranges_overlap(view->plane_offsets[index], plane_end, view->plane_offsets[previous],
                               previous_end))
                return 0;
        }
    }
    for (index = 0u; index < color_count; ++index) {
        uint16_t color = read_be16(code, values_offset + index * 2u);
        uint32_t red = ((color >> 8) & 0x0fu) * 17u;
        uint32_t green = ((color >> 4) & 0x0fu) * 17u;
        uint32_t blue = (color & 0x0fu) * 17u;
        view->palette[index] = (red << 16) | (green << 8) | blue;
    }
    return 1;
}

/* PlanePick maps successive source planes to the selected destination planes. */
static uint32_t color_index_at(const FontEngineAmigaStrikeView *view, uint32_t source_bit, uint32_t y)
{
    uint32_t destination, source = 0u;
    uint32_t color = view->plane_on_off & ~view->plane_pick;
    for (destination = 0u; destination < 8u; ++destination) {
        uint32_t offset;
        if ((view->plane_pick & (1u << destination)) == 0u)
            continue;
        offset = view->plane_offsets[source++] + y * view->modulo + source_bit / 8u;
        if ((view->code[offset] & (0x80u >> (source_bit & 7u))) != 0u)
            color |= 1u << destination;
    }
    return color;
}

static int parse_font_header(FontEngineAmigaStrikeView *view)
{
    const unsigned char *code = view->code;
    uint32_t first, last, glyph, decoded_pixels = 0u;
    uint16_t nominal_width, modulo;
    uint8_t style, font_flags;
    uint32_t bitmap_offset, location_offset, spacing_offset, kerning_offset;
    if (view->code_length < 110u || code[0] != 0x70u || code[2] != 0x4eu || code[3] != 0x75u ||
        read_be16(code, 18u) != 0x0f80u || code[12] != 12u)
        return 0;
    view->height = read_be16(code, 78u);
    style = code[80u];
    font_flags = code[81u];
    nominal_width = read_be16(code, 82u);
    view->baseline = read_be16(code, 84u);
    first = code[90u];
    last = code[91u];
    bitmap_offset = read_be32(code, 92u);
    modulo = read_be16(code, 96u);
    location_offset = read_be32(code, 98u);
    spacing_offset = read_be32(code, 102u);
    kerning_offset = read_be32(code, 106u);
    if ((style & 0x80u) != 0u || (font_flags & 0x04u) != 0u || view->height == 0u ||
        view->height > AMIGA_MAX_METRIC || nominal_width == 0u || nominal_width > AMIGA_MAX_METRIC ||
        (uint32_t)view->baseline > view->height || first > last || modulo == 0u ||
        modulo > AMIGA_MAX_MODULO || last - first + 1u > AMIGA_MAX_GLYPHS)
        return 0;
    view->nominal_width = nominal_width;
    view->first_character = first;
    view->last_character = last;
    view->bitmap_offset = bitmap_offset;
    view->modulo = modulo;
    view->location_offset = location_offset;
    view->spacing_offset = spacing_offset;
    view->kerning_offset = kerning_offset;
    view->glyph_count = last - first + 1u;
    view->format =
        (style & 0x40u) != 0u ? FONT_ENGINE_AMIGA_STRIKE_COLOR : FONT_ENGINE_AMIGA_STRIKE_MONO;
    view->fixed_width = (font_flags & 0x20u) == 0u;
    view->foreground_palette_index = UINT32_MAX;
    {
        uint32_t name_length;
        for (name_length = 0u; name_length < 32u && code[26u + name_length] != 0u; ++name_length) {
        }
        view->name_length = name_length;
        if (name_length == 0u) {
            static const unsigned char fallback[] = "Amiga bitmap font";
            view->name_length = (uint32_t)sizeof(fallback) - 1u;
            memcpy(view->name, fallback, view->name_length);
        } else {
            memcpy(view->name, code + 26u, name_length);
        }
    }
    if (!validate_tables(view))
        return 0;
    if (view->format == FONT_ENGINE_AMIGA_STRIKE_COLOR && !parse_color_extension(view))
        return 0;
    for (glyph = 0u; glyph < view->glyph_count; ++glyph) {
        uint32_t location = read_be32(code, view->location_offset + glyph * 4u);
        uint32_t bit_offset = location >> 16;
        uint32_t width = location & 0xffffu;
        uint32_t pixels = width * view->height;
        int32_t advance, bearing_x;
        if (width > AMIGA_MAX_METRIC || bit_offset + width > view->modulo * 8u ||
            pixels > AMIGA_MAX_BYTES - decoded_pixels)
            return 0;
        decoded_pixels += pixels;
        advance = !view->fixed_width && view->spacing_offset != 0u
                      ? (int16_t)read_be16(code, view->spacing_offset + glyph * 2u)
                      : (int32_t)view->nominal_width;
        bearing_x =
            view->kerning_offset != 0u ? (int16_t)read_be16(code, view->kerning_offset + glyph * 2u) : 0;
        if (advance < -(int32_t)AMIGA_MAX_METRIC || advance > (int32_t)AMIGA_MAX_METRIC ||
            bearing_x < -(int32_t)AMIGA_MAX_METRIC || bearing_x > (int32_t)AMIGA_MAX_METRIC)
            return 0;
    }
    if (view->format == FONT_ENGINE_AMIGA_STRIKE_COLOR) {
        uint32_t glyph_index;
        for (glyph_index = 0u; glyph_index < view->glyph_count; ++glyph_index) {
            uint32_t location = read_be32(code, view->location_offset + glyph_index * 4u);
            uint32_t bit_offset = location >> 16;
            uint32_t width = location & 0xffffu;
            uint32_t x, y;
            for (y = 0u; y < view->height; ++y) {
                for (x = 0u; x < width; ++x) {
                    uint32_t source_bit = bit_offset + x;
                    uint32_t color_index = color_index_at(view, source_bit, y);
                    if (color_index < view->low_color || color_index > view->high_color)
                        return 0;
                }
            }
        }
    }
    return 1;
}

FontEngineStatus font_engine_open_amiga_strike(const unsigned char *bytes, uint32_t byte_count,
                                                      FontEngineAmigaStrikeView **out_view)
{
    FontEngineAmigaStrikeView *view;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 48u || byte_count > AMIGA_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineAmigaStrikeView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (!fe_amiga_locate_hunk_code(bytes, byte_count, &view->code, &view->code_length) ||
        !parse_font_header(view)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_amiga_strike(FontEngineAmigaStrikeView *view)
{
    free(view);
}

FontEngineStatus font_engine_amiga_strike_info(const FontEngineAmigaStrikeView *view,
                                                      FontEngineAmigaBitmapStrikeInfo *out_info)
{
    FontEngineAmigaBitmapStrikeInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.format = view->format;
    info.glyph_count = view->glyph_count;
    info.pixel_height = view->height;
    info.nominal_width = view->nominal_width;
    info.fixed_width = view->fixed_width;
    info.first_codepoint = view->first_character;
    info.last_codepoint = view->last_character;
    info.ascent = view->baseline;
    info.descent = (int32_t)(view->height - (uint32_t)view->baseline);
    info.palette_count = view->palette_count;
    info.foreground_palette_index = view->foreground_palette_index;
    memcpy(info.palette, view->palette, sizeof(info.palette));
    info.name_length = view->name_length;
    memcpy(info.name, view->name, view->name_length);
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_amiga_strike_glyph(const FontEngineAmigaStrikeView *view,
                                                       uint32_t index, FontEngineAmigaGlyphInfo *out_info,
                                                       unsigned char *pixels, uint32_t capacity,
                                                       uint32_t *out_required)
{
    FontEngineAmigaGlyphInfo info;
    uint32_t location, bit_offset, width, required, x, y;
    int32_t advance, bearing_x;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    location = read_be32(view->code, view->location_offset + index * 4u);
    bit_offset = location >> 16;
    width = location & 0xffffu;
    required = width * view->height;
    advance = !view->fixed_width && view->spacing_offset != 0u
                  ? (int16_t)read_be16(view->code, view->spacing_offset + index * 2u)
                  : (int32_t)view->nominal_width;
    bearing_x =
        view->kerning_offset != 0u ? (int16_t)read_be16(view->code, view->kerning_offset + index * 2u) : 0;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.index = index;
    info.codepoint = view->first_character + index;
    info.required_pixel_count = required;
    info.width = (int32_t)width;
    info.height = (int32_t)view->height;
    info.bearing_x = bearing_x;
    info.bearing_y = view->baseline;
    info.advance = advance;
    *out_info = info;
    *out_required = required;
    if (required == 0u)
        return FONT_ENGINE_OK;
    if (pixels == 0 || capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    for (y = 0u; y < view->height; ++y) {
        for (x = 0u; x < width; ++x) {
            uint32_t source_bit = bit_offset + x;
            unsigned char value = 0u;
            if (view->format == FONT_ENGINE_AMIGA_STRIKE_COLOR) {
                uint32_t color_index = color_index_at(view, source_bit, y);
                value = (unsigned char)(color_index - view->low_color);
            } else {
                uint32_t offset = view->bitmap_offset + y * view->modulo + source_bit / 8u;
                value = (view->code[offset] & (0x80u >> (source_bit & 7u))) != 0u ? 255u : 0u;
            }
            pixels[y * width + x] = value;
        }
    }
    return FONT_ENGINE_OK;
}
