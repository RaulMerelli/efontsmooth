#include "fontengine/reader/PcfFontName.h"
#include "fontengine/reader/BdfFontReaderInternal.h"
#include "fontengine/reader/BdfCjk.h"

#include <string.h>

static uint32_t read32(const unsigned char *bytes, int big_endian)
{
    if (big_endian)
        return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int range_fits(uint32_t offset, uint32_t length, uint32_t total)
{
    return offset <= total && length <= total - offset;
}

int fe_pcf_parse_name(const unsigned char *data, uint32_t size, uint32_t format, unsigned char *out_name,
                       uint32_t capacity, uint32_t *out_length, uint32_t *out_code_page)
{
    const unsigned char *strings;
    uint32_t count, records_end, strings_offset, strings_size, index;
    uint32_t best_offset = 0u, best_length = 0u, font_offset = 0u, font_length = 0u;
    BdfCharsetState charset;
    int has_family = 0;
    memset(&charset, 0, sizeof(charset));
    if (out_length == 0 || out_code_page == 0 || (capacity != 0u && out_name == 0))
        return 0;
    *out_length = 0u;
    *out_code_page = 0u;
    if (data == 0 || size < 12u || (format & ~0x3fu) != 0u)
        return 0;
    count = read32(data + 4u, (format & 4u) != 0u);
    if (count > 4096u || count > (size - 8u) / 9u)
        return 0;
    records_end = 8u + count * 9u;
    strings_offset = (records_end + 3u) & ~3u;
    if (!range_fits(strings_offset, 4u, size))
        return 0;
    strings_size = read32(data + strings_offset, (format & 4u) != 0u);
    if (!range_fits(strings_offset + 4u, strings_size, size))
        return 0;
    strings = data + strings_offset + 4u;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = data + 8u + index * 9u;
        uint32_t name_offset = read32(record, (format & 4u) != 0u);
        uint32_t value_offset = read32(record + 5u, (format & 4u) != 0u);
        uint32_t name_length = 0u, value_length = 0u;
        int family, font;
        if (record[4] > 1u)
            return 0;
        if (name_offset >= strings_size)
            return 0;
        while (name_offset + name_length < strings_size && strings[name_offset + name_length] != 0u)
            ++name_length;
        if (name_offset + name_length >= strings_size)
            return 0;
        family = name_length == 11u && memcmp(strings + name_offset, "FAMILY_NAME", 11u) == 0;
        font = name_length == 4u && memcmp(strings + name_offset, "FONT", 4u) == 0;
        if (record[4] != 0u) {
            if (value_offset >= strings_size)
                return 0;
            while (value_offset + value_length < strings_size && strings[value_offset + value_length] != 0u)
                ++value_length;
            if (value_offset + value_length >= strings_size)
                return 0;
        }
        if (record[4] == 0u || (!family && !font)) {
            if ((name_length == 16u && memcmp(strings + name_offset, "CHARSET_REGISTRY", 16u) == 0) ||
                (name_length == 16u && memcmp(strings + name_offset, "CHARSET_ENCODING", 16u) == 0)) {
                if (!record[4] ||
                    fe_bdf_read_charset_string(strings + name_offset, name_length, strings + value_offset,
                                                value_length, &charset) < 0)
                    return 0;
            }
            continue;
        }
        if (font)
            *out_code_page = fe_bdf_xlfd_codepage(strings + value_offset, value_length);
        if (family) {
            best_offset = value_offset;
            best_length = value_length;
            has_family = 1;
        } else if (!has_family && font_length == 0u) {
            font_offset = value_offset;
            font_length = value_length;
        }
    }
    if (!has_family) {
        best_offset = font_offset;
        best_length = font_length;
    }
    if (charset.have_registry || charset.have_encoding) {
        if (fe_bdf_resolve_charset(&charset, out_code_page) < 0)
            return -1;
    }
    if (best_length > FONT_ENGINE_READER_NAME_CAPACITY - 1u)
        best_length = FONT_ENGINE_READER_NAME_CAPACITY - 1u;
    if (best_length > capacity)
        return 0;
    if (best_length != 0u)
        memcpy(out_name, strings + best_offset, best_length);
    *out_length = best_length;
    return 1;
}
