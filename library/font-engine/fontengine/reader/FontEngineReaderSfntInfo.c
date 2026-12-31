#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <string.h>

FontEngineStatus font_engine_sfnt_info(const FontEngineSfntView *view,
                                              FontEngineSfntInfo *out_info)
{
    FontEngineSfntInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < (uint32_t)sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.units_per_em = view->info.units_per_em;
    info.glyph_count = view->info.glyph_count;
    info.horizontal_metric_count = view->info.horizontal_metric_count;
    info.cmap_format = view->info.cmap_format;
    info.ascent = view->info.ascent;
    info.descent = view->info.descent;
    info.line_gap = view->info.line_gap;
    info.underline_position = view->info.underline_position;
    info.strike_position = view->info.strike_position;
    info.average_advance = view->info.average_advance;
    info.maximum_advance = view->info.maximum_advance;
    info.underline_thickness = view->info.underline_thickness;
    info.strike_thickness = view->info.strike_thickness;
    info.x_height = view->info.x_height;
    info.cap_height = view->info.cap_height;
    info.flags = view->info.flags;
    info.weight_class = view->info.weight_class;
    info.width_class = view->info.width_class;
    info.selection_flags = view->info.selection_flags;
    info.mac_style = view->info.mac_style;
    info.full_name_length = view->info.full_name_length;
    info.postscript_name_length = view->info.postscript_name_length;
    info.typographic_ascent = view->info.typographic_ascent;
    info.typographic_descent = view->info.typographic_descent;
    info.typographic_line_gap = view->info.typographic_line_gap;
    info.has_typographic_metrics = view->info.has_typographic_metrics;
    info.windows_ascent = view->info.windows_ascent;
    info.windows_descent = view->info.windows_descent;
    info.has_windows_metrics = view->info.has_windows_metrics;
    info.family_length = view->info.family_length;
    info.style_length = view->info.style_length;
    memcpy(info.family, view->info.family, sizeof(info.family));
    memcpy(info.style, view->info.style, sizeof(info.style));
    memcpy(info.full_name, view->info.full_name, sizeof(info.full_name));
    memcpy(info.postscript_name, view->info.postscript_name, sizeof(info.postscript_name));
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_mvar_delta(const FontEngineSfntView *view, uint32_t value_tag,
                                                    double *out_delta)
{
    if (view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return fe_sfnt_mvar_delta(view->mvar, value_tag, out_delta);
}
