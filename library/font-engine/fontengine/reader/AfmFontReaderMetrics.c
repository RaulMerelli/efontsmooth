#include "fontengine/reader/AfmFontReader.h"
#include "fontengine/reader/AfmFontReaderInternal.h"
#include "fontengine/reader/AfmText.h"

#include <stdlib.h>
#include <string.h>

#define AFM_MAX_LINE 65536u
#define AFM_MAX_GLYPHS 1000000u

int fe_afm_parse_number_pair(const unsigned char *bytes, uint32_t length, double *out_x, double *out_y)
{
    uint32_t position = 0u, start;
    while (position < length && (bytes[position] == ' ' || bytes[position] == '\t'))
        ++position;
    start = position;
    while (position < length && bytes[position] != ' ' && bytes[position] != '\t')
        ++position;
    if (!fe_afm_parse_number(bytes + start, position - start, out_x))
        return 0;
    while (position < length && (bytes[position] == ' ' || bytes[position] == '\t'))
        ++position;
    start = position;
    while (position < length && bytes[position] != ' ' && bytes[position] != '\t')
        ++position;
    if (!fe_afm_parse_number(bytes + start, position - start, out_y))
        return 0;
    while (position < length && (bytes[position] == ' ' || bytes[position] == '\t'))
        ++position;
    return position == length;
}

int fe_afm_only_blank_tail(const unsigned char *bytes, uint32_t position, uint32_t length)
{
    while (position < length) {
        unsigned char value = bytes[position++];
        if (value != ' ' && value != '\t' && value != '\r' && value != '\n')
            return 0;
    }
    return 1;
}

static int copy_field(unsigned char *target, uint32_t *out_length, const unsigned char *value,
                      uint32_t length)
{
    if (length >= FONT_ENGINE_READER_NAME_CAPACITY)
        return 0;
    memcpy(target, value, length);
    target[length] = 0u;
    *out_length = length;
    return 1;
}

static int parse_number_quad(const unsigned char *bytes, uint32_t length, double values[4])
{
    uint32_t position = 0u, index;
    for (index = 0u; index < 4u; ++index) {
        uint32_t start;
        while (position < length && (bytes[position] == ' ' || bytes[position] == '\t'))
            ++position;
        start = position;
        while (position < length && bytes[position] != ' ' && bytes[position] != '\t')
            ++position;
        if (start == position || !fe_afm_parse_number(bytes + start, position - start, &values[index]))
            return 0;
    }
    while (position < length && (bytes[position] == ' ' || bytes[position] == '\t'))
        ++position;
    return position == length && values[2] >= values[0] && values[3] >= values[1];
}

static int append_ligature(FontEngineAfmView *view, uint32_t successor_offset, uint32_t successor_length,
                           uint32_t ligature_offset, uint32_t ligature_length)
{
    uint32_t next, maximum = view->byte_count / 6u + 1u;
    AfmLigature *items;
    if (view->ligature_count >= maximum)
        return 0;
    if (view->ligature_count == view->ligature_capacity) {
        next = view->ligature_capacity == 0u ? 32u : view->ligature_capacity * 2u;
        if (next < view->ligature_capacity)
            return 0;
        if (next > maximum)
            next = maximum;
        items = (AfmLigature *)realloc(view->ligatures, (size_t)next * sizeof(*items));
        if (items == 0)
            return -1;
        view->ligatures = items;
        view->ligature_capacity = next;
    }
    view->ligatures[view->ligature_count].successor_offset = successor_offset;
    view->ligatures[view->ligature_count].successor_length = successor_length;
    view->ligatures[view->ligature_count].ligature_offset = ligature_offset;
    view->ligatures[view->ligature_count].ligature_length = ligature_length;
    ++view->ligature_count;
    return 1;
}

int fe_afm_parse_glyph(FontEngineAfmView *view, const unsigned char *line, uint32_t line_offset,
                        uint32_t length, AfmMetric *out_metric)
{
    uint32_t position = 0u;
    int has_code = 0;
    memset(out_metric, 0, sizeof(*out_metric));
    out_metric->codepoint = -1;
    out_metric->ligature_first = view->ligature_count;
    while (position < length) {
        uint32_t start = position, end, value_start, value_length;
        while (position < length && line[position] != ';')
            ++position;
        end = position;
        if (position < length)
            ++position;
        value_start = start;
        value_length = end - start;
        fe_afm_trim_span(line, &value_start, &value_length);
        if (value_length >= 2u && line[value_start + 1u] == 'H' && line[value_start] == 'C') {
            if (!fe_afm_parse_hex_code(line + value_start + 3u, value_length - 3u, &out_metric->codepoint))
                return 0;
            has_code = 1;
        } else if (value_length >= 2u && line[value_start] == 'C' && line[value_start + 1u] == ' ') {
            if (!fe_afm_parse_integer(line + value_start + 2u, value_length - 2u, -1, 0x10ffffu,
                                       &out_metric->codepoint))
                return 0;
            has_code = 1;
        } else if ((value_length >= 3u && memcmp(line + value_start, "WX ", 3u) == 0) ||
                   (value_length >= 4u && memcmp(line + value_start, "W0X ", 4u) == 0)) {
            uint32_t prefix = line[value_start + 1u] == '0' ? 4u : 3u;
            if (!fe_afm_parse_number(line + value_start + prefix, value_length - prefix,
                                      &out_metric->advance))
                return 0;
            out_metric->metric_flags |= FONT_ENGINE_AFM_GLYPH_DIRECTION_0_X;
        } else if (value_length >= 4u && memcmp(line + value_start, "W1X ", 4u) == 0) {
            if (!fe_afm_parse_number(line + value_start + 4u, value_length - 4u,
                                      &out_metric->direction_1_advance_x))
                return 0;
            out_metric->metric_flags |= FONT_ENGINE_AFM_GLYPH_DIRECTION_1_X;
        } else if ((value_length >= 3u && memcmp(line + value_start, "WY ", 3u) == 0) ||
                   (value_length >= 4u && memcmp(line + value_start, "W0Y ", 4u) == 0)) {
            uint32_t prefix = line[value_start + 1u] == '0' ? 4u : 3u;
            if (!fe_afm_parse_number(line + value_start + prefix, value_length - prefix,
                                      &out_metric->advance_y))
                return 0;
            out_metric->metric_flags |= FONT_ENGINE_AFM_GLYPH_DIRECTION_0_Y;
        } else if (value_length >= 4u && memcmp(line + value_start, "W1Y ", 4u) == 0) {
            if (!fe_afm_parse_number(line + value_start + 4u, value_length - 4u,
                                      &out_metric->direction_1_advance_y))
                return 0;
            out_metric->metric_flags |= FONT_ENGINE_AFM_GLYPH_DIRECTION_1_Y;
        } else if ((value_length >= 3u && memcmp(line + value_start, "W ", 2u) == 0) ||
                   (value_length >= 4u && memcmp(line + value_start, "W0 ", 3u) == 0)) {
            uint32_t prefix = line[value_start + 1u] == '0' ? 3u : 2u;
            if (!fe_afm_parse_number_pair(line + value_start + prefix, value_length - prefix,
                                           &out_metric->advance, &out_metric->advance_y))
                return 0;
            out_metric->metric_flags |=
                FONT_ENGINE_AFM_GLYPH_DIRECTION_0_X | FONT_ENGINE_AFM_GLYPH_DIRECTION_0_Y;
        } else if (value_length >= 3u && memcmp(line + value_start, "W1 ", 3u) == 0) {
            if (!fe_afm_parse_number_pair(line + value_start + 3u, value_length - 3u,
                                           &out_metric->direction_1_advance_x,
                                           &out_metric->direction_1_advance_y))
                return 0;
            out_metric->metric_flags |=
                FONT_ENGINE_AFM_GLYPH_DIRECTION_1_X | FONT_ENGINE_AFM_GLYPH_DIRECTION_1_Y;
        } else if (value_length >= 3u && memcmp(line + value_start, "VV ", 3u) == 0) {
            if (!fe_afm_parse_number_pair(line + value_start + 3u, value_length - 3u,
                                           &out_metric->vertical_origin_x, &out_metric->vertical_origin_y))
                return 0;
            out_metric->metric_flags |= FONT_ENGINE_AFM_GLYPH_VERTICAL_ORIGIN;
        } else if (value_length >= 2u && memcmp(line + value_start, "B ", 2u) == 0) {
            double bounds[4];
            if (out_metric->has_bounding_box ||
                !parse_number_quad(line + value_start + 2u, value_length - 2u, bounds))
                return 0;
            out_metric->bounding_box_left = bounds[0];
            out_metric->bounding_box_bottom = bounds[1];
            out_metric->bounding_box_right = bounds[2];
            out_metric->bounding_box_top = bounds[3];
            out_metric->has_bounding_box = 1u;
        } else if (value_length >= 2u && line[value_start] == 'L' && line[value_start + 1u] == ' ') {
            uint32_t successor_start = value_start + 2u, successor_length, ligature_start, ligature_length;
            int append_status;
            while (successor_start < end && (line[successor_start] == ' ' || line[successor_start] == '\t'))
                ++successor_start;
            ligature_start = successor_start;
            while (ligature_start < end && line[ligature_start] != ' ' && line[ligature_start] != '\t')
                ++ligature_start;
            successor_length = ligature_start - successor_start;
            while (ligature_start < end && (line[ligature_start] == ' ' || line[ligature_start] == '\t'))
                ++ligature_start;
            value_start = ligature_start;
            while (ligature_start < end && line[ligature_start] != ' ' && line[ligature_start] != '\t')
                ++ligature_start;
            ligature_length = ligature_start - value_start;
            while (ligature_start < end && (line[ligature_start] == ' ' || line[ligature_start] == '\t'))
                ++ligature_start;
            if (successor_length == 0u || ligature_length == 0u || ligature_start != end)
                return 0;
            append_status = append_ligature(view, line_offset + successor_start, successor_length,
                                            line_offset + value_start, ligature_length);
            if (append_status <= 0)
                return append_status < 0 ? -1 : 0;
            ++out_metric->ligature_count;
        } else if (value_length >= 2u && line[value_start] == 'N' && line[value_start + 1u] == ' ') {
            uint32_t name_start = value_start + 2u;
            uint32_t name_length = value_length - 2u;
            fe_afm_trim_span(line, &name_start, &name_length);
            out_metric->name_offset = line_offset + name_start;
            out_metric->name_length = name_length;
        }
    }
    return has_code ? 1 : 0;
}

int fe_afm_compare_codes(const void *left, const void *right)
{
    const AfmCodeIndex *a = (const AfmCodeIndex *)left;
    const AfmCodeIndex *b = (const AfmCodeIndex *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    return a->metric_index < b->metric_index ? -1 : a->metric_index != b->metric_index;
}

int fe_afm_set_top_field(const unsigned char *line, uint32_t length, const char *key, unsigned char *target,
                          uint32_t *out_length)
{
    uint32_t key_length = (uint32_t)strlen(key);
    if (length <= key_length || memcmp(line, key, key_length) != 0 || line[key_length] != ' ')
        return 0;
    return copy_field(target, out_length, line + key_length + 1u, length - key_length - 1u) ? 1 : -1;
}

int fe_afm_parse_bbox(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    uint32_t position = 9u, index;
    double values[4];
    if (length <= position || memcmp(line, "FontBBox ", position) != 0)
        return 0;
    for (index = 0u; index < 4u; ++index) {
        uint32_t start, token_length;
        while (position < length && (line[position] == ' ' || line[position] == '\t'))
            ++position;
        start = position;
        while (position < length && line[position] != ' ' && line[position] != '\t')
            ++position;
        token_length = position - start;
        if (!fe_afm_parse_number(line + start, token_length, &values[index]))
            return -1;
    }
    while (position < length && (line[position] == ' ' || line[position] == '\t'))
        ++position;
    if (position != length || values[2] < values[0] || values[3] < values[1])
        return -1;
    view->bbox_width = values[2] - values[0];
    view->bbox_height = values[3] - values[1];
    view->bbox_bottom = values[1];
    view->bbox_top = values[3];
    return 1;
}

int fe_afm_parse_top_number(const unsigned char *line, uint32_t length, const char *key, double *out_value)
{
    uint32_t key_length = (uint32_t)strlen(key), start, value_length;
    if (length <= key_length || memcmp(line, key, key_length) != 0 || line[key_length] != ' ')
        return 0;
    start = key_length + 1u;
    value_length = length - start;
    fe_afm_trim_span(line, &start, &value_length);
    return fe_afm_parse_number(line + start, value_length, out_value) ? 1 : -1;
}

int fe_afm_parse_boolean(const unsigned char *line, uint32_t length, const char *key, uint32_t *out_value)
{
    uint32_t key_length = (uint32_t)strlen(key), start, value_length;
    if (length <= key_length || memcmp(line, key, key_length) != 0 || line[key_length] != ' ')
        return 0;
    start = key_length + 1u;
    value_length = length - start;
    fe_afm_trim_span(line, &start, &value_length);
    if (value_length == 4u && memcmp(line + start, "true", 4u) == 0) {
        *out_value = 1u;
        return 1;
    }
    if (value_length == 5u && memcmp(line + start, "false", 5u) == 0) {
        *out_value = 0u;
        return 1;
    }
    return -1;
}

int fe_afm_parse_direction_metric(FontEngineAfmView *view, const unsigned char *line, uint32_t length)
{
    uint32_t direction = view->current_direction == 2u ? 0u : view->current_direction, value;
    double x, y;
    int result;
    result =
        fe_afm_parse_top_number(line, length, "UnderlinePosition", &view->underline_position[direction]);
    if (result != 0) {
        if (result < 0 || (view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_UNDERLINE_POSITION))
            return -1;
        view->direction_flags[direction] |= FONT_ENGINE_AFM_DIR_HAS_UNDERLINE_POSITION;
        return 1;
    }
    result =
        fe_afm_parse_top_number(line, length, "UnderlineThickness", &view->underline_thickness[direction]);
    if (result != 0) {
        if (result < 0 ||
            (view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_UNDERLINE_THICKNESS))
            return -1;
        view->direction_flags[direction] |= FONT_ENGINE_AFM_DIR_HAS_UNDERLINE_THICKNESS;
        return 1;
    }
    result = fe_afm_parse_top_number(line, length, "ItalicAngle", &view->direction_italic_angle[direction]);
    if (result != 0) {
        if (result < 0 || (view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_ITALIC_ANGLE))
            return -1;
        view->direction_flags[direction] |= FONT_ENGINE_AFM_DIR_HAS_ITALIC_ANGLE;
        if (direction == 0u)
            view->italic_angle = view->direction_italic_angle[direction];
        return 1;
    }
    result = fe_afm_parse_boolean(line, length, "IsFixedPitch", &value);
    if (result != 0) {
        if (result < 0 || (view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_FIXED_PITCH))
            return -1;
        view->is_fixed_pitch[direction] = value;
        view->direction_flags[direction] |= FONT_ENGINE_AFM_DIR_HAS_FIXED_PITCH;
        return 1;
    }
    if (length > 9u && memcmp(line, "CharWidth ", 10u) == 0) {
        if ((view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) ||
            !fe_afm_parse_number_pair(line + 10u, length - 10u, &x, &y))
            return -1;
        view->char_width_x[direction] = x;
        view->char_width_y[direction] = y;
        view->direction_flags[direction] |= FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH;
        if (view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_FIXED_PITCH) {
            if (view->is_fixed_pitch[direction] == 0u)
                return -1;
        } else {
            view->is_fixed_pitch[direction] = 1u;
        }
        return 1;
    }
    return 0;
}
