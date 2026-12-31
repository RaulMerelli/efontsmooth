#include "fontengine/core/FontEngineInternal.h"

#include <float.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define FONT_ENGINE_MAX_OVERRIDE_RANGES 65536u

static int range_compare(const void *left, const void *right)
{
    const FontEngineCodepointRange *a = (const FontEngineCodepointRange *)left;
    const FontEngineCodepointRange *b = (const FontEngineCodepointRange *)right;
    if (a->first_codepoint < b->first_codepoint)
        return -1;
    if (a->first_codepoint > b->first_codepoint)
        return 1;
    if (a->last_codepoint < b->last_codepoint)
        return -1;
    if (a->last_codepoint > b->last_codepoint)
        return 1;
    return 0;
}

static int valid_family(const uint16_t *family, uint32_t length)
{
    uint32_t index;
    if (family == 0 || length == 0u || length > FONT_ENGINE_READER_NAME_CAPACITY)
        return 0;
    for (index = 0u; index < length; ++index) {
        uint16_t value = family[index];
        if (value == 0u)
            return 0;
        if (value >= 0xd800u && value <= 0xdbffu) {
            if (index + 1u >= length || family[index + 1u] < 0xdc00u || family[index + 1u] > 0xdfffu)
                return 0;
            ++index;
        } else if (value >= 0xdc00u && value <= 0xdfffu) {
            return 0;
        }
    }
    return 1;
}

static int finite_number(double value)
{
    return value >= -DBL_MAX && value <= DBL_MAX;
}

static FontEngineStatus validate_properties(const FontEngineFaceProperties *properties)
{
    uint32_t index;
    if (properties == 0 || properties->struct_size < (uint32_t)sizeof(*properties) ||
        properties->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((properties->flags & ~(FONT_ENGINE_FACE_HAS_FAMILY | FONT_ENGINE_FACE_HAS_WEIGHT_RANGE |
                               FONT_ENGINE_FACE_HAS_WIDTH_RANGE | FONT_ENGINE_FACE_HAS_STYLE |
                               FONT_ENGINE_FACE_HAS_CODEPOINT_RANGES)) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if ((properties->flags & FONT_ENGINE_FACE_HAS_FAMILY) != 0u &&
        !valid_family(properties->family, properties->family_length))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((properties->flags & FONT_ENGINE_FACE_HAS_WEIGHT_RANGE) != 0u &&
        (properties->weight_min == 0u || properties->weight_max > 1000u ||
         properties->weight_min > properties->weight_max))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((properties->flags & FONT_ENGINE_FACE_HAS_WIDTH_RANGE) != 0u &&
        (!finite_number(properties->width_min) || !finite_number(properties->width_max) ||
         properties->width_min <= 0.0 || properties->width_min > properties->width_max))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((properties->flags & FONT_ENGINE_FACE_HAS_STYLE) != 0u) {
        if ((int)properties->style < (int)FONT_ENGINE_STYLE_NORMAL ||
            properties->style > FONT_ENGINE_STYLE_OBLIQUE ||
            !finite_number(properties->oblique_min_degrees) ||
            !finite_number(properties->oblique_max_degrees) ||
            properties->oblique_min_degrees > properties->oblique_max_degrees ||
            properties->oblique_min_degrees < -90.0 || properties->oblique_max_degrees > 90.0 ||
            (properties->style != FONT_ENGINE_STYLE_OBLIQUE &&
             (properties->oblique_min_degrees != 0.0 || properties->oblique_max_degrees != 0.0)))
            return FONT_ENGINE_INVALID_ARGUMENT;
    }
    if ((properties->flags & FONT_ENGINE_FACE_HAS_CODEPOINT_RANGES) != 0u) {
        if (properties->codepoint_ranges == 0 || properties->codepoint_range_count == 0u ||
            properties->codepoint_range_count > FONT_ENGINE_MAX_OVERRIDE_RANGES)
            return FONT_ENGINE_INVALID_ARGUMENT;
        for (index = 0u; index < properties->codepoint_range_count; ++index) {
            const FontEngineCodepointRange *range = &properties->codepoint_ranges[index];
            if (range->first_codepoint > range->last_codepoint || range->last_codepoint > 0x10ffffu ||
                (range->first_codepoint <= 0xdfffu && range->last_codepoint >= 0xd800u))
                return FONT_ENGINE_INVALID_ARGUMENT;
        }
    }
    return FONT_ENGINE_OK;
}

void font_engine_clear_face_properties(FontEngineCachedFace *face)
{
    if (face == 0)
        return;
    free(face->codepoint_ranges);
    face->codepoint_ranges = 0;
    face->codepoint_range_count = 0u;
    face->property_flags = 0u;
    face->weight_min = 0u;
    face->weight_max = 0u;
    face->width_min = 0.0;
    face->width_max = 0.0;
    face->property_style = FONT_ENGINE_STYLE_NORMAL;
    face->oblique_min_degrees = 0.0;
    face->oblique_max_degrees = 0.0;
    face->override_family_length = 0u;
}

static void normalize_ranges(FontEngineCodepointRange *ranges, uint32_t *count)
{
    uint32_t read_index;
    uint32_t write_index;
    qsort(ranges, (size_t)*count, sizeof(*ranges), range_compare);
    write_index = 0u;
    for (read_index = 0u; read_index < *count; ++read_index) {
        FontEngineCodepointRange *last;
        if (write_index == 0u) {
            ranges[write_index++] = ranges[read_index];
            continue;
        }
        last = &ranges[write_index - 1u];
        if (ranges[read_index].first_codepoint <= last->last_codepoint ||
            (last->last_codepoint < 0x10ffffu &&
             ranges[read_index].first_codepoint == last->last_codepoint + 1u)) {
            if (ranges[read_index].last_codepoint > last->last_codepoint)
                last->last_codepoint = ranges[read_index].last_codepoint;
        } else {
            ranges[write_index++] = ranges[read_index];
        }
    }
    *count = write_index;
}

FontEngineStatus font_engine_set_face_properties(FontEngine *engine, uint64_t identity,
                                                        uint32_t face_index,
                                                        const FontEngineFaceProperties *properties)
{
    uint32_t face_count;
    uint32_t index;
    uint32_t range_count;
    FontEngineCodepointRange *ranges = 0;
    FontEngineCachedFace *face;
    FontEngineStatus status;

    status = validate_properties(properties);
    if (status != FONT_ENGINE_OK)
        return status;
    if (engine == 0 || identity == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = font_engine_core_source_face_count(engine, identity, &face_count);
    if (status != FONT_ENGINE_OK)
        return status;
    if (face_index >= face_count)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < engine->face_count_size; ++index) {
        if (engine->face_counts[index].source_identity == identity)
            break;
    }
    if (index == engine->face_count_size)
        return FONT_ENGINE_NOT_FOUND;
    face = &engine->face_counts[index].faces[face_index];
    range_count = 0u;
    if ((properties->flags & FONT_ENGINE_FACE_HAS_CODEPOINT_RANGES) != 0u) {
        range_count = properties->codepoint_range_count;
        if (range_count > (uint32_t)(((size_t)-1) / sizeof(*ranges)))
            return FONT_ENGINE_OUT_OF_MEMORY;
        ranges = (FontEngineCodepointRange *)malloc((size_t)range_count * sizeof(*ranges));
        if (ranges == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        memcpy(ranges, properties->codepoint_ranges, (size_t)range_count * sizeof(*ranges));
        normalize_ranges(ranges, &range_count);
    }

    font_engine_clear_face_properties(face);
    face->property_flags = properties->flags;
    if ((properties->flags & FONT_ENGINE_FACE_HAS_FAMILY) != 0u) {
        face->override_family_length = (uint16_t)properties->family_length;
        memcpy(face->override_family, properties->family,
               (size_t)properties->family_length * sizeof(*properties->family));
    }
    if ((properties->flags & FONT_ENGINE_FACE_HAS_WEIGHT_RANGE) != 0u) {
        face->weight_min = properties->weight_min;
        face->weight_max = properties->weight_max;
    }
    if ((properties->flags & FONT_ENGINE_FACE_HAS_WIDTH_RANGE) != 0u) {
        face->width_min = properties->width_min;
        face->width_max = properties->width_max;
    }
    if ((properties->flags & FONT_ENGINE_FACE_HAS_STYLE) != 0u) {
        face->property_style = properties->style;
        face->oblique_min_degrees = properties->oblique_min_degrees;
        face->oblique_max_degrees = properties->oblique_max_degrees;
    }
    face->codepoint_ranges = ranges;
    face->codepoint_range_count = range_count;
    return FONT_ENGINE_OK;
}
