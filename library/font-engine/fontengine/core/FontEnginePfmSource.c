#include "fontengine/core/FontEnginePfmSource.h"
#include "fontengine/core/FontEnginePfmCodepage.h"

#include <stdlib.h>
#include <string.h>

static const uint16_t cp1252_controls[32] = {
    0x20acu, 0x0081u, 0x201au, 0x0192u, 0x201eu, 0x2026u, 0x2020u, 0x2021u, 0x02c6u, 0x2030u, 0x0160u,
    0x2039u, 0x0152u, 0x008du, 0x017du, 0x008fu, 0x0090u, 0x2018u, 0x2019u, 0x201cu, 0x201du, 0x2022u,
    0x2013u, 0x2014u, 0x02dcu, 0x2122u, 0x0161u, 0x203au, 0x0153u, 0x009du, 0x017eu, 0x0178u};

static int compare_pfm_map(const void *left, const void *right)
{
    const FontEngineAfmMapEntry *a = (const FontEngineAfmMapEntry *)left;
    const FontEngineAfmMapEntry *b = (const FontEngineAfmMapEntry *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    return 0;
}

static uint32_t pfm_codepoint(uint32_t character_set, uint32_t code, uint32_t code_page, int *out_valid)
{
    uint32_t codepoint;
    *out_valid = 1;
    if (code < 0x80u)
        return code;
    if (character_set == 0u && code >= 0x80u && code <= 0x9fu)
        return cp1252_controls[code - 0x80u];
    if (character_set == 0u)
        return code;
    if (character_set == 1u || character_set == 255u) {
        codepoint = font_engine_windows_codepage(code_page, code);
        if (codepoint == 0xffffffffu) {
            *out_valid = 0;
            return 0u;
        }
        return codepoint;
    }
    codepoint = font_engine_pfm_codepage(character_set, code);
    if (codepoint == 0xffffffffu) {
        *out_valid = 0;
        return 0u;
    }
    return codepoint;
}

static int copy_family_name(const FontEnginePfmInfo *info, uint16_t *out_name, uint16_t *out_length)
{
    uint32_t index;
    if (info->family_name_length == 0u || info->family_name_length > 256u)
        return 0;
    for (index = 0u; index < info->family_name_length; ++index) {
        unsigned char value = info->family_name[index];
        int valid;
        uint32_t codepoint;
        if (value < 0x20u || value == 0x7fu)
            return 0;
        codepoint = pfm_codepoint(info->character_set, value, 0u, &valid);
        out_name[index] = valid ? (uint16_t)codepoint : (uint16_t)value;
    }
    *out_length = (uint16_t)info->family_name_length;
    return 1;
}

FontEngineStatus font_engine_pfm_family_name(const FontEngineCachedFace *face, uint32_t code_page,
                                                    uint16_t *buffer, uint32_t capacity, uint32_t *out_length)
{
    uint32_t index;
    if (face == 0 || out_length == 0 || (buffer == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_length = face->pfm_family_raw_length;
    if (face->source_kind != FONT_ENGINE_SOURCE_PFM || *out_length == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (capacity < *out_length)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    for (index = 0u; index < *out_length; ++index) {
        int valid;
        uint32_t codepoint =
            pfm_codepoint(face->pfm_character_set, face->pfm_family_raw[index], code_page, &valid);
        if (!valid || codepoint > 0xffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
            return FONT_ENGINE_UNSUPPORTED;
        buffer[index] = (uint16_t)codepoint;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_source_face(const unsigned char *bytes, uint32_t byte_count,
                                                    const FontEngineReaderAbi *reader,
                                                    FontEngineCachedFace *out_face)
{
    FontEnginePfmView *view = 0;
    FontEnginePfmInfo info;
    FontEngineStatus status;
    double units_per_em, descent, device_to_font = 1.0;
    FontEnginePfmExtendedMetrics extended;
    if (out_face == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (reader == 0 || reader->open_pfm == 0 || reader->close_pfm == 0 || reader->pfm_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_pfm(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->pfm_info(view, &info);
    memset(&extended, 0, sizeof(extended));
    extended.struct_size = (uint32_t)sizeof(extended);
    if (status == FONT_ENGINE_OK)
        reader->pfm_extended.metrics(view, &extended);
    reader->close_pfm(view);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.glyph_count == 0u || info.last_character < info.first_character)
        return FONT_ENGINE_INVALID_FONT;
    memset(out_face, 0, sizeof(*out_face));
    if (info.family_name_length == 0u || info.family_name_length > sizeof(out_face->pfm_family_raw))
        return FONT_ENGINE_UNSUPPORTED;
    out_face->pfm_character_set = (uint8_t)info.character_set;
    out_face->pfm_family_raw_length = (uint16_t)info.family_name_length;
    memcpy(out_face->pfm_family_raw, info.family_name, info.family_name_length);
    if (!copy_family_name(&info, out_face->family, &out_face->family_length))
        return FONT_ENGINE_UNSUPPORTED;
    memcpy(out_face->full_name, out_face->family, out_face->family_length * sizeof(uint16_t));
    out_face->full_name_length = out_face->family_length;
    memcpy(out_face->postscript_name, out_face->family, out_face->family_length * sizeof(uint16_t));
    out_face->postscript_name_length = out_face->family_length;
    out_face->source_kind = FONT_ENGINE_SOURCE_PFM;
    out_face->info.struct_size = (uint32_t)sizeof(out_face->info);
    out_face->info.version = FONT_ENGINE_ABI_VERSION;
    out_face->info.flags = FONT_ENGINE_FACE_INFO_METADATA_ONLY;
    if (info.character_set == 0u)
        out_face->info.flags |= FONT_ENGINE_FACE_INFO_UNICODE;
    out_face->info.weight = info.weight > 1000u ? 1000u : info.weight;
    if (out_face->info.weight == 0u)
        out_face->info.weight = 400u;
    out_face->info.width = 1.0;
    out_face->info.style = info.italic != 0u ? FONT_ENGINE_STYLE_ITALIC : FONT_ENGINE_STYLE_NORMAL;
    /* PostScript extents and kerning use 1000 units per em regardless of dfPixHeight. */
    units_per_em = info.postscript_metrics != 0u ? 1000.0
                   : info.pixel_height != 0u     ? (double)info.pixel_height
                                                 : (double)info.ascent;
    if (info.postscript_metrics == 0u && extended.has_extent != 0u && extended.master_units > 0 &&
        extended.master_height > 0) {
        units_per_em = (double)extended.master_units;
        device_to_font = units_per_em / extended.master_height;
    }
    if (units_per_em <= 0.0)
        units_per_em = 1000.0;
    descent = info.pixel_height > info.ascent ? -(double)(info.pixel_height - info.ascent) : 0.0;
    out_face->info.units_per_em = units_per_em;
    out_face->info.glyph_count = info.glyph_count;
    out_face->info.ascent = info.ascent * device_to_font;
    out_face->info.descent = descent * device_to_font;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pfm_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader)
{
    if (font == 0 || reader == 0 || reader->open_pfm == 0)
        return FONT_ENGINE_UNSUPPORTED;
    return reader->open_pfm(font->source_bytes, font->source_byte_count, &font->pfm_view);
}

FontEngineStatus font_engine_pfm_prepare_map(FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader)
{
    FontEnginePfmInfo info;
    FontEnginePfmGlyphInfo glyph;
    FontEngineStatus status;
    uint32_t index;
    if (font == 0 || font->pfm_view == 0 || reader == 0 || reader->pfm_info == 0 || reader->pfm_glyph_at == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->pfm_info(font->pfm_view, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.default_character < info.glyph_count) {
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->pfm_glyph_at(font->pfm_view, info.default_character, &glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        font->pfm_default_glyph = glyph.index;
        font->pfm_default_advance = glyph.advance;
        font->has_pfm_default_glyph = 1;
    }
    font->afm_map = (FontEngineAfmMapEntry *)malloc((size_t)info.glyph_count * sizeof(*font->afm_map));
    if (font->afm_map == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < info.glyph_count; ++index) {
        uint32_t codepoint;
        int valid;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->pfm_glyph_at(font->pfm_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        codepoint = pfm_codepoint(info.character_set, glyph.character_code, font->code_page, &valid);
        if (!valid || codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
            continue;
        font->afm_map[font->afm_map_count].codepoint = codepoint;
        font->afm_map[font->afm_map_count].glyph_index = glyph.index;
        font->afm_map[font->afm_map_count].advance = glyph.advance;
        ++font->afm_map_count;
    }
    if (font->afm_map_count > 1u)
        qsort(font->afm_map, font->afm_map_count, sizeof(*font->afm_map), compare_pfm_map);
    for (index = 1u; index < font->afm_map_count; ++index) {
        if (font->afm_map[index - 1u].codepoint == font->afm_map[index].codepoint)
            return FONT_ENGINE_INVALID_FONT;
    }
    return FONT_ENGINE_OK;
}

void font_engine_pfm_apply_metrics(const FontEngineFont *font, FontEngineMetrics *metrics)
{
    if (font->source_kind == FONT_ENGINE_SOURCE_PFM && font->pfm_view != 0) {
        const FontEngineReaderAbi *reader =
            font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        FontEnginePfmExtendedMetrics ext;
        memset(&ext, 0, sizeof(ext));
        ext.struct_size = (uint32_t)sizeof(ext);
        if (reader != 0 && reader->pfm_extended.metrics(font->pfm_view, &ext) == FONT_ENGINE_OK &&
            ext.master_units > 0) {
            double font_scale = font->em_size / ext.master_units;
            metrics->x_height = ext.x_height * font_scale;
            metrics->cap_height = ext.cap_height * font_scale;
            metrics->underline_position = ext.underline_offset * font_scale;
            metrics->underline_thickness = (ext.underline_width > 0 ? ext.underline_width : 0) * font_scale;
            metrics->strike_position = ext.strikeout_offset * font_scale;
            metrics->strike_thickness = (ext.strikeout_width > 0 ? ext.strikeout_width : 0) * font_scale;
        }
    }
}
