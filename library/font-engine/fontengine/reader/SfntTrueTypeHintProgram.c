#include "fontengine/reader/SfntTrueTypeHintProgram.h"

static int hint_skip_push_data(const unsigned char *program, uint32_t length, uint32_t *cursor,
                              unsigned char opcode)
{
    uint32_t amount;
    if (opcode >= 0xb0u && opcode <= 0xb7u)
        amount = (uint32_t)(opcode - 0xb0u) + 1u;
    else if (opcode >= 0xb8u && opcode <= 0xbfu)
        amount = ((uint32_t)(opcode - 0xb8u) + 1u) * 2u;
    else if (opcode == 0x40u || opcode == 0x41u) {
        if (*cursor >= length)
            return 0;
        amount = program[(*cursor)++];
        if (opcode == 0x41u)
            amount *= 2u;
    } else
        return 1;
    if (amount > length - *cursor)
        return 0;
    *cursor += amount;
    return 1;
}

int fe_sfnt_truetype_hint_find_function_end(const unsigned char *program, uint32_t length, uint32_t start,
                                             uint32_t *out_end)
{
    uint32_t cursor = start;
    while (cursor < length) {
        unsigned char opcode = program[cursor++];
        if (opcode == 0x2du) {
            *out_end = cursor - 1u;
            return 1;
        }
        if (opcode == 0x2cu || !hint_skip_push_data(program, length, &cursor, opcode))
            return 0;
    }
    return 0;
}

int fe_sfnt_truetype_hint_find_if_boundary(const unsigned char *program, uint32_t length, uint32_t start,
                                            int seek_else, uint32_t *out_cursor)
{
    uint32_t cursor = start;
    uint32_t depth = 0u;
    while (cursor < length) {
        unsigned char opcode = program[cursor++];
        if (opcode == 0x58u)
            ++depth;
        else if (opcode == 0x1bu && depth == 0u && seek_else) {
            *out_cursor = cursor;
            return 1;
        } else if (opcode == 0x59u) {
            if (depth == 0u) {
                *out_cursor = cursor;
                return 1;
            }
            --depth;
        }
        if (!hint_skip_push_data(program, length, &cursor, opcode))
            return 0;
    }
    return 0;
}
