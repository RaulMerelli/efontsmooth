#include "fontengine/core/FontEngineAfmTrack.h"

#include <float.h>
#include <string.h>

FontEngineStatus font_engine_afm_track_select(const FontEngineFont *font,
                                                     const FontEngineShapeRequest *request,
                                                     double *out_adjustment)
{
    const FontEngineReaderAbi *reader;
    FontEngineStatus status;
    double points, adjustment;
    if (font->source_kind != FONT_ENGINE_SOURCE_AFM && font->source_kind != FONT_ENGINE_SOURCE_TYPE1)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->afm_view == 0)
        return FONT_ENGINE_NOT_FOUND;
    if (!(font->point_size > 0.0 && font->point_size <= DBL_MAX))
        return FONT_ENGINE_INVALID_ARGUMENT;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->afm_track_kern_value == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status =
        reader->afm_track_kern_value(font->afm_view, request->afm_track_degree, font->point_size, &points);
    if (status != FONT_ENGINE_OK)
        return status;
    /* AFM k(p) is a displacement in points, not a fraction of an em. */
    adjustment = (points / font->point_size) * font->em_size;
    if (!(adjustment >= -DBL_MAX && adjustment <= DBL_MAX))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_adjustment = adjustment;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_afm_track_apply(FontEngineStatus status, double adjustment,
                                                    FontEngineTextDirection direction,
                                                    FontEngineGlyphRun *run)
{
    uint32_t index;
    if (status != FONT_ENGINE_OK || adjustment == 0.0 || run->glyph_count < 2u)
        return status;
    /* Apply between glyphs, after pair kerning and spacing. AFM vertical
       advances run down the font's y axis, so tightening has the opposite sign. */
    for (index = 0u; index + 1u < run->glyph_count; ++index) {
        if (direction == FONT_ENGINE_DIRECTION_TTB)
            run->glyphs[index].advance_y -= adjustment;
        else
            run->glyphs[index].advance_x += adjustment;
    }
    if (direction == FONT_ENGINE_DIRECTION_TTB)
        run->advance_y -= adjustment * (run->glyph_count - 1u);
    else
        run->advance_x += adjustment * (run->glyph_count - 1u);
    return status;
}

FontEngineStatus font_engine_afm_track_mixed(FontEngine *engine, FontEngineFont *font,
                                                    const uint32_t *text, uint32_t length,
                                                    const FontEngineShapeRequest *request,
                                                    double adjustment, FontEngineTextDirection direction,
                                                    FontEngineGlyphRun *run)
{
    FontEngineShapeRequest untracked;
    FontEngineStatus status;
    uint32_t index;
    if (direction == FONT_ENGINE_DIRECTION_TTB)
        return FONT_ENGINE_UNSUPPORTED;
    memcpy(&untracked, request, FONT_ENGINE_SHAPE_AFM_TRACK_SIZE);
    untracked.struct_size = (uint32_t)sizeof(untracked);
    untracked.pfm_track_flags = 0u;
    status = font_engine_shape_mixed_direction(engine, font, text, length, &untracked, run);
    if (status != FONT_ENGINE_OK)
        return status;
    for (index = 0u; index < run->glyph_count; ++index) {
        if (run->glyphs[index].face_identity != font->face_identity) {
            run->glyph_count = 0u;
            run->advance_x = run->advance_y = 0.0;
            return FONT_ENGINE_UNSUPPORTED;
        }
    }
    return font_engine_afm_track_apply(status, adjustment, direction, run);
}
