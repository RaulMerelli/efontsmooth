#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>

static int map_point(const FontEngineType3View *view, double *x, double *y, int vector)
{
    double a = *x, b = *y;
    double m0 = view->matrix[0] * view->units_per_em;
    double m1 = view->matrix[1] * view->units_per_em;
    double m2 = view->matrix[2] * view->units_per_em;
    double m3 = view->matrix[3] * view->units_per_em;
    *x = a * m0 + b * m2 + (vector ? 0.0 : view->matrix[4] * view->units_per_em);
    *y = a * m1 + b * m3 + (vector ? 0.0 : view->matrix[5] * view->units_per_em);
    return fabs(*x) <= 1.0e12 && fabs(*y) <= 1.0e12;
}

int fe_type3_apply_font_matrix(FontEngineType3View *view)
{
    uint32_t i, j;
    double determinant = view->matrix[0] * view->matrix[3] - view->matrix[1] * view->matrix[2];
    double stroke_scale = sqrt(fabs(determinant)) * view->units_per_em;
    if (view->has_bbox) {
        double low = 1.0e30, high = -1.0e30;
        for (i = 0u; i < 4u; ++i) {
            double x = view->bbox[(i & 1u) ? 2 : 0];
            double y = view->bbox[(i & 2u) ? 3 : 1];
            if (!map_point(view, &x, &y, 0))
                return 0;
            if (y < low)
                low = y;
            if (y > high)
                high = y;
        }
        view->descent = low;
        view->ascent = high;
    } else {
        view->descent = -0.2 * view->units_per_em;
        view->ascent = 0.8 * view->units_per_em;
    }
    for (i = 0u; i < view->glyph_count; ++i) {
        Type3Glyph *glyph = &view->glyphs[i];
        if (!map_point(view, &glyph->advance, &glyph->advance_y, 1) ||
            !map_point(view, &glyph->secondary_advance_x, &glyph->secondary_advance_y, 1) ||
            !map_point(view, &glyph->secondary_origin_x, &glyph->secondary_origin_y, 1))
            return 0;
        for (j = 0u; j < glyph->command_count; ++j) {
            FontEngineVectorCommand *c = &glyph->commands[j];
            if (c->opcode == FONT_ENGINE_VECTOR_MOVE || c->opcode == FONT_ENGINE_VECTOR_LINE ||
                c->opcode == FONT_ENGINE_VECTOR_CUBIC) {
                if (!map_point(view, &c->x1, &c->y1, 0))
                    return 0;
            }
            if (c->opcode == FONT_ENGINE_VECTOR_CUBIC &&
                (!map_point(view, &c->x2, &c->y2, 0) || !map_point(view, &c->x3, &c->y3, 0)))
                return 0;
            if (c->opcode == FONT_ENGINE_VECTOR_STROKE)
                c->stroke_width *= stroke_scale;
        }
        for (j = 0u; j < glyph->text_run_count; ++j) {
            Type3TextRun *run = &glyph->text_runs[j];
            if (view->matrix[1] != 0.0 || view->matrix[2] != 0.0 ||
                !map_point(view, &run->offset_x, &run->offset_y, 0))
                return 0;
            run->scale_x *= view->matrix[0] * view->units_per_em;
            run->scale_y *= view->matrix[3] * view->units_per_em;
        }
    }
    return 1;
}
