#ifndef FE_AFM_FONT_READER_INTERNAL_H
#define FE_AFM_FONT_READER_INTERNAL_H

#include "fontengine/reader/AfmFontReader.h"

typedef struct AfmMetric {
    int32_t codepoint;
    uint32_t metric_flags;
    double advance, advance_y, direction_1_advance_x, direction_1_advance_y;
    double vertical_origin_x, vertical_origin_y;
    double bounding_box_left, bounding_box_bottom, bounding_box_right, bounding_box_top;
    uint32_t name_offset, name_length;
    uint32_t ligature_first, ligature_count, has_bounding_box;
} AfmMetric;

typedef struct AfmLigature {
    uint32_t successor_offset, successor_length;
    uint32_t ligature_offset, ligature_length;
} AfmLigature;

typedef struct AfmTrackKern {
    int32_t degree;
    double min_point_size, min_kern, max_point_size, max_kern;
} AfmTrackKern;

typedef struct AfmCompositePart {
    uint32_t name_offset, name_length;
    double delta_x, delta_y;
} AfmCompositePart;

typedef struct AfmComposite {
    uint32_t name_offset, name_length, part_first, part_count;
} AfmComposite;

typedef struct AfmCodeIndex {
    uint32_t codepoint, metric_index;
} AfmCodeIndex;

typedef struct AfmKerningPair {
    uint32_t left_glyph, right_glyph, direction;
    double x, y;
} AfmKerningPair;

struct FontEngineAfmView {
    unsigned char *bytes;
    uint32_t byte_count, glyph_count, code_count;
    int32_t declared_glyph_count;
    double italic_angle, ascender, descender, bbox_width, bbox_height, bbox_bottom, bbox_top;
    uint32_t metrics_sets, metrics_flags, seen_directions, current_direction;
    int metrics_sets_declared, in_direction;
    uint32_t is_fixed_v;
    double vertical_vector_x, vertical_vector_y, cap_height, x_height;
    uint32_t direction_flags[2], is_fixed_pitch[2];
    double underline_position[2], underline_thickness[2], direction_italic_angle[2];
    double char_width_x[2], char_width_y[2];
    uint32_t font_name_length, family_name_length, full_name_length, weight_length;
    unsigned char font_name[FONT_ENGINE_READER_NAME_CAPACITY];
    unsigned char family_name[FONT_ENGINE_READER_NAME_CAPACITY];
    unsigned char full_name[FONT_ENGINE_READER_NAME_CAPACITY];
    unsigned char weight[FONT_ENGINE_READER_NAME_CAPACITY];
    AfmMetric *metrics;
    AfmCodeIndex *codes;
    AfmLigature *ligatures;
    uint32_t ligature_count, ligature_capacity;
    AfmTrackKern *track_kerns;
    uint32_t track_kern_count, track_kern_capacity, track_kern_expected;
    int in_kern_data, in_track_kern, saw_track_kern;
    AfmKerningPair *kerning_pairs;
    uint32_t kerning_pair_count, kerning_pair_capacity;
    uint32_t kerning_direction, kerning_section_count, kerning_section_expected;
    int in_kerning_pairs;
    AfmComposite *composites;
    uint32_t composite_count, composite_capacity, composite_expected;
    AfmCompositePart *composite_parts;
    uint32_t composite_part_count, composite_part_capacity;
    int in_composites, saw_composites;
};

int fe_afm_kern_start(FontEngineAfmView *view, const unsigned char *line, uint32_t length);
int fe_afm_kern_pair(FontEngineAfmView *view, const unsigned char *line, uint32_t length);
int fe_afm_kern_end(FontEngineAfmView *view, const unsigned char *line, uint32_t length);
int fe_afm_track_kern_start(FontEngineAfmView *view, const unsigned char *line, uint32_t length);
int fe_afm_track_kern_record(FontEngineAfmView *view, const unsigned char *line, uint32_t length);
int fe_afm_track_kern_end(FontEngineAfmView *view, const unsigned char *line, uint32_t length);
void fe_afm_kern_sort(FontEngineAfmView *view);
FontEngineStatus fe_afm_kern_adjustment(const FontEngineAfmView *view, uint32_t left_glyph,
                                            uint32_t right_glyph, uint32_t direction, double *out_x,
                                            double *out_y);
FontEngineStatus fe_afm_parse(FontEngineAfmView *view);
int fe_afm_parse_number_pair(const unsigned char *bytes, uint32_t length, double *out_x, double *out_y);
int fe_afm_only_blank_tail(const unsigned char *bytes, uint32_t position, uint32_t length);
int fe_afm_parse_glyph(FontEngineAfmView *view, const unsigned char *line, uint32_t line_offset,
                        uint32_t length, AfmMetric *out_metric);
int fe_afm_compare_codes(const void *left, const void *right);
int fe_afm_set_top_field(const unsigned char *line, uint32_t length, const char *key, unsigned char *target,
                          uint32_t *out_length);
int fe_afm_parse_bbox(FontEngineAfmView *view, const unsigned char *line, uint32_t length);
int fe_afm_parse_top_number(const unsigned char *line, uint32_t length, const char *key, double *out_value);
int fe_afm_parse_boolean(const unsigned char *line, uint32_t length, const char *key, uint32_t *out_value);
int fe_afm_parse_direction_metric(FontEngineAfmView *view, const unsigned char *line, uint32_t length);

#endif
