#include "fontengine/reader/SfntFeatureVariations.h"

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int32_t read_be16_signed(const unsigned char *bytes)
{
    uint16_t value = read_be16(bytes);
    return (value & 0x8000u) != 0u ? (int32_t)value - 65536 : (int32_t)value;
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static FontEngineStatus condition_set_matches(const unsigned char *bytes, uint32_t length,
                                                 uint32_t condition_set, const double *coordinates,
                                                 uint16_t coordinate_count, int *out_matches)
{
    uint16_t count, index;
    if (!has_bytes(length, condition_set, 2u) || out_matches == 0)
        return FONT_ENGINE_INVALID_FONT;
    *out_matches = 1;
    count = read_be16(bytes + condition_set);
    if (count > (length - condition_set - 2u) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        uint32_t offset = read_be32(bytes + condition_set + 2u + (uint32_t)index * 4u);
        uint32_t condition;
        uint16_t axis;
        double minimum, maximum, coordinate;
        if (offset == 0u || offset > length - condition_set)
            return FONT_ENGINE_INVALID_FONT;
        condition = condition_set + offset;
        if (!has_bytes(length, condition, 2u))
            return FONT_ENGINE_INVALID_FONT;
        if (read_be16(bytes + condition) != 1u) {
            *out_matches = 0;
            return FONT_ENGINE_OK;
        }
        if (!has_bytes(length, condition, 8u))
            return FONT_ENGINE_INVALID_FONT;
        axis = read_be16(bytes + condition + 2u);
        if (axis >= coordinate_count) {
            *out_matches = 0;
            return FONT_ENGINE_OK;
        }
        minimum = (double)read_be16_signed(bytes + condition + 4u) / 16384.0;
        maximum = (double)read_be16_signed(bytes + condition + 6u) / 16384.0;
        coordinate = coordinates != 0 && axis < coordinate_count ? coordinates[axis] : 0.0;
        if (minimum > maximum || coordinate < minimum || coordinate > maximum)
            *out_matches = 0;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_feature_variations_select(const unsigned char *bytes, uint32_t length,
                                                       uint32_t variations, const double *coordinates,
                                                       uint16_t coordinate_count, uint32_t *out_substitution)
{
    uint32_t count, index;
    if (bytes == 0 || out_substitution == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_substitution = 0u;
    if (variations == 0u)
        return FONT_ENGINE_OK;
    if (!has_bytes(length, variations, 8u) || read_be16(bytes + variations) != 1u ||
        read_be16(bytes + variations + 2u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    count = read_be32(bytes + variations + 4u);
    if (count > (length - variations - 8u) / 8u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        uint32_t record = variations + 8u + index * 8u;
        uint32_t condition_offset = read_be32(bytes + record);
        uint32_t substitution_offset = read_be32(bytes + record + 4u);
        uint32_t condition_set, substitution;
        int matches;
        FontEngineStatus status;
        if (condition_offset > length - variations ||
            substitution_offset > length - variations)
            return FONT_ENGINE_INVALID_FONT;
        condition_set = variations + condition_offset;
        substitution = variations + substitution_offset;
        matches = 1;
        if (condition_offset != 0u) {
            status = condition_set_matches(bytes, length, condition_set, coordinates, coordinate_count, &matches);
            if (status != FONT_ENGINE_OK)
                return status;
        }
        if (!matches)
            continue;
        if (substitution_offset == 0u)
            return FONT_ENGINE_OK;
        if (!has_bytes(length, substitution, 6u))
            return FONT_ENGINE_INVALID_FONT;
        if (read_be16(bytes + substitution) != 1u || read_be16(bytes + substitution + 2u) != 0u)
            continue;
        *out_substitution = substitution;
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_feature_variation_alternate(const unsigned char *bytes, uint32_t length,
                                                         uint32_t substitution, uint16_t feature_index,
                                                         uint16_t feature_count, uint32_t *out_feature)
{
    uint32_t count, index;
    if (bytes == 0 || out_feature == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_feature = 0u;
    if (substitution == 0u)
        return FONT_ENGINE_OK;
    if (!has_bytes(length, substitution, 6u) || read_be16(bytes + substitution) != 1u ||
        read_be16(bytes + substitution + 2u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    count = read_be16(bytes + substitution + 4u);
    if (count > (length - substitution - 6u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        uint32_t record = substitution + 6u + index * 6u;
        uint16_t current_feature = read_be16(bytes + record);
        uint32_t alternate_offset = read_be32(bytes + record + 2u);
        if (current_feature >= feature_count || alternate_offset == 0u ||
            alternate_offset > length - substitution)
            return FONT_ENGINE_INVALID_FONT;
        if (current_feature == feature_index) {
            *out_feature = substitution + alternate_offset;
            return has_bytes(length, *out_feature, 4u) ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
        }
    }
    return FONT_ENGINE_OK;
}
