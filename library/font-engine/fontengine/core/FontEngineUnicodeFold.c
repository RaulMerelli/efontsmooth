#include "fontengine/core/FontEngineUnicodeFold.h"

typedef struct FontEngineFoldCursor {
    const uint16_t *text;
    uint32_t length;
    uint32_t offset;
    uint32_t pending[3];
    uint32_t pending_count;
    uint32_t pending_index;
} FontEngineFoldCursor;

static int find_range(const FontEngineUnicodeFoldRange *ranges, uint32_t count, uint32_t scalar,
                      int32_t *out_delta)
{
    uint32_t low = 0u;
    uint32_t high = count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        if (scalar < ranges[middle].first)
            high = middle;
        else if (scalar > ranges[middle].last)
            low = middle + 1u;
        else {
            *out_delta = ranges[middle].delta;
            return 1;
        }
    }
    return 0;
}

static uint32_t fold_scalar(uint32_t scalar, uint32_t out_values[3])
{
    uint32_t low = 0u;
    uint32_t high = font_engine_fold_expansions_count;
    int32_t delta;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        if (scalar < font_engine_fold_expansions[middle].source)
            high = middle;
        else if (scalar > font_engine_fold_expansions[middle].source)
            low = middle + 1u;
        else {
            const FontEngineUnicodeExpansion *entry = &font_engine_fold_expansions[middle];
            out_values[0] = entry->values[0];
            out_values[1] = entry->values[1];
            out_values[2] = entry->values[2];
            return entry->length;
        }
    }
    if (!find_range(font_engine_fold_ranges_a, font_engine_fold_ranges_a_count, scalar, &delta) &&
        !find_range(font_engine_fold_ranges_b, font_engine_fold_ranges_b_count, scalar, &delta))
        delta = 0;
    if (delta < 0)
        scalar -= (uint32_t)(-delta);
    else
        scalar += (uint32_t)delta;
    out_values[0] = scalar;
    out_values[1] = 0u;
    out_values[2] = 0u;
    return 1u;
}

static int next_folded_scalar(FontEngineFoldCursor *cursor, uint32_t *out_scalar)
{
    uint32_t scalar;
    uint16_t first;
    if (cursor->pending_index < cursor->pending_count) {
        *out_scalar = cursor->pending[cursor->pending_index++];
        return 1;
    }
    if (cursor->offset >= cursor->length)
        return 0;
    first = cursor->text[cursor->offset++];
    if (first >= 0xd800u && first <= 0xdbffu) {
        uint16_t second;
        if (cursor->offset >= cursor->length)
            return -1;
        second = cursor->text[cursor->offset++];
        if (second < 0xdc00u || second > 0xdfffu)
            return -1;
        scalar = 0x10000u + (((uint32_t)first - 0xd800u) << 10) + (uint32_t)second - 0xdc00u;
    } else if (first >= 0xdc00u && first <= 0xdfffu) {
        return -1;
    } else {
        scalar = first;
    }
    cursor->pending_count = fold_scalar(scalar, cursor->pending);
    cursor->pending_index = 1u;
    *out_scalar = cursor->pending[0];
    return 1;
}

int font_engine_family_name_equal(const uint16_t *left, uint32_t left_length, const uint16_t *right,
                                      uint32_t right_length)
{
    FontEngineFoldCursor left_cursor;
    FontEngineFoldCursor right_cursor;
    int left_status;
    int right_status;
    uint32_t left_scalar;
    uint32_t right_scalar;
    if (left == 0 || right == 0)
        return 0;
    left_cursor.text = left;
    left_cursor.length = left_length;
    left_cursor.offset = 0u;
    left_cursor.pending_count = 0u;
    left_cursor.pending_index = 0u;
    right_cursor.text = right;
    right_cursor.length = right_length;
    right_cursor.offset = 0u;
    right_cursor.pending_count = 0u;
    right_cursor.pending_index = 0u;
    for (;;) {
        left_status = next_folded_scalar(&left_cursor, &left_scalar);
        right_status = next_folded_scalar(&right_cursor, &right_scalar);
        if (left_status != right_status || left_status < 0)
            return 0;
        if (left_status == 0)
            return 1;
        if (left_scalar != right_scalar)
            return 0;
    }
}
