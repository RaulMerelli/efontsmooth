#include "fontengine/reader/ShpFontInternal.h"

#include <stdlib.h>
#include <string.h>

#define SHP_TEXT_MAX_BYTES (16u * 1024u * 1024u)
#define SHP_MAX_TOTAL_BYTES (4u * 1024u * 1024u)

typedef struct ShpTextState {
    FontEngineShpView *view;
    ShpGlyph current;
    unsigned char seen[8192];
    uint16_t *references;
    uint32_t reference_count;
    uint32_t reference_capacity;
    uint32_t declared_bytes;
    uint32_t encoded_bytes;
    uint32_t instruction_capacity;
    uint32_t total_bytes;
    uint32_t parsed_glyph_count;
    int active;
    int current_is_header;
    int has_header;
    int bigfont_operands;
    int bigfont_transform_fields;
    int unicode_operands;
    int unicode_list_mode;
    int unicode_list_state;
    int unicode_list_dx;
    int expect_unicode_subshape;
} ShpTextState;

static int parse_number(const unsigned char *token, uint32_t length, int *value)
{
    uint32_t index, base = 10u;
    int negative = 0;
    int result = 0;
    if (token == 0 || value == 0 || length == 0u) return 0;
    index = 0u;
    if (token[index] == '-') { negative = 1; ++index; }
    if (length - index == 3u && token[index] == '0') { base = 16u; ++index; }
    if (index >= length) return 0;
    for (; index < length; ++index) {
        unsigned digit;
        if (token[index] >= '0' && token[index] <= '9') digit = token[index] - '0';
        else if (base == 16u && token[index] >= 'A' && token[index] <= 'F') digit = token[index] - 'A' + 10u;
        else if (base == 16u && token[index] >= 'a' && token[index] <= 'f') digit = token[index] - 'a' + 10u;
        else return 0;
        if (digit >= base || result > 1000000) return 0;
        result = result * (int)base + (int)digit;
    }
    if (negative) result = -result;
    if (result < -128 || result > 255) return 0;
    *value = result;
    return 1;
}

static int parse_unicode_number(const unsigned char *token, uint32_t length, int *value)
{
    uint32_t index, result = 0u;
    if (token == 0 || value == 0 || length == 0u || length > 5u) return 0;
    for (index = 0u; index < length; ++index) {
        unsigned digit;
        if (token[index] >= '0' && token[index] <= '9') digit = token[index] - '0';
        else if (token[index] >= 'A' && token[index] <= 'F') digit = token[index] - 'A' + 10u;
        else if (token[index] >= 'a' && token[index] <= 'f') digit = token[index] - 'a' + 10u;
        else return 0;
        result = result * 16u + digit;
    }
    if (result > 0xffffu) return 0;
    *value = (int)result;
    return 1;
}

static int parse_bigfont_number(const unsigned char *token, uint32_t length, int *value)
{
    return parse_unicode_number(token, length, value);
}

static int parse_decimal_limit(const unsigned char *token, uint32_t length, uint32_t limit,
                               uint32_t *value);

static int parse_shape_number(const unsigned char *token, uint32_t length, int *value)
{
    uint32_t number;
    if (length == 3u && token[0] == '0')
        return parse_number(token, length, value);
    if (!parse_decimal_limit(token, length, 65535u, &number))
        return 0;
    *value = (int)number;
    return 1;
}

static int parse_decimal_limit(const unsigned char *token, uint32_t length, uint32_t limit,
                               uint32_t *value)
{
    uint32_t index, result = 0u;
    if (token == 0 || value == 0 || length == 0u) return 0;
    for (index = 0u; index < length; ++index) {
        uint32_t digit;
        if (token[index] < '0' || token[index] > '9') return 0;
        digit = token[index] - '0';
        if (result > (limit - digit) / 10u) return 0;
        result = result * 10u + digit;
    }
    *value = result;
    return 1;
}

static int equals_ascii_ci(const unsigned char *bytes, uint32_t length, const char *text)
{
    uint32_t index;
    if (strlen(text) != length) return 0;
    for (index = 0u; index < length; ++index) {
        unsigned char left = bytes[index], right = (unsigned char)text[index];
        if (left >= 'a' && left <= 'z') left = (unsigned char)(left - 'a' + 'A');
        if (right >= 'a' && right <= 'z') right = (unsigned char)(right - 'a' + 'A');
        if (left != right) return 0;
    }
    return 1;
}

static void free_current(ShpTextState *state)
{
    free(state->current.instructions);
    memset(&state->current, 0, sizeof(state->current));
}

static int finish_shape(ShpTextState *state)
{
    if (!state->active) return 1;
    if (state->encoded_bytes != state->declared_bytes ||
        state->total_bytes > SHP_MAX_TOTAL_BYTES - state->encoded_bytes)
        return 0;
    state->total_bytes += state->encoded_bytes;
    if (state->current_is_header) {
        uint32_t expected = (state->view->flags & 2u) != 0u ? 6u :
                            (state->view->flags & 4u) != 0u ? 5u : 4u;
        uint16_t *items = state->current.instructions;
        if (state->has_header || state->current.instruction_count != expected ||
            items[expected - 1u] != 0u) return 0;
        if (items[0] > 127u || items[1] > 127u || items[2] > 255u ||
            ((state->view->flags & 2u) != 0u && (items[3] > 2u || items[4] > 3u))) return 0;
        state->view->above = (uint8_t)items[0];
        state->view->below = (uint8_t)items[1];
        state->view->modes = (uint8_t)items[2];
        if (state->view->above == 0u || state->view->above > 127u ||
            state->view->below > 127u || (state->view->modes != 0u && state->view->modes != 2u))
            return 0;
        if ((state->view->flags & 2u) != 0u) {
            state->view->encoding = (uint8_t)items[3];
            state->view->embedding_type = (uint8_t)items[4];
        }
        if (state->current.name_length > sizeof(state->view->name)) return 0;
        memcpy(state->view->name, state->current.name, state->current.name_length);
        state->view->name_length = state->current.name_length;
        state->has_header = 1;
    } else {
        uint16_t code = state->current.code;
        if (state->seen[code >> 3] & (unsigned char)(1u << (code & 7u))) return 0;
        state->seen[code >> 3] |= (unsigned char)(1u << (code & 7u));
        if (!fe_shp_validate_glyph(state->current.instructions,
                state->current.instruction_count, (state->view->flags & 4u) != 0u,
                &state->references, &state->reference_count, &state->reference_capacity) ||
            !fe_shp_append_glyph(state->view, &state->current)) return 0;
        ++state->parsed_glyph_count;
        state->current.instructions = 0;
    }
    free_current(state);
    state->active = 0;
    return 1;
}

static uint32_t trim_left(const unsigned char *bytes, uint32_t start, uint32_t end)
{
    while (start < end && (bytes[start] == ' ' || bytes[start] == '\t' || bytes[start] == '\r')) ++start;
    return start;
}

static uint32_t trim_right(const unsigned char *bytes, uint32_t start, uint32_t end)
{
    while (end > start && (bytes[end - 1u] == ' ' || bytes[end - 1u] == '\t' || bytes[end - 1u] == '\r')) --end;
    return end;
}

static uint32_t next_field(const unsigned char *bytes, uint32_t end, uint32_t *position,
                           unsigned char *token, uint32_t capacity, int delimit_commas)
{
    uint32_t start, length;
    while (*position < end && (bytes[*position] == ' ' || bytes[*position] == '\t' ||
           bytes[*position] == '(' || bytes[*position] == ')' ||
           (delimit_commas && bytes[*position] == ','))) ++*position;
    start = *position;
    while (*position < end && bytes[*position] != ' ' && bytes[*position] != '\t' &&
           bytes[*position] != '\r' && bytes[*position] != '(' && bytes[*position] != ')' &&
           (!delimit_commas || bytes[*position] != ',')) ++*position;
    length = *position - start;
    if (length >= capacity) return 0u;
    memcpy(token, bytes + start, length);
    token[length] = 0u;
    return length;
}

static int parse_bigfont_header(ShpTextState *state, const unsigned char *line,
                                uint32_t start, uint32_t end)
{
    unsigned char token[256];
    uint32_t position = start, count, range_count, index, parsed_count;
    int previous_end = -1;
    count = next_field(line, end, &position, token, sizeof(token), 1);
    if (count == 0u || !parse_decimal_limit(token, count, 65536u, &parsed_count) || parsed_count < 1u)
        return 0;
    count = next_field(line, end, &position, token, sizeof(token), 1);
    if (count == 0u || !parse_decimal_limit(token, count, 16u, &range_count)) return 0;
    for (index = 0u; index < range_count; ++index) {
        int first, last;
        count = next_field(line, end, &position, token, sizeof(token), 1);
        if (count == 0u || !parse_number(token, count, &first)) return 0;
        count = next_field(line, end, &position, token, sizeof(token), 1);
        if (count == 0u || !parse_number(token, count, &last) || first > last || first <= previous_end)
            return 0;
        previous_end = last;
    }
    return next_field(line, end, &position, token, sizeof(token), 1) == 0u;
}

static int parse_definition_header(ShpTextState *state, const unsigned char *line,
                                   uint32_t start, uint32_t end)
{
    unsigned char code_text[256], byte_text[32], name[256];
    uint32_t position = start, code_len, byte_len, name_end, name_start, parsed_bytes;
    int shape_code;
    int unicode_header;
    code_len = next_field(line, end, &position, code_text, sizeof(code_text), 1);
    byte_len = next_field(line, end, &position, byte_text, sizeof(byte_text), 1);
    if (code_len == 0u || byte_len == 0u ||
        !parse_decimal_limit(byte_text, byte_len, 16384u, &parsed_bytes) || parsed_bytes == 0u) return 0;
    unicode_header = equals_ascii_ci(code_text, code_len, "UNIFONT");
    if (unicode_header) {
        if (state->has_header || state->parsed_glyph_count != 0u || (state->view->flags & 4u) != 0u)
            return 0;
        state->view->flags |= 2u;
        shape_code = 0;
    } else {
        int ok;
        if ((state->view->flags & 2u) != 0u) {
            ok = state->view->encoding == 1u
                ? parse_bigfont_number(code_text, code_len, &shape_code)
                : parse_unicode_number(code_text, code_len, &shape_code);
        } else if ((state->view->flags & 4u) != 0u) {
            ok = parse_bigfont_number(code_text, code_len, &shape_code);
        } else {
            ok = parse_shape_number(code_text, code_len, &shape_code);
        }
        if (!ok || shape_code < 0 || shape_code > 65535) return 0;
    }
    name_start = position;
    while (name_start < end && line[name_start] != ',') ++name_start;
    if (name_start < end) ++name_start;
    name_start = trim_left(line, name_start, end);
    name_end = name_start;
    while (name_end < end && line[name_end] != ',') ++name_end;
    name_end = trim_right(line, name_start, name_end);
    if (name_end - name_start >= sizeof(name)) return 0;
    memset(&state->current, 0, sizeof(state->current));
    state->current.code = (uint16_t)shape_code;
    state->current.name_length = name_end - name_start;
    if (state->current.name_length != 0u)
        memcpy(state->current.name, line + name_start, state->current.name_length);
    state->declared_bytes = parsed_bytes;
    state->encoded_bytes = 0u;
    state->instruction_capacity = 0u;
    state->current_is_header = unicode_header ||
        ((state->view->flags & 2u) == 0u && shape_code == 0);
    state->expect_unicode_subshape = 0;
    state->unicode_operands = 0;
    state->unicode_list_mode = 0;
    state->unicode_list_state = 0;
    state->bigfont_operands = 0;
    state->bigfont_transform_fields = 0;
    state->active = 1;
    return 1;
}

static int parse_instruction_line(ShpTextState *state, const unsigned char *line,
                                  uint32_t start, uint32_t end)
{
    unsigned char token[256];
    uint32_t position = start, length;
    while ((length = next_field(line, end, &position, token, sizeof(token), 1)) != 0u) {
        uint16_t *replacement;
        uint32_t capacity;
        int value, two_bytes, subshape_operand, valid;
        if (state->current.instruction_count >= 16384u) return 0;
        subshape_operand = (state->view->flags & 2u) != 0u && state->expect_unicode_subshape;
        two_bytes = subshape_operand;
        if ((state->view->flags & 4u) != 0u)
            two_bytes = state->bigfont_operands == 2 ||
                        (state->bigfont_operands == 1 && !(length == 1u && token[0] == '0'));
        valid = two_bytes ? ((state->view->flags & 4u) != 0u || state->view->encoding == 1u
                                ? parse_bigfont_number(token, length, &value)
                                : parse_unicode_number(token, length, &value))
                          : parse_number(token, length, &value);
        if (!valid || state->encoded_bytes > state->declared_bytes ||
            (two_bytes ? 2u : 1u) > state->declared_bytes - state->encoded_bytes) return 0;
        if (state->current.instruction_count == state->instruction_capacity) {
            capacity = state->instruction_capacity == 0u ? 32u : state->instruction_capacity * 2u;
            if (capacity > 16384u) capacity = 16384u;
            replacement = (uint16_t *)realloc(state->current.instructions,
                (size_t)capacity * sizeof(*replacement));
            if (replacement == 0) return 0;
            state->current.instructions = replacement;
            state->instruction_capacity = capacity;
        }
        state->current.instructions[state->current.instruction_count++] = (uint16_t)value;
        state->encoded_bytes += two_bytes ? 2u : 1u;
        if ((state->view->flags & 2u) != 0u && (state->view->flags & 4u) == 0u) {
            if (subshape_operand) state->expect_unicode_subshape = 0;
            else if (state->unicode_operands > 0) --state->unicode_operands;
            else if (state->unicode_list_mode != 0) {
                if (state->unicode_list_mode == 13 && state->unicode_list_state == 2)
                    state->unicode_list_state = 0;
                else if (state->unicode_list_state == 0) {
                    state->unicode_list_dx = value;
                    state->unicode_list_state = 1;
                } else {
                    if (state->unicode_list_dx == 0 && value == 0) {
                        state->unicode_list_mode = 0;
                        state->unicode_list_state = 0;
                    } else if (state->unicode_list_mode == 13) state->unicode_list_state = 2;
                    else state->unicode_list_state = 0;
                }
            } else if (value == 7) state->expect_unicode_subshape = 1;
            else if (value == 3 || value == 4) state->unicode_operands = 1;
            else if (value == 8 || value == 10) state->unicode_operands = 2;
            else if (value == 11) state->unicode_operands = 5;
            else if (value == 12) state->unicode_operands = 3;
            else if (value == 9 || value == 13) {
                state->unicode_list_mode = value;
                state->unicode_list_state = 0;
            }
        }
        if ((state->view->flags & 4u) != 0u) {
            if (state->bigfont_operands == 1) state->bigfont_operands = value == 0 ? 2 : 0;
            else if (state->bigfont_operands == 2) {
                state->bigfont_operands = 3;
                state->bigfont_transform_fields = 0;
            } else if (state->bigfont_operands == 3) {
                if (++state->bigfont_transform_fields == 4) state->bigfont_operands = 0;
            } else if (value == 7) state->bigfont_operands = 1;
        }
    }
    return 1;
}

int fe_shp_parse_text(const unsigned char *bytes, uint32_t byte_count,
                       FontEngineShpView *view)
{
    ShpTextState state;
    uint32_t line_start = 0u, index;
    int success = 0;
    if (bytes == 0 || view == 0 || byte_count == 0u || byte_count > SHP_TEXT_MAX_BYTES)
        return 0;
    memset(&state, 0, sizeof(state));
    state.view = view;
    while (line_start < byte_count) {
        uint32_t line_end = line_start;
        uint32_t start, end, comment;
        while (line_end < byte_count && bytes[line_end] != '\n') ++line_end;
        start = trim_left(bytes, line_start, line_end);
        end = trim_right(bytes, start, line_end);
        comment = start;
        while (comment < end && bytes[comment] != ';') ++comment;
        end = trim_right(bytes, start, comment);
        if (start < end) {
            if (bytes[start] == '*') {
                if (!finish_shape(&state)) goto done;
                if (end - start >= 8u && equals_ascii_ci(bytes + start + 1u, 7u, "BIGFONT")) {
                    if ((view->flags & 6u) != 0u || state.has_header || state.parsed_glyph_count != 0u ||
                        !parse_bigfont_header(&state, bytes, start + 8u, end)) goto done;
                    view->flags |= 4u;
                } else if (!parse_definition_header(&state, bytes, start + 1u, end)) goto done;
            } else {
                if (!state.active || !parse_instruction_line(&state, bytes, start, end)) goto done;
            }
        }
        line_start = line_end + 1u;
    }
    if (!finish_shape(&state) || !state.has_header || view->glyph_count == 0u) goto done;
    for (index = 0u; index < state.reference_count; ++index) {
        uint16_t code = state.references[index];
        if ((state.seen[code >> 3] & (unsigned char)(1u << (code & 7u))) == 0u) goto done;
    }
    success = 1;
done:
    free_current(&state);
    free(state.references);
    return success;
}
