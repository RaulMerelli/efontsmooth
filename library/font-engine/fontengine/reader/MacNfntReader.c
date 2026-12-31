#include "fontengine/reader/MacNfntReader.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define MAC_NFNT_HEADER_SIZE 26u
#define MAC_NFNT_MAX_BYTES (64u * 1024u * 1024u)
#define MAC_NFNT_MAX_DIMENSION 4096u
#define MAC_NFNT_INFO_BASE_SIZE ((uint32_t)offsetof(FontEngineMacNfntInfo, font_type))
#define MAC_NFNT_GLYPH_BASE_SIZE ((uint32_t)offsetof(FontEngineMacNfntGlyphInfo, advance_8_8))
#define MAC_NFNT_FIXED_WIDTH 0x2000u
#define MAC_NFNT_HAS_IMAGE_HEIGHT 0x0001u
#define MAC_NFNT_HAS_GLYPH_WIDTH 0x0002u
#define MAC_NFNT_HAS_COLOR_TABLE 0x0080u
#define MAC_NFNT_COLOR_COUNT 256u
#define MAC_NFNT_COLOR_PRESENT_BYTES (MAC_NFNT_COLOR_COUNT / 8u)

typedef struct MacNfntMetrics {
    uint32_t glyph_count;
    uint32_t maximum_width;
    uint32_t first_character;
    uint32_t last_character;
    uint32_t bitmap_offset;
    uint32_t location_offset;
    uint32_t width_offset;
    uint32_t row_words;
    uint32_t row_bytes;
    uint32_t bits_per_pixel;
    uint32_t rect_width;
    uint32_t rect_height;
    uint32_t font_type;
    uint32_t glyph_width_offset;
    uint32_t image_height_offset;
    int32_t kern_max;
    int32_t ascent;
    int32_t descent;
} MacNfntMetrics;

struct FontEngineMacNfntView {
    const unsigned char *bytes;
    uint32_t byte_count;
    MacNfntMetrics metrics;
    uint32_t color_rgba[MAC_NFNT_COLOR_COUNT];
    unsigned char color_present[MAC_NFNT_COLOR_PRESENT_BYTES];
    uint32_t color_count;
};

static uint16_t read_be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int32_t read_be_signed16(const unsigned char *p)
{
    const uint32_t value = read_be16(p);
    return value >= 0x8000u ? (int32_t)value - 65536 : (int32_t)value;
}

static int range_fits(uint64_t offset, uint64_t length, uint32_t total)
{
    return offset <= total && length <= (uint64_t)total - offset;
}

static FontEngineStatus parse_header(const unsigned char *bytes, uint32_t byte_count,
                                        MacNfntMetrics *metrics)
{
    uint32_t font_type;
    uint32_t location_entries;
    uint64_t bitmap_bytes;
    uint64_t location_bytes;
    uint64_t width_offset_words;
    uint64_t width_offset;
    uint32_t i;
    uint32_t previous_location = 0u;

    if (bytes == 0 || metrics == 0 || byte_count < MAC_NFNT_HEADER_SIZE || byte_count > MAC_NFNT_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    font_type = read_be16(bytes);
    metrics->font_type = font_type;
    metrics->first_character = read_be16(bytes + 2u);
    metrics->last_character = read_be16(bytes + 4u);
    metrics->maximum_width = read_be16(bytes + 6u);
    metrics->kern_max = read_be_signed16(bytes + 8u);
    metrics->rect_width = read_be16(bytes + 12u);
    metrics->rect_height = read_be16(bytes + 14u);
    metrics->ascent = read_be16(bytes + 18u);
    metrics->descent = read_be16(bytes + 20u);
    metrics->row_words = read_be16(bytes + 24u);
    if (((font_type & 0xb000u) != 0x9000u && (font_type & 0xb000u) != 0xb000u) ||
        (font_type & 0x0c70u) != 0u || metrics->first_character > metrics->last_character ||
        metrics->rect_width == 0u || metrics->rect_height == 0u ||
        metrics->rect_width > MAC_NFNT_MAX_DIMENSION || metrics->rect_height > MAC_NFNT_MAX_DIMENSION ||
        metrics->ascent > MAC_NFNT_MAX_DIMENSION || metrics->descent > MAC_NFNT_MAX_DIMENSION ||
        metrics->row_words == 0u ||
        metrics->row_words * 16u < metrics->rect_width * (1u << ((font_type >> 2) & 3u)))
        return FONT_ENGINE_INVALID_FONT;
    metrics->bits_per_pixel = 1u << ((font_type >> 2) & 3u);
    metrics->glyph_count = metrics->last_character - metrics->first_character + 1u;
    /* Include the missing glyph and the final bitmap location. */
    location_entries = metrics->glyph_count + 2u;
    metrics->row_bytes = metrics->row_words * 2u;
    metrics->bitmap_offset = MAC_NFNT_HEADER_SIZE;
    bitmap_bytes = (uint64_t)metrics->row_bytes * metrics->rect_height;
    metrics->location_offset = metrics->bitmap_offset + (uint32_t)bitmap_bytes;
    location_bytes = (uint64_t)location_entries * 2u;
    width_offset_words = read_be16(bytes + 16u);
    if (read_be_signed16(bytes + 10u) > 0)
        width_offset_words |= (uint64_t)(uint16_t)read_be16(bytes + 10u) << 16;
    width_offset = 16u + width_offset_words * 2u;
    if (!range_fits(metrics->bitmap_offset, bitmap_bytes, byte_count) ||
        !range_fits(metrics->location_offset, location_bytes, byte_count) ||
        width_offset < (uint64_t)metrics->location_offset + location_bytes ||
        !range_fits(width_offset, (uint64_t)(metrics->glyph_count + 1u) * 2u, byte_count) ||
        width_offset > 0xffffffffu)
        return FONT_ENGINE_INVALID_FONT;
    metrics->width_offset = (uint32_t)width_offset;
    metrics->glyph_width_offset = metrics->width_offset + (uint32_t)location_bytes;
    metrics->image_height_offset = metrics->glyph_width_offset;
    if ((font_type & (MAC_NFNT_HAS_GLYPH_WIDTH | MAC_NFNT_HAS_IMAGE_HEIGHT)) != 0u &&
        !range_fits(width_offset, location_bytes, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    if ((font_type & MAC_NFNT_HAS_GLYPH_WIDTH) != 0u) {
        const uint64_t optional_table_bytes = location_bytes;
        if (!range_fits(metrics->glyph_width_offset, (uint64_t)(metrics->glyph_count + 1u) * 2u, byte_count) ||
            ((font_type & MAC_NFNT_HAS_IMAGE_HEIGHT) != 0u &&
             !range_fits(metrics->glyph_width_offset, optional_table_bytes, byte_count)))
            return FONT_ENGINE_INVALID_FONT;
        metrics->image_height_offset += (uint32_t)optional_table_bytes;
    }
    /* Some Apple strikes omit the final unused word in the last optional table. */
    if ((font_type & MAC_NFNT_HAS_IMAGE_HEIGHT) != 0u &&
        !range_fits(metrics->image_height_offset, (uint64_t)(metrics->glyph_count + 1u) * 2u, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    for (i = 0u; i < location_entries; ++i) {
        const uint32_t location = read_be16(bytes + metrics->location_offset + i * 2u);
        if (location < previous_location || location > metrics->row_words * 16u ||
            location % metrics->bits_per_pixel != 0u)
            return FONT_ENGINE_INVALID_FONT;
        previous_location = location;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_mac_nfnt(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineMacNfntView **out_view)
{
    return font_engine_open_mac_nfnt_with_color_table(bytes, byte_count, 0, 0u, out_view);
}

FontEngineStatus font_engine_open_mac_nfnt_with_color_table(const unsigned char *bytes,
                                                                   uint32_t byte_count,
                                                                   const unsigned char *color_table_bytes,
                                                                   uint32_t color_table_byte_count,
                                                                   FontEngineMacNfntView **out_view)
{
    FontEngineMacNfntView *view;
    FontEngineStatus status;
    uint32_t entry_count = 0u;
    uint32_t index;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if ((color_table_bytes == 0 && color_table_byte_count != 0u) ||
        (color_table_bytes != 0 && color_table_byte_count == 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEngineMacNfntView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = parse_header(bytes, byte_count, &view->metrics);
    if (status != FONT_ENGINE_OK) {
        free(view);
        return status;
    }
    if (color_table_bytes != 0) {
        const uint32_t maximum_entries = 1u << view->metrics.bits_per_pixel;
        if ((view->metrics.font_type & MAC_NFNT_HAS_COLOR_TABLE) == 0u || color_table_byte_count < 16u ||
            read_be16(color_table_bytes + 4u) != 0u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        entry_count = (uint32_t)read_be16(color_table_bytes + 6u) + 1u;
        if (entry_count > maximum_entries || color_table_byte_count != 8u + entry_count * 8u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        for (index = 0u; index < entry_count; ++index) {
            const unsigned char *entry = color_table_bytes + 8u + index * 8u;
            const uint32_t value = read_be16(entry);
            const uint32_t red = read_be16(entry + 2u);
            const uint32_t green = read_be16(entry + 4u);
            const uint32_t blue = read_be16(entry + 6u);
            if (value >= maximum_entries ||
                (view->color_present[value >> 3] & (unsigned char)(1u << (value & 7u))) != 0u) {
                free(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            view->color_rgba[value] = (((red * 255u + 32767u) / 65535u) << 24) |
                                      (((green * 255u + 32767u) / 65535u) << 16) |
                                      (((blue * 255u + 32767u) / 65535u) << 8) | 0xffu;
            view->color_present[value >> 3] |= (unsigned char)(1u << (value & 7u));
            ++view->color_count;
        }
    }
    if (color_table_bytes == 0 && color_table_byte_count == 0u) {
        /* Missing fctb entries use the foreground/background rules at draw time. */
    } else if (color_table_bytes == 0) {
        free(view);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    if (color_table_bytes == 0 && (view->metrics.font_type & MAC_NFNT_HAS_COLOR_TABLE) != 0u) {
        /* The specification permits an absent fctb; all indices then use the default ramp. */
    }
    view->bytes = bytes;
    view->byte_count = byte_count;
    *out_view = view;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_nfnt_color_table(const FontEngineMacNfntView *view, uint32_t *rgba,
                                                         uint32_t rgba_capacity, unsigned char *present,
                                                         uint32_t present_capacity, uint32_t *out_count)
{
    if (view == 0 || rgba == 0 || present == 0 || out_count == 0 || rgba_capacity < MAC_NFNT_COLOR_COUNT ||
        present_capacity < MAC_NFNT_COLOR_PRESENT_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memcpy(rgba, view->color_rgba, sizeof(view->color_rgba));
    memcpy(present, view->color_present, sizeof(view->color_present));
    *out_count = view->color_count;
    return FONT_ENGINE_OK;
}

void font_engine_close_mac_nfnt(FontEngineMacNfntView *view)
{
    free(view);
}

FontEngineStatus font_engine_mac_nfnt_info(const FontEngineMacNfntView *view,
                                                  FontEngineMacNfntInfo *out_info)
{
    FontEngineMacNfntInfo info;
    uint32_t output_size;
    if (view == 0 || out_info == 0 || out_info->struct_size < MAC_NFNT_INFO_BASE_SIZE)
        return FONT_ENGINE_INVALID_ARGUMENT;
    output_size = out_info->struct_size < sizeof(info) ? out_info->struct_size : (uint32_t)sizeof(info);
    memset(&info, 0, sizeof(info));
    info.struct_size = output_size;
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.glyph_count = view->metrics.glyph_count;
    info.first_character = view->metrics.first_character;
    info.last_character = view->metrics.last_character;
    info.cell_width = (int32_t)view->metrics.rect_width;
    info.cell_height = (int32_t)view->metrics.rect_height;
    info.ascent = view->metrics.ascent;
    info.descent = view->metrics.descent;
    info.font_type = view->metrics.font_type;
    info.pixel_depth = view->metrics.bits_per_pixel;
    info.has_image_height_table = (view->metrics.font_type & MAC_NFNT_HAS_IMAGE_HEIGHT) != 0u;
    info.has_glyph_width_table = (view->metrics.font_type & MAC_NFNT_HAS_GLYPH_WIDTH) != 0u;
    info.has_color_table = (view->metrics.font_type & MAC_NFNT_HAS_COLOR_TABLE) != 0u;
    memcpy(out_info, &info, output_size);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_nfnt_glyph(const FontEngineMacNfntView *view, uint32_t index,
                                                   FontEngineMacNfntGlyphInfo *out_info,
                                                   unsigned char *pixels, uint32_t capacity,
                                                   uint32_t *out_required)
{
    const MacNfntMetrics *m;
    const unsigned char *bytes;
    FontEngineMacNfntGlyphInfo info;
    uint32_t start;
    uint32_t end;
    uint32_t width;
    uint32_t required;
    uint16_t packed;
    uint32_t x, y;
    int32_t left_bearing;
    uint32_t packed_bearing;
    uint32_t output_size;
    uint32_t first_row = 0u;
    uint32_t image_rows;

    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < MAC_NFNT_GLYPH_BASE_SIZE)
        return FONT_ENGINE_INVALID_ARGUMENT;
    output_size = out_info->struct_size < sizeof(info) ? out_info->struct_size : (uint32_t)sizeof(info);
    m = &view->metrics;
    if (index >= m->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    bytes = view->bytes;
    packed = read_be16(bytes + m->width_offset + index * 2u);
    if (packed == 0xffffu)
        return FONT_ENGINE_NOT_FOUND;
    start = read_be16(bytes + m->location_offset + index * 2u);
    end = read_be16(bytes + m->location_offset + (index + 1u) * 2u);
    if ((end - start) % m->bits_per_pixel != 0u)
        return FONT_ENGINE_INVALID_FONT;
    width = (end - start) / m->bits_per_pixel;
    if (width > m->rect_width || width > MAC_NFNT_MAX_DIMENSION)
        return FONT_ENGINE_INVALID_FONT;
    required = width * m->rect_height;
    packed_bearing = packed >> 8;
    left_bearing = (int32_t)packed_bearing + m->kern_max;
    image_rows = m->rect_height;
    if ((m->font_type & MAC_NFNT_HAS_IMAGE_HEIGHT) != 0u) {
        const uint16_t height_entry = read_be16(bytes + m->image_height_offset + index * 2u);
        if (height_entry == 0xffffu) {
            first_row = 0u;
            image_rows = 0u;
        } else {
            first_row = height_entry >> 8;
            image_rows = height_entry & 0xffu;
        }
        if (first_row > m->rect_height || image_rows > m->rect_height - first_row)
            return FONT_ENGINE_INVALID_FONT;
    }
    memset(&info, 0, sizeof(info));
    info.struct_size = output_size;
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.codepoint = m->first_character + index;
    info.required_pixel_count = required;
    info.width = (int32_t)width;
    info.height = (int32_t)m->rect_height;
    info.bearing_x = left_bearing;
    info.bearing_y = m->ascent;
    info.advance_8_8 = (m->font_type & MAC_NFNT_HAS_GLYPH_WIDTH) != 0u
                           ? read_be16(bytes + m->glyph_width_offset + index * 2u)
                           : ((m->font_type & MAC_NFNT_FIXED_WIDTH) != 0u
                                  ? m->maximum_width : (uint32_t)(packed & 0xffu)) << 8;
    info.advance = (int32_t)(info.advance_8_8 >> 8);
    info.image_first_row = first_row;
    info.image_row_count = image_rows;
    info.pixel_depth = m->bits_per_pixel;
    memcpy(out_info, &info, output_size);
    *out_required = required;
    if (required == 0u)
        return FONT_ENGINE_OK;
    if (pixels == 0 || capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(pixels, 0, required);
    for (y = 0u; y < m->rect_height; ++y) {
        for (x = 0u; x < width; ++x) {
            const uint32_t source_bit = start + x * m->bits_per_pixel;
            uint32_t sample = 0u;
            uint32_t bit;
            for (bit = 0u; bit < m->bits_per_pixel; ++bit) {
                const uint32_t position = source_bit + bit;
                const unsigned char source = bytes[m->bitmap_offset + y * m->row_bytes + position / 8u];
                sample = (sample << 1) | ((source >> (7u - (position & 7u))) & 1u);
            }
            pixels[y * width + x] = (unsigned char)((sample * 255u) / ((1u << m->bits_per_pixel) - 1u));
        }
    }
    return FONT_ENGINE_OK;
}
