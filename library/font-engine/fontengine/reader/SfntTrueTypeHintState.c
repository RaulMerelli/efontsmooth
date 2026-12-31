#include "fontengine/reader/SfntTrueTypeHintState.h"
#include "fontengine/reader/SfntCvar.h"

#include "fontengine/reader/SfntTrueTypeHintMath.h"
#include "fontengine/reader/SfntTrueTypeHint.h"
#include "fontengine/reader/SfntTrueTypeHintDevice.h"
#include "fontengine/reader/SfntTrueTypeHintDelta.h"
#include "fontengine/reader/SfntTrueTypeHintGraphics.h"
#include "fontengine/reader/SfntTrueTypeHintGlyph.h"
#include "fontengine/reader/SfntTrueTypeHintInfo.h"
#include "fontengine/reader/SfntTrueTypeHintPoint.h"
#include "fontengine/reader/SfntTrueTypeHintPointOps.h"
#include "fontengine/reader/SfntTrueTypeHintProgram.h"
#include "fontengine/reader/SfntTrueTypeHintRound.h"
#include "fontengine/reader/SfntTrueTypeHintStack.h"
#include "fontengine/reader/SfntTrueTypeHintVariation.h"
#include "fontengine/reader/SfntTrueTypeHintZone.h"

#include <stdlib.h>
#include <string.h>

static void hint_state_capture_graphics(TrueTypeHintState *state)
{
    TrueTypeHintGraphicsState *graphics = &state->default_graphics;
    graphics->vectors = state->vectors;
    graphics->zp0 = state->zp0;
    graphics->zp1 = state->zp1;
    graphics->zp2 = state->zp2;
    graphics->axis = state->axis;
    graphics->round_mode = state->round_mode;
    graphics->round_period = state->round_period;
    graphics->round_phase = state->round_phase;
    graphics->round_threshold = state->round_threshold;
    graphics->custom_round = state->custom_round;
    graphics->auto_flip = state->auto_flip;
    graphics->minimum_distance = state->minimum_distance;
    graphics->single_width_value = state->single_width_value;
    graphics->single_width_cut_in = state->single_width_cut_in;
    graphics->control_value_cut_in = state->control_value_cut_in;
    graphics->delta_base = state->delta_base;
    graphics->delta_shift = state->delta_shift;
    graphics->rp0 = state->rp0;
    graphics->rp1 = state->rp1;
    graphics->rp2 = state->rp2;
    graphics->scan_control = state->scan_control;
    graphics->scan_type = state->scan_type;
    graphics->loop = state->loop;
}

static void hint_state_restore_graphics(TrueTypeHintState *state)
{
    const TrueTypeHintGraphicsState *graphics = &state->default_graphics;
    state->vectors = graphics->vectors;
    state->zp0 = graphics->zp0;
    state->zp1 = graphics->zp1;
    state->zp2 = graphics->zp2;
    state->axis = graphics->axis;
    state->round_mode = graphics->round_mode;
    state->round_period = graphics->round_period;
    state->round_phase = graphics->round_phase;
    state->round_threshold = graphics->round_threshold;
    state->custom_round = graphics->custom_round;
    state->auto_flip = graphics->auto_flip;
    state->minimum_distance = graphics->minimum_distance;
    state->single_width_value = graphics->single_width_value;
    state->single_width_cut_in = graphics->single_width_cut_in;
    state->control_value_cut_in = graphics->control_value_cut_in;
    state->delta_base = graphics->delta_base;
    state->delta_shift = graphics->delta_shift;
    state->rp0 = graphics->rp0;
    state->rp1 = graphics->rp1;
    state->rp2 = graphics->rp2;
    state->scan_control = graphics->scan_control;
    state->scan_type = graphics->scan_type;
    state->loop = graphics->loop;
}

void fe_sfnt_truetype_hint_state_close(TrueTypeHintState *state)
{
    if (state == 0)
        return;
    free(state->twilight.points);
    free(state->twilight.contour_ends);
    free(state->cvt);
    free(state->storage);
    free(state->stack);
    free(state->original_points);
    free(state->original_twilight);
    free(state->touched);
    free(state->twilight_touched);
    memset(state, 0, sizeof(*state));
}

FontEngineStatus
fe_sfnt_truetype_hint_state_init(TrueTypeHintState *state, SfntOutlinePointList *points,
                                  const unsigned char *cvt, uint32_t cvt_length, uint16_t storage_count,
                                  uint32_t twilight_point_count, uint16_t stack_capacity,
                                  const unsigned char *cvar, uint32_t cvar_length,
                                  const double *variation_coordinates, uint16_t variation_axis_count)
{
    uint32_t index;
    double *deltas = 0;
    FontEngineStatus cvar_status;
    if (state == 0 || points == 0 || (cvt == 0 && cvt_length != 0u) || (cvt_length & 1u) != 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(state, 0, sizeof(*state));
    state->ppem = points->ppem;
    state->point_size = points->point_size;
    state->units_per_em = points->units_per_em;
    state->hint_render_flags = points->hint_render_flags;
    state->twilight_point_count = twilight_point_count;
    state->variation_axis_count = variation_axis_count;
    state->variation_coordinates = variation_coordinates;
    state->cvt_count = cvt_length / 2u;
    state->storage_count = storage_count;
    state->stack_capacity = stack_capacity != 0u ? stack_capacity : FE_TT_HINT_STACK_DEFAULT;
    state->zp0 = state->zp1 = state->zp2 = 1;
    state->round_mode = FE_TT_ROUND_GRID;
    state->round_period = 64.0;
    state->round_phase = 0.0;
    state->round_threshold = 32.0;
    state->minimum_distance = 64;
    state->control_value_cut_in = 68;
    state->delta_base = 9;
    state->delta_shift = 3;
    state->auto_flip = 1;
    state->loop = 1u;
    state->instruction_budget = FE_TT_HINT_INSTRUCTION_LIMIT;
    fe_sfnt_truetype_hint_vectors_init(&state->vectors);
    hint_state_capture_graphics(state);
    state->stack = (int32_t *)calloc(state->stack_capacity, sizeof(*state->stack));
    if (state->stack == 0)
        goto oom;
    if (state->cvt_count != 0u) {
        state->cvt = (int32_t *)calloc(state->cvt_count, sizeof(*state->cvt));
        if (state->cvt == 0)
            goto oom;
        if (cvar != 0 && variation_axis_count != 0u) {
            deltas = (double *)calloc(state->cvt_count, sizeof(double));
            if (deltas == 0)
                goto oom;
            cvar_status = fe_sfnt_cvar_deltas(cvar, cvar_length, variation_coordinates,
                                               variation_axis_count, state->cvt_count, deltas);
            if (cvar_status != FONT_ENGINE_OK) {
                free(deltas);
                if (cvar_status == FONT_ENGINE_OUT_OF_MEMORY)
                    goto oom;
                goto invalid;
            }
        }
        for (index = 0u; index < state->cvt_count; ++index) {
            double design = fe_sfnt_truetype_hint_read_i16(cvt + index * 2u) +
                            (deltas != 0 ? deltas[index] : 0.0);
            if (!fe_sfnt_truetype_hint_scale_design_units(design, state->ppem, state->units_per_em,
                                                           &state->cvt[index])) {
                free(deltas);
                goto invalid;
            }
        }
        free(deltas);
    }
    if (storage_count != 0u) {
        state->storage = (int32_t *)calloc(storage_count, sizeof(*state->storage));
        if (state->storage == 0)
            goto oom;
    }
    if (twilight_point_count != 0u) {
        FontEngineStatus status = fe_sfnt_truetype_hint_zone_prepare(
            &state->twilight, twilight_point_count, state->ppem, state->point_size, state->units_per_em,
            &state->original_twilight, &state->twilight_touched);
        if (status == FONT_ENGINE_OUT_OF_MEMORY)
            goto oom;
        if (status != FONT_ENGINE_OK)
            goto invalid;
    }
    return FONT_ENGINE_OK;
oom:
    fe_sfnt_truetype_hint_state_close(state);
    return FONT_ENGINE_OUT_OF_MEMORY;
invalid:
    fe_sfnt_truetype_hint_state_close(state);
    return FONT_ENGINE_INVALID_FONT;
}

static int hint_state_clone_array(void **target, const void *source, size_t count, size_t previous_count,
                                  size_t width, int copy_contents)
{
    void *resized;
    if (count == 0u) {
        free(*target);
        *target = 0;
        return 1;
    }
    if (count > ((size_t)-1) / width || (copy_contents && source == 0))
        return 0;
    if (*target == 0 || count != previous_count) {
        resized = realloc(*target, count * width);
        if (resized == 0)
            return 0;
        *target = resized;
    }
    if (copy_contents)
        memcpy(*target, source, count * width);
    return 1;
}

FontEngineStatus fe_sfnt_truetype_hint_state_clone(const TrueTypeHintState *source,
                                                       TrueTypeHintState *target)
{
    size_t functions_offset = offsetof(TrueTypeHintState, functions);
    size_t suffix_offset = offsetof(TrueTypeHintState, cvt);
    size_t point_count, old_twilight_count, old_cvt_count, old_storage_count, old_stack_count;
    SfntOutlinePoint *twilight_points;
    int32_t *cvt, *storage, *stack;
    double *original_points, *original_twilight;
    unsigned char *touched, *twilight_touched;
    size_t original_points_capacity, touched_capacity;
    if (source == 0 || target == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    twilight_points = target->twilight.points;
    cvt = target->cvt;
    storage = target->storage;
    stack = target->stack;
    original_points = target->original_points;
    original_twilight = target->original_twilight;
    touched = target->touched;
    twilight_touched = target->twilight_touched;
    original_points_capacity = target->original_points_capacity;
    touched_capacity = target->touched_capacity;
    old_twilight_count = target->twilight_point_count;
    old_cvt_count = target->cvt_count;
    old_storage_count = target->storage_count;
    old_stack_count = target->stack_capacity;
    memcpy(target, source, functions_offset);
    /* Glyph programs cannot define functions. The prepared definitions stay
       alive for the lifetime of the work state. */
    target->shared_functions = source->shared_functions != 0 ? source->shared_functions : source->functions;
    memcpy((unsigned char *)target + suffix_offset, (const unsigned char *)source + suffix_offset,
           sizeof(*target) - suffix_offset);
    target->twilight.points = twilight_points;
    target->twilight.contour_ends = 0;
    target->cvt = cvt;
    target->storage = storage;
    target->stack = stack;
    target->original_points = original_points;
    target->original_twilight = original_twilight;
    target->touched = touched;
    target->twilight_touched = twilight_touched;
    target->original_points_capacity = original_points_capacity;
    target->touched_capacity = touched_capacity;
    point_count = (size_t)source->twilight_point_count;
    if (!hint_state_clone_array((void **)&target->twilight.points, source->twilight.points,
                                source->twilight.count, old_twilight_count, sizeof(*source->twilight.points), 1) ||
        !hint_state_clone_array((void **)&target->cvt, source->cvt, source->cvt_count, old_cvt_count,
                                sizeof(*source->cvt), 1) ||
        !hint_state_clone_array((void **)&target->storage, source->storage, source->storage_count,
                                old_storage_count, sizeof(*source->storage), 1) ||
        !hint_state_clone_array((void **)&target->stack, 0, source->stack_capacity, old_stack_count,
                                sizeof(*source->stack), 0) ||
        !hint_state_clone_array((void **)&target->original_twilight, source->original_twilight,
                                point_count * 2u, old_twilight_count * 2u, sizeof(double), 1) ||
        !hint_state_clone_array((void **)&target->twilight_touched, source->twilight_touched,
                                source->twilight_touched != 0 ? (point_count + 4u) * 2u : 0u,
                                old_twilight_count != 0u ? (old_twilight_count + 4u) * 2u : 0u,
                                sizeof(unsigned char), 1)) {
        fe_sfnt_truetype_hint_state_close(target);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    target->stack_count = 0u;
    target->original_points = original_points;
    target->touched = touched;
    target->original_points_capacity = original_points_capacity;
    target->touched_capacity = touched_capacity;
    target->twilight.capacity = source->twilight.capacity;
    target->twilight.ppem = source->twilight.ppem;
    target->twilight.point_size = source->twilight.point_size;
    target->twilight.units_per_em = source->twilight.units_per_em;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_truetype_hint_state_run_programs(TrueTypeHintState *state,
                                                              SfntOutlinePointList *points,
                                                              const unsigned char *fpgm, uint32_t fpgm_length,
                                                              const unsigned char *prep, uint32_t prep_length,
                                                              const unsigned char *program,
                                                              uint32_t program_length)
{
    FontEngineStatus status;
    if (fpgm_length != 0u) {
        state->program_stage = 1u;
        state->instruction_budget = FE_TT_HINT_INSTRUCTION_LIMIT;
        status = fe_sfnt_truetype_hint_execute(state, points, fpgm, fpgm_length, 0u, 0, 3);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    /* The CVT program starts with the default graphics state, even after fpgm. */
    hint_state_restore_graphics(state);
    state->stack_count = 0u;
    if (prep_length != 0u) {
        state->program_stage = 2u;
        state->instruction_budget = FE_TT_HINT_INSTRUCTION_LIMIT;
        status = fe_sfnt_truetype_hint_execute(state, points, prep, prep_length, 0u, 0, 3);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    state->ignore_prep_parameters = (unsigned char)((state->instruction_control & 2u) != 0u);
    state->program_stage = 3u;
    if (program_length != 0u && (state->instruction_control & 1u) == 0u) {
        if (state->ignore_prep_parameters)
            hint_state_restore_graphics(state);
        state->instruction_budget = FE_TT_HINT_INSTRUCTION_LIMIT;
        state->stack_count = 0u;
        status = fe_sfnt_truetype_hint_execute(state, points, program, program_length, 0u, 0, 0);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_truetype_hint_state_run_glyph(TrueTypeHintState *state,
                                                           SfntOutlinePointList *points,
                                                           const unsigned char *program,
                                                           uint32_t program_length)
{
    FontEngineStatus status;
    if (!fe_sfnt_truetype_hint_round_phantoms(points))
        return FONT_ENGINE_INVALID_FONT;
    if (state->ignore_prep_parameters)
        hint_state_restore_graphics(state);
    /* Only the CVT parameters and scan settings carry over from prep.  The
       remaining graphics state is initialized for each glyph. */
    state->zp0 = state->zp1 = state->zp2 = 1;
    state->rp0 = state->rp1 = state->rp2 = 0;
    state->axis = 0;
    state->loop = 1u;
    state->round_mode = FE_TT_ROUND_GRID;
    state->round_period = 64.0;
    state->round_phase = 0.0;
    state->round_threshold = 32.0;
    state->custom_round = 0;
    fe_sfnt_truetype_hint_vectors_init(&state->vectors);
    points->hint_native_cleartype = (unsigned char)((state->instruction_control & 4u) != 0u);
    points->hint_iup_mask = 0u;
    points->hint_compatibility = (unsigned char)(
        (points->hint_render_flags & (FONT_ENGINE_RENDER_CLEARTYPE |
                                      FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) != 0u &&
        !points->hint_native_cleartype);
    state->twilight.hint_render_flags = points->hint_render_flags;
    state->twilight.hint_native_cleartype = points->hint_native_cleartype;
    state->twilight.hint_compatibility = points->hint_compatibility;
    state->twilight.hint_iup_mask = 0u;
    state->program_stage = 3u;
    if (program_length == 0u || (state->instruction_control & 1u) != 0u)
        status = FONT_ENGINE_OK;
    else {
        state->instruction_budget = FE_TT_HINT_INSTRUCTION_LIMIT;
        state->stack_count = 0u;
        status = fe_sfnt_truetype_hint_execute(state, points, program, program_length, 0u, 0, 0);
    }
    if (status == FONT_ENGINE_OK) {
        points->scan_control = state->scan_control;
        points->scan_type = state->scan_type;
    }
    return status;
}

FontEngineStatus fe_sfnt_truetype_hint_simple_glyph(
    SfntOutlinePointList *points, const unsigned char *fpgm, uint32_t fpgm_length,
    const unsigned char *prep, uint32_t prep_length, const unsigned char *cvt, uint32_t cvt_length,
    uint16_t storage_count, uint32_t twilight_point_count, uint16_t stack_capacity,
    const unsigned char *cvar, uint32_t cvar_length,
    const unsigned char *program, uint32_t program_length, const uint16_t *contour_ends,
    uint32_t contour_count, const double *variation_coordinates, uint16_t variation_axis_count)
{
    TrueTypeHintState state;
    FontEngineStatus status;
    size_t touched_count;
    if (points == 0 || (fpgm == 0 && fpgm_length != 0u) || (prep == 0 && prep_length != 0u) ||
        (cvt == 0 && cvt_length != 0u) || (program == 0 && program_length != 0u) ||
        (contour_ends == 0 && contour_count != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&state, 0, sizeof(state));
    status = fe_sfnt_truetype_hint_state_init(&state, points, cvt, cvt_length, storage_count,
                                               twilight_point_count, stack_capacity, cvar, cvar_length, variation_coordinates,
                                               variation_axis_count);
    if (status != FONT_ENGINE_OK)
        return status;
    state.contour_ends = contour_ends;
    state.contour_count = contour_count;
    status = fe_sfnt_truetype_hint_snapshot_points(points, &state.original_points);
    touched_count = ((size_t)points->count + 4u) * 2u;
    if (status == FONT_ENGINE_OK && touched_count != 0u) {
        state.touched = (unsigned char *)calloc(touched_count, sizeof(*state.touched));
        if (state.touched == 0)
            status = FONT_ENGINE_OUT_OF_MEMORY;
    }
    if (status == FONT_ENGINE_OK)
        status = fe_sfnt_truetype_hint_state_run_programs(&state, points, fpgm, fpgm_length, prep,
                                                           prep_length, 0, 0u);
    if (status == FONT_ENGINE_OK)
        status = fe_sfnt_truetype_hint_state_run_glyph(&state, points, program, program_length);
    fe_sfnt_truetype_hint_state_close(&state);
    return status;
}
