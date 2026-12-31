#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntCompositeMetrics.h"
#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeOutline.h"

#include <stdlib.h>

FontEngineStatus font_engine_sfnt_view_advance_delta(const FontEngineSfntView *view,
                                                            uint32_t glyph_id, double *out_delta)
{
    FontEngineStatus status;
    SfntOutlinePointList points = {0, 0u, 0u};
    double varied_advance;
    uint16_t base_advance;
    unsigned char cached_status;
    if (view == 0 || out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (view->hvar == 0 && view->gvar_advance_status == 0) {
        *out_delta = 0.0;
        return FONT_ENGINE_OK;
    }
    status = fe_sfnt_hvar_advance_delta(view->hvar, glyph_id, out_delta);
    if (status != FONT_ENGINE_OK || view->hvar != 0 || view->gvar_advance_status == 0)
        return status;
    cached_status = view->gvar_advance_status[glyph_id];
    if (cached_status != 0u) {
        if (cached_status != 1u)
            return (FontEngineStatus)(cached_status - 1u);
        *out_delta = view->gvar_advance_deltas[glyph_id];
        return FONT_ENGINE_OK;
    }
    status = fe_sfnt_truetype_outline_points_from_directory(
        &view->directory, glyph_id, view->normalized_axes, view->normalized_axis_count, &points);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_outline_points_clear(&points);
        view->gvar_advance_status[glyph_id] = (unsigned char)(status + 1);
        return status;
    }
    varied_advance = points.phantom_points[1][0] - points.phantom_points[0][0];
    view->gvar_horizontal_phantoms[glyph_id * 2u] = points.phantom_points[0][0];
    view->gvar_horizontal_phantoms[glyph_id * 2u + 1u] = points.phantom_points[1][0];
    fe_sfnt_outline_points_clear(&points);
    if (!fe_sfnt_advance_for_glyph(&view->directory, &view->info, glyph_id, &base_advance))
        return FONT_ENGINE_INVALID_FONT;
    *out_delta = varied_advance - (double)base_advance;
    view->gvar_advance_deltas[glyph_id] = *out_delta;
    view->gvar_advance_status[glyph_id] = 1u;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_view_glyph_lsb(const FontEngineSfntView *view, uint32_t glyph_id,
                                                        double *out_bearing)
{
    uint16_t advance;
    int16_t bearing;
    int32_t right_bearing;
    int inherited;
    double delta = 0.0;

    if (view == 0 || out_bearing == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_id >= view->info.glyph_count || view->info.horizontal_metric_count == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!fe_sfnt_composite_metrics(&view->directory, &view->info, glyph_id, &advance, &bearing,
                                    &right_bearing, &inherited))
        return FONT_ENGINE_INVALID_FONT;
    if (fe_sfnt_hvar_lsb_delta(view->hvar, glyph_id, &delta) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    *out_bearing = (double)bearing + delta;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_view_horizontal_metrics(const FontEngineSfntView *view,
                                                                 uint32_t glyph_id, double *out_advance,
                                                                 double *out_lsb, double *out_rsb,
                                                                 int *out_inherited, int *out_phantom_metrics)
{
    uint16_t advance;
    int16_t left_bearing;
    int32_t right_bearing;
    double advance_delta = 0.0;
    double left_delta = 0.0;

    if (view == 0 || out_advance == 0 || out_lsb == 0 || out_rsb == 0 || out_inherited == 0 ||
        out_phantom_metrics == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_id >= view->info.glyph_count || view->info.horizontal_metric_count == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!fe_sfnt_composite_metrics(&view->directory, &view->info, glyph_id, &advance, &left_bearing,
                                    &right_bearing, out_inherited))
        return FONT_ENGINE_INVALID_FONT;
    *out_phantom_metrics = 0;
    if (font_engine_sfnt_view_advance_delta(view, glyph_id, &advance_delta) != FONT_ENGINE_OK ||
        fe_sfnt_hvar_lsb_delta(view->hvar, glyph_id, &left_delta) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    *out_advance = (double)advance + advance_delta;
    *out_lsb = (double)left_bearing + left_delta;
    *out_rsb = (double)right_bearing;
    if (view->hvar == 0 && view->gvar_horizontal_phantoms != 0) {
        /* With phantom metrics this value is the unnormalized left phantom position. */
        *out_lsb = view->gvar_horizontal_phantoms[glyph_id * 2u];
        *out_rsb = view->gvar_horizontal_phantoms[glyph_id * 2u + 1u];
        *out_phantom_metrics = 1;
    }
    return FONT_ENGINE_OK;
}
