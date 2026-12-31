#ifndef FE_TYPE3_FONT_INTERNAL_H
#define FE_TYPE3_FONT_INTERNAL_H

enum {
    FE_PS_CONTROL_NONE = 0,
    FE_PS_CONTROL_EXIT = 1,
    FE_PS_CONTROL_STOP = 2
};

#include "fontengine/abi/FontEngineReaderAbi.h"

#define FE_PS_ARRAY_CAPACITY 64u
#define FE_PS_COLOR_COMPONENTS 250u

typedef struct Type3TextRun {
    unsigned char *family;
    uint32_t family_length;
    unsigned char *text;
    uint32_t text_length;
    double font_size;
    double scale_x;
    double scale_y;
    double offset_x;
    double offset_y;
} Type3TextRun;

typedef struct Type3Glyph {
    unsigned char name[256];
    uint32_t name_length;
    uint32_t codepoint;
    double advance;
    double advance_y;
    double secondary_advance_x, secondary_advance_y;
    double secondary_origin_x, secondary_origin_y;
    FontEngineVectorCommand *commands;
    uint32_t command_count;
    uint32_t command_capacity;
    Type3TextRun *text_runs;
    uint32_t text_run_count;
    uint32_t text_run_capacity;
    int has_color;
} Type3Glyph;

typedef enum PsValueKind {
    FE_PS_NUMBER,
    FE_PS_NAME,
    FE_PS_STRING,
    FE_PS_PROCEDURE,
    FE_PS_DICTIONARY,
    FE_PS_BOOLEAN,
    FE_PS_ARRAY,
    FE_PS_FONT,
    FE_PS_MARK,
    FE_PS_NULL,
    FE_PS_OPERATOR,
    FE_PS_SAVE
} PsValueKind;

typedef struct PsValue {
    PsValueKind kind;
    double number;
    unsigned char bytes[256];
    uint32_t length;
    const unsigned char *procedure;
    uint32_t procedure_length;
    int executable;
    int real;
    double numbers[FE_PS_ARRAY_CAPACITY];
    uint32_t number_count;
    uint32_t array_ref;
    uint32_t array_offset;
    uint32_t string_ref;
    uint32_t string_offset;
    uint32_t vm_generation;
    unsigned int access;
} PsValue;

typedef struct PsString {
    unsigned char *bytes;
    uint32_t length;
} PsString;

typedef struct PsBoundProcedure {
    const unsigned char *bytes;
    uint32_t length, array_ref, count;
} PsBoundProcedure;

typedef struct PsArray {
    double *numbers;
    PsValue *objects;
    double empty;
    uint32_t length;
    uint32_t nonnumeric_count;
} PsArray;

typedef struct PsDictionaryEntry {
    PsValue key;
    PsValue value;
} PsDictionaryEntry;

typedef struct PsDictionary {
    PsDictionaryEntry *entries;
    uint32_t count;
    uint32_t capacity;
    unsigned int access;
} PsDictionary;

typedef struct PsProcedure {
    unsigned char name[128];
    uint32_t name_length;
    const unsigned char *bytes;
    uint32_t length;
    uint32_t definition_offset;
    int charproc;
} PsProcedure;

typedef struct PsClip {
    const struct PsClip *previous;
    struct PsClip *allocated_next;
    FontEngineVectorCommand *commands;
    uint32_t count;
    uint32_t depth;
    uint32_t opcode;
} PsClip;

typedef struct PsGraphicsState {
    const PsClip *clip;
    double scale_x;
    double scale_y;
    double skew_x;
    double skew_y;
    double offset_x;
    double offset_y;
    double line_width;
    double flatness;
    double color[3];
    double color_components[4];
    PsValue black_generation, undercolor_removal;
    uint32_t color_space; /* 0: gray, 1: RGB, 2: CMYK, 3: indexed, 4: tint, 5: CIE */
    uint32_t indexed_base, indexed_high;
    PsValue indexed_space;
    double color_index;
    PsValue tint_space;
    uint32_t tint_count, tint_base;
    double tints[FE_PS_COLOR_COMPONENTS];
    PsValue cie_space;
    uint32_t cie_count;
    int cie_table;
    double cie_components[4], cie_range[8];
    int no_paint, special_colorant;
    int explicit_color;
    double miter_limit;
    uint32_t line_cap;
    uint32_t line_join;
    double dash[FE_PS_ARRAY_CAPACITY];
    uint32_t dash_count;
    double dash_offset;
    double font_size;
    double font_matrix[6];
    unsigned char font_name[128];
    uint32_t font_name_length;
} PsGraphicsState;

typedef struct PsVariable {
    unsigned char name[128];
    uint32_t name_length;
    uint32_t definition_offset;
    PsValue value;
    int in_centers;
} PsVariable;

typedef struct PsSavedPath {
    FontEngineVectorCommand *commands;
    uint32_t count;
} PsSavedPath;

typedef struct PsVmSave PsVmSave;
typedef struct PsExecutionReference {
    uint32_t array_ref;
    uint32_t string_ref;
    uint32_t vm_generation;
} PsExecutionReference;

typedef struct PsExecution {
    const PsProcedure *procedures;
    uint32_t procedure_count;
    PsValue stack[256];
    uint32_t stack_count;
    PsGraphicsState graphics[32];
    PsSavedPath saved_paths[32];
    uint32_t graphics_count;
    FontEngineVectorCommand *current_path;
    uint32_t current_path_count;
    uint32_t current_path_capacity;
    Type3Glyph *glyph;
    PsGraphicsState state;
    double current_x;
    double current_y;
    double advance;
    double advance_y;
    double secondary_advance_x, secondary_advance_y;
    double secondary_origin_x, secondary_origin_y;
    uint32_t operations;
    /* PostScript nonlocal control transfer, scoped to loops and stopped. */
    int control;
    uint32_t loop_depth, stop_depth, loop_barrier;
    uint32_t glyph_depth;
    int color_transform_active;
    int width_set;
    const FontEngineType3View *font_view;
    uint32_t dictionary_stack[32];
    unsigned int virtual_dictionary_access[3];
    uint32_t dictionary_depth;
    PsDictionary *dictionaries;
    uint32_t dictionary_count;
    uint32_t dictionary_capacity;
    uint32_t dictionary_entry_count;
    PsArray *arrays;
    uint32_t array_count;
    uint32_t array_capacity;
    uint32_t array_elements;
    uint32_t array_object_elements;
    PsString *strings;
    uint32_t string_count;
    uint32_t string_capacity;
    uint32_t string_bytes;
    PsBoundProcedure *bound_procedures;
    uint32_t bound_count, bound_capacity;
    PsVmSave *vm_saves;
    uint32_t vm_save_count, vm_save_serial;
    size_t vm_save_bytes;
    size_t vm_copy_work;
    PsExecutionReference execution_refs[64];
    uint32_t execution_ref_count;
    uint32_t source_string_ref;
    uint32_t source_generation;
    int source_is_procedure;
    uint32_t global_array_refs[512];
    uint32_t encoding_array_ref;
    PsClip *allocated_clips;
    uint32_t clip_count;
    uint32_t clip_commands;
} PsExecution;

typedef struct Type3Resources Type3Resources;

struct FontEngineType3View {
    Type3Resources *resources;
    int has_color;
    uint32_t glyph_count;
    uint32_t glyph_capacity;
    uint32_t name_length;
    unsigned char name[256];
    double units_per_em;
    double ascent;
    double descent;
    double default_advance;
    double default_advance_y;
    int has_default_advance;
    double matrix[6];
    double bbox[4];
    int has_bbox;
    PsVariable globals[512];
    uint32_t global_count;
    unsigned char encoding[256][256];
    Type3Glyph *glyphs;
};

int fe_type3_resource(const unsigned char **bytes, uint32_t *length);
int fe_type3_parse_font_body(const unsigned char *bytes, uint32_t length, FontEngineType3View *view);
const FontEngineType3View *fe_type3_find_resource(const PsExecution *state);
int fe_type3_resource_glyph(const FontEngineType3View *view, uint32_t code,
                             const Type3Glyph **out_glyph);
int fe_type3_show_resource_glyph(PsExecution *state, const FontEngineType3View *view,
                                  const Type3Glyph *glyph, double x, double y);
int fe_type3_append_paint(PsExecution *state, const FontEngineVectorCommand *command);
int fe_type3_resource_show(PsExecution *state, const FontEngineType3View *view, const PsValue *text,
                            const double *positions, uint32_t count, int mode, double ax, double ay,
                            int character, double cx, double cy);
int fe_type3_resource_width(PsExecution *state, const FontEngineType3View *view,
                             const PsValue *text, double *dx, double *dy);
void fe_type3_globals(const unsigned char *bytes, uint32_t length, FontEngineType3View *view);
int fe_type3_buildglyph_advance(const unsigned char *bytes, uint32_t length, double *out_advance,
                                 double *out_advance_y);
int fe_type3_build_glyph(const PsProcedure *procedures, uint32_t count, const unsigned char *name,
                          uint32_t length, PsExecution *state);
int fe_type3_build_char(const PsProcedure *procedures, uint32_t count, uint32_t code,
                         PsExecution *state);
int fe_type3_build_named_char(const PsProcedure *procedures, uint32_t count, const unsigned char *name,
                               uint32_t length, PsExecution *state);
int fe_type3_composite(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_attribute_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_builtin(const PsValue *name, PsValue *result);
int fe_type3_bind(PsExecution *state, PsValue *value);
int fe_type3_bound_procedure(PsExecution *state, PsValue *value);
int fe_type3_invoke_operator(const unsigned char *op, uint32_t length, PsExecution *state,
                              uint32_t depth);
int fe_type3_readable(const PsExecution *state, const PsValue *value);
int fe_type3_run_value(PsExecution *state, const PsValue *value, uint32_t depth);
int fe_type3_control_operator(const unsigned char *op, uint32_t length, PsExecution *state,
                               uint32_t depth);
int fe_type3_loop_leave(PsExecution *state);
int fe_type3_resolve(PsExecution *state, const PsValue *value, uint32_t depth);
int fe_type3_is_procedure(const PsValue *value);
int fe_type3_execute_operator(const unsigned char *op, uint32_t length, PsExecution *state,
                               uint32_t depth);
int fe_type3_writable(const PsExecution *state, const PsValue *value);
int fe_type3_lookup(PsExecution *state, const PsValue *dictionary, const PsValue *key,
                     PsValue *result);
int fe_type3_global(PsExecution *state, const PsValue *key, PsValue *result);
void fe_type3_standard_encoding(unsigned char encoding[256][256]);
int fe_type3_array_create(PsExecution *state, const double *numbers, uint32_t count, PsValue *result);
double *fe_type3_array_data(PsExecution *state, const PsValue *value);
int fe_type3_array_get(PsExecution *state, const PsValue *array, uint32_t index, PsValue *out);
int fe_type3_array_put(PsExecution *state, const PsValue *array, uint32_t index,
                        const PsValue *value);
int fe_type3_array_operator(const unsigned char *op, uint32_t length, PsExecution *state);
const unsigned char *fe_type3_string_data(const PsExecution *state, const PsValue *value);
int fe_type3_string_materialize(PsExecution *state, PsValue *value);
int fe_type3_string_create(PsExecution *state, const unsigned char *bytes, uint32_t length,
                            PsValue *value);
int fe_type3_decode_string(const unsigned char *bytes, uint32_t length, uint32_t *position,
                            unsigned char *output, uint32_t capacity, uint32_t *out_length);
int fe_type3_read_execution_value(const unsigned char *bytes, uint32_t length, uint32_t *position,
                                   PsExecution *state, PsValue *value);
int fe_type3_string_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_stack_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_dictionary_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_dictionary_put(PsExecution *state, const PsValue *dict, const PsValue *key,
                             const PsValue *value);
int fe_type3_dictionary_create(PsExecution *state, PsValue *result);
int fe_type3_dictionary_get(PsExecution *state, const PsValue *dict, const PsValue *key,
                             PsValue *result);
int fe_type3_dictionary_entry(PsExecution *state, const PsValue *dict, uint32_t index, PsValue *key,
                               PsValue *value, uint32_t *count);
int fe_type3_dictionary_local(PsExecution *state, const PsValue *key, PsValue *result);

int fe_type3_parse_font(const unsigned char *bytes, uint32_t byte_count, FontEngineType3View *view);
void fe_type3_release(FontEngineType3View *view);
FontEngineStatus font_engine_open_type3(const unsigned char *bytes, uint32_t byte_count,
                                               FontEngineType3View **out_view);
void font_engine_close_type3(FontEngineType3View *view);
FontEngineStatus font_engine_type3_info(const FontEngineType3View *view,
                                               FontEngineType3Info *out_info);
FontEngineStatus font_engine_type3_glyph(const FontEngineType3View *view, uint32_t index,
                                                FontEngineType3GlyphInfo *out_info);
FontEngineStatus font_engine_type3_command(const FontEngineType3View *view, uint32_t glyph_index,
                                                  uint32_t command_index,
                                                  FontEngineVectorCommand *out_command);
FontEngineStatus font_engine_type3_text_run(const FontEngineType3View *view, uint32_t glyph_index,
                                                   uint32_t run_index,
                                                   FontEngineType3TextRunInfo *out_info,
                                                   unsigned char *family, uint32_t family_capacity,
                                                   uint32_t *family_required, unsigned char *text,
                                                   uint32_t text_capacity, uint32_t *text_required);
int fe_type3_read_value(const unsigned char *bytes, uint32_t length, uint32_t *position, PsValue *value);
int fe_type3_read_procedure(const unsigned char *bytes, uint32_t length, uint32_t *position,
                             const unsigned char **out_bytes, uint32_t *out_length);
void fe_type3_skip_space(const unsigned char *bytes, uint32_t length, uint32_t *position);
int fe_type3_read_token(const unsigned char *bytes, uint32_t length, uint32_t *position,
                         unsigned char *out_token, uint32_t capacity, uint32_t *out_length);
int fe_type3_collect_procedures(const unsigned char *bytes, uint32_t length, PsProcedure **out_procedures,
                                 uint32_t *out_count);
int fe_type3_arc(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_tangent_arc(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_graphics_save(PsExecution *state);
int fe_type3_transform_point(const PsGraphicsState *state, double *x, double *y);
int fe_type3_transform(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_matrix_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_graphics_restore(PsExecution *state);
int fe_type3_vm_save(PsExecution *state);
int fe_type3_vm_restore(PsExecution *state);
int fe_type3_vm_grestore(PsExecution *state);
void fe_type3_vm_clear(PsExecution *state);
int fe_type3_execution_pin(PsExecution *state, const PsValue *value);
void fe_type3_execution_unpin(PsExecution *state);
uint32_t fe_type3_vm_generation(const PsExecution *state);
int fe_type3_execute_owned(const unsigned char *bytes, uint32_t length, PsExecution *state,
                            uint32_t depth, uint32_t string_ref, uint32_t generation, int procedure);
int fe_type3_execute_source(const unsigned char *bytes, uint32_t length, PsExecution *state,
                             uint32_t depth);
void fe_type3_execution_clear(PsExecution *state);
int fe_type3_pop_numbers(PsExecution *state, uint32_t count, double *numbers);
int fe_type3_stroke_state(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_color_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_indexed_color(PsExecution *state, const PsGraphicsState *space, double index,
                            double rgb[3], uint32_t depth);
int fe_type3_set_indexed_space(PsExecution *state, const PsValue *space);
int fe_type3_set_tint_space(PsExecution *state, const PsValue *space);
int fe_type3_set_cie_space(PsExecution *state, const PsValue *space);
int fe_type3_cie_color(PsExecution *state, const PsGraphicsState *space, const double *values,
                        double rgb[3], uint32_t depth);
int fe_type3_tint_color(PsExecution *state, const PsGraphicsState *space, const double *tints,
                         double rgb[3], double components[4], uint32_t depth);
int fe_type3_device_space(PsExecution *state, PsValue value);
int fe_type3_dash_path(PsExecution *state);
int fe_type3_clip_path(PsExecution *state, uint32_t opcode);
int fe_type3_append_mapped(PsExecution *state, FontEngineVectorCommand command);
int fe_type3_flush_path(PsExecution *state, uint32_t opcode);
int fe_type3_rect_paint(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_shading(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_shading_color(PsExecution *state, const PsValue *function, double t, uint32_t components,
                            double rgb[3]);
int fe_type3_radial_shading(PsExecution *state, const double coords[6], const double domain[2],
                             const double bounds[4], const int extend[2], const PsValue *function,
                             uint32_t components);
int fe_type3_image_mask(const unsigned char *op, uint32_t length, PsExecution *state, uint32_t depth);
int fe_type3_image(const unsigned char *op, uint32_t length, PsExecution *state, uint32_t depth);
int fe_type3_number_string(const PsExecution *state, const PsValue *value, double numbers[256],
                            uint32_t *count);
int fe_type3_text_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_arithmetic(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_compare(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_current_point(const PsExecution *state, double *x, double *y);
int fe_type3_path_query(const unsigned char *op, uint32_t length, PsExecution *state, uint32_t depth);
int fe_type3_flatten_operator(const unsigned char *op, uint32_t length, PsExecution *state);
int fe_type3_similarity(const double matrix[6]);
int fe_type3_affine_stroke(const FontEngineVectorCommand *path, uint32_t count, double width,
                            uint32_t cap, uint32_t join, double miter, const double matrix[6],
                            double magnification, FontEngineVectorCommand **out, uint32_t *out_count);
int fe_type3_apply_font_matrix(FontEngineType3View *view);
int fe_type3_execute(const unsigned char *bytes, uint32_t length, PsExecution *state, uint32_t depth);

int fe_type3_set_width(PsExecution *state, uint32_t count);
void fe_type3_show_encoding(const unsigned char *bytes, uint32_t length, FontEngineType3View *view);
int fe_type3_show(PsExecution *state, const PsValue *text);
int fe_type3_show_positioned(PsExecution *state, const PsValue *text, const double *displacements,
                              uint32_t count, int mode);
int fe_type3_show_spaced(PsExecution *state, const PsValue *text, double ax, double ay, int character,
                          double cx, double cy);
int fe_type3_stringwidth(PsExecution *state);

#endif
