#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE3_MAX_PROCEDURES 4096u
#define TYPE3_MAX_BYTES (64u * 1024u * 1024u)

static int is_space(unsigned char value)
{
    return value == 0u || value == 9u || value == 10u || value == 12u || value == 13u || value == 32u;
}

void fe_type3_skip_space(const unsigned char *bytes, uint32_t length, uint32_t *position)
{
    while (*position < length) {
        if (bytes[*position] == '%') {
            while (*position < length && bytes[*position] != '\n' && bytes[*position] != '\r')
                ++*position;
        } else if (is_space(bytes[*position])) {
            ++*position;
        } else {
            break;
        }
    }
}

static int is_delimiter(unsigned char value)
{
    return value == '{' || value == '}' || value == '[' || value == ']' || value == '(' || value == ')' ||
           value == '<' || value == '>' || value == '/';
}

int fe_type3_read_token(const unsigned char *bytes, uint32_t length, uint32_t *position,
                         unsigned char *out_token, uint32_t capacity, uint32_t *out_length)
{
    uint32_t start;
    uint32_t count;

    if (bytes == 0 || position == 0 || out_token == 0 || out_length == 0 || capacity == 0u)
        return 0;
    fe_type3_skip_space(bytes, length, position);
    if (*position >= length)
        return 0;
    start = *position;
    if (bytes[*position] == '/' && *position + 1u < length && !is_delimiter(bytes[*position + 1u]) &&
        !is_space(bytes[*position + 1u]) && bytes[*position + 1u] != '%') {
        ++*position;
        while (*position < length && !is_space(bytes[*position]) && bytes[*position] != '%' &&
               !is_delimiter(bytes[*position]))
            ++*position;
    } else if (is_delimiter(bytes[*position])) {
        ++*position;
        if ((bytes[start] == '<' || bytes[start] == '>') && *position < length &&
            bytes[*position] == bytes[start])
            ++*position;
    } else {
        while (*position < length && !is_space(bytes[*position]) && bytes[*position] != '%' &&
               !is_delimiter(bytes[*position]))
            ++*position;
    }
    count = *position - start;
    if (count == 0u || count > capacity)
        return 0;
    memcpy(out_token, bytes + start, count);
    *out_length = count;
    return 1;
}

int fe_type3_read_procedure(const unsigned char *bytes, uint32_t length, uint32_t *position,
                             const unsigned char **out_bytes, uint32_t *out_length)
{
    uint32_t start;
    uint32_t depth = 1u;
    uint32_t string_depth = 0u;
    int escaped = 0;

    if (bytes == 0 || position == 0 || out_bytes == 0 || out_length == 0)
        return 0;
    fe_type3_skip_space(bytes, length, position);
    if (*position >= length || bytes[*position] != '{')
        return 0;
    start = ++*position;
    while (*position < length) {
        unsigned char value = bytes[*position];
        if (string_depth != 0u) {
            if (escaped)
                escaped = 0;
            else if (value == '\\')
                escaped = 1;
            else if (value == '(')
                ++string_depth;
            else if (value == ')')
                --string_depth;
        } else if (value == '%') {
            while (*position < length && bytes[*position] != '\n' && bytes[*position] != '\r')
                ++*position;
            continue;
        } else if (value == '(') {
            string_depth = 1u;
        } else if (value == '<' && *position + 1u < length && bytes[*position + 1u] == '<') {
            ++*position;
        } else if (value == '<' && *position + 1u < length) {
            int ascii85 = bytes[*position + 1u] == '~';
            *position += ascii85 ? 2u : 1u;
            while (*position < length && !(bytes[*position] == '>' &&
                                           (!ascii85 || (*position > 0u && bytes[*position - 1u] == '~'))))
                ++*position;
            if (*position >= length)
                return 0;
        } else if (value == '{') {
            ++depth;
        } else if (value == '}' && --depth == 0u) {
            *out_bytes = bytes + start;
            *out_length = *position - start;
            ++*position;
            return 1;
        }
        ++*position;
    }
    return 0;
}

/* PostScript radix integers are unsigned 32-bit values reinterpreted as signed. */
static int read_radix_number(const unsigned char *token, uint32_t length, double *number)
{
    uint32_t base = 0u, value = 0u, i = 0u;
    while (i < length && token[i] >= '0' && token[i] <= '9') {
        if (base > 36u)
            return 0;
        base = base * 10u + (uint32_t)(token[i++] - '0');
    }
    if (base < 2u || base > 36u || i >= length || token[i++] != '#' || i == length)
        return 0;
    while (i < length) {
        unsigned char ch = token[i++];
        uint32_t digit;
        if (ch >= '0' && ch <= '9')
            digit = (uint32_t)(ch - '0');
        else if (ch >= 'A' && ch <= 'Z')
            digit = (uint32_t)(ch - 'A') + 10u;
        else if (ch >= 'a' && ch <= 'z')
            digit = (uint32_t)(ch - 'a') + 10u;
        else
            return 0;
        if (digit >= base || value > (0xffffffffu - digit) / base)
            return 0;
        value = value * base + digit;
    }
    *number = value <= 0x7fffffffu ? (double)value : (double)value - 4294967296.0;
    return 1;
}

static int decimal_number(const unsigned char *token, uint32_t length)
{
    uint32_t i = 0u, digits = 0u;
    if (i < length && (token[i] == '+' || token[i] == '-'))
        ++i;
    while (i < length && token[i] >= '0' && token[i] <= '9') {
        ++i;
        ++digits;
    }
    if (i < length && token[i] == '.') {
        ++i;
        while (i < length && token[i] >= '0' && token[i] <= '9') {
            ++i;
            ++digits;
        }
    }
    if (digits == 0u)
        return 0;
    if (i < length && (token[i] == 'e' || token[i] == 'E')) {
        uint32_t exponent_start;
        ++i;
        if (i < length && (token[i] == '+' || token[i] == '-'))
            ++i;
        exponent_start = i;
        while (i < length && token[i] >= '0' && token[i] <= '9')
            ++i;
        if (i == exponent_start)
            return 0;
    }
    return i == length;
}

int fe_type3_read_value(const unsigned char *bytes, uint32_t length, uint32_t *position, PsValue *value)
{
    unsigned char token[256];
    uint32_t token_length;
    char number_text[256];
    char *end;
    double number;

    if (bytes == 0 || position == 0 || value == 0)
        return 0;
    fe_type3_skip_space(bytes, length, position);
    if (*position >= length)
        return 0;
    memset(value, 0, sizeof(*value));
    if (bytes[*position] == '{') {
        value->kind = FE_PS_PROCEDURE;
        value->executable = 1;
        return fe_type3_read_procedure(bytes, length, position, &value->procedure, &value->procedure_length);
    }
    if (bytes[*position] == '(' ||
        (bytes[*position] == '<' && *position + 1u < length && bytes[*position + 1u] != '<')) {
        uint32_t count;
        if (!fe_type3_decode_string(bytes, length, position, value->bytes, sizeof(value->bytes), &count) ||
            count > sizeof(value->bytes))
            return 0;
        value->kind = FE_PS_STRING;
        value->length = count;
        return 1;
    }
    if (!fe_type3_read_token(bytes, length, position, token, sizeof(token), &token_length))
        return 0;
    if (read_radix_number(token, token_length, &number)) {
        value->kind = FE_PS_NUMBER;
        value->number = number;
        return 1;
    }
    if (token_length < sizeof(number_text) && decimal_number(token, token_length)) {
        memcpy(number_text, token, token_length);
        number_text[token_length] = '\0';
        number = strtod(number_text, &end);
        if (end == number_text + token_length && end != number_text && number == number &&
            fabs(number) <= 10000000.0) {
            value->kind = FE_PS_NUMBER;
            value->number = number;
            value->real = memchr(token, '.', token_length) != 0 || memchr(token, 'e', token_length) != 0 ||
                          memchr(token, 'E', token_length) != 0;
            return 1;
        }
    }
    value->kind = FE_PS_NAME;
    value->executable = token[0] != '/';
    if (token[0] == '/') {
        if (token_length <= 1u)
            return 0;
        --token_length;
        memmove(token, token + 1u, token_length);
    }
    memcpy(value->bytes, token, token_length);
    value->length = token_length;
    return 1;
}

static int same_name(const unsigned char *left, uint32_t left_length, const unsigned char *right,
                     uint32_t right_length)
{
    return left_length == right_length && memcmp(left, right, left_length) == 0;
}

int fe_type3_collect_procedures(const unsigned char *bytes, uint32_t length, PsProcedure **out_procedures,
                                 uint32_t *out_count)
{
    PsProcedure *items;
    uint32_t count = 0u;
    uint32_t capacity = 16u;
    uint32_t position = 0u;
    int charproc_mode = 0, pending_charprocs = 0;

    if (bytes == 0 || out_procedures == 0 || out_count == 0 || length > TYPE3_MAX_BYTES)
        return 0;
    *out_procedures = 0;
    *out_count = 0u;
    items = (PsProcedure *)calloc(capacity, sizeof(*items));
    if (items == 0)
        return 0;
    while (position < length) {
        PsValue value;
        if (!fe_type3_read_value(bytes, length, &position, &value))
            break;
        if (value.kind == FE_PS_NAME && value.length == 9u && memcmp(value.bytes, "CharProcs", 9u) == 0) {
            pending_charprocs = 1;
            continue;
        }
        if (value.kind == FE_PS_NAME && value.executable) {
            if (((value.length == 5u && memcmp(value.bytes, "begin", 5u) == 0) ||
                 (value.length == 2u && memcmp(value.bytes, "<<", 2u) == 0)) &&
                pending_charprocs) {
                charproc_mode = 1;
                pending_charprocs = 0;
            } else if ((value.length == 3u && memcmp(value.bytes, "end", 3u) == 0) ||
                       (value.length == 2u && memcmp(value.bytes, ">>", 2u) == 0)) {
                charproc_mode = 0;
            } else if (value.length == 3u && memcmp(value.bytes, "def", 3u) == 0) {
                pending_charprocs = 0;
            }
        }
        if (value.kind != FE_PS_NAME || value.executable || value.length == 0u)
            continue;
        fe_type3_skip_space(bytes, length, &position);
        if (position >= length || bytes[position] != '{')
            continue;
        {
            const unsigned char *body;
            uint32_t body_length;
            uint32_t index;
            uint32_t definition_offset = position;
            if (!fe_type3_read_procedure(bytes, length, &position, &body, &body_length))
                break;
            if (value.length > sizeof(items[0].name) || count >= TYPE3_MAX_PROCEDURES)
                break;
            for (index = 0u; index < count; ++index)
                if (items[index].charproc == charproc_mode &&
                    same_name(items[index].name, items[index].name_length, value.bytes, value.length))
                    break;
            if (index == count) {
                if (count == capacity) {
                    PsProcedure *replacement;
                    uint32_t next_capacity = capacity * 2u;
                    if (next_capacity > TYPE3_MAX_PROCEDURES)
                        next_capacity = TYPE3_MAX_PROCEDURES;
                    replacement = (PsProcedure *)realloc(items, (size_t)next_capacity * sizeof(*items));
                    if (replacement == 0) {
                        free(items);
                        return 0;
                    }
                    items = replacement;
                    capacity = next_capacity;
                }
                index = count++;
            }
            memcpy(items[index].name, value.bytes, value.length);
            items[index].name_length = value.length;
            items[index].bytes = body;
            items[index].length = body_length;
            items[index].definition_offset = definition_offset;
            items[index].charproc = charproc_mode;
            fe_type3_skip_space(bytes, length, &position);
            if (length - position >= 4u && memcmp(bytes + position, "bind", 4u) == 0)
                position += 4u;
            fe_type3_skip_space(bytes, length, &position);
            if (length - position >= 3u && memcmp(bytes + position, "def", 3u) == 0)
                position += 3u;
        }
    }
    *out_procedures = items;
    *out_count = count;
    return 1;
}
