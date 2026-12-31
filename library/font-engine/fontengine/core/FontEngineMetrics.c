#include "fontengine/core/FontEnginePfmSource.h"
#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/core/FontEngineBitmapGlyphMetrics.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/abi/FontEngineSfntVariationAbi.h"
#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntCompositeMetrics.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
static int finite_positive(double value)
{
    return value > 0.0 && value <= DBL_MAX;
}

FontEngineStatus font_engine_glyph_horizontal_metrics(FontEngine *engine, const FontEngineFont *font,
                                                         uint64_t face_identity, uint32_t glyph_id,
                                                         double *advance, double *left, double *right)
{
    FontEngineFont *face;
    FontEngineHorizontalCacheEntry *entry;
    FontEngineGlyphMetrics metrics;
    FontEngineStatus status;
    double a, l, r, top, bottom, scale, bearing, rsb;
    int inherited, phantom;
    uint32_t slot = glyph_id % FONT_ENGINE_HORIZONTAL_CACHE_ENTRIES;
    if (!engine || !font || !face_identity || !advance || !left || !right)
        return FONT_ENGINE_INVALID_ARGUMENT;
    face = (FontEngineFont *)font_engine_font_for_face(font, face_identity);
    if (!face)
        return FONT_ENGINE_NOT_FOUND;
    if (!finite_positive(face->face_info.units_per_em))
        return FONT_ENGINE_INVALID_FONT;
    entry = face->horizontal_cache ? face->horizontal_cache + slot : 0;
    if (entry && entry->valid && entry->glyph_id == glyph_id) {
        *advance = entry->advance; *left = entry->left; *right = entry->right;
        return FONT_ENGINE_OK;
    }
    scale = face->em_size / face->face_info.units_per_em;
    if (face->sfnt_view && !face->has_sfnt_variation && !face->synthetic_bold &&
        face->synthetic_slant == 0.0) {
        status = font_engine_sfnt_view_horizontal_metrics(face->sfnt_view, glyph_id,
                                                          &a, &bearing, &rsb, &inherited, &phantom);
        if (status != FONT_ENGINE_OK)
            return status;
        a *= scale;
        if (fe_sfnt_simple_control_bounds(&face->sfnt_view->directory, &face->sfnt_view->info,
                                          glyph_id, &l, &top, &r, &bottom)) {
            l *= scale; r *= scale;
        } else {
            status = font_engine_glyph_bounds(engine, face, face_identity, glyph_id,
                                              &l, &top, &r, &bottom);
            if (status != FONT_ENGINE_OK)
                return status;
        }
    } else {
        memset(&metrics, 0, sizeof(metrics));
        metrics.struct_size = sizeof(metrics);
        metrics.version = FONT_ENGINE_ABI_VERSION;
        status = font_engine_bitmap_glyph_metrics(face,
                    font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), glyph_id, scale, &metrics);
        if (status == FONT_ENGINE_UNSUPPORTED)
            status = font_engine_glyph_metrics(engine, face, face_identity, glyph_id, &metrics);
        if (status != FONT_ENGINE_OK)
            return status;
        a = metrics.advance_x; l = metrics.bounds_left; r = metrics.bounds_right;
    }
    /* A fixed direct-mapped cache avoids the full metrics cache's linear scan
       and movement of large entries on every width request. Collisions evict
       only cached results; allocation failure preserves the measuring path. */
    if (!face->horizontal_cache)
        face->horizontal_cache = (FontEngineHorizontalCacheEntry *)calloc(
            FONT_ENGINE_HORIZONTAL_CACHE_ENTRIES, sizeof(*face->horizontal_cache));
    if (face->horizontal_cache) {
        entry = face->horizontal_cache + slot;
        entry->glyph_id = glyph_id; entry->advance = a;
        entry->left = l; entry->right = r; entry->valid = 1;
    }
    *advance = a; *left = l; *right = r;
    return FONT_ENGINE_OK;
}

static FontEngineStatus glyph_advance_units(const FontEngineFont *font,
                                               const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                               double *out_advance)
{
    uint32_t index;
    FontEngineStatus status;
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1) {
        FontEngineType1GlyphInfo glyph;
        if (reader == 0 || reader->type1.glyph == 0 || font->type1_view == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->type1.glyph(font->type1_view, glyph_id, &glyph);
        if (status == FONT_ENGINE_OK)
            *out_advance = glyph.advance;
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3) {
        if (glyph_id == font->type3_notdef_index) {
            *out_advance = font->type3_notdef_advance;
            return FONT_ENGINE_OK;
        }
        for (index = 0u; index < font->type3_map_count; ++index) {
            if (font->type3_map[index].glyph_index == glyph_id) {
                *out_advance = font->type3_map[index].advance;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_AFM || font->source_kind == FONT_ENGINE_SOURCE_PFM) {
        for (index = 0u; index < font->afm_map_count; ++index) {
            if (font->afm_map[index].glyph_index == glyph_id) {
                *out_advance = font->afm_map[index].advance;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SHP) {
        uint32_t required = 0u;
        FontEngineStatus status;
        if (reader == 0 || reader->shp.glyph_vector == 0 || font->shp_view == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->shp.glyph_vector(font->shp_view, glyph_id, 0, 0u, &required, out_advance);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            return FONT_ENGINE_OK;
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT &&
        (font->face_info.flags & FONT_ENGINE_FACE_INFO_OUTLINE) != 0u) {
        uint32_t required = 0u;
        int32_t advance = 0;
        if (reader == 0 || reader->windows_fnt_vector_outline == 0 || font->windows_fnt_view == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status =
            reader->windows_fnt_vector_outline(font->windows_fnt_view, glyph_id, 0, 0u, &required, &advance);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
            status = FONT_ENGINE_OK;
        if (status == FONT_ENGINE_OK)
            *out_advance = (double)advance;
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_OS2_FNT && (font->os2_info.definition_flags & 1u) != 0u) {
        uint32_t required = 0u;
        int32_t advance = 0;
        if (reader == 0 || reader->os2_outline == 0 || font->os2_view == 0 ||
            glyph_id < font->os2_info.first_character || glyph_id > font->os2_info.last_character)
            return FONT_ENGINE_NOT_FOUND;
        status = reader->os2_outline(font->os2_view, glyph_id - font->os2_info.first_character, 0, 0u,
                                     &required, &advance);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
            status = FONT_ENGINE_OK;
        if (status == FONT_ENGINE_OK)
            *out_advance = (double)advance;
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SFN) {
        FontEngineSfnGlyphInfo glyph;
        if (reader == 0 || reader->specialized.sfn.glyph == 0 || font->sfn_view == 0)
            return FONT_ENGINE_UNSUPPORTED;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.sfn.glyph(font->sfn_view, glyph_id, &glyph);
        if (status == FONT_ENGINE_OK)
            *out_advance = (double)(glyph.advance_x != 0u ? glyph.advance_x : font->sfn_info.width);
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) {
        FontEngineSvgFontInfo info;
        FontEngineSvgGlyphInfo glyph;
        FontEngineStatus status;
        if (reader == 0 || reader->specialized.svg_font.info == 0 ||
            reader->specialized.svg_font.glyph == 0 || font->svg_font_view == 0)
            return FONT_ENGINE_UNSUPPORTED;
        if (glyph_id == 0u) {
            memset(&info, 0, sizeof(info));
            info.struct_size = (uint32_t)sizeof(info);
            info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->specialized.svg_font.info(font->svg_font_view, &info);
            if (status != FONT_ENGINE_OK)
                return status;
            *out_advance = info.missing_advance;
            return FONT_ENGINE_OK;
        }
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.svg_font.glyph(font->svg_font_view, glyph_id - 1u, &glyph);
        if (status == FONT_ENGINE_OK)
            *out_advance = glyph.advance;
        return status;
    }
    return FONT_ENGINE_UNSUPPORTED;
}

static FontEngineStatus default_sfnt_view(FontEngineFont *font, const FontEngineReaderAbi *reader,
                                             FontEngineSfntView **out_view)
{
    FontEngineStatus status;
    if (font == 0 || reader == 0 || reader->open_sfnt == 0 || out_view == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->sfnt_default_view == 0) {
        status = reader->open_sfnt(font->source_bytes, font->source_byte_count, font->face_index,
                                   &font->sfnt_default_view);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    *out_view = font->sfnt_default_view;
    return FONT_ENGINE_OK;
}

static FontEngineStatus default_sfnt_bounds(FontEngine *engine, const FontEngineFont *font,
                                               FontEngineSfntView *default_view, uint64_t face_identity,
                                               uint32_t glyph_id, double *left, double *top, double *right,
                                               double *bottom)
{
    FontEngineFont default_font = *font;
    default_font.sfnt_view = default_view;
    default_font.synthetic_bold = 0;
    default_font.synthetic_slant = 0.0;
    return font_engine_glyph_bounds(engine, &default_font, face_identity, glyph_id, left, top, right,
                                        bottom);
}

static int glyph_metrics_cache_get(FontEngineFont *font, uint32_t glyph_id,
                                   FontEngineGlyphMetrics *out_metrics)
{
    uint32_t index;
    FontEngineGlyphMetricsCache *cache = &font->glyph_metrics_cache;
    if (cache->entries == 0)
        return 0;
    for (index = 0u; index < cache->size; ++index) {
        FontEngineGlyphMetricsCacheEntry entry = cache->entries[index];
        if (entry.valid && entry.glyph_id == glyph_id) {
            if (index != 0u) {
                memmove(cache->entries + 1u, cache->entries, (size_t)index * sizeof(*cache->entries));
                cache->entries[0] = entry;
            }
            *out_metrics = entry.metrics;
            return 1;
        }
    }
    return 0;
}

static void glyph_metrics_cache_put(FontEngineFont *font, uint32_t glyph_id,
                                    const FontEngineGlyphMetrics *metrics)
{
    FontEngineGlyphMetricsCache *cache = &font->glyph_metrics_cache;
    FontEngineGlyphMetricsCacheEntry entry;
    uint32_t index;
    if (cache->entries == 0) {
        cache->entries = (FontEngineGlyphMetricsCacheEntry *)calloc(
            FONT_ENGINE_GLYPH_METRICS_CACHE_INITIAL, sizeof(*cache->entries));
        if (cache->entries == 0)
            return;
        cache->capacity = FONT_ENGINE_GLYPH_METRICS_CACHE_INITIAL;
    }
    for (index = 0u; index < cache->size; ++index)
        if (cache->entries[index].valid && cache->entries[index].glyph_id == glyph_id)
            break;
    entry.glyph_id = glyph_id;
    entry.metrics = *metrics;
    entry.valid = 1;
    if (index < cache->size) {
        if (index != 0u)
            memmove(cache->entries + 1u, cache->entries, (size_t)index * sizeof(*cache->entries));
    } else if (cache->size < cache->capacity) {
        memmove(cache->entries + 1u, cache->entries, (size_t)cache->size * sizeof(*cache->entries));
        ++cache->size;
    } else if (cache->capacity < FONT_ENGINE_GLYPH_METRICS_CACHE_ENTRIES) {
        uint32_t next_capacity = cache->capacity * 2u;
        FontEngineGlyphMetricsCacheEntry *expanded = (FontEngineGlyphMetricsCacheEntry *)realloc(
            cache->entries, (size_t)next_capacity * sizeof(*cache->entries));
        if (expanded != 0) {
            cache->entries = expanded;
            cache->capacity = next_capacity;
            memmove(cache->entries + 1u, cache->entries, (size_t)cache->size * sizeof(*cache->entries));
            ++cache->size;
        } else {
            memmove(cache->entries + 1u, cache->entries,
                    (size_t)(cache->size - 1u) * sizeof(*cache->entries));
        }
    } else {
        memmove(cache->entries + 1u, cache->entries, (size_t)(cache->size - 1u) * sizeof(*cache->entries));
    }
    cache->entries[0] = entry;
}

FontEngineStatus font_engine_font_metrics(FontEngine *engine, const FontEngineFont *font,
                                                 FontEngineMetrics *out_metrics)
{
    FontEngineMetrics metrics;
    double scale;
    if (engine == 0 || font == 0 || out_metrics == 0 ||
        out_metrics->struct_size < (uint32_t)sizeof(FontEngineMetrics) ||
        out_metrics->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&metrics, 0, sizeof(metrics));
    metrics.struct_size = (uint32_t)sizeof(metrics);
    metrics.version = FONT_ENGINE_ABI_VERSION;
    if (!finite_positive(font->face_info.units_per_em)) {
        *out_metrics = metrics;
        return FONT_ENGINE_OK;
    }
    scale = font->em_size / font->face_info.units_per_em;
    metrics.ascent = font->face_info.ascent * scale;
    metrics.descent =
        (font->face_info.descent < 0.0 ? -font->face_info.descent : font->face_info.descent) * scale;
    metrics.line_gap = font->face_info.line_gap * scale;
    if (font->has_sfnt_metrics) {
        metrics.x_height = font->sfnt_metrics.x_height * scale;
        metrics.cap_height = font->sfnt_metrics.cap_height * scale;
        metrics.underline_position =
            (font->sfnt_metrics.underline_position < 0.0 ? -font->sfnt_metrics.underline_position
                                                         : font->sfnt_metrics.underline_position) *
            scale;
        metrics.underline_thickness = font->sfnt_metrics.underline_thickness * scale;
        metrics.strike_position =
            (font->sfnt_metrics.strike_position < 0.0 ? -font->sfnt_metrics.strike_position
                                                      : font->sfnt_metrics.strike_position) *
            scale;
        metrics.strike_thickness = font->sfnt_metrics.strike_thickness * scale;
        if (font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) {
            metrics.underline_position = font->sfnt_metrics.underline_position * scale;
            metrics.strike_position = font->sfnt_metrics.strike_position * scale;
        }
    }
    font_engine_pfm_apply_metrics(font, &metrics);
    *out_metrics = metrics;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_face_metrics(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, FontEngineMetrics *out_metrics)
{
    const FontEngineFont *face_font;
    if (engine == 0 || font == 0 || face_identity == 0u || out_metrics == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    face_font = font_engine_font_for_face(font, face_identity);
    if (face_font == 0)
        return FONT_ENGINE_NOT_FOUND;
    return font_engine_font_metrics(engine, face_font, out_metrics);
}

FontEngineStatus font_engine_glyph_metrics(FontEngine *engine, const FontEngineFont *font,
                                                  uint64_t face_identity, uint32_t glyph_id,
                                                  FontEngineGlyphMetrics *out_metrics)
{
    const FontEngineFont *face_font;
    const FontEngineReaderAbi *reader;
    FontEngineGlyphMetrics metrics;
    FontEngineStatus status;
    double scale;
    double horizontal_advance;
    double horizontal_bearing;
    double horizontal_right_bearing;
    int inherited_bearings;
    int phantom_bearings;
    if (engine == 0 || font == 0 || face_identity == 0u || out_metrics == 0 ||
        out_metrics->struct_size < (uint32_t)sizeof(FontEngineGlyphMetrics) ||
        out_metrics->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    face_font = font_engine_font_for_face(font, face_identity);
    if (face_font == 0)
        return FONT_ENGINE_NOT_FOUND;
    if (!finite_positive(face_font->face_info.units_per_em))
        return FONT_ENGINE_INVALID_FONT;
    if (glyph_metrics_cache_get((FontEngineFont *)face_font, glyph_id, out_metrics))
        return FONT_ENGINE_OK;

    memset(&metrics, 0, sizeof(metrics));
    metrics.struct_size = (uint32_t)sizeof(metrics);
    metrics.version = FONT_ENGINE_ABI_VERSION;
    horizontal_advance = 0.0;
    horizontal_bearing = 0.0;
    horizontal_right_bearing = 0.0;
    inherited_bearings = 0;
    phantom_bearings = 0;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    scale = face_font->em_size / face_font->face_info.units_per_em;
    if (face_font->source_kind == FONT_ENGINE_SOURCE_AFM) {
        status = font_engine_afm_glyph_metrics(face_font, glyph_id, &metrics);
        if (status == FONT_ENGINE_OK) {
            glyph_metrics_cache_put((FontEngineFont *)face_font, glyph_id, &metrics);
            *out_metrics = metrics;
        }
        return status;
    }
    if (face_font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIMFONT) {
        status = font_engine_amiga_animfont_glyph_metrics(engine, face_font, glyph_id, &metrics);
        if (status == FONT_ENGINE_OK)
            glyph_metrics_cache_put((FontEngineFont *)face_font, glyph_id, &metrics);
        *out_metrics = metrics;
        return status;
    }
    if (face_font->source_kind != FONT_ENGINE_SOURCE_SFNT) {
        status = font_engine_bitmap_glyph_metrics(face_font, reader, glyph_id, scale, &metrics);
        if (status != FONT_ENGINE_UNSUPPORTED) {
            if (status == FONT_ENGINE_OK)
                glyph_metrics_cache_put((FontEngineFont *)face_font, glyph_id, &metrics);
            *out_metrics = metrics;
            return status;
        }
    }
    if (face_font->source_kind == FONT_ENGINE_SOURCE_SFNT && face_font->sfnt_view != 0) {
        status = font_engine_sfnt_view_horizontal_metrics(
            face_font->sfnt_view, glyph_id, &horizontal_advance, &horizontal_bearing,
            &horizontal_right_bearing, &inherited_bearings, &phantom_bearings);
        if (status != FONT_ENGINE_OK)
            return status;
        metrics.advance_x = horizontal_advance * scale;
        metrics.side_bearing_left = horizontal_bearing * scale;
        metrics.flags |= FONT_ENGINE_GLYPH_METRICS_HORIZONTAL;
    } else {
        double advance;
        status = glyph_advance_units(face_font, reader, glyph_id, &advance);
        if (status != FONT_ENGINE_OK)
            return status;
        horizontal_advance = advance;
        metrics.advance_x = advance * scale;
        metrics.flags |= FONT_ENGINE_GLYPH_METRICS_HORIZONTAL;
        if (face_font->source_kind == FONT_ENGINE_SOURCE_TYPE1 && reader != 0 &&
            reader->type1.glyph != 0) {
            FontEngineType1GlyphInfo glyph;
            memset(&glyph, 0, sizeof(glyph));
            glyph.struct_size = (uint32_t)sizeof(glyph);
            glyph.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->type1.glyph(face_font->type1_view, glyph_id, &glyph);
            if (status != FONT_ENGINE_OK)
                return status;
            metrics.advance_y = -glyph.advance_y * scale;
        }
        if (face_font->source_kind == FONT_ENGINE_SOURCE_TYPE3 && reader != 0 &&
            reader->type3.glyph != 0) {
            FontEngineType3GlyphInfo glyph;
            memset(&glyph, 0, sizeof(glyph));
            glyph.struct_size = (uint32_t)sizeof(glyph);
            glyph.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->type3.glyph(face_font->type3_view, glyph_id, &glyph);
            if (status != FONT_ENGINE_OK)
                return status;
            metrics.advance_y = -glyph.advance_y * scale;
        }
    }
    status = font_engine_glyph_bounds(engine, face_font, face_identity, glyph_id, &metrics.bounds_left,
                                          &metrics.bounds_top, &metrics.bounds_right, &metrics.bounds_bottom);
    if (status == FONT_ENGINE_OK)
        metrics.flags |= FONT_ENGINE_GLYPH_METRICS_BOUNDS;
    else if (status != FONT_ENGINE_UNSUPPORTED)
        return status;
    if ((metrics.flags & FONT_ENGINE_GLYPH_METRICS_BOUNDS) != 0u) {
        if (face_font->source_kind == FONT_ENGINE_SOURCE_SFNT) {
            if (phantom_bearings) {
                metrics.side_bearing_left = metrics.bounds_left;
                metrics.side_bearing_right = metrics.advance_x - metrics.bounds_right;
            } else {
                metrics.side_bearing_right = (horizontal_advance - horizontal_bearing) * scale -
                                             (metrics.bounds_right - metrics.bounds_left);
            }
            if (!face_font->has_sfnt_variation && inherited_bearings)
                metrics.side_bearing_right = horizontal_right_bearing * scale;
        } else {
            metrics.side_bearing_left = metrics.bounds_left;
            metrics.side_bearing_right = metrics.advance_x - metrics.bounds_right;
        }
        metrics.flags |= FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS;
    }
    if (face_font->source_kind == FONT_ENGINE_SOURCE_SFNT && face_font->has_sfnt_variation &&
        !phantom_bearings && (metrics.flags & FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS) != 0u) {
        const FontEngineSfntVariationAbi *variation =
            font_engine_sfnt_variation_get_abi(FONT_ENGINE_SFNT_VARIATION_ABI_VERSION);
        double delta = 0.0;
        if (variation != 0 && variation->hvar_rsb_delta != 0 &&
            variation->hvar_rsb_delta(face_font->sfnt_view, glyph_id, &delta) == FONT_ENGINE_OK) {
            FontEngineSfntView *base_view = 0;
            double base_advance, base_lsb, base_rsb, left, top, right, bottom;
            int base_inherited_bearings;
            status = default_sfnt_view((FontEngineFont *)face_font, reader, &base_view);
            if (status != FONT_ENGINE_OK)
                return status;
            status = font_engine_sfnt_view_horizontal_metrics(
                base_view, glyph_id, &base_advance, &base_lsb, &base_rsb, &base_inherited_bearings,
                &phantom_bearings);
            if (status == FONT_ENGINE_OK)
                status = default_sfnt_bounds(engine, face_font, base_view, face_identity, glyph_id, &left,
                                             &top, &right, &bottom);
            if (status != FONT_ENGINE_OK)
                return status;
            if (base_inherited_bearings)
                metrics.side_bearing_right = (base_rsb + delta) * scale;
            else
                metrics.side_bearing_right =
                    (base_advance - base_lsb - (right - left) / scale) * scale + delta * scale;
        }
    }
    if (face_font->source_kind != FONT_ENGINE_SOURCE_SFNT) {
        glyph_metrics_cache_put((FontEngineFont *)face_font, glyph_id, &metrics);
        *out_metrics = metrics;
        return FONT_ENGINE_OK;
    }
    if (face_font->synthetic_bold && (metrics.flags & FONT_ENGINE_GLYPH_METRICS_BOUNDS) != 0u) {
        metrics.side_bearing_left = metrics.bounds_left;
        metrics.side_bearing_right = metrics.advance_x - metrics.bounds_right;
    }
    if (reader == 0 || reader->sfnt_vertical_advance == 0 || reader->sfnt_vertical_origin_y == 0)
        return FONT_ENGINE_UNSUPPORTED;
    {
        double advance;
        double origin_y;
        status = reader->sfnt_vertical_advance(face_font->sfnt_view, glyph_id, &advance);
        if (status == FONT_ENGINE_UNSUPPORTED || status == FONT_ENGINE_NOT_FOUND) {
            glyph_metrics_cache_put((FontEngineFont *)face_font, glyph_id, &metrics);
            *out_metrics = metrics;
            return FONT_ENGINE_OK;
        }
        if (status != FONT_ENGINE_OK)
            return status;
        metrics.advance_y = advance * scale;
        metrics.flags |= FONT_ENGINE_GLYPH_METRICS_VERTICAL;
        if ((metrics.flags & FONT_ENGINE_GLYPH_METRICS_BOUNDS) == 0u) {
            glyph_metrics_cache_put((FontEngineFont *)face_font, glyph_id, &metrics);
            *out_metrics = metrics;
            return FONT_ENGINE_OK;
        }
        status = reader->sfnt_vertical_origin_y(face_font->sfnt_view, glyph_id, &origin_y);
        if (status != FONT_ENGINE_OK)
            return status;
        metrics.side_bearing_top = (origin_y * scale) - metrics.bounds_top;
        metrics.side_bearing_bottom =
            metrics.advance_y - metrics.side_bearing_top - (metrics.bounds_top - metrics.bounds_bottom);
        metrics.flags |= FONT_ENGINE_GLYPH_METRICS_VERTICAL_BEARINGS;
        if (face_font->has_sfnt_variation) {
            const FontEngineSfntVariationAbi *variation =
                font_engine_sfnt_variation_get_abi(FONT_ENGINE_SFNT_VARIATION_ABI_VERSION);
            double delta = 0.0;
            if (variation != 0 && variation->vvar_bsb_delta != 0 &&
                variation->vvar_bsb_delta(face_font->sfnt_view, glyph_id, &delta) == FONT_ENGINE_OK) {
                FontEngineSfntView *base_view = 0;
                double base_advance, base_origin, left, top, right, bottom;
                status = default_sfnt_view((FontEngineFont *)face_font, reader, &base_view);
                if (status != FONT_ENGINE_OK)
                    return status;
                status = reader->sfnt_vertical_advance(base_view, glyph_id, &base_advance);
                if (status == FONT_ENGINE_OK)
                    status = reader->sfnt_vertical_origin_y(base_view, glyph_id, &base_origin);
                if (status == FONT_ENGINE_OK)
                    status = default_sfnt_bounds(engine, face_font, base_view, face_identity, glyph_id, &left,
                                                 &top, &right, &bottom);
                if (status != FONT_ENGINE_OK)
                    return status;
                metrics.side_bearing_bottom =
                    (base_advance - (base_origin - top / scale) - (top - bottom) / scale) * scale +
                    delta * scale;
            }
        }
    }
    glyph_metrics_cache_put((FontEngineFont *)face_font, glyph_id, &metrics);
    *out_metrics = metrics;
    return FONT_ENGINE_OK;
}
