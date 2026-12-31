#include "fontengine/reader/SvgFontXml.h"

#include <stdlib.h>

static uint32_t read_unit(const unsigned char *bytes, int little_endian)
{
    return little_endian ? (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8)
                         : ((uint32_t)bytes[0] << 8) | (uint32_t)bytes[1];
}

static int xml_scalar(uint32_t value)
{
    return value == 9u || value == 10u || value == 13u ||
           (value >= 0x20u && value <= 0xd7ffu) ||
           (value >= 0xe000u && value <= 0xfffdu) ||
           (value >= 0x10000u && value <= 0x10ffffu);
}

static uint32_t write_utf8(unsigned char *out, uint32_t value)
{
    if (value < 0x80u) {
        out[0] = (unsigned char)value;
        return 1u;
    }
    if (value < 0x800u) {
        out[0] = (unsigned char)(0xc0u | (value >> 6));
        out[1] = (unsigned char)(0x80u | (value & 0x3fu));
        return 2u;
    }
    if (value < 0x10000u) {
        out[0] = (unsigned char)(0xe0u | (value >> 12));
        out[1] = (unsigned char)(0x80u | ((value >> 6) & 0x3fu));
        out[2] = (unsigned char)(0x80u | (value & 0x3fu));
        return 3u;
    }
    out[0] = (unsigned char)(0xf0u | (value >> 18));
    out[1] = (unsigned char)(0x80u | ((value >> 12) & 0x3fu));
    out[2] = (unsigned char)(0x80u | ((value >> 6) & 0x3fu));
    out[3] = (unsigned char)(0x80u | (value & 0x3fu));
    return 4u;
}

int fe_svg_xml_utf8(const unsigned char *bytes, uint32_t length, const unsigned char **out_bytes,
                     uint32_t *out_length, unsigned char **owned)
{
    unsigned char *result;
    uint32_t position = 0u, written = 0u;
    int little_endian = -1;
    if (bytes == 0 || out_bytes == 0 || out_length == 0 || owned == 0)
        return 0;
    *owned = 0;
    *out_bytes = bytes;
    *out_length = length;
    if (length >= 4u &&
        ((bytes[0] == 0u && bytes[1] == 0u && bytes[2] == 0xfeu && bytes[3] == 0xffu) ||
         (bytes[0] == 0xffu && bytes[1] == 0xfeu && bytes[2] == 0u && bytes[3] == 0u) ||
         (bytes[0] == 0u && bytes[1] == 0u && bytes[2] == 0u && bytes[3] == '<') ||
         (bytes[0] == '<' && bytes[1] == 0u && bytes[2] == 0u && bytes[3] == 0u)))
        return 0;
    if (length >= 2u && bytes[0] == 0xffu && bytes[1] == 0xfeu) {
        little_endian = 1;
        position = 2u;
    } else if (length >= 2u && bytes[0] == 0xfeu && bytes[1] == 0xffu) {
        little_endian = 0;
        position = 2u;
    } else if (length >= 4u && bytes[0] == '<' && bytes[1] == 0u) {
        little_endian = 1;
    } else if (length >= 4u && bytes[0] == 0u && bytes[1] == '<') {
        little_endian = 0;
    }
    if (little_endian < 0)
        return 1;
    if ((length - position) % 2u != 0u || (length - position) / 2u > (UINT32_MAX - 1u) / 3u)
        return 0;
    result = (unsigned char *)malloc((size_t)((length - position) / 2u) * 3u + 1u);
    if (result == 0)
        return -1;
    while (position < length) {
        uint32_t value = read_unit(bytes + position, little_endian);
        position += 2u;
        if (value >= 0xd800u && value <= 0xdbffu) {
            uint32_t low;
            if (length - position < 2u)
                goto invalid;
            low = read_unit(bytes + position, little_endian);
            position += 2u;
            if (low < 0xdc00u || low > 0xdfffu)
                goto invalid;
            value = 0x10000u + ((value - 0xd800u) << 10) + low - 0xdc00u;
        }
        if (!xml_scalar(value))
            goto invalid;
        written += write_utf8(result + written, value);
    }
    result[written] = 0u;
    *owned = result;
    *out_bytes = result;
    *out_length = written;
    return 1;
invalid:
    free(result);
    return 0;
}
