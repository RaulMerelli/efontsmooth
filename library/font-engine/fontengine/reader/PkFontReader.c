#include "fontengine/reader/PkFontReader.h"

#include <stdlib.h>
#include <string.h>

#define PK_MAX_BYTES (64u * 1024u * 1024u)
#define PK_MAX_GLYPHS 65536u
#define PK_MAX_PIXELS (64u * 1024u * 1024u)
#define PK_MAX_DIMENSION 4096u

typedef struct PkGlyph {
    uint32_t codepoint, pixel_offset, pixel_count;
    int32_t width, height, bearing_x, bearing_y, advance;
} PkGlyph;

struct FontEnginePkView {
    uint32_t glyph_count, glyph_capacity, pixel_count, pixel_capacity;
    uint32_t design_size, checksum, horizontal_ppp, vertical_ppp, comment_length;
    unsigned char comment[FONT_ENGINE_READER_NAME_CAPACITY];
    PkGlyph *glyphs;
    unsigned char *pixels;
};

typedef struct PkBits {
    const unsigned char *bytes;
    uint32_t begin, end, position;
} PkBits;

static uint32_t be_value(const unsigned char *p, uint32_t count)
{
    uint32_t value = 0u, i;
    for (i = 0u; i < count; ++i)
        value = (value << 8) | p[i];
    return value;
}

static int read_be(const unsigned char *bytes, uint32_t limit, uint32_t *position, uint32_t count,
                   uint32_t *out)
{
    if (count == 0u || count > 4u || *position > limit || count > limit - *position)
        return 0;
    *out = be_value(bytes + *position, count);
    *position += count;
    return 1;
}

static int reserve_glyphs(FontEnginePkView *view)
{
    uint32_t capacity;
    PkGlyph *grown;
    if (view->glyph_count < view->glyph_capacity)
        return 1;
    if (view->glyph_capacity >= PK_MAX_GLYPHS)
        return 0;
    capacity = view->glyph_capacity == 0u ? 64u : view->glyph_capacity * 2u;
    if (capacity > PK_MAX_GLYPHS)
        capacity = PK_MAX_GLYPHS;
    grown = (PkGlyph *)realloc(view->glyphs, (size_t)capacity * sizeof(*grown));
    if (grown == 0)
        return 0;
    view->glyphs = grown;
    view->glyph_capacity = capacity;
    return 1;
}

static int reserve_pixels(FontEnginePkView *view, uint32_t needed)
{
    uint32_t capacity;
    unsigned char *grown;
    if (needed <= view->pixel_capacity)
        return 1;
    if (needed > PK_MAX_PIXELS)
        return 0;
    capacity = view->pixel_capacity == 0u ? 4096u : view->pixel_capacity;
    while (capacity < needed) {
        if (capacity > PK_MAX_PIXELS / 2u) {
            capacity = PK_MAX_PIXELS;
            break;
        }
        capacity *= 2u;
    }
    grown = (unsigned char *)realloc(view->pixels, capacity);
    if (grown == 0)
        return 0;
    view->pixels = grown;
    view->pixel_capacity = capacity;
    return 1;
}

static int next_bit(PkBits *bits, uint32_t *value)
{
    uint32_t byte, shift;
    if (bits->position >= bits->end)
        return 0;
    byte = bits->position >> 3;
    shift = 7u - (bits->position & 7u);
    *value = (bits->bytes[byte] >> shift) & 1u;
    ++bits->position;
    return 1;
}

static int next_nibble(PkBits *bits, uint32_t *value)
{
    uint32_t byte, shift;
    if (bits->position > bits->end || 4u > bits->end - bits->position)
        return 0;
    byte = bits->position >> 3;
    shift = (bits->position & 4u) != 0u ? 0u : 4u;
    *value = (bits->bytes[byte] >> shift) & 15u;
    bits->position += 4u;
    return 1;
}

static int packed_value(PkBits *bits, uint32_t dyn_f, uint32_t *value)
{
    uint32_t first, zeros = 0u, result, i, n, decoded;
    if (!next_nibble(bits, &first))
        return 0;
    if (first == 0u) {
        do {
            if (!next_nibble(bits, &first) || ++zeros > 8u)
                return 0;
        } while (first == 0u);
        result = first;
        for (i = 0u; i < zeros; ++i) {
            if (!next_nibble(bits, &n) || result > (UINT32_MAX >> 4))
                return 0;
            result = (result << 4) | n;
        }
        decoded = result + (13u - dyn_f) * 16u + dyn_f;
        if (decoded <= 15u || decoded > 0x7fffffffu)
            return 0;
        *value = decoded - 15u;
        return 1;
    }
    if (first <= dyn_f) {
        *value = first;
        return 1;
    }
    if (first < 14u) {
        if (!next_nibble(bits, &n))
            return 0;
        *value = (first - dyn_f - 1u) * 16u + n + dyn_f + 1u;
        return 1;
    }
    return 0;
}

static int packed_number(PkBits *bits, uint32_t dyn_f, uint32_t *repeat, uint32_t *value)
{
    uint32_t nibble;
    if (!next_nibble(bits, &nibble))
        return 0;
    if (nibble < 14u) {
        bits->position -= 4u;
        return packed_value(bits, dyn_f, value);
    }
    if (*repeat != 0u)
        return 0;
    *repeat = 1u;
    if (nibble == 14u && !packed_value(bits, dyn_f, repeat))
        return 0;
    return packed_number(bits, dyn_f, repeat, value);
}

static int decode_raster(const unsigned char *bytes, uint32_t begin, uint32_t end, uint32_t width,
                         uint32_t height, uint32_t dyn_f, uint32_t black_first, unsigned char *pixels)
{
    PkBits bits;
    uint32_t total = width * height, pixel = 0u, black = black_first, repeated = 0u;
    uint32_t i;
    bits.bytes = bytes;
    bits.begin = begin * 8u;
    bits.position = begin * 8u;
    bits.end = end * 8u;
    if (total == 0u)
        return begin == end;
    memset(pixels, 0, total);
    if (dyn_f == 14u) {
        for (pixel = 0u; pixel < total; ++pixel) {
            uint32_t bit;
            if (!next_bit(&bits, &bit))
                return 0;
            pixels[pixel] = bit != 0u ? 255u : 0u;
        }
    } else {
        pixel = 0u;
        while (pixel < total) {
            uint32_t repeat = 0u, run = 0u;
            if (!packed_number(&bits, dyn_f, &repeat, &run) || run == 0u || run > total - pixel)
                return 0;
            if (repeat != 0u) {
                if (repeated != 0u)
                    return 0;
                repeated = repeat;
            }
            for (i = 0u; i < run; ++i) {
                if (black != 0u)
                    pixels[pixel] = 255u;
                ++pixel;
                if (pixel % width == 0u && repeated != 0u) {
                    uint32_t row = pixel / width - 1u, repeat_row;
                    if (repeated > height - row - 1u)
                        return 0;
                    for (repeat_row = 1u; repeat_row <= repeated; ++repeat_row)
                        memcpy(pixels + (row + repeat_row) * width, pixels + row * width, width);
                    pixel += repeated * width;
                    repeated = 0u;
                }
            }
            black = !black;
        }
    }
    while ((bits.position & 7u) != 0u) {
        uint32_t bit;
        if (!next_bit(&bits, &bit) || bit != 0u)
            return 0;
    }
    return bits.position == bits.end;
}

static int32_t signed_value(uint32_t value, uint32_t bytes)
{
    uint32_t bits = bytes * 8u, sign;
    if (bits == 32u)
        return (int32_t)value;
    sign = 1u << (bits - 1u);
    return (int32_t)((value ^ sign) - sign);
}

static int parse_pk(const unsigned char *bytes, uint32_t byte_count, FontEnginePkView *view)
{
    uint32_t pos = 0u, value, comment_length;
    int saw_post = 0;
    if (byte_count < 3u || bytes[0] != 247u || bytes[1] != 89u)
        return 0;
    pos = 2u;
    if (!read_be(bytes, byte_count, &pos, 1u, &comment_length) || comment_length > byte_count - pos)
        return 0;
    view->comment_length = comment_length < FONT_ENGINE_READER_NAME_CAPACITY
                               ? comment_length
                               : FONT_ENGINE_READER_NAME_CAPACITY - 1u;
    memcpy(view->comment, bytes + pos, view->comment_length);
    pos += comment_length;
    if (!read_be(bytes, byte_count, &pos, 4u, &view->design_size) ||
        !read_be(bytes, byte_count, &pos, 4u, &view->checksum) ||
        !read_be(bytes, byte_count, &pos, 4u, &view->horizontal_ppp) ||
        !read_be(bytes, byte_count, &pos, 4u, &view->vertical_ppp))
        return 0;
    while (pos < byte_count) {
        uint32_t command, flag, form, dyn_f, packet_length, code, tfm, advance;
        uint32_t width, height, hoff, voff, packet_end, signed_bytes, advance_px;
        if (!read_be(bytes, byte_count, &pos, 1u, &command))
            return 0;
        if (command == 245u) {
            saw_post = 1;
            while (pos < byte_count)
                if (!read_be(bytes, byte_count, &pos, 1u, &value) || value != 246u)
                    return 0;
            break;
        }
        if (command == 246u)
            continue;
        if (command >= 240u && command <= 243u) {
            if (!read_be(bytes, byte_count, &pos, command - 239u, &value) || value > byte_count - pos)
                return 0;
            pos += value;
            continue;
        }
        if (command == 244u) {
            if (!read_be(bytes, byte_count, &pos, 4u, &value))
                return 0;
            continue;
        }
        if (command >= 247u || view->glyph_count >= PK_MAX_GLYPHS)
            return 0;
        flag = command;
        dyn_f = flag >> 4;
        form = flag & 7u;
        if (form <= 3u) {
            uint32_t low;
            if (!read_be(bytes, byte_count, &pos, 1u, &low) || !read_be(bytes, byte_count, &pos, 1u, &code))
                return 0;
            packet_length = form * 256u + low;
            packet_end = pos + packet_length;
            signed_bytes = 1u;
            if (!read_be(bytes, byte_count, &pos, 3u, &tfm) ||
                !read_be(bytes, byte_count, &pos, 1u, &advance) ||
                !read_be(bytes, byte_count, &pos, 1u, &width) ||
                !read_be(bytes, byte_count, &pos, 1u, &height) ||
                !read_be(bytes, byte_count, &pos, 1u, &hoff) || !read_be(bytes, byte_count, &pos, 1u, &voff))
                return 0;
            advance_px = advance;
        } else if (form <= 6u) {
            uint32_t low;
            if (!read_be(bytes, byte_count, &pos, 2u, &low) || !read_be(bytes, byte_count, &pos, 1u, &code))
                return 0;
            packet_length = (form - 4u) * 65536u + low;
            packet_end = pos + packet_length;
            signed_bytes = 2u;
            if (!read_be(bytes, byte_count, &pos, 3u, &tfm) ||
                !read_be(bytes, byte_count, &pos, 2u, &advance) ||
                !read_be(bytes, byte_count, &pos, 2u, &width) ||
                !read_be(bytes, byte_count, &pos, 2u, &height) ||
                !read_be(bytes, byte_count, &pos, 2u, &hoff) || !read_be(bytes, byte_count, &pos, 2u, &voff))
                return 0;
            advance_px = advance;
        } else {
            if (!read_be(bytes, byte_count, &pos, 4u, &packet_length) ||
                !read_be(bytes, byte_count, &pos, 4u, &code))
                return 0;
            if (packet_length > byte_count - pos)
                return 0;
            packet_end = pos + packet_length;
            signed_bytes = 4u;
            if (!read_be(bytes, byte_count, &pos, 4u, &tfm) ||
                !read_be(bytes, byte_count, &pos, 4u, &advance) ||
                !read_be(bytes, byte_count, &pos, 4u, &value) ||
                !read_be(bytes, byte_count, &pos, 4u, &width) ||
                !read_be(bytes, byte_count, &pos, 4u, &height) ||
                !read_be(bytes, byte_count, &pos, 4u, &hoff) || !read_be(bytes, byte_count, &pos, 4u, &voff))
                return 0;
            advance_px = (uint32_t)(((int64_t)(int32_t)advance + 32768) >> 16);
        }
        (void)tfm;
        if (packet_end < pos || packet_end > byte_count || width > PK_MAX_DIMENSION ||
            height > PK_MAX_DIMENSION || (uint64_t)width * height > 16u * 1024u * 1024u ||
            width * height > PK_MAX_PIXELS - view->pixel_count)
            return 0;
        if (!reserve_glyphs(view) || !reserve_pixels(view, view->pixel_count + width * height))
            return -1;
        {
            PkGlyph *glyph = &view->glyphs[view->glyph_count];
            glyph->codepoint = code;
            glyph->width = (int32_t)width;
            glyph->height = (int32_t)height;
            glyph->bearing_x = -signed_value(hoff, signed_bytes);
            glyph->bearing_y = signed_value(voff, signed_bytes);
            glyph->advance = (int32_t)advance_px;
            glyph->pixel_offset = view->pixel_count;
            glyph->pixel_count = width * height;
            if (!decode_raster(bytes, pos, packet_end, width, height, dyn_f, (flag & 8u) != 0u,
                               view->pixels != 0 ? view->pixels + view->pixel_count : 0))
                return 0;
            view->pixel_count += glyph->pixel_count;
            ++view->glyph_count;
        }
        pos = packet_end;
    }
    return saw_post && view->glyph_count != 0u;
}

FontEngineStatus font_engine_open_pk(const unsigned char *bytes, uint32_t byte_count,
                                            FontEnginePkView **out_view)
{
    FontEnginePkView *view;
    int parsed;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u || byte_count > PK_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEnginePkView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    parsed = parse_pk(bytes, byte_count, view);
    if (parsed <= 0) {
        font_engine_close_pk(view);
        return parsed < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_pk(FontEnginePkView *view)
{
    if (view != 0) {
        free(view->glyphs);
        free(view->pixels);
        free(view);
    }
}

FontEngineStatus font_engine_pk_info(const FontEnginePkView *view, FontEnginePkInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->design_size = view->design_size;
    out_info->checksum = view->checksum;
    out_info->horizontal_pixels_per_point = view->horizontal_ppp;
    out_info->vertical_pixels_per_point = view->vertical_ppp;
    out_info->comment_length = view->comment_length;
    memcpy(out_info->comment, view->comment, view->comment_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pk_glyph(const FontEnginePkView *view, uint32_t codepoint,
                                             FontEnginePkGlyphInfo *out_info, unsigned char *pixels,
                                             uint32_t capacity, uint32_t *out_required)
{
    uint32_t i;
    const PkGlyph *glyph = 0;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (i = 0u; i < view->glyph_count; ++i)
        if (view->glyphs[i].codepoint == codepoint) {
            glyph = &view->glyphs[i];
            break;
        }
    if (glyph == 0)
        return FONT_ENGINE_NOT_FOUND;
    *out_required = glyph->pixel_count;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = glyph->codepoint;
    out_info->required_pixel_count = glyph->pixel_count;
    out_info->width = glyph->width;
    out_info->height = glyph->height;
    out_info->bearing_x = glyph->bearing_x;
    out_info->bearing_y = glyph->bearing_y;
    out_info->advance = glyph->advance;
    if (capacity < glyph->pixel_count || (glyph->pixel_count != 0u && pixels == 0))
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (glyph->pixel_count != 0u)
        memcpy(pixels, view->pixels + glyph->pixel_offset, glyph->pixel_count);
    return FONT_ENGINE_OK;
}
