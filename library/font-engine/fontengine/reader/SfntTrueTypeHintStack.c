#include "fontengine/reader/SfntTrueTypeHintStack.h"

FontEngineStatus fe_sfnt_truetype_hint_stack(int32_t *stack, uint32_t *stack_count,
                                                 uint32_t stack_capacity, unsigned char opcode)
{
    int32_t value, index;
    uint32_t position, move_index;
    if (stack == 0 || stack_count == 0 || *stack_count > stack_capacity)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (opcode == 0x20u) {
        if (*stack_count == 0u || *stack_count >= stack_capacity)
            return FONT_ENGINE_INVALID_FONT;
        stack[*stack_count] = stack[*stack_count - 1u];
        ++*stack_count;
    } else if (opcode == 0x21u) {
        if (*stack_count == 0u)
            return FONT_ENGINE_INVALID_FONT;
        --*stack_count;
    } else if (opcode == 0x22u) {
        *stack_count = 0u;
    } else if (opcode == 0x23u) {
        if (*stack_count < 2u)
            return FONT_ENGINE_INVALID_FONT;
        value = stack[*stack_count - 1u];
        stack[*stack_count - 1u] = stack[*stack_count - 2u];
        stack[*stack_count - 2u] = value;
    } else if (opcode == 0x24u) {
        if (*stack_count >= stack_capacity)
            return FONT_ENGINE_INVALID_FONT;
        value = (int32_t)*stack_count;
        stack[*stack_count] = value;
        ++*stack_count;
    } else if (opcode == 0x25u || opcode == 0x26u) {
        if (*stack_count == 0u)
            return FONT_ENGINE_INVALID_FONT;
        index = stack[--*stack_count];
        if (index <= 0 || (uint32_t)index > *stack_count)
            return FONT_ENGINE_INVALID_FONT;
        position = *stack_count - (uint32_t)index;
        value = stack[position];
        if (opcode == 0x25u) {
            if (*stack_count >= stack_capacity)
                return FONT_ENGINE_INVALID_FONT;
            stack[(*stack_count)++] = value;
        } else {
            for (move_index = position; move_index + 1u < *stack_count; ++move_index)
                stack[move_index] = stack[move_index + 1u];
            stack[*stack_count - 1u] = value;
        }
    } else if (opcode == 0x8au) {
        if (*stack_count < 3u)
            return FONT_ENGINE_INVALID_FONT;
        value = stack[*stack_count - 3u];
        stack[*stack_count - 3u] = stack[*stack_count - 2u];
        stack[*stack_count - 2u] = stack[*stack_count - 1u];
        stack[*stack_count - 1u] = value;
    } else
        return FONT_ENGINE_UNSUPPORTED;
    return FONT_ENGINE_OK;
}
