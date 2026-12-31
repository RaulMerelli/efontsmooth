#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/abi/FontEngineSvgAlternatesAbi.h"
#include "fontengine/abi/FontEngineSvgMetricsAbi.h"
#include "fontengine/abi/FontEngineSvgKerningAbi.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

static int finite_coordinate(double value)
{
    return value >= -DBL_MAX && value <= DBL_MAX;
}

static FontEngineStatus resolve_reference(const FontEngineSvgGlyphRef *ref, uint32_t *index)
{
    const FontEngineSvgReferenceAbi *api;
    if (ref->font == 0 || ref->font->source_kind != FONT_ENGINE_SOURCE_SVG_FONT ||
        ref->font->svg_font_view == 0 || ref->text == 0 || ref->length == 0u)
        return FONT_ENGINE_NOT_FOUND;
    api = font_engine_svg_reference_get_abi(FONT_ENGINE_SVG_REFERENCE_ABI_VERSION);
    if (api == 0)
        return FONT_ENGINE_UNSUPPORTED;
    return api->find(ref->font->svg_font_view, ref->kind, ref->text, ref->length, index);
}

static FontEngineStatus select_candidate(const FontEngineSvgAlternatesRequest *request, uint32_t *first,
                                            uint32_t *count)
{
    uint32_t i, j;
    for (i = 0u; i < request->candidate_count; ++i) {
        const FontEngineSvgGlyphCandidate *candidate = &request->candidates[i];
        if (candidate->count == 0u || candidate->first > request->reference_count ||
            candidate->count > request->reference_count - candidate->first)
            return FONT_ENGINE_INVALID_ARGUMENT;
        for (j = 0u; j < candidate->count; ++j) {
            const FontEngineSvgGlyphRef *ref = &request->references[candidate->first + j];
            uint32_t index;
            FontEngineStatus status;
            if ((ref->position_flags & ~15u) != 0u ||
                ((ref->position_flags & FONT_ENGINE_SVG_REF_X) && !finite_coordinate(ref->x)) ||
                ((ref->position_flags & FONT_ENGINE_SVG_REF_Y) && !finite_coordinate(ref->y)) ||
                ((ref->position_flags & FONT_ENGINE_SVG_REF_DX) && !finite_coordinate(ref->dx)) ||
                ((ref->position_flags & FONT_ENGINE_SVG_REF_DY) && !finite_coordinate(ref->dy)))
                return FONT_ENGINE_INVALID_ARGUMENT;
            status = resolve_reference(ref, &index);
            if (status == FONT_ENGINE_NOT_FOUND)
                break;
            if (status != FONT_ENGINE_OK)
                return status;
        }
        if (j == candidate->count) {
            *first = candidate->first;
            *count = candidate->count;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}

FontEngineStatus font_engine_shape_svg_alternates(FontEngine *engine,
                                                         const FontEngineSvgAlternatesRequest *request,
                                                         FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader;
    const FontEngineSvgMetricsAbi *metrics;
    const FontEngineSvgKerningAbi *kerning;
    uint32_t first = 0u, count = 0u, i;
    double pen_x = 0.0, pen_y = 0.0, cursor_x = 0.0, cursor_y = 0.0;
    int vertical;
    FontEngineGlyph *glyphs;
    FontEngineStatus status;
    if (engine == 0 || request == 0 || run == 0 || request->struct_size < sizeof(*request) ||
        request->version != FONT_ENGINE_ABI_VERSION || run->struct_size < sizeof(*run) ||
        run->version != FONT_ENGINE_ABI_VERSION || (run->glyphs == 0 && run->glyph_capacity != 0u) ||
        (request->reference_count != 0u && request->references == 0) ||
        (request->candidate_count != 0u && request->candidates == 0) ||
        (request->flags & ~FONT_ENGINE_SVG_ALTERNATES_KERN) != 0u ||
        request->direction < FONT_ENGINE_DIRECTION_LTR ||
        request->direction > FONT_ENGINE_DIRECTION_BTT)
        return FONT_ENGINE_INVALID_ARGUMENT;
    run->glyph_count = 0u;
    run->advance_x = run->advance_y = 0.0;
    status = select_candidate(request, &first, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    run->glyph_count = count;
    if (count > run->glyph_capacity)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    metrics = font_engine_svg_metrics_get_abi(FONT_ENGINE_SVG_METRICS_ABI_VERSION);
    kerning = font_engine_svg_kerning_get_abi(FONT_ENGINE_SVG_KERNING_ABI_VERSION);
    if (reader == 0 || reader->specialized.svg_font.glyph == 0 || metrics == 0 || kerning == 0)
        return FONT_ENGINE_UNSUPPORTED;
    vertical = request->direction == FONT_ENGINE_DIRECTION_TTB ||
               request->direction == FONT_ENGINE_DIRECTION_BTT;
    if ((size_t)count > (size_t)-1 / sizeof(*glyphs))
        return FONT_ENGINE_OUT_OF_MEMORY;
    glyphs = (FontEngineGlyph *)malloc((size_t)count * sizeof(*glyphs));
    if (glyphs == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (i = 0u; i < count; ++i) {
        const FontEngineSvgGlyphRef *ref = &request->references[first + i];
        FontEngineSvgGlyphInfo glyph;
        FontEngineGlyph *out = &glyphs[i];
        uint32_t index;
        double hx, hy, va, vx, vy, scale, advance, adjust = 0.0, x, y, end_x, end_y;
        status = resolve_reference(ref, &index);
        if (status != FONT_ENGINE_OK)
            goto failed;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.svg_font.glyph(ref->font->svg_font_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            goto failed;
        status = metrics->metrics(ref->font->svg_font_view, index, &hx, &hy, &va, &vx, &vy);
        if (status != FONT_ENGINE_OK)
            goto failed;
        scale = ref->font->em_size / ref->font->face_info.units_per_em;
        if (!(scale > 0.0) || !finite_coordinate(scale)) {
            status = FONT_ENGINE_INVALID_FONT;
            goto failed;
        }
        x = (ref->position_flags & FONT_ENGINE_SVG_REF_X) ? ref->x * scale : cursor_x;
        y = (ref->position_flags & FONT_ENGINE_SVG_REF_Y) ? ref->y * scale : cursor_y;
        if (ref->position_flags & FONT_ENGINE_SVG_REF_DX)
            x += ref->dx * scale;
        if (ref->position_flags & FONT_ENGINE_SVG_REF_DY)
            y += ref->dy * scale;
        if ((request->flags & FONT_ENGINE_SVG_ALTERNATES_KERN) && i + 1u < count) {
            const FontEngineSvgGlyphRef *next = &request->references[first + i + 1u];
            uint32_t next_index;
            if (ref->font == next->font && resolve_reference(next, &next_index) == FONT_ENGINE_OK) {
                status = kerning->pair(ref->font->svg_font_view, index, next_index, vertical, &adjust);
                if (status != FONT_ENGINE_OK)
                    goto failed;
            }
        }
        advance = (vertical ? va : glyph.advance) * scale - adjust * scale;
        if (i + 1u < count)
            advance += ref->font->letter_spacing;
        end_x = x + (vertical ? 0.0 : advance);
        end_y =
            y + (vertical ? (request->direction == FONT_ENGINE_DIRECTION_TTB ? -advance : advance) : 0.0);
        if (!finite_coordinate(end_x) || !finite_coordinate(end_y) || !finite_coordinate(x - pen_x) ||
            !finite_coordinate(y - pen_y) ||
            !finite_coordinate(x - pen_x - (vertical ? (vx - hx) * scale : 0.0)) ||
            !finite_coordinate(y - pen_y - (vertical ? (vy - hy) * scale : 0.0)) ||
            !finite_coordinate(end_x - pen_x) || !finite_coordinate(end_y - pen_y)) {
            status = FONT_ENGINE_INVALID_ARGUMENT;
            goto failed;
        }
        out->glyph_id = index + 1u;
        out->face_identity = ref->font->face_identity;
        out->cluster_start = 0u;
        out->cluster_length = 0u;
        out->offset_x = x - pen_x - (vertical ? (vx - hx) * scale : 0.0);
        out->offset_y = y - pen_y - (vertical ? (vy - hy) * scale : 0.0);
        out->advance_x = end_x - pen_x;
        out->advance_y = end_y - pen_y;
        pen_x = cursor_x = end_x;
        pen_y = cursor_y = end_y;
    }
    memcpy(run->glyphs, glyphs, (size_t)count * sizeof(*glyphs));
    free(glyphs);
    run->advance_x = pen_x;
    run->advance_y = pen_y;
    return FONT_ENGINE_OK;
failed:
    free(glyphs);
    run->glyph_count = 0u;
    return status;
}
