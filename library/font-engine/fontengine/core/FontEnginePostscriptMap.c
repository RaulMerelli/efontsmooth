#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

static const uint32_t *sequence_scalars(const FontEnginePostscriptSequenceMap *map,
                                        const FontEnginePostscriptSequenceEntry *entry)
{
    return map->scalars + entry->scalar_offset;
}

static int compare_sequence(const FontEnginePostscriptSequenceMap *map,
                            const FontEnginePostscriptSequenceEntry *left,
                            const FontEnginePostscriptSequenceEntry *right)
{
    const uint32_t *a = sequence_scalars(map, left);
    const uint32_t *b = sequence_scalars(map, right);
    uint32_t index,
        common = left->scalar_count < right->scalar_count ? left->scalar_count : right->scalar_count;
    for (index = 0u; index < common; ++index) {
        if (a[index] < b[index])
            return -1;
        if (a[index] > b[index])
            return 1;
    }
    if (left->scalar_count < right->scalar_count)
        return -1;
    if (left->scalar_count > right->scalar_count)
        return 1;
    return 0;
}

static int reserve_entries(FontEnginePostscriptSequenceMap *map, uint32_t required)
{
    FontEnginePostscriptSequenceEntry *entries;
    uint32_t capacity = map->capacity == 0u ? 8u : map->capacity;
    if (required <= map->capacity)
        return 1;
    while (capacity < required) {
        if (capacity > UINT32_MAX / 2u)
            return 0;
        capacity *= 2u;
    }
    entries =
        (FontEnginePostscriptSequenceEntry *)realloc(map->entries, (size_t)capacity * sizeof(*entries));
    if (entries == 0)
        return 0;
    map->entries = entries;
    map->capacity = capacity;
    return 1;
}

static int reserve_scalars(FontEnginePostscriptSequenceMap *map, uint32_t required)
{
    uint32_t *scalars;
    uint32_t capacity = map->scalar_capacity == 0u ? 16u : map->scalar_capacity;
    if (required <= map->scalar_capacity)
        return 1;
    while (capacity < required) {
        if (capacity > UINT32_MAX / 2u)
            return 0;
        capacity *= 2u;
    }
    scalars = (uint32_t *)realloc(map->scalars, (size_t)capacity * sizeof(*scalars));
    if (scalars == 0)
        return 0;
    map->scalars = scalars;
    map->scalar_capacity = capacity;
    return 1;
}

FontEngineStatus font_engine_postscript_sequence_add(FontEnginePostscriptSequenceMap *map,
                                                            const uint32_t *scalars, uint32_t scalar_count,
                                                            uint32_t glyph_index, double advance)
{
    FontEnginePostscriptSequenceEntry *entry;
    if (map == 0 || scalars == 0 || scalar_count < 2u || scalar_count > UINT32_MAX - map->scalar_count ||
        map->count == UINT32_MAX)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!reserve_entries(map, map->count + 1u) || !reserve_scalars(map, map->scalar_count + scalar_count))
        return FONT_ENGINE_OUT_OF_MEMORY;
    entry = &map->entries[map->count++];
    entry->first_scalar = scalars[0];
    entry->second_scalar = scalars[1];
    entry->scalar_offset = map->scalar_count;
    entry->scalar_count = scalar_count;
    entry->glyph_index = glyph_index;
    entry->advance = advance;
    entry->advance_y = 0.0;
    memcpy(map->scalars + map->scalar_count, scalars, (size_t)scalar_count * sizeof(*scalars));
    map->scalar_count += scalar_count;
    return FONT_ENGINE_OK;
}

static void sift_down(FontEnginePostscriptSequenceMap *map, uint32_t root, uint32_t end)
{
    while (root < end && root <= (end - 1u) / 2u) {
        uint32_t child = root * 2u + 1u;
        uint32_t selected = root;
        FontEnginePostscriptSequenceEntry temporary;
        if (child <= end && compare_sequence(map, &map->entries[selected], &map->entries[child]) < 0)
            selected = child;
        if (child < end && compare_sequence(map, &map->entries[selected], &map->entries[child + 1u]) < 0)
            selected = child + 1u;
        if (selected == root)
            return;
        temporary = map->entries[root];
        map->entries[root] = map->entries[selected];
        map->entries[selected] = temporary;
        root = selected;
    }
}

void font_engine_postscript_sequence_sort(FontEnginePostscriptSequenceMap *map)
{
    uint32_t start, end;
    FontEnginePostscriptSequenceEntry temporary;
    if (map == 0 || map->count < 2u)
        return;
    start = map->count / 2u;
    while (start != 0u) {
        --start;
        sift_down(map, start, map->count - 1u);
    }
    end = map->count - 1u;
    while (end != 0u) {
        temporary = map->entries[end];
        map->entries[end] = map->entries[0];
        map->entries[0] = temporary;
        --end;
        sift_down(map, 0u, end);
    }
}

int font_engine_postscript_sequence_has_duplicates(const FontEnginePostscriptSequenceMap *map)
{
    uint32_t index;
    if (map == 0)
        return 0;
    for (index = 1u; index < map->count; ++index)
        if (compare_sequence(map, &map->entries[index - 1u], &map->entries[index]) == 0)
            return 1;
    return 0;
}

const FontEnginePostscriptSequenceEntry *
font_engine_postscript_sequence_find(const FontEnginePostscriptSequenceMap *map, const uint32_t *text,
                                         uint32_t text_length)
{
    uint32_t low = 0u, high, index;
    const FontEnginePostscriptSequenceEntry *best = 0;
    if (map == 0 || text == 0 || text_length < 2u)
        return 0;
    high = map->count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (map->entries[middle].first_scalar < text[0] ||
            (map->entries[middle].first_scalar == text[0] && map->entries[middle].second_scalar < text[1]))
            low = middle + 1u;
        else
            high = middle;
    }
    for (index = low; index < map->count && map->entries[index].first_scalar == text[0] &&
                      map->entries[index].second_scalar == text[1];
         ++index) {
        const FontEnginePostscriptSequenceEntry *entry = &map->entries[index];
        if (entry->scalar_count <= text_length && (best == 0 || entry->scalar_count > best->scalar_count) &&
            memcmp(sequence_scalars(map, entry), text, (size_t)entry->scalar_count * sizeof(*text)) == 0)
            best = entry;
    }
    return best;
}

int font_engine_postscript_sequence_is_exact(const FontEnginePostscriptSequenceMap *map,
                                                 const uint32_t *text, uint32_t text_length)
{
    const FontEnginePostscriptSequenceEntry *entry =
        font_engine_postscript_sequence_find(map, text, text_length);
    return entry != 0 && entry->scalar_count == text_length;
}

int font_engine_has_exact_named_sequence(const FontEngineFont *font, const uint32_t *text,
                                             uint32_t text_length)
{
    if (font == 0 || text == 0 || text_length < 2u)
        return 0;
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1)
        return font_engine_type1_exact_named_sequence(font, text, text_length);
    if (font->source_kind == FONT_ENGINE_SOURCE_AFM)
        return font_engine_afm_exact_named_sequence(font, text, text_length);
    return 0;
}
