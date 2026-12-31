#include "fontengine/reader/Woff2GlyfInternal.h"

#include <limits.h>
#include <stddef.h>

#define GLYF_ON_CURVE 0x01u
#define GLYF_X_SHORT 0x02u
#define GLYF_Y_SHORT 0x04u
#define GLYF_REPEAT 0x08u
#define GLYF_X_SAME 0x10u
#define GLYF_Y_SAME 0x20u
#define GLYF_OVERLAP 0x40u
#define GLYF_MORE_COMPONENTS 0x0020u
#define GLYF_ARG_WORDS 0x0001u
#define GLYF_SCALE 0x0008u
#define GLYF_XY_SCALE 0x0040u
#define GLYF_2X2 0x0080u
#define GLYF_INSTRUCTIONS 0x0100u
#define GLYF_END_POINTS 10u

uint16_t fe_woff2_read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

uint32_t fe_woff2_read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

void fe_woff2_write_be16(unsigned char *bytes, uint16_t value)
{
    bytes[0] = (unsigned char)(value >> 8);
    bytes[1] = (unsigned char)value;
}

void fe_woff2_write_be32(unsigned char *bytes, uint32_t value)
{
    bytes[0] = (unsigned char)(value >> 24);
    bytes[1] = (unsigned char)(value >> 16);
    bytes[2] = (unsigned char)(value >> 8);
    bytes[3] = (unsigned char)value;
}

int fe_woff2_cursor_u8(Woff2Cursor *cursor, unsigned char *value)
{
    if (!cursor || !value || cursor->position >= cursor->size)
        return 0;
    *value = cursor->bytes[cursor->position++];
    return 1;
}

int fe_woff2_cursor_u16(Woff2Cursor *cursor, uint16_t *value)
{
    if (!cursor || !value || cursor->position > cursor->size || cursor->size - cursor->position < 2u)
        return 0;
    *value = fe_woff2_read_be16(cursor->bytes + cursor->position);
    cursor->position += 2u;
    return 1;
}

int fe_woff2_cursor_u32(Woff2Cursor *cursor, uint32_t *value)
{
    if (!cursor || !value || cursor->position > cursor->size || cursor->size - cursor->position < 4u)
        return 0;
    *value = fe_woff2_read_be32(cursor->bytes + cursor->position);
    cursor->position += 4u;
    return 1;
}

int fe_woff2_cursor_skip(Woff2Cursor *cursor, uint32_t count)
{
    if (!cursor || cursor->position > cursor->size || count > cursor->size - cursor->position)
        return 0;
    cursor->position += count;
    return 1;
}

int fe_woff2_read_255ushort(Woff2Cursor *cursor, uint32_t *value)
{
    unsigned char code;
    unsigned char marker;
    uint16_t word;

    if (!fe_woff2_cursor_u8(cursor, &code))
        return 0;
    if (code == 253u) {
        if (!fe_woff2_cursor_u16(cursor, &word))
            return 0;
        *value = word;
    } else if (code == 254u || code == 255u) {
        marker = code;
        if (!fe_woff2_cursor_u8(cursor, &code))
            return 0;
        *value = (uint32_t)code + (marker == 254u ? 506u : 253u);
    } else {
        *value = code;
    }
    return 1;
}

static int add_coordinate(int32_t *value, int32_t delta)
{
    if ((delta > 0 && *value > INT_MAX - delta) || (delta < 0 && *value < INT_MIN - delta))
        return 0;
    *value += delta;
    return *value >= -32768 && *value <= 32767;
}

static int with_sign(unsigned int flag, int value)
{
    return (flag & 1u) ? value : -value;
}

int fe_woff2_triplet_decode(const unsigned char *flags, uint32_t flags_size, const unsigned char *triplets,
                             uint32_t triplets_size, uint32_t point_count, Woff2Point *points,
                             uint32_t *out_consumed)
{
    uint32_t index;
    uint32_t position;
    uint32_t data_size;
    unsigned char flag;
    int32_t dx;
    int32_t dy;
    int32_t x;
    int32_t y;
    unsigned int b0;
    unsigned int b1;
    unsigned int b2;

    if ((!flags && point_count) || (!triplets && triplets_size) || (!points && point_count) ||
        !out_consumed || point_count > flags_size)
        return 0;
    position = 0u;
    x = 0;
    y = 0;
    for (index = 0u; index < point_count; ++index) {
        flag = (unsigned char)(flags[index] & 0x7fu);
        if (flag < 84u)
            data_size = 1u;
        else if (flag < 120u)
            data_size = 2u;
        else if (flag < 124u)
            data_size = 3u;
        else
            data_size = 4u;
        if (data_size > triplets_size - position)
            return 0;
        if (flag < 10u) {
            dx = 0;
            dy = with_sign(flag, (int)(((flag & 14u) << 7) + triplets[position]));
        } else if (flag < 20u) {
            dx = with_sign(flag, (int)((((flag - 10u) & 14u) << 7) + triplets[position]));
            dy = 0;
        } else if (flag < 84u) {
            b0 = flag - 20u;
            b1 = triplets[position];
            dx = with_sign(flag, (int)(1u + (b0 & 0x30u) + (b1 >> 4)));
            dy = with_sign(flag >> 1, (int)(1u + ((b0 & 0x0cu) << 2) + (b1 & 0x0fu)));
        } else if (flag < 120u) {
            b0 = flag - 84u;
            dx = with_sign(flag, (int)(1u + ((b0 / 12u) << 8) + triplets[position]));
            dy = with_sign(flag >> 1, (int)(1u + (((b0 % 12u) >> 2) << 8) + triplets[position + 1u]));
        } else if (flag < 124u) {
            b2 = triplets[position + 1u];
            dx = with_sign(flag, (int)((triplets[position] << 4) + (b2 >> 4)));
            dy = with_sign(flag >> 1, (int)(((b2 & 0x0fu) << 8) + triplets[position + 2u]));
        } else {
            dx = with_sign(flag, (int)((triplets[position] << 8) + triplets[position + 1u]));
            dy = with_sign(flag >> 1, (int)((triplets[position + 2u] << 8) + triplets[position + 3u]));
        }
        position += data_size;
        if (!add_coordinate(&x, dx) || !add_coordinate(&y, dy))
            return 0;
        points[index].x = x;
        points[index].y = y;
        points[index].on_curve = (flags[index] & 0x80u) == 0u;
    }
    *out_consumed = position;
    return 1;
}

int fe_woff2_size_composite(Woff2Cursor *cursor, uint32_t *out_size, int *out_has_instructions)
{
    uint32_t start;
    uint32_t argument_size;
    uint16_t flags;
    int has_instructions;

    if (!cursor || !out_size || !out_has_instructions)
        return 0;
    start = cursor->position;
    flags = GLYF_MORE_COMPONENTS;
    has_instructions = 0;
    while ((flags & GLYF_MORE_COMPONENTS) != 0u) {
        if (!fe_woff2_cursor_u16(cursor, &flags))
            return 0;
        if ((flags & GLYF_INSTRUCTIONS) != 0u)
            has_instructions = 1;
        argument_size = (flags & GLYF_ARG_WORDS) != 0u ? 4u : 2u;
        argument_size += 2u;
        if ((flags & GLYF_SCALE) != 0u)
            argument_size += 2u;
        else if ((flags & GLYF_XY_SCALE) != 0u)
            argument_size += 4u;
        else if ((flags & GLYF_2X2) != 0u)
            argument_size += 8u;
        if (!fe_woff2_cursor_skip(cursor, argument_size))
            return 0;
    }
    *out_size = cursor->position - start;
    *out_has_instructions = has_instructions;
    return 1;
}

int fe_woff2_compute_bbox(const Woff2Point *points, uint32_t point_count, unsigned char *glyph,
                           uint32_t capacity)
{
    int32_t x_min;
    int32_t y_min;
    int32_t x_max;
    int32_t y_max;
    uint32_t index;

    if (!glyph || capacity < GLYF_END_POINTS)
        return 0;
    x_min = y_min = x_max = y_max = 0;
    if (point_count) {
        if (!points)
            return 0;
        x_min = x_max = points[0].x;
        y_min = y_max = points[0].y;
    }
    for (index = 1u; index < point_count; ++index) {
        if (points[index].x < x_min)
            x_min = points[index].x;
        if (points[index].x > x_max)
            x_max = points[index].x;
        if (points[index].y < y_min)
            y_min = points[index].y;
        if (points[index].y > y_max)
            y_max = points[index].y;
    }
    fe_woff2_write_be16(glyph + 2u, (uint16_t)(int16_t)x_min);
    fe_woff2_write_be16(glyph + 4u, (uint16_t)(int16_t)y_min);
    fe_woff2_write_be16(glyph + 6u, (uint16_t)(int16_t)x_max);
    fe_woff2_write_be16(glyph + 8u, (uint16_t)(int16_t)y_max);
    return 1;
}

int fe_woff2_store_points(const Woff2Point *points, uint32_t point_count, uint32_t contour_count,
                           uint32_t instruction_size, int overlap, unsigned char *glyph, uint32_t capacity,
                           uint32_t *in_out_glyph_size)
{
    uint32_t flag_offset;
    uint32_t point;
    uint32_t repeat_count;
    uint32_t x_bytes;
    uint32_t y_bytes;
    uint32_t x_offset;
    uint32_t y_offset;
    int32_t old_x;
    int32_t old_y;
    int32_t dx;
    int32_t dy;
    int flag;
    int last_flag;
    uint64_t end;

    if (!points || !glyph || !in_out_glyph_size)
        return point_count == 0u && glyph && in_out_glyph_size;
    end = (uint64_t)GLYF_END_POINTS + (uint64_t)contour_count * 2u + 2u + instruction_size;
    if (end > capacity || end > UINT32_MAX)
        return 0;
    flag_offset = (uint32_t)end;
    repeat_count = x_bytes = y_bytes = 0u;
    old_x = old_y = 0;
    last_flag = -1;
    for (point = 0u; point < point_count; ++point) {
        dx = points[point].x - old_x;
        dy = points[point].y - old_y;
        if (dx < -32768 || dx > 32767 || dy < -32768 || dy > 32767)
            return 0;
        flag = points[point].on_curve ? (int)GLYF_ON_CURVE : 0;
        if (overlap && point == 0u)
            flag |= GLYF_OVERLAP;
        if (dx == 0)
            flag |= GLYF_X_SAME;
        else if (dx > -256 && dx < 256) {
            flag |= GLYF_X_SHORT | (dx > 0 ? GLYF_X_SAME : 0);
            ++x_bytes;
        } else {
            x_bytes += 2u;
        }
        if (dy == 0)
            flag |= GLYF_Y_SAME;
        else if (dy > -256 && dy < 256) {
            flag |= GLYF_Y_SHORT | (dy > 0 ? GLYF_Y_SAME : 0);
            ++y_bytes;
        } else {
            y_bytes += 2u;
        }
        if (flag == last_flag && repeat_count != 255u) {
            if (!flag_offset)
                return 0;
            glyph[flag_offset - 1u] |= GLYF_REPEAT;
            ++repeat_count;
        } else {
            if (repeat_count) {
                if (flag_offset >= capacity)
                    return 0;
                glyph[flag_offset++] = (unsigned char)repeat_count;
            }
            if (flag_offset >= capacity)
                return 0;
            glyph[flag_offset++] = (unsigned char)flag;
            repeat_count = 0u;
        }
        old_x = points[point].x;
        old_y = points[point].y;
        last_flag = flag;
    }
    if (repeat_count) {
        if (flag_offset >= capacity)
            return 0;
        glyph[flag_offset++] = (unsigned char)repeat_count;
    }
    if (x_bytes > capacity - flag_offset || y_bytes > capacity - flag_offset - x_bytes)
        return 0;
    x_offset = flag_offset;
    y_offset = flag_offset + x_bytes;
    old_x = old_y = 0;
    for (point = 0u; point < point_count; ++point) {
        dx = points[point].x - old_x;
        dy = points[point].y - old_y;
        if (dx < -32768 || dx > 32767 || dy < -32768 || dy > 32767)
            return 0;
        if (dx != 0) {
            if (dx > -256 && dx < 256)
                glyph[x_offset++] = (unsigned char)(dx < 0 ? -dx : dx);
            else {
                fe_woff2_write_be16(glyph + x_offset, (uint16_t)(int16_t)dx);
                x_offset += 2u;
            }
        }
        if (dy != 0) {
            if (dy > -256 && dy < 256)
                glyph[y_offset++] = (unsigned char)(dy < 0 ? -dy : dy);
            else {
                fe_woff2_write_be16(glyph + y_offset, (uint16_t)(int16_t)dy);
                y_offset += 2u;
            }
        }
        old_x = points[point].x;
        old_y = points[point].y;
    }
    *in_out_glyph_size = y_offset;
    return 1;
}
