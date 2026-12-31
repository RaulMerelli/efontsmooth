#ifndef FE_SFNT_TRUETYPE_HINT_STATE_H
#define FE_SFNT_TRUETYPE_HINT_STATE_H

#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeHintVectors.h"

#include <stddef.h>

#define FE_TT_HINT_STACK_DEFAULT 1024u
#define FE_TT_ROUND_GRID 0
#define FE_TT_ROUND_HALF_GRID 1
#define FE_TT_ROUND_DOUBLE_GRID 2
#define FE_TT_ROUND_DOWN_GRID 3
#define FE_TT_ROUND_UP_GRID 4
#define FE_TT_ROUND_OFF 5
#define FE_TT_HINT_FUNCTION_LIMIT 1024u
#define FE_TT_HINT_CALL_DEPTH_LIMIT 32u
#define FE_TT_HINT_INSTRUCTION_LIMIT 1000000u

typedef struct TrueTypeHintFunction {
    int32_t id;
    const unsigned char *program;
    uint32_t length;
} TrueTypeHintFunction;

typedef struct TrueTypeHintGraphicsState {
    SfntTrueTypeHintVectors vectors;
    int zp0, zp1, zp2, axis, round_mode;
    double round_period, round_phase, round_threshold;
    int custom_round, auto_flip;
    int32_t minimum_distance, single_width_value, single_width_cut_in;
    int32_t control_value_cut_in, delta_base, delta_shift, rp0, rp1, rp2;
    uint16_t scan_control, scan_type;
    uint32_t loop;
} TrueTypeHintGraphicsState;

typedef struct TrueTypeHintState {
    double ppem, point_size, units_per_em;
    uint32_t hint_render_flags;
    uint32_t twilight_point_count;
    uint16_t variation_axis_count;
    uint16_t instruction_control;
    uint16_t scan_control, scan_type;
    unsigned char program_stage, ignore_prep_parameters;
    const double *variation_coordinates;
    SfntTrueTypeHintVectors vectors;
    TrueTypeHintGraphicsState default_graphics;
    SfntOutlinePointList twilight;
    int zp0, zp1, zp2, axis, round_mode;
    double round_period, round_phase, round_threshold;
    int custom_round, auto_flip;
    int32_t minimum_distance, single_width_value, single_width_cut_in;
    int32_t control_value_cut_in, delta_base, delta_shift, rp0, rp1, rp2;
    uint32_t loop, stack_count, function_count, instruction_budget;
    int32_t *stack;
    uint32_t stack_capacity;
    const TrueTypeHintFunction *shared_functions;
    TrueTypeHintFunction functions[FE_TT_HINT_FUNCTION_LIMIT];
    int32_t *cvt, *storage;
    uint32_t cvt_count, storage_count, contour_count;
    double *original_points, *original_twilight;
    unsigned char *touched, *twilight_touched;
    size_t original_points_capacity, touched_capacity;
    const uint16_t *contour_ends;
} TrueTypeHintState;

FontEngineStatus fe_sfnt_truetype_hint_execute(TrueTypeHintState *state,
                                                    SfntOutlinePointList *points,
                                                    const unsigned char *program,
                                                    uint32_t program_length, uint32_t call_depth,
                                                    int is_function, int allow_definitions);
void fe_sfnt_truetype_hint_state_close(TrueTypeHintState *state);
FontEngineStatus fe_sfnt_truetype_hint_state_init(
    TrueTypeHintState *state, SfntOutlinePointList *points, const unsigned char *cvt,
    uint32_t cvt_length, uint16_t storage_count, uint32_t twilight_point_count, uint16_t stack_capacity,
    const unsigned char *cvar, uint32_t cvar_length,
    const double *variation_coordinates, uint16_t variation_axis_count);
FontEngineStatus fe_sfnt_truetype_hint_state_clone(
    const TrueTypeHintState *source, TrueTypeHintState *target);
FontEngineStatus fe_sfnt_truetype_hint_state_run_programs(
    TrueTypeHintState *state, SfntOutlinePointList *points,
    const unsigned char *fpgm, uint32_t fpgm_length, const unsigned char *prep,
    uint32_t prep_length, const unsigned char *program, uint32_t program_length);
FontEngineStatus fe_sfnt_truetype_hint_state_run_glyph(
    TrueTypeHintState *state, SfntOutlinePointList *points,
    const unsigned char *program, uint32_t program_length);

#endif
