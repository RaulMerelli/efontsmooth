#include "fontengine/core/FontEngineShapeBidiRun.h"
#include "fontengine/core/FontEngineUnicodeBidiPairs.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include <stdlib.h>
#include <string.h>

FontEngineStatus font_engine_shape_bidi_run(FontEngine *engine, FontEngineFont *font,
                                          const uint32_t *text, const FontEngineBidiRun *run,
                                          const FontEngineShapeRequest *parent,
                                          FontEngineGlyph **out_glyphs, uint32_t *out_count,
                                          double *out_advance_x, double *out_advance_y)
{
    FontEngineShapeRequest request;
    FontEngineFeature local_features[64];
    FontEngineGlyphRun shaped;
    FontEngineGlyph *glyphs;
    uint32_t *mirrored_text = 0;
    const uint32_t *source_text = text + run->start;
    const uint32_t *run_text = source_text;
    uint32_t capacity = run->length;
    FontEngineStatus status;
    font_engine_shape_run_request(parent, run->script_tag, run->shaping_rtl, &request);
    if (parent != 0) {
        request.feature_count =
            font_engine_shape_run_features(parent, run->start, run->length, local_features);
        request.features = local_features;
    }
    if (capacity == 0u || (size_t)capacity > ((size_t)-1) / sizeof(*glyphs))
        return FONT_ENGINE_OUT_OF_MEMORY;
    if ((run->level & 1u) != 0u) {
        uint32_t index;
        for (index = 0u; index < run->length; ++index) {
            uint32_t consumed, glyph;
            uint32_t mirror;
            if (font->source_kind == FONT_ENGINE_SOURCE_SFNT &&
                font_engine_sfnt_view_mac_sequence(font->sfnt_view, source_text + index,
                                                       run->length - index, &consumed, &glyph)) {
                if (mirrored_text != 0)
                    memcpy(mirrored_text + index, source_text + index, consumed * sizeof(*mirrored_text));
                index += consumed - 1u;
                continue;
            }
            mirror = font_engine_unicode_bidi_mirror(source_text[index]);
            if (mirror != source_text[index]) {
                int supported = 0;
                if (mirrored_text == 0) {
                    if ((size_t)run->length > ((size_t)-1) / sizeof(*mirrored_text))
                        return FONT_ENGINE_OUT_OF_MEMORY;
                    mirrored_text = (uint32_t *)malloc((size_t)run->length * sizeof(*mirrored_text));
                    if (mirrored_text == 0)
                        return FONT_ENGINE_OUT_OF_MEMORY;
                    memcpy(mirrored_text, source_text, (size_t)index * sizeof(*mirrored_text));
                }
                status = font_engine_supports_character(engine, font, mirror, &supported);
                if (status != FONT_ENGINE_OK) {
                    free(mirrored_text);
                    return status;
                }
                if (supported != 0)
                    mirrored_text[index] = mirror;
                else
                    mirrored_text[index] = source_text[index];
            } else if (mirrored_text != 0) {
                mirrored_text[index] = source_text[index];
            }
        }
        if (mirrored_text != 0)
            run_text = mirrored_text;
    }
    glyphs = (FontEngineGlyph *)malloc((size_t)capacity * sizeof(*glyphs));
    if (glyphs == 0) {
        free(mirrored_text);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (;;) {
        memset(&shaped, 0, sizeof(shaped));
        shaped.struct_size = (uint32_t)sizeof(shaped);
        shaped.version = FONT_ENGINE_ABI_VERSION;
        shaped.glyphs = glyphs;
        shaped.glyph_capacity = capacity;
        /* The bidi run is already resolved. Re-entering Unicode itemization on
         * the original WorldScript hints would split the same run again. */
        if (font->source_kind == FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT) {
            status = font_engine_shape_mac_bitmap_sfnt(font, run_text, run->length, request.direction, &shaped);
        } else if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT && font->mac_nfnt_script) {
            uint32_t i;
            int kern = (font->flags & FONT_ENGINE_FONT_KERNING) != 0u;
            for (i = 0u; parent != 0 && i < parent->feature_count; ++i)
                if (parent->features[i].tag == 0x6b65726eu)
                    kern = parent->features[i].value != 0u;
            status =
                font_engine_shape_mac_nfnt(font, run_text, run->length, request.direction, kern, &shaped);
        } else
            status = font_engine_shape_unicode(engine, font, run_text, run->length, &request, &shaped);
        if (status != FONT_ENGINE_BUFFER_TOO_SMALL)
            break;
        if (shaped.glyph_count <= capacity || (size_t)shaped.glyph_count > ((size_t)-1) / sizeof(*glyphs)) {
            status = FONT_ENGINE_OUT_OF_MEMORY;
            break;
        }
        capacity = shaped.glyph_count;
        {
            FontEngineGlyph *larger =
                (FontEngineGlyph *)realloc(glyphs, (size_t)capacity * sizeof(*glyphs));
            if (larger == 0) {
                status = FONT_ENGINE_OUT_OF_MEMORY;
                break;
            }
            glyphs = larger;
        }
    }
    if (status != FONT_ENGINE_OK) {
        free(glyphs);
        free(mirrored_text);
        return status;
    }
    {
        uint32_t index;
        if (run->shaping_rtl != (run->level & 1u)) {
            uint32_t first = 0u, last = shaped.glyph_count;
            while (first < last) {
                FontEngineGlyph temporary;
                --last;
                if (first >= last)
                    break;
                temporary = glyphs[first];
                glyphs[first] = glyphs[last];
                glyphs[last] = temporary;
                ++first;
            }
        }
        for (index = 0u; index < shaped.glyph_count; ++index)
            glyphs[index].cluster_start += run->start;
    }
    *out_glyphs = glyphs;
    *out_count = shaped.glyph_count;
    *out_advance_x = shaped.advance_x;
    *out_advance_y = shaped.advance_y;
    free(mirrored_text);
    return FONT_ENGINE_OK;
}
