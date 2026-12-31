#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Image data is read in scanline order. Each scanline starts on a byte
   boundary, including when components are packed into a byte. */
typedef struct ImageSource {
    PsValue source, chunk;
    uint32_t offset, buffer, bits;
} ImageSource;

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int entry(PsExecution *s, const PsValue *dict, const char *name, PsValue *out)
{
    PsValue key;
    memset(&key, 0, sizeof(key));
    key.kind = FE_PS_NAME;
    key.length = (uint32_t)strlen(name);
    memcpy(key.bytes, name, key.length);
    return fe_type3_dictionary_get(s, dict, &key, out);
}

static int read_byte(PsExecution *s, ImageSource *source, uint32_t depth, uint32_t *byte)
{
    const unsigned char *data;
    while (source->offset == source->chunk.length) {
        if (fe_type3_is_procedure(&source->source)) {
            uint32_t count = s->stack_count;
            if (!fe_type3_run_value(s, &source->source, depth + 1u) || s->control || s->stack_count <= count)
                return 0;
            source->chunk = s->stack[--s->stack_count];
        } else {
            if (source->offset != 0u || source->chunk.length != 0u)
                return 0;
            source->chunk = source->source;
        }
        source->offset = 0u;
        if (source->chunk.kind != FE_PS_STRING || source->chunk.length == 0u)
            return 0;
    }
    data = fe_type3_string_data(s, &source->chunk);
    if (data == 0 || !fe_type3_readable(s, &source->chunk))
        return 0;
    *byte = data[source->offset++];
    return 1;
}

static int read_sample(PsExecution *s, ImageSource *source, uint32_t depth, uint32_t size,
                       uint32_t *sample)
{
    while (source->bits < size) {
        uint32_t byte;
        if (!read_byte(s, source, depth, &byte))
            return 0;
        source->buffer = (source->buffer << 8) | byte;
        source->bits += 8u;
    }
    source->bits -= size;
    *sample = (source->buffer >> source->bits) & ((1u << size) - 1u);
    source->buffer &= (1u << source->bits) - 1u;
    return 1;
}

static int point(PsExecution *s, const double m[6], uint32_t opcode, double x, double y)
{
    FontEngineVectorCommand c;
    memset(&c, 0, sizeof(c));
    c.opcode = (FontEngineVectorCommandOpcode)opcode;
    c.x1 = m[0] * x + m[2] * y + m[4];
    c.y1 = m[1] * x + m[3] * y + m[5];
    return fe_type3_append_mapped(s, c);
}

static int paint_run(PsExecution *s, const double m[6], uint32_t start, uint32_t end, uint32_t row,
                     uint32_t scale, const double rgb[3])
{
    memcpy(s->state.color, rgb, 3u * sizeof(double));
    memcpy(s->state.color_components, rgb, 3u * sizeof(double));
    s->state.color_space = 1u;
    s->state.explicit_color = s->glyph->has_color = 1;
    return point(s, m, FONT_ENGINE_VECTOR_MOVE, (double)start / scale, (double)row / scale) &&
           point(s, m, FONT_ENGINE_VECTOR_LINE, (double)end / scale, (double)row / scale) &&
           point(s, m, FONT_ENGINE_VECTOR_LINE, (double)end / scale, (double)(row + 1u) / scale) &&
           point(s, m, FONT_ENGINE_VECTOR_LINE, (double)start / scale, (double)(row + 1u) / scale) &&
           point(s, m, FONT_ENGINE_VECTOR_CLOSE, 0.0, 0.0) &&
           fe_type3_flush_path(s, FONT_ENGINE_VECTOR_FILL);
}

static int integer(const PsValue *value, uint32_t *out)
{
    double n = value->number;
    if (value->kind != FE_PS_NUMBER || !(n > 0.0 && n <= 65535.0) || floor(n) != n)
        return 0;
    *out = (uint32_t)n;
    return 1;
}

static int image_rgb(PsExecution *s, const double *c, uint32_t components, int indexed, int tint,
                     int cie, double rgb[3], uint32_t depth)
{
    double device[4];
    uint32_t i;
    PsGraphicsState *state = &s->graphics[s->graphics_count - 1u];
    if (cie)
        return fe_type3_cie_color(s, state, c, rgb, depth + 1u);
    if (tint)
        return fe_type3_tint_color(s, state, c, rgb, device, depth + 1u);
    if (indexed)
        return fe_type3_indexed_color(s, state, c[0], rgb, depth + 1u);
    for (i = 0u; i < 3u; ++i)
        rgb[i] = components == 1u ? c[0] : components == 3u ? c[i] : 1.0 - fmin(1.0, c[i] + c[3]);
    return 1;
}

/* Type 3 exposes vector fills. Approximate a bilinear image with bounded
   constant-color tiles, clamping the sample centers at the image edges. */
static int paint_interpolated(PsExecution *s, const double matrix[6], const double *samples,
                              uint32_t width, uint32_t height, uint32_t scale, uint32_t components,
                              int indexed, int tint, int cie, uint32_t depth)
{
    uint32_t row, col, channel;
    for (row = 0u; row < height * scale; ++row) {
        double y = fmax(0.0, fmin((double)height - 1.0, (row + 0.5) / scale - 0.5));
        uint32_t y0 = (uint32_t)floor(y), y1 = y0 + 1u < height ? y0 + 1u : y0;
        double fy = y - y0, previous[3] = {0, 0, 0};
        uint32_t start = 0u;
        for (col = 0u; col < width * scale; ++col) {
            double x = fmax(0.0, fmin((double)width - 1.0, (col + 0.5) / scale - 0.5));
            uint32_t x0 = (uint32_t)floor(x), x1 = x0 + 1u < width ? x0 + 1u : x0;
            double fx = x - x0, color[FE_PS_COLOR_COMPONENTS], rgb[3];
            for (channel = 0u; channel < components; ++channel) {
                double a = samples[((size_t)y0 * width + x0) * components + channel];
                double b = samples[((size_t)y0 * width + x1) * components + channel];
                double c = samples[((size_t)y1 * width + x0) * components + channel];
                double d = samples[((size_t)y1 * width + x1) * components + channel];
                color[channel] = (a + (b - a) * fx) * (1.0 - fy) + (c + (d - c) * fx) * fy;
            }
            if (!image_rgb(s, color, components, indexed, tint, cie, rgb, depth))
                return 0;
            if (col && memcmp(rgb, previous, sizeof(rgb)) != 0) {
                if (!paint_run(s, matrix, start, col, row, scale, previous))
                    return 0;
                start = col;
            }
            memcpy(previous, rgb, sizeof(previous));
        }
        if (!paint_run(s, matrix, start, width * scale, row, scale, previous))
            return 0;
    }
    return 1;
}

/* The five-operand image form always uses DeviceGray. Dictionary images use
   the current device space. colorimage also accepts separate component streams. */
int fe_type3_image(const unsigned char *op, uint32_t length, PsExecution *s, uint32_t depth)
{
    PsValue args[4], sources[4], value, source_array;
    ImageSource local_streams[4], *streams = local_streams;
    double matrix[6], inverse[6], decode[2u * FE_PS_COLOR_COMPONENTS], determinant, *data, *samples = 0;
    uint32_t width, height, size, components = 1u, source_count = 1u, n, row, col, i, scale = 1u;
    int colorimage = named(op, length, "colorimage"), indexed = 0, tint = 0, cie = 0, multiple = 0, ok = 1;
    int interpolate = 0;
    if (!colorimage && !named(op, length, "image"))
        return -1;
    memset(local_streams, 0, sizeof(local_streams));
    memset(&source_array, 0, sizeof(source_array));
    if (!s->stack_count)
        return 0;
    if (!colorimage && s->stack[s->stack_count - 1u].kind == FE_PS_DICTIONARY) {
        PsValue dict = s->stack[--s->stack_count], type, interpolation, multi;
        if (!entry(s, &dict, "ImageType", &type) || type.kind != FE_PS_NUMBER || type.number != 1.0 ||
            !entry(s, &dict, "Width", &args[0]) || !entry(s, &dict, "Height", &args[1]) ||
            !entry(s, &dict, "BitsPerComponent", &args[2]) || !entry(s, &dict, "ImageMatrix", &args[3]) ||
            !entry(s, &dict, "DataSource", &sources[0]) || !entry(s, &dict, "Decode", &value) ||
            !fe_type3_readable(s, &value) || (data = fe_type3_array_data(s, &value)) == 0)
            return 0;
        indexed = s->state.color_space == 3u;
        tint = s->state.color_space == 4u;
        cie = s->state.color_space == 5u;
        components = cie                                     ? s->state.cie_count
                     : tint                                  ? s->state.tint_count
                     : indexed || s->state.color_space == 0u ? 1u
                     : s->state.color_space == 1u            ? 3u
                                                             : 4u;
        if (components == 0u || components > FE_PS_COLOR_COMPONENTS)
            return 0;
        if (value.number_count != components * 2u)
            return 0;
        if (entry(s, &dict, "Interpolate", &interpolation)) {
            if (interpolation.kind != FE_PS_BOOLEAN)
                return 0;
            interpolate = interpolation.number != 0.0;
        }
        memcpy(decode, data, components * 2u * sizeof(double));
        if (entry(s, &dict, "MultipleDataSources", &multi)) {
            if (multi.kind != FE_PS_BOOLEAN)
                return 0;
            if (multi.number != 0.0) {
                source_array = sources[0];
                multiple = 1;
                source_count = components;
                if (source_array.kind != FE_PS_ARRAY || source_array.number_count != components ||
                    !fe_type3_readable(s, &source_array))
                    return 0;
            }
        }
    } else {
        n = s->stack_count;
        if (colorimage) {
            uint32_t multi;
            if (n < 7u || !integer(&s->stack[n - 1u], &components) ||
                (components != 1u && components != 3u && components != 4u) ||
                s->stack[n - 2u].kind != FE_PS_BOOLEAN)
                return 0;
            multi = s->stack[n - 2u].number != 0.0;
            source_count = multi ? components : 1u;
            n -= 2u;
        }
        if (n < 4u + source_count)
            return 0;
        n -= 4u + source_count;
        memcpy(args, &s->stack[n], sizeof(args));
        memcpy(sources, &s->stack[n + 4u], source_count * sizeof(sources[0]));
        s->stack_count = n;
        for (i = 0u; i < components; ++i) {
            decode[i * 2u] = 0.0;
            decode[i * 2u + 1u] = 1.0;
        }
    }
    if (!integer(&args[0], &width) || !integer(&args[1], &height) || !integer(&args[2], &size) ||
        (size != 1u && size != 2u && size != 4u && size != 8u && size != 12u) ||
        (uint64_t)width * height * components > 1048576u || !fe_type3_readable(s, &args[3]) ||
        args[3].kind != FE_PS_ARRAY || args[3].number_count != 6u ||
        (data = fe_type3_array_data(s, &args[3])) == 0)
        return 0;
    memcpy(matrix, data, sizeof(matrix));
    determinant = matrix[0] * matrix[3] - matrix[1] * matrix[2];
    if (determinant == 0.0 || !isfinite(determinant))
        return 0;
    inverse[0] = matrix[3] / determinant;
    inverse[1] = -matrix[1] / determinant;
    inverse[2] = -matrix[2] / determinant;
    inverse[3] = matrix[0] / determinant;
    inverse[4] = -(inverse[0] * matrix[4] + inverse[2] * matrix[5]);
    inverse[5] = -(inverse[1] * matrix[4] + inverse[3] * matrix[5]);
    if (source_count > 4u) {
        streams = (ImageSource *)calloc(source_count, sizeof(*streams));
        if (streams == 0)
            return 0;
    }
    for (i = 0u; i < source_count; ++i) {
        PsValue source = multiple ? source_array : sources[i];
        if (multiple && !fe_type3_array_get(s, &source_array, i, &source))
            goto invalid;
        if (source.kind != FE_PS_STRING && !fe_type3_is_procedure(&source))
            goto invalid;
        streams[i].source = multiple ? source : sources[i];
    }
    if (!fe_type3_graphics_save(s))
        goto invalid;
    if (interpolate && !s->graphics[s->graphics_count - 1u].no_paint) {
        uint64_t pixels = (uint64_t)width * height;
        /* Bound the number of vector tiles independently of source size. */
        scale = pixels <= 64u ? 8u : pixels <= 256u ? 4u : pixels <= 1024u ? 2u : 1u;
        if (scale > 1u) {
            samples = (double *)malloc((size_t)pixels * components * sizeof(double));
            if (!samples) {
                fe_type3_graphics_restore(s);
                goto invalid;
            }
        }
    }
    s->current_path_count = 0u;
    for (row = 0u; row < height && ok; ++row) {
        double previous[3] = {0, 0, 0};
        uint32_t start = 0u;
        for (col = 0u; col < width && ok; ++col) {
            double c[FE_PS_COLOR_COMPONENTS], rgb[3];
            uint32_t sample;
            for (i = 0u; i < components; ++i) {
                ImageSource *stream = &streams[source_count == 1u ? 0u : i];
                if (!read_sample(s, stream, depth, size, &sample)) {
                    ok = 0;
                    break;
                }
                c[i] = decode[i * 2u] +
                       (decode[i * 2u + 1u] - decode[i * 2u]) * sample / (double)((1u << size) - 1u);
                if (!indexed && !cie)
                    c[i] = fmax(0.0, fmin(1.0, c[i]));
            }
            if (!ok)
                break;
            if (samples) {
                memcpy(samples + ((size_t)row * width + col) * components, c,
                       (size_t)components * sizeof(double));
                continue;
            }
            if (!image_rgb(s, c, components, indexed, tint, cie, rgb, depth)) {
                ok = 0;
                break;
            }
            if (!s->graphics[s->graphics_count - 1u].no_paint && col != 0u &&
                memcmp(rgb, previous, sizeof(rgb)) != 0) {
                ok = paint_run(s, inverse, start, col, row, 1u, previous);
                start = col;
            }
            memcpy(previous, rgb, sizeof(previous));
        }
        if (ok && !samples && !s->graphics[s->graphics_count - 1u].no_paint)
            ok = paint_run(s, inverse, start, width, row, 1u, previous);
        for (i = 0u; i < source_count; ++i)
            streams[i].bits = streams[i].buffer = 0u;
    }
    if (ok && samples)
        ok = paint_interpolated(s, inverse, samples, width, height, scale, components, indexed, tint, cie, depth);
    free(samples);
    if (streams != local_streams)
        free(streams);
    return fe_type3_graphics_restore(s) && ok;
invalid:
    if (streams != local_streams)
        free(streams);
    return 0;
}
