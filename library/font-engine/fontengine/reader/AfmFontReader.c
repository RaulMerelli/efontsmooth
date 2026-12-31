#include "fontengine/reader/AfmFontReader.h"
#include "fontengine/reader/AfmFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>
#include <float.h>
#include <stddef.h>

#define AFM_MAX_BYTES (64u * 1024u * 1024u)

FontEngineStatus font_engine_open_afm(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineAfmView **out_view)
{
    FontEngineAfmView *view;
    FontEngineStatus status;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u || byte_count > AFM_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEngineAfmView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = (unsigned char *)malloc(byte_count);
    if (view->bytes == 0) {
        free(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    memcpy(view->bytes, bytes, byte_count);
    view->byte_count = byte_count;
    view->declared_glyph_count = -1;
    status = fe_afm_parse(view);
    if (status != FONT_ENGINE_OK) {
        free(view->bytes);
        free(view->metrics);
        free(view->codes);
        free(view->kerning_pairs);
        free(view->ligatures);
        free(view->track_kerns);
        free(view->composites);
        free(view->composite_parts);
        free(view);
        return status;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_afm(FontEngineAfmView *view)
{
    if (view != 0) {
        free(view->bytes);
        free(view->metrics);
        free(view->codes);
        free(view->kerning_pairs);
        free(view->ligatures);
        free(view->track_kerns);
        free(view->composites);
        free(view->composite_parts);
        free(view);
    }
}

FontEngineStatus font_engine_afm_info(const FontEngineAfmView *view, FontEngineAfmInfo *out_info)
{
    uint32_t size;
    FontEngineAfmInfo result;
    FontEngineAfmInfo *caller = out_info;
    if (view == 0 || out_info == 0 ||
        out_info->struct_size < offsetof(FontEngineAfmInfo, bounding_box_bottom))
        return FONT_ENGINE_INVALID_ARGUMENT;
    size = out_info->struct_size;
    out_info = &result;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->declared_glyph_count = view->declared_glyph_count;
    out_info->italic_angle = view->italic_angle;
    out_info->ascender = view->ascender;
    out_info->descender = view->descender;
    out_info->bounding_box_width = view->bbox_width;
    out_info->bounding_box_height = view->bbox_height;
    out_info->font_name_length = view->font_name_length;
    out_info->family_name_length = view->family_name_length;
    out_info->full_name_length = view->full_name_length;
    out_info->weight_length = view->weight_length;
    memcpy(out_info->font_name, view->font_name, view->font_name_length);
    memcpy(out_info->family_name, view->family_name, view->family_name_length);
    memcpy(out_info->full_name, view->full_name, view->full_name_length);
    memcpy(out_info->weight, view->weight, view->weight_length);
    out_info->metrics_sets = view->metrics_sets;
    out_info->metrics_flags = view->metrics_flags;
    out_info->is_fixed_v = view->is_fixed_v;
    if ((view->metrics_flags & FONT_ENGINE_AFM_INFO_HAS_VVECTOR) != 0u &&
        (view->metrics_flags & FONT_ENGINE_AFM_INFO_HAS_FIXED_V) == 0u)
        out_info->is_fixed_v = 1u;
    out_info->vertical_vector_x = view->vertical_vector_x;
    out_info->vertical_vector_y = view->vertical_vector_y;
    out_info->cap_height = view->cap_height;
    out_info->x_height = view->x_height;
    memcpy(out_info->direction_flags, view->direction_flags, sizeof(view->direction_flags));
    memcpy(out_info->underline_position, view->underline_position, sizeof(view->underline_position));
    memcpy(out_info->underline_thickness, view->underline_thickness, sizeof(view->underline_thickness));
    memcpy(out_info->direction_italic_angle, view->direction_italic_angle,
           sizeof(view->direction_italic_angle));
    memcpy(out_info->char_width_x, view->char_width_x, sizeof(view->char_width_x));
    memcpy(out_info->char_width_y, view->char_width_y, sizeof(view->char_width_y));
    memcpy(out_info->is_fixed_pitch, view->is_fixed_pitch, sizeof(view->is_fixed_pitch));
    out_info->bounding_box_bottom = view->bbox_bottom;
    out_info->bounding_box_top = view->bbox_top;
    /* Copy only the caller's known prefix. */
    out_info->struct_size = size < sizeof(result) ? size : (uint32_t)sizeof(result);
    memcpy(caller, &result, out_info->struct_size);
    return FONT_ENGINE_OK;
}

static FontEngineStatus fill_glyph(const FontEngineAfmView *view, uint32_t index,
                                      FontEngineAfmGlyphInfo *out_info)
{
    const AfmMetric *metric = &view->metrics[index];
    if (out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->index = index;
    out_info->codepoint = metric->codepoint;
    out_info->advance = metric->advance;
    out_info->name_length = metric->name_length < FONT_ENGINE_READER_NAME_CAPACITY - 1u
                                ? metric->name_length
                                : FONT_ENGINE_READER_NAME_CAPACITY - 1u;
    if (out_info->name_length != 0u)
        memcpy(out_info->name, view->bytes + metric->name_offset, out_info->name_length);
    out_info->metric_flags = metric->metric_flags;
    out_info->advance_y = metric->advance_y;
    out_info->direction_1_advance_x = metric->direction_1_advance_x;
    out_info->direction_1_advance_y = metric->direction_1_advance_y;
    out_info->vertical_origin_x = metric->vertical_origin_x;
    out_info->vertical_origin_y = metric->vertical_origin_y;
    out_info->has_bounding_box = metric->has_bounding_box;
    out_info->bounding_box_left = metric->bounding_box_left;
    out_info->bounding_box_bottom = metric->bounding_box_bottom;
    out_info->bounding_box_right = metric->bounding_box_right;
    out_info->bounding_box_top = metric->bounding_box_top;
    out_info->ligature_count = metric->ligature_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_glyph_at(const FontEngineAfmView *view, uint32_t index,
                                                 FontEngineAfmGlyphInfo *out_info)
{
    if (view == 0 || out_info == 0 || index >= view->glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fill_glyph(view, index, out_info);
}

FontEngineStatus font_engine_afm_ligature_at(const FontEngineAfmView *view, uint32_t glyph_index,
                                                    uint32_t ligature_index,
                                                    FontEngineAfmLigatureInfo *out_info)
{
    const AfmMetric *metric;
    const AfmLigature *ligature;
    if (view == 0 || out_info == 0 || glyph_index >= view->glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    metric = &view->metrics[glyph_index];
    if (ligature_index >= metric->ligature_count)
        return FONT_ENGINE_NOT_FOUND;
    ligature = &view->ligatures[metric->ligature_first + ligature_index];
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->successor_name = view->bytes + ligature->successor_offset;
    out_info->successor_name_length = ligature->successor_length;
    out_info->ligature_name = view->bytes + ligature->ligature_offset;
    out_info->ligature_name_length = ligature->ligature_length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_track_kern_count(const FontEngineAfmView *view,
                                                         uint32_t *out_count)
{
    if (view == 0 || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = view->track_kern_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_track_kern_at(const FontEngineAfmView *view, uint32_t index,
                                                      FontEngineAfmTrackKernInfo *out_info)
{
    const AfmTrackKern *track;
    if (view == 0 || out_info == 0 || index >= view->track_kern_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    track = &view->track_kerns[index];
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->degree = track->degree;
    out_info->min_point_size = track->min_point_size;
    out_info->min_kern = track->min_kern;
    out_info->max_point_size = track->max_point_size;
    out_info->max_kern = track->max_kern;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_track_kern_value(const FontEngineAfmView *view, int32_t degree,
                                                         double point_size, double *out_value)
{
    uint32_t index;
    if (view == 0 || out_value == 0 || point_size != point_size || point_size < 0.0 || point_size > DBL_MAX)
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (index = 0u; index < view->track_kern_count; ++index) {
        const AfmTrackKern *track = &view->track_kerns[index];
        if (track->degree == degree) {
            if (point_size <= track->min_point_size)
                *out_value = track->min_kern;
            else if (point_size >= track->max_point_size)
                *out_value = track->max_kern;
            else
                *out_value = track->min_kern + (track->max_kern - track->min_kern) *
                                                   ((point_size - track->min_point_size) /
                                                    (track->max_point_size - track->min_point_size));
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}

FontEngineStatus font_engine_afm_composite_count(const FontEngineAfmView *view,
                                                        uint32_t *out_count)
{
    if (view == 0 || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = view->composite_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_composite_at(const FontEngineAfmView *view, uint32_t index,
                                                     FontEngineAfmCompositeInfo *out_info)
{
    const AfmComposite *composite;
    if (view == 0 || out_info == 0 || index >= view->composite_count ||
        out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    composite = &view->composites[index];
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->name = view->bytes + composite->name_offset;
    out_info->name_length = composite->name_length;
    out_info->part_count = composite->part_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_composite_part_at(
    const FontEngineAfmView *view, uint32_t composite_index, uint32_t part_index,
    FontEngineAfmCompositePartInfo *out_info)
{
    const AfmComposite *composite;
    const AfmCompositePart *part;
    if (view == 0 || out_info == 0 || composite_index >= view->composite_count ||
        out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    composite = &view->composites[composite_index];
    if (part_index >= composite->part_count)
        return FONT_ENGINE_NOT_FOUND;
    part = &view->composite_parts[composite->part_first + part_index];
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->name = view->bytes + part->name_offset;
    out_info->name_length = part->name_length;
    out_info->delta_x = part->delta_x;
    out_info->delta_y = part->delta_y;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_find_glyph(const FontEngineAfmView *view, uint32_t codepoint,
                                                   FontEngineAfmGlyphInfo *out_info)
{
    uint32_t low = 0u, high;
    if (view == 0 || out_info == 0 || codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
        return FONT_ENGINE_INVALID_ARGUMENT;
    high = view->code_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->codes[middle].codepoint < codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low == view->code_count || view->codes[low].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    return fill_glyph(view, view->codes[low].metric_index, out_info);
}

FontEngineStatus font_engine_afm_kerning(const FontEngineAfmView *view, uint32_t left_glyph,
                                                uint32_t right_glyph, uint32_t direction, double *out_x,
                                                double *out_y)
{
    return fe_afm_kern_adjustment(view, left_glyph, right_glyph, direction, out_x, out_y);
}
