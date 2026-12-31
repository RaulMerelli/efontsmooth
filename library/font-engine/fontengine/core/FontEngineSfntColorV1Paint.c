#include "fontengine/core/FontEngineSfntColorV1Paint.h"
#include "fontengine/core/FontEngineSfntColorVariation.h"
#include "fontengine/core/FontEngineSfntColorTransform.h"

#include <math.h>
#include <string.h>

#define FE_COLR_V1_DEPTH_LIMIT 32u

static uint16_t colr_paint_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int32_t colr_paint_s16(const unsigned char *bytes)
{
    uint32_t value = colr_paint_u16(bytes);
    return value >= 0x8000u ? (int32_t)value - 0x10000 : (int32_t)value;
}

static uint32_t colr_paint_u24(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
}

static uint32_t colr_paint_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int colr_paint_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static FontEngineStatus colr_paint_append_operation(ColrV1Layer *layers, uint32_t capacity,
                                                       uint32_t *count, uint32_t operation,
                                                       uint32_t composite_mode)
{
    if (*count >= capacity)
        return FONT_ENGINE_INVALID_FONT;
    if (layers != 0) {
        memset(&layers[*count], 0, sizeof(layers[*count]));
        layers[*count].operation = operation;
        layers[*count].composite_mode = composite_mode;
    }
    ++*count;
    return FONT_ENGINE_OK;
}

static int colr_paint_matrix_valid(const double matrix[6])
{
    uint32_t index;
    for (index = 0u; index < 6u; ++index)
        if (!(matrix[index] == matrix[index]) || matrix[index] < -1000000.0 || matrix[index] > 1000000.0)
            return 0;
    return 1;
}

static void colr_paint_compose(const double parent[6], const double child[6], double result[6])
{
    result[0] = parent[0] * child[0] + parent[2] * child[1];
    result[1] = parent[1] * child[0] + parent[3] * child[1];
    result[2] = parent[0] * child[2] + parent[2] * child[3];
    result[3] = parent[1] * child[2] + parent[3] * child[3];
    result[4] = parent[0] * child[4] + parent[2] * child[5] + parent[4];
    result[5] = parent[1] * child[4] + parent[3] * child[5] + parent[5];
}

static FontEngineStatus
colr_paint_collect_node(const unsigned char *colr, uint32_t colr_length, const unsigned char *cpal,
                        uint32_t cpal_length, const SfntHvar *variation_store, uint32_t layer_list_offset,
                        uint32_t paint_offset, uint32_t palette_index, uint32_t foreground,
                        ColrV1Layer *layers, uint32_t layer_capacity, uint32_t *layer_count,
                        uint16_t *glyph_path, uint32_t path_count, uint32_t depth, const double transform[6]);

static FontEngineStatus colr_paint_add(const unsigned char *colr, uint32_t colr_length,
                                          const unsigned char *cpal, uint32_t cpal_length,
                                          const SfntHvar *variation_store, uint32_t paint_offset,
                                          uint32_t palette_index, uint32_t foreground,
                                          const double transform[6], ColrV1Layer *layers,
                                          uint32_t layer_capacity, uint32_t *layer_count)
{
    const unsigned char *paint;
    const unsigned char *fill;
    uint32_t child_offset;
    uint16_t glyph_id;
    uint16_t palette_entry;
    uint16_t alpha;
    uint32_t color;
    FontEngineColorGradient *gradient = 0;
    FontEngineStatus status;
    if (!colr_paint_range(colr_length, paint_offset, 6u))
        return FONT_ENGINE_INVALID_FONT;
    paint = colr + paint_offset;
    if (paint[0] != 10u)
        return FONT_ENGINE_UNSUPPORTED;
    child_offset = colr_paint_u24(paint + 1u);
    glyph_id = colr_paint_u16(paint + 4u);
    if (child_offset == 0u || child_offset > colr_length - paint_offset ||
        !colr_paint_range(colr_length, paint_offset + child_offset, 1u))
        return FONT_ENGINE_INVALID_FONT;
    fill = colr + paint_offset + child_offset;
    if (fill[0] != 2u && fill[0] != 3u && (fill[0] < 4u || fill[0] > 9u))
        return FONT_ENGINE_UNSUPPORTED;
    if (*layer_count >= layer_capacity)
        return FONT_ENGINE_INVALID_FONT;
    if (fill[0] == 2u || fill[0] == 3u) {
        int32_t alpha_value;
        uint32_t fill_size = fill[0] == 3u ? 9u : 5u;
        if (!colr_paint_range(colr_length, paint_offset + child_offset, fill_size))
            return FONT_ENGINE_INVALID_FONT;
        palette_entry = colr_paint_u16(fill + 1u);
        alpha = colr_paint_u16(fill + 3u);
        alpha_value = alpha >= 0x8000u ? (int32_t)alpha - 0x10000 : alpha;
        if (fill[0] == 3u) {
            status =
                font_engine_colr_var_value(colr, colr_length, variation_store, colr_paint_u32(fill + 5u),
                                               0u, alpha_value, 0, 0x4000, &alpha_value);
            if (status != FONT_ENGINE_OK)
                return status;
        } else {
            if (alpha_value < 0)
                alpha_value = 0;
            if (alpha_value > 0x4000)
                alpha_value = 0x4000;
        }
        status = font_engine_sfnt_color_palette_entry(cpal, cpal_length, palette_index, palette_entry,
                                                          foreground, &color);
        if (status != FONT_ENGINE_OK)
            return status;
        color = (color & 0xffffff00u) | ((((color & 0xffu) * (uint32_t)alpha_value) + 0x2000u) >> 14);
    } else {
        status = font_engine_colr_gradient_parse(colr, colr_length, cpal, cpal_length, variation_store,
                                                     palette_index, foreground, paint_offset + child_offset,
                                                     layers == 0 ? 0 : &gradient);
        if (status != FONT_ENGINE_OK)
            return status;
        color = 0xffffffffu;
    }
    if (layers != 0) {
        uint32_t index;
        layers[*layer_count].glyph_id = glyph_id;
        layers[*layer_count].rgba = color;
        layers[*layer_count].gradient = gradient;
        for (index = 0u; index < 6u; ++index)
            layers[*layer_count].transform[index] = transform[index];
    }
    ++*layer_count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus colr_paint_add_fill(const unsigned char *colr, uint32_t colr_length,
                                               const unsigned char *cpal, uint32_t cpal_length,
                                               const SfntHvar *variation_store, uint32_t paint_offset,
                                               uint32_t palette_index, uint32_t foreground,
                                               const double transform[6], ColrV1Layer *layers,
                                               uint32_t layer_capacity, uint32_t *layer_count)
{
    const unsigned char *paint;
    uint32_t rgba;
    uint32_t fill_size;
    FontEngineColorGradient *gradient = 0;
    FontEngineStatus status;
    if (!colr_paint_range(colr_length, paint_offset, 1u))
        return FONT_ENGINE_INVALID_FONT;
    paint = colr + paint_offset;
    if (paint[0] == 2u || paint[0] == 3u) {
        uint16_t palette_entry;
        uint16_t alpha;
        int32_t alpha_value;
        fill_size = paint[0] == 3u ? 9u : 5u;
        if (!colr_paint_range(colr_length, paint_offset, fill_size))
            return FONT_ENGINE_INVALID_FONT;
        palette_entry = colr_paint_u16(paint + 1u);
        alpha = colr_paint_u16(paint + 3u);
        alpha_value = alpha >= 0x8000u ? (int32_t)alpha - 0x10000 : alpha;
        if (paint[0] == 3u) {
            status =
                font_engine_colr_var_value(colr, colr_length, variation_store, colr_paint_u32(paint + 5u),
                                               0u, alpha_value, 0, 0x4000, &alpha_value);
            if (status != FONT_ENGINE_OK)
                return status;
        } else {
            if (alpha_value < 0)
                alpha_value = 0;
            if (alpha_value > 0x4000)
                alpha_value = 0x4000;
        }
        status = font_engine_sfnt_color_palette_entry(cpal, cpal_length, palette_index, palette_entry,
                                                          foreground, &rgba);
        if (status != FONT_ENGINE_OK)
            return status;
        rgba = (rgba & 0xffffff00u) | ((((rgba & 0xffu) * (uint32_t)alpha_value) + 0x2000u) >> 14);
    } else if (paint[0] >= 4u && paint[0] <= 9u) {
        status = font_engine_colr_gradient_parse(colr, colr_length, cpal, cpal_length, variation_store,
                                                     palette_index, foreground, paint_offset,
                                                     layers == 0 ? 0 : &gradient);
        if (status != FONT_ENGINE_OK)
            return status;
        rgba = 0xffffffffu;
    } else
        return FONT_ENGINE_UNSUPPORTED;
    if (*layer_count >= layer_capacity) {
        font_engine_colr_gradient_free(gradient);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (layers != 0) {
        uint32_t index;
        memset(&layers[*layer_count], 0, sizeof(layers[*layer_count]));
        layers[*layer_count].operation = FE_COLR_V1_OPERATION_FILL;
        layers[*layer_count].rgba = rgba;
        layers[*layer_count].gradient = gradient;
        for (index = 0u; index < 6u; ++index)
            layers[*layer_count].transform[index] = transform[index];
    }
    ++*layer_count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus colr_paint_find_base(const unsigned char *colr, uint32_t colr_length,
                                                uint32_t base_list_offset, uint32_t glyph_id,
                                                uint32_t *out_paint_offset)
{
    uint32_t base_count;
    uint32_t low;
    uint32_t high;
    uint32_t base_index;
    uint32_t records;
    if (base_list_offset == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (!colr_paint_range(colr_length, base_list_offset, 4u))
        return FONT_ENGINE_INVALID_FONT;
    base_count = colr_paint_u32(colr + base_list_offset);
    if (base_count > (colr_length - base_list_offset - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    records = base_list_offset + 4u;
    low = 0u;
    high = base_count;
    base_index = base_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        uint16_t candidate = colr_paint_u16(colr + records + middle * 6u);
        if (candidate == glyph_id) {
            base_index = middle;
            break;
        }
        if (candidate < glyph_id)
            low = middle + 1u;
        else
            high = middle;
    }
    if (base_index == base_count)
        return FONT_ENGINE_NOT_FOUND;
    *out_paint_offset = colr_paint_u32(colr + records + base_index * 6u + 2u);
    if (*out_paint_offset > colr_length - base_list_offset ||
        !colr_paint_range(colr_length, base_list_offset + *out_paint_offset, 1u))
        return FONT_ENGINE_INVALID_FONT;
    *out_paint_offset += base_list_offset;
    return FONT_ENGINE_OK;
}

static FontEngineStatus
colr_paint_collect_node(const unsigned char *colr, uint32_t colr_length, const unsigned char *cpal,
                        uint32_t cpal_length, const SfntHvar *variation_store, uint32_t layer_list_offset,
                        uint32_t paint_offset, uint32_t palette_index, uint32_t foreground,
                        ColrV1Layer *layers, uint32_t layer_capacity, uint32_t *layer_count,
                        uint16_t *glyph_path, uint32_t path_count, uint32_t depth, const double transform[6])
{
    const unsigned char *paint;
    if (depth >= FE_COLR_V1_DEPTH_LIMIT || !colr_paint_range(colr_length, paint_offset, 1u))
        return FONT_ENGINE_INVALID_FONT;
    paint = colr + paint_offset;
    if (paint[0] == 10u) {
        uint32_t child_offset;
        uint16_t glyph_id;
        uint32_t child_paint;
        FontEngineStatus status;
        if (!colr_paint_range(colr_length, paint_offset, 6u))
            return FONT_ENGINE_INVALID_FONT;
        child_offset = colr_paint_u24(paint + 1u);
        glyph_id = colr_paint_u16(paint + 4u);
        if (child_offset == 0u || child_offset > colr_length - paint_offset ||
            !colr_paint_range(colr_length, paint_offset + child_offset, 1u))
            return FONT_ENGINE_INVALID_FONT;
        child_paint = paint_offset + child_offset;
        if ((colr[child_paint] >= 2u && colr[child_paint] <= 9u) || depth + 1u >= FE_COLR_V1_DEPTH_LIMIT)
            return colr_paint_add(colr, colr_length, cpal, cpal_length, variation_store, paint_offset,
                                  palette_index, foreground, transform, layers, layer_capacity, layer_count);
        status = colr_paint_append_operation(layers, layer_capacity, layer_count,
                                             FE_COLR_V1_OPERATION_BEGIN_MASK, 0u);
        if (status != FONT_ENGINE_OK)
            return status;
        if (layers != 0) {
            uint32_t index;
            layers[*layer_count - 1u].glyph_id = glyph_id;
            for (index = 0u; index < 6u; ++index)
                layers[*layer_count - 1u].transform[index] = transform[index];
        }
        status =
            colr_paint_collect_node(colr, colr_length, cpal, cpal_length, variation_store, layer_list_offset,
                                    child_paint, palette_index, foreground, layers, layer_capacity,
                                    layer_count, glyph_path, path_count, depth + 1u, transform);
        if (status != FONT_ENGINE_OK)
            return status;
        status = colr_paint_append_operation(layers, layer_capacity, layer_count,
                                             FE_COLR_V1_OPERATION_END_MASK, 0u);
        if (status != FONT_ENGINE_OK)
            return status;
        if (layers != 0) {
            layers[*layer_count - 1u].glyph_id = glyph_id;
            memcpy(layers[*layer_count - 1u].transform, transform,
                   sizeof(layers[*layer_count - 1u].transform));
        }
        return FONT_ENGINE_OK;
    }
    if ((paint[0] >= 2u && paint[0] <= 9u))
        return colr_paint_add_fill(colr, colr_length, cpal, cpal_length, variation_store, paint_offset,
                                   palette_index, foreground, transform, layers, layer_capacity, layer_count);
    if (paint[0] == 1u) {
        uint32_t count;
        uint32_t first;
        uint32_t available;
        uint32_t index;
        if (layer_list_offset == 0u || !colr_paint_range(colr_length, paint_offset, 6u) ||
            !colr_paint_range(colr_length, layer_list_offset, 4u))
            return FONT_ENGINE_INVALID_FONT;
        count = paint[1];
        first = colr_paint_u32(paint + 2u);
        available = colr_paint_u32(colr + layer_list_offset);
        if (available > (colr_length - layer_list_offset - 4u) / 4u || first > available ||
            count > available - first)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index) {
            uint32_t relative = colr_paint_u32(colr + layer_list_offset + 4u + (first + index) * 4u);
            uint32_t child;
            FontEngineStatus status;
            if (relative > colr_length - layer_list_offset ||
                !colr_paint_range(colr_length, layer_list_offset + relative, 1u))
                return FONT_ENGINE_INVALID_FONT;
            child = layer_list_offset + relative;
            status = colr_paint_collect_node(colr, colr_length, cpal, cpal_length, variation_store,
                                             layer_list_offset, child, palette_index, foreground, layers,
                                             layer_capacity, layer_count, glyph_path, path_count, depth + 1u,
                                             transform);
            if (status != FONT_ENGINE_OK)
                return status;
        }
        return count == 0u ? FONT_ENGINE_INVALID_FONT : FONT_ENGINE_OK;
    }
    if (paint[0] == 11u) {
        uint32_t target;
        uint32_t target_paint;
        uint32_t index;
        FontEngineStatus status;
        if (!colr_paint_range(colr_length, paint_offset, 3u))
            return FONT_ENGINE_INVALID_FONT;
        target = colr_paint_u16(paint + 1u);
        for (index = 0u; index < path_count; ++index)
            if (glyph_path[index] == target)
                return FONT_ENGINE_INVALID_FONT;
        if (path_count >= FE_COLR_V1_DEPTH_LIMIT)
            return FONT_ENGINE_INVALID_FONT;
        status = colr_paint_find_base(colr, colr_length, colr_paint_u32(colr + 14u), target, &target_paint);
        if (status != FONT_ENGINE_OK)
            return status == FONT_ENGINE_NOT_FOUND ? FONT_ENGINE_INVALID_FONT : status;
        glyph_path[path_count] = (uint16_t)target;
        return colr_paint_collect_node(colr, colr_length, cpal, cpal_length, variation_store,
                                       layer_list_offset, target_paint, palette_index, foreground, layers,
                                       layer_capacity, layer_count, glyph_path, path_count + 1u, depth + 1u,
                                       transform);
    }
    if (paint[0] == 32u) {
        uint32_t source_offset;
        uint32_t backdrop_offset;
        uint32_t mode;
        FontEngineStatus status;
        if (!colr_paint_range(colr_length, paint_offset, 8u))
            return FONT_ENGINE_INVALID_FONT;
        source_offset = colr_paint_u24(paint + 1u);
        mode = paint[4u];
        backdrop_offset = colr_paint_u24(paint + 5u);
        if (source_offset == 0u || source_offset > colr_length - paint_offset || backdrop_offset == 0u ||
            backdrop_offset > colr_length - paint_offset ||
            !colr_paint_range(colr_length, paint_offset + source_offset, 1u) ||
            !colr_paint_range(colr_length, paint_offset + backdrop_offset, 1u))
            return FONT_ENGINE_INVALID_FONT;
        if (mode > 27u)
            mode = 0u;
        status = colr_paint_append_operation(layers, layer_capacity, layer_count,
                                             FE_COLR_V1_OPERATION_BEGIN_GROUP, 0u);
        if (status != FONT_ENGINE_OK)
            return status;
        status = colr_paint_collect_node(colr, colr_length, cpal, cpal_length, variation_store,
                                         layer_list_offset, paint_offset + backdrop_offset, palette_index,
                                         foreground, layers, layer_capacity, layer_count, glyph_path,
                                         path_count, depth + 1u, transform);
        if (status != FONT_ENGINE_OK)
            return status;
        status = colr_paint_append_operation(layers, layer_capacity, layer_count,
                                             FE_COLR_V1_OPERATION_END_GROUP, 0u);
        if (status != FONT_ENGINE_OK)
            return status;
        status = colr_paint_append_operation(layers, layer_capacity, layer_count,
                                             FE_COLR_V1_OPERATION_BEGIN_GROUP, 0u);
        if (status != FONT_ENGINE_OK)
            return status;
        status = colr_paint_collect_node(colr, colr_length, cpal, cpal_length, variation_store,
                                         layer_list_offset, paint_offset + source_offset, palette_index,
                                         foreground, layers, layer_capacity, layer_count, glyph_path,
                                         path_count, depth + 1u, transform);
        if (status != FONT_ENGINE_OK)
            return status;
        status = colr_paint_append_operation(layers, layer_capacity, layer_count,
                                             FE_COLR_V1_OPERATION_END_GROUP, 0u);
        if (status != FONT_ENGINE_OK)
            return status;
        return colr_paint_append_operation(layers, layer_capacity, layer_count,
                                           FE_COLR_V1_OPERATION_COMPOSITE, mode);
    }
    if (paint[0] >= 12u && paint[0] <= 31u) {
        uint32_t child;
        double local[6];
        double combined[6];
        FontEngineStatus status = font_engine_colr_transform_parse(colr, colr_length, variation_store,
                                                                          paint_offset, &child, local);
        if (status != FONT_ENGINE_OK)
            return status;
        colr_paint_compose(transform, local, combined);
        if (!colr_paint_matrix_valid(combined))
            return FONT_ENGINE_INVALID_FONT;
        return colr_paint_collect_node(
            colr, colr_length, cpal, cpal_length, variation_store, layer_list_offset, child, palette_index,
            foreground, layers, layer_capacity, layer_count, glyph_path, path_count, depth + 1u, combined);
    }
    return FONT_ENGINE_UNSUPPORTED;
}

FontEngineStatus font_engine_colr_v1_collect(const unsigned char *colr, uint32_t colr_length,
                                                    const unsigned char *cpal, uint32_t cpal_length,
                                                    const SfntHvar *variation_store, uint32_t glyph_id,
                                                    uint32_t palette_index, uint32_t foreground,
                                                    ColrV1Layer *layers, uint32_t layer_capacity,
                                                    uint32_t *layer_count)
{
    uint32_t layer_list_offset;
    uint32_t paint_offset;
    uint16_t glyph_path[FE_COLR_V1_DEPTH_LIMIT];
    double transform[6];
    FontEngineStatus status;
    if (colr == 0 || layer_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!colr_paint_range(colr_length, 0u, 34u))
        return FONT_ENGINE_INVALID_FONT;
    layer_list_offset = colr_paint_u32(colr + 18u);
    status = colr_paint_find_base(colr, colr_length, colr_paint_u32(colr + 14u), glyph_id, &paint_offset);
    if (status != FONT_ENGINE_OK)
        return status;
    if (glyph_id > 0xffffu)
        return FONT_ENGINE_NOT_FOUND;
    glyph_path[0] = (uint16_t)glyph_id;
    transform[0] = 1.0;
    transform[1] = 0.0;
    transform[2] = 0.0;
    transform[3] = 1.0;
    transform[4] = 0.0;
    transform[5] = 0.0;
    return colr_paint_collect_node(colr, colr_length, cpal, cpal_length, variation_store, layer_list_offset,
                                   paint_offset, palette_index, foreground, layers, layer_capacity,
                                   layer_count, glyph_path, 1u, 0u, transform);
}
