#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineEotInternal.h"

#include <stdlib.h>
#include <string.h>

static uint16_t eot_u16(const unsigned char *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t eot_u32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int is_eot_source(const unsigned char *bytes, uint32_t byte_count)
{
    return bytes != 0 && byte_count >= 36u && eot_u32(bytes) == byte_count && eot_u16(bytes + 34u) == 0x504cu;
}

FontEngineStatus font_engine_eot_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count, FontEngineCachedFace **out_faces)
{
    FontEngineEotView *view = 0;
    FontEngineStatus status;

    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (!is_eot_source(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->specialized.eot.open == 0 || reader->specialized.eot.close == 0 ||
        reader->specialized.eot.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.eot.open(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    status = font_engine_eot_view_faces(view, reader, out_count, out_faces);
    reader->specialized.eot.close(view);
    return status;
}

FontEngineStatus font_engine_eot_view_faces(const FontEngineEotView *view, const FontEngineReaderAbi *reader,
                                               uint32_t *out_count, FontEngineCachedFace **out_faces)
{
    FontEngineEotInfo info;
    FontEngineStatus status;
    uint32_t index;
    *out_count = 0u;
    *out_faces = 0;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.eot.info(view, &info);
    if (status == FONT_ENGINE_OK && info.sfnt_bytes != 0 && info.sfnt_byte_count != 0u)
        status =
            font_engine_count_sfnt_faces(info.sfnt_bytes, info.sfnt_byte_count, out_count, out_faces);
    else if (status == FONT_ENGINE_OK)
        status = FONT_ENGINE_INVALID_FONT;
    if (status != FONT_ENGINE_OK) {
        free(*out_faces);
        *out_faces = 0;
        *out_count = 0u;
        return status;
    }
    if ((info.root_string_byte_count & 1u) != 0u ||
        (info.root_string_byte_count != 0u && info.root_string_utf16le_bytes == 0)) {
        free(*out_faces);
        *out_faces = 0;
        *out_count = 0u;
        return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < *out_count; ++index)
    {
        FontEngineCachedFace *face = &(*out_faces)[index];
        uint32_t unit;
        face->source_kind = FONT_ENGINE_SOURCE_EOT;
        face->eot_fs_type = info.fs_type;
        face->eot_flags = info.flags;
        face->eot_root_string_length = info.root_string_byte_count / 2u;
        if (face->eot_root_string_length == 0u)
            continue;
        face->eot_root_string = (uint16_t *)malloc((size_t)face->eot_root_string_length * sizeof(uint16_t));
        if (face->eot_root_string == 0) {
            uint32_t cleanup;
            for (cleanup = 0u; cleanup <= index; ++cleanup)
                free((*out_faces)[cleanup].eot_root_string);
            free(*out_faces);
            *out_faces = 0;
            *out_count = 0u;
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        for (unit = 0u; unit < face->eot_root_string_length; ++unit)
            face->eot_root_string[unit] = eot_u16(info.root_string_utf16le_bytes + unit * 2u);
    }
    return FONT_ENGINE_OK;
}

/* EOT 4.2.2 compares the requested variation with the physical face.
   Explicit axis coordinates take precedence over the corresponding request. */
static int eot_axis_contains(const FontEngineAxisRange *range, double value)
{
    return range->present && value >= range->minimum && value <= range->maximum;
}

int font_engine_eot_face_matches_style(const FontEngineCachedFace *face,
                                           const FontEngineFontRequest *request)
{
    const FontEngineAxisRange *weight = &face->axes.axis[FE_AXIS_WEIGHT];
    const FontEngineAxisRange *italic = &face->axes.axis[FE_AXIS_ITALIC];
    const FontEngineAxisRange *slant = &face->axes.axis[FE_AXIS_SLANT];
    double wanted_weight = request->weight != 0u ? (double)request->weight : 400.0;
    double wanted_italic = request->style == FONT_ENGINE_STYLE_ITALIC ? 1.0 : 0.0;
    double wanted_slant =
        request->style == FONT_ENGINE_STYLE_OBLIQUE ? -request->oblique_angle_degrees : 0.0;
    int explicit_weight = 0, explicit_italic = 0, explicit_slant = 0;
    uint32_t i;
    if ((face->eot_flags & 0x10u) == 0u)
        return 1;
    for (i = 0u; i < request->variation_axis_count; ++i) {
        const FontEngineVariationAxis *axis = &request->variation_axes[i];
        if (axis->tag == 0x77676874u) {
            wanted_weight = axis->value;
            explicit_weight = 1;
        } else if (axis->tag == 0x6974616cu) {
            wanted_italic = axis->value;
            explicit_italic = 1;
        } else if (axis->tag == 0x736c6e74u) {
            wanted_slant = axis->value;
            explicit_slant = 1;
        }
    }
    if (weight->present) {
        if (!eot_axis_contains(weight, wanted_weight))
            return 0;
    } else if (explicit_weight || wanted_weight != (double)face->info.weight) {
        return 0;
    }
    if (explicit_italic) {
        if (!eot_axis_contains(italic, wanted_italic))
            return 0;
    } else if (request->style == FONT_ENGINE_STYLE_ITALIC) {
        if (!(eot_axis_contains(italic, 1.0) ||
              (!italic->present && face->info.style == FONT_ENGINE_STYLE_ITALIC)))
            return 0;
    } else if (italic->present) {
        if (!eot_axis_contains(italic, 0.0))
            return 0;
    } else if (face->info.style == FONT_ENGINE_STYLE_ITALIC) {
        return 0;
    }
    if (explicit_slant)
        return eot_axis_contains(slant, wanted_slant);
    if (request->style == FONT_ENGINE_STYLE_OBLIQUE)
        return eot_axis_contains(slant, wanted_slant) ||
               (!slant->present && face->info.style == FONT_ENGINE_STYLE_OBLIQUE);
    if (slant->present && !eot_axis_contains(slant, 0.0))
        return 0;
    return face->info.style != FONT_ENGINE_STYLE_OBLIQUE || slant->present;
}

static int url_origin(const uint16_t *url, uint32_t length, uint32_t *out_end)
{
    uint32_t separator = 0u;
    uint32_t index;
    if (url == 0 || length == 0u || out_end == 0)
        return 0;
    while (separator < length && url[separator] != ':') {
        const uint16_t value = url[separator];
        if (!((value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
              (separator != 0u && ((value >= '0' && value <= '9') || value == '+' || value == '-' || value == '.'))))
            return 0;
        ++separator;
    }
    if (separator == 0u || separator + 3u >= length || url[separator] != ':' ||
        url[separator + 1u] != '/' || url[separator + 2u] != '/')
        return 0;
    index = separator + 3u;
    if (index >= length || url[index] == '/' || url[index] == '?' || url[index] == '#' || url[index] == '@')
        return 0;
    while (index < length && url[index] != '/' && url[index] != '?' && url[index] != '#') {
        if (url[index] == '@')
            return 0;
        ++index;
    }
    *out_end = index;
    return 1;
}

static uint16_t ascii_lower(uint16_t value)
{
    return value >= 'A' && value <= 'Z' ? (uint16_t)(value + ('a' - 'A')) : value;
}

static int same_url_origin(const uint16_t *left, uint32_t left_length, const uint16_t *right,
                           uint32_t right_length)
{
    uint32_t left_end, right_end, index;
    if (!url_origin(left, left_length, &left_end) || !url_origin(right, right_length, &right_end) ||
        left_end != right_end)
        return 0;
    for (index = 0u; index < left_end; ++index)
        if (ascii_lower(left[index]) != ascii_lower(right[index]))
            return 0;
    return 1;
}

int font_engine_eot_face_allows_request(const FontEngineCachedFace *face,
                                            const FontEngineFontRequest *request)
{
    uint32_t start = 0u;
    if (face == 0 || request == 0 || face->source_kind != FONT_ENGINE_SOURCE_EOT)
        return 0;
    if ((face->eot_fs_type & 0x0002u) != 0u && (face->eot_fs_type & 0x000cu) == 0u)
        return 0;
    if (face->eot_root_string_length == 0u)
        return 1;
    if (request->struct_size < sizeof(*request) || request->document_url == 0 ||
        request->document_url_length == 0u)
        return 0;
    while (start < face->eot_root_string_length) {
        uint32_t end = start;
        while (end < face->eot_root_string_length && face->eot_root_string[end] != 0u)
            ++end;
        if (end > start && same_url_origin(face->eot_root_string + start, end - start,
                                           request->document_url, request->document_url_length))
            return 1;
        start = end + 1u;
    }
    return 0;
}

FontEngineStatus font_engine_resolved_eot_sfnt_info(const FontEngineFont *font, FontEngineSfntInfo *info)
{
    const FontEngineReaderAbi *reader;
    const FontEngineSfntView *view;
    if (font == 0 || font->eot_view == 0 || font->sfnt_view == 0)
        return FONT_ENGINE_UNSUPPORTED;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    view = font->sfnt_default_view != 0 ? font->sfnt_default_view : font->sfnt_view;
    return reader->sfnt_info(view, info);
}

FontEngineStatus font_engine_open_eot_sfnt(FontEngine *engine, FontEngineFont *font,
                                                  const FontEngineReaderAbi *reader)
{
    FontEngineEotInfo info;
    FontEngineSfntInfo eudc_info;
    FontEngineStatus status;

    if (engine == 0 || font == 0 || reader == 0 || reader->specialized.eot.open == 0 || reader->specialized.eot.close == 0 ||
        reader->specialized.eot.info == 0 || reader->open_sfnt == 0 || reader->close_sfnt == 0 ||
        reader->sfnt_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (engine->catalog_eot_view != 0 && engine->catalog_eot_identity == font->source_identity) {
        font->eot_view = engine->catalog_eot_view;
        engine->catalog_eot_view = 0;
    } else {
        status = reader->specialized.eot.open(font->source_bytes, font->source_byte_count, &font->eot_view);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.eot.info(font->eot_view, &info);
    if (status == FONT_ENGINE_OK && info.sfnt_bytes != 0 && info.sfnt_byte_count != 0u)
        status = reader->open_sfnt(info.sfnt_bytes, info.sfnt_byte_count, font->face_index, &font->sfnt_view);
    else if (status == FONT_ENGINE_OK)
        status = FONT_ENGINE_INVALID_FONT;
    if (status == FONT_ENGINE_OK && info.eudc_sfnt_bytes != 0 && info.eudc_sfnt_byte_count != 0u) {
        FontEngineFont *eudc_font;
        if (engine->next_face_identity == 0u || engine->next_face_identity == (uint64_t)-1) {
            status = FONT_ENGINE_UNSUPPORTED;
        } else {
            eudc_font = (FontEngineFont *)calloc(1u, sizeof(*eudc_font));
            if (eudc_font == 0) {
                status = FONT_ENGINE_OUT_OF_MEMORY;
            } else {
                eudc_font->face_identity = engine->next_face_identity++;
                eudc_font->source_identity = font->source_identity;
                eudc_font->source_kind = FONT_ENGINE_SOURCE_SFNT;
                eudc_font->face_index = 0u;
                eudc_font->matched_family_index = font->matched_family_index;
                eudc_font->em_size = font->em_size;
                eudc_font->device_pixels_per_unit = font->device_pixels_per_unit;
                eudc_font->point_size = font->point_size;
                eudc_font->letter_spacing = font->letter_spacing;
                eudc_font->word_spacing = font->word_spacing;
                eudc_font->oblique_angle_degrees = font->oblique_angle_degrees;
                eudc_font->code_page = info.eudc_codepage;
                eudc_font->flags = font->flags;
                eudc_font->style = font->style;
                eudc_font->synthetic_bold = font->synthetic_bold;
                eudc_font->synthetic_slant = font->synthetic_slant;
                eudc_font->source_bytes = (unsigned char *)malloc(info.eudc_sfnt_byte_count);
                if (eudc_font->source_bytes == 0) {
                    status = FONT_ENGINE_OUT_OF_MEMORY;
                } else {
                    memcpy(eudc_font->source_bytes, info.eudc_sfnt_bytes, info.eudc_sfnt_byte_count);
                    eudc_font->source_byte_count = info.eudc_sfnt_byte_count;
                    status = reader->open_sfnt(eudc_font->source_bytes, eudc_font->source_byte_count, 0u,
                                               &eudc_font->sfnt_view);
                }
                memset(&eudc_info, 0, sizeof(eudc_info));
                eudc_info.struct_size = (uint32_t)sizeof(eudc_info);
                eudc_info.version = FONT_ENGINE_READER_ABI_VERSION;
                if (status == FONT_ENGINE_OK)
                    status = reader->sfnt_info(eudc_font->sfnt_view, &eudc_info);
                if (status == FONT_ENGINE_OK && eudc_info.units_per_em == 0u)
                    status = FONT_ENGINE_INVALID_FONT;
                if (status == FONT_ENGINE_OK) {
                    eudc_font->face_info = font->face_info;
                    eudc_font->face_info.face_index = 0u;
                    eudc_font->face_info.flags = eudc_info.flags;
                    eudc_font->face_info.units_per_em = eudc_info.units_per_em;
                    eudc_font->face_info.glyph_count = eudc_info.glyph_count;
                    eudc_font->face_info.ascent = eudc_info.ascent;
                    eudc_font->face_info.descent = eudc_info.descent;
                    eudc_font->face_info.line_gap = eudc_info.line_gap;
                    eudc_font->sfnt_metrics.x_height = eudc_info.x_height;
                    eudc_font->sfnt_metrics.cap_height = eudc_info.cap_height;
                    eudc_font->sfnt_metrics.underline_position = eudc_info.underline_position;
                    eudc_font->sfnt_metrics.underline_thickness = eudc_info.underline_thickness;
                    eudc_font->sfnt_metrics.strike_position = eudc_info.strike_position;
                    eudc_font->sfnt_metrics.strike_thickness = eudc_info.strike_thickness;
                    eudc_font->has_sfnt_metrics = 1;
                    font->eudc_font = eudc_font;
                } else {
                    if (eudc_font->sfnt_view != 0)
                        reader->close_sfnt(eudc_font->sfnt_view);
                    free(eudc_font->source_bytes);
                    free(eudc_font);
                }
            }
        }
    }
    if (status != FONT_ENGINE_OK) {
        reader->specialized.eot.close(font->eot_view);
        font->eot_view = 0;
    }
    return status;
}
