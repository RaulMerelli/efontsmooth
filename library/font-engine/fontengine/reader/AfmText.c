#include "fontengine/reader/AfmText.h"

void fe_afm_trim_span(const unsigned char *bytes, uint32_t *start, uint32_t *length)
{
    while (*length != 0u && (bytes[*start] == ' ' || bytes[*start] == '\t')) {
        ++*start;
        --*length;
    }
    while (*length != 0u && (bytes[*start + *length - 1u] == ' ' || bytes[*start + *length - 1u] == '\t'))
        --*length;
}

int fe_afm_parse_number(const unsigned char *bytes, uint32_t length, double *out_value)
{
    uint32_t index = 0u, start = 0u;
    int sign = 1, exponent_sign = 1, exponent = 0, saw_digit = 0;
    long double value = 0.0L, scale = 1.0L;
    if (bytes == 0 || length == 0u || out_value == 0)
        return 0;
    fe_afm_trim_span(bytes, &start, &length);
    bytes += start;
    if (length == 0u)
        return 0;
    if (bytes[index] == '+' || bytes[index] == '-') {
        if (bytes[index++] == '-')
            sign = -1;
    }
    while (index < length && bytes[index] >= '0' && bytes[index] <= '9') {
        saw_digit = 1;
        value = value * 10.0L + (bytes[index++] - '0');
        if (value > 1000000000.0L)
            return 0;
    }
    if (index < length && bytes[index] == '.') {
        ++index;
        while (index < length && bytes[index] >= '0' && bytes[index] <= '9') {
            saw_digit = 1;
            value = value * 10.0L + (bytes[index++] - '0');
            scale *= 10.0L;
            if (scale > 1000000000000000000.0L)
                return 0;
        }
    }
    if (!saw_digit)
        return 0;
    if (index < length && (bytes[index] == 'e' || bytes[index] == 'E')) {
        ++index;
        if (index < length && (bytes[index] == '+' || bytes[index] == '-')) {
            if (bytes[index++] == '-')
                exponent_sign = -1;
        }
        if (index == length || bytes[index] < '0' || bytes[index] > '9')
            return 0;
        while (index < length && bytes[index] >= '0' && bytes[index] <= '9') {
            exponent = exponent * 10 + (bytes[index++] - '0');
            if (exponent > 9)
                return 0;
        }
    }
    if (index != length)
        return 0;
    while (exponent-- > 0) {
        if (exponent_sign < 0)
            value /= 10.0L;
        else
            value *= 10.0L;
    }
    *out_value = (double)(sign * value / scale);
    return *out_value == *out_value && *out_value >= -1000000000.0 && *out_value <= 1000000000.0;
}

int fe_afm_parse_integer(const unsigned char *bytes, uint32_t length, int32_t minimum, uint32_t maximum,
                          int32_t *out_value)
{
    uint32_t index = 0u, value = 0u, start = 0u;
    int sign = 1;
    if (bytes == 0 || length == 0u || out_value == 0)
        return 0;
    fe_afm_trim_span(bytes, &start, &length);
    bytes += start;
    if (length == 0u)
        return 0;
    if (bytes[index] == '+' || bytes[index] == '-') {
        if (bytes[index++] == '-')
            sign = -1;
    }
    if (index == length)
        return 0;
    while (index < length) {
        uint32_t digit;
        if (bytes[index] < '0' || bytes[index] > '9')
            return 0;
        digit = bytes[index++] - '0';
        if (value > (maximum + (sign < 0 ? 1u : 0u) - digit) / 10u)
            return 0;
        value = value * 10u + digit;
    }
    if ((sign < 0 && value > (uint32_t)(-(int64_t)minimum)) || (sign > 0 && value > maximum))
        return 0;
    *out_value = sign < 0 ? -(int32_t)value : (int32_t)value;
    return 1;
}

int fe_afm_parse_hex_code(const unsigned char *bytes, uint32_t length, int32_t *out_value)
{
    uint32_t index = 0u, value = 0u, start = 0u;
    if (bytes == 0 || out_value == 0)
        return 0;
    fe_afm_trim_span(bytes, &start, &length);
    bytes += start;
    if (length >= 2u && bytes[0] == '<' && bytes[length - 1u] == '>') {
        ++index;
        --length;
    }
    if (index == length)
        return 0;
    for (; index < length; ++index) {
        uint32_t digit;
        if (bytes[index] >= '0' && bytes[index] <= '9')
            digit = bytes[index] - '0';
        else if (bytes[index] >= 'a' && bytes[index] <= 'f')
            digit = bytes[index] - 'a' + 10u;
        else if (bytes[index] >= 'A' && bytes[index] <= 'F')
            digit = bytes[index] - 'A' + 10u;
        else
            return 0;
        if (value > (0x10ffffu - digit) / 16u)
            return 0;
        value = value * 16u + digit;
    }
    *out_value = (int32_t)value;
    return 1;
}
