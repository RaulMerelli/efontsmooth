#include "fontengine/reader/Type1Matrix.h"

#include <math.h>

static int map_point(const FontEngineType1View *view, const double matrix[6],
                     double *x, double *y, int vector)
{
    double a = *x, b = *y;
    double scale = view->units_per_em;
    *x = a * (matrix[0] * scale) + b * (matrix[2] * scale) + (vector ? 0.0 : matrix[4] * scale);
    *y = a * (matrix[1] * scale) + b * (matrix[3] * scale) + (vector ? 0.0 : matrix[5] * scale);
    return fabs(*x) <= 1.0e12 && fabs(*y) <= 1.0e12;
}

int fe_type1_matrix_metrics(FontEngineType1View *view, double matrix[6], const double *bbox)
{
    double magnitude = sqrt(matrix[0] * matrix[0] + matrix[1] * matrix[1]);
    double determinant = matrix[0] * matrix[3] - matrix[1] * matrix[2];
    uint32_t index;
    if (!(magnitude >= 1.0e-9) || fabs(determinant) < 1.0e-18)
        return 0;
    view->units_per_em = 1.0 / magnitude;
    if (bbox == 0) {
        view->descent = -0.2 * view->units_per_em;
        view->ascent = 0.8 * view->units_per_em;
        return 1;
    }
    view->descent = 1.0e30;
    view->ascent = -1.0e30;
    for (index = 0u; index < 4u; ++index) {
        double x = bbox[(index & 1u) ? 2 : 0];
        double y = bbox[(index & 2u) ? 3 : 1];
        if (!map_point(view, matrix, &x, &y, 0))
            return 0;
        if (y < view->descent)
            view->descent = y;
        if (y > view->ascent)
            view->ascent = y;
    }
    return view->ascent > view->descent;
}

int fe_type1_apply_matrix(FontEngineType1View *view, const double matrix[6])
{
    uint32_t index, command_index;
    double stroke_scale = sqrt(fabs(matrix[0] * matrix[3] - matrix[1] * matrix[2])) * view->units_per_em;
    double hint_matrix[6];
    int diagonal = matrix[1] == 0.0 && matrix[2] == 0.0;
    int swapped = matrix[0] == 0.0 && matrix[3] == 0.0;
    view->hints_axis_aligned = view->hints_supported && (diagonal || swapped);
    view->hints_axes_swapped = swapped;
    hint_matrix[0] = fabs(matrix[swapped ? 1 : 0]);
    hint_matrix[1] = hint_matrix[2] = 0.0;
    hint_matrix[3] = fabs(matrix[swapped ? 2 : 3]);
    view->hints_x_sign = matrix[swapped ? 1 : 0] < 0.0 ? -1 : 1;
    view->hints_y_sign = matrix[swapped ? 2 : 3] < 0.0 ? -1 : 1;
    hint_matrix[4] = view->hints_x_sign * matrix[swapped ? 5 : 4];
    hint_matrix[5] = view->hints_y_sign * matrix[swapped ? 4 : 5];
    if (view->hints_axis_aligned)
        fe_type1_transform_hints(view, hint_matrix);
    for (index = 0u; index < view->glyph_count; ++index) {
        Type1Glyph *glyph = &view->glyphs[index];
        if (view->hints_axis_aligned)
            fe_type1_transform_flex(glyph, hint_matrix, view->units_per_em);
        if (view->hints_axis_aligned)
            fe_type1_transform_counters(glyph->counters, hint_matrix[0] * view->units_per_em,
                                         hint_matrix[3] * view->units_per_em, hint_matrix[4] * view->units_per_em,
                                         hint_matrix[5] * view->units_per_em);
        if (view->hints_axis_aligned)
            for (command_index = 0u; command_index < glyph->hint_count; ++command_index) {
                Type1HintEvent *event = &glyph->hint_events[command_index];
                double factor = hint_matrix[event->stem.vertical ? 0 : 3] * view->units_per_em;
                double offset = hint_matrix[event->stem.vertical ? 4 : 5] * view->units_per_em;
                event->stem.low = event->stem.low * factor + offset;
                event->stem.high = event->stem.high * factor + offset;
            }
        if (!map_point(view, matrix, &glyph->advance, &glyph->advance_y, 1))
            return 0;
        for (command_index = 0u; command_index < glyph->command_count; ++command_index) {
            FontEngineOutlineCommand *command = &glyph->commands[command_index];
            if (command->opcode == FONT_ENGINE_OUTLINE_CLOSE)
                continue;
            if (!map_point(view, matrix, &command->x1, &command->y1, 0))
                return 0;
            if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC &&
                (!map_point(view, matrix, &command->x2, &command->y2, 0) ||
                 !map_point(view, matrix, &command->x3, &command->y3, 0)))
                return 0;
        }
    }
    view->stroke_width *= stroke_scale;
    return 1;
}
