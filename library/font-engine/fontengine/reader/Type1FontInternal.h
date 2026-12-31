#ifndef FE_TYPE1_FONT_INTERNAL_H
#define FE_TYPE1_FONT_INTERNAL_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/Type1Container.h"
#include "fontengine/reader/Type1Hints.h"

#define FE_TYPE1_MAX_MASTERS 16u
#define FE_TYPE1_MAX_AXES 4u

typedef struct Type1Blend {
    uint32_t count;
    double weights[FE_TYPE1_MAX_MASTERS];
} Type1Blend;

typedef struct Type1Glyph {
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t name_length;
    uint32_t codepoint;
    double advance;
    double advance_y;
    double sidebearing_x;
    double sidebearing_y;
    double seac_asb;
    double seac_adx;
    double seac_ady;
    uint32_t seac_base_code;
    uint32_t seac_accent_code;
    uint32_t seac_pending;
    uint32_t seac_resolved;
    uint32_t seac_resolving;
    FontEngineOutlineCommand *commands;
    uint32_t command_count;
    uint32_t command_capacity;
    Type1HintEvent *hint_events;
    uint32_t hint_count;
    uint32_t hint_capacity;
    uint32_t hints_supported;
    Type1Counters *counters;
    Type1Flex *flex;
    uint32_t flex_count, flex_capacity;
} Type1Glyph;

struct FontEngineType1View {
    Type1Blend blend;
    uint32_t glyph_count;
    uint32_t glyph_capacity;
    uint32_t paint_type;
    double units_per_em;
    double ascent;
    double descent;
    double stroke_width;
    double italic_angle;
    CffHintPrivate hints;
    int hints_supported;
    int hints_axis_aligned;
    int hints_axes_swapped, hints_x_sign, hints_y_sign;
    uint32_t name_length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t family_name_length;
    unsigned char family_name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t full_name_length;
    unsigned char full_name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t weight_name_length;
    unsigned char weight_name[FONT_ENGINE_READER_NAME_CAPACITY];
    Type1Glyph *glyphs;
};

int fe_type1_parse_program(const Type1Program *program, FontEngineType1View *view,
                            const FontEngineVariationAxis *axes, uint32_t axis_count);
int fe_type1_read_blend(const Type1Program *program, const FontEngineVariationAxis *axes,
                         uint32_t axis_count, Type1Blend *blend);
int fe_type1_blend_bbox(const Type1Program *program, const Type1Blend *blend, double *bbox, int *found);
int fe_type1_blend_results(const Type1Blend *blend, uint32_t subr, const double *arguments,
                            uint32_t count, double *results, uint32_t *result_count);
int fe_type1_parse_name_strings(const unsigned char *bytes, uint32_t length,
                                FontEngineType1View *view);
void fe_type1_destroy_glyphs(FontEngineType1View *view);
int fe_type1_append_command(Type1Glyph *glyph, FontEngineOutlineOpcode opcode,
                             double x1, double y1, double x2, double y2, double x3, double y3);
int fe_type1_interpret_charstring(const unsigned char *bytes, uint32_t byte_count,
                                   const unsigned char **subr_bytes, const uint32_t *subr_lengths,
                                   uint32_t subr_count, const Type1Blend *blend, Type1Glyph *glyph);
int fe_type1_resolve_seac(FontEngineType1View *view);

#endif
