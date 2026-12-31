#include "fontengine/reader/BdfFontReaderInternal.h"
#include "fontengine/reader/BdfCjk.h"
#include "fontengine/reader/BdfKoi8.h"
#include "fontengine/core/FontEnginePfmCodepage.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

int fe_bdf_has_trailing_data(const unsigned char *bytes, uint32_t length, uint32_t offset)
{
    for (; offset < length; ++offset) {
        if (bytes[offset] != ' ' && bytes[offset] != '\t' && bytes[offset] != '\r' && bytes[offset] != '\n')
            return 1;
    }
    return 0;
}

int fe_bdf_next_line(const unsigned char *bytes, uint32_t length, uint32_t offset, BdfLine *line)
{
    uint32_t end;

    if (offset >= length)
        return 0;
    end = offset;
    while (end < length && bytes[end] != '\n')
        ++end;
    if (end - offset > BDF_MAX_LINE)
        return -1;
    line->data = bytes + offset;
    line->length = end - offset;
    if (line->length != 0u && line->data[line->length - 1u] == '\r')
        --line->length;
    line->next_offset = end < length ? end + 1u : end;
    return 1;
}

int fe_bdf_token(const BdfLine *line, uint32_t *position, const unsigned char **start, uint32_t *length)
{
    uint32_t p = *position;

    while (p < line->length && (line->data[p] == ' ' || line->data[p] == '\t'))
        ++p;
    if (p == line->length) {
        *position = p;
        return 0;
    }
    *start = line->data + p;
    while (p < line->length && line->data[p] != ' ' && line->data[p] != '\t')
        ++p;
    *length = (uint32_t)(line->data + p - *start);
    *position = p;
    return 1;
}

int fe_bdf_token_equal(const unsigned char *value, uint32_t length, const char *literal)
{
    size_t expected = strlen(literal);
    return length == expected && memcmp(value, literal, expected) == 0;
}

int fe_bdf_parse_integer(const unsigned char *value, uint32_t length, int32_t *out_value)
{
    uint32_t index = 0u;
    uint32_t magnitude = 0u;
    uint32_t limit;
    int negative = 0;

    if (length == 0u || out_value == 0)
        return 0;
    if (value[index] == '-' || value[index] == '+') {
        negative = value[index] == '-';
        if (++index == length)
            return 0;
    }
    limit = negative ? 0x80000000u : 0x7fffffffu;
    for (; index < length; ++index) {
        uint32_t digit;
        if (value[index] < '0' || value[index] > '9')
            return 0;
        digit = (uint32_t)(value[index] - '0');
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

int fe_bdf_read_size(const BdfLine *line, uint32_t position, int greymap, uint32_t *bits_per_pixel)
{
    const unsigned char *token;
    uint32_t length, count = 0u;
    int32_t values[4];
    while (fe_bdf_token(line, &position, &token, &length)) {
        if (count == 4u || !fe_bdf_parse_integer(token, length, &values[count]))
            return 0;
        ++count;
    }
    if ((count != 3u && !(greymap && count == 4u)) ||
        values[0] <= 0 || values[1] <= 0 || values[2] <= 0)
        return 0;
    *bits_per_pixel = count == 4u ? (uint32_t)values[3] : 1u;
    return *bits_per_pixel == 1u || *bits_per_pixel == 2u ||
           *bits_per_pixel == 4u || *bits_per_pixel == 8u;
}

int fe_bdf_read_values(const BdfLine *line, uint32_t position, int32_t *values, uint32_t count)
{
    uint32_t index;
    const unsigned char *start;
    uint32_t length;

    for (index = 0u; index < count; ++index) {
        if (!fe_bdf_token(line, &position, &start, &length) ||
            !fe_bdf_parse_integer(start, length, &values[index]))
            return 0;
    }
    return !fe_bdf_token(line, &position, &start, &length);
}

static int fe_bdf_parse_number(const unsigned char *value, uint32_t length, double *out_value)
{
    uint32_t index = 0u, fractional_digits = 0u;
    double result = 0.0, scale = 1.0;
    int negative = 0, after_decimal = 0, digits = 0;

    if (!value || !out_value || !length)
        return 0;
    if (value[index] == '+' || value[index] == '-') {
        negative = value[index] == '-';
        if (++index == length)
            return 0;
    }
    for (; index < length; ++index) {
        const unsigned char c = value[index];
        if (c == '.' && !after_decimal) {
            after_decimal = 1;
            continue;
        }
        if (c < '0' || c > '9')
            return 0;
        if (result > (DBL_MAX - (double)(c - '0')) / 10.0)
            return 0;
        result = result * 10.0 + (double)(c - '0');
        if (after_decimal)
            ++fractional_digits;
        digits = 1;
    }
    if (!digits)
        return 0;
    while (fractional_digits > 0u) {
        if (scale > DBL_MAX / 10.0)
            return 0;
        scale *= 10.0;
        --fractional_digits;
    }
    result /= scale;
    *out_value = negative ? -result : result;
    return 1;
}

int fe_bdf_read_number_values(const BdfLine *line, uint32_t position, double *values, uint32_t count)
{
    uint32_t index;
    const unsigned char *start;
    uint32_t length;

    for (index = 0u; index < count; ++index) {
        if (!fe_bdf_token(line, &position, &start, &length) ||
            !fe_bdf_parse_number(start, length, &values[index]))
            return 0;
    }
    return !fe_bdf_token(line, &position, &start, &length);
}

int fe_bdf_valid_scalar(int32_t value)
{
    return value >= 0 && value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff);
}

int fe_bdf_read_attributes(const BdfLine *line, uint32_t position, uint32_t *attributes)
{
    const unsigned char *value, *extra;
    uint32_t length, extra_length, index, result = 0u;
    if (!fe_bdf_token(line, &position, &value, &length) || length != 4u ||
        fe_bdf_token(line, &position, &extra, &extra_length))
        return 0;
    for (index = 0u; index < length; ++index) {
        unsigned char c = value[index];
        uint32_t digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10u;
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10u;
        else return 0;
        result = (result << 4) | digit;
    }
    *attributes = result;
    return 1;
}

int fe_bdf_valid_hex_row(const unsigned char *bytes, uint32_t length)
{
    uint32_t index;
    for (index = 0u; index < length; ++index) {
        if (!((bytes[index] >= '0' && bytes[index] <= '9') || (bytes[index] >= 'A' && bytes[index] <= 'F') ||
              (bytes[index] >= 'a' && bytes[index] <= 'f')))
            return 0;
    }
    return 1;
}

int fe_bdf_compare_glyphs(const void *left, const void *right)
{
    const BdfGlyph *a = (const BdfGlyph *)left;
    const BdfGlyph *b = (const BdfGlyph *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    if (a->ordinal < b->ordinal)
        return -1;
    if (a->ordinal > b->ordinal)
        return 1;
    return 0;
}

void fe_bdf_release_view(FontEngineBdfView *view)
{
    if (view != 0) {
        free(view->row_offsets);
        free(view->glyph_indices);
        free(view->glyphs);
        free(view);
    }
}

int fe_bdf_valid_property(const BdfLine *line)
{
    uint32_t position = 0u;
    const unsigned char *name, *value;
    uint32_t name_length, value_length;

    if (!fe_bdf_token(line, &position, &name, &name_length) || name_length == 0u)
        return 0;
    while (position < line->length && (line->data[position] == ' ' || line->data[position] == '\t'))
        ++position;
    value = line->data + position;
    value_length = line->length - position;
    if (value_length == 0u)
        return 0;
    if (value[0] == '"') {
        uint32_t index = 1u, decoded_length = 0u;
        int closed = 0;

        while (index < value_length) {
            if (value[index] == '"') {
                if (index + 1u < value_length && value[index + 1u] == '"') {
                    ++decoded_length;
                    index += 2u;
                } else {
                    closed = 1;
                    ++index;
                    break;
                }
            } else {
                ++decoded_length;
                ++index;
            }
        }
        if (!closed || decoded_length > 65535u)
            return 0;
        while (index < value_length && (value[index] == ' ' || value[index] == '\t'))
            ++index;
        return index == value_length;
    }
    {
        int32_t integer;
        uint32_t end = 0u;
        while (end < value_length && value[end] != ' ' && value[end] != '\t')
            ++end;
        if (!fe_bdf_parse_integer(value, end, &integer))
            return 0;
        while (end < value_length && (value[end] == ' ' || value[end] == '\t'))
            ++end;
        return end == value_length;
    }
}

int fe_bdf_read_integer_property(const BdfLine *line, const char *name, int32_t *value)
{
    const unsigned char *property_name;
    uint32_t position = 0u, property_name_length;

    if (!fe_bdf_token(line, &position, &property_name, &property_name_length) ||
        !fe_bdf_token_equal(property_name, property_name_length, name))
        return 0;
    return fe_bdf_read_values(line, position, value, 1u) ? 1 : -1;
}

int fe_bdf_mark_unique_field(uint32_t *fields, uint32_t field)
{
    if (fields == 0 || field == 0u || (field & (field - 1u)) != 0u || (*fields & field) != 0u)
        return 0;
    *fields |= field;
    return 1;
}

uint32_t fe_bdf_codepage_unicode(uint32_t code_page, int32_t code)
{
    if (code < 0)
        return BDF_UNMAPPED;
    if (fe_bdf_is_cjk(code_page))
        return fe_bdf_cjk_unicode(code_page, (uint32_t)code);
    if (code_page == FE_BDF_KOI8_R || code_page == FE_BDF_KOI8_U)
        return fe_bdf_koi8_unicode(code_page, (uint32_t)code);
    if (code_page > 0x10000u && code_page <= 0x10010u)
        return fe_bdf_iso8859_unicode(code_page - 0x10000u, (uint32_t)code);
    return font_engine_windows_codepage(code_page, (uint32_t)code);
}

int fe_bdf_decode_encoding(uint32_t code_page, int32_t *codepoint)
{
    uint32_t mapped;
    if (*codepoint < 0 || !code_page) return 1;
    if (*codepoint > (fe_bdf_is_cjk(code_page) ? 65535 : 255)) return 0;
    mapped = fe_bdf_codepage_unicode(code_page, *codepoint);
    *codepoint = mapped == BDF_UNMAPPED ? -1 : (int32_t)mapped;
    return 1;
}
