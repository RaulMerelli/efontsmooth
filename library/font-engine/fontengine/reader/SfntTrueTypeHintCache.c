#include "fontengine/reader/SfntTrueTypeHintGlyph.h"
#include "fontengine/reader/SfntTrueTypeHintState.h"
#include "fontengine/reader/SfntTrueTypeHint.h"
#include "fontengine/reader/SfntTrueTypeHintPoint.h"

#include <stdlib.h>
#include <string.h>
typedef struct TrueTypeHintCache {
    TrueTypeHintState base;
    TrueTypeHintState work;
    SfntOutlinePoint *saved_points;
    double *saved_original;
    unsigned char *saved_touched;
    int saved_valid;
    const unsigned char *fpgm;
    const unsigned char *prep;
    const unsigned char *cvt;
    const unsigned char *cvar;
    uint32_t fpgm_length, prep_length, cvt_length;
    uint32_t cvar_length;
    uint16_t storage_count, stack_capacity, variation_axis_count;
    uint32_t twilight_point_count;
    double *variation_coordinates;
    double ppem, point_size, units_per_em;
    uint32_t hint_render_flags;
    int valid, cacheable, work_initialized;
    FontEngineStatus unavailable_status;
} TrueTypeHintCache;

static void hint_cache_data_close(TrueTypeHintCache *cache)
{
    if (cache == 0)
        return;
    fe_sfnt_truetype_hint_state_close(&cache->base);
    fe_sfnt_truetype_hint_state_close(&cache->work);
    free(cache->variation_coordinates);
    free(cache->saved_points);
    free(cache->saved_original);
    free(cache->saved_touched);
    free(cache);
}

void fe_sfnt_truetype_hint_cache_reset(SfntTrueTypeHintCacheSlot *slot)
{
    if (slot != 0) {
        hint_cache_data_close((TrueTypeHintCache *)slot->implementation);
        slot->implementation = 0;
        slot->constructing = 0;
    }
}

void fe_sfnt_truetype_hint_cache_close(SfntTrueTypeHintCacheSlot *slot)
{
    fe_sfnt_truetype_hint_cache_reset(slot);
}

/* Only contour arrays are provisional. Prepared graphics, CVT and storage
 * retain their existing policy. A construction includes all composite children. */
FontEngineStatus fe_sfnt_truetype_hint_cache_begin(SfntTrueTypeHintCacheSlot *slot)
{
    TrueTypeHintCache *cache;
    if (slot == 0)
        return FONT_ENGINE_OK;
    if (slot->constructing)
        return FONT_ENGINE_INVALID_ARGUMENT;
    slot->constructing = 1;
    cache = (TrueTypeHintCache *)slot->implementation;
    if (cache != 0)
        cache->saved_valid = 0;
    return FONT_ENGINE_OK;
}

static FontEngineStatus hint_cache_save_twilight(TrueTypeHintCache *cache)
{
    size_t count = cache->base.twilight.count;
    if (cache->saved_valid || count == 0u)
        return FONT_ENGINE_OK;
    if (count > ((size_t)-1) / sizeof(*cache->saved_points) || count > ((size_t)-1) / (2u * sizeof(double)) ||
        count > ((size_t)-1) / 2u - 4u)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (cache->saved_points == 0) {
        cache->saved_points = (SfntOutlinePoint *)malloc(count * sizeof(*cache->saved_points));
        cache->saved_original = (double *)malloc(count * 2u * sizeof(double));
        cache->saved_touched = (unsigned char *)malloc((count + 4u) * 2u);
        if (cache->saved_points == 0 || cache->saved_original == 0 || cache->saved_touched == 0) {
            free(cache->saved_points);
            free(cache->saved_original);
            free(cache->saved_touched);
            cache->saved_points = 0;
            cache->saved_original = 0;
            cache->saved_touched = 0;
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
    }
    memcpy(cache->saved_points, cache->base.twilight.points, count * sizeof(*cache->saved_points));
    memcpy(cache->saved_original, cache->base.original_twilight, count * 2u * sizeof(double));
    memcpy(cache->saved_touched, cache->base.twilight_touched, (count + 4u) * 2u);
    cache->saved_valid = 1;
    return FONT_ENGINE_OK;
}

void fe_sfnt_truetype_hint_cache_finish(SfntTrueTypeHintCacheSlot *slot, int completed)
{
    TrueTypeHintCache *cache;
    size_t count;
    if (slot == 0)
        return;
    cache = (TrueTypeHintCache *)slot->implementation;
    if (cache != 0 && cache->saved_valid) {
        count = cache->base.twilight.count;
        if (!completed) {
            memcpy(cache->base.twilight.points, cache->saved_points, count * sizeof(*cache->saved_points));
            memcpy(cache->base.original_twilight, cache->saved_original, count * 2u * sizeof(double));
            memcpy(cache->base.twilight_touched, cache->saved_touched, (count + 4u) * 2u);
        }
        cache->saved_valid = 0;
    }
    slot->constructing = 0;
}

static int hint_cache_key_matches(const TrueTypeHintCache *cache, const SfntOutlinePointList *points,
                                  const unsigned char *fpgm, uint32_t fpgm_length, const unsigned char *prep,
                                  uint32_t prep_length, const unsigned char *cvt, uint32_t cvt_length,
                                  const unsigned char *cvar, uint32_t cvar_length, uint16_t storage_count,
                                  uint32_t twilight_point_count, uint16_t stack_capacity,
                                  const double *variation_coordinates, uint16_t variation_axis_count)
{
    uint16_t index;
    if (cache == 0 || !cache->valid || cache->fpgm != fpgm || cache->fpgm_length != fpgm_length ||
        cache->prep != prep || cache->prep_length != prep_length || cache->cvt != cvt ||
        cache->cvt_length != cvt_length || cache->cvar != cvar || cache->cvar_length != cvar_length ||
        cache->storage_count != storage_count || cache->twilight_point_count != twilight_point_count ||
        cache->stack_capacity != stack_capacity || cache->variation_axis_count != variation_axis_count ||
        cache->ppem != points->ppem || cache->point_size != points->point_size ||
        cache->units_per_em != points->units_per_em || cache->hint_render_flags != points->hint_render_flags)
        return 0;
    for (index = 0u; index < variation_axis_count; ++index)
        if (cache->variation_coordinates[index] !=
            (variation_coordinates != 0 ? variation_coordinates[index] : 0.0))
            return 0;
    return 1;
}

static FontEngineStatus
hint_cache_build(SfntTrueTypeHintCacheSlot *slot, SfntOutlinePointList *points,
                 const unsigned char *fpgm, uint32_t fpgm_length, const unsigned char *prep,
                 uint32_t prep_length, const unsigned char *cvt, uint32_t cvt_length, uint16_t storage_count,
                 const unsigned char *cvar, uint32_t cvar_length, uint32_t twilight_point_count,
                 uint16_t stack_capacity, const double *variation_coordinates, uint16_t variation_axis_count)
{
    TrueTypeHintCache *cache;
    SfntOutlinePointList empty_points;
    FontEngineStatus status;
    cache = (TrueTypeHintCache *)calloc(1u, sizeof(*cache));
    if (cache == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    cache->fpgm = fpgm;
    cache->fpgm_length = fpgm_length;
    cache->prep = prep;
    cache->prep_length = prep_length;
    cache->cvt = cvt;
    cache->cvt_length = cvt_length;
    cache->cvar = cvar;
    cache->cvar_length = cvar_length;
    cache->storage_count = storage_count;
    cache->twilight_point_count = twilight_point_count;
    cache->stack_capacity = stack_capacity;
    cache->variation_axis_count = variation_axis_count;
    cache->ppem = points->ppem;
    cache->point_size = points->point_size;
    cache->units_per_em = points->units_per_em;
    cache->hint_render_flags = points->hint_render_flags;
    if (variation_axis_count != 0u) {
        cache->variation_coordinates = (double *)malloc((size_t)variation_axis_count * sizeof(double));
        if (cache->variation_coordinates == 0) {
            hint_cache_data_close(cache);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        if (variation_coordinates != 0)
            memcpy(cache->variation_coordinates, variation_coordinates,
                   (size_t)variation_axis_count * sizeof(double));
        else
            memset(cache->variation_coordinates, 0, (size_t)variation_axis_count * sizeof(double));
    }
    cache->valid = 1;
    /* Keep the outer construction scope when PREP creates a new context. */
    hint_cache_data_close((TrueTypeHintCache *)slot->implementation);
    slot->implementation = cache;
    memset(&empty_points, 0, sizeof(empty_points));
    empty_points.ppem = points->ppem;
    empty_points.point_size = points->point_size;
    empty_points.units_per_em = points->units_per_em;
    empty_points.hint_render_flags = points->hint_render_flags;
    status = fe_sfnt_truetype_hint_state_init(&cache->base, &empty_points, cvt, cvt_length, storage_count,
                                               twilight_point_count, stack_capacity, cvar, cvar_length,
                                               variation_coordinates, variation_axis_count);
    if (status == FONT_ENGINE_OK)
        status = fe_sfnt_truetype_hint_state_run_programs(&cache->base, &empty_points, fpgm, fpgm_length,
                                                           prep, prep_length, 0, 0u);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_truetype_hint_state_close(&cache->base);
        if (status == FONT_ENGINE_OUT_OF_MEMORY) {
            fe_sfnt_truetype_hint_cache_reset(slot);
            return status;
        }
        cache->cacheable = 0;
        cache->unavailable_status = status;
        return FONT_ENGINE_OK;
    }
    cache->cacheable = 1;
    return FONT_ENGINE_OK;
}

static int hint_cache_twilight_changed(const TrueTypeHintCache *cache)
{
    size_t count = cache->work.twilight.count;
    return count != 0u && (memcmp(cache->base.twilight.points, cache->work.twilight.points,
                                  count * sizeof(*cache->work.twilight.points)) != 0 ||
                           memcmp(cache->base.original_twilight, cache->work.original_twilight,
                                  count * 2u * sizeof(*cache->work.original_twilight)) != 0 ||
                           memcmp(cache->base.twilight_touched, cache->work.twilight_touched,
                                  (count + 4u) * 2u * sizeof(*cache->work.twilight_touched)) != 0);
}

static void hint_cache_preserve_twilight(TrueTypeHintCache *cache)
{
    size_t count = cache->work.twilight.count;
    if (count == 0u)
        return;
    /* Twilight contour data outlives a glyph, until PREP runs again.
       Graphics state and optional glyph-written CVT/storage do not move. */
    memcpy(cache->base.twilight.points, cache->work.twilight.points,
           count * sizeof(*cache->work.twilight.points));
    memcpy(cache->base.original_twilight, cache->work.original_twilight,
           count * 2u * sizeof(*cache->work.original_twilight));
    memcpy(cache->base.twilight_touched, cache->work.twilight_touched,
           (count + 4u) * 2u * sizeof(*cache->work.twilight_touched));
}

FontEngineStatus fe_sfnt_truetype_hint_cached_simple_glyph(
    SfntTrueTypeHintCacheSlot *slot, SfntOutlinePointList *points, const unsigned char *fpgm,
    uint32_t fpgm_length, const unsigned char *prep, uint32_t prep_length, const unsigned char *cvt,
    uint32_t cvt_length, uint16_t storage_count, uint32_t twilight_point_count, uint16_t stack_capacity,
    const unsigned char *cvar, uint32_t cvar_length, const unsigned char *program, uint32_t program_length,
    const uint16_t *contour_ends, uint32_t contour_count, const double *variation_coordinates,
    uint16_t variation_axis_count)
{
    TrueTypeHintCache *cache;
    FontEngineStatus status;
    size_t point_count, touched_count;
    if (slot == 0 || points == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    cache = (TrueTypeHintCache *)slot->implementation;
    if (!hint_cache_key_matches(cache, points, fpgm, fpgm_length, prep, prep_length, cvt, cvt_length, cvar,
                                cvar_length, storage_count, twilight_point_count, stack_capacity,
                                variation_coordinates, variation_axis_count)) {
        status = hint_cache_build(slot, points, fpgm, fpgm_length, prep, prep_length, cvt, cvt_length,
                                  storage_count, cvar, cvar_length, twilight_point_count, stack_capacity,
                                  variation_coordinates, variation_axis_count);
        if (status != FONT_ENGINE_OK)
            return status;
        cache = (TrueTypeHintCache *)slot->implementation;
    }
    if (!cache->cacheable)
        return cache->unavailable_status;
    status = fe_sfnt_truetype_hint_state_clone(&cache->base, &cache->work);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_truetype_hint_state_close(&cache->work);
        cache->work_initialized = 0;
        return status;
    }
    cache->work_initialized = 1;
    cache->work.contour_ends = contour_ends;
    cache->work.contour_count = contour_count;
    point_count = ((size_t)points->count + 4u) * 2u;
    if (point_count > ((size_t)-1) / sizeof(double))
        status = FONT_ENGINE_OUT_OF_MEMORY;
    else if (cache->work.original_points_capacity < point_count) {
        double *resized = (double *)realloc(cache->work.original_points, point_count * sizeof(double));
        if (resized == 0)
            status = FONT_ENGINE_OUT_OF_MEMORY;
        else {
            cache->work.original_points = resized;
            cache->work.original_points_capacity = point_count;
        }
    }
    if (status == FONT_ENGINE_OK)
        status = fe_sfnt_truetype_hint_snapshot_points_into(points, cache->work.original_points);
    touched_count = ((size_t)points->count + 4u) * 2u;
    if (status == FONT_ENGINE_OK && cache->work.touched_capacity < touched_count) {
        unsigned char *resized = (unsigned char *)realloc(cache->work.touched, touched_count);
        if (resized == 0)
            status = FONT_ENGINE_OUT_OF_MEMORY;
        else {
            cache->work.touched = resized;
            cache->work.touched_capacity = touched_count;
        }
    }
    if (status == FONT_ENGINE_OK && touched_count != 0u)
        memset(cache->work.touched, 0, touched_count);
    if (status == FONT_ENGINE_OK) {
        status = fe_sfnt_truetype_hint_state_run_glyph(&cache->work, points, program, program_length);
        if (status == FONT_ENGINE_OK && hint_cache_twilight_changed(cache)) {
            /* Save before the first provisional write, only when it changes bytes. */
            if (slot->constructing)
                status = hint_cache_save_twilight(cache);
            if (status == FONT_ENGINE_OK)
                hint_cache_preserve_twilight(cache);
        }
    }
    if (status == FONT_ENGINE_OUT_OF_MEMORY) {
        fe_sfnt_truetype_hint_state_close(&cache->work);
        cache->work_initialized = 0;
    }
    return status;
}
