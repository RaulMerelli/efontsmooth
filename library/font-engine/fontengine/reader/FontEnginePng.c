#include "fontengine/reader/FontEnginePng.h"
#include "fontengine/reader/ZlibInflate.h"

#include <stdlib.h>
#include <string.h>

#define PNG_MAX_BYTES 268435456u
#define PNG_MAX_DIMENSION 32767u

static uint32_t png_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int png_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static uint32_t png_crc(const unsigned char *bytes, uint32_t length)
{
    static const uint32_t table[16] = {0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
                                       0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
                                       0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
                                       0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu};
    uint32_t crc = 0xffffffffu;
    uint32_t index;
    for (index = 0u; index < length; ++index) {
        crc ^= bytes[index];
        crc = (crc >> 4) ^ table[crc & 15u];
        crc = (crc >> 4) ^ table[crc & 15u];
    }
    return crc ^ 0xffffffffu;
}

static unsigned char png_paeth(unsigned char left, unsigned char above, unsigned char upper_left)
{
    int p = (int)left + (int)above - (int)upper_left;
    int pa = p - (int)left;
    int pb = p - (int)above;
    int pc = p - (int)upper_left;
    if (pa < 0)
        pa = -pa;
    if (pb < 0)
        pb = -pb;
    if (pc < 0)
        pc = -pc;
    if (pa <= pb && pa <= pc)
        return left;
    return pb <= pc ? above : upper_left;
}

static int png_unfilter(unsigned char *rows, uint32_t row_bytes, uint32_t height, uint32_t filter_bpp)
{
    uint32_t y;
    for (y = 0u; y < height; ++y) {
        unsigned char *encoded_row = rows + (size_t)y * (row_bytes + 1u);
        unsigned char *row = encoded_row + 1u;
        unsigned char *previous = y == 0 ? 0 : encoded_row - row_bytes;
        uint32_t x;
        if (encoded_row[0] > 4u)
            return 0;
        for (x = 0u; x < row_bytes; ++x) {
            unsigned char left = x < filter_bpp ? 0u : row[x - filter_bpp];
            unsigned char above = previous == 0 ? 0u : previous[x];
            unsigned char upper_left = previous == 0 || x < filter_bpp ? 0u : previous[x - filter_bpp];
            unsigned char predictor = 0u;
            if (encoded_row[0] == 1u)
                predictor = left;
            else if (encoded_row[0] == 2u)
                predictor = above;
            else if (encoded_row[0] == 3u)
                predictor = (unsigned char)(((unsigned int)left + above) / 2u);
            else if (encoded_row[0] == 4u)
                predictor = png_paeth(left, above, upper_left);
            row[x] = (unsigned char)(row[x] + predictor);
        }
    }
    return 1;
}

static int png_valid_depth(unsigned char color_type, unsigned char bit_depth)
{
    if (color_type == 0)
        return bit_depth == 1u || bit_depth == 2u || bit_depth == 4u || bit_depth == 8u || bit_depth == 16u;
    if (color_type == 2u || color_type == 4u || color_type == 6u)
        return bit_depth == 8u || bit_depth == 16u;
    return color_type == 3u && (bit_depth == 1u || bit_depth == 2u || bit_depth == 4u || bit_depth == 8u);
}

static uint32_t png_sample(const unsigned char *row, uint32_t sample_index, unsigned char bit_depth)
{
    uint32_t bit_offset, byte_offset;
    if (bit_depth == 16u) {
        byte_offset = sample_index * 2u;
        return ((uint32_t)row[byte_offset] << 8) | row[byte_offset + 1u];
    }
    if (bit_depth == 8u)
        return row[sample_index];
    bit_offset = sample_index * bit_depth;
    byte_offset = bit_offset >> 3;
    return (row[byte_offset] >> (8u - bit_depth - (bit_offset & 7u))) & ((1u << bit_depth) - 1u);
}

static unsigned char png_scale_sample(uint32_t sample, unsigned char bit_depth)
{
    uint32_t maximum = bit_depth == 16u ? 65535u : (1u << bit_depth) - 1u;
    return (unsigned char)((sample * 255u + maximum / 2u) / maximum);
}

static int png_pixel(const unsigned char *row, uint32_t x, unsigned char color_type, unsigned char bit_depth,
                     const unsigned char *palette, uint32_t palette_length, const unsigned char *transparency,
                     uint32_t transparency_length, unsigned char *destination)
{
    uint32_t sample0, sample1, sample2, sample3;
    if (color_type == 0) {
        sample0 = png_sample(row, x, bit_depth);
        destination[0] = destination[1] = destination[2] = png_scale_sample(sample0, bit_depth);
        destination[3] =
            transparency_length == 2u && sample0 == (((uint32_t)transparency[0] << 8) | transparency[1])
                ? 0u
                : 0xffu;
    } else if (color_type == 2u) {
        sample0 = png_sample(row, x * 3u, bit_depth);
        sample1 = png_sample(row, x * 3u + 1u, bit_depth);
        sample2 = png_sample(row, x * 3u + 2u, bit_depth);
        destination[0] = png_scale_sample(sample0, bit_depth);
        destination[1] = png_scale_sample(sample1, bit_depth);
        destination[2] = png_scale_sample(sample2, bit_depth);
        destination[3] = transparency_length == 6u &&
                                 sample0 == (((uint32_t)transparency[0] << 8) | transparency[1]) &&
                                 sample1 == (((uint32_t)transparency[2] << 8) | transparency[3]) &&
                                 sample2 == (((uint32_t)transparency[4] << 8) | transparency[5])
                             ? 0u
                             : 0xffu;
    } else if (color_type == 3u) {
        sample0 = png_sample(row, x, bit_depth);
        if (sample0 >= palette_length / 3u)
            return 0;
        destination[0] = palette[sample0 * 3u];
        destination[1] = palette[sample0 * 3u + 1u];
        destination[2] = palette[sample0 * 3u + 2u];
        destination[3] = sample0 < transparency_length ? transparency[sample0] : 0xffu;
    } else if (color_type == 4u) {
        sample0 = png_sample(row, x * 2u, bit_depth);
        sample1 = png_sample(row, x * 2u + 1u, bit_depth);
        destination[0] = destination[1] = destination[2] = png_scale_sample(sample0, bit_depth);
        destination[3] = png_scale_sample(sample1, bit_depth);
    } else {
        sample0 = png_sample(row, x * 4u, bit_depth);
        sample1 = png_sample(row, x * 4u + 1u, bit_depth);
        sample2 = png_sample(row, x * 4u + 2u, bit_depth);
        sample3 = png_sample(row, x * 4u + 3u, bit_depth);
        destination[0] = png_scale_sample(sample0, bit_depth);
        destination[1] = png_scale_sample(sample1, bit_depth);
        destination[2] = png_scale_sample(sample2, bit_depth);
        destination[3] = png_scale_sample(sample3, bit_depth);
    }
    return 1;
}

static uint32_t png_pass_size(uint32_t length, uint32_t start, uint32_t step)
{
    return length <= start ? 0u : (length - start + step - 1u) / step;
}

void font_engine_png_release(FontEnginePngImage *image)
{
    if (image == 0)
        return;
    free(image->rgba);
    memset(image, 0, sizeof(*image));
}

FontEngineStatus font_engine_png_decode(const unsigned char *bytes, uint32_t byte_count,
                                               FontEnginePngImage *out_image)
{
    static const unsigned char signature[8] = {137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
    static const uint32_t adam_x[7] = {0u, 4u, 0u, 2u, 0u, 1u, 0u};
    static const uint32_t adam_y[7] = {0u, 0u, 4u, 0u, 2u, 0u, 1u};
    static const uint32_t adam_dx[7] = {8u, 8u, 4u, 4u, 2u, 2u, 1u};
    static const uint32_t adam_dy[7] = {8u, 8u, 8u, 4u, 4u, 2u, 2u};
    const unsigned char *palette = 0;
    const unsigned char *transparency = 0;
    unsigned char *compressed = 0;
    unsigned char *scanlines = 0;
    unsigned char *rgba = 0;
    uint32_t compressed_length = 0u, compressed_capacity = 0u;
    uint32_t transparency_length = 0u, palette_length = 0u;
    uint32_t width = 0u, height = 0u, channels = 0u, rgba_bytes = 0u;
    uint32_t raw_bytes = 0u, position = 8u, pass_count, pass_index, scanline_offset = 0u;
    unsigned char color_type = 0u, bit_depth = 0u, interlace = 0u;
    int have_header = 0, have_end = 0, seen_idat = 0, ended_idat = 0;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    if (bytes == 0 || out_image == 0 || byte_count < 8u || byte_count > PNG_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_image, 0, sizeof(*out_image));
    if (memcmp(bytes, signature, sizeof(signature)) != 0)
        return FONT_ENGINE_INVALID_FONT;
    while (position < byte_count) {
        uint32_t length, crc;
        const unsigned char *type, *data;
        if (!png_range(byte_count, position, 12u))
            goto done;
        length = png_u32(bytes + position);
        type = bytes + position + 4u;
        data = type + 4u;
        if (!png_range(byte_count, position + 8u, length) ||
            !png_range(byte_count, position + 8u + length, 4u))
            goto done;
        crc = png_u32(bytes + position + 8u + length);
        if (png_crc(type, length + 4u) != crc)
            goto done;
        if (seen_idat && memcmp(type, "IDAT", 4u) != 0)
            ended_idat = 1;
        if (memcmp(type, "IHDR", 4u) == 0) {
            if (have_header || position != 8u || length != 13u)
                goto done;
            width = png_u32(data);
            height = png_u32(data + 4u);
            bit_depth = data[8];
            color_type = data[9];
            interlace = data[12];
            if (width == 0 || height == 0 || width > PNG_MAX_DIMENSION || height > PNG_MAX_DIMENSION ||
                !png_valid_depth(color_type, bit_depth) || data[10] != 0u || data[11] != 0u || interlace > 1u)
                goto done;
            channels = color_type == 0 || color_type == 3u ? 1u
                       : color_type == 2u                  ? 3u
                       : color_type == 4u                  ? 2u
                                                           : 4u;
            have_header = 1;
        } else if (!have_header) {
            goto done;
        } else if (memcmp(type, "PLTE", 4u) == 0) {
            if (seen_idat || palette != 0 || (color_type == 2u && transparency != 0) || color_type == 0 ||
                color_type == 4u || length == 0 || length > 768u || length % 3u != 0u ||
                (color_type == 3u && length / 3u > (1u << bit_depth)))
                goto done;
            palette = data;
            palette_length = length;
        } else if (memcmp(type, "tRNS", 4u) == 0) {
            if (seen_idat || transparency != 0 || color_type == 4u || color_type == 6u || length > 256u)
                goto done;
            if ((color_type == 0 && length != 2u) || (color_type == 2u && length != 6u) ||
                (color_type == 3u && (palette == 0 || length == 0 || length > palette_length / 3u)))
                goto done;
            transparency = data;
            transparency_length = length;
        } else if (memcmp(type, "IDAT", 4u) == 0) {
            uint32_t needed, capacity;
            unsigned char *replacement;
            if (ended_idat || (color_type == 3u && palette == 0))
                goto done;
            needed = compressed_length + length;
            if (needed < compressed_length || needed > PNG_MAX_BYTES)
                goto done;
            if (needed > compressed_capacity) {
                capacity = compressed_capacity == 0 ? 4096u : compressed_capacity;
                while (capacity < needed) {
                    uint32_t next = capacity > PNG_MAX_BYTES / 2u ? PNG_MAX_BYTES : capacity * 2u;
                    if (next <= capacity) {
                        status = FONT_ENGINE_INVALID_FONT;
                        goto done;
                    }
                    capacity = next;
                }
                replacement = (unsigned char *)realloc(compressed, capacity);
                if (replacement == 0) {
                    status = FONT_ENGINE_OUT_OF_MEMORY;
                    goto done;
                }
                compressed = replacement;
                compressed_capacity = capacity;
            }
            if (length != 0u)
                memcpy(compressed + compressed_length, data, length);
            compressed_length = needed;
            seen_idat = 1;
        } else if (memcmp(type, "IEND", 4u) == 0) {
            if (length != 0u || !seen_idat)
                goto done;
            have_end = 1;
            position += 12u;
            break;
        } else if ((type[0] & 32u) == 0) {
            status = FONT_ENGINE_UNSUPPORTED;
            goto done;
        }
        position += length + 12u;
    }
    if (!have_header || !have_end || compressed_length == 0 || position != byte_count ||
        (color_type == 3u && palette == 0))
        goto done;
    pass_count = interlace == 0 ? 1u : 7u;
    for (pass_index = 0u; pass_index < pass_count; ++pass_index) {
        uint32_t start_x = interlace == 0 ? 0u : adam_x[pass_index];
        uint32_t start_y = interlace == 0 ? 0u : adam_y[pass_index];
        uint32_t step_x = interlace == 0 ? 1u : adam_dx[pass_index];
        uint32_t step_y = interlace == 0 ? 1u : adam_dy[pass_index];
        uint32_t pass_width = png_pass_size(width, start_x, step_x);
        uint32_t pass_height = png_pass_size(height, start_y, step_y);
        uint64_t row_bits, pass_bytes, pass_total;
        if (pass_width == 0 || pass_height == 0)
            pass_width = pass_height = 0u;
        row_bits = (uint64_t)pass_width * channels * bit_depth;
        pass_bytes = (row_bits + 7u) / 8u;
        pass_total = (pass_bytes + 1u) * pass_height;
        if (pass_total > PNG_MAX_BYTES || (uint64_t)raw_bytes + pass_total > PNG_MAX_BYTES) {
            status = FONT_ENGINE_INVALID_FONT;
            goto done;
        }
        raw_bytes += (uint32_t)pass_total;
    }
    if ((uint64_t)width * height * 4u > PNG_MAX_BYTES) {
        status = FONT_ENGINE_INVALID_FONT;
        goto done;
    }
    rgba_bytes = width * height * 4u;
    scanlines = (unsigned char *)malloc(raw_bytes);
    rgba = (unsigned char *)malloc(rgba_bytes);
    if (scanlines == 0 || rgba == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto done;
    }
    if (!fe_zlib_inflate(compressed, compressed_length, scanlines, raw_bytes))
        goto done;
    memset(rgba, 0, rgba_bytes);
    for (pass_index = 0u; pass_index < pass_count; ++pass_index) {
        uint32_t start_x = interlace == 0 ? 0u : adam_x[pass_index];
        uint32_t start_y = interlace == 0 ? 0u : adam_y[pass_index];
        uint32_t step_x = interlace == 0 ? 1u : adam_dx[pass_index];
        uint32_t step_y = interlace == 0 ? 1u : adam_dy[pass_index];
        uint32_t pass_width = png_pass_size(width, start_x, step_x);
        uint32_t pass_height = png_pass_size(height, start_y, step_y);
        uint32_t row_bytes, filter_bpp, y;
        uint64_t pass_total;
        if (pass_width == 0 || pass_height == 0)
            pass_width = pass_height = 0u;
        row_bytes = (uint32_t)(((uint64_t)pass_width * channels * bit_depth + 7u) / 8u);
        filter_bpp = (channels * bit_depth + 7u) / 8u;
        pass_total = (uint64_t)(row_bytes + 1u) * pass_height;
        if (filter_bpp == 0)
            filter_bpp = 1u;
        if (!png_unfilter(scanlines + scanline_offset, row_bytes, pass_height, filter_bpp))
            goto done;
        for (y = 0u; y < pass_height; ++y) {
            const unsigned char *row = scanlines + scanline_offset + (size_t)y * (row_bytes + 1u) + 1u;
            uint32_t x;
            for (x = 0u; x < pass_width; ++x) {
                uint32_t destination_x = start_x + x * step_x;
                uint32_t destination_y = start_y + y * step_y;
                unsigned char *pixel = rgba + ((size_t)destination_y * width + destination_x) * 4u;
                if (!png_pixel(row, x, color_type, bit_depth, palette, palette_length, transparency,
                               transparency_length, pixel))
                    goto done;
            }
        }
        scanline_offset += (uint32_t)pass_total;
    }
    if (scanline_offset != raw_bytes)
        goto done;
    out_image->width = width;
    out_image->height = height;
    out_image->rgba = rgba;
    rgba = 0;
    status = FONT_ENGINE_OK;
done:
    free(compressed);
    free(scanlines);
    free(rgba);
    return status;
}
