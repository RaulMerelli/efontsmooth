#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/reader/PostscriptGlyphName.h"

#include <stdlib.h>
#include <string.h>

static int compare_afm_map(const void *left, const void *right)
{
    const FontEngineAfmMapEntry *a = (const FontEngineAfmMapEntry *)left;
    const FontEngineAfmMapEntry *b = (const FontEngineAfmMapEntry *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    if (a->name_variant != b->name_variant)
        return a->name_variant < b->name_variant ? -1 : 1;
    return a->glyph_index < b->glyph_index ? -1 : a->glyph_index != b->glyph_index;
}

static int afm_candidate(const unsigned char *bytes, uint32_t byte_count)
{
    static const unsigned char signature[] = "StartFontMetrics ";
    return bytes != 0 && byte_count >= sizeof(signature) - 1u &&
           memcmp(bytes, signature, sizeof(signature) - 1u) == 0;
}

static int copy_ascii(const unsigned char *source, uint32_t length, uint16_t *target, uint16_t *out_length)
{
    uint32_t index;
    if (source == 0 || length == 0u || length > FONT_ENGINE_READER_NAME_CAPACITY)
        return 0;
    for (index = 0u; index < length; ++index) {
        if (source[index] < 0x20u || source[index] > 0x7eu)
            return 0;
        target[index] = source[index];
    }
    *out_length = (uint16_t)length;
    return 1;
}

static uint32_t afm_unicode_sequence(const FontEngineAfmInfo *info, const FontEngineAfmGlyphInfo *glyph,
                                     uint32_t *scalars)
{
    uint32_t count;
    if (glyph->name_length >= 7u && memcmp(glyph->name, ".notdef", 7u) == 0 &&
        (glyph->name_length == 7u || glyph->name[7] == '.'))
        return 0u;
    if (glyph->codepoint >= 0 && (info->metrics_flags & FONT_ENGINE_AFM_INFO_JIS0208_ENCODING) != 0u) {
        scalars[0] = font_engine_jis0208_unicode(
            (uint32_t)glyph->codepoint,
            (info->metrics_flags & FONT_ENGINE_AFM_INFO_EXTENDED_JIS_ENCODING) != 0u);
        if (scalars[0] != 0u)
            return 1u;
    }
    count = fe_postscript_glyph_name_sequence(glyph->name, glyph->name_length, scalars,
                                               FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX);
    if (count == 0u && glyph->codepoint >= 0 &&
        (info->metrics_flags & (FONT_ENGINE_AFM_INFO_JIS0208_ENCODING |
                                FONT_ENGINE_AFM_INFO_FONT_SPECIFIC_ENCODING)) == 0u) {
        scalars[0] = (uint32_t)glyph->codepoint;
        count = 1u;
    }
    return count;
}

FontEngineStatus font_engine_afm_source_face(const unsigned char *bytes, uint32_t byte_count,
                                                    const FontEngineReaderAbi *reader,
                                                    FontEngineCachedFace *out_face)
{
    FontEngineAfmView *view = 0;
    FontEngineAfmInfo info;
    FontEngineAfmGlyphInfo glyph;
    FontEngineStatus status;
    uint32_t scalars[FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX];
    uint32_t index, mapped = 0u;
    if (out_face == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!afm_candidate(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->open_afm == 0 || reader->close_afm == 0 || reader->afm_info == 0 ||
        reader->afm_glyph_at == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_afm(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->afm_info(view, &info);
    if (status == FONT_ENGINE_OK) {
        for (index = 0u; index < info.glyph_count; ++index) {
            memset(&glyph, 0, sizeof(glyph));
            glyph.struct_size = (uint32_t)sizeof(glyph);
            glyph.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->afm_glyph_at(view, index, &glyph);
            if (status != FONT_ENGINE_OK)
                break;
            if (afm_unicode_sequence(&info, &glyph, scalars) != 0u)
                ++mapped;
        }
    }
    reader->close_afm(view);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((info.metrics_flags & FONT_ENGINE_AFM_INFO_HAS_ASCENDER) == 0u)
        info.ascender = info.bounding_box_top;
    if ((info.metrics_flags & FONT_ENGINE_AFM_INFO_HAS_DESCENDER) == 0u)
        info.descender = info.bounding_box_bottom;
    if (info.glyph_count == 0u || info.ascender <= info.descender || info.family_name_length == 0u)
        return FONT_ENGINE_INVALID_FONT;
    memset(out_face, 0, sizeof(*out_face));
    if (!copy_ascii(info.family_name, info.family_name_length, out_face->family, &out_face->family_length))
        return FONT_ENGINE_UNSUPPORTED;
    if (info.full_name_length != 0u &&
        !copy_ascii(info.full_name, info.full_name_length, out_face->full_name, &out_face->full_name_length))
        return FONT_ENGINE_UNSUPPORTED;
    if (info.font_name_length != 0u &&
        !copy_ascii(info.font_name, info.font_name_length, out_face->postscript_name,
                    &out_face->postscript_name_length))
        out_face->postscript_name_length = 0u;
    out_face->source_kind = FONT_ENGINE_SOURCE_AFM;
    out_face->info.struct_size = (uint32_t)sizeof(out_face->info);
    out_face->info.version = FONT_ENGINE_ABI_VERSION;
    out_face->info.flags = FONT_ENGINE_FACE_INFO_METADATA_ONLY;
    if (mapped != 0u)
        out_face->info.flags |= FONT_ENGINE_FACE_INFO_UNICODE;
    out_face->info.weight = 400u;
    out_face->info.width = 1.0;
    out_face->info.style =
        info.italic_angle == 0.0 ? FONT_ENGINE_STYLE_NORMAL : FONT_ENGINE_STYLE_ITALIC;
    out_face->info.units_per_em = 1000.0;
    out_face->info.glyph_count = info.glyph_count;
    out_face->info.ascent = info.ascender;
    out_face->info.descent = info.descender;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader)
{
    if (font == 0 || reader == 0 || reader->open_afm == 0)
        return FONT_ENGINE_UNSUPPORTED;
    return reader->open_afm(font->source_bytes, font->source_byte_count, &font->afm_view);
}

FontEngineStatus font_engine_afm_prepare_map(FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader)
{
    FontEngineAfmInfo info;
    FontEngineAfmGlyphInfo glyph;
    FontEngineStatus status;
    uint32_t index;
    if (font == 0 || font->afm_view == 0 || reader == 0 || reader->afm_info == 0 || reader->afm_glyph_at == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->afm_info(font->afm_view, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    font->afm_map = (FontEngineAfmMapEntry *)malloc((size_t)info.glyph_count * sizeof(*font->afm_map));
    if (font->afm_map == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < info.glyph_count; ++index) {
        uint32_t scalars[FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX], scalar_count;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->afm_glyph_at(font->afm_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        if ((glyph.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_0_X) == 0u &&
            (info.direction_flags[0] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) != 0u)
            glyph.advance = info.char_width_x[0];
        scalar_count = afm_unicode_sequence(&info, &glyph, scalars);
        if (scalar_count == 0u)
            continue;
        if (scalar_count == 1u) {
            font->afm_map[font->afm_map_count].codepoint = scalars[0];
            font->afm_map[font->afm_map_count].glyph_index = index;
            font->afm_map[font->afm_map_count].advance = glyph.advance;
            font->afm_map[font->afm_map_count].name_variant =
                memchr(glyph.name, '.', glyph.name_length) != 0 ? 1u : 0u;
            ++font->afm_map_count;
        } else {
            status = font_engine_postscript_sequence_add(&font->afm_sequence_map, scalars, scalar_count,
                                                             index, glyph.advance);
            if (status != FONT_ENGINE_OK)
                return status;
        }
    }
    if (font->afm_map_count > 1u)
        qsort(font->afm_map, font->afm_map_count, sizeof(*font->afm_map), compare_afm_map);
    {
        uint32_t write_index = 0u;
        /* Suffix variants share Unicode values; prefer the unqualified name, then file order. */
        for (index = 0u; index < font->afm_map_count; ++index) {
            if (write_index == 0u ||
                font->afm_map[write_index - 1u].codepoint != font->afm_map[index].codepoint)
                font->afm_map[write_index++] = font->afm_map[index];
        }
        font->afm_map_count = write_index;
    }
    font_engine_postscript_sequence_sort(&font->afm_sequence_map);
    if (font_engine_postscript_sequence_has_duplicates(&font->afm_sequence_map)) {
        FontEnginePostscriptSequenceMap *map = &font->afm_sequence_map;
        uint32_t write_index = 0u;
        for (index = 0u; index < map->count; ++index) {
            FontEnginePostscriptSequenceEntry entry = map->entries[index];
            if (write_index != 0u && map->entries[write_index - 1u].scalar_count == entry.scalar_count &&
                memcmp(map->scalars + map->entries[write_index - 1u].scalar_offset,
                       map->scalars + entry.scalar_offset,
                       (size_t)entry.scalar_count * sizeof(uint32_t)) == 0) {
                FontEngineAfmGlyphInfo prior, current;
                memset(&prior, 0, sizeof(prior));
                memset(&current, 0, sizeof(current));
                prior.struct_size = sizeof(prior);
                current.struct_size = sizeof(current);
                status =
                    reader->afm_glyph_at(font->afm_view, map->entries[write_index - 1u].glyph_index, &prior);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = reader->afm_glyph_at(font->afm_view, entry.glyph_index, &current);
                if (status != FONT_ENGINE_OK)
                    return status;
                if ((memchr(prior.name, '.', prior.name_length) != 0 &&
                     memchr(current.name, '.', current.name_length) == 0) ||
                    ((memchr(prior.name, '.', prior.name_length) == 0) ==
                         (memchr(current.name, '.', current.name_length) == 0) &&
                     entry.glyph_index < map->entries[write_index - 1u].glyph_index))
                    map->entries[write_index - 1u] = entry;
            } else
                map->entries[write_index++] = entry;
        }
        map->count = write_index;
    }
    return fe_afm_ligatures_prepare(font, reader);
}

const FontEngineAfmMapEntry *font_engine_afm_find_entry(const FontEngineFont *font,
                                                               uint32_t codepoint)
{
    uint32_t low = 0u, high = font->afm_map_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (font->afm_map[middle].codepoint < codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    return low < font->afm_map_count && font->afm_map[low].codepoint == codepoint ? &font->afm_map[low] : 0;
}

int font_engine_afm_exact_named_sequence(const FontEngineFont *font, const uint32_t *text,
                                             uint32_t text_length)
{
    if (font == 0 || text == 0 || text_length < 2u)
        return 0;
    return font_engine_postscript_sequence_is_exact(&font->afm_sequence_map, text, text_length);
}

FontEngineStatus font_engine_afm_supports_character(const FontEngineFont *font, uint32_t codepoint,
                                                           int *out_supported)
{
    if (font == 0 || out_supported == 0 || (font->afm_view == 0 && font->pfm_view == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_supported = font_engine_afm_find_entry(font, codepoint) != 0;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_glyph_metrics(const FontEngineFont *font, uint32_t glyph_id,
                                                      FontEngineGlyphMetrics *out_metrics)
{
    const FontEngineReaderAbi *reader;
    FontEngineAfmInfo info;
    FontEngineAfmGlyphInfo glyph;
    FontEngineStatus status;
    double scale;
    if (font == 0 || font->afm_view == 0 || out_metrics == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->afm_info == 0 || reader->afm_glyph_at == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->afm_info(font->afm_view, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->afm_glyph_at(font->afm_view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    scale = font->em_size / font->face_info.units_per_em;
    if (info.metrics_sets != 1u &&
        ((glyph.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_0_X) != 0u ||
         (info.direction_flags[0] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) != 0u)) {
        out_metrics->advance_x =
            ((glyph.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_0_X) != 0u ? glyph.advance
                                                                                  : info.char_width_x[0]) *
            scale;
        out_metrics->flags |= FONT_ENGINE_GLYPH_METRICS_HORIZONTAL;
    }
    if (info.metrics_sets != 0u &&
        ((glyph.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_1_Y) != 0u ||
         (info.direction_flags[1] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) != 0u)) {
        out_metrics->advance_y = ((glyph.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_1_Y) != 0u
                                       ? glyph.direction_1_advance_y
                                       : info.char_width_y[1]) *
                                 scale;
        out_metrics->flags |= FONT_ENGINE_GLYPH_METRICS_VERTICAL;
    }
    if (glyph.has_bounding_box != 0u) {
        out_metrics->bounds_left = glyph.bounding_box_left * scale;
        out_metrics->bounds_top = glyph.bounding_box_top * scale;
        out_metrics->bounds_right = glyph.bounding_box_right * scale;
        out_metrics->bounds_bottom = glyph.bounding_box_bottom * scale;
        out_metrics->flags |= FONT_ENGINE_GLYPH_METRICS_BOUNDS;
        if ((out_metrics->flags & FONT_ENGINE_GLYPH_METRICS_HORIZONTAL) != 0u) {
            out_metrics->side_bearing_left = out_metrics->bounds_left;
            out_metrics->side_bearing_right = out_metrics->advance_x - out_metrics->bounds_right;
            out_metrics->flags |= FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS;
        }
    }
    return FONT_ENGINE_OK;
}
