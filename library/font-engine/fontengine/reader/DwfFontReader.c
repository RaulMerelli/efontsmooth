#include "fontengine/reader/DwfFontReader.h"
#include "fontengine/reader/DwfFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define DWF_HEADER_SIZE 84u
#define DWF_MAX_BYTES (64u * 1024u * 1024u)
#define DWF_MAX_DIMENSION 4096u

uint16_t fe_dwf_read_le16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] | ((uint16_t)bytes[offset + 1u] << 8));
}

uint32_t fe_dwf_read_le32(const unsigned char *bytes, uint32_t offset)
{
    return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1u] << 8) |
           ((uint32_t)bytes[offset + 2u] << 16) | ((uint32_t)bytes[offset + 3u] << 24);
}

int32_t fe_dwf_read_signed_le16(const unsigned char *bytes, uint32_t offset)
{
    const uint32_t value = fe_dwf_read_le16(bytes, offset);
    return value < 0x8000u ? (int32_t)value : (int32_t)value - 0x10000;
}

int32_t fe_dwf_read_signed8(const unsigned char *bytes, uint32_t offset)
{
    const uint32_t value = bytes[offset];
    return value < 0x80u ? (int32_t)value : (int32_t)value - 0x100;
}

int fe_dwf_range_fits(uint64_t offset, uint64_t length, uint32_t byte_count)
{
    return offset <= byte_count && length <= (uint64_t)byte_count - offset;
}

int fe_dwf_add_glyph(DwfParsedFont *font, const DwfGlyphRecord *glyph)
{
    uint32_t index;
    if (font == 0 || glyph == 0 || font->glyph_count >= 256u)
        return 0;
    index = font->glyph_count;
    while (index != 0u && font->glyphs[index - 1u].codepoint > glyph->codepoint) {
        font->glyphs[index] = font->glyphs[index - 1u];
        --index;
    }
    font->glyphs[index] = *glyph;
    ++font->glyph_count;
    if (font->glyph_count == 1u) {
        font->first_codepoint = glyph->codepoint;
        font->last_codepoint = glyph->codepoint;
    } else {
        if (glyph->codepoint < font->first_codepoint)
            font->first_codepoint = glyph->codepoint;
        if (glyph->codepoint > font->last_codepoint)
            font->last_codepoint = glyph->codepoint;
    }
    return 1;
}

static int terminal_dwf_identity(const unsigned char *bytes, uint32_t byte_count)
{
    static const unsigned char prefix[] = "-DEC-Terminal-";
    const uint32_t name_length = fe_dwf_read_le16(bytes, 6u);
    if (byte_count < 0x60u || name_length < sizeof(prefix) - 1u || name_length > byte_count - 0x60u ||
        fe_dwf_read_le32(bytes, 0x44u) != 0u || fe_dwf_read_le32(bytes, 0x4cu) != 253u)
        return 0;
    return memcmp(bytes + 0x60u, prefix, sizeof(prefix) - 1u) == 0;
}

static int has_dwf_property(const unsigned char *bytes, uint32_t byte_count, const char *property)
{
    const size_t length = strlen(property);
    uint32_t i;
    for (i = 0x60u; i < byte_count && length <= byte_count - i; ++i)
        if (memcmp(bytes + i, property, length) == 0)
            return 1;
    return 0;
}

static int parse_font(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *font)
{
    int compx10;
    if (terminal_dwf_identity(bytes, byte_count))
        return fe_dwf_parse_terminal(bytes, byte_count, font);
    /* A declared X11 index uses a last character code in the header, not a count. */
    if (bytes[0x54u] >= 4u && bytes[0x54u] <= 6u && fe_dwf_parse_legacy(bytes, byte_count, font)) {
        /* The DEC cursor font has an ownership property instead of a public-domain property. */
        if (has_dwf_property(bytes, byte_count, "OWNERSHIP") &&
            !has_dwf_property(bytes, byte_count, "Public domain font."))
            font->variant = FE_DWF_VARIANT_MIT_X11;
        else
            font->variant = FE_DWF_VARIANT_COMPX10;
        return 1;
    }
    memset(font, 0, sizeof(*font));
    compx10 = fe_dwf_parse_compx10(bytes, byte_count, font);
    if (compx10)
        return 1;
    memset(font, 0, sizeof(*font));
    if (bytes[0x54u] == 0u && fe_dwf_parse_mit_x11(bytes, byte_count, font))
        return 1;
    memset(font, 0, sizeof(*font));
    if (fe_dwf_parse_legacy(bytes, byte_count, font))
        return 1;
    memset(font, 0, sizeof(*font));
    return fe_dwf_parse_mit_x11(bytes, byte_count, font);
}

FontEngineStatus font_engine_open_dwf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineDwfView **out_view)
{
    FontEngineDwfView *view;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < DWF_HEADER_SIZE || byte_count > DWF_MAX_BYTES || bytes[0] != 0x76u ||
        bytes[1] != 0x5eu || bytes[2] != 0xdfu || bytes[3] != 0x01u ||
        fe_dwf_read_le16(bytes, 4u) != DWF_HEADER_SIZE)
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineDwfView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (!parse_font(bytes, byte_count, &view->font) || view->font.glyph_count == 0u) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->bytes = bytes;
    view->byte_count = byte_count;
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_dwf(FontEngineDwfView *view)
{
    free(view);
}

FontEngineStatus font_engine_dwf_info(const FontEngineDwfView *view, FontEngineDwfInfo *out_info)
{
    static const unsigned char default_name[] = "DECWindows Font";
    FontEngineDwfInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.format_variant = view->font.variant;
    info.glyph_count = view->font.glyph_count;
    info.first_codepoint = view->font.first_codepoint;
    info.last_codepoint = view->font.last_codepoint;
    info.fixed_width = view->font.fixed_width;
    info.font_width = view->font.font_width;
    info.font_height = view->font.font_height;
    info.ascent = view->font.ascent;
    info.descent = view->font.descent;
    if (view->font.name_length != 0u) {
        if (!fe_dwf_range_fits(view->font.name_offset, view->font.name_length, view->byte_count) ||
            view->font.name_length > sizeof(info.name))
            return FONT_ENGINE_INVALID_FONT;
        info.name_length = view->font.name_length;
        memcpy(info.name, view->bytes + view->font.name_offset, info.name_length);
    } else {
        info.name_length = (uint32_t)sizeof(default_name) - 1u;
        memcpy(info.name, default_name, info.name_length);
    }
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_dwf_glyph(const FontEngineDwfView *view, uint32_t index,
                                              FontEngineDwfGlyphInfo *out_info, unsigned char *coverage,
                                              uint32_t capacity, uint32_t *out_required)
{
    const DwfGlyphRecord *glyph;
    FontEngineDwfGlyphInfo info;
    uint32_t required;
    uint32_t x, y;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->font.glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->font.glyphs[index];
    required = (uint32_t)glyph->width * (uint32_t)glyph->height;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.codepoint = glyph->codepoint;
    info.required_pixel_count = required;
    info.width = glyph->width;
    info.height = glyph->height;
    info.bearing_x = glyph->bearing_x;
    info.bearing_y = glyph->bearing_y;
    info.advance = glyph->advance;
    *out_info = info;
    *out_required = required;
    if (required == 0u)
        return FONT_ENGINE_OK;
    if (coverage == 0 || capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (glyph->bit_format < FE_DWF_BITS_ROW_MSB || glyph->bit_format > FE_DWF_BITS_ROW_MSB_MIRRORED)
        return FONT_ENGINE_INVALID_FONT;
    if (!fe_dwf_range_fits(glyph->bitmap_offset, glyph->bitmap_size, view->byte_count))
        return FONT_ENGINE_INVALID_FONT;
    memset(coverage, 0, required);
    for (y = 0u; y < (uint32_t)glyph->height; ++y) {
        for (x = 0u; x < (uint32_t)glyph->width; ++x) {
            uint64_t bit_index = (uint64_t)y * (uint32_t)glyph->width + x;
            uint32_t byte_index;
            unsigned char mask;
            if (glyph->bit_format == FE_DWF_BITS_ROW_MSB ||
                glyph->bit_format == FE_DWF_BITS_ROW_MSB_PADDED ||
                glyph->bit_format == FE_DWF_BITS_ROW_MSB_MIRRORED) {
                const uint32_t stride = ((uint32_t)glyph->width + 7u) / 8u;
                bit_index = (uint64_t)y * stride * 8u + x;
            }
            if (glyph->bit_format == FE_DWF_BITS_ROW_MSB_MIRRORED)
                bit_index = (uint64_t)y * (((uint32_t)glyph->width + 7u) / 8u) * 8u +
                            ((uint32_t)glyph->width - x - 1u);
            byte_index = (uint32_t)(bit_index / 8u);
            if (byte_index >= glyph->bitmap_size)
                return FONT_ENGINE_INVALID_FONT;
            mask = glyph->bit_format == FE_DWF_BITS_STREAM_LSB ? (unsigned char)(1u << (bit_index & 7u))
                                                                : (unsigned char)(0x80u >> (bit_index & 7u));
            if ((view->bytes[glyph->bitmap_offset + byte_index] & mask) != 0u)
                coverage[y * (uint32_t)glyph->width + x] = 255u;
        }
    }
    return FONT_ENGINE_OK;
}
