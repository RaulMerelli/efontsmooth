#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <string.h>

#define PS_STRING_LIMIT 65535u

static int space(unsigned char c)
{
    return c == 0u || c == 9u || c == 10u || c == 12u || c == 13u || c == 32u;
}

static int hex(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* Count the complete decoded string even when the inline buffer is smaller. */
static int emit(unsigned char *output, uint32_t capacity, uint32_t *count, unsigned char c)
{
    if (*count >= PS_STRING_LIMIT) return 0;
    if (output != 0 && *count < capacity) output[*count] = c;
    ++*count;
    return 1;
}

int fe_type3_decode_string(const unsigned char *bytes, uint32_t length, uint32_t *position,
                            unsigned char *output, uint32_t capacity, uint32_t *out_length)
{
    uint32_t count = 0u, depth = 1u;
    unsigned char opener;
    if (bytes == 0 || position == 0 || out_length == 0 || *position >= length) return 0;
    opener = bytes[(*position)++];
    if (opener == '(') {
        while (*position < length) {
            unsigned char ch = bytes[(*position)++];
            if (ch == '\\' && *position < length) {
                unsigned char next = bytes[(*position)++];
                if (next >= '0' && next <= '7') {
                    uint32_t octal = (uint32_t)(next - '0'), digits = 0u;
                    while (digits < 2u && *position < length && bytes[*position] >= '0' && bytes[*position] <= '7') {
                        octal = octal * 8u + (uint32_t)(bytes[(*position)++] - '0');
                        ++digits;
                    }
                    ch = (unsigned char)octal;
                } else if (next == 'n') ch = '\n';
                else if (next == 'r') ch = '\r';
                else if (next == 't') ch = '\t';
                else if (next == 'b') ch = '\b';
                else if (next == 'f') ch = '\f';
                else if (next == '\n') continue;
                else if (next == '\r') {
                    if (*position < length && bytes[*position] == '\n') ++*position;
                    continue;
                } else ch = next;
            } else if (ch == '\r') {
                if (*position < length && bytes[*position] == '\n') ++*position;
                ch = '\n';
            } else if (ch == '(') {
                ++depth;
            } else if (ch == ')' && --depth == 0u) {
                *out_length = count;
                return 1;
            }
            if (!emit(output, capacity, &count, ch)) return 0;
        }
    } else if (opener == '<' && *position < length && bytes[*position] != '<') {
        if (bytes[*position] != '~') {
            int high = -1;
            while (*position < length) {
                unsigned char ch = bytes[(*position)++];
                int digit;
                if (ch == '>') {
                    if (high >= 0 && !emit(output, capacity, &count, (unsigned char)(high << 4))) return 0;
                    *out_length = count;
                    return 1;
                }
                if (space(ch)) continue;
                digit = hex(ch);
                if (digit < 0) return 0;
                if (high < 0) high = digit;
                else {
                    if (!emit(output, capacity, &count, (unsigned char)((high << 4) | digit))) return 0;
                    high = -1;
                }
            }
        } else {
            uint64_t group = 0u;
            uint32_t digits = 0u;
            ++*position;
            while (*position < length) {
                unsigned char ch = bytes[(*position)++];
                uint32_t n, i;
                if (space(ch)) continue;
                if (ch == 'z') {
                    if (digits != 0u) return 0;
                    for (i = 0u; i < 4u; ++i) if (!emit(output, capacity, &count, 0u)) return 0;
                    continue;
                }
                if (ch == '~') {
                    if (*position >= length || bytes[(*position)++] != '>' || digits == 1u) return 0;
                    if (digits == 0u) { *out_length = count; return 1; }
                    n = digits - 1u;
                    while (digits++ < 5u) group = group * 85u + 84u;
                } else {
                    if (ch < '!' || ch > 'u') return 0;
                    group = group * 85u + (uint32_t)(ch - '!');
                    if (++digits < 5u) continue;
                    n = 4u;
                }
                if (group > 0xffffffffu) return 0;
                for (i = 0u; i < n; ++i)
                    if (!emit(output, capacity, &count, (unsigned char)(group >> (24u - 8u * i)))) return 0;
                if (ch == '~') { *out_length = count; return 1; }
                group = 0u;
                digits = 0u;
            }
        }
    }
    return 0;
}

int fe_type3_read_execution_value(const unsigned char *bytes, uint32_t length, uint32_t *position,
                                  PsExecution *state, PsValue *value)
{
    uint32_t start = *position, count;
    unsigned char *buffer;
    int ok;
    if (start >= length) return 0;
    if (bytes[start] != '(' && !(bytes[start] == '<' && start + 1u < length && bytes[start + 1u] != '<'))
        return fe_type3_read_value(bytes, length, position, value);
    memset(value, 0, sizeof(*value));
    if (!fe_type3_decode_string(bytes, length, position, value->bytes, sizeof(value->bytes), &count))
        return 0;
    if (count <= sizeof(value->bytes)) {
        value->kind = FE_PS_STRING;
        value->length = count;
        return fe_type3_string_materialize(state, value);
    }
    buffer = (unsigned char *)malloc(count);
    if (buffer == 0) return 0;
    *position = start;
    ok = fe_type3_decode_string(bytes, length, position, buffer, count, &count) &&
         fe_type3_string_create(state, buffer, count, value);
    free(buffer);
    return ok;
}
