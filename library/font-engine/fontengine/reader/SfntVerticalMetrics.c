#include "fontengine/reader/SfntVerticalMetrics.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>

#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/SfntTrueTypeOutline.h"

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static FontEngineStatus vertical_metric(const FontEngineSfntView *view, uint32_t glyph_id,
                                           uint16_t *out_advance, int16_t *out_top_bearing)
{
    const SfntTable *vhea;
    const SfntTable *vmtx;
    uint32_t metric_count;
    uint32_t metric_index;
    uint32_t offset;

    vhea = fe_sfnt_directory_find(&view->directory, 0x76686561u);
    vmtx = fe_sfnt_directory_find(&view->directory, 0x766d7478u);
    if ((vhea == 0) != (vmtx == 0))
        return FONT_ENGINE_INVALID_FONT;
    if (vhea == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (glyph_id >= view->info.glyph_count || vhea->length < 36u ||
        vhea->offset > view->directory.byte_count ||
        vhea->length > view->directory.byte_count - vhea->offset ||
        vmtx->offset > view->directory.byte_count || vmtx->length > view->directory.byte_count - vmtx->offset)
        return FONT_ENGINE_INVALID_FONT;
    metric_count = read_be16(view->bytes + vhea->offset + 34u);
    if (metric_count == 0u || metric_count > view->info.glyph_count)
        return FONT_ENGINE_INVALID_FONT;
    metric_index = glyph_id < metric_count ? glyph_id : metric_count - 1u;
    offset = metric_index * 4u;
    if (offset > vmtx->length || vmtx->length - offset < 2u)
        return FONT_ENGINE_INVALID_FONT;
    if (out_advance != 0)
        *out_advance = read_be16(view->bytes + vmtx->offset + offset);
    if (out_top_bearing != 0) {
        if (glyph_id < metric_count) {
            offset += 2u;
        } else {
            offset = metric_count * 4u + (glyph_id - metric_count) * 2u;
        }
        if (offset > vmtx->length || vmtx->length - offset < 2u)
            return FONT_ENGINE_INVALID_FONT;
        *out_top_bearing = (int16_t)read_be16(view->bytes + vmtx->offset + offset);
    }
    return FONT_ENGINE_OK;
}

static void include_y(double y, double *maximum, int *has_point)
{
    if (!*has_point || y > *maximum)
        *maximum = y;
    *has_point = 1;
}

static double cubic_y(double y0, double y1, double y2, double y3, double t)
{
    double inverse = 1.0 - t;
    return inverse * inverse * inverse * y0 + 3.0 * inverse * inverse * t * y1 + 3.0 * inverse * t * t * y2 +
           t * t * t * y3;
}

static void include_cubic_y(double y0, double y1, double y2, double y3, double *maximum, int *has_point)
{
    double a = 3.0 * (-y0 + 3.0 * y1 - 3.0 * y2 + y3);
    double b = 6.0 * (y0 - 2.0 * y1 + y2);
    double c = 3.0 * (y1 - y0);
    double discriminant;
    double root;
    if (a == 0.0) {
        if (b != 0.0) {
            root = -c / b;
            if (root > 0.0 && root < 1.0)
                include_y(cubic_y(y0, y1, y2, y3, root), maximum, has_point);
        }
        return;
    }
    discriminant = b * b - 4.0 * a * c;
    if (discriminant < 0.0)
        return;
    root = sqrt(discriminant);
    {
        double first = (-b + root) / (2.0 * a);
        double second = (-b - root) / (2.0 * a);
        if (first > 0.0 && first < 1.0)
            include_y(cubic_y(y0, y1, y2, y3, first), maximum, has_point);
        if (second > 0.0 && second < 1.0 && second != first)
            include_y(cubic_y(y0, y1, y2, y3, second), maximum, has_point);
    }
}

static FontEngineStatus outline_max_y(const FontEngineSfntView *view, uint32_t glyph_id,
                                         double *out_maximum)
{
    FontEngineOutlineCommand *commands;
    uint32_t command_count = 0u;
    uint32_t index;
    double current_y = 0.0;
    double contour_y = 0.0;
    double maximum = 0.0;
    int has_point = 0;
    FontEngineStatus status;
    status = fe_sfnt_outline_from_directory(&view->directory, glyph_id, view->normalized_axes,
                                             view->normalized_axis_count, 0, 0u, &command_count);
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL && status != FONT_ENGINE_OK)
        return status;
    if ((size_t)command_count > ((size_t)-1) / sizeof(*commands))
        return FONT_ENGINE_INVALID_FONT;
    commands =
        command_count == 0u ? 0 : (FontEngineOutlineCommand *)calloc(command_count, sizeof(*commands));
    if (command_count != 0u && commands == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status =
        fe_sfnt_outline_from_directory(&view->directory, glyph_id, view->normalized_axes,
                                        view->normalized_axis_count, commands, command_count, &command_count);
    if (status != FONT_ENGINE_OK) {
        free(commands);
        return status;
    }
    for (index = 0u; index < command_count; ++index) {
        const FontEngineOutlineCommand *command = &commands[index];
        if (command->opcode == FONT_ENGINE_OUTLINE_MOVE) {
            current_y = command->y1;
            contour_y = current_y;
            include_y(current_y, &maximum, &has_point);
        } else if (command->opcode == FONT_ENGINE_OUTLINE_LINE) {
            current_y = command->y1;
            include_y(current_y, &maximum, &has_point);
        } else if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC) {
            double denominator = current_y - 2.0 * command->y1 + command->y2;
            if (denominator != 0.0) {
                double root = (current_y - command->y1) / denominator;
                if (root > 0.0 && root < 1.0) {
                    double inverse = 1.0 - root;
                    include_y(inverse * inverse * current_y + 2.0 * inverse * root * command->y1 +
                                  root * root * command->y2,
                              &maximum, &has_point);
                }
            }
            current_y = command->y2;
            include_y(current_y, &maximum, &has_point);
        } else if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            include_cubic_y(current_y, command->y1, command->y2, command->y3, &maximum, &has_point);
            current_y = command->y3;
            include_y(current_y, &maximum, &has_point);
        } else if (command->opcode == FONT_ENGINE_OUTLINE_CLOSE) {
            current_y = contour_y;
            include_y(current_y, &maximum, &has_point);
        } else {
            free(commands);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    free(commands);
    *out_maximum = has_point ? maximum : 0.0;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_vertical_advance(const FontEngineSfntView *view, uint32_t glyph_id,
                                              double *out_advance)
{
    uint16_t base_advance;
    double advance;
    double delta = 0.0;
    FontEngineStatus status;

    if (view == 0 || out_advance == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = vertical_metric(view, glyph_id, &base_advance, 0);
    if (status != FONT_ENGINE_OK)
        return status;
    if (view->vvar != 0) {
        status = fe_sfnt_hvar_advance_delta(view->vvar, glyph_id, &delta);
        if (status != FONT_ENGINE_OK)
            return status;
    } else if (view->normalized_axis_count != 0u && view->gvar_vertical_advance_status != 0) {
        if (view->gvar_vertical_advance_status[glyph_id] == 0u) {
            status = fe_sfnt_truetype_vertical_advance_from_directory(
                &view->directory, glyph_id, view->normalized_axes, view->normalized_axis_count, &advance);
            if (status != FONT_ENGINE_OK)
                return status;
            view->gvar_vertical_advance_deltas[glyph_id] = advance - (double)base_advance;
            view->gvar_vertical_advance_status[glyph_id] = 1u;
        }
        delta = view->gvar_vertical_advance_deltas[glyph_id];
    }
    *out_advance = (double)base_advance + delta;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_vertical_origin_y(const FontEngineSfntView *view, uint32_t glyph_id,
                                               double *out_origin_y)
{
    const SfntTable *vorg;
    uint16_t metric_count;
    uint16_t previous_glyph = 0u;
    uint16_t advance_unused;
    int16_t top_bearing;
    uint32_t index;
    double origin_y;
    double delta = 0.0;
    double top_bearing_delta = 0.0;
    FontEngineStatus status;

    if (view == 0 || out_origin_y == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_id >= view->info.glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (fe_sfnt_directory_find(&view->directory, 0x676c7966u) != 0) {
        status = fe_sfnt_vvar_tsb_delta(view->vvar, glyph_id, &delta);
        if (status == FONT_ENGINE_NOT_FOUND)
            return fe_sfnt_truetype_vertical_origin_from_directory(
                &view->directory, glyph_id, view->normalized_axes, view->normalized_axis_count, out_origin_y);
        if (status != FONT_ENGINE_OK)
            return status;
        status = vertical_metric(view, glyph_id, &advance_unused, &top_bearing);
        if (status != FONT_ENGINE_OK)
            return status;
        status = outline_max_y(view, glyph_id, &origin_y);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_origin_y = origin_y + (double)top_bearing + delta;
        return FONT_ENGINE_OK;
    }
    vorg = fe_sfnt_directory_find(&view->directory, 0x564f5247u);
    status = vertical_metric(view, glyph_id, &advance_unused, vorg == 0 ? &top_bearing : 0);
    if (status != FONT_ENGINE_OK)
        return status;
    if (vorg == 0) {
        status = outline_max_y(view, glyph_id, &origin_y);
        if (status != FONT_ENGINE_OK)
            return status;
        status = fe_sfnt_vvar_origin_delta(view->vvar, glyph_id, &top_bearing_delta);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_origin_y = origin_y + (double)top_bearing + top_bearing_delta;
        return FONT_ENGINE_OK;
    }
    if (vorg->length < 8u || vorg->offset > view->directory.byte_count ||
        vorg->length > view->directory.byte_count - vorg->offset)
        return FONT_ENGINE_INVALID_FONT;
    if (read_be16(view->bytes + vorg->offset) != 1u || read_be16(view->bytes + vorg->offset + 2u) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    origin_y = (double)(int16_t)read_be16(view->bytes + vorg->offset + 4u);
    metric_count = read_be16(view->bytes + vorg->offset + 6u);
    if ((uint32_t)metric_count > (vorg->length - 8u) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < metric_count; ++index) {
        uint16_t current_glyph = read_be16(view->bytes + vorg->offset + 8u + index * 4u);
        if (current_glyph >= view->info.glyph_count || (index != 0u && current_glyph <= previous_glyph))
            return FONT_ENGINE_INVALID_FONT;
        previous_glyph = current_glyph;
        if (current_glyph == glyph_id) {
            origin_y = (double)(int16_t)read_be16(view->bytes + vorg->offset + 10u + index * 4u);
        }
    }
    status = fe_sfnt_vvar_origin_delta(view->vvar, glyph_id, &delta);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_origin_y = origin_y + delta;
    return FONT_ENGINE_OK;
}
