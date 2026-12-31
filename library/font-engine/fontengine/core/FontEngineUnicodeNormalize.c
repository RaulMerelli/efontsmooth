#include "fontengine/core/FontEngineUnicodeNormalize.h"

typedef struct ClassTable { const FontEngineUnicodeClasses *rows; const uint32_t *count; } ClassTable;
typedef struct DecompositionTable { const FontEngineUnicodeDecompositions *rows; const uint32_t *count; } DecompositionTable;
typedef struct CompositionTable { const FontEngineUnicodeCompositions *rows; const uint32_t *count; } CompositionTable;

#define TABLE(kind, n) {font_engine_unicode_##kind##_##n, &font_engine_unicode_##kind##_##n##_count}
static const ClassTable classes[] = {TABLE(classes, 0), TABLE(classes, 1)};
static const DecompositionTable decompositions[] = {TABLE(decompositions, 0), TABLE(decompositions, 1),
    TABLE(decompositions, 2), TABLE(decompositions, 3), TABLE(decompositions, 4), TABLE(decompositions, 5)};
static const CompositionTable compositions[] = {TABLE(compositions, 0), TABLE(compositions, 1), TABLE(compositions, 2)};
#undef TABLE

uint32_t font_engine_unicode_combining_class(uint32_t code)
{
    uint32_t t;
    for (t = 0u; t < sizeof(classes) / sizeof(classes[0]); ++t) {
        uint32_t low = 0u, high = *classes[t].count;
        if (high == 0u || code < classes[t].rows[0].first || code > classes[t].rows[high - 1u].last)
            continue;
        while (low < high) {
            uint32_t mid = low + (high - low) / 2u;
            const FontEngineUnicodeClasses *row = &classes[t].rows[mid];
            if (code < row->first) high = mid;
            else if (code > row->last) low = mid + 1u;
            else return row->value;
        }
    }
    return 0u;
}

int font_engine_unicode_decompose(uint32_t code, uint32_t *first, uint32_t *second)
{
    uint32_t t;
    if (code >= 0xac00u && code < 0xac00u + 11172u) {
        uint32_t index = code - 0xac00u, tail = index % 28u;
        *first = tail != 0u ? code - tail : 0x1100u + index / 588u;
        *second = tail != 0u ? 0x11a7u + tail : 0x1161u + (index % 588u) / 28u;
        return 1;
    }
    for (t = 0u; t < sizeof(decompositions) / sizeof(decompositions[0]); ++t) {
        uint32_t low = 0u, high = *decompositions[t].count;
        if (high == 0u || code < decompositions[t].rows[0].code || code > decompositions[t].rows[high - 1u].code)
            continue;
        while (low < high) {
            uint32_t mid = low + (high - low) / 2u;
            const FontEngineUnicodeDecompositions *row = &decompositions[t].rows[mid];
            if (code < row->code) high = mid;
            else if (code > row->code) low = mid + 1u;
            else { *first = row->first; *second = row->second; return 1; }
        }
    }
    return 0;
}

uint32_t font_engine_unicode_compose(uint32_t first, uint32_t second)
{
    uint32_t t;
    if (first >= 0x1100u && first < 0x1100u + 19u && second >= 0x1161u && second < 0x1161u + 21u)
        return 0xac00u + ((first - 0x1100u) * 21u + second - 0x1161u) * 28u;
    if (first >= 0xac00u && first < 0xac00u + 11172u && (first - 0xac00u) % 28u == 0u &&
        second > 0x11a7u && second < 0x11a7u + 28u)
        return first + second - 0x11a7u;
    for (t = 0u; t < sizeof(compositions) / sizeof(compositions[0]); ++t) {
        uint32_t low = 0u, high = *compositions[t].count;
        if (high == 0u || first < compositions[t].rows[0].first || first > compositions[t].rows[high - 1u].first)
            continue;
        while (low < high) {
            uint32_t mid = low + (high - low) / 2u;
            const FontEngineUnicodeCompositions *row = &compositions[t].rows[mid];
            if (first < row->first || (first == row->first && second < row->second)) high = mid;
            else if (first > row->first || (first == row->first && second > row->second)) low = mid + 1u;
            else return row->code;
        }
    }
    return 0u;
}
