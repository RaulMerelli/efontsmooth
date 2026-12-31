#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static void identity(double m[6])
{
    memset(m, 0, 6u * sizeof(*m));
    m[0] = m[3] = 1.0;
}

/* Apply a, then b, using PostScript's six matrix elements. */
static void multiply(const double a[6], const double b[6], double out[6])
{
    double r[6];
    r[0] = b[0] * a[0] + b[2] * a[1];
    r[1] = b[1] * a[0] + b[3] * a[1];
    r[2] = b[0] * a[2] + b[2] * a[3];
    r[3] = b[1] * a[2] + b[3] * a[3];
    r[4] = b[0] * a[4] + b[2] * a[5] + b[4];
    r[5] = b[1] * a[4] + b[3] * a[5] + b[5];
    memcpy(out, r, sizeof(r));
}

static int inverse(const double m[6], double out[6])
{
    double d = m[0] * m[3] - m[1] * m[2], r[6];
    if (d == 0.0 || d != d)
        return 0;
    r[0] = m[3] / d; r[1] = -m[1] / d;
    r[2] = -m[2] / d; r[3] = m[0] / d;
    r[4] = -(r[0] * m[4] + r[2] * m[5]);
    r[5] = -(r[1] * m[4] + r[3] * m[5]);
    memcpy(out, r, sizeof(r));
    return 1;
}

static void get_matrix(const PsGraphicsState *s, double m[6])
{
    m[0] = s->scale_x; m[1] = s->skew_y; m[2] = s->skew_x;
    m[3] = s->scale_y; m[4] = s->offset_x; m[5] = s->offset_y;
}

static int set_matrix(PsGraphicsState *s, const double m[6])
{
    uint32_t i;
    for (i = 0u; i < 6u; ++i)
        if (m[i] != m[i] || fabs(m[i]) > 10000000.0)
            return 0;
    s->scale_x = m[0]; s->skew_y = m[1]; s->skew_x = m[2];
    s->scale_y = m[3]; s->offset_x = m[4]; s->offset_y = m[5];
    return 1;
}

static int read_matrix(PsExecution *state, const PsValue *value, double m[6])
{
    double *data = fe_type3_array_data(state, value);
    if (data == 0 || value->number_count != 6u)
        return 0;
    memcpy(m, data, 6u * sizeof(*m));
    return 1;
}

static int write_matrix(PsExecution *state, const PsValue *value, const double m[6])
{
    PsValue number;
    uint32_t i;
    if (value->kind != FE_PS_ARRAY || value->number_count != 6u) return 0;
    memset(&number, 0, sizeof(number));
    number.kind = FE_PS_NUMBER;
    for (i = 0u; i < 6u; ++i) {
        number.number = m[i];
        if (!fe_type3_array_put(state, value, i, &number)) return 0;
    }
    return 1;
}

static int push_number(PsExecution *state, double number)
{
    PsValue *value;
    if (state->stack_count >= 256u || number != number || fabs(number) > 10000000.0)
        return 0;
    value = &state->stack[state->stack_count++];
    memset(value, 0, sizeof(*value));
    value->kind = FE_PS_NUMBER;
    value->number = number;
    return 1;
}

int fe_type3_matrix_operator(const unsigned char *op, uint32_t length, PsExecution *state)
{
    double a[6], b[6], c[6], n[2];
    uint32_t count = state->stack_count;
    int transform = named(op, length, "transform") || named(op, length, "dtransform") ||
                    named(op, length, "itransform") || named(op, length, "idtransform");
    if (named(op, length, "matrix")) {
        if (count >= 256u) return 0;
        identity(a);
        if (!fe_type3_array_create(state, a, 6u, &state->stack[state->stack_count])) return 0;
        ++state->stack_count;
        return 1;
    }
    if (named(op, length, "currentmatrix") || named(op, length, "identmatrix")) {
        if (count == 0u || state->stack[count - 1u].kind != FE_PS_ARRAY ||
            state->stack[count - 1u].number_count != 6u) return 0;
        if (named(op, length, "currentmatrix")) get_matrix(&state->state, a); else identity(a);
        return write_matrix(state, &state->stack[count - 1u], a);
    }
    if (named(op, length, "setmatrix") || named(op, length, "concat")) {
        if (count == 0u || !read_matrix(state, &state->stack[--state->stack_count], a)) return 0;
        if (named(op, length, "concat")) {
            get_matrix(&state->state, b);
            multiply(a, b, c);
        } else memcpy(c, a, sizeof(c));
        return set_matrix(&state->state, c);
    }
    if (named(op, length, "concatmatrix")) {
        if (count < 3u || state->stack[count - 1u].kind != FE_PS_ARRAY ||
            state->stack[count - 1u].number_count != 6u ||
            !read_matrix(state, &state->stack[count - 3u], a) || !read_matrix(state, &state->stack[count - 2u], b)) return 0;
        multiply(a, b, c);
        if (!write_matrix(state, &state->stack[count - 1u], c)) return 0;
        state->stack[count - 3u] = state->stack[count - 1u];
        state->stack_count -= 2u;
        return 1;
    }
    if (named(op, length, "invertmatrix")) {
        if (count < 2u || state->stack[count - 1u].kind != FE_PS_ARRAY ||
            state->stack[count - 1u].number_count != 6u || !read_matrix(state, &state->stack[count - 2u], a) ||
            !inverse(a, b)) return 0;
        if (!write_matrix(state, &state->stack[count - 1u], b)) return 0;
        state->stack[count - 2u] = state->stack[count - 1u];
        --state->stack_count;
        return 1;
    }
    if (transform) {
        int explicit_matrix = count != 0u && state->stack[count - 1u].kind == FE_PS_ARRAY;
        if (explicit_matrix) {
            if (!read_matrix(state, &state->stack[--state->stack_count], a)) return 0;
        } else get_matrix(&state->state, a);
        if ((named(op, length, "itransform") || named(op, length, "idtransform")) && !inverse(a, a)) return 0;
        if (!fe_type3_pop_numbers(state, 2u, n)) return 0;
        if (!push_number(state, a[0] * n[0] + a[2] * n[1] +
                         ((named(op, length, "dtransform") || named(op, length, "idtransform")) ? 0.0 : a[4]))) return 0;
        return push_number(state, a[1] * n[0] + a[3] * n[1] +
                           ((named(op, length, "dtransform") || named(op, length, "idtransform")) ? 0.0 : a[5]));
    }
    if (count != 0u && state->stack[count - 1u].kind == FE_PS_ARRAY &&
        (named(op, length, "scale") || named(op, length, "translate") || named(op, length, "rotate"))) {
        PsValue target = state->stack[--state->stack_count];
        int rotate = named(op, length, "rotate");
        if (target.number_count != 6u || !fe_type3_pop_numbers(state, rotate ? 1u : 2u, n)) return 0;
        identity(a);
        if (rotate) {
            double angle = n[0] * (3.14159265358979323846 / 180.0);
            a[0] = a[3] = cos(angle); a[1] = sin(angle); a[2] = -a[1];
        } else if (named(op, length, "scale")) { a[0] = n[0]; a[3] = n[1]; }
        else { a[4] = n[0]; a[5] = n[1]; }
        if (!write_matrix(state, &target, a)) return 0;
        state->stack[state->stack_count++] = target;
        return 1;
    }
    return -1;
}
