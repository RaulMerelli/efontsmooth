#include "fontengine/reader/CffOutlineInternal.h"

#include <math.h>

#define CFF_STACK_LIMIT 48u
#define CFF_COORD_LIMIT 10000000.0

static int push(CffVm *vm, double value)
{
    if (vm->stack_count >= CFF_STACK_LIMIT || value != value || fabs(value) > CFF_COORD_LIMIT)
        return 0;
    vm->stack[vm->stack_count++] = value;
    return 1;
}

int fe_cff2_ignore_unknown_operator(CffVm *vm)
{
    if (vm == 0 || !vm->cff2)
        return 0;
    vm->stack_count = 0u;
    return 1;
}

static int pop(CffVm *vm, double *value)
{
    if (vm->stack_count == 0u)
        return 0;
    *value = vm->stack[--vm->stack_count];
    return 1;
}

static int integer_operand(double value, int32_t *out_integer)
{
    double integral = floor(value);
    if (integral != value || value < -2147483648.0 || value > 2147483647.0)
        return 0;
    *out_integer = (int32_t)integral;
    return 1;
}

int fe_cff_stack_escape(CffVm *vm, unsigned char escape)
{
    double a;
    double b;
    int32_t index;

    if (escape == 3u || escape == 4u || escape == 5u || escape == 9u || escape == 10u || escape == 11u ||
        escape == 12u || escape == 14u || escape == 15u || escape == 18u || escape == 20u || escape == 21u ||
        escape == 22u || escape == 23u || escape == 24u || escape == 26u || escape == 27u || escape == 28u ||
        escape == 29u || escape == 30u) {
        if (escape == 3u || escape == 4u || escape == 15u) {
            if (!pop(vm, &b) || !pop(vm, &a))
                return 0;
            if (escape == 3u)
                a = (a != 0.0 && b != 0.0) ? 1.0 : 0.0;
            else if (escape == 4u)
                a = (a != 0.0 || b != 0.0) ? 1.0 : 0.0;
            else
                a = (a == b) ? 1.0 : 0.0;
            return push(vm, a);
        }
        if (escape == 5u) {
            if (!pop(vm, &a))
                return 0;
            return push(vm, a == 0.0 ? 1.0 : 0.0);
        }
        if (escape == 9u || escape == 14u || escape == 18u || escape == 26u) {
            if (!pop(vm, &a))
                return 0;
            if (escape == 9u)
                a = fabs(a);
            else if (escape == 14u)
                a = -a;
            else if (escape == 26u) {
                if (a < 0.0)
                    return 0;
                a = sqrt(a);
            }
            return escape == 18u || push(vm, a);
        }
        if (escape == 10u || escape == 11u || escape == 12u || escape == 24u) {
            if (!pop(vm, &b) || !pop(vm, &a))
                return 0;
            if (escape == 10u)
                a += b;
            else if (escape == 11u)
                a -= b;
            else if (escape == 12u) {
                if (b == 0.0)
                    return 0;
                a /= b;
            } else
                a *= b;
            return push(vm, a);
        }
        if (escape == 20u) {
            if (!pop(vm, &b) || !pop(vm, &a) || !integer_operand(b, &index) || index < 0 || index >= 32)
                return 0;
            vm->transient[index] = a;
            return 1;
        }
        if (escape == 21u) {
            if (!pop(vm, &a) || !integer_operand(a, &index) || index < 0 || index >= 32)
                return 0;
            return push(vm, vm->transient[index]);
        }
        if (escape == 22u) {
            double v1;
            double v2;
            double s1;
            double s2;
            if (!pop(vm, &v2) || !pop(vm, &v1) || !pop(vm, &s2) || !pop(vm, &s1))
                return 0;
            return push(vm, v1 <= v2 ? s1 : s2);
        }
        if (escape == 23u) {
            vm->random_state ^= vm->random_state << 13;
            vm->random_state ^= vm->random_state >> 17;
            vm->random_state ^= vm->random_state << 5;
            return push(vm, ((double)vm->random_state + 1.0) / 4294967297.0);
        }
        if (escape == 27u) {
            if (vm->stack_count == 0u)
                return 0;
            return push(vm, vm->stack[vm->stack_count - 1u]);
        }
        if (escape == 28u) {
            if (vm->stack_count < 2u)
                return 0;
            a = vm->stack[vm->stack_count - 1u];
            vm->stack[vm->stack_count - 1u] = vm->stack[vm->stack_count - 2u];
            vm->stack[vm->stack_count - 2u] = a;
            return 1;
        }
        if (escape == 29u) {
            if (!pop(vm, &a) || !integer_operand(a, &index))
                return 0;
            if (index < 0)
                index = 0;
            else if ((uint32_t)index >= vm->stack_count)
                return 0;
            return push(vm, vm->stack[vm->stack_count - 1u - (uint32_t)index]);
        }
        {
            int32_t amount;
            int32_t rotation;
            uint32_t i;
            uint32_t steps;
            if (!pop(vm, &b) || !pop(vm, &a) || !integer_operand(a, &amount) ||
                !integer_operand(b, &rotation) || amount < 0 || (uint32_t)amount > vm->stack_count)
                return 0;
            if (amount == 0)
                return 1;
            rotation %= amount;
            if (rotation < 0)
                rotation += amount;
            for (steps = 0u; steps < (uint32_t)rotation; ++steps) {
                double top = vm->stack[vm->stack_count - 1u];
                for (i = vm->stack_count - 1u; i > vm->stack_count - (uint32_t)amount; --i)
                    vm->stack[i] = vm->stack[i - 1u];
                vm->stack[vm->stack_count - (uint32_t)amount] = top;
            }
            return 1;
        }
    }
    return 0;
}
