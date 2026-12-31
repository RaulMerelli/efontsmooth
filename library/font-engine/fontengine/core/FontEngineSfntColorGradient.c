#include "fontengine/core/FontEngineSfntColorGradient.h"
#include "fontengine/core/FontEngineSfntColorRadial.h"
#include "fontengine/core/FontEngineSfntColorVariation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint16_t gradient_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t gradient_u24(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
}

static uint32_t gradient_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int gradient_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static int32_t gradient_s16(const unsigned char *bytes)
{
    uint32_t value = gradient_u16(bytes);
    return value >= 0x8000u ? (int32_t)value - 0x10000 : (int32_t)value;
}

static double gradient_alpha(uint16_t encoded)
{
    int32_t value = encoded >= 0x8000u ? (int32_t)encoded - 0x10000 : (int32_t)encoded;
    if (value <= 0)
        return 0.0;
    if (value >= 0x4000)
        return 1.0;
    return (double)value / 16384.0;
}

static double gradient_srgb_to_linear(double value)
{
    return value <= 0.04045 ? value / 12.92 : pow((value + 0.055) / 1.055, 2.4);
}

static double gradient_linear_to_srgb(double value)
{
    if (value < 0.0)
        value = 0.0;
    if (value > 1.0)
        value = 1.0;
    return value <= 0.0031308 ? value * 12.92 : 1.055 * pow(value, 1.0 / 2.4) - 0.055;
}

static int gradient_stop_compare(const void *left, const void *right)
{
    const FontEngineColorGradientStop *a = (const FontEngineColorGradientStop *)left;
    const FontEngineColorGradientStop *b = (const FontEngineColorGradientStop *)right;
    if (a->offset < b->offset)
        return -1;
    if (a->offset > b->offset)
        return 1;
    if (a->order < b->order)
        return -1;
    if (a->order > b->order)
        return 1;
    return 0;
}

void font_engine_colr_gradient_free(FontEngineColorGradient *gradient)
{
    if (gradient == 0)
        return;
    free(gradient->stops);
    free(gradient);
}

FontEngineStatus font_engine_colr_gradient_parse(const unsigned char *colr, uint32_t colr_length,
                                                        const unsigned char *cpal, uint32_t cpal_length,
                                                        const SfntHvar *variation_store,
                                                        uint32_t palette_index, uint32_t foreground,
                                                        uint32_t paint_offset,
                                                        FontEngineColorGradient **out_gradient)
{
    const unsigned char *paint;
    const unsigned char *color_line;
    uint32_t line_offset;
    uint32_t stop_offset;
    uint32_t stop_count;
    uint32_t index;
    uint32_t encoded_extend;
    uint32_t paint_size;
    uint32_t var_index_base = 0xffffffffu;
    uint32_t stop_size;
    int is_variable;
    double x0, y0, x1, y1, x2, y2;
    double radius0, radius1;
    double encoded_start, encoded_end;
    FontEngineColorGradient *gradient;
    if (!gradient_range(colr_length, paint_offset, 1u))
        return FONT_ENGINE_INVALID_FONT;
    paint = colr + paint_offset;
    if (paint[0] != 4u && paint[0] != 5u && paint[0] != 6u && paint[0] != 7u && paint[0] != 8u &&
        paint[0] != 9u)
        return FONT_ENGINE_UNSUPPORTED;
    is_variable = (paint[0] & 1u) != 0u;
    paint_size = paint[0] == 8u ? 12u : paint[0] == 9u ? 16u : (paint[0] == 5u || paint[0] == 7u) ? 20u : 16u;
    if (!gradient_range(colr_length, paint_offset, paint_size))
        return FONT_ENGINE_INVALID_FONT;
    if (is_variable) {
        if (variation_store == 0)
            return FONT_ENGINE_INVALID_FONT;
        var_index_base = gradient_u32(paint + paint_size - 4u);
    }
    line_offset = gradient_u24(paint + 1u);
    if (line_offset == 0u || line_offset > colr_length - paint_offset ||
        !gradient_range(colr_length, paint_offset + line_offset, 3u))
        return FONT_ENGINE_INVALID_FONT;
    color_line = colr + paint_offset + line_offset;
    encoded_extend = color_line[0];
    stop_count = gradient_u16(color_line + 1u);
    stop_offset = paint_offset + line_offset + 3u;
    stop_size = is_variable ? 10u : 6u;
    if (stop_count > (colr_length - stop_offset) / stop_size)
        return FONT_ENGINE_INVALID_FONT;
    x0 = gradient_s16(paint + 4u);
    y0 = gradient_s16(paint + 6u);
    radius0 = 0u;
    radius1 = 0u;
    encoded_start = 0;
    encoded_end = 0;
    if (paint[0] == 4u || paint[0] == 5u) {
        x1 = gradient_s16(paint + 8u);
        y1 = gradient_s16(paint + 10u);
        x2 = gradient_s16(paint + 12u);
        y2 = gradient_s16(paint + 14u);
        if (is_variable) {
            double values[6];
            uint32_t coordinate;
            FontEngineStatus status;
            for (coordinate = 0u; coordinate < 6u; ++coordinate) {
                status = font_engine_colr_var_coordinate(
                    colr, colr_length, variation_store, var_index_base, coordinate,
                    gradient_s16(paint + 4u + coordinate * 2u), &values[coordinate]);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
            x0 = values[0];
            y0 = values[1];
            x1 = values[2];
            y1 = values[3];
            x2 = values[4];
            y2 = values[5];
        }
    } else if (paint[0] == 6u || paint[0] == 7u) {
        x1 = gradient_s16(paint + 10u);
        y1 = gradient_s16(paint + 12u);
        x2 = 0;
        y2 = 0;
        radius0 = gradient_u16(paint + 8u);
        radius1 = gradient_u16(paint + 14u);
        if (is_variable) {
            double values[6];
            uint32_t coordinate;
            FontEngineStatus status;
            int32_t raw[6];
            raw[0] = (int32_t)x0;
            raw[1] = (int32_t)y0;
            raw[2] = (int32_t)radius0;
            raw[3] = (int32_t)x1;
            raw[4] = (int32_t)y1;
            raw[5] = (int32_t)radius1;
            for (coordinate = 0u; coordinate < 6u; ++coordinate) {
                status =
                    font_engine_colr_var_coordinate(colr, colr_length, variation_store, var_index_base,
                                                        coordinate, raw[coordinate], &values[coordinate]);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
            x0 = values[0];
            y0 = values[1];
            radius0 = values[2];
            x1 = values[3];
            y1 = values[4];
            radius1 = values[5];
        }
    } else {
        x1 = 0;
        y1 = 0;
        x2 = 0;
        y2 = 0;
        encoded_start = gradient_s16(paint + 8u);
        encoded_end = gradient_s16(paint + 10u);
        if (is_variable) {
            double values[4];
            uint32_t coordinate;
            FontEngineStatus status;
            int32_t raw[4];
            raw[0] = (int32_t)x0;
            raw[1] = (int32_t)y0;
            raw[2] = (int32_t)encoded_start;
            raw[3] = (int32_t)encoded_end;
            for (coordinate = 0u; coordinate < 4u; ++coordinate) {
                status =
                    font_engine_colr_var_coordinate(colr, colr_length, variation_store, var_index_base,
                                                        coordinate, raw[coordinate], &values[coordinate]);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
            x0 = values[0];
            y0 = values[1];
            encoded_start = values[2];
            encoded_end = values[3];
        }
    }
    if (out_gradient == 0)
        return FONT_ENGINE_OK;
    gradient = (FontEngineColorGradient *)calloc(1u, sizeof(*gradient));
    if (gradient == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    gradient->x0 = x0;
    gradient->y0 = y0;
    gradient->x1 = x1;
    gradient->y1 = y1;
    gradient->x2 = x2;
    gradient->y2 = y2;
    gradient->format = paint[0];
    gradient->radius0 = radius0;
    gradient->radius1 = radius1;
    gradient->start_angle = ((double)encoded_start / 16384.0 + 1.0) * 180.0;
    gradient->end_angle = ((double)encoded_end / 16384.0 + 1.0) * 180.0;
    gradient->extend = (uint8_t)(encoded_extend <= 2u ? encoded_extend : 0u);
    gradient->stop_count = stop_count;
    if (stop_count != 0u) {
        if (stop_count > (uint32_t)(((size_t)-1) / sizeof(*gradient->stops))) {
            free(gradient);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        gradient->stops = (FontEngineColorGradientStop *)calloc(stop_count, sizeof(*gradient->stops));
        if (gradient->stops == 0) {
            free(gradient);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
    }
    for (index = 0u; index < stop_count; ++index) {
        const unsigned char *record = colr + stop_offset + index * stop_size;
        uint32_t color;
        double alpha;
        double encoded_offset;
        FontEngineStatus status;
        encoded_offset = gradient_s16(record);
        if (is_variable) {
            double adjusted_alpha;
            uint32_t stop_var_index = gradient_u32(record + 6u);
            FontEngineStatus variation_status;
            variation_status =
                font_engine_colr_var_coordinate(colr, colr_length, variation_store, stop_var_index, 0u,
                                                    (int32_t)encoded_offset, &encoded_offset);
            if (variation_status != FONT_ENGINE_OK) {
                font_engine_colr_gradient_free(gradient);
                return variation_status;
            }
            variation_status =
                font_engine_colr_var_coordinate(colr, colr_length, variation_store, stop_var_index, 1u,
                                                    gradient_s16(record + 4u), &adjusted_alpha);
            if (variation_status != FONT_ENGINE_OK) {
                font_engine_colr_gradient_free(gradient);
                return variation_status;
            }
            alpha = fmax(0.0, fmin(1.0, adjusted_alpha / 16384.0));
        }
        status = font_engine_sfnt_color_palette_entry(cpal, cpal_length, palette_index,
                                                          gradient_u16(record + 2u), foreground, &color);
        if (status != FONT_ENGINE_OK) {
            font_engine_colr_gradient_free(gradient);
            return status;
        }
        if (!is_variable)
            alpha = gradient_alpha(gradient_u16(record + 4u));
        alpha *= (double)(color & 0xffu) / 255.0;
        gradient->stops[index].offset = (double)encoded_offset / 16384.0;
        gradient->stops[index].alpha = alpha;
        gradient->stops[index].red = gradient_srgb_to_linear((double)((color >> 24) & 0xffu) / 255.0) * alpha;
        gradient->stops[index].green =
            gradient_srgb_to_linear((double)((color >> 16) & 0xffu) / 255.0) * alpha;
        gradient->stops[index].blue = gradient_srgb_to_linear((double)((color >> 8) & 0xffu) / 255.0) * alpha;
        gradient->stops[index].order = index;
    }
    if (stop_count > 1u)
        qsort(gradient->stops, stop_count, sizeof(*gradient->stops), gradient_stop_compare);
    *out_gradient = gradient;
    return FONT_ENGINE_OK;
}

static double gradient_extend(const FontEngineColorGradient *gradient, double offset, double minimum,
                              double maximum)
{
    double span = maximum - minimum;
    double phase;
    if (gradient->extend == 0u || (offset >= minimum && offset <= maximum))
        return offset;
    if (span <= 0.0)
        return minimum;
    if (gradient->extend == 1u) {
        phase = offset - minimum;
        phase -= floor(phase / span) * span;
        return phase == 0.0 && offset > maximum ? maximum : minimum + phase;
    }
    phase = offset - minimum;
    phase -= floor(phase / (2.0 * span)) * (2.0 * span);
    return phase <= span ? minimum + phase : maximum - (phase - span);
}

static unsigned char gradient_to_u8(double value)
{
    if (value <= 0.0)
        return 0u;
    if (value >= 1.0)
        return 255u;
    return (unsigned char)(value * 255.0 + 0.5);
}

void font_engine_colr_gradient_sample(const FontEngineColorGradient *gradient, double x, double y,
                                          unsigned char rgba[4])
{
    double offset;
    double minimum;
    double maximum;
    double alpha;
    double red;
    double green;
    double blue;
    uint32_t left;
    uint32_t right;
    double amount;
    double x0;
    double y0;
    double x1;
    double y1;
    double x2;
    double y2;
    double determinant;
    double angle;
    uint32_t index;
    if (gradient == 0 || gradient->stop_count == 0u) {
        memset(rgba, 0, 4u);
        return;
    }
    x0 = gradient->x0;
    y0 = gradient->y0;
    x1 = gradient->x1;
    y1 = gradient->y1;
    if (gradient->format == 8u || gradient->format == 9u) {
        if (x == x0 && y == y0)
            angle = 0.0;
        else
            angle = atan2(y - y0, x - x0) * (180.0 / 3.14159265358979323846);
        if (angle < 0.0)
            angle += 360.0;
        if (gradient->start_angle == gradient->end_angle) {
            if (gradient->extend != 0u) {
                memset(rgba, 0, 4u);
                return;
            }
            /* Coincident angles collapse the color line to a hard stop. */
            offset = angle < gradient->start_angle ? gradient->stops[0].offset - 1.0
                                                   : gradient->stops[gradient->stop_count - 1u].offset + 1.0;
        } else {
            offset = (angle - gradient->start_angle) / (gradient->end_angle - gradient->start_angle);
        }
    } else if (gradient->format == 6u || gradient->format == 7u) {
        if (!font_engine_colr_radial_offset(x0, y0, gradient->radius0, x1, y1, gradient->radius1, x, y,
                                                &offset)) {
            memset(rgba, 0, 4u);
            return;
        }
    } else {
        x2 = gradient->x2;
        y2 = gradient->y2;
        determinant = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (determinant == 0.0) {
            memset(rgba, 0, 4u);
            return;
        }
        offset = ((x - x0) * (y2 - y0) - (y - y0) * (x2 - x0)) / determinant;
    }
    if (gradient->stop_count == 1u) {
        left = 0u;
        right = 0u;
        amount = 0.0;
    } else {
        minimum = gradient->stops[0].offset;
        maximum = gradient->stops[gradient->stop_count - 1u].offset;
        if (minimum == maximum && gradient->extend != 0u) {
            memset(rgba, 0, 4u);
            return;
        }
        offset = gradient_extend(gradient, offset, minimum, maximum);
        if (offset < minimum) {
            left = right = 0u;
            amount = 0.0;
        } else {
            left = 0u;
            for (index = 0u; index < gradient->stop_count; ++index) {
                if (gradient->stops[index].offset <= offset)
                    left = index;
                else
                    break;
            }
            if (left + 1u >= gradient->stop_count) {
                right = left;
                amount = 0.0;
            } else {
                right = left + 1u;
                amount = (offset - gradient->stops[left].offset) /
                         (gradient->stops[right].offset - gradient->stops[left].offset);
            }
        }
    }
    alpha =
        gradient->stops[left].alpha + (gradient->stops[right].alpha - gradient->stops[left].alpha) * amount;
    red = gradient->stops[left].red + (gradient->stops[right].red - gradient->stops[left].red) * amount;
    green =
        gradient->stops[left].green + (gradient->stops[right].green - gradient->stops[left].green) * amount;
    blue = gradient->stops[left].blue + (gradient->stops[right].blue - gradient->stops[left].blue) * amount;
    if (alpha <= 0.0) {
        memset(rgba, 0, 4u);
        return;
    }
    rgba[0] = gradient_to_u8(gradient_linear_to_srgb(red / alpha));
    rgba[1] = gradient_to_u8(gradient_linear_to_srgb(green / alpha));
    rgba[2] = gradient_to_u8(gradient_linear_to_srgb(blue / alpha));
    rgba[3] = gradient_to_u8(alpha);
}
