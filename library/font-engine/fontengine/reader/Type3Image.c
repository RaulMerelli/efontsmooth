#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ImageMatrix maps user coordinates to sample coordinates. Paint runs of
   set bits as rectangles in sample space, preserving the caller's path. */
static int point(PsExecution *s, const double m[6], uint32_t opcode, double x, double y)
{
    FontEngineVectorCommand c;
    memset(&c, 0, sizeof(c));
    c.opcode = (FontEngineVectorCommandOpcode)opcode;
    c.x1 = m[0] * x + m[2] * y + m[4];
    c.y1 = m[1] * x + m[3] * y + m[5];
    /* Matrix inversion can land an exact pixel boundary one ulp outside it. */
    if (fabs(c.x1 - floor(c.x1 + 0.5)) < 1e-9)
        c.x1 = floor(c.x1 + 0.5);
    if (fabs(c.y1 - floor(c.y1 + 0.5)) < 1e-9)
        c.y1 = floor(c.y1 + 0.5);
    return fe_type3_append_mapped(s, c);
}

static int entry(PsExecution *s, const PsValue *dict, const char *name, PsValue *out)
{
    PsValue key;
    size_t length = strlen(name);
    memset(&key, 0, sizeof(key));
    key.kind = FE_PS_NAME;
    key.length = (uint32_t)length;
    memcpy(key.bytes, name, length);
    return fe_type3_dictionary_get(s, dict, &key, out);
}

static int dictionary_args(PsExecution *s, const PsValue *dict, PsValue args[5], int *interpolated)
{
    PsValue type, bits, decode, interpolate;
    double *values;
    if (!entry(s, dict, "ImageType", &type) || type.kind != FE_PS_NUMBER || type.number != 1.0 ||
        !entry(s, dict, "BitsPerComponent", &bits) || bits.kind != FE_PS_NUMBER || bits.number != 1.0 ||
        !entry(s, dict, "Width", &args[0]) || !entry(s, dict, "Height", &args[1]) ||
        !entry(s, dict, "ImageMatrix", &args[3]) || !entry(s, dict, "DataSource", &args[4]) ||
        !entry(s, dict, "Decode", &decode) || decode.number_count != 2u || !fe_type3_readable(s, &decode) ||
        (values = fe_type3_array_data(s, &decode)) == 0 ||
        !((values[0] == 1.0 && values[1] == 0.0) || (values[0] == 0.0 && values[1] == 1.0)))
        return 0;
    if (entry(s, dict, "Interpolate", &interpolate)) {
        if (interpolate.kind != FE_PS_BOOLEAN)
            return 0;
        *interpolated = interpolate.number != 0.0;
    }
    memset(&args[2], 0, sizeof(args[2]));
    args[2].kind = FE_PS_BOOLEAN;
    args[2].number = values[0] == 1.0;
    return 1;
}

typedef struct MaskPoint {
    double x, y, value;
} MaskPoint;

/* Interpolate a one-bit stencil by clipping two linear triangles per sample
   cell at the half-coverage contour. All polygons share one nonzero fill. */
static int mask_triangle(PsExecution *s, const double m[6], const MaskPoint p[3])
{
    MaskPoint polygon[4];
    unsigned int i, count = 0u;
    for (i = 0u; i < 3u; ++i) {
        const MaskPoint *a = &p[i], *b = &p[(i + 1u) % 3u];
        if (a->value >= 0.5)
            polygon[count++] = *a;
        if ((a->value >= 0.5) != (b->value >= 0.5)) {
            double t = (0.5 - a->value) / (b->value - a->value);
            polygon[count].x = a->x + t * (b->x - a->x);
            polygon[count].y = a->y + t * (b->y - a->y);
            polygon[count++].value = 0.5;
        }
    }
    if (count < 3u)
        return 1;
    if (!point(s, m, FONT_ENGINE_VECTOR_MOVE, polygon[0].x, polygon[0].y))
        return 0;
    for (i = 1u; i < count; ++i)
        if (!point(s, m, FONT_ENGINE_VECTOR_LINE, polygon[i].x, polygon[i].y))
            return 0;
    return point(s, m, FONT_ENGINE_VECTOR_CLOSE, 0.0, 0.0);
}

static int mask_interpolate(PsExecution *s, const double m[6], const unsigned char *bits,
                            uint32_t width, uint32_t height)
{
    uint32_t x, y;
    for (y = 0u; y <= height; ++y) {
        uint32_t y0 = y ? y - 1u : 0u, y1 = y < height ? y : height - 1u;
        double top = y ? y - 0.5 : 0.0, bottom = y < height ? y + 0.5 : (double)height;
        for (x = 0u; x <= width; ++x) {
            uint32_t x0 = x ? x - 1u : 0u, x1 = x < width ? x : width - 1u;
            double left = x ? x - 0.5 : 0.0, right = x < width ? x + 0.5 : (double)width;
            MaskPoint p[4], tri[3];
            p[0].x = p[3].x = left;
            p[1].x = p[2].x = right;
            p[0].y = p[1].y = top;
            p[2].y = p[3].y = bottom;
            p[0].value = bits[(size_t)y0 * width + x0];
            p[1].value = bits[(size_t)y0 * width + x1];
            p[2].value = bits[(size_t)y1 * width + x1];
            p[3].value = bits[(size_t)y1 * width + x0];
            tri[0] = p[0]; tri[1] = p[1]; tri[2] = p[2];
            if (!mask_triangle(s, m, tri))
                return 0;
            tri[1] = p[2]; tri[2] = p[3];
            if (!mask_triangle(s, m, tri))
                return 0;
        }
    }
    return fe_type3_flush_path(s, FONT_ENGINE_VECTOR_FILL);
}

int fe_type3_image_mask(const unsigned char *op, uint32_t length, PsExecution *s, uint32_t depth)
{
    PsValue args[5], source, chunk;
    const unsigned char *data = 0;
    unsigned char *mask = 0;
    uint32_t n = s->stack_count, width, height, stride, row, col, available = 0u, used = 0u;
    double matrix[6], inverse[6], determinant;
    double *values;
    int polarity, ok = 1, interpolate = 0;
    if (length != 9u || memcmp(op, "imagemask", 9u) != 0)
        return -1;
    if (n == 0u)
        return 0;
    if (s->stack[n - 1u].kind == FE_PS_DICTIONARY) {
        if (!dictionary_args(s, &s->stack[n - 1u], args, &interpolate))
            return 0;
        --n;
    } else {
        if (n < 5u)
            return 0;
        memcpy(args, &s->stack[n - 5u], sizeof(args));
        n -= 5u;
    }
    if (args[0].kind != FE_PS_NUMBER || args[1].kind != FE_PS_NUMBER ||
        !(args[0].number > 0.0 && args[0].number <= 65535.0 && args[1].number > 0.0 &&
          args[1].number <= 65535.0) ||
        floor(args[0].number) != args[0].number || floor(args[1].number) != args[1].number ||
        args[2].kind != FE_PS_BOOLEAN || !fe_type3_readable(s, &args[3]) || args[3].number_count != 6u ||
        (args[4].kind != FE_PS_STRING && !fe_type3_is_procedure(&args[4])))
        return 0;
    width = (uint32_t)args[0].number;
    height = (uint32_t)args[1].number;
    stride = (width + 7u) / 8u;
    if ((uint64_t)stride * height > 1048576u)
        return 0;
    polarity = args[2].number != 0.0;
    values = fe_type3_array_data(s, &args[3]);
    if (values == 0)
        return 0;
    memcpy(matrix, values, sizeof(matrix));
    determinant = matrix[0] * matrix[3] - matrix[1] * matrix[2];
    if (determinant == 0.0 || !isfinite(determinant))
        return 0;
    inverse[0] = matrix[3] / determinant;
    inverse[1] = -matrix[1] / determinant;
    inverse[2] = -matrix[2] / determinant;
    inverse[3] = matrix[0] / determinant;
    inverse[4] = -(inverse[0] * matrix[4] + inverse[2] * matrix[5]);
    inverse[5] = -(inverse[1] * matrix[4] + inverse[3] * matrix[5]);
    source = args[4];
    s->stack_count = n;
    if (!fe_type3_graphics_save(s))
        return 0;
    if (interpolate && (uint64_t)width * height <= 4096u && !s->state.no_paint) {
        mask = (unsigned char *)malloc((size_t)width * height);
        if (!mask) {
            fe_type3_graphics_restore(s);
            return 0;
        }
    }
    s->current_path_count = 0u;
    for (row = 0u; row < height && ok; ++row) {
        uint32_t start = width;
        for (col = 0u; col < width && ok; ++col) {
            uint32_t bit;
            if ((col & 7u) == 0u) {
                if (used == available) {
                    chunk = source;
                    if (fe_type3_is_procedure(&source)) {
                        if (!fe_type3_run_value(s, &source, depth + 1u)) {
                            ok = 0;
                            break;
                        }
                        if (s->control)
                            break;
                        if (s->stack_count == 0u) {
                            ok = 0;
                            break;
                        }
                        chunk = s->stack[--s->stack_count];
                    } else if (row != 0u || col != 0u) {
                        ok = 0;
                        break;
                    }
                    data = fe_type3_string_data(s, &chunk);
                    if (!fe_type3_readable(s, &chunk) || data == 0 || chunk.length == 0u) {
                        ok = 0;
                        break;
                    }
                    available = chunk.length;
                    used = 0u;
                }
            }
            bit = (data[used] >> (7u - (col & 7u))) & 1u;
            if ((col & 7u) == 7u || col + 1u == width)
                ++used;
            if (mask) {
                mask[(size_t)row * width + col] = (unsigned char)((int)bit == polarity);
            } else if ((int)bit == polarity) {
                if (start == width)
                    start = col;
            } else if (start != width) {
                ok = point(s, inverse, FONT_ENGINE_VECTOR_MOVE, start, row) &&
                     point(s, inverse, FONT_ENGINE_VECTOR_LINE, col, row) &&
                     point(s, inverse, FONT_ENGINE_VECTOR_LINE, col, row + 1u) &&
                     point(s, inverse, FONT_ENGINE_VECTOR_LINE, start, row + 1u) &&
                     point(s, inverse, FONT_ENGINE_VECTOR_CLOSE, 0.0, 0.0);
                start = width;
            }
        }
        if (s->control)
            break;
        if (ok && !mask && start != width) {
            ok = point(s, inverse, FONT_ENGINE_VECTOR_MOVE, start, row) &&
                 point(s, inverse, FONT_ENGINE_VECTOR_LINE, width, row) &&
                 point(s, inverse, FONT_ENGINE_VECTOR_LINE, width, row + 1u) &&
                 point(s, inverse, FONT_ENGINE_VECTOR_LINE, start, row + 1u) &&
                 point(s, inverse, FONT_ENGINE_VECTOR_CLOSE, 0.0, 0.0);
        }
    }
    if (ok && !s->control)
        ok = mask ? mask_interpolate(s, inverse, mask, width, height)
                  : fe_type3_flush_path(s, FONT_ENGINE_VECTOR_FILL);
    free(mask);
    return fe_type3_graphics_restore(s) && ok;
}
