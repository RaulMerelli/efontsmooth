#include "fontengine/reader/PsfFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define PSF_MAX_BYTES (64u * 1024u * 1024u)
#define PSF_MAX_DIMENSION 4096u

static uint16_t read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int valid_scalar(uint32_t value)
{
    return value <= 0x10ffffu && !(value >= 0xd800u && value <= 0xdfffu);
}

static void release_psf_view(FontEnginePsfView *view)
{
    if (view != 0) {
        free(view->glyphs);
        free(view->sequences);
        free(view->sequence_scalars);
        free(view);
    }
}

static FontEngineStatus open_psf(const unsigned char *bytes, uint32_t byte_count,
                                    FontEnginePsfView **out_view)
{
    FontEnginePsfView *view;
    uint32_t data_end;
    FontEngineStatus status;
    int psf1;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 4u || byte_count > PSF_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    psf1 = bytes[0] == 0x36u && bytes[1] == 0x04u;
    view = (FontEnginePsfView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    if (psf1) {
        uint32_t mode = bytes[2];
        uint32_t count = (mode & 1u) != 0u ? 512u : 256u;
        uint32_t height = bytes[3];
        if (mode > 5u || height == 0u || height > PSF_MAX_DIMENSION || count > (byte_count - 4u) / height) {
            release_psf_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->version_number = 1u;
        view->has_unicode_table = (mode & 6u) != 0u;
        view->has_sequences = (mode & 4u) != 0u;
        view->glyph_count = count;
        view->width = 8u;
        view->height = height;
        view->row_bytes = 1u;
        view->bytes_per_glyph = height;
        view->header_size = 4u;
        data_end = 4u + count * height;
    } else {
        uint32_t version, header_size, flags, count, char_size, height, width;
        if (byte_count < 32u || read_le32(bytes) != 0x864ab572u) {
            release_psf_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        version = read_le32(bytes + 4u);
        header_size = read_le32(bytes + 8u);
        flags = read_le32(bytes + 12u);
        count = read_le32(bytes + 16u);
        char_size = read_le32(bytes + 20u);
        height = read_le32(bytes + 24u);
        width = read_le32(bytes + 28u);
        if (version != 0u || header_size < 32u || header_size > byte_count || (flags & ~1u) != 0u ||
            count == 0u || width == 0u || width > PSF_MAX_DIMENSION ||
            height == 0u || height > PSF_MAX_DIMENSION || (uint64_t)width * height > 16777216u) {
            release_psf_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->row_bytes = (width + 7u) / 8u;
        if (char_size == 0u || (uint64_t)view->row_bytes * height != char_size ||
            count > (byte_count - header_size) / char_size) {
            release_psf_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->version_number = 2u;
        view->has_unicode_table = flags & 1u;
        view->glyph_count = count;
        view->width = width;
        view->height = height;
        view->bytes_per_glyph = char_size;
        view->header_size = header_size;
        data_end = header_size + count * char_size;
    }
    if (view->has_unicode_table) {
        status = font_engine_psf_read_unicode_table(view, data_end, psf1);
        if (status != FONT_ENGINE_OK) {
            release_psf_view(view);
            return status;
        }
    } else if (data_end != byte_count) {
        release_psf_view(view);
        return FONT_ENGINE_INVALID_FONT;
    } else {
        status = font_engine_psf_add_identity_mappings(view);
        if (status != FONT_ENGINE_OK) {
            release_psf_view(view);
            return status;
        }
    }
    font_engine_psf_sort_unicode(view);
    *out_view = view;
    return FONT_ENGINE_OK;
}

static void close_psf(FontEnginePsfView *view)
{
    release_psf_view(view);
}

static FontEngineStatus psf_info(const FontEnginePsfView *view, FontEnginePsfInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->version_number = view->version_number;
    out_info->has_unicode_table = view->has_unicode_table;
    out_info->width = (int32_t)view->width;
    out_info->height = (int32_t)view->height;
    out_info->bytes_per_glyph = view->bytes_per_glyph;
    return FONT_ENGINE_OK;
}

static FontEngineStatus psf_glyph(const FontEnginePsfView *view, uint32_t codepoint,
                                     FontEnginePsfGlyphInfo *out_info, unsigned char *pixels,
                                     uint32_t capacity, uint32_t *out_required)
{
    uint32_t low = 0u, high, glyph_index;
    FontEngineStatus status;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(*out_info) ||
        !valid_scalar(codepoint))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    high = view->glyph_map_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->glyphs[middle].codepoint < codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low >= view->glyph_map_count || view->glyphs[low].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    glyph_index = (view->glyphs[low].offset - view->header_size) / view->bytes_per_glyph;
    status = font_engine_psf_glyph_index(view, glyph_index, out_info, pixels, capacity, out_required);
    if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL)
        out_info->codepoint = codepoint;
    return status;
}

FontEngineStatus font_engine_psf_find_glyph(const FontEnginePsfView *view, uint32_t codepoint,
                                                   uint32_t *out_glyph_index)
{
    uint32_t low = 0u, high;
    if (view == 0 || out_glyph_index == 0 || !valid_scalar(codepoint))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_glyph_index = 0u;
    high = view->glyph_map_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->glyphs[middle].codepoint < codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low >= view->glyph_map_count || view->glyphs[low].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    *out_glyph_index = (view->glyphs[low].offset - view->header_size) / view->bytes_per_glyph;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_psf_match_sequence(const FontEnginePsfView *view, const uint32_t *text,
                                                       uint32_t text_length, uint32_t *out_glyph_index,
                                                       uint32_t *out_matched_length)
{
    uint32_t low = 0u, high, best_length = 0u, best_glyph = 0u, index;
    if (view == 0 || text == 0 || text_length == 0u || out_glyph_index == 0 || out_matched_length == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_glyph_index = 0u;
    *out_matched_length = 0u;
    if (!valid_scalar(text[0]))
        return FONT_ENGINE_INVALID_ARGUMENT;
    high = view->sequence_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->sequences[middle].first_codepoint < text[0])
            low = middle + 1u;
        else
            high = middle;
    }
    for (index = low; index < view->sequence_count && view->sequences[index].first_codepoint == text[0];
         ++index) {
        const PsfSequence *sequence = &view->sequences[index];
        uint32_t scalar_index;
        if (sequence->scalar_count > text_length || sequence->scalar_count <= best_length)
            continue;
        for (scalar_index = 1u; scalar_index < sequence->scalar_count; ++scalar_index) {
            if (view->sequence_scalars[sequence->scalar_offset + scalar_index] != text[scalar_index])
                break;
        }
        if (scalar_index == sequence->scalar_count) {
            best_length = sequence->scalar_count;
            best_glyph = sequence->glyph_index;
        }
    }
    if (best_length == 0u)
        return FONT_ENGINE_NOT_FOUND;
    *out_glyph_index = best_glyph;
    *out_matched_length = best_length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_psf_glyph_index(const FontEnginePsfView *view, uint32_t glyph_index,
                                                    FontEnginePsfGlyphInfo *out_info,
                                                    unsigned char *pixels, uint32_t capacity,
                                                    uint32_t *out_required)
{
    uint32_t row, x;
    uint32_t offset;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if (glyph_index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    offset = view->header_size + glyph_index * view->bytes_per_glyph;
    *out_required = view->width * view->height;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = glyph_index;
    out_info->required_pixel_count = *out_required;
    out_info->width = (int32_t)view->width;
    out_info->height = (int32_t)view->height;
    out_info->bearing_y = (int32_t)view->height;
    out_info->advance = (int32_t)view->width;
    if (pixels == 0 || capacity < *out_required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    for (row = 0u; row < view->height; ++row) {
        const unsigned char *source = view->bytes + offset + row * view->row_bytes;
        for (x = 0u; x < view->width; ++x)
            pixels[row * view->width + x] = (source[x / 8u] & (0x80u >> (x & 7u))) ? 255u : 0u;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_psf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEnginePsfView **out_view)
{
    return open_psf(bytes, byte_count, out_view);
}

void font_engine_close_psf(FontEnginePsfView *view)
{
    close_psf(view);
}

FontEngineStatus font_engine_psf_info(const FontEnginePsfView *view, FontEnginePsfInfo *out_info)
{
    return psf_info(view, out_info);
}

FontEngineStatus font_engine_psf_glyph(const FontEnginePsfView *view, uint32_t codepoint,
                                              FontEnginePsfGlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required)
{
    return psf_glyph(view, codepoint, out_info, pixels, capacity, out_required);
}
