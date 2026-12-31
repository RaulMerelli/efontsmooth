#include "fontengine/reader/Type3FontInternal.h"

#include <limits.h>
#include <math.h>
#include <string.h>

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int integer(const PsValue *value, int *out)
{
    if (value->kind != FE_PS_NUMBER || value->number < INT_MIN || value->number > INT_MAX ||
        value->number != floor(value->number)) return 0;
    *out = (int)value->number;
    return 1;
}

static int push_scalar(PsExecution *state, PsValueKind kind, double number)
{
    PsValue *value;
    if (state->stack_count == 256u) return 0;
    value = &state->stack[state->stack_count++];
    memset(value, 0, sizeof(*value));
    value->kind = kind;
    value->number = number;
    return 1;
}

static void reverse(PsValue *stack, uint32_t first, uint32_t end)
{
    while (first < end && first < --end) {
        PsValue tmp = stack[first];
        stack[first++] = stack[end];
        stack[end] = tmp;
    }
}

int fe_type3_stack_operator(const unsigned char *op, uint32_t length, PsExecution *state)
{
    uint32_t n = state->stack_count, i;
    int a, b;
    int is_and = named(op, length, "and"), is_or = named(op, length, "or");
    int is_xor = named(op, length, "xor"), is_not = named(op, length, "not");
    if (named(op, length, "mark")) return push_scalar(state, FE_PS_MARK, 0.0);
    if (named(op, length, "count")) return push_scalar(state, FE_PS_NUMBER, (double)n);
    if (named(op, length, "clear")) { state->stack_count = 0u; return 1; }
    if (named(op, length, "counttomark") || named(op, length, "cleartomark")) {
        for (i = n; i != 0u; --i) if (state->stack[i - 1u].kind == FE_PS_MARK) {
            if (named(op, length, "counttomark")) return push_scalar(state, FE_PS_NUMBER, (double)(n - i));
            state->stack_count = i - 1u;
            return 1;
        }
        return 0;
    }
    if (named(op, length, "index")) {
        PsValue value;
        if (n < 2u || !integer(&state->stack[n - 1u], &a) || a < 0 || (uint32_t)a >= n - 1u) return 0;
        value = state->stack[n - 2u - (uint32_t)a];
        state->stack[n - 1u] = value;
        return 1;
    }
    if (named(op, length, "roll")) {
        if (n < 2u || !integer(&state->stack[n - 2u], &a) || !integer(&state->stack[n - 1u], &b) ||
            a < 0 || (uint32_t)a > n - 2u) return 0;
        state->stack_count -= 2u;
        if (a == 0) return 1;
        b %= a;
        if (b < 0) b += a;
        if (b != 0) {
            uint32_t end = n - 2u, start = end - (uint32_t)a;
            reverse(state->stack, start, end);
            reverse(state->stack, start, start + (uint32_t)b);
            reverse(state->stack, start + (uint32_t)b, end);
        }
        return 1;
    }
    if (named(op, length, "copy")) {
        if (n == 0u || state->stack[n - 1u].kind == FE_PS_ARRAY) return -1;
        if (!integer(&state->stack[n - 1u], &a) || a < 0 || (uint32_t)a > n - 1u ||
            (uint32_t)a > 256u - (n - 1u)) return 0;
        --state->stack_count;
        for (i = 0u; i < (uint32_t)a; ++i)
            state->stack[state->stack_count + i] = state->stack[n - 1u - (uint32_t)a + i];
        state->stack_count += (uint32_t)a;
        return 1;
    }
    if (is_and || is_or || is_xor || is_not) {
        PsValue *left, *right;
        unsigned int x, y, z;
        if (n < (is_not ? 1u : 2u)) return 0;
        left = &state->stack[n - (is_not ? 1u : 2u)];
        right = &state->stack[n - 1u];
        if (left->kind == FE_PS_BOOLEAN && (is_not || right->kind == FE_PS_BOOLEAN)) {
            left->number = is_not ? !left->number : is_and ? (left->number && right->number) :
                           is_or ? (left->number || right->number) : (!!left->number != !!right->number);
        } else {
            if (!integer(left, &a) || (!is_not && !integer(right, &b))) return 0;
            x = (unsigned int)a; y = is_not ? 0u : (unsigned int)b;
            z = is_not ? ~x : is_and ? x & y : is_or ? x | y : x ^ y;
            left->number = z > INT_MAX ? (double)z - 4294967296.0 : (double)z;
        }
        if (!is_not) --state->stack_count;
        return 1;
    }
    return -1;
}
