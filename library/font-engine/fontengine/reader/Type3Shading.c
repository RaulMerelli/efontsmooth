#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

/* Axial shadings are lowered to bounded, colored vector fills. The projection
   is evaluated in the user space at shfill, before the current transform. */
#define SHADING_STEPS 256u
#define SHADING_DEPTH 8u

typedef struct ShadingPoint {
    double x, y, position;
} ShadingPoint;

static int entry(PsExecution *s, const PsValue *dict, const char *name, PsValue *value)
{
    PsValue key;
    size_t length = strlen(name);
    memset(&key, 0, sizeof(key));
    key.kind = FE_PS_NAME;
    key.length = (uint32_t)length;
    memcpy(key.bytes, name, length);
    return fe_type3_dictionary_get(s, dict, &key, value);
}

static int numbers(PsExecution *s, const PsValue *array, double *out, uint32_t count)
{
    uint32_t i;
    PsValue value;
    if (array->kind != FE_PS_ARRAY || array->number_count != count || !fe_type3_readable(s, array))
        return 0;
    for (i = 0u; i < count; ++i) {
        if (!fe_type3_array_get(s, array, i, &value) || value.kind != FE_PS_NUMBER ||
            !isfinite(value.number))
            return 0;
        out[i] = value.number;
    }
    return 1;
}

static double clamp(double value, double low, double high)
{
    return fmax(low, fmin(high, value));
}

/* Type 2 exponential interpolation and Type 3 stitching. Other function
   types require stream or calculator representations not provided here. */
static int function_value(PsExecution *s, const PsValue *function, double t, double *out,
                          uint32_t count, uint32_t depth)
{
    PsValue type, domain, range, value;
    double d[2], limits[8];
    uint32_t i;
    if (depth >= SHADING_DEPTH || function->kind != FE_PS_DICTIONARY || !fe_type3_readable(s, function) ||
        !entry(s, function, "FunctionType", &type) || type.kind != FE_PS_NUMBER ||
        !entry(s, function, "Domain", &domain) || !numbers(s, &domain, d, 2u) || d[0] > d[1])
        return 0;
    t = clamp(t, d[0], d[1]);
    if (type.number == 2.0) {
        double c0[4] = {0, 0, 0, 0}, c1[4] = {1, 0, 0, 0}, power, factor;
        if (!entry(s, function, "N", &value) || value.kind != FE_PS_NUMBER || !isfinite(value.number))
            return 0;
        power = value.number;
        if (entry(s, function, "C0", &value)) {
            if (!numbers(s, &value, c0, count))
                return 0;
        } else if (count != 1u)
            return 0;
        if (entry(s, function, "C1", &value)) {
            if (!numbers(s, &value, c1, count))
                return 0;
        } else if (count != 1u)
            return 0;
        if ((t < 0.0 && floor(power) != power) || (t == 0.0 && power < 0.0))
            return 0;
        factor = pow(t, power);
        if (!isfinite(factor))
            return 0;
        for (i = 0u; i < count; ++i) {
            out[i] = c0[i] + factor * (c1[i] - c0[i]);
            if (!isfinite(out[i]))
                return 0;
        }
    } else if (type.number == 3.0) {
        PsValue functions, bounds, encode, sub, item;
        uint32_t n, chosen = 0u;
        double lower = d[0], upper = d[1], a, b;
        if (!(d[0] < d[1]) || !entry(s, function, "Functions", &functions) ||
            functions.kind != FE_PS_ARRAY || !fe_type3_readable(s, &functions) ||
            (n = functions.number_count) == 0u || n > FE_PS_ARRAY_CAPACITY ||
            !entry(s, function, "Bounds", &bounds) || bounds.kind != FE_PS_ARRAY ||
            bounds.number_count != n - 1u || !fe_type3_readable(s, &bounds) ||
            !entry(s, function, "Encode", &encode) || encode.kind != FE_PS_ARRAY ||
            encode.number_count != 2u * n || !fe_type3_readable(s, &encode))
            return 0;
        {
            double previous = d[0];
            for (i = 0u; i + 1u < n; ++i) {
                if (!fe_type3_array_get(s, &bounds, i, &item) || item.kind != FE_PS_NUMBER ||
                    !isfinite(item.number) || item.number <= previous || item.number >= d[1])
                    return 0;
                previous = item.number;
                if (t >= item.number) {
                    chosen = i + 1u;
                    lower = item.number;
                } else if (upper == d[1]) {
                    upper = item.number;
                }
            }
        }
        if (!fe_type3_array_get(s, &encode, 2u * chosen, &item) || item.kind != FE_PS_NUMBER ||
            !isfinite(item.number))
            return 0;
        a = item.number;
        if (!fe_type3_array_get(s, &encode, 2u * chosen + 1u, &item) || item.kind != FE_PS_NUMBER ||
            !isfinite(item.number))
            return 0;
        b = item.number;
        if (!fe_type3_array_get(s, &functions, chosen, &sub) ||
            !function_value(s, &sub, a + (t - lower) * (b - a) / (upper - lower), out, count, depth + 1u))
            return 0;
    } else
        return 0;
    if (entry(s, function, "Range", &range)) {
        if (!numbers(s, &range, limits, 2u * count))
            return 0;
        for (i = 0u; i < count; ++i) {
            if (limits[2u * i] > limits[2u * i + 1u])
                return 0;
            out[i] = clamp(out[i], limits[2u * i], limits[2u * i + 1u]);
        }
    }
    return 1;
}

int fe_type3_shading_color(PsExecution *s, const PsValue *function, double t, uint32_t components,
                            double rgb[3])
{
    double c[4] = {0, 0, 0, 0};
    uint32_t i;
    if (function->kind == FE_PS_ARRAY) {
        PsValue item;
        if (function->number_count != components || !fe_type3_readable(s, function))
            return 0;
        for (i = 0u; i < components; ++i)
            if (!fe_type3_array_get(s, function, i, &item) || !function_value(s, &item, t, &c[i], 1u, 0u))
                return 0;
    } else if (!function_value(s, function, t, c, components, 0u))
        return 0;
    for (i = 0u; i < components; ++i)
        c[i] = clamp(c[i], 0.0, 1.0);
    for (i = 0u; i < 3u; ++i)
        rgb[i] = components == 1u ? c[0] : components == 3u ? c[i] : 1.0 - fmin(1.0, c[i] + c[3]);
    return 1;
}

static uint32_t half_plane(const ShadingPoint *input, uint32_t count, ShadingPoint *output, double boundary,
                           int above)
{
    uint32_t i, n = 0u;
    if (count == 0u)
        return 0u;
    for (i = 0u; i < count; ++i) {
        const ShadingPoint *a = &input[(i + count - 1u) % count], *b = &input[i];
        int ain = above ? a->position >= boundary : a->position <= boundary;
        int bin = above ? b->position >= boundary : b->position <= boundary;
        if (ain != bin) {
            double f = (boundary - a->position) / (b->position - a->position);
            output[n].x = a->x + f * (b->x - a->x);
            output[n].y = a->y + f * (b->y - a->y);
            output[n++].position = boundary;
        }
        if (bin)
            output[n++] = *b;
    }
    return n;
}

/* Clip bounds are stored in transformed coordinates. Invert the current CTM
   for a conservative user-space rectangle, including cubic control points. */
static int clip_bounds(const PsExecution *s, double bounds[4])
{
    const PsClip *clip = s->state.clip;
    const PsGraphicsState *g = &s->state;
    double det = g->scale_x * g->scale_y - g->skew_x * g->skew_y;
    uint32_t i, j;
    int found = 0;
    if (clip == 0 || !isfinite(det) || det == 0.0)
        return 0;
    bounds[0] = bounds[1] = 1e100;
    bounds[2] = bounds[3] = -1e100;
    for (i = 0u; i < clip->count; ++i) {
        const FontEngineVectorCommand *c = &clip->commands[i];
        uint32_t points =
            c->opcode == FONT_ENGINE_VECTOR_CUBIC                                              ? 3u
            : c->opcode == FONT_ENGINE_VECTOR_MOVE || c->opcode == FONT_ENGINE_VECTOR_LINE ? 1u
                                                                                                   : 0u;
        for (j = 0u; j < points; ++j) {
            double x = (j == 0u ? c->x1 : j == 1u ? c->x2 : c->x3) - g->offset_x;
            double y = (j == 0u ? c->y1 : j == 1u ? c->y2 : c->y3) - g->offset_y;
            double ux = (g->scale_y * x - g->skew_x * y) / det;
            double uy = (g->scale_x * y - g->skew_y * x) / det;
            if (!isfinite(ux) || !isfinite(uy))
                return 0;
            bounds[0] = fmin(bounds[0], ux);
            bounds[1] = fmin(bounds[1], uy);
            bounds[2] = fmax(bounds[2], ux);
            bounds[3] = fmax(bounds[3], uy);
            found = 1;
        }
    }
    return found;
}

static int paint_polygon(PsExecution *s, const ShadingPoint *p, uint32_t count, const double rgb[3])
{
    FontEngineVectorCommand path[12], *saved_path = s->current_path;
    uint32_t saved_count = s->current_path_count, saved_capacity = s->current_path_capacity, i;
    double saved_color[3];
    int explicit_color = s->state.explicit_color, no_paint = s->state.no_paint, ok = 0;
    if (count < 3u)
        return 1;
    if (count + 1u > 12u)
        return 0;
    memcpy(saved_color, s->state.color, sizeof(saved_color));
    memset(path, 0, sizeof(path));
    for (i = 0u; i < count; ++i) {
        path[i].opcode = i == 0u ? FONT_ENGINE_VECTOR_MOVE : FONT_ENGINE_VECTOR_LINE;
        path[i].x1 = p[i].x;
        path[i].y1 = p[i].y;
        if (!fe_type3_transform_point(&s->state, &path[i].x1, &path[i].y1))
            return 0;
    }
    path[count].opcode = FONT_ENGINE_VECTOR_CLOSE;
    s->current_path = path;
    s->current_path_count = count + 1u;
    s->current_path_capacity = 12u;
    memcpy(s->state.color, rgb, sizeof(saved_color));
    s->state.explicit_color = 1;
    s->state.no_paint = 0;
    s->glyph->has_color = 1;
    ok = fe_type3_flush_path(s, FONT_ENGINE_VECTOR_FILL);
    s->current_path = saved_path;
    s->current_path_count = saved_count;
    s->current_path_capacity = saved_capacity;
    memcpy(s->state.color, saved_color, sizeof(saved_color));
    s->state.explicit_color = explicit_color;
    s->state.no_paint = no_paint;
    return ok;
}

int fe_type3_shading(const unsigned char *op, uint32_t length, PsExecution *s)
{
    PsValue dict, value, function;
    double coords[6], domain[2] = {0, 1}, bounds[4], dx, dy, denom;
    int extend[2] = {0, 0};
    uint32_t components, i, shading_type;
    ShadingPoint box[4], temp[12], poly[12];
    if (length != 6u || memcmp(op, "shfill", 6u) != 0)
        return -1;
    if (s->stack_count == 0u || s->color_transform_active)
        return 0;
    dict = s->stack[--s->stack_count];
    if (dict.kind != FE_PS_DICTIONARY || !fe_type3_readable(s, &dict) ||
        !entry(s, &dict, "ShadingType", &value) || value.kind != FE_PS_NUMBER ||
        (value.number != 2.0 && value.number != 3.0))
        return 0;
    shading_type = (uint32_t)value.number;
    if (!entry(s, &dict, "ColorSpace", &value))
        return 0;
    if (value.kind == FE_PS_ARRAY && value.number_count == 1u && fe_type3_readable(s, &value)) {
        PsValue name;
        if (!fe_type3_array_get(s, &value, 0u, &name))
            return 0;
        value = name;
    }
    if (value.kind != FE_PS_NAME)
        return 0;
    if (value.length == 10u && memcmp(value.bytes, "DeviceGray", 10u) == 0)
        components = 1u;
    else if (value.length == 9u && memcmp(value.bytes, "DeviceRGB", 9u) == 0)
        components = 3u;
    else if (value.length == 10u && memcmp(value.bytes, "DeviceCMYK", 10u) == 0)
        components = 4u;
    else
        return 0;
    if (!entry(s, &dict, "Coords", &value) || !numbers(s, &value, coords, shading_type == 3u ? 6u : 4u) ||
        !entry(s, &dict, "Function", &function))
        return 0;
    if (entry(s, &dict, "Domain", &value) &&
        (!numbers(s, &value, domain, 2u) || (shading_type == 2u && domain[0] > domain[1])))
        return 0;
    if (entry(s, &dict, "Extend", &value)) {
        PsValue flag;
        if (value.kind != FE_PS_ARRAY || value.number_count != 2u || !fe_type3_readable(s, &value))
            return 0;
        for (i = 0u; i < 2u; ++i) {
            if (!fe_type3_array_get(s, &value, i, &flag) || flag.kind != FE_PS_BOOLEAN)
                return 0;
            extend[i] = flag.number != 0.0;
        }
    }
    if (entry(s, &dict, "BBox", &value)) {
        if (!numbers(s, &value, bounds, 4u) || bounds[0] > bounds[2] || bounds[1] > bounds[3])
            return 0;
    } else if (!clip_bounds(s, bounds))
        return 0;
    if (shading_type == 3u)
        return fe_type3_radial_shading(s, coords, domain, bounds, extend, &function, components);
    dx = coords[2] - coords[0];
    dy = coords[3] - coords[1];
    denom = dx * dx + dy * dy;
    if (!isfinite(denom) || denom <= 0.0)
        return 0;
    box[0].x = box[3].x = bounds[0];
    box[1].x = box[2].x = bounds[2];
    box[0].y = box[1].y = bounds[1];
    box[2].y = box[3].y = bounds[3];
    for (i = 0u; i < 4u; ++i) {
        box[i].position = ((box[i].x - coords[0]) * dx + (box[i].y - coords[1]) * dy) / denom;
        if (!isfinite(box[i].position))
            return 0;
    }
    /* Paint from low to high with overlapping half-planes. Adjacent colors
       differ by one sample, avoiding transparent seams between vector bands. */
    for (i = 0u; i <= SHADING_STEPS + 1u; ++i) {
        double low, high, t, rgb[3];
        uint32_t count;
        if (i == 0u) {
            if (!extend[0])
                continue;
            low = -1e100;
            high = 0.0;
            t = domain[0];
        } else if (i == SHADING_STEPS + 1u) {
            if (!extend[1])
                continue;
            low = 1.0;
            high = 1e100;
            t = domain[1];
        } else {
            low = (double)(i - 1u) / SHADING_STEPS;
            high = 1.0;
            t = domain[0] + (domain[1] - domain[0]) * ((double)i - 0.5) / SHADING_STEPS;
        }
        if (!fe_type3_shading_color(s, &function, t, components, rgb))
            return 0;
        count = half_plane(box, 4u, temp, low, 1);
        count = half_plane(temp, count, poly, high, 0);
        if (!paint_polygon(s, poly, count, rgb))
            return 0;
    }
    return 1;
}
