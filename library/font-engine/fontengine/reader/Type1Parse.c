#include "fontengine/reader/Type1FontInternal.h"
#include "fontengine/reader/PostscriptGlyphName.h"
#include "fontengine/reader/Type1Matrix.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE1_PRIVATE_LIMIT (64u * 1024u * 1024u)
#define TYPE1_MAX_GLYPHS 65536u

typedef struct Type1Cursor {
    const unsigned char *bytes;
    uint32_t length;
    uint32_t position;
} Type1Cursor;

typedef struct Type1Subrs {
    unsigned char **bytes;
    uint32_t *lengths;
    uint32_t count;
} Type1Subrs;
static int is_delimiter(unsigned char value)
{
    return value == '[' || value == ']' || value == '{' || value == '}' || value == '(' || value == ')' ||
           value == '<' || value == '>' || value == '/';
}
static void skip_space(Type1Cursor *cursor)
{
    while (cursor->position < cursor->length) {
        unsigned char value = cursor->bytes[cursor->position];
        if (value == '%') {
            while (cursor->position < cursor->length && cursor->bytes[cursor->position] != '\n' &&
                   cursor->bytes[cursor->position] != '\r')
                ++cursor->position;
        } else if (value == 0u || value == 9u || value == 10u || value == 12u || value == 13u ||
                   value == 32u) {
            ++cursor->position;
        } else {
            break;
        }
    }
}
static int next_token(Type1Cursor *cursor, const unsigned char **out_bytes, uint32_t *out_length)
{
    uint32_t start;
    int name;

    skip_space(cursor);
    if (cursor->position >= cursor->length)
        return 0;
    start = cursor->position;
    name = cursor->bytes[start] == '/';
    if (name) {
        ++cursor->position;
        while (cursor->position < cursor->length) {
            unsigned char value = cursor->bytes[cursor->position];
            if (value == 0u || value == 9u || value == 10u || value == 12u || value == 13u || value == 32u ||
                is_delimiter(value))
                break;
            ++cursor->position;
        }
    } else if (is_delimiter(cursor->bytes[start]))
        ++cursor->position;
    else {
        while (cursor->position < cursor->length) {
            unsigned char value = cursor->bytes[cursor->position];
            if (value == 0u || value == 9u || value == 10u || value == 12u || value == 13u || value == 32u ||
                is_delimiter(value))
                break;
            ++cursor->position;
        }
    }
    if (cursor->position == start || (name && cursor->position == start + 1u))
        return 0;
    *out_bytes = cursor->bytes + start;
    *out_length = cursor->position - start;
    return 1;
}
static int token_is(const unsigned char *bytes, uint32_t length, const char *text)
{
    size_t text_length = strlen(text);
    return length == text_length && memcmp(bytes, text, text_length) == 0;
}
static int parse_int_token(const unsigned char *bytes, uint32_t length, int32_t *out_value)
{
    uint32_t position = 0u;
    uint32_t magnitude = 0u;
    uint32_t limit;
    int negative = 0;

    if (length == 0u || out_value == 0)
        return 0;
    if (bytes[position] == '-' || bytes[position] == '+') {
        negative = bytes[position] == '-';
        if (++position == length)
            return 0;
    }
    limit = negative ? 0x80000000u : 0x7fffffffu;
    for (; position < length; ++position) {
        uint32_t digit;
        if (bytes[position] < '0' || bytes[position] > '9')
            return 0;
        digit = (uint32_t)(bytes[position] - '0');
        if (magnitude > (limit - digit) / 10u)
            return 0;
        magnitude = magnitude * 10u + digit;
    }
    if (negative && magnitude == 0x80000000u)
        *out_value = (int32_t)(-2147483647 - 1);
    else
        *out_value = negative ? -(int32_t)magnitude : (int32_t)magnitude;
    return 1;
}
static int parse_double_token(const unsigned char *bytes, uint32_t length, double *out_value)
{
    char buffer[128];
    char *end;
    double value;

    if (length == 0u || length >= sizeof(buffer))
        return 0;
    memcpy(buffer, bytes, length);
    buffer[length] = '\0';
    value = strtod(buffer, &end);
    if (end != buffer + length || value != value || fabs(value) > 1.0e9)
        return 0;
    *out_value = value;
    return 1;
}
static int read_binary_record(Type1Cursor *cursor, unsigned char **out_bytes, uint32_t *out_length)
{
    const unsigned char *token;
    uint32_t token_length;
    int32_t length;
    uint32_t skip;
    unsigned char *copy;

    if (!next_token(cursor, &token, &token_length) || !parse_int_token(token, token_length, &length) ||
        length < 0 || (uint32_t)length > TYPE1_PRIVATE_LIMIT || !next_token(cursor, &token, &token_length) ||
        !(token_is(token, token_length, "RD") || token_is(token, token_length, "-|") ||
          token_is(token, token_length, "|-")))
        return 0;
    if (cursor->position >= cursor->length)
        return 0;
    if (cursor->bytes[cursor->position] == '\r' && cursor->position + 1u < cursor->length &&
        cursor->bytes[cursor->position + 1u] == '\n')
        skip = 2u;
    else if (cursor->bytes[cursor->position] == ' ' || cursor->bytes[cursor->position] == '\t' ||
             cursor->bytes[cursor->position] == '\r' || cursor->bytes[cursor->position] == '\n')
        skip = 1u;
    else
        return 0;
    cursor->position += skip;
    if ((uint32_t)length > cursor->length - cursor->position)
        return 0;
    copy = (unsigned char *)malloc(length == 0 ? 1u : (size_t)length);
    if (copy == 0)
        return 0;
    if (length != 0)
        memcpy(copy, cursor->bytes + cursor->position, (size_t)length);
    cursor->position += (uint32_t)length;
    *out_bytes = copy;
    *out_length = (uint32_t)length;
    return 1;
}
static int decrypt_charstring(unsigned char *bytes, uint32_t length, int32_t len_iv)
{
    uint32_t index;
    uint32_t state;

    if (len_iv < -1 || len_iv > 32 || (len_iv >= 0 && length < (uint32_t)len_iv))
        return 0;
    if (len_iv >= 0) {
        state = 4330u;
        for (index = 0u; index < length; ++index) {
            unsigned char cipher = bytes[index];
            bytes[index] = (unsigned char)(cipher ^ (state >> 8));
            state = (((uint32_t)cipher + state) * 52845u + 22719u) & 0xffffu;
        }
        memmove(bytes, bytes + len_iv, length - (uint32_t)len_iv);
        length -= (uint32_t)len_iv;
    }
    return 1;
}

static int find_token(const unsigned char *bytes, uint32_t length, const char *text, uint32_t *out_position)
{
    uint32_t index;
    uint32_t text_length = (uint32_t)strlen(text);

    for (index = 0u; index <= length && text_length <= length - index; ++index) {
        if (memcmp(bytes + index, text, text_length) == 0) {
            *out_position = index;
            return 1;
        }
    }
    return 0;
}

static int read_len_iv(const Type1Program *program, int32_t *out_len_iv)
{
    Type1Cursor cursor;
    const unsigned char *token;
    uint32_t token_length;
    cursor.bytes = program->private_text;
    cursor.length = program->private_length;
    cursor.position = 0u;
    *out_len_iv = 4;
    while (next_token(&cursor, &token, &token_length)) {
        if (token_is(token, token_length, "/lenIV")) {
            if (!next_token(&cursor, &token, &token_length) ||
                !parse_int_token(token, token_length, out_len_iv) || *out_len_iv < -1 || *out_len_iv > 32)
                return 0;
            return 1;
        }
    }
    return 1;
}

static int parse_subrs(const Type1Program *program, int32_t len_iv, Type1Subrs *out_subrs)
{
    uint32_t start, end;
    Type1Cursor cursor;
    const unsigned char *token;
    uint32_t token_length;
    int32_t count;

    memset(out_subrs, 0, sizeof(*out_subrs));
    if (!find_token(program->private_text, program->private_length, "/Subrs", &start))
        return 1;
    if (!find_token(program->private_text + start, program->private_length - start, "/CharStrings", &end))
        return 0;
    end += start;
    cursor.bytes = program->private_text;
    cursor.length = end;
    cursor.position = start + 6u;
    if (!next_token(&cursor, &token, &token_length) || !parse_int_token(token, token_length, &count) ||
        count < 0 || (uint32_t)count > TYPE1_MAX_GLYPHS)
        return 0;
    out_subrs->count = (uint32_t)count;
    if (count == 0)
        return 1;
    out_subrs->bytes = (unsigned char **)calloc((size_t)count, sizeof(*out_subrs->bytes));
    out_subrs->lengths = (uint32_t *)calloc((size_t)count, sizeof(*out_subrs->lengths));
    if (out_subrs->bytes == 0 || out_subrs->lengths == 0)
        return 0;
    cursor.position = start + 6u;
    while (cursor.position < end && next_token(&cursor, &token, &token_length)) {
        int32_t index;
        unsigned char *encrypted;
        uint32_t encrypted_length;
        if (!token_is(token, token_length, "dup"))
            continue;
        if (!next_token(&cursor, &token, &token_length))
            break;
        if (!parse_int_token(token, token_length, &index))
            return 0;
        if (index < 0 || (uint32_t)index >= out_subrs->count)
            return 0;
        if (!read_binary_record(&cursor, &encrypted, &encrypted_length))
            return 0;
        if (!decrypt_charstring(encrypted, encrypted_length, len_iv)) {
            free(encrypted);
            return 0;
        }
        out_subrs->bytes[index] = encrypted;
        out_subrs->lengths[index] = encrypted_length - (len_iv < 0 ? 0u : (uint32_t)len_iv);
    }
    return 1;
}

static void release_subrs(Type1Subrs *subrs)
{
    uint32_t index;
    for (index = 0u; index < subrs->count; ++index)
        free(subrs->bytes == 0 ? 0 : subrs->bytes[index]);
    free(subrs->bytes);
    free(subrs->lengths);
    memset(subrs, 0, sizeof(*subrs));
}

static int append_glyph(FontEngineType1View *view, const unsigned char *name, uint32_t name_length,
                        const unsigned char *encrypted, uint32_t encrypted_length, int32_t len_iv,
                        const Type1Subrs *subrs)
{
    Type1Glyph *replacement;
    Type1Glyph glyph;
    uint32_t capacity;
    unsigned char *plain;

    if (name_length < 2u || name_length - 1u >= FONT_ENGINE_READER_NAME_CAPACITY ||
        view->glyph_count >= TYPE1_MAX_GLYPHS)
        return 0;
    memset(&glyph, 0, sizeof(glyph));
    glyph.name_length = name_length - 1u;
    memcpy(glyph.name, name + 1u, glyph.name_length);
    glyph.codepoint = fe_postscript_glyph_name_codepoint(glyph.name, glyph.name_length);
    plain = (unsigned char *)malloc(encrypted_length == 0u ? 1u : encrypted_length);
    if (plain == 0)
        return 0;
    if (encrypted_length != 0u)
        memcpy(plain, encrypted, encrypted_length);
    if (!decrypt_charstring(plain, encrypted_length, len_iv) ||
        !fe_type1_interpret_charstring(plain, encrypted_length - (len_iv < 0 ? 0u : (uint32_t)len_iv),
                                        (const unsigned char **)subrs->bytes, subrs->lengths, subrs->count,
                                        &view->blend, &glyph)) {
        free(plain);
        free(glyph.commands);
        free(glyph.hint_events);
        free(glyph.counters);
        return 0;
    }
    free(plain);
    if (view->glyph_count == view->glyph_capacity) {
        capacity = view->glyph_capacity == 0u ? 32u : view->glyph_capacity * 2u;
        if (capacity > TYPE1_MAX_GLYPHS)
            capacity = TYPE1_MAX_GLYPHS;
        replacement = (Type1Glyph *)realloc(view->glyphs, (size_t)capacity * sizeof(*replacement));
        if (replacement == 0) {
            free(glyph.commands);
            free(glyph.hint_events);
            free(glyph.counters);
            return 0;
        }
        view->glyphs = replacement;
        view->glyph_capacity = capacity;
    }
    view->glyphs[view->glyph_count++] = glyph;
    return 1;
}

static int parse_charstrings(const Type1Program *program, int32_t len_iv, FontEngineType1View *view)
{
    Type1Subrs subrs;
    Type1Cursor cursor;
    const unsigned char *token;
    uint32_t token_length, start;
    int32_t declared_count;

    memset(&subrs, 0, sizeof(subrs));
    if (!find_token(program->private_text, program->private_length, "/CharStrings", &start))
        return 0;
    cursor.bytes = program->private_text;
    cursor.length = program->private_length;
    cursor.position = start + 12u;
    if (!next_token(&cursor, &token, &token_length) ||
        !parse_int_token(token, token_length, &declared_count) || declared_count < 1 ||
        (uint32_t)declared_count > TYPE1_MAX_GLYPHS) {
        release_subrs(&subrs);
        return 0;
    }
    {
        int subrs_status = parse_subrs(program, len_iv, &subrs);
        if (subrs_status != 1) {
            release_subrs(&subrs);
            return 0;
        }
    }
    while (next_token(&cursor, &token, &token_length)) {
        unsigned char *encrypted;
        uint32_t encrypted_length;
        if (token_is(token, token_length, "end"))
            break;
        if (token[0] != '/')
            continue;
        if (!read_binary_record(&cursor, &encrypted, &encrypted_length)) {
            release_subrs(&subrs);
            return 0;
        }
        if (!append_glyph(view, token, token_length, encrypted, encrypted_length, len_iv, &subrs)) {
            free(encrypted);
            release_subrs(&subrs);
            return 0;
        }
        free(encrypted);
        if (view->glyph_count > (uint32_t)declared_count) {
            release_subrs(&subrs);
            return 0;
        }
    }
    release_subrs(&subrs);
    return view->glyph_count != 0u && view->glyph_count <= (uint32_t)declared_count &&
           fe_type1_resolve_seac(view);
}

static int parse_name_and_metrics(const Type1Program *program, FontEngineType1View *view,
                                  double matrix[6])
{
    Type1Cursor cursor;
    const unsigned char *token;
    uint32_t token_length;
    int have_name = 0;
    int have_bbox = 0;
    uint32_t array_depth = 0u, procedure_depth = 0u;
    double bbox[4];
    cursor.bytes = program->clear_text;
    cursor.length = program->clear_length;
    cursor.position = 0u;
    view->units_per_em = 1000.0;
    view->ascent = 800.0;
    view->descent = -200.0;
    while (next_token(&cursor, &token, &token_length)) {
        if (token_is(token, token_length, "[")) { ++array_depth; continue; }
        if (token_is(token, token_length, "{")) { ++procedure_depth; continue; }
        if (token_is(token, token_length, "]")) { if (array_depth != 0u) --array_depth; continue; }
        if (token_is(token, token_length, "}")) { if (procedure_depth != 0u) --procedure_depth; continue; }
        if (array_depth != 0u || procedure_depth != 0u)
            continue;
        if (token_is(token, token_length, "/FontName")) {
            if (!next_token(&cursor, &token, &token_length) || token[0] != '/' || token_length < 2u ||
                token_length - 1u > sizeof(view->name))
                return 0;
            view->name_length = token_length - 1u;
            memcpy(view->name, token + 1u, view->name_length);
            have_name = 1;
        } else if (token_is(token, token_length, "/ItalicAngle")) {
            if (!next_token(&cursor, &token, &token_length) ||
                !parse_double_token(token, token_length, &view->italic_angle))
                return 0;
        } else if (token_is(token, token_length, "/PaintType")) {
            int32_t paint_type;
            if (!next_token(&cursor, &token, &token_length) ||
                !parse_int_token(token, token_length, &paint_type) || (paint_type != 0 && paint_type != 2))
                return 0;
            view->paint_type = (uint32_t)paint_type;
        } else if (token_is(token, token_length, "/StrokeWidth")) {
            if (!next_token(&cursor, &token, &token_length) ||
                !parse_double_token(token, token_length, &view->stroke_width) || view->stroke_width < 0.0)
                return 0;
        } else if (token_is(token, token_length, "/FontBBox") && !have_bbox) {
            double values[4];
            const unsigned char *closing_token;
            uint32_t closing_length;
            int brace_delimited;
            uint32_t index;
            if (!next_token(&cursor, &token, &token_length) ||
                !(token_is(token, token_length, "[") || token_is(token, token_length, "{")))
                return 0;
            brace_delimited = token_is(token, token_length, "{");
            for (index = 0u; index < 4u; ++index)
                if (!next_token(&cursor, &token, &token_length) ||
                    !parse_double_token(token, token_length, &values[index]))
                    return 0;
            if (!next_token(&cursor, &closing_token, &closing_length) ||
                !token_is(closing_token, closing_length, brace_delimited ? "}" : "]"))
                return 0;
            memcpy(bbox, values, sizeof(bbox));
            have_bbox = 1;
        } else if (token_is(token, token_length, "/FontMatrix")) {
            uint32_t index;
            if (!next_token(&cursor, &token, &token_length) || !token_is(token, token_length, "["))
                return 0;
            for (index = 0u; index < 6u; ++index)
                if (!next_token(&cursor, &token, &token_length) ||
                    !parse_double_token(token, token_length, &matrix[index]))
                    return 0;
            if (!next_token(&cursor, &token, &token_length) || !token_is(token, token_length, "]"))
                return 0;
        }
    }
    return have_name && fe_type1_matrix_metrics(view, matrix, have_bbox ? bbox : 0);
}

int fe_type1_parse_program(const Type1Program *program, FontEngineType1View *view,
                            const FontEngineVariationAxis *axes, uint32_t axis_count)
{
    int32_t len_iv;
    int blended_bbox = 0;
    double bbox[4];
    double matrix[6] = {0.001, 0, 0, 0.001, 0, 0};
    if (program == 0 || view == 0 || program->clear_text == 0 || program->private_text == 0 ||
        program->clear_length == 0u || program->private_length == 0u)
        return 0;
    if (!fe_type1_read_hints(program, view) ||
        !fe_type1_read_blend(program, axes, axis_count, &view->blend) ||
        !fe_type1_parse_name_strings(program->clear_text, program->clear_length, view) ||
        !parse_name_and_metrics(program, view, matrix) ||
        !fe_type1_blend_bbox(program, &view->blend, bbox, &blended_bbox) ||
        (blended_bbox && !fe_type1_matrix_metrics(view, matrix, bbox)))
        return 0;
    if (!read_len_iv(program, &len_iv))
        return 0;
    if (!parse_charstrings(program, len_iv, view))
        return 0;
    return fe_type1_apply_matrix(view, matrix);
}
