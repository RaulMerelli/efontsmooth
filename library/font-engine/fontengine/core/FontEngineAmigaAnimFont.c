#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/core/FontEngineSourceCache.h"
#include "fontengine/reader/AmigaAnimFontMapReader.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static int utf8_to_utf16(const unsigned char *source, uint32_t length, uint16_t *destination,
                         uint32_t capacity, uint32_t *out_length)
{
    uint32_t position = 0u, output = 0u;
    if (source == 0 || destination == 0 || out_length == 0)
        return 0;
    while (position < length) {
        unsigned char first = source[position++];
        uint32_t codepoint, continuation, minimum;
        if (first < 0x80u) {
            codepoint = first;
            continuation = 0u;
            minimum = 0u;
        } else if ((first & 0xe0u) == 0xc0u) {
            codepoint = first & 0x1fu;
            continuation = 1u;
            minimum = 0x80u;
        } else if ((first & 0xf0u) == 0xe0u) {
            codepoint = first & 0x0fu;
            continuation = 2u;
            minimum = 0x800u;
        } else if ((first & 0xf8u) == 0xf0u) {
            codepoint = first & 7u;
            continuation = 3u;
            minimum = 0x10000u;
        } else
            return 0;
        if (continuation > length - position)
            return 0;
        while (continuation-- != 0u) {
            unsigned char next = source[position++];
            if ((next & 0xc0u) != 0x80u)
                return 0;
            codepoint = (codepoint << 6) | (next & 0x3fu);
        }
        if (codepoint < minimum || codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
            return 0;
        if (codepoint <= 0xffffu) {
            if (output >= capacity)
                return 0;
            destination[output++] = (uint16_t)codepoint;
        } else {
            if (capacity < 2u || output > capacity - 2u)
                return 0;
            codepoint -= 0x10000u;
            destination[output++] = (uint16_t)(0xd800u + (codepoint >> 10));
            destination[output++] = (uint16_t)(0xdc00u + (codepoint & 0x3ffu));
        }
    }
    *out_length = output;
    return output != 0u;
}

static FontEngineStatus related_brush_path(const FontEngineAmigaAnimFontMapInfo *map_info,
                                              const FontEngineAmigaAnimFontMapGlyph *glyph, uint16_t *path,
                                              uint32_t capacity, uint32_t *out_length)
{
    uint32_t index, length;
    if (map_info == 0 || glyph == 0 || path == 0 || out_length == 0 || map_info->family_name_length == 0u ||
        map_info->family_name_length > 128u || glyph->brush_name_length == 0u ||
        glyph->brush_name_length > 128u || capacity == 0u)
        return FONT_ENGINE_INVALID_FONT;
    if (!utf8_to_utf16(map_info->family_name, map_info->family_name_length, path, capacity, &length) ||
        length + 1u + glyph->brush_name_length > capacity)
        return FONT_ENGINE_INVALID_FONT;
    if ((length == 1u && path[0] == '.') || (length == 2u && path[0] == '.' && path[1] == '.'))
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < length; ++index)
        if (path[index] < 0x20u || path[index] == ':' || path[index] == '/' || path[index] == '\\')
            return FONT_ENGINE_INVALID_FONT;
    path[length++] = (uint16_t)'/';
    for (index = 0u; index < glyph->brush_name_length; ++index)
        path[length++] = (uint16_t)glyph->brush_name[index];
    *out_length = length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_amiga_animfont_read_brush(
    FontEngine *engine, uint64_t identity, const FontEngineReaderAbi *reader,
    const FontEngineAmigaAnimFontMapInfo *map_info, const FontEngineAmigaAnimFontMapGlyph *glyph,
    unsigned char **out_bytes, uint32_t *out_byte_count, FontEngineAmigaAnimView **out_view,
    FontEngineAmigaAnimInfo *out_info)
{
    uint16_t path[258];
    uint32_t path_length;
    FontEngineStatus status;
    *out_bytes = 0;
    *out_byte_count = 0u;
    *out_view = 0;
    if (reader->specialized.amiga.animation.open == 0 || reader->specialized.amiga.animation.close == 0 ||
        reader->specialized.amiga.animation.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status =
        related_brush_path(map_info, glyph, path, (uint32_t)(sizeof(path) / sizeof(path[0])), &path_length);
    if (status != FONT_ENGINE_OK)
        return status;
    status = font_engine_core_read_related_source(engine, identity, path, path_length, out_bytes,
                                                      out_byte_count);
    if (status != FONT_ENGINE_OK)
        return status;
    status = reader->specialized.amiga.animation.open(*out_bytes, *out_byte_count, out_view);
    if (status != FONT_ENGINE_OK) {
        free(*out_bytes);
        *out_bytes = 0;
        *out_byte_count = 0u;
        return status;
    }
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.amiga.animation.info(*out_view, out_info);
    if (status != FONT_ENGINE_OK || out_info->frame_count == 0u || out_info->width == 0u ||
        out_info->height == 0u || out_info->depth == 0u || out_info->depth > 8u) {
        reader->specialized.amiga.animation.close(*out_view);
        *out_view = 0;
        free(*out_bytes);
        *out_bytes = 0;
        *out_byte_count = 0u;
        return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
    }
    return FONT_ENGINE_OK;
}

void font_engine_amiga_animfont_close_brush(const FontEngineReaderAbi *reader, unsigned char *bytes,
                                                FontEngineAmigaAnimView *view)
{
    if (view != 0)
        reader->specialized.amiga.animation.close(view);
    free(bytes);
}

FontEngineStatus font_engine_amiga_animfont_map_glyph(const FontEngineFont *font, uint32_t glyph_id,
                                                             FontEngineAmigaAnimFontMapGlyph *out_glyph)
{
    if (font == 0 || font->amiga_animfont_map_view == 0)
        return FONT_ENGINE_INVALID_FONT;
    memset(out_glyph, 0, sizeof(*out_glyph));
    out_glyph->struct_size = (uint32_t)sizeof(*out_glyph);
    out_glyph->version = FONT_ENGINE_READER_ABI_VERSION;
    return font_engine_amiga_animfont_map_find_glyph(font->amiga_animfont_map_view, glyph_id, out_glyph);
}

FontEngineStatus font_engine_amiga_animfont_source_face(FontEngine *engine, uint64_t identity,
                                                               const unsigned char *bytes,
                                                               uint32_t byte_count,
                                                               const FontEngineReaderAbi *reader,
                                                               FontEngineCachedFace *out_face)
{
    FontEngineAmigaAnimFontMapView *map_view = 0;
    FontEngineAmigaAnimFontMapInfo map_info;
    FontEngineAmigaAnimFontMapGlyph glyph;
    FontEngineAmigaAnimView *brush_view = 0;
    FontEngineAmigaAnimInfo brush_info;
    unsigned char *brush_bytes = 0;
    uint32_t brush_byte_count = 0u, index, name_length;
    FontEngineStatus status;
    if (bytes == 0 || byte_count < 7u || memcmp(bytes, "Cloanto", 7u) != 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (engine == 0 || identity == 0u || reader == 0 || out_face == 0 ||
        reader->specialized.amiga.animfont_map.open == 0 ||
        reader->specialized.amiga.animfont_map.close == 0 ||
        reader->specialized.amiga.animfont_map.info == 0 ||
        reader->specialized.amiga.animfont_map.glyph_at == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.amiga.animfont_map.open(bytes, byte_count, &map_view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&map_info, 0, sizeof(map_info));
    map_info.struct_size = (uint32_t)sizeof(map_info);
    map_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.amiga.animfont_map.info(map_view, &map_info);
    if (status != FONT_ENGINE_OK || map_info.character_count == 0u || map_info.family_name_length == 0u ||
        map_info.family_name_length > sizeof(map_info.family_name)) {
        reader->specialized.amiga.animfont_map.close(map_view);
        return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
    }
    for (index = 0u; index < map_info.character_count; ++index) {
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.amiga.animfont_map.glyph_at(map_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            break;
        if (glyph.has_brush != 0u)
            break;
    }
    reader->specialized.amiga.animfont_map.close(map_view);
    if (status != FONT_ENGINE_OK)
        return status;
    if (index == map_info.character_count)
        memset(&brush_info, 0, sizeof(brush_info));
    else {
        status = font_engine_amiga_animfont_read_brush(engine, identity, reader, &map_info, &glyph,
                                                           &brush_bytes, &brush_byte_count, &brush_view,
                                                           &brush_info);
        if (status != FONT_ENGINE_OK)
            return status;
        font_engine_amiga_animfont_close_brush(reader, brush_bytes, brush_view);
    }
    memset(out_face, 0, sizeof(*out_face));
    out_face->source_kind = FONT_ENGINE_SOURCE_AMIGA_ANIMFONT;
    out_face->info.struct_size = (uint32_t)sizeof(out_face->info);
    out_face->info.version = FONT_ENGINE_ABI_VERSION;
    out_face->info.flags = FONT_ENGINE_FACE_INFO_UNICODE | FONT_ENGINE_FACE_INFO_BITMAP |
                           FONT_ENGINE_FACE_INFO_COLOR;
    out_face->info.weight = 400u;
    out_face->info.width = 1.0;
    out_face->info.style = FONT_ENGINE_STYLE_NORMAL;
    out_face->info.units_per_em = brush_info.height != 0u ? (double)brush_info.height : 1.0;
    out_face->info.ascent = out_face->info.units_per_em;
    out_face->info.glyph_count = map_info.character_count;
    if (!utf8_to_utf16(map_info.family_name, map_info.family_name_length, out_face->family,
                       FONT_ENGINE_READER_NAME_CAPACITY, &name_length) ||
        name_length > 0xffffu)
        return FONT_ENGINE_INVALID_FONT;
    out_face->family_length = (uint16_t)name_length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_amiga_animfont_open_resolved_font(FontEngineFont *font,
                                                                      const FontEngineReaderAbi *reader)
{
    FontEngineStatus status;
    if (font == 0 || reader == 0 || reader->specialized.amiga.animfont_map.open == 0 ||
        reader->specialized.amiga.animfont_map.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.amiga.animfont_map.open(font->source_bytes, font->source_byte_count,
                                                         &font->amiga_animfont_map_view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&font->amiga_animfont_map_info, 0, sizeof(font->amiga_animfont_map_info));
    font->amiga_animfont_map_info.struct_size = (uint32_t)sizeof(font->amiga_animfont_map_info);
    font->amiga_animfont_map_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.amiga.animfont_map.info(font->amiga_animfont_map_view,
                                                         &font->amiga_animfont_map_info);
    if (status != FONT_ENGINE_OK) {
        reader->specialized.amiga.animfont_map.close(font->amiga_animfont_map_view);
        font->amiga_animfont_map_view = 0;
    }
    return status;
}

FontEngineStatus font_engine_amiga_animfont_supports_character(const FontEngineFont *font,
                                                                      const FontEngineReaderAbi *reader,
                                                                      uint32_t codepoint, int *out_supported)
{
    FontEngineAmigaAnimFontMapGlyph glyph;
    FontEngineStatus status;
    if (font == 0 || reader == 0 || out_supported == 0 ||
        reader->specialized.amiga.animfont_map.find_glyph == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status =
        reader->specialized.amiga.animfont_map.find_glyph(font->amiga_animfont_map_view, codepoint, &glyph);
    *out_supported = status == FONT_ENGINE_OK;
    return status == FONT_ENGINE_NOT_FOUND ? FONT_ENGINE_OK : status;
}

FontEngineStatus font_engine_amiga_animfont_glyph_metrics(FontEngine *engine,
                                                                 const FontEngineFont *font,
                                                                 uint32_t glyph_id,
                                                                 FontEngineGlyphMetrics *out_metrics)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineAmigaAnimFontMapGlyph glyph;
    FontEngineAmigaAnimInfo brush_info;
    FontEngineAmigaAnimView *brush_view = 0;
    unsigned char *brush_bytes = 0;
    uint32_t brush_byte_count = 0u;
    double scale, advance;
    FontEngineStatus status = font_engine_amiga_animfont_map_glyph(font, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    scale = font->em_size / font->face_info.units_per_em;
    advance = (double)glyph.advance * scale;
    out_metrics->advance_x = advance;
    out_metrics->side_bearing_left = 0.0;
    out_metrics->side_bearing_right = advance;
    out_metrics->bounds_left = 0.0;
    out_metrics->bounds_top = 0.0;
    out_metrics->bounds_right = 0.0;
    out_metrics->bounds_bottom = 0.0;
    out_metrics->flags = FONT_ENGINE_GLYPH_METRICS_HORIZONTAL | FONT_ENGINE_GLYPH_METRICS_BOUNDS |
                         FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS;
    if (glyph.has_brush == 0u)
        return FONT_ENGINE_OK;
    if (reader == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = font_engine_amiga_animfont_read_brush(engine, font->source_identity, reader,
                                                       &font->amiga_animfont_map_info, &glyph, &brush_bytes,
                                                       &brush_byte_count, &brush_view, &brush_info);
    if (status != FONT_ENGINE_OK)
        return status;
    if (brush_info.width > 0x7fffffffu || brush_info.height > 0x7fffffffu ||
        glyph.handle_x == (-2147483647 - 1)) {
        font_engine_amiga_animfont_close_brush(reader, brush_bytes, brush_view);
        return FONT_ENGINE_INVALID_FONT;
    }
    out_metrics->side_bearing_left = -(double)glyph.handle_x * scale;
    out_metrics->bounds_left = out_metrics->side_bearing_left;
    out_metrics->bounds_top = (double)brush_info.height * scale;
    out_metrics->bounds_right = ((double)brush_info.width - glyph.handle_x) * scale;
    out_metrics->bounds_bottom = 0.0;
    out_metrics->side_bearing_right = advance - out_metrics->bounds_right;
    font_engine_amiga_animfont_close_brush(reader, brush_bytes, brush_view);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_amiga_animfont(const FontEngineFont *font, const uint32_t *text,
                                                         uint32_t text_length,
                                                         FontEngineTextDirection direction,
                                                         FontEngineGlyphRun *run)
{
    FontEngineGlyph *glyphs, *temporary = 0;
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    uint32_t index;
    double scale;
    if (font == 0 || run == 0 || font->amiga_animfont_map_view == 0 || font->face_info.units_per_em <= 0.0 ||
        (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_FONT;
    if (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL)
        return FONT_ENGINE_UNSUPPORTED;
    if (text_length != 0u && (run->glyphs == 0 || run->glyph_capacity < text_length)) {
        run->glyph_count = text_length;
        run->advance_x = 0.0;
        run->advance_y = 0.0;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (text_length > run->glyph_capacity) {
        if ((size_t)text_length > ((size_t)-1) / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        temporary = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*temporary));
        if (temporary == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        glyphs = temporary;
    } else
        glyphs = run->glyphs;
    scale = font->em_size / font->face_info.units_per_em;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        FontEngineAmigaAnimFontMapGlyph map_glyph;
        FontEngineGlyph *glyph = &glyphs[index];
        FontEngineStatus status;
        if (reader == 0 || reader->specialized.amiga.animfont_map.find_glyph == 0) {
            free(temporary);
            return FONT_ENGINE_UNSUPPORTED;
        }
        memset(&map_glyph, 0, sizeof(map_glyph));
        map_glyph.struct_size = (uint32_t)sizeof(map_glyph);
        map_glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.amiga.animfont_map.find_glyph(font->amiga_animfont_map_view,
                                                                   text[input_index], &map_glyph);
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->glyph_count = 0u;
            run->advance_x = 0.0;
            return status;
        }
        glyph->glyph_id = map_glyph.codepoint;
        glyph->face_identity = font->face_identity;
        glyph->cluster_start = input_index;
        glyph->cluster_length = 1u;
        glyph->advance_x = (double)map_glyph.advance * scale +
                           (index + 1u < text_length ? font->letter_spacing : 0.0) +
                           (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyph->advance_y = 0.0;
        glyph->offset_x = 0.0;
        glyph->offset_y = 0.0;
        run->advance_x += glyph->advance_x;
    }
    if (temporary != 0 && text_length != 0u)
        memcpy(run->glyphs, temporary, (size_t)text_length * sizeof(*temporary));
    run->glyph_count = text_length;
    free(temporary);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_amiga_animfont_request(const FontEngineFont *font,
                                                                 const uint32_t *text, uint32_t text_length,
                                                                 const FontEngineShapeRequest *request,
                                                                 FontEngineGlyphRun *run)
{
    FontEngineTextDirection direction = FONT_ENGINE_DIRECTION_AUTO;
    if (font == 0 || run == 0 || (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((font->flags & (FONT_ENGINE_FONT_SMALL_CAPS | FONT_ENGINE_FONT_KERNING)) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (request != 0) {
        if (request->struct_size < (uint32_t)offsetof(FontEngineShapeRequest, language_system_tag_flags) ||
            (request->struct_size >
                 (uint32_t)offsetof(FontEngineShapeRequest, language_system_tag_flags) &&
             request->struct_size < (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE &&
             request->struct_size != (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE) ||
            request->version != FONT_ENGINE_ABI_VERSION ||
            request->direction < FONT_ENGINE_DIRECTION_AUTO ||
            request->direction > FONT_ENGINE_DIRECTION_BTT ||
            (request->feature_count != 0u && request->features == 0))
            return FONT_ENGINE_INVALID_ARGUMENT;
        if (request->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE && request->pfm_track_flags != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        direction = request->direction;
        if (request->feature_count != 0u || request->script_tag != 0u || request->language_length != 0u ||
            (request->struct_size >= (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE &&
             request->language_system_tag_flags != 0u))
            return FONT_ENGINE_UNSUPPORTED;
    }
    if (direction == FONT_ENGINE_DIRECTION_AUTO)
        direction = FONT_ENGINE_DIRECTION_LTR;
    return font_engine_shape_amiga_animfont(font, text, text_length, direction, run);
}

FontEngineStatus font_engine_amiga_animfont_glyph_image(FontEngine *engine,
                                                               const FontEngineFont *font,
                                                               uint32_t glyph_id,
                                                               const FontEngineGlyphRenderOptions *options,
                                                               FontEngineGlyphImageInfo *in_out_info,
                                                               unsigned char *rgba, uint32_t capacity)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineAmigaAnimFontMapGlyph glyph;
    FontEngineAmigaAnimInfo brush_info;
    FontEngineAmigaAnimView *brush_view = 0;
    FontEngineFont temporary_font;
    unsigned char *brush_bytes = 0;
    uint32_t brush_byte_count = 0u, frame_index;
    FontEngineStatus status = font_engine_amiga_animfont_map_glyph(font, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    if (in_out_info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (in_out_info->struct_size < sizeof(*in_out_info) ||
        in_out_info->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    in_out_info->width = 0;
    in_out_info->height = 0;
    in_out_info->stride = 0;
    in_out_info->bearing_x = 0;
    in_out_info->bearing_y = 0;
    in_out_info->required_bytes = 0u;
    in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8;
    if (glyph.has_brush == 0u)
        return FONT_ENGINE_OK;
    in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8_COLOR;
    if (engine == 0 || reader == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    status = font_engine_amiga_animfont_read_brush(engine, font->source_identity, reader,
                                                       &font->amiga_animfont_map_info, &glyph, &brush_bytes,
                                                       &brush_byte_count, &brush_view, &brush_info);
    if (status != FONT_ENGINE_OK)
        return status;
    frame_index = FONT_ENGINE_RENDER_ANIMATION_FRAME(options);
    if (brush_info.frame_count > 1u) {
        ++frame_index;
        if (frame_index >= brush_info.frame_count) {
            if (font->amiga_animfont_map_info.skip_first_frame != 0u)
                frame_index = brush_info.frame_count - 1u;
            else
                frame_index = 0u;
        }
    } else
        frame_index = 0u;
    temporary_font = *font;
    temporary_font.amiga_anim_view = brush_view;
    temporary_font.amiga_anim_info = brush_info;
    status = font_engine_amiga_anim_glyph_image(&temporary_font, reader, frame_index, options,
                                                    in_out_info, rgba, capacity);
    if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL) {
        double scale = font->em_size / font->face_info.units_per_em;
        in_out_info->bearing_x =
            (int32_t)(-(double)glyph.handle_x * scale + (glyph.handle_x > 0 ? -0.5 : 0.5));
    }
    font_engine_amiga_animfont_close_brush(reader, brush_bytes, brush_view);
    return status;
}
