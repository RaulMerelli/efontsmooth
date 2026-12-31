#include "fontengine/reader/BdfFontReaderInternal.h"
#include "fontengine/reader/BdfCjk.h"
#include <stdlib.h>
#include <string.h>
FontEngineStatus font_engine_open_bdf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineBdfView **out_view)
{
    FontEngineBdfView *view;
    BdfGlyph glyph;
    uint32_t offset = 0u, line_count = 0u, glyph_capacity = 0u, row_capacity = 0u;
    uint32_t declared_glyphs = 0u, parsed_glyphs = 0u, bitmap_rows = 0u;
    uint32_t bitmap_total = 0u, glyph_fields = 0u, global_metric_fields = 0u;
    uint32_t named_codepoint = BDF_UNMAPPED;
    int32_t expected_glyphs = -1;
    int in_glyph = 0, in_bitmap = 0, have_bbox = 0, have_size = 0, saw_end = 0, saw_font = 0;
    int have_encoding = 0, have_advance = 0, have_glyph_bbox = 0;
    int have_global_advance = 0, have_global_scalable_advance = 0;
    int32_t ascent = -1;
    int32_t property_ascent = -1, property_descent = -1;
    int have_property_ascent = 0, have_property_descent = 0;
    int32_t metrics_set = 0;
    int32_t global_advance_x = 0, global_advance_y = 0;
    double global_scalable_advance_x = 0.0, global_scalable_advance_y = 0.0;
    double global_vertical_scalable_advance_x = 0.0, global_vertical_scalable_advance_y = 0.0;
    int32_t global_vertical_advance_x = 0, global_vertical_advance_y = 0;
    int32_t global_vertical_origin_x = 0, global_vertical_origin_y = 0;
    int have_global_vertical_advance = 0, have_global_vertical_origin = 0;
    int in_properties = 0, have_properties = 0, have_content_version = 0;
    BdfCharsetState charset;
    uint32_t expected_properties = 0u, parsed_properties = 0u;
    BdfLine line;
    BdfLine header;
    int is_bdf_22, is_greymap;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 13u || byte_count >= BDF_MAX_BYTES ||
        fe_bdf_next_line(bytes, byte_count, 0u, &header) != 1 || header.length != 13u)
        return FONT_ENGINE_INVALID_FONT;
    is_greymap = 0;
    if (memcmp(header.data, "STARTFONT 2.1", 13u) == 0)
        is_bdf_22 = 0;
    else if (memcmp(header.data, "STARTFONT 2.2", 13u) == 0)
        is_bdf_22 = 1;
    else if (memcmp(header.data, "STARTFONT 2.3", 13u) == 0) {
        is_bdf_22 = 1;
        is_greymap = 1;
    } else
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineBdfView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    memset(&charset, 0, sizeof(charset));
    memset(&glyph, 0, sizeof(glyph));
    while (fe_bdf_next_line(bytes, byte_count, offset, &line) > 0) {
        const unsigned char *key;
        uint32_t key_length = 0u, position = 0u;
        int line_status;
        offset = line.next_offset;
        if (++line_count > BDF_MAX_LINES) {
            fe_bdf_release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        line_status = fe_bdf_token(&line, &position, &key, &key_length);
        /* X11 BDF permits COMMENT lines anywhere before ENDFONT. */
        if (line_status && fe_bdf_token_equal(key, key_length, "COMMENT"))
            continue;
        if (in_bitmap) {
            if (line_status && fe_bdf_token_equal(key, key_length, "ENDCHAR")) {
                if (bitmap_rows != (uint32_t)glyph.height || !fe_bdf_no_arguments(&line, position)) {
                    fe_bdf_release_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                in_bitmap = 0;
                in_glyph = 0;
                if (parsed_glyphs == glyph_capacity) {
                    uint32_t next_capacity = glyph_capacity == 0u ? 64u : glyph_capacity * 2u;
                    BdfGlyph *next;
                    if (next_capacity > BDF_MAX_GLYPHS)
                        next_capacity = BDF_MAX_GLYPHS;
                    next = (BdfGlyph *)realloc(view->glyphs, (size_t)next_capacity * sizeof(*next));
                    if (next == 0) {
                        fe_bdf_release_view(view);
                        return FONT_ENGINE_OUT_OF_MEMORY;
                    }
                    view->glyphs = next;
                    glyph_capacity = next_capacity;
                }
                view->glyphs[parsed_glyphs++] = glyph;
                have_encoding = have_advance = have_glyph_bbox = 0;
                glyph_fields = 0u;
                continue;
            }
            /* Unused bits in the last byte do not belong to the glyph.
               Several X.Org fonts contain nonzero bits there. */
            if (bitmap_rows >= (uint32_t)glyph.height || line.length != glyph.row_bytes * 2u ||
                !fe_bdf_valid_hex_row(line.data, line.length)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (bitmap_total > BDF_MAX_BYTES - glyph.row_bytes) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            bitmap_total += glyph.row_bytes;
            if (view->row_count == row_capacity) {
                uint32_t next_capacity = row_capacity == 0u ? 256u : row_capacity * 2u;
                uint32_t *next;
                if (next_capacity > BDF_MAX_LINES)
                    next_capacity = BDF_MAX_LINES;
                next = (uint32_t *)realloc(view->row_offsets, (size_t)next_capacity * sizeof(*next));
                if (next == 0) {
                    fe_bdf_release_view(view);
                    return FONT_ENGINE_OUT_OF_MEMORY;
                }
                view->row_offsets = next;
                row_capacity = next_capacity;
            }
            view->row_offsets[view->row_count++] = (uint32_t)(line.data - bytes);
            ++bitmap_rows;
            continue;
        }
        if (in_properties) {
            if (line_status && fe_bdf_token_equal(key, key_length, "ENDPROPERTIES")) {
                const unsigned char *extra;
                uint32_t extra_length;
                int charset_status;
                if (parsed_properties != expected_properties ||
                    fe_bdf_token(&line, &position, &extra, &extra_length)) {
                    fe_bdf_release_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                charset_status = fe_bdf_resolve_charset(&charset, &view->code_page);
                if (charset_status < 0) {
                    fe_bdf_release_view(view);
                    return FONT_ENGINE_UNSUPPORTED;
                }
                in_properties = 0;
                continue;
            }
            if (!fe_bdf_valid_property(&line) || parsed_properties >= expected_properties) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            {
                int property_status;
                property_status = fe_bdf_read_integer_property(&line, "FONT_ASCENT", &property_ascent);
                if (property_status > 0 && property_ascent >= 0 &&
                    property_ascent <= (int32_t)BDF_MAX_DIMENSION)
                    have_property_ascent = 1;
                property_status = fe_bdf_read_integer_property(&line, "FONT_DESCENT", &property_descent);
                if (property_status > 0 && property_descent >= 0 &&
                    property_descent <= (int32_t)BDF_MAX_DIMENSION)
                    have_property_descent = 1;
                property_status = fe_bdf_read_charset_property(&line, &charset);
                if (property_status < 0) {
                    fe_bdf_release_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
            }
            ++parsed_properties;
            continue;
        }
        if (!line_status || key[0] == '#')
            continue;
        if (!fe_bdf_valid_keyword_scope(key, key_length, in_glyph)) {
            fe_bdf_release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (fe_bdf_token_equal(key, key_length, "STARTPROPERTIES")) {
            int32_t count;
            if (have_properties || expected_glyphs >= 0 || in_glyph ||
                !fe_bdf_read_values(&line, position, &count, 1u) || count < 0 ||
                count > (int32_t)BDF_MAX_LINES) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            have_properties = 1;
            in_properties = 1;
            expected_properties = (uint32_t)count;
            parsed_properties = 0u;
        } else if (fe_bdf_token_equal(key, key_length, "ENDPROPERTIES")) {
            fe_bdf_release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        } else if (fe_bdf_token_equal(key, key_length, "FONT")) {
            if (saw_font) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            while (position < line.length && (line.data[position] == ' ' || line.data[position] == '\t'))
                ++position;
            view->name_length = line.length - position;
            if (view->name_length >= FONT_ENGINE_READER_NAME_CAPACITY)
                view->name_length = FONT_ENGINE_READER_NAME_CAPACITY - 1u;
            memcpy(view->name, line.data + position, view->name_length);
            saw_font = view->name_length != 0u;
        } else if (fe_bdf_token_equal(key, key_length, "CONTENTVERSION")) {
            int32_t content_version;
            if (!is_bdf_22 || have_content_version || expected_glyphs >= 0 || in_glyph ||
                !fe_bdf_read_values(&line, position, &content_version, 1u)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            have_content_version = 1;
        } else if (fe_bdf_token_equal(key, key_length, "SIZE")) {
            if (have_size || expected_glyphs >= 0 ||
                !fe_bdf_read_size(&line, position, is_greymap, &view->bits_per_pixel)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            have_size = 1;
        } else if (fe_bdf_token_equal(key, key_length, "FONTBOUNDINGBOX")) {
            int32_t values[4];
            if (have_bbox || !fe_bdf_read_values(&line, position, values, 4u) || values[0] <= 0 ||
                values[1] <= 0 || values[0] > (int32_t)BDF_MAX_DIMENSION ||
                values[1] > (int32_t)BDF_MAX_DIMENSION || values[2] < -(int32_t)BDF_MAX_DIMENSION ||
                values[2] > (int32_t)BDF_MAX_DIMENSION || values[3] < -(int32_t)BDF_MAX_DIMENSION ||
                values[3] > (int32_t)BDF_MAX_DIMENSION) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            view->cell_width = values[0];
            view->cell_height = values[1];
            view->ascent = values[1] + values[3];
            view->descent = values[1] - view->ascent;
            if (view->ascent < 0)
                view->ascent = 0;
            if (view->descent < 0)
                view->descent = 0;
            have_bbox = 1;
        } else if (fe_bdf_token_equal(key, key_length, "FONT_ASCENT")) {
            int32_t value;
            if (!fe_bdf_read_values(&line, position, &value, 1u) || value < 0 ||
                value > (int32_t)BDF_MAX_DIMENSION) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            ascent = value;
        } else if (fe_bdf_token_equal(key, key_length, "METRICSSET")) {
            if (!is_bdf_22 || in_glyph || expected_glyphs >= 0 ||
                !fe_bdf_mark_unique_field(&global_metric_fields, BDF_FIELD_METRICSSET) ||
                !fe_bdf_read_values(&line, position, &metrics_set, 1u) || metrics_set < 0 ||
                metrics_set > 2) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
        } else if (fe_bdf_token_equal(key, key_length, "CHARS")) {
            if (metrics_set == 0 &&
                (global_metric_fields & (BDF_FIELD_DWIDTH1 | BDF_FIELD_SWIDTH1 | BDF_FIELD_VVECTOR)) != 0u) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (!charset.have_registry && !charset.have_encoding && view->code_page == 0u)
                view->code_page = fe_bdf_xlfd_codepage(view->name, view->name_length);
            if (expected_glyphs >= 0 || !fe_bdf_read_values(&line, position, &expected_glyphs, 1u) ||
                expected_glyphs <= 0 || expected_glyphs > (int32_t)BDF_MAX_GLYPHS) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
        } else if (fe_bdf_token_equal(key, key_length, "STARTCHAR")) {
            uint32_t name_start = position, name_end = line.length, name_length;
            while (name_start < line.length &&
                   (line.data[name_start] == ' ' || line.data[name_start] == '\t'))
                ++name_start;
            while (name_end > name_start &&
                   (line.data[name_end - 1u] == ' ' || line.data[name_end - 1u] == '\t'))
                --name_end;
            name_length = name_end - name_start;
            if (in_glyph || expected_glyphs < 0 || declared_glyphs >= (uint32_t)expected_glyphs) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (name_length == 0u || name_length > 65535u) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            ++declared_glyphs;
            memset(&glyph, 0, sizeof(glyph));
            glyph.codepoint = BDF_UNMAPPED;
            glyph.ordinal = declared_glyphs - 1u;
            named_codepoint = view->code_page == BDF_FONT_SPECIFIC
                                  ? fe_bdf_named_codepoint(line.data + name_start, name_length)
                                  : BDF_UNMAPPED;
            glyph.metrics_set = (uint32_t)metrics_set;
            glyph.advance = global_advance_x;
            glyph.advance_y = global_advance_y;
            glyph.have_scalable_advance = (unsigned char)have_global_scalable_advance;
            glyph.have_vertical_advance = (unsigned char)have_global_vertical_advance;
            glyph.have_vertical_origin = (unsigned char)have_global_vertical_origin;
            glyph.have_vertical_scalable_width = view->have_global_vertical_scalable_width;
            glyph.scalable_advance_x = global_scalable_advance_x;
            glyph.scalable_advance_y = global_scalable_advance_y;
            glyph.vertical_scalable_advance_x = global_vertical_scalable_advance_x;
            glyph.vertical_scalable_advance_y = global_vertical_scalable_advance_y;
            glyph.vertical_advance_x = global_vertical_advance_x;
            glyph.vertical_advance_y = global_vertical_advance_y;
            glyph.vertical_origin_x = global_vertical_origin_x;
            glyph.vertical_origin_y = global_vertical_origin_y;
            have_advance = have_global_advance;
            in_glyph = 1;
        } else if (in_glyph && fe_bdf_token_equal(key, key_length, "ENCODING")) {
            if (!fe_bdf_read_encoding(&line, position, view->code_page, &glyph, &glyph_fields)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (view->code_page == BDF_FONT_SPECIFIC && glyph.codepoint != BDF_UNMAPPED)
                glyph.codepoint = named_codepoint;
            have_encoding = 1;
        } else if (fe_bdf_token_equal(key, key_length, "DWIDTH")) {
            int32_t horizontal, vertical = 0;
            uint32_t p = position;
            const unsigned char *value;
            uint32_t value_length;
            if (!fe_bdf_mark_unique_field(in_glyph ? &glyph_fields : &global_metric_fields,
                                           BDF_FIELD_DWIDTH) ||
                !fe_bdf_token(&line, &p, &value, &value_length) ||
                !fe_bdf_parse_integer(value, value_length, &horizontal) ||
                horizontal < -(int32_t)BDF_MAX_DIMENSION || horizontal > (int32_t)BDF_MAX_DIMENSION) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (fe_bdf_token(&line, &p, &value, &value_length)) {
                if (!fe_bdf_parse_integer(value, value_length, &vertical) ||
                    vertical < -(int32_t)BDF_MAX_DIMENSION || vertical > (int32_t)BDF_MAX_DIMENSION ||
                    fe_bdf_token(&line, &p, &value, &value_length)) {
                    fe_bdf_release_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
            }
            if (in_glyph) {
                glyph.advance = horizontal;
                glyph.advance_y = vertical;
                have_advance = 1;
            } else {
                if (!is_bdf_22 || expected_glyphs >= 0) {
                    fe_bdf_release_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                global_advance_x = horizontal;
                global_advance_y = vertical;
                have_global_advance = 1;
            }
        } else if (fe_bdf_token_equal(key, key_length, "SWIDTH")) {
            double values[2];
            if (!fe_bdf_read_number_values(&line, position, values, 2u) ||
                !fe_bdf_mark_unique_field(in_glyph ? &glyph_fields : &global_metric_fields,
                                           BDF_FIELD_SWIDTH) ||
                (!in_glyph && (!is_bdf_22 || expected_glyphs >= 0))) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (in_glyph) {
                glyph.scalable_advance_x = values[0];
                glyph.scalable_advance_y = values[1];
                glyph.have_scalable_advance = 1u;
            } else {
                global_scalable_advance_x = values[0];
                global_scalable_advance_y = values[1];
                have_global_scalable_advance = 1;
            }
        } else if (fe_bdf_token_equal(key, key_length, "DWIDTH1")) {
            int32_t values[2];
            if (!is_bdf_22 || !fe_bdf_read_values(&line, position, values, 2u) ||
                !fe_bdf_mark_unique_field(in_glyph ? &glyph_fields : &global_metric_fields,
                                           BDF_FIELD_DWIDTH1) ||
                values[0] < -(int32_t)BDF_MAX_DIMENSION || values[0] > (int32_t)BDF_MAX_DIMENSION ||
                values[1] < -(int32_t)BDF_MAX_DIMENSION || values[1] > (int32_t)BDF_MAX_DIMENSION ||
                (in_glyph == 0 && expected_glyphs >= 0) || (in_glyph != 0 && metrics_set == 0)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (in_glyph != 0) {
                glyph.vertical_advance_x = values[0];
                glyph.vertical_advance_y = values[1];
                glyph.have_vertical_advance = 1u;
            } else {
                global_vertical_advance_x = values[0];
                global_vertical_advance_y = values[1];
                have_global_vertical_advance = 1;
            }
        } else if (fe_bdf_token_equal(key, key_length, "SWIDTH1")) {
            double values[2];
            if (!is_bdf_22 || !fe_bdf_read_number_values(&line, position, values, 2u) ||
                !fe_bdf_mark_unique_field(in_glyph ? &glyph_fields : &global_metric_fields,
                                           BDF_FIELD_SWIDTH1) ||
                (in_glyph == 0 && expected_glyphs >= 0) || (in_glyph != 0 && metrics_set == 0)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (in_glyph != 0) {
                glyph.have_vertical_scalable_width = 1u;
                glyph.vertical_scalable_advance_x = values[0];
                glyph.vertical_scalable_advance_y = values[1];
            } else {
                view->have_global_vertical_scalable_width = 1u;
                global_vertical_scalable_advance_x = values[0];
                global_vertical_scalable_advance_y = values[1];
            }
        } else if (fe_bdf_token_equal(key, key_length, "VVECTOR")) {
            int32_t values[2];
            if (!is_bdf_22 || !fe_bdf_read_values(&line, position, values, 2u) ||
                !fe_bdf_mark_unique_field(in_glyph ? &glyph_fields : &global_metric_fields,
                                           BDF_FIELD_VVECTOR) ||
                values[0] < -(int32_t)BDF_MAX_DIMENSION || values[0] > (int32_t)BDF_MAX_DIMENSION ||
                values[1] < -(int32_t)BDF_MAX_DIMENSION || values[1] > (int32_t)BDF_MAX_DIMENSION ||
                (in_glyph == 0 && expected_glyphs >= 0) || (in_glyph != 0 && metrics_set == 0)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (in_glyph != 0) {
                glyph.vertical_origin_x = values[0];
                glyph.vertical_origin_y = values[1];
                glyph.have_vertical_origin = 1u;
            } else {
                global_vertical_origin_x = values[0];
                global_vertical_origin_y = values[1];
                have_global_vertical_origin = 1;
            }
        } else if (in_glyph && fe_bdf_token_equal(key, key_length, "ATTRIBUTES")) {
            if (!fe_bdf_mark_unique_field(&glyph_fields, BDF_FIELD_ATTRIBUTES) ||
                !fe_bdf_read_attributes(&line, position, &glyph.attributes)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
        } else if (in_glyph && fe_bdf_token_equal(key, key_length, "BBX")) {
            int32_t values[4];
            if (!fe_bdf_mark_unique_field(&glyph_fields, BDF_FIELD_BBX) ||
                !fe_bdf_read_values(&line, position, values, 4u) || values[0] < 0 || values[1] < 0 ||
                values[0] > (int32_t)BDF_MAX_DIMENSION || values[1] > (int32_t)BDF_MAX_DIMENSION ||
                values[2] < -(int32_t)BDF_MAX_DIMENSION || values[2] > (int32_t)BDF_MAX_DIMENSION ||
                values[3] < -(int32_t)BDF_MAX_DIMENSION || values[3] > (int32_t)BDF_MAX_DIMENSION) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            glyph.width = values[0];
            glyph.height = values[1];
            glyph.bearing_x = values[2];
            glyph.bearing_y = values[3] + values[1];
            glyph.row_bytes = ((uint32_t)values[0] * view->bits_per_pixel + 7u) / 8u;
            have_glyph_bbox = 1;
        } else if (in_glyph && fe_bdf_token_equal(key, key_length, "BITMAP")) {
            if (!fe_bdf_no_arguments(&line, position) || !have_encoding ||
                (metrics_set != 1 && (!have_advance || !glyph.have_scalable_advance)) || !have_glyph_bbox ||
                (metrics_set != 0 && (!glyph.have_vertical_advance || !glyph.have_vertical_origin ||
                                      !glyph.have_vertical_scalable_width))) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            bitmap_rows = 0u;
            glyph.row_index = view->row_count;
            in_bitmap = 1;
        } else if (fe_bdf_token_equal(key, key_length, "ENDFONT")) {
            if (!fe_bdf_no_arguments(&line, position)) {
                fe_bdf_release_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            saw_end = 1;
            break;
        }
    }
    if (line_count > BDF_MAX_LINES || in_glyph || in_bitmap || in_properties || !saw_end ||
        fe_bdf_has_trailing_data(bytes, byte_count, offset) || !saw_font || !have_size || !have_bbox ||
        expected_glyphs < 0 || declared_glyphs != (uint32_t)expected_glyphs ||
        parsed_glyphs != (uint32_t)expected_glyphs) {
        fe_bdf_release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (ascent >= 0) {
        view->ascent = ascent;
        view->descent = view->cell_height > ascent ? view->cell_height - ascent : 0;
    }
    if (have_property_ascent)
        view->ascent = property_ascent;
    if (have_property_descent)
        view->descent = property_descent;
    view->metrics_set = (uint32_t)metrics_set;
    view->glyph_count = parsed_glyphs;
    qsort(view->glyphs, view->glyph_count, sizeof(*view->glyphs), fe_bdf_compare_glyphs);
    view->glyph_indices = (uint32_t *)malloc((size_t)parsed_glyphs * sizeof(*view->glyph_indices));
    if (view->glyph_indices == 0) {
        fe_bdf_release_view(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    {
        uint32_t index;
        for (index = 0u; index < parsed_glyphs; ++index)
            view->glyph_indices[view->glyphs[index].ordinal] = index;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}
