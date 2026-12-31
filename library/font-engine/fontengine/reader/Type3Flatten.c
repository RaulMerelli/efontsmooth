#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE3_FLATTEN_LIMIT 100000u

typedef struct Point {
    double x, y;
} Point;

typedef struct Path {
    FontEngineVectorCommand *commands;
    uint32_t count, capacity;
    double tolerance_squared;
} Path;

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int append(Path *p, const FontEngineVectorCommand *command)
{
    FontEngineVectorCommand *next;
    uint32_t capacity;
    if (p->count >= TYPE3_FLATTEN_LIMIT)
        return 0;
    if (p->count == p->capacity) {
        capacity = p->capacity ? p->capacity * 2u : 32u;
        if (capacity > TYPE3_FLATTEN_LIMIT)
            capacity = TYPE3_FLATTEN_LIMIT;
        next = (FontEngineVectorCommand *)realloc(p->commands, (size_t)capacity * sizeof(*next));
        if (!next)
            return 0;
        p->commands = next;
        p->capacity = capacity;
    }
    p->commands[p->count++] = *command;
    return 1;
}

static Point midpoint(Point a, Point b)
{
    Point p;
    p.x = (a.x + b.x) * 0.5;
    p.y = (a.y + b.y) * 0.5;
    return p;
}

/* Distance to the segment also detects collinear curves that double back. */
static double distance_squared(Point a, Point b, Point p)
{
    double dx = b.x - a.x, dy = b.y - a.y;
    double length = dx * dx + dy * dy, t = 0.0;
    if (length > 0.0)
        t = fmax(0.0, fmin(1.0, ((p.x - a.x) * dx + (p.y - a.y) * dy) / length));
    dx = p.x - (a.x + t * dx);
    dy = p.y - (a.y + t * dy);
    return dx * dx + dy * dy;
}

static int cubic(Path *path, Point a, Point b, Point c, Point d, uint32_t depth)
{
    Point ab, bc, cd, abc, bcd, middle;
    if (depth >= 16u || (distance_squared(a, d, b) <= path->tolerance_squared &&
                         distance_squared(a, d, c) <= path->tolerance_squared)) {
        FontEngineVectorCommand line;
        memset(&line, 0, sizeof(line));
        line.opcode = FONT_ENGINE_VECTOR_LINE;
        line.x1 = d.x;
        line.y1 = d.y;
        return append(path, &line);
    }
    ab = midpoint(a, b);
    bc = midpoint(b, c);
    cd = midpoint(c, d);
    abc = midpoint(ab, bc);
    bcd = midpoint(bc, cd);
    middle = midpoint(abc, bcd);
    return cubic(path, a, ab, abc, middle, depth + 1u) && cubic(path, middle, bcd, cd, d, depth + 1u);
}

static int flatten(PsExecution *s)
{
    Path path;
    Point current = {0, 0}, start = {0, 0};
    double units = s->font_view ? s->font_view->units_per_em : 1000.0;
    double tolerance = s->state.flatness * units / 1000.0;
    uint32_t i;
    int active = 0;
    memset(&path, 0, sizeof(path));
    /* Type 3 glyphs are compiled at a virtual 1000 pixels per em. */
    path.tolerance_squared = tolerance * tolerance;
    for (i = 0u; i < s->current_path_count; ++i) {
        const FontEngineVectorCommand *c = &s->current_path[i];
        Point end;
        end.x = c->x1;
        end.y = c->y1;
        if (c->opcode == FONT_ENGINE_VECTOR_CUBIC) {
            Point b, control;
            b.x = c->x1;
            b.y = c->y1;
            control.x = c->x2;
            control.y = c->y2;
            end.x = c->x3;
            end.y = c->y3;
            if (!active || !cubic(&path, current, b, control, end, 0u))
                goto fail;
        } else {
            if (c->opcode == FONT_ENGINE_VECTOR_MOVE) {
                start = end;
                active = 1;
            } else if (!active || (c->opcode != FONT_ENGINE_VECTOR_LINE &&
                                   c->opcode != FONT_ENGINE_VECTOR_CLOSE))
                goto fail;
            if (!append(&path, c))
                goto fail;
            if (c->opcode == FONT_ENGINE_VECTOR_CLOSE)
                end = start;
        }
        current = end;
    }
    free(s->current_path);
    s->current_path = path.commands;
    s->current_path_count = path.count;
    s->current_path_capacity = path.capacity;
    return 1;
fail:
    free(path.commands);
    return 0;
}

int fe_type3_flatten_operator(const unsigned char *op, uint32_t length, PsExecution *s)
{
    if (named(op, length, "flattenpath"))
        return flatten(s);
    if (named(op, length, "setflat")) {
        double value;
        if (!fe_type3_pop_numbers(s, 1u, &value))
            return 0;
        s->state.flatness = fmax(0.2, fmin(100.0, value));
        return 1;
    }
    if (named(op, length, "currentflat")) {
        PsValue *value;
        if (s->stack_count >= 256u)
            return 0;
        value = &s->stack[s->stack_count++];
        memset(value, 0, sizeof(*value));
        value->kind = FE_PS_NUMBER;
        value->number = s->state.flatness;
        return 1;
    }
    return -1;
}
