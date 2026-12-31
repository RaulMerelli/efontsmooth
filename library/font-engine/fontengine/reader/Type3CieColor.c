#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int named(const PsValue *value, const char *name)
{
    size_t n = strlen(name);
    return value->kind == FE_PS_NAME && value->length == n && memcmp(value->bytes, name, n) == 0;
}

static int entry(PsExecution *s, const PsValue *dict, const char *name, PsValue *value)
{
    PsValue key;
    memset(&key, 0, sizeof(key));
    key.kind = FE_PS_NAME;
    key.length = (uint32_t)strlen(name);
    memcpy(key.bytes, name, key.length);
    return fe_type3_dictionary_get(s, dict, &key, value);
}

static int numbers(PsExecution *s, const PsValue *v, uint32_t count, double *out)
{
    double *data;
    uint32_t i;
    if (v->kind != FE_PS_ARRAY || v->number_count != count || !fe_type3_readable(s, v) ||
        (data = fe_type3_array_data(s, v)) == 0)
        return 0;
    for (i = 0u; i < count; ++i) {
        if (!isfinite(data[i]))
            return 0;
        out[i] = data[i];
    }
    return 1;
}

static double clamp(double x, double lo, double hi)
{
    return fmax(lo, fmin(hi, x));
}

static int decode(PsExecution *s, const PsValue *dict, const char *key, uint32_t index, uint32_t count,
                  double *value)
{
    PsValue array, proc, arg;
    uint32_t old = s->stack_count;
    int ok;
    if (!entry(s, dict, key, &array))
        return 1;
    if (count != 1u) {
        if (array.kind != FE_PS_ARRAY || array.number_count != count || !fe_type3_readable(s, &array) ||
            !fe_type3_array_get(s, &array, index, &proc))
            return 0;
    } else
        proc = array;
    if (!fe_type3_is_procedure(&proc) || s->color_transform_active || old >= 256u)
        return 0;
    memset(&arg, 0, sizeof(arg));
    arg.kind = FE_PS_NUMBER;
    arg.real = 1;
    arg.number = *value;
    s->stack[s->stack_count++] = arg;
    s->color_transform_active = 1;
    ok = fe_type3_run_value(s, &proc, 1u);
    s->color_transform_active = 0;
    if (!ok || s->control || s->stack_count != old + 1u || s->stack[old].kind != FE_PS_NUMBER ||
        !isfinite(s->stack[old].number))
        return 0;
    *value = s->stack[old].number;
    s->stack_count = old;
    return 1;
}

static void matrix3(const double m[9], const double in[3], double out[3])
{
    uint32_t i;
    for (i = 0u; i < 3u; ++i)
        out[i] = m[i] * in[0] + m[3u + i] * in[1] + m[6u + i] * in[2];
}

static int table_dimensions(PsExecution *s, const PsValue *dict, uint32_t count, PsValue *table,
                            uint32_t dims[4], int validate)
{
    PsValue spec, v, row, bytes;
    uint32_t i, h, j, rows, row_size;
    uint64_t size;
    if (!entry(s, dict, "Table", &spec) || spec.kind != FE_PS_ARRAY || spec.number_count != count + 1u ||
        !fe_type3_readable(s, &spec))
        return 0;
    for (i = 0u; i < count; ++i) {
        if (!fe_type3_array_get(s, &spec, i, &v) || v.kind != FE_PS_NUMBER || v.real ||
            !(v.number >= 2 && v.number <= 65535) || floor(v.number) != v.number)
            return 0;
        dims[i] = (uint32_t)v.number;
    }
    if (!fe_type3_array_get(s, &spec, count, table) || table->kind != FE_PS_ARRAY ||
        !fe_type3_readable(s, table) || table->number_count != dims[0])
        return 0;
    rows = count == 4u ? dims[1] : 1u;
    size = (uint64_t)3u * dims[count - 1u] * dims[count - 2u];
    if (size > 65535u)
        return 0;
    row_size = (uint32_t)size;
    if (!validate)
        return 1;
    for (h = 0u; h < dims[0]; ++h) {
        if (!fe_type3_array_get(s, table, h, &row))
            return 0;
        if (count == 3u)
            bytes = row;
        else if (row.kind != FE_PS_ARRAY || row.number_count != rows || !fe_type3_readable(s, &row))
            return 0;
        for (j = 0u; j < rows; ++j) {
            if (count == 4u && !fe_type3_array_get(s, &row, j, &bytes))
                return 0;
            if (bytes.kind != FE_PS_STRING || bytes.length != row_size || !fe_type3_readable(s, &bytes))
                return 0;
        }
    }
    return 1;
}

static int table_color(PsExecution *s, const PsValue *dict, uint32_t count, const double *input,
                       double abc[3])
{
    PsValue table, row, bytes, v;
    uint32_t dims[4], lo[4], hi[4], i, corner;
    double fraction[4], ranges[8] = {0, 1, 0, 1, 0, 1, 0, 1};
    double input_ranges[8];
    double abc_range[6] = {0, 1, 0, 1, 0, 1};
    if (!table_dimensions(s, dict, count, &table, dims, 0))
        return 0;
    if (entry(s, dict, count == 4u ? "RangeHIJK" : "RangeHIJ", &v) && !numbers(s, &v, 2u * count, ranges))
        return 0;
    if (entry(s, dict, "RangeABC", &v) && !numbers(s, &v, 6u, abc_range))
        return 0;
    memcpy(input_ranges, s->state.cie_range, sizeof(input_ranges));
    for (i = 0u; i < count; ++i) {
        double x = clamp(input[i], input_ranges[2u * i], input_ranges[2u * i + 1u]), t;
        if (ranges[2u * i] >= ranges[2u * i + 1u] ||
            !decode(s, dict, count == 4u ? "DecodeDEFG" : "DecodeDEF", i, count, &x))
            return 0;
        t = (clamp(x, ranges[2u * i], ranges[2u * i + 1u]) - ranges[2u * i]) /
            (ranges[2u * i + 1u] - ranges[2u * i]) * (dims[i] - 1u);
        lo[i] = (uint32_t)floor(t);
        hi[i] = lo[i] + 1u < dims[i] ? lo[i] + 1u : lo[i];
        fraction[i] = t - lo[i];
    }
    abc[0] = abc[1] = abc[2] = 0;
    for (corner = 0u; corner < (1u << count); ++corner) {
        uint32_t index[4], offset;
        double weight = 1;
        const unsigned char *data;
        for (i = 0u; i < count; ++i) {
            int upper = (corner & (1u << i)) != 0u;
            index[i] = upper ? hi[i] : lo[i];
            weight *= upper ? fraction[i] : 1.0 - fraction[i];
        }
        if (weight == 0)
            continue;
        if (!fe_type3_array_get(s, &table, index[0], &row))
            return 0;
        if (count == 4u) {
            if (!fe_type3_array_get(s, &row, index[1], &bytes))
                return 0;
            offset = 3u * (index[2] * dims[3] + index[3]);
        } else {
            bytes = row;
            offset = 3u * (index[1] * dims[2] + index[2]);
        }
        data = fe_type3_string_data(s, &bytes);
        if (data == 0 || !fe_type3_readable(s, &bytes) || offset + 3u > bytes.length)
            return 0;
        for (i = 0u; i < 3u; ++i)
            abc[i] += weight * data[offset + i] / 255.0;
    }
    for (i = 0u; i < 3u; ++i)
        abc[i] = abc_range[2u * i] + abc[i] * (abc_range[2u * i + 1u] - abc_range[2u * i]);
    return 1;
}

/* Bradford adaptation to the sRGB D65 white point, then the sRGB transfer curve. */
static void xyz_to_rgb(const double xyz[3], const double white[3], const double black[3], double rgb[3])
{
    static const double bradford[9] = {0.8951,  -0.7502, 0.0389, 0.2664, 1.7135,
                                       -0.0685, -0.1614, 0.0367, 1.0296};
    static const double inverse[9] = {0.9869929, 0.4323053, -0.0085287, -0.1470543, 0.5183603,
                                      0.0400428, 0.1599627, 0.0492912,  0.9684867};
    static const double d65[3] = {0.95047, 1.0, 1.08883};
    double src[3], dst[3], v[3], adapted[3], normalized[3];
    uint32_t i;
    for (i = 0u; i < 3u; ++i)
        normalized[i] = white[i] > black[i] ? (xyz[i] - black[i]) * white[i] / (white[i] - black[i]) : xyz[i];
    matrix3(bradford, white, src);
    matrix3(bradford, d65, dst);
    matrix3(bradford, normalized, v);
    for (i = 0u; i < 3u; ++i)
        v[i] = fabs(src[i]) > 1e-12 ? v[i] * dst[i] / src[i] : v[i];
    matrix3(inverse, v, adapted);
    rgb[0] = 3.2404542 * adapted[0] - 1.5371385 * adapted[1] - 0.4985314 * adapted[2];
    rgb[1] = -0.9692660 * adapted[0] + 1.8760108 * adapted[1] + 0.0415560 * adapted[2];
    rgb[2] = 0.0556434 * adapted[0] - 0.2040259 * adapted[1] + 1.0572252 * adapted[2];
    for (i = 0u; i < 3u; ++i) {
        double x = clamp(rgb[i], 0.0, 1.0);
        rgb[i] = x <= 0.0031308 ? 12.92 * x : 1.055 * pow(x, 1.0 / 2.4) - 0.055;
    }
}

int fe_type3_cie_color(PsExecution *s, const PsGraphicsState *g, const double *values, double rgb[3],
                        uint32_t depth)
{
    PsValue dict;
    double a[3] = {0, 0, 0}, lmn[3] = {0, 0, 0}, xyz[3], matrix[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    double range[6] = {0, 1, 0, 1, 0, 1}, white[3], black[3] = {0, 0, 0};
    PsValue v;
    uint32_t i;
    if (depth > 24u || !fe_type3_array_get(s, &g->cie_space, 1u, &dict) || dict.kind != FE_PS_DICTIONARY ||
        !entry(s, &dict, "WhitePoint", &v) || !numbers(s, &v, 3u, white))
        return 0;
    if (entry(s, &dict, "BlackPoint", &v) && !numbers(s, &v, 3u, black))
        return 0;
    if (entry(s, &dict, "RangeLMN", &v) && !numbers(s, &v, 6u, range))
        return 0;
    if (g->cie_count == 1u) {
        double m[3] = {1, 1, 1};
        if (entry(s, &dict, "MatrixA", &v) && !numbers(s, &v, 3u, m))
            return 0;
        a[0] = clamp(values[0], g->cie_range[0], g->cie_range[1]);
        if (!decode(s, &dict, "DecodeA", 0u, 1u, &a[0]))
            return 0;
        for (i = 0u; i < 3u; ++i)
            lmn[i] = a[0] * m[i];
    } else {
        if (entry(s, &dict, "MatrixABC", &v) && !numbers(s, &v, 9u, matrix))
            return 0;
        if (g->cie_table && !table_color(s, &dict, g->cie_count, values, a))
            return 0;
        for (i = 0u; i < 3u; ++i) {
            if (!g->cie_table)
                a[i] = clamp(values[i], g->cie_range[2u * i], g->cie_range[2u * i + 1u]);
            else {
                double abc_range[6] = {0, 1, 0, 1, 0, 1};
                if (entry(s, &dict, "RangeABC", &v) && !numbers(s, &v, 6u, abc_range))
                    return 0;
                a[i] = clamp(a[i], abc_range[2u * i], abc_range[2u * i + 1u]);
            }
            if (!decode(s, &dict, "DecodeABC", i, 3u, &a[i]))
                return 0;
        }
        matrix3(matrix, a, lmn);
    }
    for (i = 0u; i < 3u; ++i) {
        if (range[2u * i] > range[2u * i + 1u])
            return 0;
        lmn[i] = clamp(lmn[i], range[2u * i], range[2u * i + 1u]);
        if (!decode(s, &dict, "DecodeLMN", i, 3u, &lmn[i]))
            return 0;
    }
    memset(matrix, 0, sizeof(matrix));
    matrix[0] = matrix[4] = matrix[8] = 1;
    if (entry(s, &dict, "MatrixLMN", &v) && !numbers(s, &v, 9u, matrix))
        return 0;
    matrix3(matrix, lmn, xyz);
    for (i = 0u; i < 3u; ++i)
        if (!isfinite(xyz[i]))
            return 0;
    xyz_to_rgb(xyz, white, black, rgb);
    return 1;
}

int fe_type3_set_cie_space(PsExecution *s, const PsValue *space)
{
    PsValue family, dict, v;
    PsGraphicsState *g = &s->state;
    double white[3], black[3] = {0, 0, 0};
    uint32_t i;
    if (space->kind != FE_PS_ARRAY || space->number_count != 2u || !fe_type3_readable(s, space) ||
        !fe_type3_array_get(s, space, 0u, &family) || !fe_type3_array_get(s, space, 1u, &dict) ||
        dict.kind != FE_PS_DICTIONARY || !entry(s, &dict, "WhitePoint", &v) || !numbers(s, &v, 3u, white) ||
        white[0] <= 0 || white[1] != 1 || white[2] <= 0)
        return 0;
    g->cie_count = named(&family, "CIEBasedA")      ? 1u
                   : named(&family, "CIEBasedABC")  ? 3u
                   : named(&family, "CIEBasedDEF")  ? 3u
                   : named(&family, "CIEBasedDEFG") ? 4u
                                                    : 0u;
    g->cie_table = named(&family, "CIEBasedDEF") || named(&family, "CIEBasedDEFG");
    if (!g->cie_count)
        return 0;
    if (entry(s, &dict, "BlackPoint", &v) && !numbers(s, &v, 3u, black))
        return 0;
    for (i = 0u; i < 4u; ++i) {
        g->cie_range[2u * i] = 0;
        g->cie_range[2u * i + 1u] = 1;
        if (i < 3u && black[i] < 0)
            return 0;
    }
    if (entry(s, &dict,
              named(&family, "CIEBasedDEF")    ? "RangeDEF"
              : named(&family, "CIEBasedDEFG") ? "RangeDEFG"
              : g->cie_count == 1u             ? "RangeA"
                                               : "RangeABC",
              &v) &&
        !numbers(s, &v, 2u * g->cie_count, g->cie_range))
        return 0;
    if (named(&family, "CIEBasedDEF") || named(&family, "CIEBasedDEFG")) {
        PsValue table;
        uint32_t dims[4];
        if (!table_dimensions(s, &dict, g->cie_count, &table, dims, 1))
            return 0;
        for (i = 0u; i < g->cie_count; ++i) {
            double x = clamp(0, g->cie_range[2u * i], g->cie_range[2u * i + 1u]);
            if (g->cie_range[2u * i] > g->cie_range[2u * i + 1u])
                return 0;
            g->cie_components[i] = x;
        }
    }
    for (i = 0u; i < g->cie_count; ++i) {
        if (g->cie_range[2u * i] > g->cie_range[2u * i + 1u])
            return 0;
        g->cie_components[i] = clamp(0, g->cie_range[2u * i], g->cie_range[2u * i + 1u]);
    }
    g->cie_space = *space;
    g->color_space = 5u;
    g->no_paint = 0;
    return fe_type3_cie_color(s, g, g->cie_components, g->color, 0u);
}
