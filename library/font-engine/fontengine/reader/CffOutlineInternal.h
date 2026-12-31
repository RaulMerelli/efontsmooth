#ifndef FE_CFF_OUTLINE_INTERNAL_H
#define FE_CFF_OUTLINE_INTERNAL_H

#include "fontengine/reader/CffOutline.h"

typedef struct CffIndex {
    const unsigned char *bytes;
    uint32_t length;
    uint32_t count;
    uint32_t offsets;
    uint32_t data;
    uint32_t off_size;
    uint32_t last_offset;
} CffIndex;

#define CFF2_VARIATION_DATA_LIMIT 4096u
#define CFF_HINT_LIMIT 96u

typedef struct CffStemHint {
    double low;
    double high;
    unsigned char vertical;
    unsigned char edge;
    unsigned char active;
} CffStemHint;

typedef struct CffHintAnchor {
    double design;
    double fitted;
} CffHintAnchor;

typedef struct CffHintPrivate {
    double zones[24];
    unsigned char zone_top[12];
    uint32_t zone_count;
    double family_zones[24];
    unsigned char family_top[12];
    uint32_t family_count;
    double standard[2];
    double snaps[2][12];
    uint32_t snap_count[2];
    double blue_scale;
    double blue_shift;
    double blue_fuzz;
} CffHintPrivate;

typedef struct CffHintState {
    CffStemHint stems[CFF_HINT_LIMIT];
    unsigned char counter_masks[CFF_HINT_LIMIT][(CFF_HINT_LIMIT + 7u) / 8u];
    uint32_t counter_count;
    double ppem;
    double units_per_em;
    uint32_t flags;
    int enabled;
    int swap_hint_axes;
    CffHintPrivate private_dict;
    CffHintAnchor anchors[2][CFF_HINT_LIMIT * 2u];
    uint32_t anchor_count[2];
} CffHintState;

typedef struct Cff2VariationData {
    uint16_t region_count;
    uint16_t *region_indices;
} Cff2VariationData;

typedef struct Cff2VariationStore {
    uint32_t data_count;
    uint32_t default_index;
    uint16_t region_count;
    double *region_scalars;
    const double *axis_coordinates;
    uint16_t axis_count;
    Cff2VariationData *data;
} Cff2VariationStore;

typedef struct CffSeacData {
    int present;
    double adx;
    double ady;
    uint32_t base_code;
    uint32_t accent_code;
} CffSeacData;

typedef struct CffMatrix {
    double v[6];
} CffMatrix;

typedef struct CffVm {
    double x;
    double y;
    double stack[513];
    double transient[32];
    uint32_t stack_count;
    uint32_t stems;
    uint32_t count;
    uint32_t capacity;
    uint32_t random_state;
    uint32_t stack_limit;
    uint32_t variation_index;
    int variation_index_seen;
    int blend_seen;
    int width_seen;
    int has_seac;
    int ended;
    double seac_adx;
    double seac_ady;
    uint32_t seac_base_code;
    uint32_t seac_accent_code;
    Cff2VariationStore *variation_store;
    CffMatrix matrix;
    int transform;
    FontEngineOutlineCommand *commands;
    int contour_open;
    int cff2;
    CffHintState *hints;
} CffVm;

int fe_cff_parse_glyph(const SfntDirectory *directory, uint32_t glyph_id, CffIndex *local_subrs,
                        CffIndex *global_subrs, const unsigned char **charstring, uint32_t *charstring_length,
                        uint32_t *out_stack_limit, const double *axis_coordinates, uint32_t axis_count,
                        Cff2VariationStore *out_variation_store, CffMatrix *out_matrix, CffHintPrivate *hints);
int fe_cff2_parse_glyph(const SfntDirectory *directory, uint32_t glyph_id, CffIndex *local_subrs,
                         CffIndex *global_subrs, const unsigned char **charstring,
                         uint32_t *charstring_length, uint32_t *out_stack_limit,
                         const double *axis_coordinates, uint32_t axis_count,
                         Cff2VariationStore *out_variation_store, CffHintPrivate *hints);
int fe_cff2_variation_store_parse(const SfntDirectory *directory, const unsigned char *cff,
                                   uint32_t cff_length, uint32_t offset, const double *axis_coordinates,
                                   uint32_t axis_count, Cff2VariationStore *out_store);
int fe_cff2_blend(const Cff2VariationStore *store, uint32_t variation_index, double *stack,
                   uint32_t *stack_count);
void fe_cff2_variation_store_destroy(Cff2VariationStore *store);
int fe_cff_index_item(const CffIndex *index, uint32_t item, const unsigned char **bytes, uint32_t *length);
int fe_cff_index_open(const unsigned char *bytes, uint32_t length, uint32_t offset, int cff2,
                       CffIndex *index, uint32_t *next);
int fe_cff_glyph_count_matches(const SfntDirectory *directory, uint32_t count);
int fe_cff_dict_real(const unsigned char *bytes, uint32_t length, uint32_t *position, double *value);
int fe_cff_fd_select(const unsigned char *bytes, uint32_t length, uint32_t offset, uint32_t glyph,
                      uint32_t glyph_count, uint32_t font_dict_count, int cff2, uint32_t *out_fd);
int fe_cff_stack_escape(CffVm *vm, unsigned char escape);
int fe_cff_charstring_number(const unsigned char *bytes, uint32_t length, uint32_t *position, double *value);
int fe_cff_record_stems(CffVm *vm, int vertical);
int fe_cff_consume_mask(CffVm *vm, const unsigned char *bytes, uint32_t length, uint32_t *position,
                         unsigned char op);
double fe_cff_hint_coordinate(const CffVm *vm, double coordinate, int vertical);
void fe_cff_hint_rebuild(CffVm *vm);
int fe_cff_flex_is_flat(const CffVm *vm, const double delta[12], double depth);
void fe_cff_hint_private_init(CffHintPrivate *hints);
void fe_cff_hint_transform_zones(CffHintPrivate *hints, double scale, double offset);
void fe_cff_hint_private_read(CffHintPrivate *hints, unsigned int op, unsigned int escape,
                               const double *values, uint32_t count);
double fe_cff_hint_width(const CffHintPrivate *hints, int axis, double width, double scale, int *matched);
double fe_cff_hint_blue(const CffHintPrivate *hints, double coordinate, int top,
                         double scale, int *matched);
FontEngineStatus fe_cff_outline_resolved(const SfntDirectory *directory, uint32_t glyph_id,
                                           const double *axis_coordinates, uint32_t axis_count, double ppem,
                                           double units_per_em, uint32_t flags,
                                           FontEngineOutlineCommand *commands, uint32_t capacity,
                                           uint32_t *out_count);
int fe_cff2_ignore_unknown_operator(CffVm *vm);
FontEngineStatus fe_cff_outline_scaled_raw(const SfntDirectory *directory, uint32_t glyph_id,
                                               const double *axis_coordinates, uint32_t axis_count,
                                               double ppem, double units_per_em, uint32_t flags,
                                               FontEngineOutlineCommand *commands, uint32_t capacity,
                                               uint32_t *out_count, CffSeacData *out_seac);
FontEngineStatus fe_cff_seac_glyph_ids(const SfntDirectory *directory, uint32_t base_code,
                                           uint32_t accent_code, uint32_t *out_base_glyph,
                                           uint32_t *out_accent_glyph);

#endif
