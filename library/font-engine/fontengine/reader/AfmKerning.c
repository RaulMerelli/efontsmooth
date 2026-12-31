#include "fontengine/reader/AfmFontReaderInternal.h"
#include "fontengine/reader/AfmText.h"

#include <stdlib.h>
#include <string.h>

#define AFM_MAX_KERN_PAIRS 1000000u

static int token_equal(const unsigned char *token, uint32_t length, const char *expected)
{
    size_t expected_length = strlen(expected);
    return length == (uint32_t)expected_length && memcmp(token, expected, expected_length) == 0;
}

static uint32_t split_tokens(const unsigned char *line, uint32_t length, const unsigned char **tokens,
                             uint32_t *lengths, uint32_t capacity)
{
    uint32_t count = 0u, position = 0u;
    while (position < length) {
        while (position < length && (line[position] == ' ' || line[position] == '\t'))
            ++position;
        if (position == length)
            break;
        if (count == capacity)
            return capacity + 1u;
        tokens[count] = line + position;
        while (position < length && line[position] != ' ' && line[position] != '\t')
            ++position;
        lengths[count] = (uint32_t)(line + position - tokens[count]);
        ++count;
    }
    return count;
}

int fe_afm_track_kern_start(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    static const char prefix[] = "StartTrackKern";
    uint32_t position = (uint32_t)(sizeof(prefix) - 1u);
    int32_t expected;
    if (view == 0 || line == 0 || length < position || memcmp(line, prefix, position) != 0)
        return 0;
    if (view->in_kern_data == 0 || view->in_track_kern != 0 || view->saw_track_kern != 0 ||
        position >= length || (line[position] != ' ' && line[position] != '\t'))
        return -1;
    while (position < length && (line[position] == ' ' || line[position] == '\t'))
        ++position;
    if (!fe_afm_parse_integer(line + position, length - position, 0, AFM_MAX_KERN_PAIRS, &expected))
        return -1;
    view->track_kern_expected = (uint32_t)expected;
    view->track_kern_count = 0u;
    view->in_track_kern = 1;
    return 1;
}

int fe_afm_track_kern_record(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    const unsigned char *tokens[6];
    uint32_t lengths[6], count, index, next;
    int32_t degree;
    AfmTrackKern *items;
    AfmTrackKern record;
    if (view == 0 || line == 0 || view->in_track_kern == 0)
        return 0;
    count = split_tokens(line, length, tokens, lengths, 6u);
    if (count != 6u || !token_equal(tokens[0], lengths[0], "TrackKern") ||
        !fe_afm_parse_integer(tokens[1], lengths[1], INT32_MIN, INT32_MAX, &degree) ||
        !fe_afm_parse_number(tokens[2], lengths[2], &record.min_point_size) ||
        !fe_afm_parse_number(tokens[3], lengths[3], &record.min_kern) ||
        !fe_afm_parse_number(tokens[4], lengths[4], &record.max_point_size) ||
        !fe_afm_parse_number(tokens[5], lengths[5], &record.max_kern) || record.min_point_size < 0.0 ||
        record.max_point_size <= record.min_point_size || view->track_kern_count >= view->track_kern_expected)
        return -1;
    for (index = 0u; index < view->track_kern_count; ++index)
        if (view->track_kerns[index].degree == degree)
            return -1;
    record.degree = degree;
    if (view->track_kern_count == view->track_kern_capacity) {
        next = view->track_kern_capacity == 0u ? 8u : view->track_kern_capacity * 2u;
        if (next < view->track_kern_capacity || next > AFM_MAX_KERN_PAIRS)
            next = AFM_MAX_KERN_PAIRS;
        items = (AfmTrackKern *)realloc(view->track_kerns, (size_t)next * sizeof(*items));
        if (items == 0)
            return -2;
        view->track_kerns = items;
        view->track_kern_capacity = next;
    }
    view->track_kerns[view->track_kern_count++] = record;
    return 1;
}

int fe_afm_track_kern_end(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    static const char end[] = "EndTrackKern";
    if (length != sizeof(end) - 1u || memcmp(line, end, sizeof(end) - 1u) != 0)
        return 0;
    if (view == 0 || view->in_track_kern == 0 || view->track_kern_count != view->track_kern_expected)
        return -1;
    view->in_track_kern = 0;
    view->saw_track_kern = 1;
    return 1;
}

int fe_afm_kern_start(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    static const char prefix[] = "StartKernPairs";
    uint32_t direction = 0u, prefix_length = (uint32_t)(sizeof(prefix) - 1u);
    uint32_t count_offset;
    int32_t expected;
    if (view == 0 || line == 0 || length < prefix_length || memcmp(line, prefix, prefix_length) != 0)
        return 0;
    if (length == prefix_length)
        return -1;
    count_offset = prefix_length;
    if (line[count_offset] == '0' || line[count_offset] == '1') {
        direction = (uint32_t)(line[count_offset++] - '0');
    } else if (line[count_offset] != ' ' && line[count_offset] != '\t')
        return -1;
    if (count_offset >= length || (line[count_offset] != ' ' && line[count_offset] != '\t') ||
        view->in_kerning_pairs != 0)
        return -1;
    while (count_offset < length && (line[count_offset] == ' ' || line[count_offset] == '\t'))
        ++count_offset;
    if (!fe_afm_parse_integer(line + count_offset, length - count_offset, 0, AFM_MAX_KERN_PAIRS, &expected))
        return -1;
    view->kerning_direction = direction;
    view->kerning_section_expected = (uint32_t)expected;
    view->kerning_section_count = 0u;
    view->in_kerning_pairs = 1;
    return 1;
}

static int find_glyph_name(const FontEngineAfmView *view, const unsigned char *name, uint32_t length,
                           uint32_t *out_index)
{
    uint32_t index;
    for (index = 0u; index < view->glyph_count; ++index) {
        const AfmMetric *metric = &view->metrics[index];
        if (metric->name_length == length && memcmp(view->bytes + metric->name_offset, name, length) == 0) {
            *out_index = index;
            return 1;
        }
    }
    return 0;
}

static int find_glyph_code(const FontEngineAfmView *view, int32_t code, uint32_t *out_index)
{
    uint32_t index;
    for (index = 0u; index < view->glyph_count; ++index) {
        if (view->metrics[index].codepoint == code) {
            *out_index = index;
            return 1;
        }
    }
    return 0;
}

int fe_afm_kern_pair(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    const unsigned char *tokens[5];
    uint32_t lengths[5], token_count, left, right;
    double x = 0.0, y = 0.0;
    int32_t left_code, right_code;
    AfmKerningPair *pairs;
    if (view == 0 || line == 0 || view->in_kerning_pairs == 0)
        return 0;
    token_count = split_tokens(line, length, tokens, lengths, 5u);
    if (token_count < 4u || token_count > 5u)
        return -1;
    if (token_equal(tokens[0], lengths[0], "KPX")) {
        if (token_count != 4u || !find_glyph_name(view, tokens[1], lengths[1], &left) ||
            !find_glyph_name(view, tokens[2], lengths[2], &right) ||
            !fe_afm_parse_number(tokens[3], lengths[3], &x))
            return -1;
    } else if (token_equal(tokens[0], lengths[0], "KPY")) {
        if (token_count != 4u || !find_glyph_name(view, tokens[1], lengths[1], &left) ||
            !find_glyph_name(view, tokens[2], lengths[2], &right) ||
            !fe_afm_parse_number(tokens[3], lengths[3], &y))
            return -1;
    } else if (token_equal(tokens[0], lengths[0], "KP")) {
        if (token_count != 5u || !find_glyph_name(view, tokens[1], lengths[1], &left) ||
            !find_glyph_name(view, tokens[2], lengths[2], &right) ||
            !fe_afm_parse_number(tokens[3], lengths[3], &x) ||
            !fe_afm_parse_number(tokens[4], lengths[4], &y))
            return -1;
    } else if (token_equal(tokens[0], lengths[0], "KPH")) {
        if (token_count != 5u || !fe_afm_parse_hex_code(tokens[1], lengths[1], &left_code) ||
            !fe_afm_parse_hex_code(tokens[2], lengths[2], &right_code) ||
            !find_glyph_code(view, left_code, &left) || !find_glyph_code(view, right_code, &right) ||
            !fe_afm_parse_number(tokens[3], lengths[3], &x) ||
            !fe_afm_parse_number(tokens[4], lengths[4], &y))
            return -1;
    } else {
        return -1;
    }
    if (view->kerning_section_count >= view->kerning_section_expected ||
        view->kerning_pair_count >= AFM_MAX_KERN_PAIRS)
        return -1;
    if (view->kerning_pair_count == view->kerning_pair_capacity) {
        uint32_t next = view->kerning_pair_capacity == 0u ? 64u : view->kerning_pair_capacity * 2u;
        if (next > AFM_MAX_KERN_PAIRS)
            next = AFM_MAX_KERN_PAIRS;
        pairs = (AfmKerningPair *)realloc(view->kerning_pairs, (size_t)next * sizeof(*pairs));
        if (pairs == 0)
            return -2;
        view->kerning_pairs = pairs;
        view->kerning_pair_capacity = next;
    }
    pairs = view->kerning_pairs;
    pairs[view->kerning_pair_count].left_glyph = left;
    pairs[view->kerning_pair_count].right_glyph = right;
    pairs[view->kerning_pair_count].direction = view->kerning_direction;
    pairs[view->kerning_pair_count].x = x;
    pairs[view->kerning_pair_count].y = y;
    ++view->kerning_pair_count;
    ++view->kerning_section_count;
    return 1;
}

int fe_afm_kern_end(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    static const char end[] = "EndKernPairs";
    if (length != sizeof(end) - 1u || memcmp(line, end, sizeof(end) - 1u) != 0)
        return 0;
    if (view == 0 || view->in_kerning_pairs == 0 ||
        view->kerning_section_count != view->kerning_section_expected)
        return -1;
    view->in_kerning_pairs = 0;
    return 1;
}

static int compare_pairs(const void *left, const void *right)
{
    const AfmKerningPair *a = (const AfmKerningPair *)left;
    const AfmKerningPair *b = (const AfmKerningPair *)right;
    if (a->direction != b->direction)
        return a->direction < b->direction ? -1 : 1;
    if (a->left_glyph != b->left_glyph)
        return a->left_glyph < b->left_glyph ? -1 : 1;
    if (a->right_glyph != b->right_glyph)
        return a->right_glyph < b->right_glyph ? -1 : 1;
    return 0;
}

void fe_afm_kern_sort(FontEngineAfmView *view)
{
    uint32_t index, output = 0u;
    if (view->kerning_pair_count > 1u)
        qsort(view->kerning_pairs, view->kerning_pair_count, sizeof(*view->kerning_pairs), compare_pairs);
    for (index = 0u; index < view->kerning_pair_count; ++index) {
        AfmKerningPair *pair = &view->kerning_pairs[index];
        if (output != 0u && compare_pairs(&view->kerning_pairs[output - 1u], pair) == 0) {
            view->kerning_pairs[output - 1u].x += pair->x;
            view->kerning_pairs[output - 1u].y += pair->y;
        } else {
            if (output != index)
                view->kerning_pairs[output] = *pair;
            ++output;
        }
    }
    view->kerning_pair_count = output;
}

FontEngineStatus fe_afm_kern_adjustment(const FontEngineAfmView *view, uint32_t left_glyph,
                                            uint32_t right_glyph, uint32_t direction, double *out_x,
                                            double *out_y)
{
    uint32_t low = 0u, high;
    AfmKerningPair key;
    if (view == 0 || out_x == 0 || out_y == 0 || direction > 1u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&key, 0, sizeof(key));
    key.direction = direction;
    key.left_glyph = left_glyph;
    key.right_glyph = right_glyph;
    high = view->kerning_pair_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (compare_pairs(&view->kerning_pairs[middle], &key) < 0)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low == view->kerning_pair_count || compare_pairs(&view->kerning_pairs[low], &key) != 0)
        return FONT_ENGINE_NOT_FOUND;
    *out_x = view->kerning_pairs[low].x;
    *out_y = view->kerning_pairs[low].y;
    return FONT_ENGINE_OK;
}
