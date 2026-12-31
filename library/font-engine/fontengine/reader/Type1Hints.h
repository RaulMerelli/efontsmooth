#ifndef FE_TYPE1_HINTS_H
#define FE_TYPE1_HINTS_H

#include "fontengine/reader/CffOutlineInternal.h"
#include "fontengine/reader/Type1Container.h"

typedef struct Type1HintEvent {
    uint32_t command_index;
    unsigned char reset;
    CffStemHint stem;
} Type1HintEvent;

typedef struct Type1CounterGroup {
    uint32_t first, count;
} Type1CounterGroup;

typedef struct Type1Counters {
    CffStemHint stems[CFF_HINT_LIMIT];
    Type1CounterGroup groups[CFF_HINT_LIMIT];
    uint32_t stem_count, group_count;
} Type1Counters;

typedef struct Type1Flex {
    uint32_t command_index;
    double x, y, depth;
} Type1Flex;

struct Type1Glyph;
struct FontEngineType1View;
int fe_type1_hint_event(struct Type1Glyph *glyph, uint32_t command_index, int reset,
                         int vertical, double start, double width);
int fe_type1_flex_event(struct Type1Glyph *glyph, double x, double y, double depth);
int fe_type1_copy_flex(struct Type1Glyph *target, const struct Type1Glyph *source,
                        uint32_t start, double dx, double dy);
void fe_type1_transform_flex(struct Type1Glyph *glyph, const double matrix[6], double scale);
int fe_type1_read_counters(struct Type1Glyph *glyph, const double *values, uint32_t count);
int fe_type1_stem3_counters(struct Type1Glyph *glyph, int vertical, const double values[6]);
void fe_type1_counter_masks(const Type1Counters *counters, CffVm *vm);
void fe_type1_transform_counters(Type1Counters *counters, double xscale, double yscale,
                                  double xoffset, double yoffset);
int fe_type1_copy_counters(struct Type1Glyph *target, const struct Type1Glyph *source,
                            double dx, double dy);
FontEngineStatus fe_type1_hinted_outline(const struct FontEngineType1View *view, uint32_t index,
    double ppem, uint32_t flags, FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count);
int fe_type1_read_hints(const Type1Program *program, struct FontEngineType1View *view);
void fe_type1_transform_hints(struct FontEngineType1View *view, const double matrix[6]);

#endif
