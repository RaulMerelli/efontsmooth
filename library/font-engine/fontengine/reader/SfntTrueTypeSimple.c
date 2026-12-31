#include "fontengine/reader/SfntTrueTypeInternal.h"
#include "fontengine/reader/SfntTrueTypeCommands.h"
#include "fontengine/reader/SfntTrueTypeHintGlyph.h"
#include "fontengine/reader/SfntGvar.h"

#include <stdlib.h>
#define FE_SFNT_OUTLINE_MAX_POINTS 65535u
static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
}

static int16_t read_signed_be16(const unsigned char *bytes)
{
    uint16_t value = read_be16(bytes);
    if (value < 0x8000u)
        return (int16_t)value;
    return (int16_t)((int32_t)value - 0x10000);
}

FontEngineStatus fe_sfnt_decode_simple_glyph(const SfntDirectory *directory,
                                                 const unsigned char *glyph, uint32_t glyph_length,
                                                 uint32_t glyph_id, const double *axis_coordinates,
                                                 uint32_t axis_count, FontEngineOutlineCommand *commands,
                                                 uint32_t capacity, uint32_t *out_count, int transient_points,
                                                 SfntOutlinePointList *out_points)
{
    SfntOutlinePoint local_points[64], *points = 0;
    uint16_t local_ends[16];
    int use_local = 0;
    uint16_t *contour_ends = 0;
    uint32_t contour_count, point_count, cursor, flag_index, index, command_count = *out_count;
    const unsigned char *instructions = 0;
    uint32_t instruction_length = 0u;
    SfntOutlinePointList decoded_points;
    SfntOutlinePointList variation_points;
    uint32_t first_point = 0u;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;

    if (glyph_length < 10u)
        return FONT_ENGINE_INVALID_FONT;
    contour_count = (uint32_t)read_be16(glyph);
    if (contour_count == 0u) {
        /* Empty outlines can still carry variation deltas and instructions for phantom points. */
        if (glyph_length > 10u) {
            if (glyph_length < 12u)
                return FONT_ENGINE_INVALID_FONT;
            instruction_length = read_be16(glyph + 10u);
            if (instruction_length > glyph_length - 12u)
                return FONT_ENGINE_INVALID_FONT;
            instructions = glyph + 12u;
        }
        status =
            fe_sfnt_gvar_apply_glyph(directory, glyph_id, axis_coordinates, axis_count, 0, 0u, out_points);
        if (status != FONT_ENGINE_OK)
            return status;
        return fe_sfnt_truetype_hint_glyph(directory, out_points, instructions, instruction_length,
                                            axis_coordinates, axis_count);
    }
    if (contour_count > 32767u || glyph_length < 10u + contour_count * 2u + 2u)
        return FONT_ENGINE_INVALID_FONT;
    point_count = (uint32_t)read_be16(glyph + 10u + (contour_count - 1u) * 2u) + 1u;
    if (point_count == 0u || point_count > FE_SFNT_OUTLINE_MAX_POINTS)
        return FONT_ENGINE_INVALID_FONT;
    /* Root outline emission retains only phantom points and scan state.
       Composite components and point queries retain the decoded points. */
    if (transient_points && point_count <= 64u && contour_count <= 16u) {
        points = local_points;
        contour_ends = local_ends;
        use_local = 1;
    } else {
        points = (SfntOutlinePoint *)malloc(point_count * sizeof(*points));
        contour_ends = (uint16_t *)malloc(contour_count * sizeof(*contour_ends));
    }
    if (points == 0 || contour_ends == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto cleanup;
    }
    cursor = 10u + contour_count * 2u;
    {
        instruction_length = read_be16(glyph + cursor);
        cursor += 2u;
        if (instruction_length > glyph_length - cursor)
            goto cleanup;
        instructions = glyph + cursor;
        cursor += instruction_length;
    }
    flag_index = 0u;
    while (flag_index < point_count) {
        unsigned char flag;
        uint32_t repeat = 0u;
        if (cursor >= glyph_length)
            goto cleanup;
        flag = glyph[cursor++];
        if ((flag & 0x08u) != 0u) {
            if (cursor >= glyph_length)
                goto cleanup;
            repeat = glyph[cursor++];
        }
        if (repeat >= point_count - flag_index)
            goto cleanup;
        do {
            points[flag_index++].on_curve = flag;
        } while (repeat-- != 0u);
    }
    {
        int64_t coordinate = 0;
        for (index = 0u; index < point_count; ++index) {
            int32_t delta;
            unsigned char flag = points[index].on_curve;
            if ((flag & 0x02u) != 0u) {
                if (cursor >= glyph_length)
                    goto cleanup;
                delta = glyph[cursor++];
                if ((flag & 0x10u) == 0u)
                    delta = -delta;
            } else if ((flag & 0x10u) != 0u) {
                delta = 0;
            } else {
                if (glyph_length - cursor < 2u)
                    goto cleanup;
                delta = read_signed_be16(glyph + cursor);
                cursor += 2u;
            }
            coordinate += delta;
            if (coordinate < (-2147483647L - 1L) || coordinate > 2147483647L)
                goto cleanup;
            points[index].x = (int32_t)coordinate;
        }
    }
    {
        int64_t coordinate = 0;
        for (index = 0u; index < point_count; ++index) {
            int32_t delta;
            unsigned char flag = points[index].on_curve;
            if ((flag & 0x04u) != 0u) {
                if (cursor >= glyph_length)
                    goto cleanup;
                delta = glyph[cursor++];
                if ((flag & 0x20u) == 0u)
                    delta = -delta;
            } else if ((flag & 0x20u) != 0u) {
                delta = 0;
            } else {
                if (glyph_length - cursor < 2u)
                    goto cleanup;
                delta = read_signed_be16(glyph + cursor);
                cursor += 2u;
            }
            coordinate += delta;
            if (coordinate < (-2147483647L - 1L) || coordinate > 2147483647L)
                goto cleanup;
            points[index].y = (int32_t)coordinate;
            points[index].on_curve = (unsigned char)(flag & 1u);
        }
    }
    for (index = 0u; index < contour_count; ++index) {
        const uint32_t end_point = (uint32_t)read_be16(glyph + 10u + index * 2u);
        if (end_point < first_point || end_point >= point_count)
            goto cleanup;
        contour_ends[index] = (uint16_t)end_point;
        first_point = end_point + 1u;
    }
    if (first_point != point_count)
        goto cleanup;
    variation_points = *out_points;
    variation_points.points = points;
    variation_points.count = point_count;
    status = fe_sfnt_gvar_apply_glyph(directory, glyph_id, axis_coordinates, axis_count, contour_ends,
                                       contour_count, &variation_points);
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    decoded_points = variation_points;
    decoded_points.points = points;
    decoded_points.count = point_count;
    decoded_points.capacity = point_count;
    decoded_points.contour_ends = contour_ends;
    decoded_points.contour_count = contour_count;
    decoded_points.contour_capacity = contour_count;
    status = fe_sfnt_truetype_hint_glyph(directory, &decoded_points, instructions, instruction_length,
                                          axis_coordinates, axis_count);
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    status = fe_sfnt_truetype_emit_points(&decoded_points, contour_ends, contour_count, commands, capacity,
                                           &command_count);
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL)
        goto cleanup;
    *out_points = decoded_points;
    if (use_local) {
        out_points->points = 0;
        out_points->count = out_points->capacity = 0u;
        out_points->contour_ends = 0;
        out_points->contour_count = out_points->contour_capacity = 0u;
    }
    points = 0;
    contour_ends = 0;
    *out_count = command_count;
cleanup:
    if (!use_local) {
        free(contour_ends);
        free(points);
    }
    return status;
}
