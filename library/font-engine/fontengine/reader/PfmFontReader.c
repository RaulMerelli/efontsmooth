#include "fontengine/reader/PfmFontReader.h"

#include <float.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define PFM_MIN_BYTES 117u
#define PFM_MAX_BYTES (64u * 1024u * 1024u)

typedef struct PfmKerningPair {
    uint16_t left_glyph;
    uint16_t right_glyph;
    int16_t amount;
} PfmKerningPair;

struct FontEnginePfmView {
    const unsigned char *bytes;
    uint32_t file_size;
    uint32_t glyph_count;
    uint32_t extent_offset;
    uint32_t metrics_offset;
    uint32_t origin_offset;
    uint32_t track_offset;
    uint32_t track_count;
    uint32_t width_table_offset;
    uint32_t pixel_width;
    uint32_t postscript_metrics;
    uint32_t character_set;
    uint32_t first_character;
    uint32_t default_character;
    uint32_t break_character;
    uint32_t pixel_height;
    uint32_t ascent;
    uint32_t average_width;
    uint32_t maximum_width;
    uint32_t italic;
    uint32_t weight;
    uint32_t kerning_count;
    PfmKerningPair *kerning_pairs;
};

static uint16_t read_u16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] | ((uint16_t)bytes[offset + 1u] << 8));
}

static uint32_t read_u32(const unsigned char *bytes, uint32_t offset)
{
    return (uint32_t)read_u16(bytes, offset) | ((uint32_t)read_u16(bytes, offset + 2u) << 16);
}

static int has_pfm_header(const unsigned char *bytes, uint32_t byte_count)
{
    uint16_t version;
    uint32_t declared_size;
    if (bytes == 0 || byte_count < PFM_MIN_BYTES || byte_count > PFM_MAX_BYTES)
        return 0;
    version = read_u16(bytes, 0u);
    declared_size = read_u32(bytes, 2u);
    return (version == 0x0100u || version == 0x0200u) && declared_size >= PFM_MIN_BYTES &&
           declared_size <= byte_count;
}

static int extension_at(const unsigned char *bytes, uint32_t file_size, uint32_t offset)
{
    uint32_t size;
    if (offset > file_size || file_size - offset < 2u)
        return 0;
    size = read_u16(bytes, offset);
    return size >= 30u && size <= file_size - offset;
}

static int table_fits(uint32_t offset, uint32_t length, uint32_t start, uint32_t file_size)
{
    return offset >= start && offset <= file_size && length <= file_size - offset;
}

static int extension_usable(const unsigned char *bytes, uint32_t file_size, uint32_t offset,
                            uint32_t glyph_count)
{
    uint32_t size, start, metrics, extent, origin, pairs, tracks, metric_size, pair_count, track_count;
    if (!extension_at(bytes, file_size, offset))
        return 0;
    size = read_u16(bytes, offset);
    start = offset + size;
    metrics = read_u32(bytes, offset + 2u);
    extent = read_u32(bytes, offset + 6u);
    origin = read_u32(bytes, offset + 10u);
    pairs = read_u32(bytes, offset + 14u);
    tracks = read_u32(bytes, offset + 18u);
    pair_count = 0u;
    track_count = 0u;
    if (metrics != 0u) {
        if (!table_fits(metrics, 52u, start, file_size))
            return 0;
        metric_size = read_u16(bytes, metrics);
        /* Some established PostScript PFMs leave etmSize zero. */
        if (metric_size != 0u && (metric_size < 52u || !table_fits(metrics, metric_size, start, file_size)))
            return 0;
        pair_count = read_u16(bytes, metrics + 48u);
        track_count = read_u16(bytes, metrics + 50u);
    }
    if ((extent != 0u && !table_fits(extent, glyph_count * 2u, start, file_size)) ||
        (origin != 0u && !table_fits(origin, glyph_count * 2u, start, file_size)))
        return 0;
    if (pairs != 0u) {
        uint32_t count;
        if (!table_fits(pairs, 2u, start, file_size))
            return 0;
        count = read_u16(bytes, pairs);
        if (!table_fits(pairs, 2u + count * 4u, start, file_size) || (metrics != 0u && count != pair_count))
            return 0;
    } else if (pair_count != 0u)
        return 0;
    if (tracks != 0u) {
        if (metrics == 0u || !table_fits(tracks, track_count * 10u, start, file_size) || track_count == 0u)
            return 0;
    } else if (track_count != 0u)
        return 0;
    return 1;
}

static int has_postscript_device_name(const unsigned char *bytes, uint32_t file_size)
{
    static const unsigned char name[] = "PostScript";
    uint32_t offset = read_u32(bytes, 101u);
    uint32_t index;
    if (offset == 0u || offset > file_size || file_size - offset < sizeof(name))
        return 0;
    for (index = 0u; index < sizeof(name) - 1u; ++index) {
        if (bytes[offset + index] != name[index])
            return 0;
    }
    return bytes[offset + sizeof(name) - 1u] == 0u;
}

static int has_pfm_face_name(const unsigned char *bytes, uint32_t file_size)
{
    uint32_t offset = read_u32(bytes, 105u);
    uint32_t length = 0u;
    if (offset == 0u || offset >= file_size)
        return 0;
    while (offset + length < file_size && length <= 256u && bytes[offset + length] != 0u)
        ++length;
    return length != 0u && length <= 256u && offset + length < file_size;
}

static int compare_kerning_pairs(const void *left, const void *right)
{
    const PfmKerningPair *a = (const PfmKerningPair *)left;
    const PfmKerningPair *b = (const PfmKerningPair *)right;
    if (a->left_glyph != b->left_glyph)
        return a->left_glyph < b->left_glyph ? -1 : 1;
    if (a->right_glyph != b->right_glyph)
        return a->right_glyph < b->right_glyph ? -1 : 1;
    return 0;
}

FontEngineStatus font_engine_open_pfm(const unsigned char *bytes, uint32_t byte_count,
                                             FontEnginePfmView **out_view)
{
    FontEnginePfmView *view;
    uint32_t width_count, width_bytes, after_widths, extension_offset, extension_size, extent_offset;
    uint32_t pair_table_offset, pair_count, index;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (!has_pfm_header(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    view = (FontEnginePfmView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->file_size = read_u32(bytes, 2u);
    if (!has_pfm_face_name(bytes, view->file_size)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (bytes[96u] < bytes[95u]) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->first_character = bytes[95u];
    view->glyph_count = (uint32_t)bytes[96u] - view->first_character + 1u;
    view->pixel_width = read_u16(bytes, 86u);
    view->postscript_metrics = has_postscript_device_name(bytes, view->file_size) ? 1u : 0u;
    view->default_character = bytes[97u];
    view->break_character = bytes[98u];
    if (view->default_character >= view->glyph_count || view->break_character >= view->glyph_count) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    width_count = view->glyph_count + 1u;
    width_bytes = width_count * 2u;
    view->width_table_offset = 0u;
    after_widths = PFM_MIN_BYTES;
    if (view->postscript_metrics == 0u && view->pixel_width == 0u) {
        if (width_bytes > view->file_size - PFM_MIN_BYTES) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->width_table_offset = PFM_MIN_BYTES;
        after_widths += width_bytes;
        if (read_u16(bytes, view->width_table_offset + (view->glyph_count * 2u)) != 0u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    extension_offset =
        view->postscript_metrics != 0u || view->pixel_width != 0u ? PFM_MIN_BYTES : after_widths;
    if (!extension_usable(bytes, view->file_size, extension_offset, view->glyph_count)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    extension_size = read_u16(bytes, extension_offset);
    extent_offset = read_u32(bytes, extension_offset + 6u);
    if (extent_offset != 0u &&
        (extent_offset > view->file_size || view->file_size - extent_offset < view->glyph_count * 2u)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->extent_offset = extent_offset;
    view->metrics_offset = read_u32(bytes, extension_offset + 2u);
    view->origin_offset = read_u32(bytes, extension_offset + 10u);
    view->track_offset = read_u32(bytes, extension_offset + 18u);
    if (view->metrics_offset != 0u)
        view->track_count = read_u16(bytes, view->metrics_offset + 50u);
    if (view->postscript_metrics != 0u && extent_offset == 0u) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    pair_table_offset = extension_size >= 18u ? read_u32(bytes, extension_offset + 14u) : 0u;
    if (pair_table_offset != 0u) {
        if (pair_table_offset < extension_offset + extension_size || pair_table_offset > view->file_size ||
            view->file_size - pair_table_offset < 2u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        pair_count = read_u16(bytes, pair_table_offset);
        if (pair_count > (view->file_size - pair_table_offset - 2u) / 4u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (pair_count != 0u) {
            view->kerning_pairs = (PfmKerningPair *)malloc((size_t)pair_count * sizeof(*view->kerning_pairs));
            if (view->kerning_pairs == 0) {
                free(view);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            view->kerning_count = pair_count;
            for (index = 0u; index < pair_count; ++index) {
                uint32_t pair_offset = pair_table_offset + 2u + index * 4u;
                uint32_t left = bytes[pair_offset], right = bytes[pair_offset + 1u];
                if (left < view->first_character || right < view->first_character ||
                    left - view->first_character >= view->glyph_count ||
                    right - view->first_character >= view->glyph_count) {
                    free(view->kerning_pairs);
                    free(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                view->kerning_pairs[index].left_glyph = (uint16_t)(left - view->first_character);
                view->kerning_pairs[index].right_glyph = (uint16_t)(right - view->first_character);
                view->kerning_pairs[index].amount = (int16_t)read_u16(bytes, pair_offset + 2u);
            }
            qsort(view->kerning_pairs, view->kerning_count, sizeof(*view->kerning_pairs),
                  compare_kerning_pairs);
        }
    }
    view->character_set = bytes[85u];
    view->pixel_height = read_u16(bytes, 88u);
    view->ascent = read_u16(bytes, 74u);
    view->average_width = read_u16(bytes, 91u);
    view->maximum_width = read_u16(bytes, 93u);
    view->italic = bytes[80u] != 0u;
    view->weight = read_u16(bytes, 83u);
    *out_view = view;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_kerning(const FontEnginePfmView *view, uint32_t left_glyph,
                                                uint32_t right_glyph, double *out_adjustment)
{
    uint32_t low = 0u, high;
    PfmKerningPair key;
    if (view == 0 || out_adjustment == 0 || left_glyph >= view->glyph_count ||
        right_glyph >= view->glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_adjustment = 0.0;
    key.left_glyph = (uint16_t)left_glyph;
    key.right_glyph = (uint16_t)right_glyph;
    key.amount = 0;
    high = view->kerning_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (compare_kerning_pairs(&view->kerning_pairs[middle], &key) < 0)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low == view->kerning_count || compare_kerning_pairs(&view->kerning_pairs[low], &key) != 0)
        return FONT_ENGINE_NOT_FOUND;
    *out_adjustment = view->kerning_pairs[low].amount;
    return FONT_ENGINE_OK;
}

void font_engine_close_pfm(FontEnginePfmView *view)
{
    if (view != 0)
        free(view->kerning_pairs);
    free(view);
}

FontEngineStatus font_engine_pfm_info(const FontEnginePfmView *view, FontEnginePfmInfo *out_info)
{
    uint32_t offset, length, capacity, output_size;
    if (view == 0 || out_info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    capacity = out_info->struct_size;
    if (capacity < (uint32_t)offsetof(FontEnginePfmInfo, default_character))
        return FONT_ENGINE_INVALID_ARGUMENT;
    output_size = capacity < (uint32_t)sizeof(*out_info) ? capacity : (uint32_t)sizeof(*out_info);
    memset(out_info, 0, output_size);
    out_info->struct_size = output_size;
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->character_set = view->character_set;
    out_info->first_character = view->first_character;
    out_info->last_character = view->first_character + view->glyph_count - 1u;
    out_info->pixel_height = view->pixel_height;
    out_info->ascent = view->ascent;
    out_info->average_width = view->average_width;
    out_info->maximum_width = view->maximum_width;
    out_info->italic = view->italic;
    out_info->weight = view->weight;
    if (capacity >= (uint32_t)(offsetof(FontEnginePfmInfo, default_character) + sizeof(uint32_t)))
        out_info->default_character = view->default_character;
    if (capacity >= (uint32_t)(offsetof(FontEnginePfmInfo, break_character) + sizeof(uint32_t)))
        out_info->break_character = view->break_character;
    if (capacity >= (uint32_t)(offsetof(FontEnginePfmInfo, postscript_metrics) + sizeof(uint32_t)))
        out_info->postscript_metrics = view->postscript_metrics;
    offset = read_u32(view->bytes, 105u);
    length = 0u;
    if (offset != 0u && offset < view->file_size) {
        while (offset + length < view->file_size && length <= 256u && view->bytes[offset + length] != 0u)
            ++length;
        if (offset + length >= view->file_size || length > 256u)
            length = 0u;
    }
    if (length == 0u || length > 256u)
        return FONT_ENGINE_INVALID_FONT;
    memcpy(out_info->family_name, view->bytes + offset, length);
    out_info->family_name_length = length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_glyph_at(const FontEnginePfmView *view, uint32_t index,
                                                 FontEnginePfmGlyphInfo *out_info)
{
    uint32_t width;
    if (view == 0 || out_info == 0 || index >= view->glyph_count ||
        out_info->struct_size < (uint32_t)sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->index = index;
    out_info->character_code = view->first_character + index;
    if (view->extent_offset != 0u)
        width = read_u16(view->bytes, view->extent_offset + index * 2u);
    else if (view->width_table_offset != 0u)
        width = read_u16(view->bytes, view->width_table_offset + index * 2u);
    else
        width = view->pixel_width;
    out_info->advance = width;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_extended_metrics(const FontEnginePfmView *view,
                                                         FontEnginePfmExtendedMetrics *out_metrics)
{
    uint32_t offset;
    if (view == 0 || out_metrics == 0 || out_metrics->struct_size < sizeof(*out_metrics))
        return FONT_ENGINE_INVALID_ARGUMENT;
    offset = view->metrics_offset;
    if (offset == 0u)
        return FONT_ENGINE_NOT_FOUND;
    memset(out_metrics, 0, sizeof(*out_metrics));
    out_metrics->struct_size = (uint32_t)sizeof(*out_metrics);
    out_metrics->version = FONT_ENGINE_READER_ABI_VERSION;
    out_metrics->declared_size = read_u16(view->bytes, offset);
    out_metrics->has_extent = view->extent_offset != 0u;
    out_metrics->point_size_twips = (int16_t)read_u16(view->bytes, offset + 2u);
    out_metrics->orientation = (int16_t)read_u16(view->bytes, offset + 4u);
    out_metrics->master_height = (int16_t)read_u16(view->bytes, offset + 6u);
    out_metrics->min_scale = (int16_t)read_u16(view->bytes, offset + 8u);
    out_metrics->max_scale = (int16_t)read_u16(view->bytes, offset + 10u);
    out_metrics->master_units = (int16_t)read_u16(view->bytes, offset + 12u);
    out_metrics->cap_height = (int16_t)read_u16(view->bytes, offset + 14u);
    out_metrics->x_height = (int16_t)read_u16(view->bytes, offset + 16u);
    out_metrics->lower_case_ascent = (int16_t)read_u16(view->bytes, offset + 18u);
    out_metrics->upper_case_descent = (int16_t)read_u16(view->bytes, offset + 20u);
    out_metrics->slant_tenths = (int16_t)read_u16(view->bytes, offset + 22u);
    out_metrics->superscript = (int16_t)read_u16(view->bytes, offset + 24u);
    out_metrics->subscript = (int16_t)read_u16(view->bytes, offset + 26u);
    out_metrics->superscript_size = (int16_t)read_u16(view->bytes, offset + 28u);
    out_metrics->subscript_size = (int16_t)read_u16(view->bytes, offset + 30u);
    out_metrics->underline_offset = (int16_t)read_u16(view->bytes, offset + 32u);
    out_metrics->underline_width = (int16_t)read_u16(view->bytes, offset + 34u);
    out_metrics->double_upper_underline_offset = (int16_t)read_u16(view->bytes, offset + 36u);
    out_metrics->double_lower_underline_offset = (int16_t)read_u16(view->bytes, offset + 38u);
    out_metrics->double_upper_underline_width = (int16_t)read_u16(view->bytes, offset + 40u);
    out_metrics->double_lower_underline_width = (int16_t)read_u16(view->bytes, offset + 42u);
    out_metrics->strikeout_offset = (int16_t)read_u16(view->bytes, offset + 44u);
    out_metrics->strikeout_width = (int16_t)read_u16(view->bytes, offset + 46u);
    out_metrics->pair_count = read_u16(view->bytes, offset + 48u);
    out_metrics->track_count = read_u16(view->bytes, offset + 50u);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_origin(const FontEnginePfmView *view, uint32_t glyph,
                                               int32_t *out_origin)
{
    if (view == 0 || out_origin == 0 || glyph >= view->glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (view->origin_offset == 0u)
        return FONT_ENGINE_NOT_FOUND;
    *out_origin = (int16_t)read_u16(view->bytes, view->origin_offset + glyph * 2u);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_track(const FontEnginePfmView *view, uint32_t index,
                                              FontEnginePfmTrack *out_track)
{
    uint32_t offset;
    if (view == 0 || out_track == 0 || out_track->struct_size < sizeof(*out_track) ||
        index >= view->track_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    offset = view->track_offset + index * 10u;
    memset(out_track, 0, sizeof(*out_track));
    out_track->struct_size = (uint32_t)sizeof(*out_track);
    out_track->version = FONT_ENGINE_READER_ABI_VERSION;
    out_track->degree = (int16_t)read_u16(view->bytes, offset);
    out_track->min_size_device = (int16_t)read_u16(view->bytes, offset + 2u);
    out_track->min_amount = (int16_t)read_u16(view->bytes, offset + 4u);
    out_track->max_size_device = (int16_t)read_u16(view->bytes, offset + 6u);
    out_track->max_amount = (int16_t)read_u16(view->bytes, offset + 8u);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_track_value(const FontEnginePfmView *view, int32_t degree,
                                                    double size_device, double *out_value)
{
    uint32_t index;
    if (view == 0 || out_value == 0 || size_device != size_device || size_device < 0.0 ||
        size_device > DBL_MAX)
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (index = 0u; index < view->track_count; ++index) {
        FontEnginePfmTrack track;
        track.struct_size = (uint32_t)sizeof(track);
        if (font_engine_pfm_track(view, index, &track) != FONT_ENGINE_OK)
            return FONT_ENGINE_INVALID_FONT;
        if (track.degree != degree)
            continue;
        if (track.max_size_device < track.min_size_device)
            return FONT_ENGINE_INVALID_FONT;
        if (size_device <= track.min_size_device)
            *out_value = track.min_amount;
        else if (size_device >= track.max_size_device)
            *out_value = track.max_amount;
        else
            *out_value = track.min_amount + (track.max_amount - track.min_amount) *
                                                ((size_device - track.min_size_device) /
                                                 (track.max_size_device - track.min_size_device));
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_NOT_FOUND;
}
