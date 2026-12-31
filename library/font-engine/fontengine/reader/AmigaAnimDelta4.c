#include "fontengine/reader/AmigaAnimDelta4.h"

static uint32_t read_value(const unsigned char *p, uint32_t size)
{
    uint32_t value = ((uint32_t)p[0] << 8) | p[1];
    if (size == 4u)
        value = (value << 16) | ((uint32_t)p[2] << 8) | p[3];
    return value;
}

static int apply_plane(const unsigned char *delta, uint32_t length, uint32_t data_ptr, uint32_t info_ptr,
                       uint32_t row_bytes, uint32_t height, uint32_t unit, uint32_t field, uint32_t vertical,
                       uint32_t xor_mode, unsigned char *plane)
{
    uint32_t data, info, capacity = row_bytes * height / unit;
    uint32_t stride = vertical ? row_bytes / unit : 1u;
    uint32_t terminator = field == 2u ? 0xffffu : 0xffffffffu;
    uint32_t sign = field == 2u ? 0x8000u : 0x80000000u;
    if (info_ptr < 32u || info_ptr > length / 2u || data_ptr > length / 2u)
        return 0;
    data = data_ptr * 2u;
    info = info_ptr * 2u;
    for (;;) {
        uint32_t offset, size, count, repeat, n, position;
        if (field > length - info)
            return 0;
        offset = read_value(delta + info, field);
        info += field;
        if (offset == terminator)
            return 1;
        if (field > length - info)
            return 0;
        size = read_value(delta + info, field);
        info += field;
        repeat = (size & sign) != 0u;
        count = repeat ? (field == 2u ? 0x10000u - size : 0u - size) : size;
        if (count == 0u)
            continue;
        if (stride == 0u || offset >= capacity || count - 1u > (capacity - 1u - offset) / stride)
            return 0;
        if (data_ptr < 32u || (repeat ? 1u : count) > (length - data) / unit)
            return 0;
        position = offset;
        for (n = 0u; n < count; ++n) {
            uint32_t b;
            for (b = 0u; b < unit; ++b) {
                unsigned char value = delta[data + b];
                if (xor_mode)
                    plane[position * unit + b] ^= value;
                else
                    plane[position * unit + b] = value;
            }
            if (!repeat)
                data += unit;
            if (n + 1u < count)
                position += stride;
        }
        if (repeat)
            data += unit;
    }
}

int fe_amiga_anim_apply_delta4(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                                uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t options,
                                unsigned char *planar)
{
    const unsigned char *delta = bytes + chunks->delta_offset;
    uint32_t length = chunks->delta_length, unit = (options & 1u) ? 4u : 2u;
    uint32_t field = (options & 32u) ? 4u : 2u, vertical = (options & 16u) != 0u;
    uint32_t p, shared = 0u;
    if ((options & ~63u) != 0u || (options & 8u) == 0u || planes > 8u || (vertical && row_bytes % unit != 0u))
        return -2;
    if (length < 64u)
        return 0;
    for (p = 0u; p < planes; ++p) {
        uint32_t data = read_value(delta + 4u * p, 4u);
        uint32_t info = read_value(delta + 32u + 4u * p, 4u);
        if (data == 0u && info == 0u)
            continue;
        if (options & 4u) {
            if (shared != 0u && info != shared)
                return 0;
            shared = info;
        }
        if (!apply_plane(delta, length, data, info, row_bytes, height, unit, field, vertical, options & 2u,
                         planar + p * row_bytes * height))
            return 0;
    }
    return 1;
}
