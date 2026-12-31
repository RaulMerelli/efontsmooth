#include "fontengine/reader/CffOutlineInternal.h"

static uint32_t read_unsigned(const unsigned char *bytes, uint32_t size)
{
    uint32_t value = 0u;
    uint32_t index;
    for (index = 0u; index < size; ++index)
        value = (value << 8) | bytes[index];
    return value;
}

int fe_cff_fd_select(const unsigned char *bytes, uint32_t length, uint32_t offset, uint32_t glyph,
                      uint32_t glyph_count, uint32_t font_dict_count, int cff2, uint32_t *out_fd)
{
    uint32_t position, count, index, first = 0u, selected = 0u;
    uint32_t glyph_size, fd_size, count_size, record_size;
    unsigned char format;
    if (bytes == 0 || out_fd == 0 || offset >= length || glyph >= glyph_count || font_dict_count == 0u)
        return 0;
    format = bytes[offset];
    position = offset + 1u;
    if (format == 0u) {
        if (glyph_count > length - position)
            return 0;
        for (index = 0u; index < glyph_count; ++index)
            if (bytes[position + index] >= font_dict_count)
                return 0;
        *out_fd = bytes[position + glyph];
        return 1;
    }
    if (format == 3u) {
        glyph_size = 2u;
        fd_size = 1u;
        count_size = 2u;
    } else if (format == 4u && cff2) {
        glyph_size = 4u;
        fd_size = 2u;
        count_size = 4u;
    } else
        return 0;
    if (length - position < count_size + glyph_size)
        return 0;
    count = read_unsigned(bytes + position, count_size);
    position += count_size;
    record_size = glyph_size + fd_size;
    if (count == 0u || count > (length - position - glyph_size) / record_size)
        return 0;
    for (index = 0u; index < count; ++index) {
        uint32_t next = read_unsigned(bytes + position, glyph_size);
        uint32_t fd = read_unsigned(bytes + position + glyph_size, fd_size);
        position += record_size;
        if ((index == 0u && next != 0u) || (index != 0u && next <= first) || next >= glyph_count ||
            fd >= font_dict_count)
            return 0;
        if (next <= glyph) {
            first = next;
            selected = fd;
        } else
            first = next;
    }
    if (read_unsigned(bytes + position, glyph_size) != glyph_count)
        return 0;
    *out_fd = selected;
    return 1;
}
