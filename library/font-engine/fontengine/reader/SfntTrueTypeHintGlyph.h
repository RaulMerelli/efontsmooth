#ifndef FE_SFNT_TRUETYPE_HINT_GLYPH_H
#define FE_SFNT_TRUETYPE_HINT_GLYPH_H

#include "fontengine/reader/SfntOutlinePoints.h"

typedef struct SfntTrueTypeHintCacheSlot {
    void *implementation;
    int constructing;
} SfntTrueTypeHintCacheSlot;

void fe_sfnt_truetype_hint_cache_reset(SfntTrueTypeHintCacheSlot *slot);
void fe_sfnt_truetype_hint_cache_close(SfntTrueTypeHintCacheSlot *slot);
FontEngineStatus fe_sfnt_truetype_hint_cache_begin(SfntTrueTypeHintCacheSlot *slot);
void fe_sfnt_truetype_hint_cache_finish(SfntTrueTypeHintCacheSlot *slot, int completed);

FontEngineStatus fe_sfnt_truetype_hint_cached_simple_glyph(
    SfntTrueTypeHintCacheSlot *slot, SfntOutlinePointList *points, const unsigned char *fpgm,
    uint32_t fpgm_length, const unsigned char *prep, uint32_t prep_length, const unsigned char *cvt,
    uint32_t cvt_length, uint16_t storage_count, uint32_t twilight_point_count, uint16_t stack_capacity,
    const unsigned char *cvar, uint32_t cvar_length, const unsigned char *program, uint32_t program_length,
    const uint16_t *contour_ends, uint32_t contour_count, const double *variation_coordinates,
    uint16_t variation_axis_count);

FontEngineStatus fe_sfnt_truetype_hint_glyph(const SfntDirectory *directory,
                                                 SfntOutlinePointList *points,
                                                 const unsigned char *program, uint32_t program_length,
                                                 const double *variation_coordinates,
                                                 uint32_t variation_axis_count);

#endif
