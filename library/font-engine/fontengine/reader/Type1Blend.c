#include "fontengine/reader/Type1FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct BlendCursor {
    const unsigned char *p;
    const unsigned char *end;
} BlendCursor;

static int space(unsigned char c)
{
    return c == 0 || c == 9 || c == 10 || c == 12 || c == 13 || c == 32;
}

static int delimiter(unsigned char c)
{
    return space(c) || c == '[' || c == ']' || c == '{' || c == '}' || c == '(' || c == ')' || c == '<' ||
           c == '>' || c == '/' || c == '%';
}

/* Skip comments and strings as well as tokens when looking for dictionary keys. */
static int token(BlendCursor *c, const unsigned char **start, size_t *length)
{
    while (c->p < c->end) {
        unsigned char ch = *c->p;
        if (space(ch)) {
            ++c->p;
        } else if (ch == '%') {
            while (c->p < c->end && *c->p != '\n' && *c->p != '\r')
                ++c->p;
        } else if (ch == '(') {
            unsigned int depth = 1u;
            ++c->p;
            while (c->p < c->end && depth != 0u) {
                ch = *c->p++;
                if (ch == '\\' && c->p < c->end)
                    ++c->p;
                else if (ch == '(')
                    ++depth;
                else if (ch == ')')
                    --depth;
            }
        } else {
            *start = c->p++;
            if (ch == '/' || !delimiter(ch))
                while (c->p < c->end && !delimiter(*c->p))
                    ++c->p;
            *length = (size_t)(c->p - *start);
            return 1;
        }
    }
    return 0;
}

static int equal(const unsigned char *p, size_t n, const char *s)
{
    return n == strlen(s) && memcmp(p, s, n) == 0;
}

static int key(BlendCursor *c, const char *name)
{
    const unsigned char *p = 0;
    size_t n = 0;
    while (token(c, &p, &n))
        if (equal(p, n, name))
            return 1;
    return 0;
}

static int symbol(BlendCursor *c, const char *s)
{
    const unsigned char *p;
    size_t n;
    return token(c, &p, &n) && equal(p, n, s);
}

static int number(BlendCursor *c, double *value)
{
    const unsigned char *p;
    size_t n;
    char buf[64], *end;
    if (!token(c, &p, &n) || n == 0 || n >= sizeof(buf))
        return 0;
    memcpy(buf, p, n);
    buf[n] = 0;
    *value = strtod(buf, &end);
    return end == buf + n && *value == *value && fabs(*value) <= 1.0e9;
}

static BlendCursor beginning(const Type1Program *program)
{
    BlendCursor c;
    c.p = program->clear_text;
    c.end = c.p + program->clear_length;
    return c;
}

static uint32_t axis_tag(const unsigned char *p, size_t n)
{
    if (equal(p, n, "/Weight"))
        return 0x77676874u; /* wght */
    if (equal(p, n, "/Width"))
        return 0x77647468u; /* wdth */
    if (equal(p, n, "/OpticalSize"))
        return 0x6f70737au; /* opsz */
    return 0u;
}

/* Interpolate a rectangular design grid, including intermediate masters. */
static int grid_weights(Type1Blend *blend, const double positions[][FE_TYPE1_MAX_AXES], uint32_t axes,
                        double *coordinates)
{
    double low[FE_TYPE1_MAX_AXES], high[FE_TYPE1_MAX_AXES];
    uint32_t i, j, k;
    for (j = 0u; j < axes; ++j) {
        low[j] = -1.0;
        high[j] = 2.0;
        if (coordinates[j] == 1.0e30) {
            double coordinate = 0.0;
            for (i = 0u; i < blend->count; ++i)
                coordinate += blend->weights[i] * positions[i][j];
            coordinates[j] = coordinate;
        }
        for (i = 0u; i < blend->count; ++i) {
            double p = positions[i][j];
            if (p <= coordinates[j] && p > low[j])
                low[j] = p;
            if (p >= coordinates[j] && p < high[j])
                high[j] = p;
        }
        if (low[j] < 0.0 || high[j] > 1.0)
            return 0;
    }
    for (i = 0u; i < blend->count; ++i) {
        double weight = 1.0;
        for (k = 0u; k < i; ++k)
            if (memcmp(positions[i], positions[k], axes * sizeof(double)) == 0)
                return 0;
        for (j = 0u; j < axes; ++j) {
            double p = positions[i][j];
            if (p == low[j] && p == high[j])
                continue;
            if (p == low[j])
                weight *= (high[j] - coordinates[j]) / (high[j] - low[j]);
            else if (p == high[j])
                weight *= (coordinates[j] - low[j]) / (high[j] - low[j]);
            else
                weight = 0.0;
        }
        blend->weights[i] = weight;
    }
    {
        double total = 0.0;
        for (i = 0u; i < blend->count; ++i)
            total += blend->weights[i];
        return fabs(total - 1.0) <= 0.000001;
    }
}

static int read_coordinates(const Type1Program *program, const FontEngineVariationAxis *axes,
                            uint32_t requested, double *coordinates, uint32_t *axis_count)
{
    BlendCursor c = beginning(program);
    uint32_t i, j, count = 0u, matched = 0u;
    uint32_t tags[FE_TYPE1_MAX_AXES];
    const unsigned char *p;
    size_t n;
    if (!key(&c, "/BlendAxisTypes") || !symbol(&c, "["))
        return 0;
    for (;;) {
        if (!token(&c, &p, &n))
            return 0;
        if (equal(p, n, "]"))
            break;
        if (count == FE_TYPE1_MAX_AXES)
            return 0;
        i = count++;
        tags[i] = axis_tag(p, n);
        if (tags[i] == 0u)
            return 0;
        for (j = 0u; j < i; ++j)
            if (tags[j] == tags[i])
                return 0;
        coordinates[i] = 1.0e30;
        for (j = 0u; j < requested; ++j)
            if (axes[j].tag == tags[i]) {
                if (coordinates[i] != 1.0e30 || !(axes[j].value >= -1.0e9 && axes[j].value <= 1.0e9))
                    return 0;
                ++matched;
                coordinates[i] = axes[j].value;
            }
    }
    if (count == 0u || matched != requested)
        return 0;
    *axis_count = count;
    c = beginning(program);
    if (!key(&c, "/BlendDesignMap") || !symbol(&c, "["))
        return 0;
    for (i = 0u; i < count; ++i) {
        double d[12], b[12];
        unsigned int points = 0u;
        if (!symbol(&c, "["))
            return 0;
        while (points < 12u) {
            BlendCursor save = c;
            if (!token(&c, &p, &n))
                return 0;
            if (!equal(p, n, "[")) {
                c = save;
                break;
            }
            if (n != 1u)
                return 0;
            if (!number(&c, &d[points]) || !number(&c, &b[points]) || !symbol(&c, "]"))
                return 0;
            if (b[points] < 0.0 || b[points] > 1.0 || (points != 0u && d[points] <= d[points - 1u]))
                return 0;
            ++points;
        }
        if (points < 2u || !symbol(&c, "]"))
            return 0;
        if (coordinates[i] == 1.0e30)
            continue;
        if (coordinates[i] <= d[0])
            coordinates[i] = b[0];
        else if (coordinates[i] >= d[points - 1u])
            coordinates[i] = b[points - 1u];
        else {
            for (j = 1u; j < points && coordinates[i] > d[j]; ++j) {
            }
            coordinates[i] =
                b[j - 1u] + (coordinates[i] - d[j - 1u]) * (b[j] - b[j - 1u]) / (d[j] - d[j - 1u]);
        }
        if (!(coordinates[i] >= 0.0 && coordinates[i] <= 1.0))
            return 0;
    }
    return symbol(&c, "]");
}

int fe_type1_read_blend(const Type1Program *program, const FontEngineVariationAxis *axes,
                         uint32_t axis_count, Type1Blend *blend)
{
    BlendCursor c = beginning(program);
    double sum = 0.0, coordinates[FE_TYPE1_MAX_AXES], positions[FE_TYPE1_MAX_MASTERS][FE_TYPE1_MAX_AXES];
    uint32_t i, j, design_axes = 0u;
    const unsigned char *p = 0;
    size_t n = 0;
    memset(blend, 0, sizeof(*blend));
    if (!key(&c, "/WeightVector"))
        return axis_count == 0u;
    if (!symbol(&c, "["))
        return 0;
    while (token(&c, &p, &n)) {
        BlendCursor value;
        if (equal(p, n, "]"))
            break;
        if (blend->count >= FE_TYPE1_MAX_MASTERS)
            return 0;
        value.p = p;
        value.end = p + n;
        if (!number(&value, &blend->weights[blend->count]))
            return 0;
        sum += blend->weights[blend->count++];
    }
    if (p == 0 || !equal(p, n, "]") || blend->count < 2u || fabs(sum - 1.0) > 0.001)
        return 0;
    if (axis_count == 0u)
        return 1;
    if (axes == 0 || axis_count > FE_TYPE1_MAX_AXES ||
        !read_coordinates(program, axes, axis_count, coordinates, &design_axes))
        return 0;
    c = beginning(program);
    if (!key(&c, "/BlendDesignPositions") || !symbol(&c, "["))
        return 0;
    for (i = 0u; i < blend->count; ++i) {
        if (!symbol(&c, "["))
            return 0;
        for (j = 0u; j < design_axes; ++j)
            if (!number(&c, &positions[i][j]) || positions[i][j] < 0.0 || positions[i][j] > 1.0)
                return 0;
        if (!symbol(&c, "]"))
            return 0;
    }
    if (!symbol(&c, "]"))
        return 0;
    return grid_weights(blend, (const double (*)[FE_TYPE1_MAX_AXES])positions, design_axes, coordinates);
}

int fe_type1_blend_results(const Type1Blend *blend, uint32_t subr, const double *arguments,
                            uint32_t count, double *results, uint32_t *result_count)
{
    static const unsigned int outputs[] = {1u, 2u, 3u, 4u, 6u};
    uint32_t n, i, j;
    if (blend == 0 || blend->count < 2u || subr < 14u || subr > 18u)
        return 0;
    n = outputs[subr - 14u];
    if (count != n * blend->count || *result_count > 256u - n)
        return 0;
    for (i = n; i != 0u; --i) {
        double value = arguments[i - 1u];
        for (j = 1u; j < blend->count; ++j)
            value += blend->weights[j] * arguments[n + (i - 1u) * (blend->count - 1u) + j - 1u];
        if (value != value || fabs(value) > 1.0e7)
            return 0;
        results[(*result_count)++] = value;
    }
    return 1;
}

/* The Blend dictionary stores each FontBBox coordinate as a master procedure. */
int fe_type1_blend_bbox(const Type1Program *program, const Type1Blend *blend, double *bbox, int *found)
{
    BlendCursor c = beginning(program);
    uint32_t coordinate, master;
    const unsigned char *p;
    size_t n;
    *found = 0;
    if (blend->count < 2u || !key(&c, "/Blend"))
        return 1;
    if (!key(&c, "/FontBBox"))
        return 0;
    if (!token(&c, &p, &n) || !(equal(p, n, "{") || equal(p, n, "[")))
        return 0;
    {
        int array = equal(p, n, "[");
        for (coordinate = 0u; coordinate < 4u; ++coordinate) {
            int inner_array;
            if (!token(&c, &p, &n) || !(equal(p, n, "{") || equal(p, n, "[")))
                return 0;
            inner_array = equal(p, n, "[");
            bbox[coordinate] = 0.0;
            for (master = 0u; master < blend->count; ++master) {
                double value;
                if (!number(&c, &value))
                    return 0;
                bbox[coordinate] += value * blend->weights[master];
            }
            if (!symbol(&c, inner_array ? "]" : "}"))
                return 0;
        }
        if (!symbol(&c, array ? "]" : "}"))
            return 0;
    }
    if (bbox[0] > bbox[2] || bbox[1] > bbox[3])
        return 0;
    *found = 1;
    return 1;
}
