#include "fontengine/reader/SvgFontXml.h"

#include <stdlib.h>

static int read_utf8(const unsigned char *bytes, uint32_t length, uint32_t *position, uint32_t *codepoint)
{
    unsigned char first;
    uint32_t count, value, minimum, index;
    if (*position >= length)
        return 0;
    first = bytes[(*position)++];
    if (first < 0x80u) {
        value = first;
        count = 0u;
        minimum = 0u;
    } else if (first >= 0xc2u && first <= 0xdfu) {
        value = first & 0x1fu;
        count = 1u;
        minimum = 0x80u;
    } else if (first >= 0xe0u && first <= 0xefu) {
        value = first & 0x0fu;
        count = 2u;
        minimum = 0x800u;
    } else if (first >= 0xf0u && first <= 0xf4u) {
        value = first & 0x07u;
        count = 3u;
        minimum = 0x10000u;
    } else
        return 0;
    if (count > length - *position)
        return 0;
    for (index = 0u; index < count; ++index) {
        unsigned char next = bytes[(*position)++];
        if ((next & 0xc0u) != 0x80u)
            return 0;
        value = (value << 6) | (next & 0x3fu);
    }
    if ((count != 0u && value < minimum) || value > 0x10ffffu || (value >= 0xd800u && value <= 0xdfffu))
        return 0;
    *codepoint = value;
    return 1;
}

static int append_utf8(unsigned char *output, uint32_t *length, uint32_t codepoint)
{
    if (codepoint == 0u || codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
        return 0;
    if (codepoint < 0x80u) {
        output[(*length)++] = (unsigned char)codepoint;
    } else if (codepoint < 0x800u) {
        output[(*length)++] = (unsigned char)(0xc0u | (codepoint >> 6));
        output[(*length)++] = (unsigned char)(0x80u | (codepoint & 0x3fu));
    } else if (codepoint < 0x10000u) {
        output[(*length)++] = (unsigned char)(0xe0u | (codepoint >> 12));
        output[(*length)++] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
        output[(*length)++] = (unsigned char)(0x80u | (codepoint & 0x3fu));
    } else {
        output[(*length)++] = (unsigned char)(0xf0u | (codepoint >> 18));
        output[(*length)++] = (unsigned char)(0x80u | ((codepoint >> 12) & 0x3fu));
        output[(*length)++] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
        output[(*length)++] = (unsigned char)(0x80u | (codepoint & 0x3fu));
    }
    return 1;
}

static int xml_character(uint32_t value)
{
    return value == 0x9u || value == 0xau || value == 0xdu || (value >= 0x20u && value <= 0xd7ffu) ||
           (value >= 0xe000u && value <= 0xfffdu) || (value >= 0x10000u && value <= 0x10ffffu);
}

static int entity_value(const unsigned char *bytes, uint32_t length, uint32_t *value)
{
    uint32_t index, base = 10u, number = 0u, start = 0u;
    if (length == 3u && memcmp(bytes, "amp", 3u) == 0) {
        *value = '&';
        return 1;
    }
    if (length == 2u && memcmp(bytes, "lt", 2u) == 0) {
        *value = '<';
        return 1;
    }
    if (length == 2u && memcmp(bytes, "gt", 2u) == 0) {
        *value = '>';
        return 1;
    }
    if (length == 4u && memcmp(bytes, "quot", 4u) == 0) {
        *value = '"';
        return 1;
    }
    if (length == 4u && memcmp(bytes, "apos", 4u) == 0) {
        *value = '\'';
        return 1;
    }
    if (length < 2u || bytes[0] != '#')
        return 0;
    start = 1u;
    if (start < length && bytes[start] == 'x') {
        base = 16u;
        ++start;
    }
    if (start == length)
        return 0;
    for (index = start; index < length; ++index) {
        uint32_t digit;
        unsigned char ch = bytes[index];
        if (ch >= '0' && ch <= '9')
            digit = ch - '0';
        else if (base == 16u && ch >= 'a' && ch <= 'f')
            digit = ch - 'a' + 10u;
        else if (base == 16u && ch >= 'A' && ch <= 'F')
            digit = ch - 'A' + 10u;
        else
            return 0;
        if (digit >= base || number > (0x10ffffu - digit) / base)
            return 0;
        number = number * base + digit;
    }
    if (!xml_character(number))
        return 0;
    *value = number;
    return 1;
}

unsigned char *fe_svg_xml_decode(const unsigned char *bytes, uint32_t length, uint32_t *out_length)
{
    unsigned char *output;
    uint32_t input = 0u, used = 0u;
    if ((bytes == 0 && length != 0u) || out_length == 0 || length > FE_SVG_XML_MAX_VALUE_BYTES)
        return 0;
    output = (unsigned char *)malloc((size_t)length + 1u);
    if (output == 0)
        return 0;
    while (input < length) {
        if (bytes[input] == '&') {
            uint32_t end = input + 1u, value;
            while (end < length && bytes[end] != ';')
                ++end;
            if (end >= length || bytes[end] != ';' ||
                !entity_value(bytes + input + 1u, end - input - 1u, &value) ||
                !append_utf8(output, &used, value)) {
                free(output);
                return 0;
            }
            input = end + 1u;
        } else {
            uint32_t position = input, codepoint;
            if (!read_utf8(bytes, length, &position, &codepoint) || !xml_character(codepoint)) {
                free(output);
                return 0;
            }
            while (input < position)
                output[used++] = bytes[input++];
        }
    }
    output[used] = 0u;
    *out_length = used;
    return output;
}

int fe_xml_utf8_valid(const unsigned char *bytes, uint32_t length)
{
    uint32_t position = 0u, value;
    if (bytes == 0)
        return 0;
    while (position < length)
        if (!read_utf8(bytes, length, &position, &value) || !xml_character(value))
            return 0;
    return 1;
}
