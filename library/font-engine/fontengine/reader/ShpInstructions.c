#include "fontengine/reader/ShpFontInternal.h"

#include <stdlib.h>
#include <string.h>

#define SHP_MAX_INSTRUCTIONS 16384u
#define SHP_MAX_GLYPHS 65536u

static int append_reference(uint16_t **items, uint32_t *count, uint32_t *capacity, uint16_t code)
{
    uint16_t *replacement;
    uint32_t next;
    if (items == 0 || count == 0 || capacity == 0)
        return 0;
    if (*count == *capacity) {
        next = *capacity == 0u ? 16u : *capacity * 2u;
        if (next > SHP_MAX_GLYPHS)
            return 0;
        replacement = (uint16_t *)realloc(*items, (size_t)next * sizeof(**items));
        if (replacement == 0)
            return 0;
        *items = replacement;
        *capacity = next;
    }
    (*items)[(*count)++] = code;
    return 1;
}

static int append_code(uint16_t **items, uint32_t *count, uint32_t *capacity, uint16_t code)
{
    uint16_t *replacement;
    uint32_t next;
    if (*count >= SHP_MAX_INSTRUCTIONS)
        return 0;
    if (*count == *capacity) {
        next = *capacity == 0u ? 32u : *capacity * 2u;
        if (next > SHP_MAX_INSTRUCTIONS)
            next = SHP_MAX_INSTRUCTIONS;
        replacement = (uint16_t *)realloc(*items, (size_t)next * sizeof(**items));
        if (replacement == 0)
            return 0;
        *items = replacement;
        *capacity = next;
    }
    (*items)[(*count)++] = code;
    return 1;
}

int fe_shp_parse_program(const unsigned char *bytes, uint32_t byte_count, int unicode, int bigfont,
                          uint16_t **out_codes, uint32_t *out_count)
{
    uint16_t *codes = 0;
    uint32_t count = 0u, capacity = 0u, offset = 0u;
    int success = 0;
    if (bytes == 0 || out_codes == 0 || out_count == 0 || byte_count == 0u ||
        byte_count > SHP_MAX_INSTRUCTIONS || bytes[byte_count - 1u] != 0u)
        return 0;
    *out_codes = 0;
    *out_count = 0u;
    while (offset < byte_count) {
        uint8_t code = bytes[offset++];
        uint32_t operands = 0u, index;
        if (!append_code(&codes, &count, &capacity, code))
            goto done;
        if (code == 0u) {
            if (offset == byte_count) {
                success = 1;
                break;
            }
            if (!bigfont)
                goto done;
            continue;
        }
        if (code >= 0x10u)
            continue;
        switch (code) {
        case 1u:
        case 2u:
        case 5u:
        case 6u:
        case 14u:
            break;
        case 3u:
        case 4u:
            operands = 1u;
            break;
        case 7u:
            if (bigfont && offset < byte_count && bytes[offset] == 0u) {
                if (offset + 7u > byte_count || bytes[offset + 5u] == 0u || bytes[offset + 6u] == 0u)
                    goto done;
                if (!append_code(&codes, &count, &capacity, 0u) ||
                    !append_code(
                        &codes, &count, &capacity,
                        (uint16_t)((uint16_t)bytes[offset + 1u] | ((uint16_t)bytes[offset + 2u] << 8))))
                    goto done;
                for (index = 3u; index < 7u; ++index)
                    if (!append_code(&codes, &count, &capacity, bytes[offset + index]))
                        goto done;
                offset += 7u;
                continue;
            }
            operands = unicode ? 2u : 1u;
            if (offset + operands > byte_count)
                goto done;
            if (unicode) {
                uint16_t packed = (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
                if (!append_code(&codes, &count, &capacity, packed))
                    goto done;
                offset += 2u;
                continue;
            }
            break;
        case 8u:
        case 10u:
            operands = 2u;
            break;
        case 9u: {
            int terminated = 0;
            while (offset + 1u < byte_count) {
                uint8_t dx = bytes[offset++], dy = bytes[offset++];
                if (!append_code(&codes, &count, &capacity, dx) ||
                    !append_code(&codes, &count, &capacity, dy))
                    goto done;
                if (dx == 0u && dy == 0u) {
                    terminated = 1;
                    break;
                }
            }
            if (!terminated)
                goto done;
            continue;
        }
        case 11u:
            operands = 5u;
            break;
        case 12u:
            operands = 3u;
            break;
        case 13u: {
            int terminated = 0;
            while (offset + 1u < byte_count) {
                uint8_t dx = bytes[offset++], dy = bytes[offset++];
                if (!append_code(&codes, &count, &capacity, dx) ||
                    !append_code(&codes, &count, &capacity, dy))
                    goto done;
                if (dx == 0u && dy == 0u) {
                    terminated = 1;
                    break;
                }
                if (offset >= byte_count)
                    goto done;
                if (!append_code(&codes, &count, &capacity, bytes[offset++]))
                    goto done;
            }
            if (!terminated)
                goto done;
            continue;
        }
        default:
            goto done;
        }
        if (offset + operands > byte_count)
            goto done;
        for (index = 0u; index < operands; ++index) {
            uint16_t value = bytes[offset++];
            if ((code == 10u || code == 11u) && index + 1u == operands && (value & 0x80u) != 0u) {
                /* Arc direction uses a sign bit and a seven-bit magnitude. */
                int magnitude = (int)(value & 0x7fu);
                value = (uint16_t)(magnitude != 0 ? -magnitude : -128);
            }
            if (!append_code(&codes, &count, &capacity, value))
                goto done;
        }
    }
done:
    if (!success) {
        free(codes);
        return 0;
    }
    *out_codes = codes;
    *out_count = count;
    return 1;
}

int fe_shp_validate_glyph(const uint16_t *codes, uint32_t count, int bigfont, uint16_t **references,
                           uint32_t *reference_count, uint32_t *reference_capacity)
{
    uint32_t i = 0u;
    int stack_depth = 0;
    if (codes == 0 || count == 0u || codes[count - 1u] != 0u)
        return 0;
    while (i < count) {
        uint16_t code = codes[i++];
        uint32_t operands = 0u;
        if (code == 0u) {
            if (i == count)
                return 1;
            if (!bigfont)
                return 0;
            continue;
        }
        if (code >= 0x10u)
            continue;
        switch (code) {
        case 1u:
        case 2u:
            break;
        case 3u:
        case 4u:
            operands = 1u;
            break;
        case 5u:
            if (++stack_depth > 4)
                return 0;
            break;
        case 6u:
            if (stack_depth > 0)
                --stack_depth;
            break;
        case 7u:
            if (bigfont && i < count && codes[i] == 0u) {
                if (i + 6u > count || codes[i + 4u] == 0u || codes[i + 5u] == 0u || codes[i + 4u] > 255u ||
                    codes[i + 5u] > 255u)
                    return 0;
                if (!append_reference(references, reference_count, reference_capacity, codes[i + 1u]))
                    return 0;
                i += 6u;
                continue;
            }
            operands = 1u;
            if (i < count && !append_reference(references, reference_count, reference_capacity, codes[i]))
                return 0;
            break;
        case 8u:
        case 10u:
            operands = 2u;
            break;
        case 9u: {
            int terminated = 0;
            while (i + 1u < count) {
                int8_t dx = (int8_t)codes[i++], dy = (int8_t)codes[i++];
                if (dx == 0 && dy == 0) {
                    terminated = 1;
                    break;
                }
            }
            if (!terminated)
                return 0;
            continue;
        }
        case 11u:
            operands = 5u;
            break;
        case 12u:
            operands = 3u;
            break;
        case 13u: {
            int terminated = 0;
            while (i + 1u < count) {
                int8_t dx = (int8_t)codes[i++], dy = (int8_t)codes[i++];
                if (dx == 0 && dy == 0) {
                    terminated = 1;
                    break;
                }
                if (dx == -128 || dy == -128 || i >= count || (int8_t)codes[i] == -128)
                    return 0;
                ++i;
            }
            if (!terminated)
                return 0;
            continue;
        }
        case 14u:
            if (i >= count || codes[i] == 0u)
                return 0;
            continue;
        default:
            return 0;
        }
        if (i + operands > count)
            return 0;
        if ((code == 3u || code == 4u) && codes[i] == 0u)
            return 0;
        if (code == 10u || code == 11u) {
            uint32_t spec_index = i + (code == 10u ? 1u : 4u);
            int spec = (int16_t)codes[spec_index];
            uint32_t packed = spec == -128 ? 0u : (uint32_t)abs(spec);
            if (packed > 0x77u || (packed & 15u) > 7u ||
                (code == 10u && (codes[i] == 0u || codes[i] > 255u)) ||
                (code == 11u &&
                 (codes[i] > 255u || codes[i + 1u] > 255u || codes[i + 2u] > 255u || codes[i + 3u] > 255u ||
                  (uint32_t)codes[i + 2u] * 256u + codes[i + 3u] == 0u)))
                return 0;
        } else if (code == 12u && ((codes[i] == 0u && codes[i + 1u] == 0u) || (int8_t)codes[i] == -128 ||
                                   (int8_t)codes[i + 1u] == -128 || (int8_t)codes[i + 2u] == -128))
            return 0;
        i += operands;
    }
    return 0;
}

int fe_shp_append_glyph(FontEngineShpView *view, const ShpGlyph *glyph)
{
    ShpGlyph *replacement;
    ShpGlyphIndex *index_replacement;
    uint32_t capacity;
    if (view == 0 || glyph == 0 || view->glyph_count >= SHP_MAX_GLYPHS)
        return 0;
    if (view->glyph_count == view->glyph_capacity) {
        capacity = view->glyph_capacity == 0u ? 16u : view->glyph_capacity * 2u;
        if (capacity > SHP_MAX_GLYPHS)
            capacity = SHP_MAX_GLYPHS;
        replacement = (ShpGlyph *)realloc(view->glyphs, (size_t)capacity * sizeof(*replacement));
        if (replacement == 0)
            return 0;
        view->glyphs = replacement;
        view->glyph_capacity = capacity;
    }
    if (view->glyph_index_count == view->glyph_index_capacity) {
        capacity = view->glyph_index_capacity == 0u ? 16u : view->glyph_index_capacity * 2u;
        if (capacity > SHP_MAX_GLYPHS)
            capacity = SHP_MAX_GLYPHS;
        index_replacement =
            (ShpGlyphIndex *)realloc(view->glyph_indexes, (size_t)capacity * sizeof(*index_replacement));
        if (index_replacement == 0)
            return 0;
        view->glyph_indexes = index_replacement;
        view->glyph_index_capacity = capacity;
    }
    view->glyphs[view->glyph_count] = *glyph;
    view->glyph_indexes[view->glyph_index_count].code = glyph->code;
    view->glyph_indexes[view->glyph_index_count].glyph_index = view->glyph_count;
    ++view->glyph_index_count;
    ++view->glyph_count;
    return 1;
}

static int compare_glyph_index(const void *left, const void *right)
{
    const ShpGlyphIndex *a = (const ShpGlyphIndex *)left;
    const ShpGlyphIndex *b = (const ShpGlyphIndex *)right;
    if (a->code < b->code)
        return -1;
    if (a->code > b->code)
        return 1;
    if (a->glyph_index < b->glyph_index)
        return -1;
    if (a->glyph_index > b->glyph_index)
        return 1;
    return 0;
}

void fe_shp_sort_glyph_indexes(FontEngineShpView *view)
{
    if (view != 0 && view->glyph_index_count > 1u)
        qsort(view->glyph_indexes, view->glyph_index_count, sizeof(*view->glyph_indexes),
              compare_glyph_index);
}

void fe_shp_release(FontEngineShpView *view)
{
    uint32_t index;
    if (view == 0)
        return;
    for (index = 0u; index < view->glyph_count; ++index)
        free(view->glyphs[index].instructions);
    free(view->glyphs);
    free(view->glyph_indexes);
    memset(view, 0, sizeof(*view));
}
