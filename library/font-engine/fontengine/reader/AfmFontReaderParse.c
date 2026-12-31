#include "fontengine/reader/AfmFontReader.h"
#include "fontengine/reader/AfmFontReaderInternal.h"
#include "fontengine/reader/AfmText.h"

#include <stdlib.h>
#include <string.h>

#define AFM_MAX_LINE 65536u
#define AFM_MAX_GLYPHS 1000000u

static int afm_composite_keyword(const unsigned char *line, uint32_t length, const char *keyword)
{
    uint32_t keyword_length = (uint32_t)strlen(keyword);
    return length >= keyword_length && memcmp(line, keyword, keyword_length) == 0 &&
           (length == keyword_length || line[keyword_length] == ' ' || line[keyword_length] == '\t');
}

static int afm_composite_token(const unsigned char *line, uint32_t length, uint32_t *position,
                               uint32_t *out_start, uint32_t *out_length)
{
    while (*position < length && (line[*position] == ' ' || line[*position] == '\t'))
        ++*position;
    if (*position == length || line[*position] == ';')
        return 0;
    *out_start = *position;
    while (*position < length && line[*position] != ' ' && line[*position] != '\t' && line[*position] != ';')
        ++*position;
    *out_length = *position - *out_start;
    return *out_length != 0u;
}

static int afm_composite_semicolon(const unsigned char *line, uint32_t length, uint32_t *position)
{
    while (*position < length && (line[*position] == ' ' || line[*position] == '\t'))
        ++*position;
    if (*position == length || line[*position] != ';')
        return 0;
    ++*position;
    return 1;
}

static int afm_composite_append_part(FontEngineAfmView *view, const AfmCompositePart *part)
{
    uint32_t next;
    AfmCompositePart *items;
    if (view->composite_part_count >= AFM_MAX_GLYPHS)
        return 0;
    if (view->composite_part_count == view->composite_part_capacity) {
        next = view->composite_part_capacity == 0u ? 16u : view->composite_part_capacity * 2u;
        if (next < view->composite_part_capacity || next > AFM_MAX_GLYPHS)
            next = AFM_MAX_GLYPHS;
        items = (AfmCompositePart *)realloc(view->composite_parts, (size_t)next * sizeof(*items));
        if (items == 0)
            return -1;
        view->composite_parts = items;
        view->composite_part_capacity = next;
    }
    view->composite_parts[view->composite_part_count++] = *part;
    return 1;
}

static int afm_composite_record(FontEngineAfmView *view, const unsigned char *line, uint32_t line_offset,
                                uint32_t length)
{
    uint32_t position = 0u, token_start, token_length, part_index;
    int32_t expected_parts;
    AfmComposite composite;
    if (!afm_composite_token(line, length, &position, &token_start, &token_length) || token_length != 2u ||
        memcmp(line + token_start, "CC", 2u) != 0 ||
        !afm_composite_token(line, length, &position, &composite.name_offset, &composite.name_length) ||
        !afm_composite_token(line, length, &position, &token_start, &token_length) ||
        !fe_afm_parse_integer(line + token_start, token_length, 1, AFM_MAX_GLYPHS, &expected_parts) ||
        !afm_composite_semicolon(line, length, &position))
        return 0;
    composite.name_offset += line_offset;
    composite.part_first = view->composite_part_count;
    composite.part_count = (uint32_t)expected_parts;
    for (part_index = 0u; part_index < composite.part_count; ++part_index) {
        AfmCompositePart part;
        int append_status;
        if (!afm_composite_token(line, length, &position, &token_start, &token_length) ||
            token_length != 3u || memcmp(line + token_start, "PCC", 3u) != 0 ||
            !afm_composite_token(line, length, &position, &part.name_offset, &part.name_length) ||
            !afm_composite_token(line, length, &position, &token_start, &token_length) ||
            !fe_afm_parse_number(line + token_start, token_length, &part.delta_x) ||
            !afm_composite_token(line, length, &position, &token_start, &token_length) ||
            !fe_afm_parse_number(line + token_start, token_length, &part.delta_y) ||
            !afm_composite_semicolon(line, length, &position))
            return 0;
        part.name_offset += line_offset;
        append_status = afm_composite_append_part(view, &part);
        if (append_status <= 0)
            return append_status == 0 ? 0 : -1;
    }
    while (position < length && (line[position] == ' ' || line[position] == '\t'))
        ++position;
    if (position != length || view->composite_count >= view->composite_expected)
        return 0;
    for (part_index = 0u; part_index < view->composite_count; ++part_index) {
        const AfmComposite *prior = &view->composites[part_index];
        if (prior->name_length == composite.name_length &&
            memcmp(view->bytes + prior->name_offset, view->bytes + composite.name_offset,
                   composite.name_length) == 0)
            return 0;
    }
    if (view->composite_count == view->composite_capacity) {
        uint32_t next = view->composite_capacity == 0u ? 16u : view->composite_capacity * 2u;
        AfmComposite *items;
        if (next < view->composite_capacity || next > view->composite_expected)
            next = view->composite_expected;
        items = (AfmComposite *)realloc(view->composites, (size_t)next * sizeof(*items));
        if (items == 0)
            return -1;
        view->composites = items;
        view->composite_capacity = next;
    }
    view->composites[view->composite_count++] = composite;
    return 1;
}

FontEngineStatus fe_afm_parse(FontEngineAfmView *view)
{
    uint32_t position = 0u, metric_capacity = 0u, line_count = 0u;
    int in_metrics = 0, ended_metrics = 0, ended_font = 0, saw_header = 0;
    while (position < view->byte_count) {
        uint32_t start = position, length, trimmed_start, trimmed_length;
        const unsigned char *line;
        while (position < view->byte_count && view->bytes[position] != '\n' && view->bytes[position] != '\r')
            ++position;
        length = position - start;
        if (position < view->byte_count && view->bytes[position++] == '\r' && position < view->byte_count &&
            view->bytes[position] == '\n')
            ++position;
        if (length > AFM_MAX_LINE || ++line_count > AFM_MAX_GLYPHS + 10000u)
            return FONT_ENGINE_INVALID_FONT;
        line = view->bytes + start;
        trimmed_start = 0u;
        trimmed_length = length;
        fe_afm_trim_span(line, &trimmed_start, &trimmed_length);
        line += trimmed_start;
        if (!saw_header) {
            static const char header[] = "StartFontMetrics ";
            uint32_t dot = (uint32_t)(sizeof(header) - 1u);
            if (trimmed_length == 0u || line[0] == '%' || trimmed_length <= dot + 2u ||
                memcmp(line, header, dot) != 0)
                return FONT_ENGINE_INVALID_FONT;
            while (dot < trimmed_length && line[dot] >= '0' && line[dot] <= '9')
                ++dot;
            if (dot >= trimmed_length || line[dot++] != '.')
                return FONT_ENGINE_INVALID_FONT;
            if (dot >= trimmed_length)
                return FONT_ENGINE_INVALID_FONT;
            while (dot < trimmed_length && line[dot] >= '0' && line[dot] <= '9')
                ++dot;
            if (dot != trimmed_length)
                return FONT_ENGINE_INVALID_FONT;
            saw_header = 1;
            continue;
        }
        if (trimmed_length == 0u || line[0] == '%')
            continue;
        if (view->in_composites != 0) {
            if (trimmed_length == 13u && memcmp(line, "EndComposites", 13u) == 0) {
                if (view->composite_count != view->composite_expected)
                    return FONT_ENGINE_INVALID_FONT;
                view->in_composites = 0;
                view->saw_composites = 1;
                continue;
            }
            {
                int result = afm_composite_record(view, line, start + trimmed_start, trimmed_length);
                if (result == -1)
                    return FONT_ENGINE_OUT_OF_MEMORY;
                if (result != 1)
                    return FONT_ENGINE_INVALID_FONT;
            }
            continue;
        }
        if (afm_composite_keyword(line, trimmed_length, "StartComposites")) {
            int32_t expected;
            if (view->saw_composites != 0 || in_metrics || view->in_direction || view->in_kern_data != 0 ||
                view->in_kerning_pairs != 0 || view->in_track_kern != 0 ||
                !fe_afm_parse_integer(line + 15u, trimmed_length - 15u, 0, AFM_MAX_GLYPHS, &expected))
                return FONT_ENGINE_INVALID_FONT;
            view->composite_expected = (uint32_t)expected;
            view->in_composites = 1;
            continue;
        }
        if ((trimmed_length >= 2u && memcmp(line, "CC", 2u) == 0 &&
             (trimmed_length == 2u || line[2] == ' ' || line[2] == '\t')) ||
            (trimmed_length >= 3u && memcmp(line, "PCC", 3u) == 0 &&
             (trimmed_length == 3u || line[3] == ' ' || line[3] == '\t')) ||
            (trimmed_length == 13u && memcmp(line, "EndComposites", 13u) == 0))
            return FONT_ENGINE_INVALID_FONT;
        if (trimmed_length > 12u && memcmp(line, "MetricsSets ", 12u) == 0) {
            int32_t count;
            if (view->metrics_sets_declared || view->seen_directions != 0u ||
                !fe_afm_parse_integer(line + 12u, trimmed_length - 12u, 0, 2, &count))
                return FONT_ENGINE_INVALID_FONT;
            view->metrics_sets = (uint32_t)count;
            view->metrics_sets_declared = 1;
            view->metrics_flags |= FONT_ENGINE_AFM_INFO_HAS_METRICS_SETS;
            continue;
        }
        if (trimmed_length > 15u && memcmp(line, "StartDirection ", 15u) == 0) {
            int32_t direction;
            uint32_t mask;
            if (view->in_direction || in_metrics ||
                !fe_afm_parse_integer(line + 15u, trimmed_length - 15u, 0, 2, &direction))
                return FONT_ENGINE_INVALID_FONT;
            mask = direction == 2 ? 3u : 1u << (uint32_t)direction;
            if ((direction == 1 &&
                 (!view->metrics_sets_declared || view->metrics_sets != 1u && view->metrics_sets != 2u)) ||
                (direction == 0 && view->metrics_sets_declared && view->metrics_sets == 1u) ||
                (direction == 2 && (!view->metrics_sets_declared || view->metrics_sets != 2u)) ||
                (view->seen_directions & mask) != 0u)
                return FONT_ENGINE_INVALID_FONT;
            view->seen_directions |= mask;
            view->current_direction = (uint32_t)direction;
            view->in_direction = 1;
            continue;
        }
        if (trimmed_length == 12u && memcmp(line, "EndDirection", 12u) == 0) {
            uint32_t direction = view->current_direction == 2u ? 0u : view->current_direction;
            if (!view->in_direction)
                return FONT_ENGINE_INVALID_FONT;
            if ((view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) &&
                (view->direction_flags[direction] & FONT_ENGINE_AFM_DIR_HAS_FIXED_PITCH) &&
                view->is_fixed_pitch[direction] == 0u)
                return FONT_ENGINE_INVALID_FONT;
            if (view->current_direction == 2u) {
                view->direction_flags[1] = view->direction_flags[0];
                view->is_fixed_pitch[1] = view->is_fixed_pitch[0];
                view->underline_position[1] = view->underline_position[0];
                view->underline_thickness[1] = view->underline_thickness[0];
                view->direction_italic_angle[1] = view->direction_italic_angle[0];
                view->char_width_x[1] = view->char_width_x[0];
                view->char_width_y[1] = view->char_width_y[0];
            }
            view->in_direction = 0;
            continue;
        }
        if (view->in_direction) {
            int result = fe_afm_parse_direction_metric(view, line, trimmed_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                continue;
        }
        if (view->in_track_kern != 0) {
            int result = fe_afm_track_kern_end(view, line, trimmed_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                continue;
            result = fe_afm_track_kern_record(view, line, trimmed_length);
            if (result == -2)
                return FONT_ENGINE_OUT_OF_MEMORY;
            if (result != 1)
                return FONT_ENGINE_INVALID_FONT;
            continue;
        }
        if (trimmed_length == 13u && memcmp(line, "StartKernData", 13u) == 0) {
            if (view->in_kern_data != 0 || view->in_kerning_pairs != 0 || in_metrics || view->in_direction ||
                view->saw_composites)
                return FONT_ENGINE_INVALID_FONT;
            view->in_kern_data = 1;
            continue;
        }
        if (trimmed_length == 11u && memcmp(line, "EndKernData", 11u) == 0) {
            if (view->in_kern_data == 0 || view->in_kerning_pairs != 0)
                return FONT_ENGINE_INVALID_FONT;
            view->in_kern_data = 0;
            continue;
        }
        if (trimmed_length == 12u && memcmp(line, "EndKernPairs", 12u) == 0 && view->in_kern_data == 0)
            return FONT_ENGINE_INVALID_FONT;
        {
            int result = fe_afm_track_kern_start(view, line, trimmed_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                continue;
            if (trimmed_length >= 9u && memcmp(line, "TrackKern", 9u) == 0 && view->in_track_kern == 0)
                return FONT_ENGINE_INVALID_FONT;
            if (trimmed_length == 12u && memcmp(line, "EndTrackKern", 12u) == 0)
                return FONT_ENGINE_INVALID_FONT;
        }
        {
            int result = 0;
            if (view->in_kern_data != 0)
                result = fe_afm_kern_end(view, line, trimmed_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                continue;
            if (view->in_kerning_pairs != 0) {
                result = fe_afm_kern_pair(view, line, trimmed_length);
                if (result == -2)
                    return FONT_ENGINE_OUT_OF_MEMORY;
                if (result != 1)
                    return FONT_ENGINE_INVALID_FONT;
                continue;
            }
            result = fe_afm_kern_start(view, line, trimmed_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0 && view->in_kern_data == 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                continue;
        }
        if (in_metrics && !(trimmed_length == 14u && memcmp(line, "EndCharMetrics", 14u) == 0)) {
            AfmMetric metric;
            int glyph_status =
                fe_afm_parse_glyph(view, line, start + trimmed_start, trimmed_length, &metric);
            if (glyph_status < 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            if (glyph_status == 0 || view->glyph_count >= AFM_MAX_GLYPHS)
                return FONT_ENGINE_INVALID_FONT;
            if (view->glyph_count == metric_capacity) {
                uint32_t next = metric_capacity == 0u ? 64u : metric_capacity * 2u;
                AfmMetric *items;
                if (next > AFM_MAX_GLYPHS)
                    next = AFM_MAX_GLYPHS;
                items = (AfmMetric *)realloc(view->metrics, (size_t)next * sizeof(*items));
                if (items == 0)
                    return FONT_ENGINE_OUT_OF_MEMORY;
                view->metrics = items;
                metric_capacity = next;
            }
            view->metrics[view->glyph_count++] = metric;
            continue;
        }
        if (trimmed_length == 14u && memcmp(line, "EndCharMetrics", 14u) == 0) {
            if (!in_metrics)
                return FONT_ENGINE_INVALID_FONT;
            in_metrics = 0;
            ended_metrics = 1;
            continue;
        }
        if (trimmed_length == 14u && memcmp(line, "EndFontMetrics", 14u) == 0) {
            if (!fe_afm_only_blank_tail(view->bytes, position, view->byte_count))
                return FONT_ENGINE_INVALID_FONT;
            ended_font = 1;
            break;
        }
        if (trimmed_length > 17u && memcmp(line, "StartCharMetrics ", 17u) == 0) {
            int32_t declared;
            if (in_metrics || ended_metrics || view->saw_composites ||
                !fe_afm_parse_integer(line + 17u, trimmed_length - 17u, 0, AFM_MAX_GLYPHS, &declared))
                return FONT_ENGINE_INVALID_FONT;
            view->declared_glyph_count = declared;
            in_metrics = 1;
            continue;
        }
        {
            int result = fe_afm_set_top_field(line, trimmed_length, "FontName", view->font_name,
                                               &view->font_name_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            result = fe_afm_set_top_field(line, trimmed_length, "FamilyName", view->family_name,
                                           &view->family_name_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            result = fe_afm_set_top_field(line, trimmed_length, "FullName", view->full_name,
                                           &view->full_name_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            result =
                fe_afm_set_top_field(line, trimmed_length, "Weight", view->weight, &view->weight_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            result = fe_afm_parse_top_number(line, trimmed_length, "ItalicAngle", &view->italic_angle);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            result = fe_afm_parse_top_number(line, trimmed_length, "Ascender", &view->ascender);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_HAS_ASCENDER;
            result = fe_afm_parse_top_number(line, trimmed_length, "Descender", &view->descender);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_HAS_DESCENDER;
            if (trimmed_length == sizeof("EncodingScheme FontSpecific") - 1u &&
                memcmp(line, "EncodingScheme FontSpecific", trimmed_length) == 0)
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_FONT_SPECIFIC_ENCODING;
            if ((trimmed_length == sizeof("EncodingScheme JIS12-88-CFEncoding") - 1u &&
                 memcmp(line, "EncodingScheme JIS12-88-CFEncoding", trimmed_length) == 0) ||
                (trimmed_length == sizeof("EncodingScheme ExtJIS12-88-CFEncoding") - 1u &&
                 memcmp(line, "EncodingScheme ExtJIS12-88-CFEncoding", trimmed_length) == 0)) {
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_JIS0208_ENCODING;
                if (line[15] == 'E')
                    view->metrics_flags |= FONT_ENGINE_AFM_INFO_EXTENDED_JIS_ENCODING;
            }
            result = fe_afm_parse_top_number(line, trimmed_length, "CapHeight", &view->cap_height);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_HAS_CAP_HEIGHT;
            result = fe_afm_parse_top_number(line, trimmed_length, "XHeight", &view->x_height);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0)
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_HAS_X_HEIGHT;
            result = fe_afm_parse_boolean(line, trimmed_length, "IsFixedV", &view->is_fixed_v);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
            if (result > 0) {
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_HAS_FIXED_V;
            }
            if (trimmed_length > 8u && memcmp(line, "VVector ", 8u) == 0) {
                if (!fe_afm_parse_number_pair(line + 8u, trimmed_length - 8u, &view->vertical_vector_x,
                                               &view->vertical_vector_y))
                    return FONT_ENGINE_INVALID_FONT;
                view->metrics_flags |= FONT_ENGINE_AFM_INFO_HAS_VVECTOR;
            }
            result = fe_afm_parse_bbox(view, line, trimmed_length);
            if (result < 0)
                return FONT_ENGINE_INVALID_FONT;
        }
    }
    if (!saw_header || !ended_font || in_metrics || view->in_direction || view->in_kerning_pairs != 0 ||
        view->in_composites != 0 || view->in_track_kern != 0 || view->in_kern_data != 0 ||
        (view->metrics_sets == 2u && (view->metrics_flags & FONT_ENGINE_AFM_INFO_HAS_VVECTOR) == 0u) ||
        (view->metrics_flags & FONT_ENGINE_AFM_INFO_HAS_FIXED_V &&
         (((view->metrics_flags & FONT_ENGINE_AFM_INFO_HAS_VVECTOR) != 0u) !=
          (view->is_fixed_v != 0u))) ||
        (view->metrics_sets == 0u && view->seen_directions != 0u && view->seen_directions != 1u) ||
        (view->metrics_sets == 1u && view->seen_directions != 2u) ||
        (view->metrics_sets == 2u && view->seen_directions != 3u) ||
        (view->declared_glyph_count >= 0 &&
         (!ended_metrics || view->glyph_count != (uint32_t)view->declared_glyph_count)))
        return FONT_ENGINE_INVALID_FONT;
    if (view->family_name_length == 0u) {
        const unsigned char *fallback = view->full_name_length != 0u ? view->full_name : view->font_name;
        uint32_t fallback_length =
            view->full_name_length != 0u ? view->full_name_length : view->font_name_length;
        if (fallback_length == 0u) {
            fallback = (const unsigned char *)"Adobe Font Metrics";
            fallback_length = 18u;
        }
        memcpy(view->family_name, fallback, fallback_length);
        view->family_name_length = fallback_length;
    }
    view->codes = (AfmCodeIndex *)calloc(view->glyph_count, sizeof(*view->codes));
    if (view->glyph_count != 0u && view->codes == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (position = 0u; position < view->glyph_count; ++position) {
        if (view->metrics[position].codepoint >= 0) {
            view->codes[view->code_count].codepoint = (uint32_t)view->metrics[position].codepoint;
            view->codes[view->code_count].metric_index = position;
            ++view->code_count;
        }
    }
    if (view->code_count > 1u)
        qsort(view->codes, view->code_count, sizeof(*view->codes), fe_afm_compare_codes);
    fe_afm_kern_sort(view);
    return FONT_ENGINE_OK;
}
