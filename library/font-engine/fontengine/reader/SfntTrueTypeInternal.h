#ifndef FE_SFNT_TRUETYPE_INTERNAL_H
#define FE_SFNT_TRUETYPE_INTERNAL_H

#include "fontengine/reader/SfntTrueTypeOutline.h"
#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeHintGlyph.h"

FontEngineStatus fe_sfnt_decode_simple_glyph(const SfntDirectory *directory,
                                                 const unsigned char *glyph, uint32_t glyph_length,
                                                 uint32_t glyph_id, const double *axis_coordinates,
                                                 uint32_t axis_count, FontEngineOutlineCommand *commands,
                                                 uint32_t capacity, uint32_t *out_count,
                                                 int transient_points, SfntOutlinePointList *out_points);
FontEngineStatus fe_sfnt_truetype_decode_glyph(const SfntDirectory *directory, uint32_t glyph_id,
                                                   const double *axis_coordinates, uint32_t axis_count,
                                                   FontEngineOutlineCommand *commands, uint32_t capacity,
                                                   uint32_t *out_count, uint32_t *glyph_stack, uint32_t depth,
                                                   SfntOutlinePointList *out_points);
FontEngineStatus fe_sfnt_truetype_outline_from_directory_hinted(
    const SfntDirectory *directory, uint32_t glyph_id, const double *axis_coordinates, uint32_t axis_count,
    double ppem, double point_size, uint32_t hint_render_flags, SfntTrueTypeHintCacheSlot *hint_cache_slot,
    FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count,
    uint16_t *out_scan_control, uint16_t *out_scan_type);

#endif
