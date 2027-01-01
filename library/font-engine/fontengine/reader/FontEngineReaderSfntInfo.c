#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <string.h>

void font_engine_copy_sfnt_info(const SfntFontInfo *source, FontEngineSfntInfo *out_info)
{
    FontEngineSfntInfo info;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.units_per_em = source->units_per_em;
    info.glyph_count = source->glyph_count;
    info.horizontal_metric_count = source->horizontal_metric_count;
    info.cmap_format = source->cmap_format;
    info.ascent = source->ascent;
    info.descent = source->descent;
    info.line_gap = source->line_gap;
    info.underline_position = source->underline_position;
    info.strike_position = source->strike_position;
    info.average_advance = source->average_advance;
    info.maximum_advance = source->maximum_advance;
    info.underline_thickness = source->underline_thickness;
    info.strike_thickness = source->strike_thickness;
    info.x_height = source->x_height;
    info.cap_height = source->cap_height;
    info.flags = source->flags;
    info.weight_class = source->weight_class;
    info.width_class = source->width_class;
    info.selection_flags = source->selection_flags;
    info.mac_style = source->mac_style;
    info.full_name_length = source->full_name_length;
    info.postscript_name_length = source->postscript_name_length;
    info.typographic_ascent = source->typographic_ascent;
    info.typographic_descent = source->typographic_descent;
    info.typographic_line_gap = source->typographic_line_gap;
    info.has_typographic_metrics = source->has_typographic_metrics;
    info.windows_ascent = source->windows_ascent;
    info.windows_descent = source->windows_descent;
    info.has_windows_metrics = source->has_windows_metrics;
    info.family_length = source->family_length;
    info.style_length = source->style_length;
    memcpy(info.family, source->family, sizeof(info.family));
    memcpy(info.style, source->style, sizeof(info.style));
    memcpy(info.full_name, source->full_name, sizeof(info.full_name));
    memcpy(info.postscript_name, source->postscript_name, sizeof(info.postscript_name));
    *out_info = info;
}

FontEngineStatus font_engine_sfnt_info(const FontEngineSfntView *view,
                                              FontEngineSfntInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < (uint32_t)sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    font_engine_copy_sfnt_info(&view->info, out_info);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_mvar_delta(const FontEngineSfntView *view, uint32_t value_tag,
                                                    double *out_delta)
{
    if (view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_mvar_delta(view->mvar, value_tag, out_delta);
}
