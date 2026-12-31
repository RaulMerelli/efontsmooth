#include "fontengine/reader/SfntTrueTypeInternal.h"
#include "fontengine/reader/SfntTrueTypeCommands.h"
#include "fontengine/reader/SfntOutlinePoints.h"

#include <stdlib.h>
static uint16_t hint_outline_read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

FontEngineStatus fe_sfnt_truetype_outline_from_directory_hinted(
    const SfntDirectory *directory, uint32_t glyph_id, const double *axis_coordinates, uint32_t axis_count,
    double ppem, double point_size, uint32_t hint_render_flags, SfntTrueTypeHintCacheSlot *hint_cache_slot,
    FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count, uint16_t *out_scan_control,
    uint16_t *out_scan_type)
{
    const SfntTable *head;
    uint32_t glyph_stack[32];
    FontEngineStatus status;
    SfntOutlinePointList points = {0, 0u, 0u};
    if (directory == 0 || out_count == 0 || !(ppem > 0.0) || ppem > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    head = fe_sfnt_directory_find(directory, 0x68656164u);
    if (head == 0 || head->length < 20u)
        return FONT_ENGINE_INVALID_FONT;
    points.ppem = ppem;
    points.point_size = point_size;
    points.hint_render_flags = hint_render_flags;
    points.units_per_em = (double)hint_outline_read_be16(directory->bytes + head->offset + 18u);
    points.hint_cache_slot = hint_cache_slot;
    if (points.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    *out_count = 0u;
    status = fe_sfnt_truetype_hint_cache_begin(hint_cache_slot);
    if (status != FONT_ENGINE_OK)
        return status;
    status = fe_sfnt_truetype_decode_glyph(directory, glyph_id, axis_coordinates, axis_count, commands,
                                            capacity, out_count, glyph_stack, 0u, &points);
    if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL)
        fe_sfnt_truetype_normalize_origin(&points, commands, capacity, *out_count);
    if (out_scan_control != 0)
        *out_scan_control = points.scan_control;
    if (out_scan_type != 0)
        *out_scan_type = points.scan_type;
    fe_sfnt_outline_points_clear(&points);
    /* Command-capacity trials and failed composites are not accepted outlines. */
    fe_sfnt_truetype_hint_cache_finish(hint_cache_slot, status == FONT_ENGINE_OK);
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL)
        *out_count = 0u;
    return status;
}
