#include "fontengine/core/FontEngineInternal.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

/* Bound the actual join angles; the miter limit is a ceiling, not padding. */
static double type3_join_padding(const FontEngineOutlineCommand *path, uint32_t count,
                                 double radius, double limit)
{
    double padding = radius, px = 0.0, py = 0.0, sx = 0.0, sy = 0.0;
    double dx = 0.0, dy = 0.0, first_dx = 0.0, first_dy = 0.0;
    uint32_t i;
    int previous = 0;
    for (i = 0u; i < count; ++i) {
        const FontEngineOutlineCommand *c = &path[i];
        double ax, ay, bx, by, ex, ey, al, bl, cosine, factor;
        if (c->opcode == FONT_ENGINE_OUTLINE_MOVE) {
            px = sx = c->x1; py = sy = c->y1;
            previous = 0;
            continue;
        }
        if (c->opcode == FONT_ENGINE_OUTLINE_CLOSE) {
            ax = bx = sx - px; ay = by = sy - py; ex = sx; ey = sy;
        } else if (c->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            ax = c->x1 - px; ay = c->y1 - py;
            if (ax == 0.0 && ay == 0.0) { ax = c->x2 - px; ay = c->y2 - py; }
            ex = c->x3; ey = c->y3;
            bx = ex - c->x2; by = ey - c->y2;
            if (bx == 0.0 && by == 0.0) { bx = ex - c->x1; by = ey - c->y1; }
        } else {
            ex = c->x1; ey = c->y1;
            ax = bx = ex - px; ay = by = ey - py;
        }
        al = sqrt(ax * ax + ay * ay);
        bl = sqrt(dx * dx + dy * dy);
        if (al > 0.0 && bl > 0.0 && previous) {
            cosine = (ax * dx + ay * dy) / (al * bl);
            factor = 1.0 + cosine > 0.0 ? sqrt(2.0 / (1.0 + cosine)) : limit + 1.0;
            if (factor <= limit && factor * radius > padding) padding = factor * radius;
        }
        if (!previous && al > 0.0) { first_dx = ax; first_dy = ay; }
        if (c->opcode == FONT_ENGINE_OUTLINE_CLOSE) {
            al = sqrt(first_dx * first_dx + first_dy * first_dy);
            bl = sqrt(bx * bx + by * by);
            if (al > 0.0 && bl > 0.0) {
                cosine = (first_dx * bx + first_dy * by) / (al * bl);
                factor = 1.0 + cosine > 0.0 ? sqrt(2.0 / (1.0 + cosine)) : limit + 1.0;
                if (factor <= limit && factor * radius > padding) padding = factor * radius;
            }
            previous = 0; dx = dy = 0.0;
        } else if (bx != 0.0 || by != 0.0) {
            dx = bx; dy = by; previous = 1;
        }
        px = ex; py = ey;
    }
    return padding;
}

FontEngineStatus font_engine_type3_bounds(
    FontEngine *engine, const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    double *left, double *top, double *right, double *bottom)
{
    FontEngineVectorCommand *vectors = 0;
    FontEngineOutlineCommand *outline = 0;
    FontEngineStatus status;
    uint32_t count = 0u, index, used = 0u;
    int has_bounds = 0;
    int has_clip = 0, empty_clip = 0;
    double clip_l = 0.0, clip_t = 0.0, clip_r = 0.0, clip_b = 0.0;
    if (left == 0 || top == 0 || right == 0 || bottom == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *left = *top = *right = *bottom = 0.0;
    status = font_engine_glyph_vector(engine, font, face_identity, glyph_id, 0, 0u, &count);
    if (status == FONT_ENGINE_OK && count == 0u)
        return status;
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL || count == 0u)
        return status;
    if (count > (size_t)-1 / sizeof(*vectors) || count > (size_t)-1 / sizeof(*outline))
        return FONT_ENGINE_OUT_OF_MEMORY;
    vectors = (FontEngineVectorCommand *)malloc((size_t)count * sizeof(*vectors));
    outline = (FontEngineOutlineCommand *)malloc((size_t)count * sizeof(*outline));
    if (vectors == 0 || outline == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto cleanup;
    }
    status = font_engine_glyph_vector(engine, font, face_identity, glyph_id, vectors, count, &count);
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    for (index = 0u; index < count; ++index) {
        const FontEngineVectorCommand *v = &vectors[index];
        FontEngineOutlineCommand *o;
        if (v->opcode == FONT_ENGINE_VECTOR_COLOR) continue;
        if (v->opcode == FONT_ENGINE_VECTOR_CLIP || v->opcode == FONT_ENGINE_VECTOR_EOCLIP) {
            double l, t, r, b;
            if (used == 0u) empty_clip = 1;
            else {
                status = font_engine_measure_outline(outline, used, &l, &t, &r, &b);
                if (status != FONT_ENGINE_OK) goto cleanup;
                if (!has_clip || l > clip_l) clip_l = l;
                if (!has_clip || t < clip_t) clip_t = t;
                if (!has_clip || r < clip_r) clip_r = r;
                if (!has_clip || b > clip_b) clip_b = b;
                has_clip = 1;
                if (clip_l >= clip_r || clip_b >= clip_t) empty_clip = 1;
            }
            used = 0u;
            continue;
        }
        if (v->opcode == FONT_ENGINE_VECTOR_FILL || v->opcode == FONT_ENGINE_VECTOR_EOFILL ||
            v->opcode == FONT_ENGINE_VECTOR_STROKE) {
            double l, t, r, b, padding = 0.0;
            if (used == 0u)
                continue;
            status = font_engine_measure_outline(outline, used, &l, &t, &r, &b);
            if (status != FONT_ENGINE_OK)
                goto cleanup;
            if (v->opcode == FONT_ENGINE_VECTOR_STROKE)
                padding = v->stroke_width * (v->line_cap == 2u ? 0.7071067811865476 : 0.5);
            if (v->opcode == FONT_ENGINE_VECTOR_STROKE && v->x2 == 0.0) {
                double miter_padding = type3_join_padding(outline, used, v->stroke_width * 0.5, v->y2);
                if (miter_padding > padding) padding = miter_padding;
            }
            l -= padding; t += padding; r += padding; b -= padding;
            if (has_clip) {
                if (l < clip_l) l = clip_l;
                if (t > clip_t) t = clip_t;
                if (r > clip_r) r = clip_r;
                if (b < clip_b) b = clip_b;
            }
            if (empty_clip || l >= r || b >= t) {
                used = 0u; has_clip = empty_clip = 0;
                continue;
            }
            if (!has_bounds || l < *left) *left = l;
            if (!has_bounds || t > *top) *top = t;
            if (!has_bounds || r > *right) *right = r;
            if (!has_bounds || b < *bottom) *bottom = b;
            has_bounds = 1;
            used = 0u;
            has_clip = empty_clip = 0;
            continue;
        }
        o = &outline[used++];
        memset(o, 0, sizeof(*o));
        switch (v->opcode) {
        case FONT_ENGINE_VECTOR_MOVE: o->opcode = FONT_ENGINE_OUTLINE_MOVE; break;
        case FONT_ENGINE_VECTOR_LINE: o->opcode = FONT_ENGINE_OUTLINE_LINE; break;
        case FONT_ENGINE_VECTOR_CUBIC: o->opcode = FONT_ENGINE_OUTLINE_CUBIC; break;
        case FONT_ENGINE_VECTOR_CLOSE: o->opcode = FONT_ENGINE_OUTLINE_CLOSE; break;
        default: status = FONT_ENGINE_UNSUPPORTED; goto cleanup;
        }
        o->x1 = v->x1; o->y1 = v->y1;
        o->x2 = v->x2; o->y2 = v->y2;
        o->x3 = v->x3; o->y3 = v->y3;
    }
cleanup:
    free(outline);
    free(vectors);
    return status;
}
