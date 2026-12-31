#include "fontengine/reader/WindowsFntReader.h"
#include "fontengine/reader/WindowsFntReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define WINDOWS_FNT_MAX_BYTES (64u * 1024u * 1024u)
#define WINDOWS_FNT_DFF_FIXED 0x0001u
#define WINDOWS_FNT_DFF_PROPORTIONAL 0x0002u
#define WINDOWS_FNT_DFF_ABCFIXED 0x0004u
#define WINDOWS_FNT_DFF_ABCPROPORTIONAL 0x0008u
#define WINDOWS_FNT_DFF_1COLOR 0x0010u
#define WINDOWS_FNT_DFF_COLOR_MASK 0x00e0u
#define WINDOWS_FNT_DFF_KNOWN_MASK 0x00ffu
#define WINDOWS_FNT_DFF_ABC_MASK (WINDOWS_FNT_DFF_ABCFIXED | WINDOWS_FNT_DFF_ABCPROPORTIONAL)

static uint16_t read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int header_size(uint32_t version, uint32_t *size)
{
    if (version == 0x0100u)
        *size = 117u;
    else if (version == 0x0200u)
        *size = 118u;
    else if (version == 0x0300u)
        *size = 148u;
    else
        return 0;
    return 1;
}

static int within(uint32_t offset, uint32_t length, uint32_t limit)
{
    return offset <= limit && length <= limit - offset;
}

static int has_terminated_string(const unsigned char *bytes, uint32_t offset, uint32_t limit)
{
    if (offset >= limit)
        return 0;
    while (offset < limit) {
        if (bytes[offset++] == 0u)
            return 1;
    }
    return 0;
}

static int validate_vector_streams(const FontEngineWindowsFntView *view)
{
    uint32_t i;
    uint32_t coordinate_bytes = view->pixel_height > 128u || view->maximum_width > 128u ? 2u : 1u;
    for (i = 0u; i < view->glyph_count; ++i) {
        uint32_t pos = view->offsets[i];
        uint32_t end = i + 1u < view->glyph_count ? view->offsets[i + 1u] : view->final_offset;
        while (pos < end) {
            if (coordinate_bytes == 1u) {
                int dx = (int)(signed char)view->bytes[pos++];
                if (dx == -128)
                    continue;
                if (pos >= end)
                    return 0;
                ++pos;
            } else {
                int dx;
                if (end - pos < 2u)
                    return 0;
                dx = (int)(int16_t)read_le16(view->bytes + pos);
                pos += 2u;
                if (dx == -32768)
                    continue;
                if (end - pos < 2u)
                    return 0;
                pos += 2u;
            }
        }
    }
    return 1;
}

static int validate_glyphs(FontEngineWindowsFntView *view, uint32_t table_offset)
{
    uint32_t i, version = view->format_version, count = view->glyph_count;
    uint32_t height = view->pixel_height, mono = (view->pitch_and_family & 1u) == 0u;
    if ((view->type & 1u) != 0u) {
        uint32_t data_length, previous_relative = 0u;
        uint32_t entry_size = mono ? 2u : 4u;
        uint32_t table_count = count + 1u;
        if (view->bits_offset > view->declared_size ||
            !within(table_offset, table_count * entry_size, view->declared_size))
            return 0;
        data_length = view->declared_size - view->bits_offset;
        for (i = 0u; i < table_count; ++i) {
            uint32_t entry = table_offset + i * entry_size;
            uint32_t relative = read_le16(view->bytes + entry);
            if (relative > data_length || (i != 0u && relative < previous_relative))
                return 0;
            previous_relative = relative;
            if (i < count) {
                view->offsets[i] = view->bits_offset + relative;
                view->widths[i] = mono ? view->pixel_width : read_le16(view->bytes + entry + 2u);
            }
            view->final_offset = view->bits_offset + relative;
        }
        return validate_vector_streams(view);
    }
    if (version == 0x0100u && mono) {
        uint32_t width = view->pixel_width != 0u ? view->pixel_width : 8u;
        uint64_t final_bit;
        if (view->width_bytes == 0u || width > view->width_bytes * 8u)
            return 0;
        for (i = 0u; i < count; ++i) {
            view->widths[i] = width;
            view->offsets[i] = view->bits_offset * 8u + i * width;
        }
        final_bit =
            (uint64_t)view->offsets[count - 1u] + (uint64_t)(height - 1u) * view->width_bytes * 8u + width;
        return final_bit <= (uint64_t)view->declared_size * 8u;
    }
    if (version == 0x0100u) {
        uint32_t offsets[WINDOWS_FNT_MAX_GLYPHS + 1u];
        if (!within(table_offset, (count + 1u) * 2u, view->declared_size))
            return 0;
        for (i = 0u; i <= count; ++i)
            offsets[i] = read_le16(view->bytes + table_offset + i * 2u);
        for (i = 0u; i < count; ++i) {
            if (offsets[i + 1u] < offsets[i])
                return 0;
            view->widths[i] = offsets[i + 1u] - offsets[i];
            if (view->widths[i] == 0u)
                view->widths[i] = 1u;
            view->offsets[i] = view->bits_offset * 8u + offsets[i];
            if (view->widths[i] > view->width_bytes * 8u ||
                (uint64_t)view->offsets[i] + (uint64_t)(height - 1u) * view->width_bytes * 8u +
                        view->widths[i] >
                    (uint64_t)view->declared_size * 8u)
                return 0;
        }
        return 1;
    }
    if (version == 0x0200u) {
        if (!within(table_offset, count * 4u, view->declared_size))
            return 0;
        for (i = 0u; i < count; ++i) {
            uint32_t entry = table_offset + i * 4u;
            uint32_t width = read_le16(view->bytes + entry);
            uint32_t offset = read_le16(view->bytes + entry + 2u);
            uint32_t size = ((width + 7u) / 8u) * height;
            if (width > 4096u || offset < view->bits_offset || !within(offset, size, view->declared_size))
                return 0;
            view->widths[i] = width;
            view->offsets[i] = offset;
        }
        return 1;
    }
    if (version == 0x0300u && view->color_depth != 0u) {
        /* Microsoft Terminal writes DFF_1COLOR with six-byte legacy entries. */
        if (view->color_depth == 1u && view->color_table == 0u &&
            view->bits_offset >= table_offset &&
            view->bits_offset - table_offset < count * 20u)
            view->color_depth = 0u;
        else
            return fe_windows_fnt_validate_color(view, table_offset);
    }
    if (version == 0x0300u) {
        uint32_t abc = (view->glyph_format_flags & WINDOWS_FNT_DFF_ABC_MASK) != 0u;
        uint32_t entry_size = abc ? 18u : 6u;
        if (!within(table_offset, count * entry_size, view->declared_size))
            return 0;
        for (i = 0u; i < count; ++i) {
            uint32_t entry = table_offset + i * entry_size;
            uint32_t width = read_le16(view->bytes + entry);
            uint32_t offset = read_le32(view->bytes + entry + 2u);
            uint32_t size = ((width + 7u) / 8u) * height;
            if (width > 4096u || offset < view->bits_offset || !within(offset, size, view->declared_size))
                return 0;
            view->widths[i] = width;
            view->offsets[i] = offset;
            if ((view->glyph_format_flags & WINDOWS_FNT_DFF_ABCFIXED) != 0u) {
                int32_t a_space = (int16_t)read_le16(view->bytes + 122u);
                uint32_t b_space = read_le16(view->bytes + 124u);
                int32_t c_space = (int16_t)read_le16(view->bytes + 126u);
                view->bearings_x[i] = (double)a_space;
                view->advances[i] = (double)a_space + (double)b_space + (double)c_space;
            } else if (abc) {
                int32_t a_space = (int32_t)read_le32(view->bytes + entry + 6u);
                int32_t b_space = (int32_t)read_le32(view->bytes + entry + 10u);
                int32_t c_space = (int32_t)read_le32(view->bytes + entry + 14u);
                if (b_space < 0)
                    return 0;
                view->bearings_x[i] = (double)a_space / 65536.0;
                view->advances[i] = ((double)a_space + (double)b_space + (double)c_space) / 65536.0;
            } else {
                view->bearings_x[i] = 0.0;
                view->advances[i] = (double)(width != 0u ? width : view->average_width);
            }
        }
        return 1;
    }
    return 0;
}

FontEngineStatus font_engine_open_windows_fnt(const unsigned char *bytes, uint32_t byte_count,
                                                     FontEngineWindowsFntView **out_view)
{
    FontEngineWindowsFntView *view;
    uint32_t header, device_offset, face_offset, i;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 117u || byte_count > WINDOWS_FNT_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEngineWindowsFntView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->format_version = read_le16(bytes);
    if (!header_size(view->format_version, &header))
        goto invalid;
    view->declared_size = read_le32(bytes + 2u);
    if (view->declared_size < header || view->declared_size > byte_count)
        goto invalid;
    view->type = read_le16(bytes + 66u);
    /* The high byte is device-defined only for device-realized fonts. */
    if ((view->type & 0x007au) != 0u || ((view->type & 0xff00u) != 0u && (view->type & 0x0080u) == 0u))
        goto invalid;
    /* An absolute bitmap address cannot be dereferenced in a file view. */
    if ((view->type & 0x0004u) != 0u)
        goto unsupported;
    view->ascent = read_le16(bytes + 74u);
    view->pixel_width = read_le16(bytes + 86u);
    view->pixel_height = read_le16(bytes + 88u);
    view->pitch_and_family = bytes[90];
    view->average_width = read_le16(bytes + 91u);
    view->maximum_width = read_le16(bytes + 93u);
    view->first = bytes[95];
    view->last = bytes[96];
    view->default_offset = bytes[97];
    view->break_offset = bytes[98];
    view->character_set = bytes[85];
    view->width_bytes = read_le16(bytes + 99u);
    device_offset = read_le32(bytes + 101u);
    face_offset = read_le32(bytes + 105u);
    view->bits_offset = read_le32(bytes + 113u);
    if (view->format_version == 0x0300u) {
        uint32_t pitch_flags;
        view->glyph_format_flags = read_le32(bytes + 118u);
        pitch_flags = view->glyph_format_flags & (WINDOWS_FNT_DFF_FIXED | WINDOWS_FNT_DFF_PROPORTIONAL |
                                                  WINDOWS_FNT_DFF_ABCFIXED | WINDOWS_FNT_DFF_ABCPROPORTIONAL);
        if ((view->glyph_format_flags & ~WINDOWS_FNT_DFF_KNOWN_MASK) != 0u ||
            (pitch_flags != WINDOWS_FNT_DFF_FIXED && pitch_flags != WINDOWS_FNT_DFF_PROPORTIONAL &&
             pitch_flags != WINDOWS_FNT_DFF_ABCFIXED && pitch_flags != WINDOWS_FNT_DFF_ABCPROPORTIONAL))
            goto invalid;
        switch (view->glyph_format_flags & (WINDOWS_FNT_DFF_1COLOR | WINDOWS_FNT_DFF_COLOR_MASK)) {
        case 0u: break;
        case 0x0010u: view->color_depth = 1u; break;
        case 0x0020u: view->color_depth = 4u; break;
        case 0x0040u: view->color_depth = 8u; break;
        case 0x0080u: view->color_depth = 32u; break;
        default: goto invalid;
        }
        view->color_table = read_le32(bytes + 128u);
    }
    if (view->pixel_height == 0u || view->pixel_height > 4096u || view->last < view->first ||
        face_offset < header || face_offset >= view->declared_size ||
        !has_terminated_string(bytes, face_offset, view->declared_size) ||
        (device_offset != 0u &&
         (device_offset < header || !has_terminated_string(bytes, device_offset, view->declared_size))) ||
        view->bits_offset >= view->declared_size || view->ascent > 32768u)
        goto invalid;
    view->glyph_count = view->last - view->first + 1u;
    for (i = face_offset; i < view->declared_size && bytes[i] != 0u; ++i) {
        if (view->face_name_length + 1u >= FONT_ENGINE_READER_NAME_CAPACITY)
            break;
        view->face_name[view->face_name_length++] = bytes[i];
    }
    if (!validate_glyphs(view, header))
        goto invalid;
    *out_view = view;
    return FONT_ENGINE_OK;
unsupported:
    free(view);
    return FONT_ENGINE_UNSUPPORTED;
invalid:
    free(view);
    return FONT_ENGINE_INVALID_FONT;
}

void font_engine_close_windows_fnt(FontEngineWindowsFntView *view)
{
    free(view);
}

FontEngineStatus font_engine_windows_fnt_info(const FontEngineWindowsFntView *view,
                                                     FontEngineWindowsFntInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->format_version = view->format_version;
    out_info->color_depth = view->color_depth;
    out_info->has_color_table = view->color_table != 0u;
    out_info->glyph_count = view->glyph_count;
    out_info->first_codepoint = view->first;
    out_info->last_codepoint = view->last;
    out_info->default_codepoint = view->first + view->default_offset;
    out_info->break_codepoint = view->first + view->break_offset;
    out_info->character_set = view->character_set;
    out_info->fixed_width = (view->pitch_and_family & 1u) == 0u;
    out_info->pixel_width = (int32_t)view->pixel_width;
    out_info->pixel_height = (int32_t)view->pixel_height;
    out_info->ascent = (int32_t)view->ascent;
    out_info->descent = view->pixel_height > view->ascent ? (int32_t)(view->pixel_height - view->ascent) : 0;
    out_info->face_name_length = view->face_name_length;
    memcpy(out_info->face_name, view->face_name, view->face_name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_windows_fnt_glyph(const FontEngineWindowsFntView *view,
                                                      uint32_t codepoint,
                                                      FontEngineWindowsFntGlyphInfo *out_info,
                                                      unsigned char *pixels, uint32_t capacity,
                                                      uint32_t *out_required)
{
    uint32_t index, width, height, count, x, y, offset;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((view->type & 1u) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (codepoint < view->first || codepoint > view->last)
        return FONT_ENGINE_NOT_FOUND;
    index = codepoint - view->first;
    width = view->widths[index];
    height = view->color_depth != 0u ? view->heights[index] : view->pixel_height;
    count = width * height;
    *out_required = count;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = codepoint;
    out_info->required_pixel_count = count;
    out_info->width = (int32_t)width;
    out_info->height = (int32_t)height;
    out_info->bearing_y = (int32_t)view->ascent;
    out_info->bearing_x_exact = view->bearings_x[index];
    out_info->advance_exact =
        view->color_depth != 0u ||
            (view->format_version == 0x0300u && (view->glyph_format_flags & WINDOWS_FNT_DFF_ABC_MASK) != 0u)
            ? view->advances[index]
            : (double)(width != 0u ? width
                                   : (view->pixel_width != 0u ? view->pixel_width : view->average_width));
    out_info->bearing_x =
        (int32_t)(out_info->bearing_x_exact + (out_info->bearing_x_exact >= 0.0 ? 0.5 : -0.5));
    out_info->advance = (int32_t)(out_info->advance_exact + (out_info->advance_exact >= 0.0 ? 0.5 : -0.5));
    if (capacity < count || (count != 0u && pixels == 0))
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (count != 0u && view->color_depth > 1u)
        return FONT_ENGINE_UNSUPPORTED;
    if (count != 0u && view->color_depth == 1u) {
        fe_windows_fnt_decode_color(view, index, pixels, 0);
        return FONT_ENGINE_OK;
    }
    if (count != 0u)
        memset(pixels, 0, count);
    for (y = 0u; y < height; ++y) {
        for (x = 0u; x < width; ++x) {
            uint32_t byte_offset, bit;
            if (view->format_version == 0x0100u) {
                uint32_t bit_offset = view->offsets[index] + y * view->width_bytes * 8u + x;
                byte_offset = bit_offset >> 3;
                bit = bit_offset & 7u;
            } else {
                uint32_t byte_column = x >> 3;
                byte_offset = view->offsets[index] + byte_column * height + y;
                bit = x & 7u;
            }
            if (byte_offset >= view->declared_size)
                return FONT_ENGINE_INVALID_FONT;
            offset = y * width + x;
            if ((view->bytes[byte_offset] & (0x80u >> bit)) != 0u)
                pixels[offset] = 255u;
        }
    }
    return FONT_ENGINE_OK;
}
