#include "fontengine/reader/SfntGposNested.h"
#include "fontengine/reader/SfntGposFlags.h"
#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeOutline.h"

#include <stdlib.h>
#include <string.h>

#define FE_SFNT_GPOS_POINT_CACHE_COUNT 4u

typedef struct SfntGposPointCacheEntry {
    uint32_t glyph_id;
    uint32_t age;
    FontEngineStatus status;
    int valid;
    SfntOutlinePointList points;
} SfntGposPointCacheEntry;

struct SfntGposPointCache {
    uint32_t clock;
    SfntGposPointCacheEntry entries[FE_SFNT_GPOS_POINT_CACHE_COUNT];
};

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

uint32_t fe_sfnt_gpos_value_record_size(uint16_t format)
{
    uint32_t index, size = 0u;
    if ((format & 0xff00u) != 0u)
        return 0xffffffffu;
    for (index = 0u; index < 8u; ++index)
        if ((format & (uint16_t)(1u << index)) != 0u)
            size += 2u;
    return size;
}

FontEngineStatus fe_sfnt_gpos_variation_delta(const SfntGposPlan *plan, uint32_t parent,
                                                  uint16_t offset, double *out_delta)
{
    uint32_t variation_index;
    uint16_t outer, inner, delta_format;
    if (plan == 0 || out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0.0;
    if (offset == 0u)
        return FONT_ENGINE_OK;
    if (parent > plan->length || offset > plan->length - parent)
        return FONT_ENGINE_INVALID_FONT;
    variation_index = parent + offset;
    if (!has_bytes(plan->length, variation_index, 6u))
        return FONT_ENGINE_INVALID_FONT;
    outer = read_be16(plan->bytes + variation_index);
    inner = read_be16(plan->bytes + variation_index + 2u);
    delta_format = read_be16(plan->bytes + variation_index + 4u);
    if (delta_format != 0x8000u)
        return FONT_ENGINE_UNSUPPORTED;
    /* The all-ones variation index denotes an item with no deltas. */
    if (outer == 0xffffu && inner == 0xffffu)
        return FONT_ENGINE_OK;
    if (plan->variation_store == 0)
        return FONT_ENGINE_INVALID_FONT;
    {
        FontEngineStatus status =
            fe_sfnt_item_variation_store_delta(plan->variation_store, outer, inner, out_delta);
        return status == FONT_ENGINE_NOT_FOUND ? FONT_ENGINE_INVALID_FONT : status;
    }
}

FontEngineStatus fe_sfnt_gpos_device_delta(const SfntGposPlan *plan, uint32_t parent, uint16_t offset,
                                               double *out_delta)
{
    uint32_t table, count, values_per_word, words, index, bit_offset, word_offset;
    uint16_t start, end, format;
    uint32_t bits, mask, packed, shift;
    int32_t delta;
    if (plan == 0 || out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0.0;
    if (offset == 0u)
        return FONT_ENGINE_OK;
    if (parent > plan->length || offset > plan->length - parent)
        return FONT_ENGINE_INVALID_FONT;
    table = parent + offset;
    if (!has_bytes(plan->length, table, 6u))
        return FONT_ENGINE_INVALID_FONT;
    start = read_be16(plan->bytes + table);
    end = read_be16(plan->bytes + table + 2u);
    format = read_be16(plan->bytes + table + 4u);
    if (format == 0x8000u)
        return fe_sfnt_gpos_variation_delta(plan, parent, offset, out_delta);
    if (format < 1u || format > 3u || end < start)
        return FONT_ENGINE_INVALID_FONT;
    bits = 1u << format;
    count = (uint32_t)end - (uint32_t)start + 1u;
    values_per_word = 16u / bits;
    words = (count + values_per_word - 1u) / values_per_word;
    if (words > (plan->length - table - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    if (plan->device_ppem < start || plan->device_ppem > end)
        return FONT_ENGINE_OK;
    index = (uint32_t)plan->device_ppem - start;
    bit_offset = (index % values_per_word) * bits;
    word_offset = table + 6u + (index / values_per_word) * 2u;
    packed = read_be16(plan->bytes + word_offset);
    shift = 16u - bits - bit_offset;
    mask = (1u << bits) - 1u;
    delta = (int32_t)((packed >> shift) & mask);
    if ((delta & (int32_t)(1u << (bits - 1u))) != 0)
        delta -= (int32_t)(1u << bits);
    *out_delta = (double)delta * plan->device_delta_scale;
    return FONT_ENGINE_OK;
}

static FontEngineStatus cached_glyph_point(const SfntGposPlan *plan, uint32_t glyph_id,
                                              uint32_t point_index, double *out_x, double *out_y)
{
    SfntGposPointCache *cache = plan->point_cache;
    SfntGposPointCacheEntry *entry = 0;
    uint32_t index, oldest_index = 0u, oldest_age = 0xffffffffu;
    FontEngineStatus status;
    if (cache == 0 || plan->directory == 0)
        return FONT_ENGINE_INVALID_FONT;
    if (cache->clock == 0xffffffffu) {
        cache->clock = 1u;
        for (index = 0u; index < FE_SFNT_GPOS_POINT_CACHE_COUNT; ++index)
            cache->entries[index].age = cache->entries[index].valid ? index + 1u : 0u;
    }
    for (index = 0u; index < FE_SFNT_GPOS_POINT_CACHE_COUNT; ++index) {
        SfntGposPointCacheEntry *candidate = &cache->entries[index];
        if (candidate->valid && candidate->glyph_id == glyph_id) {
            entry = candidate;
            break;
        }
        if (!candidate->valid) {
            oldest_index = index;
            oldest_age = 0u;
        } else if (oldest_age != 0u && candidate->age < oldest_age) {
            oldest_index = index;
            oldest_age = candidate->age;
        }
    }
    if (entry == 0) {
        entry = &cache->entries[oldest_index];
        fe_sfnt_outline_points_clear(&entry->points);
        memset(entry, 0, sizeof(*entry));
        entry->glyph_id = glyph_id;
        status = fe_sfnt_truetype_outline_points_from_directory(
            plan->directory, glyph_id, plan->axis_coordinates, plan->axis_count, &entry->points);
        if (status == FONT_ENGINE_OUT_OF_MEMORY)
            return status;
        entry->valid = 1;
        entry->status = status;
    }
    entry->age = ++cache->clock;
    if (entry->status != FONT_ENGINE_OK)
        return entry->status;
    if (point_index >= entry->points.count)
        return FONT_ENGINE_INVALID_FONT;
    /* Contour points and phantom points share the glyf coordinate system. */
    *out_x = entry->points.points[point_index].x - entry->points.phantom_points[0][0];
    *out_y = entry->points.points[point_index].y;
    return FONT_ENGINE_OK;
}

SfntGposPointCache *fe_sfnt_gpos_point_cache_create(void)
{
    return (SfntGposPointCache *)calloc(1u, sizeof(SfntGposPointCache));
}

void fe_sfnt_gpos_point_cache_dispose(SfntGposPointCache *cache)
{
    uint32_t index;
    if (cache == 0)
        return;
    for (index = 0u; index < FE_SFNT_GPOS_POINT_CACHE_COUNT; ++index)
        fe_sfnt_outline_points_clear(&cache->entries[index].points);
    free(cache);
}

FontEngineStatus fe_sfnt_gpos_read_anchor(const SfntGposPlan *plan, uint32_t offset, uint32_t glyph_id,
                                              double *out_x, double *out_y)
{
    uint16_t format, x, y;
    FontEngineStatus status;
    if (plan == 0 || out_x == 0 || out_y == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!has_bytes(plan->length, offset, 6u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(plan->bytes + offset);
    if (format != 1u && format != 2u && format != 3u)
        return FONT_ENGINE_INVALID_FONT;
    if ((format == 2u && !has_bytes(plan->length, offset, 8u)) ||
        (format == 3u && !has_bytes(plan->length, offset, 10u)))
        return FONT_ENGINE_INVALID_FONT;
    x = read_be16(plan->bytes + offset + 2u);
    y = read_be16(plan->bytes + offset + 4u);
    *out_x = (x & 0x8000u) != 0u ? (double)((int32_t)x - 65536) : (double)x;
    *out_y = (y & 0x8000u) != 0u ? (double)((int32_t)y - 65536) : (double)y;
    if (format == 2u)
        return cached_glyph_point(plan, glyph_id, read_be16(plan->bytes + offset + 6u), out_x, out_y);
    if (format != 3u)
        return FONT_ENGINE_OK;
    {
        double delta;
        status = fe_sfnt_gpos_device_delta(plan, offset, read_be16(plan->bytes + offset + 6u), &delta);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_x += delta;
        status = fe_sfnt_gpos_device_delta(plan, offset, read_be16(plan->bytes + offset + 8u), &delta);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_y += delta;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_read_value_record(const SfntGposPlan *plan, uint32_t subtable,
                                                    uint32_t record, uint16_t format, double values[4])
{
    uint32_t index, position = record, size = fe_sfnt_gpos_value_record_size(format);
    if (plan == 0 || values == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    values[0] = values[1] = values[2] = values[3] = 0.0;
    if (size == 0xffffffffu)
        return FONT_ENGINE_UNSUPPORTED;
    if (!has_bytes(plan->length, record, size))
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < 4u; ++index) {
        if ((format & (1u << index)) != 0u) {
            uint16_t raw = read_be16(plan->bytes + position);
            values[index] = (raw & 0x8000u) != 0u ? (double)((int32_t)raw - 65536) : (double)raw;
            position += 2u;
        }
    }
    for (index = 4u; index < 8u; ++index) {
        if ((format & (1u << index)) != 0u) {
            uint16_t device_offset = read_be16(plan->bytes + position);
            position += 2u;
            if (device_offset != 0u) {
                double delta;
                FontEngineStatus status;
                status = fe_sfnt_gpos_device_delta(plan, subtable, device_offset, &delta);
                if (status != FONT_ENGINE_OK)
                    return status;
                values[index - 4u] += delta;
            }
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus append_deferred_action(SfntGposDeferredActions *actions, uint32_t glyph_index,
                                                  uint16_t lookup_index, uint16_t lookup_type)
{
    SfntGposDeferredAction *items;
    uint32_t capacity;
    if (actions == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (actions->count == actions->capacity) {
        capacity = actions->capacity == 0u ? 8u : actions->capacity * 2u;
        if (capacity < actions->capacity || (size_t)capacity > (size_t)-1 / sizeof(*items))
            return FONT_ENGINE_OUT_OF_MEMORY;
        items = (SfntGposDeferredAction *)realloc(actions->items, (size_t)capacity * sizeof(*items));
        if (items == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        actions->items = items;
        actions->capacity = capacity;
    }
    actions->items[actions->count].glyph_index = glyph_index;
    actions->items[actions->count].lookup_index = lookup_index;
    actions->items[actions->count].lookup_type = lookup_type;
    actions->items[actions->count].nesting_depth = (uint16_t)(actions->nesting_depth + 1u);
    ++actions->count;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_apply_nested_lookup(const SfntGposPlan *plan, uint16_t lookup_index,
                                                      uint32_t first_index, const FontEngineGlyph *glyphs,
                                                      uint32_t glyph_count,
                                                      SfntGposGlyphAdjustment *adjustments,
                                                      SfntGposDeferredActions *deferred_actions)
{
    uint32_t lookup;
    uint32_t subtable_count;
    uint16_t lookup_type, lookup_flags;
    if (plan == 0 || glyphs == 0 || adjustments == 0 || lookup_index >= plan->lookup_count ||
        first_index >= glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_type = read_be16(plan->bytes + lookup);
    lookup_flags = read_be16(plan->bytes + lookup + 2u);
    subtable_count = read_be16(plan->bytes + lookup + 4u);
    if (lookup_type == 9u) {
        uint32_t subtable_count = read_be16(plan->bytes + lookup + 4u), index;
        uint16_t extension_type = 0u;
        if (subtable_count > (plan->length - lookup - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < subtable_count; ++index) {
            uint32_t extension = lookup + read_be16(plan->bytes + lookup + 6u + index * 2u);
            if (!has_bytes(plan->length, extension, 8u) || read_be16(plan->bytes + extension) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            if (extension_type == 0u)
                extension_type = read_be16(plan->bytes + extension + 2u);
            else if (extension_type != read_be16(plan->bytes + extension + 2u))
                return FONT_ENGINE_INVALID_FONT;
            if (extension_type < 1u || extension_type > 8u)
                return FONT_ENGINE_UNSUPPORTED;
        }
        lookup_type = extension_type;
    }
    if (((lookup_type >= 1u && lookup_type <= 3u) && (lookup_flags & ~0xff1fu) != 0u) ||
        ((lookup_type == 7u || lookup_type == 8u) && (lookup_flags & ~0xff1fu) != 0u) ||
        ((lookup_type == 4u || lookup_type == 5u || lookup_type == 6u) && (lookup_flags & ~0xff1fu) != 0u) ||
        (lookup_type != 1u && lookup_type != 2u && lookup_type != 3u && lookup_type != 4u && lookup_type != 5u && lookup_type != 6u &&
         lookup_type != 7u && lookup_type != 8u && lookup_flags != 0u))
        return FONT_ENGINE_UNSUPPORTED;
    if (lookup_type >= 4u && lookup_type <= 6u) {
        if (subtable_count > (plan->length - lookup - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        if ((lookup_flags & 0x0010u) != 0u) {
            uint32_t mark_set_field = lookup + 6u + subtable_count * 2u;
            uint16_t mark_set;
            int contains;
            FontEngineStatus status;
            if (!has_bytes(plan->length, mark_set_field, 2u))
                return FONT_ENGINE_INVALID_FONT;
            mark_set = read_be16(plan->bytes + mark_set_field);
            status = fe_sfnt_gpos_mark_filtering_set_contains(plan, mark_set, glyphs[first_index].glyph_id,
                                                               &contains);
            if (status != FONT_ENGINE_OK)
                return status;
        }
        if ((lookup_flags & 0xff00u) != 0u && (lookup_flags & 0x0018u) == 0u &&
            plan->gdef.mark_attach_class_offset == 0u)
            return FONT_ENGINE_INVALID_FONT;
    }
    if (lookup_type >= 1u && lookup_type <= 8u)
        return append_deferred_action(deferred_actions, first_index, lookup_index, lookup_type);
    return FONT_ENGINE_UNSUPPORTED;
}

FontEngineStatus fe_sfnt_gpos_coverage_index(const SfntGposPlan *plan, uint32_t coverage,
                                                 uint32_t glyph, uint16_t *out_index)
{
    uint16_t format, count;
    uint32_t index;
    *out_index = 0u;
    if (!has_bytes(plan->length, coverage, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(plan->bytes + coverage);
    count = read_be16(plan->bytes + coverage + 2u);
    if (format == 1u) {
        uint32_t low = 0u, high = count;
        if (count > (plan->length - coverage - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        while (low < high) {
            uint32_t middle = low + (high - low) / 2u;
            uint32_t value = read_be16(plan->bytes + coverage + 4u + middle * 2u);
            if (glyph < value)
                high = middle;
            else if (glyph > value)
                low = middle + 1u;
            else {
                *out_index = (uint16_t)middle;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    if (format != 2u || count > (plan->length - coverage - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const unsigned char *range = plan->bytes + coverage + 4u + index * 6u;
        uint32_t first = read_be16(range), last = read_be16(range + 2u);
        if (first > last)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph >= first && glyph <= last) {
            uint32_t coverage_index = read_be16(range + 4u) + glyph - first;
            if (coverage_index > 0xffffu)
                return FONT_ENGINE_INVALID_FONT;
            *out_index = (uint16_t)coverage_index;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}

FontEngineStatus fe_sfnt_gpos_class_value(const SfntGposPlan *plan, uint32_t class_def, uint32_t glyph,
                                              uint16_t *out_class)
{
    uint16_t format, count, index;
    if (!has_bytes(plan->length, class_def, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(plan->bytes + class_def);
    *out_class = 0u;
    if (format == 1u) {
        uint16_t first, count;
        if (!has_bytes(plan->length, class_def, 6u))
            return FONT_ENGINE_INVALID_FONT;
        first = read_be16(plan->bytes + class_def + 2u);
        count = read_be16(plan->bytes + class_def + 4u);
        if (count > (plan->length - class_def - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph >= first && glyph - first < count)
            *out_class = read_be16(plan->bytes + class_def + 6u + (glyph - first) * 2u);
        return FONT_ENGINE_OK;
    }
    if (format != 2u)
        return FONT_ENGINE_INVALID_FONT;
    count = read_be16(plan->bytes + class_def + 2u);
    if (count > (plan->length - class_def - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const unsigned char *range = plan->bytes + class_def + 4u + index * 6u;
        uint16_t first = read_be16(range), last = read_be16(range + 2u);
        if (first > last)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph >= first && glyph <= last)
            *out_class = read_be16(range + 4u);
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_apply_position_records_mapped(
    const SfntGposPlan *plan, uint32_t records, uint32_t record_count, uint32_t input_count,
    const uint32_t *positions, const FontEngineGlyph *glyphs, uint32_t glyph_count,
    SfntGposGlyphAdjustment *adjustments, SfntGposDeferredActions *deferred_actions)
{
    uint32_t index;
    FontEngineStatus status;
    if (record_count > (plan->length - records) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < record_count; ++index) {
        if ((uint32_t)read_be16(plan->bytes + records + index * 4u) >= input_count ||
            read_be16(plan->bytes + records + index * 4u + 2u) >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < record_count; ++index) {
        uint32_t sequence_index = read_be16(plan->bytes + records + index * 4u);
        uint16_t nested_index = read_be16(plan->bytes + records + index * 4u + 2u);
        status = fe_sfnt_gpos_apply_nested_lookup(plan, nested_index, positions[sequence_index], glyphs,
                                                   glyph_count, adjustments, deferred_actions);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_apply_position_records(const SfntGposPlan *plan, uint32_t records,
                                                         uint32_t record_count, uint32_t input_count,
                                                         uint32_t start, const FontEngineGlyph *glyphs,
                                                         uint32_t glyph_count,
                                                         SfntGposGlyphAdjustment *adjustments,
                                                         SfntGposDeferredActions *deferred_actions)
{
    uint32_t *positions;
    uint32_t index;
    FontEngineStatus status;
    if (start > glyph_count || input_count > glyph_count - start)
        return FONT_ENGINE_INVALID_FONT;
    positions = (uint32_t *)malloc((size_t)input_count * sizeof(*positions));
    if (positions == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < input_count; ++index)
        positions[index] = start + index;
    status = fe_sfnt_gpos_apply_position_records_mapped(plan, records, record_count, input_count, positions,
                                                         glyphs, glyph_count, adjustments, deferred_actions);
    free(positions);
    return status;
}
