#include "fontengine/reader/Type3FontInternal.h"
#include "fontengine/core/FontEngineShpStrokeRaster.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int fe_type3_similarity(const double m[6])
{
    double a = m[0] * m[0] + m[1] * m[1], b = m[2] * m[2] + m[3] * m[3];
    double dot = m[0] * m[2] + m[1] * m[3], size = fmax(a, b);
    return size > 0.0 && fabs(a - b) <= size * 1.0e-12 && fabs(dot) <= size * 1.0e-12;
}

/* Paths have already been mapped to device space. Stroke in the user space
   defined by the CTM at stroke time, then map the resulting outline back. */
int fe_type3_affine_stroke(const FontEngineVectorCommand *path, uint32_t count, double width,
                            uint32_t cap, uint32_t join, double miter, const double m[6],
                            double magnification, FontEngineVectorCommand **out, uint32_t *out_count)
{
    FontEngineVectorCommand *local = 0, *result = 0;
    FontEngineOutlineCommand *outline = 0;
    uint32_t i, n = 0u;
    double det = m[0] * m[3] - m[1] * m[2];
    FontEngineStatus status;
    *out = 0;
    *out_count = 0u;
    if (!(fabs(det) > 1.0e-24) || !(fabs(det) < 1.0e30))
        return 0;
    if (count > (size_t)-1 / sizeof(*local))
        return 0;
    local = (FontEngineVectorCommand *)malloc((size_t)count * sizeof(*local));
    if (!local && count)
        return 0;
    if (count)
        memcpy(local, path, (size_t)count * sizeof(*local));
    for (i = 0u; i < count; ++i) {
        FontEngineVectorCommand *c = &local[i];
        double *xs[3], *ys[3];
        uint32_t j, k = c->opcode == FONT_ENGINE_VECTOR_CUBIC   ? 3u
                        : c->opcode == FONT_ENGINE_VECTOR_CLOSE ? 0u
                                                                    : 1u;
        xs[0] = &c->x1;
        xs[1] = &c->x2;
        xs[2] = &c->x3;
        ys[0] = &c->y1;
        ys[1] = &c->y2;
        ys[2] = &c->y3;
        for (j = 0u; j < k; ++j) {
            double x = *xs[j] - m[4], y = *ys[j] - m[5];
            *xs[j] = (m[3] * x - m[2] * y) / det;
            *ys[j] = (m[0] * y - m[1] * x) / det;
        }
    }
    /* Bound flattening error in the final normalized font coordinates. */
    if (!(magnification > 0.0 && magnification < 1.0e30)) {
        free(local);
        return 0;
    }
    status = font_engine_vector_stroke_outline(local, count, width, cap, join, miter,
                                                   0.01 / fmax(1.0, magnification), &outline, &n);
    free(local);
    if (status != FONT_ENGINE_OK || n >= (size_t)-1 / sizeof(*result)) {
        free(outline);
        return 0;
    }
    result = (FontEngineVectorCommand *)calloc((size_t)n + 1u, sizeof(*result));
    if (!result) {
        free(outline);
        return 0;
    }
    for (i = 0u; i < n; ++i) {
        const FontEngineOutlineCommand *o = &outline[i];
        FontEngineVectorCommand *c = &result[i];
        double xs[3], ys[3];
        double *dx[3], *dy[3];
        uint32_t j, k;
        xs[0] = o->x1;
        xs[1] = o->x2;
        xs[2] = o->x3;
        ys[0] = o->y1;
        ys[1] = o->y2;
        ys[2] = o->y3;
        dx[0] = &c->x1;
        dx[1] = &c->x2;
        dx[2] = &c->x3;
        dy[0] = &c->y1;
        dy[1] = &c->y2;
        dy[2] = &c->y3;
        switch (o->opcode) {
        case FONT_ENGINE_OUTLINE_MOVE:
            c->opcode = FONT_ENGINE_VECTOR_MOVE;
            k = 1u;
            break;
        case FONT_ENGINE_OUTLINE_LINE:
            c->opcode = FONT_ENGINE_VECTOR_LINE;
            k = 1u;
            break;
        case FONT_ENGINE_OUTLINE_CUBIC:
            c->opcode = FONT_ENGINE_VECTOR_CUBIC;
            k = 3u;
            break;
        case FONT_ENGINE_OUTLINE_CLOSE:
            c->opcode = FONT_ENGINE_VECTOR_CLOSE;
            k = 0u;
            break;
        default:
            free(outline);
            free(result);
            return 0;
        }
        for (j = 0u; j < k; ++j) {
            *dx[j] = m[0] * xs[j] + m[2] * ys[j] + m[4];
            *dy[j] = m[1] * xs[j] + m[3] * ys[j] + m[5];
            if (!(fabs(*dx[j]) <= 1.0e12 && fabs(*dy[j]) <= 1.0e12)) {
                free(outline);
                free(result);
                return 0;
            }
        }
    }
    result[n].opcode = FONT_ENGINE_VECTOR_FILL;
    free(outline);
    *out = result;
    *out_count = n + 1u;
    return 1;
}
