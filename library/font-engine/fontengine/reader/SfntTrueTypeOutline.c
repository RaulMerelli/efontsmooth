#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntGvar.h"
#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeCommands.h"
#include "fontengine/reader/SfntTrueTypeHintGlyph.h"
#include "fontengine/reader/SfntTrueTypeInternal.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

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

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int table_span(const SfntDirectory *directory, uint32_t tag, const unsigned char **out_bytes,
                      uint32_t *out_length)
{
    const SfntTable *table = fe_sfnt_directory_find(directory, tag);
    if (table == 0)
        return 0;
    *out_bytes = directory->bytes + table->offset;
    *out_length = table->length;
    return 1;
}

FontEngineStatus fe_sfnt_truetype_decode_glyph(const SfntDirectory *directory, uint32_t glyph_id,
                                                   const double *axis_coordinates, uint32_t axis_count,
                                                   FontEngineOutlineCommand *commands, uint32_t capacity,
                                                   uint32_t *out_count, uint32_t *glyph_stack, uint32_t depth,
                                                   SfntOutlinePointList *out_points);

static int16_t fixed_2_14(const unsigned char *bytes)
{
    return read_signed_be16(bytes);
}

static FontEngineStatus composite_component_count(const unsigned char *glyph, uint32_t glyph_length,
                                                     uint32_t *out_count)
{
    uint32_t cursor = 10u;
    uint32_t count = 0u;
    uint16_t flags;
    if (glyph_length < 10u || out_count == 0)
        return FONT_ENGINE_INVALID_FONT;
    do {
        uint32_t argument_bytes;
        uint32_t transform_flags;
        if (glyph_length - cursor < 4u)
            return FONT_ENGINE_INVALID_FONT;
        flags = read_be16(glyph + cursor);
        cursor += 4u;
        if ((flags & 0x1800u) == 0x1800u)
            return FONT_ENGINE_INVALID_FONT;
        argument_bytes = (flags & 0x0001u) != 0u ? 4u : 2u;
        if (argument_bytes > glyph_length - cursor)
            return FONT_ENGINE_INVALID_FONT;
        cursor += argument_bytes;
        transform_flags = flags & (0x0008u | 0x0040u | 0x0080u);
        if (transform_flags == 0x0008u)
            argument_bytes = 2u;
        else if (transform_flags == 0x0040u)
            argument_bytes = 4u;
        else if (transform_flags == 0x0080u)
            argument_bytes = 8u;
        else if (transform_flags == 0u)
            argument_bytes = 0u;
        else
            return FONT_ENGINE_INVALID_FONT;
        if (argument_bytes > glyph_length - cursor || count >= 65535u)
            return FONT_ENGINE_INVALID_FONT;
        cursor += argument_bytes;
        ++count;
    } while ((flags & 0x0020u) != 0u);
    if (count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    *out_count = count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus decode_composite_glyph_components(
    const SfntDirectory *directory, const unsigned char *glyph, uint32_t glyph_length,
    const double *axis_coordinates, uint32_t axis_count, const SfntOutlinePointList *variation_points,
    FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count, uint32_t *glyph_stack,
    uint32_t depth, SfntOutlinePointList *out_points)
{
    uint32_t cursor = 10u;
    uint32_t component_index = 0u;
    uint32_t command_start = *out_count;
    uint16_t flags = 0u;
    const unsigned char *instructions = 0;
    uint32_t instruction_length = 0u;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    if (glyph_length < 10u)
        return FONT_ENGINE_INVALID_FONT;
    do {
        uint32_t component_glyph;
        uint32_t component_start;
        uint32_t point_start;
        uint16_t component_flags;
        int32_t arg1, arg2;
        double a = 1.0, b = 0.0, c = 0.0, d = 1.0, dx, dy;
        uint32_t transform_flags;
        unsigned int coordinate_index;
        SfntOutlinePointList component_points = {0, 0u, 0u};
        component_points.ppem = out_points->ppem;
        component_points.point_size = out_points->point_size;
        component_points.units_per_em = out_points->units_per_em;
        component_points.hint_render_flags = out_points->hint_render_flags;
        component_points.hint_cache_slot = out_points->hint_cache_slot;
        if (glyph_length - cursor < 4u)
            return FONT_ENGINE_INVALID_FONT;
        component_flags = read_be16(glyph + cursor);
        component_glyph = read_be16(glyph + cursor + 2u);
        cursor += 4u;
        if ((component_flags & 0x1800u) == 0x1800u)
            return FONT_ENGINE_INVALID_FONT;
        if ((component_flags & 0x0001u) != 0u) {
            if (glyph_length - cursor < 4u)
                return FONT_ENGINE_INVALID_FONT;
            arg1 = (component_flags & 0x0002u) != 0u ? read_signed_be16(glyph + cursor)
                                                     : read_be16(glyph + cursor);
            arg2 = (component_flags & 0x0002u) != 0u ? read_signed_be16(glyph + cursor + 2u)
                                                     : read_be16(glyph + cursor + 2u);
            cursor += 4u;
        } else {
            if (glyph_length - cursor < 2u)
                return FONT_ENGINE_INVALID_FONT;
            arg1 = (component_flags & 0x0002u) != 0u ? (int8_t)glyph[cursor] : glyph[cursor];
            arg2 = (component_flags & 0x0002u) != 0u ? (int8_t)glyph[cursor + 1u] : glyph[cursor + 1u];
            cursor += 2u;
        }
        transform_flags = component_flags & (0x0008u | 0x0040u | 0x0080u);
        if (transform_flags == 0x0008u) {
            if (glyph_length - cursor < 2u)
                return FONT_ENGINE_INVALID_FONT;
            a = d = (double)fixed_2_14(glyph + cursor) / 16384.0;
            cursor += 2u;
        } else if (transform_flags == 0x0040u) {
            if (glyph_length - cursor < 4u)
                return FONT_ENGINE_INVALID_FONT;
            a = (double)fixed_2_14(glyph + cursor) / 16384.0;
            d = (double)fixed_2_14(glyph + cursor + 2u) / 16384.0;
            cursor += 4u;
        } else if (transform_flags == 0x0080u) {
            if (glyph_length - cursor < 8u)
                return FONT_ENGINE_INVALID_FONT;
            a = (double)fixed_2_14(glyph + cursor) / 16384.0;
            b = (double)fixed_2_14(glyph + cursor + 2u) / 16384.0;
            c = (double)fixed_2_14(glyph + cursor + 4u) / 16384.0;
            d = (double)fixed_2_14(glyph + cursor + 6u) / 16384.0;
            cursor += 8u;
        } else if (transform_flags != 0u)
            return FONT_ENGINE_INVALID_FONT;
        dx = (double)arg1;
        dy = (double)arg2;
        if (variation_points != 0 && (component_flags & 0x0002u) != 0u) {
            dx += variation_points->points[component_index].x;
            dy += variation_points->points[component_index].y;
        }
        if ((component_flags & 0x0002u) != 0u && (component_flags & 0x0800u) != 0u) {
            double scaled_x = a * dx + c * dy;
            double scaled_y = b * dx + d * dy;
            dx = scaled_x;
            dy = scaled_y;
        }
        if ((component_flags & 0x0006u) == 0x0006u && out_points->ppem > 0.0) {
            dx = fe_sfnt_outline_grid_component_offset(dx, out_points);
            dy = fe_sfnt_outline_grid_component_offset(dy, out_points);
        }
        component_start = *out_count;
        point_start = out_points->count;
        status =
            fe_sfnt_truetype_decode_glyph(directory, component_glyph, axis_coordinates, axis_count, commands,
                                           capacity, out_count, glyph_stack, depth + 1u, &component_points);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) {
            fe_sfnt_outline_points_clear(&component_points);
            return status;
        }
        if ((component_flags & 0x0002u) == 0u) {
            double parent_x;
            double parent_y;
            double child_x;
            double child_y;
            status = fe_sfnt_outline_points_get(out_points, (uint32_t)arg1, &parent_x, &parent_y);
            if (status != FONT_ENGINE_OK) {
                fe_sfnt_outline_points_clear(&component_points);
                return status;
            }
            status = fe_sfnt_outline_points_get(&component_points, (uint32_t)arg2, &child_x, &child_y);
            if (status != FONT_ENGINE_OK) {
                fe_sfnt_outline_points_clear(&component_points);
                return status;
            }
            dx = parent_x - (a * child_x + c * child_y);
            dy = parent_y - (b * child_x + d * child_y);
        }
        if ((component_flags & 0x0200u) != 0u) {
            /* Metrics use the child's phantom positions before component placement or scaling. */
            memcpy(out_points->phantom_points, component_points.phantom_points,
                   sizeof(out_points->phantom_points));
            out_points->has_vertical_phantom_points = component_points.has_vertical_phantom_points;
        }
        status = fe_sfnt_outline_points_reserve(out_points, component_points.count);
        if (status != FONT_ENGINE_OK) {
            fe_sfnt_outline_points_clear(&component_points);
            return status;
        }
        status = fe_sfnt_outline_contours_reserve(out_points, component_points.contour_count);
        if (status != FONT_ENGINE_OK) {
            fe_sfnt_outline_points_clear(&component_points);
            return status;
        }
        for (coordinate_index = component_start; coordinate_index < *out_count && coordinate_index < capacity;
             ++coordinate_index)
            fe_sfnt_outline_transform_command(&commands[coordinate_index], a, b, c, d, dx, dy, 1);
        for (coordinate_index = 0u; coordinate_index < component_points.count; ++coordinate_index) {
            SfntOutlinePoint point = component_points.points[coordinate_index];
            point.x = a * point.x + c * point.y + dx;
            point.y = b * component_points.points[coordinate_index].x +
                      d * component_points.points[coordinate_index].y + dy;
            if (point.x != point.x || point.y != point.y || point.x > DBL_MAX || point.x < -DBL_MAX ||
                point.y > DBL_MAX || point.y < -DBL_MAX) {
                fe_sfnt_outline_points_clear(&component_points);
                return FONT_ENGINE_INVALID_FONT;
            }
            out_points->points[out_points->count++] = point;
        }
        for (coordinate_index = 0u; coordinate_index < component_points.contour_count; ++coordinate_index) {
            uint32_t end_point = point_start + component_points.contour_ends[coordinate_index];
            if (end_point > 65535u) {
                fe_sfnt_outline_points_clear(&component_points);
                return FONT_ENGINE_INVALID_FONT;
            }
            out_points->contour_ends[out_points->contour_count++] = (uint16_t)end_point;
        }
        fe_sfnt_outline_points_clear(&component_points);
        flags = component_flags;
        ++component_index;
    } while ((flags & 0x0020u) != 0u);
    if ((flags & 0x0100u) != 0u) {
        if (glyph_length - cursor < 2u)
            return FONT_ENGINE_INVALID_FONT;
        instruction_length = read_be16(glyph + cursor);
        cursor += 2u;
        if (instruction_length > glyph_length - cursor)
            return FONT_ENGINE_INVALID_FONT;
        instructions = glyph + cursor;
        cursor += instruction_length;
    }
    if (cursor > glyph_length)
        return FONT_ENGINE_INVALID_FONT;
    if (out_points->ppem > 0.0 && instruction_length != 0u) {
        out_points->hint_composite = 1u;
        status = fe_sfnt_truetype_hint_glyph(directory, out_points, instructions, instruction_length,
                                              axis_coordinates, axis_count);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_count = command_start;
        status = fe_sfnt_truetype_emit_points(out_points, out_points->contour_ends,
                                               out_points->contour_count, commands, capacity, out_count);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL)
            return status;
    }
    return *out_count > capacity ? FONT_ENGINE_BUFFER_TOO_SMALL : FONT_ENGINE_OK;
}

static FontEngineStatus
decode_composite_glyph(const SfntDirectory *directory, const unsigned char *glyph, uint32_t glyph_length,
                       uint32_t glyph_id, const double *axis_coordinates, uint32_t axis_count,
                       FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count,
                       uint32_t *glyph_stack, uint32_t depth, SfntOutlinePointList *out_points)
{
    SfntOutlinePointList variation_points = {0, 0u, 0u};
    FontEngineStatus status;
    int has_variation_data = 0;
    if (axis_count != 0u) {
        status = fe_sfnt_gvar_has_data(directory, glyph_id, &has_variation_data);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    if (has_variation_data) {
        uint32_t component_count;
        status = composite_component_count(glyph, glyph_length, &component_count);
        if (status != FONT_ENGINE_OK)
            return status;
        variation_points.points =
            (SfntOutlinePoint *)calloc(component_count, sizeof(*variation_points.points));
        if (variation_points.points == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        variation_points.count = component_count;
        variation_points.capacity = component_count;
        variation_points.ppem = out_points->ppem;
        variation_points.point_size = out_points->point_size;
        variation_points.units_per_em = out_points->units_per_em;
        memcpy(variation_points.phantom_points, out_points->phantom_points,
               sizeof(variation_points.phantom_points));
        variation_points.has_vertical_phantom_points = out_points->has_vertical_phantom_points;
        status = fe_sfnt_gvar_apply_glyph(directory, glyph_id, axis_coordinates, axis_count, 0, 0u,
                                           &variation_points);
        if (status == FONT_ENGINE_OK) {
            memcpy(out_points->phantom_points, variation_points.phantom_points,
                   sizeof(out_points->phantom_points));
            out_points->has_vertical_phantom_points = variation_points.has_vertical_phantom_points;
            status = decode_composite_glyph_components(directory, glyph, glyph_length, axis_coordinates,
                                                       axis_count, &variation_points, commands, capacity,
                                                       out_count, glyph_stack, depth, out_points);
        }
        fe_sfnt_outline_points_clear(&variation_points);
        return status;
    }
    return decode_composite_glyph_components(directory, glyph, glyph_length, axis_coordinates, axis_count, 0,
                                             commands, capacity, out_count, glyph_stack, depth, out_points);
}

FontEngineStatus fe_sfnt_truetype_decode_glyph(const SfntDirectory *directory, uint32_t glyph_id,
                                                   const double *axis_coordinates, uint32_t axis_count,
                                                   FontEngineOutlineCommand *commands, uint32_t capacity,
                                                   uint32_t *out_count, uint32_t *glyph_stack, uint32_t depth,
                                                   SfntOutlinePointList *out_points)
{
    const unsigned char *head, *maxp, *loca, *glyf;
    uint32_t head_length, maxp_length, loca_length, glyf_length;
    uint32_t glyph_count, start_offset, end_offset, index;
    uint16_t loca_format;
    if (depth >= 32u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < depth; ++index)
        if (glyph_stack[index] == glyph_id)
            return FONT_ENGINE_INVALID_FONT;
    if (!table_span(directory, 0x68656164u, &head, &head_length) || head_length < 52u ||
        !table_span(directory, 0x6d617870u, &maxp, &maxp_length) || maxp_length < 6u ||
        !table_span(directory, 0x6c6f6361u, &loca, &loca_length) ||
        !table_span(directory, 0x676c7966u, &glyf, &glyf_length))
        return FONT_ENGINE_UNSUPPORTED;
    glyph_count = read_be16(maxp + 4u);
    loca_format = read_be16(head + 50u);
    if (glyph_id >= glyph_count || (loca_format != 0u && loca_format != 1u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (loca_format == 0u) {
        uint64_t required = ((uint64_t)glyph_count + 1u) * 2u;
        if (required > loca_length)
            return FONT_ENGINE_INVALID_FONT;
        start_offset = (uint32_t)read_be16(loca + glyph_id * 2u) * 2u;
        end_offset = (uint32_t)read_be16(loca + (glyph_id + 1u) * 2u) * 2u;
    } else {
        uint64_t required = ((uint64_t)glyph_count + 1u) * 4u;
        if (required > loca_length)
            return FONT_ENGINE_INVALID_FONT;
        start_offset = read_be32(loca + glyph_id * 4u);
        end_offset = read_be32(loca + (glyph_id + 1u) * 4u);
    }
    if (start_offset > end_offset || end_offset > glyf_length)
        return FONT_ENGINE_INVALID_FONT;
    if (start_offset == end_offset) {
        FontEngineStatus status =
            fe_sfnt_outline_points_set_phantoms(directory, glyph_id, 0, 0u, out_points);
        if (status != FONT_ENGINE_OK)
            return status;
        return fe_sfnt_gvar_apply_glyph(directory, glyph_id, axis_coordinates, axis_count, 0, 0u,
                                         out_points);
    }
    if (end_offset - start_offset < 10u)
        return FONT_ENGINE_INVALID_FONT;
    glyph_stack[depth] = glyph_id;
    {
        FontEngineStatus status = fe_sfnt_outline_points_set_phantoms(
            directory, glyph_id, glyf + start_offset, end_offset - start_offset, out_points);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    if (read_signed_be16(glyf + start_offset) < 0) {
        return decode_composite_glyph(directory, glyf + start_offset, end_offset - start_offset, glyph_id,
                                      axis_coordinates, axis_count, commands, capacity, out_count,
                                      glyph_stack, depth, out_points);
    }
    return fe_sfnt_decode_simple_glyph(directory, glyf + start_offset, end_offset - start_offset, glyph_id,
                                        axis_coordinates, axis_count, commands, capacity, out_count,
                                        depth == 0u && commands != 0, out_points);
}

FontEngineStatus fe_sfnt_truetype_outline_from_directory(
    const SfntDirectory *directory, uint32_t glyph_id, const double *axis_coordinates, uint32_t axis_count,
    FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count)
{
    uint32_t glyph_stack[32];
    FontEngineStatus status;
    SfntOutlinePointList points = {0, 0u, 0u};
    if (directory == 0 || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    status = fe_sfnt_truetype_decode_glyph(directory, glyph_id, axis_coordinates, axis_count, commands,
                                            capacity, out_count, glyph_stack, 0u, &points);
    if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL)
        fe_sfnt_truetype_normalize_origin(&points, commands, capacity, *out_count);
    fe_sfnt_outline_points_clear(&points);
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL)
        *out_count = 0u;
    return status;
}

