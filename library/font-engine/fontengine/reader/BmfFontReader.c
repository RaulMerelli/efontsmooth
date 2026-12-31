#include "fontengine/reader/BmfFontReader.h"
#include "fontengine/reader/BmfFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define BMF_MAX_BYTES (64u * 1024u * 1024u)
#define BMF_MAX_GLYPHS 1114112u

static uint16_t read_le16(const unsigned char *bytes)
{
    return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t read_le32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int range_fits(uint32_t offset, uint32_t length, uint32_t total)
{
    return offset <= total && length <= total - offset;
}

static int valid_scalar(uint32_t value)
{
    return value <= 0x10ffffu && !(value >= 0xd800u && value <= 0xdfffu);
}

static int compare_glyphs(const void *left, const void *right)
{
    const BmfGlyph *a = (const BmfGlyph *)left;
    const BmfGlyph *b = (const BmfGlyph *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    return 0;
}

static int compare_kernings(const void *left, const void *right)
{
    const BmfKerning *a = (const BmfKerning *)left;
    const BmfKerning *b = (const BmfKerning *)right;
    if (a->left < b->left)
        return -1;
    if (a->left > b->left)
        return 1;
    if (a->right < b->right)
        return -1;
    if (a->right > b->right)
        return 1;
    if (a->source_order < b->source_order)
        return -1;
    if (a->source_order > b->source_order)
        return 1;
    return 0;
}

static int append_glyph(FontEngineBmfView *view, uint32_t *capacity, uint32_t codepoint, uint32_t *cursor)
{
    BmfGlyph glyph;
    uint32_t pixels, i, index_bits;
    unsigned char width, height, bearing_x, bearing_bottom, shift;

    if (!range_fits(*cursor, 5u, view->byte_count) || !valid_scalar(codepoint) ||
        view->glyph_count >= BMF_MAX_GLYPHS)
        return 0;
    width = view->bytes[*cursor];
    height = view->bytes[*cursor + 1u];
    bearing_x = view->bytes[*cursor + 2u];
    bearing_bottom = view->bytes[*cursor + 3u];
    shift = view->bytes[*cursor + 4u];
    *cursor += 5u;
    pixels = (uint32_t)width * height;
    if (!range_fits(*cursor, pixels, view->byte_count))
        return 0;
    glyph.codepoint = codepoint;
    glyph.pixel_offset = *cursor;
    glyph.pixel_count = pixels;
    glyph.width = width;
    glyph.height = height;
    glyph.bearing_x = (int8_t)bearing_x;
    glyph.bearing_y = (int8_t)bearing_bottom + height;
    glyph.advance = (int32_t)shift + view->add_space;
    index_bits = 8u - view->alpha_bits;
    for (i = 0u; i < pixels; ++i) {
        unsigned value = view->bytes[*cursor + i];
        unsigned palette_index;
        if (view->alpha_bits == 0u) {
            if (value > view->palette_colors_per_variant)
                return 0;
        } else {
            palette_index = index_bits == 0u ? 0u : value & ((1u << index_bits) - 1u);
            if (view->alpha_bits != 8u && palette_index > view->palette_colors_per_variant)
                return 0;
        }
    }
    if (view->glyph_count == *capacity) {
        uint32_t next_capacity = *capacity == 0u ? 64u : *capacity * 2u;
        BmfGlyph *next;
        if (next_capacity > BMF_MAX_GLYPHS)
            next_capacity = BMF_MAX_GLYPHS;
        next = (BmfGlyph *)realloc(view->glyphs, (size_t)next_capacity * sizeof(*next));
        if (next == 0)
            return -1;
        view->glyphs = next;
        *capacity = next_capacity;
    }
    view->glyphs[view->glyph_count++] = glyph;
    *cursor += pixels;
    return 1;
}

static int read_kerning_count(const unsigned char *bytes, uint32_t cursor, uint32_t byte_count,
                              uint32_t *out_count, uint32_t *out_count_width)
{
    uint32_t remaining;
    uint32_t count;
    if (cursor > byte_count || out_count == 0 || out_count_width == 0)
        return 0;
    remaining = byte_count - cursor;
    if (remaining >= 4u) {
        count = read_le32(bytes + cursor);
        if (count <= (remaining - 4u) / 10u && 4u + count * 10u == remaining) {
            *out_count = count;
            *out_count_width = 4u;
            return 1;
        }
    }
    if (remaining >= 2u) {
        count = read_le16(bytes + cursor);
        if (count <= (remaining - 2u) / 10u && 2u + count * 10u == remaining) {
            *out_count = count;
            *out_count_width = 2u;
            return 1;
        }
    }
    return 0;
}

static FontEngineStatus open_bmf(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineBmfView **out_view)
{
    FontEngineBmfView *view;
    uint32_t cursor, capacity = 0u, index, low_count, high_count = 0u, kerning_count = 0u;
    uint32_t kerning_count_width = 0u, palette_bytes, name_length, palette_variant_count;
    uint32_t palette_colors_per_variant;
    int32_t line_height, ascent, descent, add_space, inner_height;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 18u || byte_count > BMF_MAX_BYTES || bytes[0] != 0xe1u ||
        bytes[1] != 0xe6u || bytes[2] != 0xd5u || bytes[3] != 0x1au ||
        (bytes[4] != 0x11u && bytes[4] != 0x12u))
        return FONT_ENGINE_INVALID_FONT;
    line_height = bytes[5];
    ascent = -(int8_t)bytes[6];
    descent = (int8_t)bytes[7];
    add_space = (int8_t)bytes[8];
    inner_height = -(int8_t)bytes[9];
    palette_variant_count = bytes[4] == 0x12u ? (uint32_t)bytes[13] + 1u : 1u;
    if (bytes[16] % palette_variant_count == 0u)
        palette_colors_per_variant = bytes[16] / palette_variant_count;
    else {
        palette_variant_count = 1u;
        palette_colors_per_variant = bytes[16];
    }
    if (ascent < 0 || descent < 0 || inner_height < 0 || (int64_t)line_height < (int64_t)ascent + descent ||
        bytes[10] > bytes[16] + 1u || bytes[11] > palette_colors_per_variant ||
        (bytes[4] == 0x11u && read_le32(bytes + 12u) != 0u) ||
        (bytes[4] == 0x12u && (bytes[12] > 8u || read_le16(bytes + 14u) != 0u)))
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineBmfView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->format_version = bytes[4];
    view->alpha_bits = bytes[4] == 0x12u ? bytes[12] : 0u;
    view->palette_size = bytes[16];
    view->palette_variant_count = palette_variant_count;
    view->palette_colors_per_variant = palette_colors_per_variant;
    view->line_height = line_height;
    view->ascent = ascent;
    view->descent = descent;
    view->add_space = add_space;
    cursor = 17u;
    palette_bytes = view->palette_size * 3u;
    if (!range_fits(cursor, palette_bytes + 1u, byte_count)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < view->palette_size; ++index) {
        uint32_t red_value = bytes[cursor + index * 3u];
        uint32_t green_value = bytes[cursor + index * 3u + 1u];
        uint32_t blue_value = bytes[cursor + index * 3u + 2u];
        uint32_t red, green, blue;
        if (red_value > 63u || green_value > 63u || blue_value > 63u) {
            if (view->alpha_bits != 8u) {
                free(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (red_value > 63u)
                red_value = 63u;
            if (green_value > 63u)
                green_value = 63u;
            if (blue_value > 63u)
                blue_value = 63u;
        }
        red = red_value * 255u / 63u;
        green = green_value * 255u / 63u;
        blue = blue_value * 255u / 63u;
        view->palette_rgba[index] = 0xff000000u | (red << 16) | (green << 8) | blue;
    }
    cursor += palette_bytes;
    name_length = bytes[cursor++];
    if (!range_fits(cursor, name_length + 2u, byte_count)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->name_length = name_length;
    if (view->name_length >= FONT_ENGINE_READER_NAME_CAPACITY)
        view->name_length = FONT_ENGINE_READER_NAME_CAPACITY - 1u;
    memcpy(view->name, bytes + cursor, view->name_length);
    if (view->name_length == 0u) {
        static const unsigned char default_name[] = "ByteMap Font";
        view->name_length = (uint32_t)(sizeof(default_name) - 1u);
        memcpy(view->name, default_name, view->name_length);
    }
    cursor += name_length;
    low_count = read_le16(bytes + cursor);
    cursor += 2u;
    if (low_count > 256u) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < low_count; ++index) {
        uint32_t codepoint;
        int result;
        if (!range_fits(cursor, 1u, byte_count)) {
            free(view->glyphs);
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        codepoint = bytes[cursor++];
        result = append_glyph(view, &capacity, codepoint, &cursor);
        if (result <= 0) {
            free(view->glyphs);
            free(view);
            return result < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
        }
    }
    if (view->format_version == 0x12u) {
        if (!range_fits(cursor, 4u, byte_count)) {
            free(view->glyphs);
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        high_count = read_le32(bytes + cursor);
        cursor += 4u;
        if (high_count > BMF_MAX_GLYPHS - view->glyph_count) {
            free(view->glyphs);
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        for (index = 0u; index < high_count; ++index) {
            uint32_t codepoint;
            int result;
            if (!range_fits(cursor, 4u, byte_count)) {
                free(view->glyphs);
                free(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            codepoint = read_le32(bytes + cursor);
            cursor += 4u;
            if (codepoint < 0x80u) {
                free(view->glyphs);
                free(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            result = append_glyph(view, &capacity, codepoint, &cursor);
            if (result <= 0) {
                free(view->glyphs);
                free(view);
                return result < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
            }
        }
        if (cursor != byte_count) {
            if (!read_kerning_count(bytes, cursor, byte_count, &kerning_count, &kerning_count_width)) {
                free(view->glyphs);
                free(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            cursor += kerning_count_width;
        }
        if (kerning_count != 0u) {
            view->kernings = (BmfKerning *)calloc(kerning_count, sizeof(*view->kernings));
            if (view->kernings == 0) {
                free(view->glyphs);
                free(view);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            for (index = 0u; index < kerning_count; ++index) {
                view->kernings[index].left = read_le32(bytes + cursor);
                view->kernings[index].right = read_le32(bytes + cursor + 4u);
                view->kernings[index].adjustment = (int16_t)read_le16(bytes + cursor + 8u);
                view->kernings[index].source_order = index;
                if (!valid_scalar(view->kernings[index].left) || !valid_scalar(view->kernings[index].right)) {
                    free(view->kernings);
                    free(view->glyphs);
                    free(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                cursor += 10u;
            }
            view->kerning_count = kerning_count;
            qsort(view->kernings, view->kerning_count, sizeof(*view->kernings), compare_kernings);
            if (view->kerning_count > 1u) {
                uint32_t source_index = 0u, write_index = 0u;
                while (source_index < view->kerning_count) {
                    BmfKerning pair = view->kernings[source_index];
                    while (source_index + 1u < view->kerning_count &&
                           view->kernings[source_index + 1u].left == pair.left &&
                           view->kernings[source_index + 1u].right == pair.right) {
                        ++source_index;
                        pair = view->kernings[source_index];
                    }
                    view->kernings[write_index++] = pair;
                    ++source_index;
                }
                view->kerning_count = write_index;
            }
        }
    }
    if (view->glyph_count == 0u || cursor != byte_count) {
        free(view->kernings);
        free(view->glyphs);
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    qsort(view->glyphs, view->glyph_count, sizeof(*view->glyphs), compare_glyphs);
    for (index = 1u; index < view->glyph_count; ++index) {
        if (view->glyphs[index - 1u].codepoint == view->glyphs[index].codepoint) {
            free(view->kernings);
            free(view->glyphs);
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

static void close_bmf(FontEngineBmfView *view)
{
    if (view != 0) {
        free(view->glyphs);
        free(view->kernings);
        free(view);
    }
}

static FontEngineStatus bmf_info(const FontEngineBmfView *view, FontEngineBmfInfo *out_info)
{
    uint32_t caller_size;
    uint32_t write_size;
    if (view == 0 || out_info == 0 || out_info->struct_size < FONT_ENGINE_BMF_INFO_BASE_SIZE)
        return FONT_ENGINE_INVALID_ARGUMENT;
    caller_size = out_info->struct_size;
    write_size = caller_size < sizeof(*out_info) ? caller_size : (uint32_t)sizeof(*out_info);
    memset(out_info, 0, write_size);
    out_info->struct_size = caller_size;
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->format_version = view->format_version;
    out_info->glyph_count = view->glyph_count;
    out_info->alpha_bits = view->alpha_bits;
    out_info->palette_size = view->palette_size;
    out_info->kerning_count = view->kerning_count;
    out_info->line_height = view->line_height;
    out_info->ascent = view->ascent;
    out_info->descent = view->descent;
    out_info->add_space = view->add_space;
    out_info->name_length = view->name_length;
    memcpy(out_info->name, view->name, view->name_length);
    memcpy(out_info->palette_argb, view->palette_rgba, view->palette_size * sizeof(uint32_t));
    if (caller_size >= sizeof(*out_info)) {
        out_info->palette_variant_count = view->palette_variant_count;
        out_info->palette_colors_per_variant = view->palette_colors_per_variant;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus bmf_glyph(const FontEngineBmfView *view, uint32_t codepoint,
                                     FontEngineBmfGlyphInfo *out_info, unsigned char *samples,
                                     uint32_t capacity, uint32_t *out_required)
{
    uint32_t low = 0u, high;
    const BmfGlyph *glyph;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    high = view->glyph_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->glyphs[middle].codepoint < codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low >= view->glyph_count || view->glyphs[low].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[low];
    *out_required = glyph->pixel_count;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = codepoint;
    out_info->required_sample_count = glyph->pixel_count;
    out_info->width = glyph->width;
    out_info->height = glyph->height;
    out_info->bearing_x = glyph->bearing_x;
    out_info->bearing_y = glyph->bearing_y;
    out_info->advance = glyph->advance;
    if (glyph->pixel_count == 0u)
        return FONT_ENGINE_OK;
    if (samples == 0 || capacity < glyph->pixel_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memcpy(samples, view->bytes + glyph->pixel_offset, glyph->pixel_count);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_bmf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineBmfView **out_view)
{
    return open_bmf(bytes, byte_count, out_view);
}

void font_engine_close_bmf(FontEngineBmfView *view)
{
    close_bmf(view);
}

FontEngineStatus font_engine_bmf_info(const FontEngineBmfView *view, FontEngineBmfInfo *out_info)
{
    return bmf_info(view, out_info);
}

FontEngineStatus font_engine_bmf_glyph(const FontEngineBmfView *view, uint32_t codepoint,
                                              FontEngineBmfGlyphInfo *out_info, unsigned char *samples,
                                              uint32_t capacity, uint32_t *out_required)
{
    return bmf_glyph(view, codepoint, out_info, samples, capacity, out_required);
}
