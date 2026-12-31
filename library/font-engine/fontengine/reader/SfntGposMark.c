#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGposNested.h"
#include "fontengine/reader/SfntGposFlags.h"

#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static FontEngineStatus coverage_index(const unsigned char *bytes, uint32_t length, uint32_t offset,
                                          uint32_t glyph, uint32_t *out_index)
{
    uint16_t format, count;
    uint32_t index;
    *out_index = 0xffffffffu;
    if (!has_bytes(length, offset, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + offset);
    count = read_be16(bytes + offset + 2u);
    if (format == 1u) {
        if (count > (length - offset - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index) {
            if (read_be16(bytes + offset + 4u + index * 2u) == glyph) {
                *out_index = index;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    if (format != 2u || count > (length - offset - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = bytes + offset + 4u + index * 6u;
        uint32_t first = read_be16(record);
        uint32_t last = read_be16(record + 2u);
        if (first > last)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph >= first && glyph <= last) {
            *out_index = read_be16(record + 4u) + glyph - first;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus mark_to_base_subtable(const SfntGposPlan *plan, uint32_t subtable,
                                                 uint32_t base_glyph, uint32_t mark_glyph, double *out_x,
                                                 double *out_y, int *out_found)
{
    const unsigned char *bytes = plan->bytes;
    uint32_t mark_coverage, base_coverage, mark_array, base_array;
    uint32_t mark_index, base_index, mark_record, anchor, base_record;
    uint16_t class_count, mark_count, base_count, mark_class, format;
    double mark_x, mark_y, base_x, base_y;
    FontEngineStatus status;
    *out_found = 0;
    if (!has_bytes(plan->length, subtable, 12u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + subtable);
    if (format != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    mark_coverage = subtable + read_be16(bytes + subtable + 2u);
    base_coverage = subtable + read_be16(bytes + subtable + 4u);
    class_count = read_be16(bytes + subtable + 6u);
    mark_array = subtable + read_be16(bytes + subtable + 8u);
    base_array = subtable + read_be16(bytes + subtable + 10u);
    if (class_count == 0u || mark_array == subtable || base_array == subtable)
        return FONT_ENGINE_INVALID_FONT;
    status = coverage_index(bytes, plan->length, mark_coverage, mark_glyph, &mark_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    status = coverage_index(bytes, plan->length, base_coverage, base_glyph, &base_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (!has_bytes(plan->length, mark_array, 2u))
        return FONT_ENGINE_INVALID_FONT;
    mark_count = read_be16(bytes + mark_array);
    if (mark_count > (plan->length - mark_array - 2u) / 4u || mark_index >= mark_count)
        return FONT_ENGINE_INVALID_FONT;
    mark_record = mark_array + 2u + mark_index * 4u;
    mark_class = read_be16(bytes + mark_record);
    if (mark_class >= class_count)
        return FONT_ENGINE_INVALID_FONT;
    if (!has_bytes(plan->length, base_array, 2u))
        return FONT_ENGINE_INVALID_FONT;
    base_count = read_be16(bytes + base_array);
    if ((uint32_t)class_count * base_count > (plan->length - base_array - 2u) / 2u ||
        base_index >= base_count)
        return FONT_ENGINE_INVALID_FONT;
    anchor = read_be16(bytes + mark_record + 2u);
    if (anchor == 0u)
        return FONT_ENGINE_OK;
    if (anchor > plan->length - mark_array)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_read_anchor(plan, mark_array + anchor, mark_glyph, &mark_x, &mark_y);
    if (status != FONT_ENGINE_OK)
        return status;
    base_record = base_array + 2u + (base_index * class_count + mark_class) * 2u;
    anchor = read_be16(bytes + base_record);
    if (anchor == 0u)
        return FONT_ENGINE_OK;
    if (anchor > plan->length - base_array)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_read_anchor(plan, base_array + anchor, base_glyph, &base_x, &base_y);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_x = base_x - mark_x;
    *out_y = base_y - mark_y;
    *out_found = 1;
    return FONT_ENGINE_OK;
}

static FontEngineStatus mark_to_mark_subtable(const SfntGposPlan *plan, uint32_t subtable,
                                                 uint32_t first_mark_glyph, uint32_t second_mark_glyph,
                                                 double *out_x, double *out_y, int *out_found)
{
    const unsigned char *bytes = plan->bytes;
    uint32_t first_coverage, second_coverage, first_array, second_array;
    uint32_t first_index, second_index, first_record, anchor, second_record;
    uint16_t class_count, first_count, second_count, mark_class, format;
    double first_x, first_y, second_x, second_y;
    FontEngineStatus status;
    *out_found = 0;
    if (!has_bytes(plan->length, subtable, 12u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + subtable);
    if (format != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    first_coverage = subtable + read_be16(bytes + subtable + 2u);
    second_coverage = subtable + read_be16(bytes + subtable + 4u);
    class_count = read_be16(bytes + subtable + 6u);
    first_array = subtable + read_be16(bytes + subtable + 8u);
    second_array = subtable + read_be16(bytes + subtable + 10u);
    if (class_count == 0u || first_array == subtable || second_array == subtable)
        return FONT_ENGINE_INVALID_FONT;
    status = coverage_index(bytes, plan->length, first_coverage, first_mark_glyph, &first_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    status = coverage_index(bytes, plan->length, second_coverage, second_mark_glyph, &second_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (!has_bytes(plan->length, first_array, 2u))
        return FONT_ENGINE_INVALID_FONT;
    first_count = read_be16(bytes + first_array);
    if (first_count > (plan->length - first_array - 2u) / 4u || first_index >= first_count)
        return FONT_ENGINE_INVALID_FONT;
    first_record = first_array + 2u + first_index * 4u;
    mark_class = read_be16(bytes + first_record);
    if (mark_class >= class_count)
        return FONT_ENGINE_INVALID_FONT;
    if (!has_bytes(plan->length, second_array, 2u))
        return FONT_ENGINE_INVALID_FONT;
    second_count = read_be16(bytes + second_array);
    if ((uint32_t)class_count * second_count > (plan->length - second_array - 2u) / 2u ||
        second_index >= second_count)
        return FONT_ENGINE_INVALID_FONT;
    anchor = read_be16(bytes + first_record + 2u);
    if (anchor == 0u)
        return FONT_ENGINE_OK;
    if (anchor > plan->length - first_array)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_read_anchor(plan, first_array + anchor, first_mark_glyph, &first_x, &first_y);
    if (status != FONT_ENGINE_OK)
        return status;
    second_record = second_array + 2u + (second_index * class_count + mark_class) * 2u;
    anchor = read_be16(bytes + second_record);
    if (anchor == 0u)
        return FONT_ENGINE_OK;
    if (anchor > plan->length - second_array)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_read_anchor(plan, second_array + anchor, second_mark_glyph, &second_x, &second_y);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_x = second_x - first_x;
    *out_y = second_y - first_y;
    *out_found = 1;
    return FONT_ENGINE_OK;
}

static FontEngineStatus mark_to_ligature_subtable(const SfntGposPlan *plan, uint32_t subtable,
                                                     uint32_t ligature_glyph, uint32_t mark_glyph,
                                                     uint32_t component_index, double *out_x, double *out_y,
                                                     int *out_found)
{
    const unsigned char *bytes = plan->bytes;
    uint32_t mark_coverage, ligature_coverage, mark_array, ligature_array;
    uint32_t mark_index, ligature_index, mark_record, attach, component_count, component_record, anchor;
    uint16_t class_count, mark_count, ligature_count, mark_class, format;
    double mark_x, mark_y, ligature_x, ligature_y;
    FontEngineStatus status;
    *out_found = 0;
    if (!has_bytes(plan->length, subtable, 12u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + subtable);
    if (format != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    mark_coverage = subtable + read_be16(bytes + subtable + 2u);
    ligature_coverage = subtable + read_be16(bytes + subtable + 4u);
    class_count = read_be16(bytes + subtable + 6u);
    mark_array = subtable + read_be16(bytes + subtable + 8u);
    ligature_array = subtable + read_be16(bytes + subtable + 10u);
    if (class_count == 0u || mark_array == subtable || ligature_array == subtable)
        return FONT_ENGINE_INVALID_FONT;
    status = coverage_index(bytes, plan->length, mark_coverage, mark_glyph, &mark_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    status = coverage_index(bytes, plan->length, ligature_coverage, ligature_glyph, &ligature_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (!has_bytes(plan->length, mark_array, 2u))
        return FONT_ENGINE_INVALID_FONT;
    mark_count = read_be16(bytes + mark_array);
    if (mark_count > (plan->length - mark_array - 2u) / 4u || mark_index >= mark_count)
        return FONT_ENGINE_INVALID_FONT;
    mark_record = mark_array + 2u + mark_index * 4u;
    mark_class = read_be16(bytes + mark_record);
    if (mark_class >= class_count)
        return FONT_ENGINE_INVALID_FONT;
    if (!has_bytes(plan->length, ligature_array, 2u))
        return FONT_ENGINE_INVALID_FONT;
    ligature_count = read_be16(bytes + ligature_array);
    if (ligature_count > (plan->length - ligature_array - 2u) / 2u || ligature_index >= ligature_count)
        return FONT_ENGINE_INVALID_FONT;
    attach = ligature_array + read_be16(bytes + ligature_array + 2u + ligature_index * 2u);
    if (attach == ligature_array || !has_bytes(plan->length, attach, 2u))
        return FONT_ENGINE_INVALID_FONT;
    component_count = read_be16(bytes + attach);
    if (component_count == 0u ||
        component_count > (plan->length - attach - 2u) / ((uint32_t)class_count * 2u))
        return FONT_ENGINE_INVALID_FONT;
    if (component_index >= component_count)
        return FONT_ENGINE_UNSUPPORTED;
    mark_class = read_be16(bytes + mark_record);
    component_record = attach + 2u + (component_index * class_count + mark_class) * 2u;
    anchor = read_be16(bytes + mark_record + 2u);
    if (anchor == 0u)
        return FONT_ENGINE_OK;
    if (anchor > plan->length - mark_array)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_read_anchor(plan, mark_array + anchor, mark_glyph, &mark_x, &mark_y);
    if (status != FONT_ENGINE_OK)
        return status;
    anchor = read_be16(bytes + component_record);
    if (anchor == 0u)
        return FONT_ENGINE_OK;
    if (anchor > plan->length - attach)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_read_anchor(plan, attach + anchor, ligature_glyph, &ligature_x, &ligature_y);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_x = ligature_x - mark_x;
    *out_y = ligature_y - mark_y;
    *out_found = 1;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_mark_lookup_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                         uint16_t expected_type, uint32_t base_glyph,
                                                         uint32_t mark_glyph, uint32_t component_index,
                                                         double *out_x, double *out_y, uint16_t *out_flags,
                                                         uint16_t *out_mark_filtering_set, int *out_found)
{
    const unsigned char *bytes;
    uint32_t lookup, subtable_index;
    uint16_t lookup_type, lookup_flags, subtable_count;
    int found = 0;
    if (plan == 0 || out_x == 0 || out_y == 0 || out_flags == 0 || out_mark_filtering_set == 0 ||
        out_found == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (lookup_index >= plan->lookup_count ||
        !has_bytes(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_FONT;
    *out_x = 0;
    *out_y = 0;
    *out_flags = 0u;
    *out_mark_filtering_set = 0xffffu;
    *out_found = 0;
    bytes = plan->bytes;
    lookup = plan->lookup_list_offset +
             read_be16(bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_type = read_be16(bytes + lookup);
    lookup_flags = read_be16(bytes + lookup + 2u);
    subtable_count = read_be16(bytes + lookup + 4u);
    *out_flags = lookup_flags;
    if ((lookup_flags & ~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    /* A mark feature can also contain contextual lookups. They do not match
     * this direct attachment query; continue to the next mark lookup. */
    if (lookup_type != expected_type && lookup_type != 9u)
        return lookup_type >= 1u && lookup_type <= 8u ? FONT_ENGINE_NOT_FOUND
                                                      : FONT_ENGINE_INVALID_FONT;
    if (subtable_count > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    if ((lookup_flags & 0x0010u) != 0u) {
        uint32_t mark_set_field = lookup + 6u + (uint32_t)subtable_count * 2u;
        if (!has_bytes(plan->length, mark_set_field, 2u) || plan->gdef.mark_glyph_sets_offset == 0u)
            return FONT_ENGINE_INVALID_FONT;
        *out_mark_filtering_set = read_be16(bytes + mark_set_field);
    }
    if ((lookup_flags & 0xff00u) != 0u && plan->gdef.mark_attach_class_offset == 0u &&
        (lookup_flags & 0x0018u) == 0u)
        return FONT_ENGINE_INVALID_FONT;
    for (subtable_index = 0u; subtable_index < subtable_count; ++subtable_index) {
        uint32_t subtable = lookup + read_be16(bytes + lookup + 6u + subtable_index * 2u);
        FontEngineStatus status;
        if (lookup_type == 9u) {
            uint32_t extension_offset;
            if (!has_bytes(plan->length, subtable, 8u) || read_be16(bytes + subtable) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(bytes + subtable + 2u) != expected_type) {
                uint16_t extension_type = read_be16(bytes + subtable + 2u);
                return extension_type >= 1u && extension_type <= 8u ? FONT_ENGINE_NOT_FOUND
                                                                    : FONT_ENGINE_INVALID_FONT;
            }
            extension_offset = read_be32(bytes + subtable + 4u);
            if (extension_offset == 0u || extension_offset > plan->length - subtable)
                return FONT_ENGINE_INVALID_FONT;
            subtable += extension_offset;
        }
        if (expected_type == 4u)
            status = mark_to_base_subtable(plan, subtable, base_glyph, mark_glyph, out_x, out_y, &found);
        else if (expected_type == 5u)
            status = mark_to_ligature_subtable(plan, subtable, base_glyph, mark_glyph, component_index, out_x,
                                               out_y, &found);
        else
            status = mark_to_mark_subtable(plan, subtable, mark_glyph, base_glyph, out_x, out_y, &found);
        if (status != FONT_ENGINE_OK || found != 0) {
            *out_found = found;
            return status;
        }
    }
    *out_found = found;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_mark_to_base(const SfntGposPlan *plan, uint32_t base_glyph,
                                               uint32_t mark_glyph, double *out_x, double *out_y)
{
    uint32_t index;
    if (plan == 0 || out_x == 0 || out_y == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_x = 0;
    *out_y = 0;
    if (plan->mark_active == 0u)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < plan->mark_lookup_count; ++index) {
        int found = 0;
        int ignored = 0;
        uint16_t flags;
        uint16_t mark_filtering_set;
        FontEngineStatus status = fe_sfnt_gpos_mark_lookup_adjustment(
            plan, plan->mark_lookup_indices[index], 4u, base_glyph, mark_glyph, 0u, out_x, out_y, &flags,
            &mark_filtering_set, &found);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        (void)flags;
        (void)mark_filtering_set;
        status =
            fe_sfnt_gpos_lookup_ignores_glyph(plan, plan->mark_lookup_indices[index], base_glyph, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        status =
            fe_sfnt_gpos_lookup_ignores_glyph(plan, plan->mark_lookup_indices[index], mark_glyph, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        if (found != 0)
            return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_NOT_FOUND;
}

FontEngineStatus fe_sfnt_gpos_mark_to_mark(const SfntGposPlan *plan, uint32_t first_mark_glyph,
                                               uint32_t second_mark_glyph, double *out_x, double *out_y)
{
    uint32_t index;
    if (plan == 0 || out_x == 0 || out_y == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_x = 0;
    *out_y = 0;
    if (plan->mark_to_mark_active == 0u)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < plan->mark_to_mark_lookup_count; ++index) {
        int found = 0;
        int ignored = 0;
        uint16_t flags;
        uint16_t mark_filtering_set;
        FontEngineStatus status = fe_sfnt_gpos_mark_lookup_adjustment(
            plan, plan->mark_to_mark_lookup_indices[index], 6u, first_mark_glyph, second_mark_glyph, 0u,
            out_x, out_y, &flags, &mark_filtering_set, &found);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        (void)flags;
        (void)mark_filtering_set;
        status = fe_sfnt_gpos_lookup_ignores_glyph(plan, plan->mark_to_mark_lookup_indices[index],
                                                    first_mark_glyph, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        status = fe_sfnt_gpos_lookup_ignores_glyph(plan, plan->mark_to_mark_lookup_indices[index],
                                                    second_mark_glyph, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        if (found != 0)
            return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_NOT_FOUND;
}

FontEngineStatus fe_sfnt_gpos_mark_to_ligature(const SfntGposPlan *plan, uint32_t ligature_glyph,
                                                   uint32_t mark_glyph, uint32_t component_index,
                                                   double *out_x, double *out_y)
{
    uint32_t index;
    if (plan == 0 || out_x == 0 || out_y == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_x = 0;
    *out_y = 0;
    if (plan->mark_active == 0u)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < plan->mark_lookup_count; ++index) {
        int found = 0;
        int ignored = 0;
        uint16_t flags;
        uint16_t mark_filtering_set;
        FontEngineStatus status = fe_sfnt_gpos_mark_lookup_adjustment(
            plan, plan->mark_lookup_indices[index], 5u, ligature_glyph, mark_glyph, component_index, out_x,
            out_y, &flags, &mark_filtering_set, &found);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        (void)flags;
        (void)mark_filtering_set;
        status = fe_sfnt_gpos_lookup_ignores_glyph(plan, plan->mark_lookup_indices[index], ligature_glyph,
                                                    &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        status =
            fe_sfnt_gpos_lookup_ignores_glyph(plan, plan->mark_lookup_indices[index], mark_glyph, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        if (found != 0)
            return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_NOT_FOUND;
}
