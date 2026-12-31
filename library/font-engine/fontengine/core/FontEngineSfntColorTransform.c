#include "fontengine/core/FontEngineSfntColorTransform.h"
#include "fontengine/core/FontEngineSfntColorVariation.h"

#include <math.h>

static uint16_t colr_transform_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int32_t colr_transform_s16(const unsigned char *bytes)
{
    uint32_t value = colr_transform_u16(bytes);
    return value >= 0x8000u ? (int32_t)value - 0x10000 : (int32_t)value;
}

static uint32_t colr_transform_u24(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
}

static uint32_t colr_transform_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int32_t colr_transform_s32(const unsigned char *bytes)
{
    uint32_t value = colr_transform_u32(bytes);
    if (value >= 0x80000000u)
        return (int32_t)(value & 0x7fffffffu) + (-2147483647 - 1);
    return (int32_t)value;
}

static int colr_transform_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static void colr_transform_identity(double matrix[6])
{
    matrix[0] = 1.0;
    matrix[1] = 0.0;
    matrix[2] = 0.0;
    matrix[3] = 1.0;
    matrix[4] = 0.0;
    matrix[5] = 0.0;
}

static int colr_transform_matrix_valid(const double matrix[6])
{
    uint32_t index;
    for (index = 0u; index < 6u; ++index)
        if (!(matrix[index] == matrix[index]) || matrix[index] < -1000000.0 || matrix[index] > 1000000.0)
            return 0;
    return 1;
}

static void colr_transform_center_matrix(double matrix[6], double center_x, double center_y)
{
    matrix[4] = center_x - matrix[0] * center_x - matrix[2] * center_y;
    matrix[5] = center_y - matrix[1] * center_x - matrix[3] * center_y;
}

static FontEngineStatus colr_transform_var_s16(const unsigned char *colr, uint32_t colr_length,
                                                  const SfntHvar *variation_store, uint32_t var_index_base,
                                                  uint32_t sequence_index, const unsigned char *value,
                                                  double *out_value)
{
    return font_engine_colr_var_coordinate(colr, colr_length, variation_store, var_index_base,
                                               sequence_index, colr_transform_s16(value), out_value);
}

FontEngineStatus font_engine_colr_transform_parse(const unsigned char *colr, uint32_t colr_length,
                                                         const SfntHvar *variation_store,
                                                         uint32_t paint_offset, uint32_t *out_child_offset,
                                                         double matrix[6])
{
    const unsigned char *paint;
    uint32_t size;
    uint32_t child_offset;
    double first;
    double second;
    double angle;
    double center_x;
    double center_y;
    if (!colr_transform_range(colr_length, paint_offset, 1u))
        return FONT_ENGINE_INVALID_FONT;
    paint = colr + paint_offset;
    colr_transform_identity(matrix);
    switch (paint[0]) {
    case 12u:
        size = 7u;
        if (!colr_transform_range(colr_length, paint_offset, size))
            return FONT_ENGINE_INVALID_FONT;
        child_offset = colr_transform_u24(paint + 1u);
        {
            uint32_t transform_offset = colr_transform_u24(paint + 4u);
            uint32_t transform_at;
            uint32_t index;
            if (transform_offset == 0u || transform_offset > colr_length - paint_offset)
                return FONT_ENGINE_INVALID_FONT;
            transform_at = paint_offset + transform_offset;
            if (!colr_transform_range(colr_length, transform_at, 24u))
                return FONT_ENGINE_INVALID_FONT;
            for (index = 0u; index < 6u; ++index) {
                uint32_t encoded = colr_transform_u32(colr + transform_at + index * 4u);
                int32_t signed_value = encoded >= 0x80000000u
                                           ? (int32_t)(encoded & 0x7fffffffu) + (-2147483647 - 1)
                                           : (int32_t)encoded;
                matrix[index] = (double)signed_value / 65536.0;
            }
        }
        break;
    case 13u:
        size = 7u;
        if (!colr_transform_range(colr_length, paint_offset, size) || variation_store == 0)
            return FONT_ENGINE_INVALID_FONT;
        child_offset = colr_transform_u24(paint + 1u);
        {
            uint32_t transform_offset = colr_transform_u24(paint + 4u);
            uint32_t transform_at;
            uint32_t var_index_base;
            uint32_t index;
            double value;
            FontEngineStatus status;
            if (transform_offset == 0u || transform_offset > colr_length - paint_offset)
                return FONT_ENGINE_INVALID_FONT;
            transform_at = paint_offset + transform_offset;
            if (!colr_transform_range(colr_length, transform_at, 28u))
                return FONT_ENGINE_INVALID_FONT;
            var_index_base = colr_transform_u32(colr + transform_at + 24u);
            for (index = 0u; index < 6u; ++index) {
                /* Fixed deltas are expressed in units of 1/65536, including translations. */
                status = font_engine_colr_var_coordinate(
                    colr, colr_length, variation_store, var_index_base, index,
                    colr_transform_s32(colr + transform_at + index * 4u), &value);
                if (status != FONT_ENGINE_OK) {
                    return status;
                }
                matrix[index] = value / 65536.0;
            }
        }
        break;
    case 14u:
        size = 8u;
        if (!colr_transform_range(colr_length, paint_offset, size))
            return FONT_ENGINE_INVALID_FONT;
        child_offset = colr_transform_u24(paint + 1u);
        matrix[4] = (double)colr_transform_s16(paint + 4u);
        matrix[5] = (double)colr_transform_s16(paint + 6u);
        break;
    case 15u:
    case 17u:
    case 19u:
    case 21u:
    case 23u:
    case 25u:
    case 27u:
    case 29u:
    case 31u:
        if (variation_store == 0)
            return FONT_ENGINE_INVALID_FONT;
        if (!colr_transform_range(colr_length, paint_offset, 4u))
            return FONT_ENGINE_INVALID_FONT;
        child_offset = colr_transform_u24(paint + 1u);
        {
            uint32_t var_index_base;
            double values[4];
            FontEngineStatus status;
            if (paint[0] == 15u || paint[0] == 17u || paint[0] == 29u) {
                size = 12u;
                if (!colr_transform_range(colr_length, paint_offset, size))
                    return FONT_ENGINE_INVALID_FONT;
                var_index_base = colr_transform_u32(paint + 8u);
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 0u,
                                                paint + 4u, &values[0]);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 1u,
                                                paint + 6u, &values[1]);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (paint[0] == 15u) {
                    matrix[4] = values[0];
                    matrix[5] = values[1];
                } else if (paint[0] == 17u) {
                    matrix[0] = (double)values[0] / 16384.0;
                    matrix[3] = (double)values[1] / 16384.0;
                } else {
                    first = (double)values[0] * 3.14159265358979323846 / 16384.0;
                    second = (double)values[1] * 3.14159265358979323846 / 16384.0;
                    matrix[2] = -tan(first);
                    matrix[1] = tan(second);
                }
            } else if (paint[0] == 19u || paint[0] == 31u) {
                size = 16u;
                if (!colr_transform_range(colr_length, paint_offset, size))
                    return FONT_ENGINE_INVALID_FONT;
                var_index_base = colr_transform_u32(paint + 12u);
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 0u,
                                                paint + 4u, &values[0]);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 1u,
                                                paint + 6u, &values[1]);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 2u,
                                                paint + 8u, &values[2]);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 3u,
                                                paint + 10u, &values[3]);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (paint[0] == 19u) {
                    matrix[0] = (double)values[0] / 16384.0;
                    matrix[3] = (double)values[1] / 16384.0;
                    colr_transform_center_matrix(matrix, values[2], values[3]);
                } else {
                    first = (double)values[0] * 3.14159265358979323846 / 16384.0;
                    second = (double)values[1] * 3.14159265358979323846 / 16384.0;
                    matrix[2] = -tan(first);
                    matrix[1] = tan(second);
                    colr_transform_center_matrix(matrix, values[2], values[3]);
                }
            } else if (paint[0] == 21u || paint[0] == 25u) {
                size = 10u;
                if (!colr_transform_range(colr_length, paint_offset, size))
                    return FONT_ENGINE_INVALID_FONT;
                var_index_base = colr_transform_u32(paint + 6u);
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 0u,
                                                paint + 4u, &values[0]);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (paint[0] == 21u) {
                    matrix[0] = (double)values[0] / 16384.0;
                    matrix[3] = matrix[0];
                } else {
                    angle = (double)values[0] * 3.14159265358979323846 / 16384.0;
                    matrix[0] = cos(angle);
                    matrix[1] = sin(angle);
                    matrix[2] = -matrix[1];
                    matrix[3] = matrix[0];
                }
            } else if (paint[0] == 23u || paint[0] == 27u) {
                size = 14u;
                if (!colr_transform_range(colr_length, paint_offset, size))
                    return FONT_ENGINE_INVALID_FONT;
                var_index_base = colr_transform_u32(paint + 10u);
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 0u,
                                                paint + 4u, &values[0]);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 1u,
                                                paint + 6u, &values[1]);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = colr_transform_var_s16(colr, colr_length, variation_store, var_index_base, 2u,
                                                paint + 8u, &values[2]);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (paint[0] == 23u) {
                    matrix[0] = (double)values[0] / 16384.0;
                    matrix[3] = matrix[0];
                } else {
                    angle = (double)values[0] * 3.14159265358979323846 / 16384.0;
                    matrix[0] = cos(angle);
                    matrix[1] = sin(angle);
                    matrix[2] = -matrix[1];
                    matrix[3] = matrix[0];
                }
                colr_transform_center_matrix(matrix, values[1], values[2]);
            }
        }
        break;
    case 16u:
    case 18u:
    case 20u:
    case 22u:
    case 24u:
    case 26u:
    case 28u:
    case 30u:
        size = paint[0] == 16u                      ? 8u
               : paint[0] == 18u || paint[0] == 30u ? 12u
               : paint[0] == 20u || paint[0] == 24u ? 6u
               : paint[0] == 22u || paint[0] == 26u ? 10u
               : paint[0] == 28u                    ? 8u
                                                    : 12u;
        if (!colr_transform_range(colr_length, paint_offset, size))
            return FONT_ENGINE_INVALID_FONT;
        child_offset = colr_transform_u24(paint + 1u);
        if (paint[0] == 16u || paint[0] == 18u || paint[0] == 20u || paint[0] == 22u) {
            first = (double)colr_transform_s16(paint + 4u) / 16384.0;
            second =
                paint[0] == 20u || paint[0] == 22u ? first : (double)colr_transform_s16(paint + 6u) / 16384.0;
            matrix[0] = first;
            matrix[3] = second;
            if (paint[0] == 18u || paint[0] == 22u) {
                center_x = (double)colr_transform_s16(paint + (paint[0] == 18u ? 8u : 6u));
                center_y = (double)colr_transform_s16(paint + (paint[0] == 18u ? 10u : 8u));
                colr_transform_center_matrix(matrix, center_x, center_y);
            }
        } else if (paint[0] == 24u || paint[0] == 26u) {
            angle = (double)colr_transform_s16(paint + 4u) * 3.14159265358979323846 / 16384.0;
            matrix[0] = cos(angle);
            matrix[1] = sin(angle);
            matrix[2] = -matrix[1];
            matrix[3] = matrix[0];
            if (paint[0] == 26u) {
                center_x = (double)colr_transform_s16(paint + 6u);
                center_y = (double)colr_transform_s16(paint + 8u);
                colr_transform_center_matrix(matrix, center_x, center_y);
            }
        } else {
            first = (double)colr_transform_s16(paint + 4u) * 3.14159265358979323846 / 16384.0;
            second = (double)colr_transform_s16(paint + 6u) * 3.14159265358979323846 / 16384.0;
            matrix[2] = -tan(first);
            matrix[1] = tan(second);
            if (paint[0] == 30u) {
                center_x = (double)colr_transform_s16(paint + 8u);
                center_y = (double)colr_transform_s16(paint + 10u);
                colr_transform_center_matrix(matrix, center_x, center_y);
            }
        }
        break;
    default:
        return FONT_ENGINE_UNSUPPORTED;
    }
    if (child_offset == 0u || child_offset > colr_length - paint_offset ||
        !colr_transform_range(colr_length, paint_offset + child_offset, 1u) ||
        !colr_transform_matrix_valid(matrix)) {
        return FONT_ENGINE_INVALID_FONT;
    }
    *out_child_offset = paint_offset + child_offset;
    return FONT_ENGINE_OK;
}
