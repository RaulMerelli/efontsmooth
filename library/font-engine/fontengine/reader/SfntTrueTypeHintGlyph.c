#include "fontengine/reader/SfntTrueTypeHintGlyph.h"

#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntTrueTypeHint.h"
#include "fontengine/reader/SfntTrueTypeHintPoint.h"
#include "fontengine/reader/SfntTrueTypeHintState.h"

static uint16_t hint_glyph_read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static FontEngineStatus hint_glyph_variation_axis_count(const SfntDirectory *directory,
                                                           const double *coordinates,
                                                           uint32_t requested_count, uint16_t *out_count)
{
    const SfntTable *fvar;
    const unsigned char *table;
    uint16_t axes_offset, axis_count, record_size;
    if (directory == 0 || out_count == 0 || (requested_count != 0u && coordinates == 0) ||
        requested_count > 256u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (requested_count != 0u) {
        *out_count = (uint16_t)requested_count;
        return FONT_ENGINE_OK;
    }
    fvar = fe_sfnt_directory_find(directory, 0x66766172u);
    if (fvar == 0) {
        *out_count = 0u;
        return FONT_ENGINE_OK;
    }
    if (fvar->length < 16u)
        return FONT_ENGINE_INVALID_FONT;
    table = directory->bytes + fvar->offset;
    if (hint_glyph_read_be16(table) != 1u || hint_glyph_read_be16(table + 2u) != 0u ||
        hint_glyph_read_be16(table + 6u) != 2u)
        return FONT_ENGINE_INVALID_FONT;
    axes_offset = hint_glyph_read_be16(table + 4u);
    axis_count = hint_glyph_read_be16(table + 8u);
    record_size = hint_glyph_read_be16(table + 10u);
    if (axes_offset < 16u || record_size < 20u || axis_count > 256u || axes_offset > fvar->length ||
        (axis_count != 0u && axis_count > (fvar->length - axes_offset) / record_size))
        return FONT_ENGINE_INVALID_FONT;
    *out_count = axis_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_truetype_hint_glyph(const SfntDirectory *directory,
                                                 SfntOutlinePointList *points,
                                                 const unsigned char *program, uint32_t program_length,
                                                 const double *variation_coordinates,
                                                 uint32_t variation_axis_count)
{
    const SfntTable *fpgm, *prep, *cvt, *cvar, *maxp;
    const unsigned char *fpgm_bytes = 0, *prep_bytes = 0, *cvt_bytes = 0, *cvar_bytes = 0;
    uint32_t fpgm_length = 0u, prep_length = 0u, cvt_length = 0u, cvar_length = 0u;
    uint16_t storage_count = 0u;
    uint32_t twilight_point_count = 4u;
    uint16_t stack_capacity = FE_TT_HINT_STACK_DEFAULT;
    uint16_t hint_axis_count;
    FontEngineStatus status;
    if (directory == 0 || points == 0 || (program == 0 && program_length != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!(points->ppem > 0.0))
        return FONT_ENGINE_OK;
    /* TrueType instructions operate on F26Dot6 device coordinates. */
    if (!fe_sfnt_truetype_hint_scale_points(points))
        return FONT_ENGINE_INVALID_FONT;
    if (program_length == 0u &&
        fe_sfnt_directory_find(directory, 0x6670676du) == 0 &&
        fe_sfnt_directory_find(directory, 0x70726570u) == 0)
        return fe_sfnt_truetype_hint_round_phantoms(points) ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
    status = hint_glyph_variation_axis_count(directory, variation_coordinates, variation_axis_count,
                                             &hint_axis_count);
    if (status != FONT_ENGINE_OK)
        return status;
    fpgm = fe_sfnt_directory_find(directory, 0x6670676du);
    prep = fe_sfnt_directory_find(directory, 0x70726570u);
    cvt = fe_sfnt_directory_find(directory, 0x63767420u);
    cvar = fe_sfnt_directory_find(directory, 0x63766172u);
    maxp = fe_sfnt_directory_find(directory, 0x6d617870u);
    if (fpgm != 0) {
        fpgm_bytes = directory->bytes + fpgm->offset;
        fpgm_length = fpgm->length;
    }
    if (prep != 0) {
        prep_bytes = directory->bytes + prep->offset;
        prep_length = prep->length;
    }
    if (cvt != 0) {
        cvt_bytes = directory->bytes + cvt->offset;
        cvt_length = cvt->length;
    }
    if (cvar != 0) {
        cvar_bytes = directory->bytes + cvar->offset;
        cvar_length = cvar->length;
    }
    if (maxp == 0 || maxp->length < 6u)
        return FONT_ENGINE_INVALID_FONT;
    if (hint_glyph_read_be16(directory->bytes + maxp->offset) == 1u && maxp->length >= 20u) {
        storage_count = hint_glyph_read_be16(directory->bytes + maxp->offset + 18u);
        twilight_point_count = (uint32_t)hint_glyph_read_be16(directory->bytes + maxp->offset + 16u) + 4u;
    }
    if (hint_glyph_read_be16(directory->bytes + maxp->offset) == 1u && maxp->length >= 26u) {
        uint16_t declared_stack_capacity = hint_glyph_read_be16(directory->bytes + maxp->offset + 24u);
        if (declared_stack_capacity != 0u)
            stack_capacity = declared_stack_capacity;
    }
    if (points->hint_cache_slot != 0)
        return fe_sfnt_truetype_hint_cached_simple_glyph(
            points->hint_cache_slot, points, fpgm_bytes, fpgm_length, prep_bytes, prep_length, cvt_bytes,
            cvt_length, storage_count, twilight_point_count, stack_capacity, cvar_bytes, cvar_length, program, program_length,
            points->contour_ends, points->contour_count, variation_coordinates, hint_axis_count);
    return fe_sfnt_truetype_hint_simple_glyph(
        points, fpgm_bytes, fpgm_length, prep_bytes, prep_length, cvt_bytes, cvt_length, storage_count,
        twilight_point_count, stack_capacity, cvar_bytes, cvar_length, program, program_length, points->contour_ends, points->contour_count,
        variation_coordinates, hint_axis_count);
}
