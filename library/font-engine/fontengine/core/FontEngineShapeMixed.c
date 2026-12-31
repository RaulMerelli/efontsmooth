#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineGrapheme.h"
#include "fontengine/core/FontEngineBidiResolve.h"
#include "fontengine/core/FontEngineUnicodeBidi.h"
#include "fontengine/core/FontEngineUnicodeBidiPairs.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include "fontengine/core/FontEngineUnicodeJoining.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/core/FontEnginePfmCodepage.h"
#include "fontengine/core/FontEngineShapeBidiRun.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/reader/SfntMacCjk.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
static int is_removed_bidi_control(uint32_t codepoint)
{
    FontEngineBidiClass bidi_class = font_engine_unicode_bidi_class(codepoint);
    return codepoint == 0x061cu || codepoint == 0x200eu || codepoint == 0x200fu ||
           bidi_class == FONT_ENGINE_BIDI_LRE || bidi_class == FONT_ENGINE_BIDI_LRO ||
           bidi_class == FONT_ENGINE_BIDI_RLE || bidi_class == FONT_ENGINE_BIDI_RLO ||
           bidi_class == FONT_ENGINE_BIDI_PDF || bidi_class == FONT_ENGINE_BIDI_LRI ||
           bidi_class == FONT_ENGINE_BIDI_RLI || bidi_class == FONT_ENGINE_BIDI_FSI ||
           bidi_class == FONT_ENGINE_BIDI_PDI || bidi_class == FONT_ENGINE_BIDI_B ||
           bidi_class == FONT_ENGINE_BIDI_S;
}
static FontEngineStatus cluster_supported_by(FontEngine *engine, FontEngineFont *font,
                                                const uint32_t *text, uint32_t start, uint32_t end,
                                                int *out_supported)
{
    uint32_t index;
    *out_supported = 1;
    for (index = start; index < end; ++index) {
        int supported = 0;
        FontEngineStatus status;
        if (is_removed_bidi_control(text[index]))
            continue;
        status = font_engine_supports_character(engine, font, text[index], &supported);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_UNSUPPORTED)
            return status;
        if (status == FONT_ENGINE_UNSUPPORTED || supported == 0) {
            *out_supported = 0;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_OK;
}
static int is_cluster_extension(uint32_t codepoint, uint32_t previous)
{
    return font_engine_unicode_mark_class(codepoint) != 0 ||
           (codepoint >= 0xfe00u && codepoint <= 0xfe0fu) ||
           (codepoint >= 0xe0100u && codepoint <= 0xe01efu) ||
           (codepoint >= 0x1f3fbu && codepoint <= 0x1f3ffu) || codepoint == 0x200cu || codepoint == 0x200du ||
           previous == 0x200du;
}
static int joining_type_connects_next(FontEngineJoiningType type)
{
    return type == FONT_ENGINE_JOINING_L || type == FONT_ENGINE_JOINING_D ||
           type == FONT_ENGINE_JOINING_C;
}
static int joining_type_connects_previous(FontEngineJoiningType type)
{
    return type == FONT_ENGINE_JOINING_R || type == FONT_ENGINE_JOINING_D ||
           type == FONT_ENGINE_JOINING_C;
}
static uint32_t arabic_fallback_span_end(const uint32_t *text, uint32_t text_length, uint32_t start,
                                         uint32_t end)
{
    FontEngineJoiningType previous = FONT_ENGINE_JOINING_U;
    uint32_t index;
    for (index = start; index < end; ++index) {
        FontEngineJoiningType type = font_engine_unicode_joining_type(text[index]);
        if (text[index] == 0x200cu)
            previous = FONT_ENGINE_JOINING_U;
        else if (type != FONT_ENGINE_JOINING_T && type != FONT_ENGINE_JOINING_U)
            previous = type;
    }
    index = end;
    while (index < text_length && !is_removed_bidi_control(text[index])) {
        FontEngineJoiningType type = font_engine_unicode_joining_type(text[index]);
        if (type == FONT_ENGINE_JOINING_T) {
            ++index;
            continue;
        }
        if (!joining_type_connects_next(previous) || !joining_type_connects_previous(type))
            break;
        previous = type;
        ++index;
        while (index < text_length && !is_removed_bidi_control(text[index]) &&
               is_cluster_extension(text[index], text[index - 1u]))
            ++index;
    }
    return index;
}
FontEngineStatus font_engine_shape_mixed_direction(FontEngine *engine, FontEngineFont *font,
                                                          const uint32_t *text, uint32_t text_length,
                                                          const FontEngineShapeRequest *request,
                                                          FontEngineGlyphRun *in_out_run)
{
    unsigned char *levels = 0, paragraph_level;
    uint32_t *visual_order = 0, *run_indices = 0, *seen = 0, *scripts = 0, *grapheme_boundaries = 0;
    unsigned char *shaping_directions = 0;
    uint32_t *mac_analysis = 0;
    const uint32_t *analysis = text;
    FontEngineFont **selected_fonts = 0;
    FontEngineBidiRun *runs = 0;
    FontEngineGlyph *combined = 0;
    uint32_t run_count = 0u, combined_count = 0u, combined_capacity = 0u, visual_count = 0u, index;
    uint32_t grapheme_boundary_count = 0u, grapheme_boundary_index = 0u;
    uint32_t previous_visible_index = 0u;
    uint32_t previous_cluster_script = 0u;
    FontEngineFont *previous_cluster_font = 0;
    int have_previous_visible = 0;
    double advance_x = 0.0, advance_y = 0.0;
    FontEngineStatus status = FONT_ENGINE_UNSUPPORTED;
    if (request != 0 && request->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE &&
        request->pfm_track_flags != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (engine == 0 || font == 0 || text == 0 || text_length == 0u || in_out_run == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (text_length == 0xffffffffu || (size_t)text_length > ((size_t)-1) / sizeof(*visual_order) ||
        (size_t)text_length > ((size_t)-1) / sizeof(*runs))
        return FONT_ENGINE_OUT_OF_MEMORY;
    levels = (unsigned char *)malloc((size_t)text_length);
    visual_order = (uint32_t *)malloc((size_t)text_length * sizeof(*visual_order));
    run_indices = (uint32_t *)malloc((size_t)text_length * sizeof(*run_indices));
    seen = (uint32_t *)calloc((size_t)text_length, sizeof(*seen));
    scripts = (uint32_t *)malloc((size_t)text_length * sizeof(*scripts));
    grapheme_boundaries = (uint32_t *)malloc(((size_t)text_length + 1u) * sizeof(*grapheme_boundaries));
    shaping_directions = (unsigned char *)malloc((size_t)text_length);
    selected_fonts = (FontEngineFont **)malloc((size_t)text_length * sizeof(*selected_fonts));
    runs = (FontEngineBidiRun *)malloc((size_t)text_length * sizeof(*runs));
    if (levels == 0 || visual_order == 0 || run_indices == 0 || seen == 0 || scripts == 0 ||
        grapheme_boundaries == 0 || shaping_directions == 0 || selected_fonts == 0 || runs == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto cleanup;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT && font->mac_nfnt_script) {
        mac_analysis = (uint32_t *)malloc((size_t)text_length * sizeof(*mac_analysis));
        if (mac_analysis == 0) {
            status = FONT_ENGINE_OUT_OF_MEMORY;
            goto cleanup;
        }
        font_engine_mac_script_bidi_text((uint32_t)font->mac_nfnt_script, text, text_length,
                                             mac_analysis);
        analysis = mac_analysis;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT) {
        FontEngineMacBitmapSfntView view;
        status = font_engine_mac_bitmap_sfnt_open(font->source_bytes, font->source_byte_count, &view);
        if (status != FONT_ENGINE_OK)
            goto cleanup;
        if (view.info.cmap_mac && fe_sfnt_mac_cjk_encoding(view.info.cmap_mac_encoding)) {
            mac_analysis = (uint32_t *)malloc((size_t)text_length * sizeof(*mac_analysis));
            if (mac_analysis == 0) {
                status = FONT_ENGINE_OUT_OF_MEMORY;
                goto cleanup;
            }
            fe_sfnt_cmap_mac_analysis(&view.directory, &view.info, text, text_length, mac_analysis);
            analysis = mac_analysis;
        }
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SFNT &&
        font_engine_sfnt_view_has_mac_cjk(font->sfnt_view)) {
        mac_analysis = (uint32_t *)malloc((size_t)text_length * sizeof(*mac_analysis));
        if (mac_analysis == 0) {
            status = FONT_ENGINE_OUT_OF_MEMORY;
            goto cleanup;
        }
        font_engine_sfnt_view_mac_analysis(font->sfnt_view, text, text_length, mac_analysis);
        analysis = mac_analysis;
    }
    status = font_engine_grapheme_boundaries(analysis, text_length, grapheme_boundaries, text_length + 1u,
                                                 &grapheme_boundary_count);
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    {
        int bidi_status = font_engine_unicode_bidi_resolve(
            analysis, text_length, request != 0 ? request->direction : FONT_ENGINE_DIRECTION_AUTO, levels,
            visual_order, &visual_count, &paragraph_level);
        if (bidi_status <= 0) {
            if (bidi_status < 0)
                status = FONT_ENGINE_OUT_OF_MEMORY;
            goto cleanup;
        }
    }
    {
        uint32_t current_script = 0u;
        for (index = 0u; index < text_length; ++index) {
            FontEngineBidiClass bidi_class = font_engine_unicode_bidi_class(analysis[index]);
            uint32_t scalar_script = font_engine_shape_infer_script_tag(analysis[index]);
            if (bidi_class == FONT_ENGINE_BIDI_B || bidi_class == FONT_ENGINE_BIDI_S) {
                current_script = 0u;
                continue;
            }
            if (bidi_class == FONT_ENGINE_BIDI_L)
                shaping_directions[index] = 0u;
            else if (bidi_class == FONT_ENGINE_BIDI_R || bidi_class == FONT_ENGINE_BIDI_AL)
                shaping_directions[index] = 1u;
            else
                shaping_directions[index] = levels[index] & 1u;
            if (request != 0 && request->script_tag != 0u)
                scalar_script = request->script_tag;
            if (scalar_script != 0u)
                current_script = scalar_script;
            scripts[index] = current_script;
        }
        if (text_length != 0u && scripts[0] == 0u) {
            uint32_t next_script = 0u;
            for (index = 0u; index < text_length && next_script == 0u; ++index)
                next_script = scripts[index];
            if (next_script == 0u)
                next_script = 0x6c61746eu;
            for (index = 0u; index < text_length && scripts[index] == 0u; ++index)
                scripts[index] = next_script;
        }
    }
    for (index = 0u; index < text_length;) {
        uint32_t end = grapheme_boundaries[grapheme_boundary_index + 1u], cluster_index;
        FontEngineFont *selected = font;
        if (is_removed_bidi_control(text[index])) {
            for (cluster_index = index; cluster_index < end; ++cluster_index)
                selected_fonts[cluster_index] = font;
            previous_cluster_script = 0u;
            previous_cluster_font = font;
            index = end;
            ++grapheme_boundary_index;
            continue;
        }
        if (scripts[index] == 0x61726162u || scripts[index] == 0x73797263u) {
            uint32_t arabic_end = arabic_fallback_span_end(text, text_length, index, end);
            while (grapheme_boundary_index + 1u < grapheme_boundary_count &&
                   grapheme_boundaries[grapheme_boundary_index + 1u] < arabic_end)
                ++grapheme_boundary_index;
            end = grapheme_boundaries[grapheme_boundary_index + 1u];
        }
        status = FONT_ENGINE_OK;
        if (mac_analysis != 0 && font->source_kind == FONT_ENGINE_SOURCE_SFNT) {
            uint32_t consumed, glyph;
            if (font_engine_sfnt_view_mac_sequence(font->sfnt_view, text + index, text_length - index,
                                                       &consumed, &glyph) &&
                consumed == end - index) {
                for (cluster_index = index; cluster_index < end; ++cluster_index)
                    selected_fonts[cluster_index] = font;
                previous_cluster_script = scripts[index];
                previous_cluster_font = font;
                index = end;
                ++grapheme_boundary_index;
                continue;
            }
        }
        if (mac_analysis != 0 && font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT) {
            uint32_t consumed = 1u;
            uint32_t byte = font_engine_mac_script_sequence((uint32_t)font->mac_nfnt_script, text + index,
                                                                text_length - index, 0, &consumed);
            if (consumed == end - index && byte >= font->mac_nfnt_info.first_character &&
                byte <= font->mac_nfnt_info.last_character) {
                for (cluster_index = index; cluster_index < end; ++cluster_index)
                    selected_fonts[cluster_index] = font;
                previous_cluster_script = scripts[index];
                previous_cluster_font = font;
                index = end;
                ++grapheme_boundary_index;
                continue;
            }
        }
        if (scripts[index] != 0u && scripts[index] == previous_cluster_script && previous_cluster_font != 0 &&
            previous_cluster_font != font && font_engine_shape_infer_script_tag(text[index]) == 0u) {
            int fallback_supported = 0;
            status =
                cluster_supported_by(engine, previous_cluster_font, text, index, end, &fallback_supported);
            if (status == FONT_ENGINE_OK && fallback_supported)
                selected = previous_cluster_font;
        }
        if (status == FONT_ENGINE_OK && selected == font)
            status = font_engine_fallback_select_cluster(engine, font, text, index, end, &selected);
        if (status != FONT_ENGINE_OK)
            goto cleanup;
        for (cluster_index = index; cluster_index < end; ++cluster_index)
            selected_fonts[cluster_index] = selected;
        previous_cluster_script = scripts[index];
        previous_cluster_font = selected;
        index = end;
        ++grapheme_boundary_index;
    }
    for (index = 0u; index < text_length; ++index) {
        if (is_removed_bidi_control(text[index])) {
            have_previous_visible = 0;
            continue;
        }
        if (have_previous_visible == 0 || index != previous_visible_index + 1u ||
            levels[index] != levels[previous_visible_index] ||
            scripts[index] != scripts[previous_visible_index] ||
            shaping_directions[index] != shaping_directions[previous_visible_index] ||
            selected_fonts[index] != selected_fonts[previous_visible_index]) {
            FontEngineBidiRun *run = &runs[run_count];
            run->start = index;
            run->length = 1u;
            run->script_tag = scripts[index] != 0u ? scripts[index] : 0x6c61746eu;
            run->level = levels[index];
            run->shaping_rtl = shaping_directions[index];
            run->font = selected_fonts[index];
            ++run_count;
        } else
            ++runs[run_count - 1u].length;
        run_indices[index] = run_count - 1u;
        previous_visible_index = index;
        have_previous_visible = 1;
    }
    for (index = 0u; index < visual_count; ++index) {
        uint32_t source_index = visual_order[index];
        uint32_t run_index;
        if (is_removed_bidi_control(text[source_index]))
            continue;
        run_index = run_indices[source_index];
        if (seen[run_index] != 0u)
            continue;
        seen[run_index] = 1u;
        {
            FontEngineGlyph *glyphs = 0;
            uint32_t glyph_count = 0u, glyph_index;
            double run_advance_x = 0.0, run_advance_y = 0.0;
            status =
                font_engine_shape_bidi_run(engine, runs[run_index].font, text, &runs[run_index], request,
                                               &glyphs, &glyph_count, &run_advance_x, &run_advance_y);
            if (status != FONT_ENGINE_OK) {
                free(glyphs);
                goto cleanup;
            }
            if (glyph_count > 0xffffffffu - combined_count) {
                free(glyphs);
                status = FONT_ENGINE_OUT_OF_MEMORY;
                goto cleanup;
            }
            if (combined_count + glyph_count > combined_capacity) {
                uint32_t capacity = combined_capacity == 0u ? glyph_count : combined_capacity;
                FontEngineGlyph *larger;
                while (capacity < combined_count + glyph_count) {
                    if (capacity > 0x7fffffffu) {
                        capacity = combined_count + glyph_count;
                        break;
                    }
                    capacity *= 2u;
                }
                if ((size_t)capacity > ((size_t)-1) / sizeof(*combined)) {
                    free(glyphs);
                    status = FONT_ENGINE_OUT_OF_MEMORY;
                    goto cleanup;
                }
                larger = (FontEngineGlyph *)realloc(combined, (size_t)capacity * sizeof(*combined));
                if (larger == 0) {
                    free(glyphs);
                    status = FONT_ENGINE_OUT_OF_MEMORY;
                    goto cleanup;
                }
                combined = larger;
                combined_capacity = capacity;
            }
            for (glyph_index = 0u; glyph_index < glyph_count; ++glyph_index)
                combined[combined_count + glyph_index] = glyphs[glyph_index];
            combined_count += glyph_count;
            advance_x += run_advance_x;
            advance_y += run_advance_y;
            free(glyphs);
        }
    }
    if (combined_count > in_out_run->glyph_capacity) {
        in_out_run->glyph_count = combined_count;
        in_out_run->advance_x = 0.0;
        in_out_run->advance_y = 0.0;
        status = FONT_ENGINE_BUFFER_TOO_SMALL;
        goto cleanup;
    }
    if (combined_count != 0u)
        memcpy(in_out_run->glyphs, combined, (size_t)combined_count * sizeof(*combined));
    in_out_run->glyph_count = combined_count;
    in_out_run->advance_x = advance_x;
    in_out_run->advance_y = advance_y;
    status = FONT_ENGINE_OK;
cleanup:
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) {
        in_out_run->glyph_count = 0u;
        in_out_run->advance_x = 0.0;
        in_out_run->advance_y = 0.0;
    }
    free(levels);
    free(visual_order);
    free(run_indices);
    free(seen);
    free(scripts);
    free(grapheme_boundaries);
    free(shaping_directions);
    free(mac_analysis);
    free(selected_fonts);
    free(runs);
    free(combined);
    return status;
}
