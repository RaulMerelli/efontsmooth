#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int user_point(const PsGraphicsState *s, double *x, double *y)
{
    double d = s->scale_x * s->scale_y - s->skew_x * s->skew_y;
    double dx = *x - s->offset_x, dy = *y - s->offset_y;
    if (d == 0.0 || !isfinite(d))
        return 0;
    *x = (s->scale_y * dx - s->skew_x * dy) / d;
    *y = (s->scale_x * dy - s->skew_y * dx) / d;
    return isfinite(*x) && isfinite(*y);
}

static int push_number(PsExecution *s, double x)
{
    PsValue *v;
    if (s->stack_count >= 256u || !isfinite(x))
        return 0;
    v = &s->stack[s->stack_count++];
    memset(v, 0, sizeof(*v));
    v->kind = FE_PS_NUMBER;
    v->number = x;
    return 1;
}

/* PLRM pathbbox bounds the path in device space, including control points,
   then maps the four corners into the current user space. */
static int path_bbox(PsExecution *s)
{
    double box[4] = {0, 0, 0, 0}, user[4] = {0, 0, 0, 0};
    uint32_t i, n = s->current_path_count;
    int have = 0, corner;
    if (!n)
        return 0;
    if (n > 1u && s->current_path[n - 1u].opcode == FONT_ENGINE_VECTOR_MOVE)
        --n;
    for (i = 0u; i < n; ++i) {
        const FontEngineVectorCommand *c = &s->current_path[i];
        unsigned int j, points = c->opcode == FONT_ENGINE_VECTOR_CUBIC   ? 3u
                                 : c->opcode == FONT_ENGINE_VECTOR_CLOSE ? 0u
                                                                             : 1u;
        double x[3], y[3];
        x[0] = c->x1;
        x[1] = c->x2;
        x[2] = c->x3;
        y[0] = c->y1;
        y[1] = c->y2;
        y[2] = c->y3;
        for (j = 0u; j < points; ++j) {
            if (!have || x[j] < box[0])
                box[0] = x[j];
            if (!have || y[j] < box[1])
                box[1] = y[j];
            if (!have || x[j] > box[2])
                box[2] = x[j];
            if (!have || y[j] > box[3])
                box[3] = y[j];
            have = 1;
        }
    }
    if (!have)
        return 0;
    for (corner = 0; corner < 4; ++corner) {
        double x = box[(corner & 1) ? 2 : 0], y = box[(corner & 2) ? 3 : 1];
        if (!user_point(&s->state, &x, &y))
            return 0;
        if (!corner || x < user[0])
            user[0] = x;
        if (!corner || y < user[1])
            user[1] = y;
        if (!corner || x > user[2])
            user[2] = x;
        if (!corner || y > user[3])
            user[3] = y;
    }
    for (i = 0u; i < 4u; ++i)
        if (!push_number(s, user[i]))
            return 0;
    return 1;
}

static FontEngineVectorCommand path_command(uint32_t opcode, double x, double y)
{
    FontEngineVectorCommand c;
    memset(&c, 0, sizeof(c));
    c.opcode = (FontEngineVectorCommandOpcode)opcode;
    c.x1 = x;
    c.y1 = y;
    return c;
}

static void endpoint(const FontEngineVectorCommand *c, double *x, double *y)
{
    *x = c->opcode == FONT_ENGINE_VECTOR_CUBIC ? c->x3 : c->x1;
    *y = c->opcode == FONT_ENGINE_VECTOR_CUBIC ? c->y3 : c->y1;
}

/* Reverse each subpath; keep its closing line as closepath. */
static int reverse_path(PsExecution *s)
{
    uint32_t first = 0u, out = 0u, n = s->current_path_count;
    FontEngineVectorCommand *p = s->current_path, *result;
    if (!n)
        return 1;
    result = (FontEngineVectorCommand *)malloc((size_t)n * sizeof(*result));
    if (!result)
        return 0;
    while (first < n) {
        uint32_t end = first + 1u, last, i;
        int closed;
        double x, y;
        if (p[first].opcode != FONT_ENGINE_VECTOR_MOVE) {
            free(result);
            return 0;
        }
        while (end < n && p[end].opcode != FONT_ENGINE_VECTOR_MOVE)
            ++end;
        closed = p[end - 1u].opcode == FONT_ENGINE_VECTOR_CLOSE;
        last = end - 1u - (closed ? 1u : 0u);
        endpoint(&p[last], &x, &y);
        result[out++] = path_command(FONT_ENGINE_VECTOR_MOVE, x, y);
        for (i = last; i > first; --i) {
            FontEngineVectorCommand c = p[i];
            endpoint(&p[i - 1u], &x, &y);
            if (c.opcode == FONT_ENGINE_VECTOR_CUBIC) {
                double cx = c.x1, cy = c.y1;
                c.x1 = c.x2;
                c.y1 = c.y2;
                c.x2 = cx;
                c.y2 = cy;
                c.x3 = x;
                c.y3 = y;
            } else if (c.opcode == FONT_ENGINE_VECTOR_LINE) {
                c.x1 = x;
                c.y1 = y;
            } else {
                free(result);
                return 0;
            }
            result[out++] = c;
        }
        if (closed)
            result[out++] = path_command(FONT_ENGINE_VECTOR_CLOSE, 0.0, 0.0);
        first = end;
    }
    memcpy(p, result, (size_t)out * sizeof(*p));
    s->current_path_count = out;
    free(result);
    return 1;
}

static int path_forall(PsExecution *s, uint32_t depth)
{
    PsValue procedures[4];
    FontEngineVectorCommand *path;
    uint32_t i, n = s->current_path_count;
    int ok = 1;
    if (s->stack_count < 4u)
        return 0;
    memcpy(procedures, s->stack + s->stack_count - 4u, sizeof(procedures));
    for (i = 0u; i < 4u; ++i)
        if (!fe_type3_is_procedure(&procedures[i]) || procedures[i].access >= 3u)
            return 0;
    s->stack_count -= 4u;
    if (!n)
        return 1;
    path = (FontEngineVectorCommand *)malloc((size_t)n * sizeof(*path));
    if (!path)
        return 0;
    memcpy(path, s->current_path, (size_t)n * sizeof(*path));
    ++s->loop_depth;
    for (i = 0u; i < n && ok; ++i) {
        const FontEngineVectorCommand *c = &path[i];
        double x[3], y[3];
        unsigned int j, k, which, points;
        x[0] = c->x1;
        x[1] = c->x2;
        x[2] = c->x3;
        y[0] = c->y1;
        y[1] = c->y2;
        y[2] = c->y3;
        switch (c->opcode) {
        case FONT_ENGINE_VECTOR_MOVE:
            which = 0u;
            points = 1u;
            break;
        case FONT_ENGINE_VECTOR_LINE:
            which = 1u;
            points = 1u;
            break;
        case FONT_ENGINE_VECTOR_CUBIC:
            which = 2u;
            points = 3u;
            break;
        case FONT_ENGINE_VECTOR_CLOSE:
            which = 3u;
            points = 0u;
            break;
        default:
            ok = 0;
            continue;
        }
        for (j = 0u; j < points && ok; ++j) {
            ok = user_point(&s->state, &x[j], &y[j]);
            for (k = 0u; k < 2u && ok; ++k)
                ok = push_number(s, k ? y[j] : x[j]);
        }
        if (ok)
            ok = fe_type3_run_value(s, &procedures[which], depth + 1u);
        if (s->control)
            break;
    }
    free(path);
    return ok && fe_type3_loop_leave(s);
}

int fe_type3_path_query(const unsigned char *op, uint32_t length, PsExecution *s, uint32_t depth)
{
    int flatten = fe_type3_flatten_operator(op, length, s);
    if (flatten >= 0)
        return flatten;
    if (named(op, length, "pathbbox"))
        return path_bbox(s);
    if (named(op, length, "pathforall"))
        return path_forall(s, depth);
    if (named(op, length, "reversepath"))
        return reverse_path(s);
    return -1;
}
