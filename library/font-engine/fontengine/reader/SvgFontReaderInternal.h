#ifndef FE_SVG_FONT_READER_INTERNAL_H
#define FE_SVG_FONT_READER_INTERNAL_H

#include "fontengine/abi/FontEngineSvgFontReaderAbi.h"
#include "fontengine/reader/SvgFontXml.h"

#define SVG_FONT_MAX_BYTES (64u * 1024u * 1024u)
#define SVG_FONT_MAX_GLYPHS 100000u
#define SVG_FONT_MAX_PATH_COMMANDS 1000000u
#define SVG_FONT_MAX_XML_DEPTH 64u
#define SVG_VERTICAL_ADVANCE 1u
#define SVG_VERTICAL_X 2u
#define SVG_VERTICAL_Y 4u

typedef struct SvgStoredGlyph {
    unsigned char *unicode;
    uint32_t unicode_length;
    unsigned char *name;
    uint32_t name_length;
    unsigned char *id;
    uint32_t id_length;
    unsigned char *languages;
    uint32_t languages_length;
    double advance;
    double vertical_advance, vertical_origin_x, vertical_origin_y;
    unsigned int vertical_flags;
    unsigned int orientation;
    uint32_t arabic_form;
    int has_graphics;
    FontEngineSvgPathCommand *commands;
    uint32_t command_count;
    uint32_t command_capacity;
} SvgStoredGlyph;

typedef struct SvgGlyphIndexEntry {
    const unsigned char *unicode;
    uint32_t unicode_length;
    uint32_t glyph_index;
} SvgGlyphIndexEntry;

typedef struct SvgUnicodeRange {
    uint32_t first, last;
} SvgUnicodeRange;

typedef struct SvgKernRule {
    unsigned char *selectors[4];
    uint32_t lengths[4];
    double adjustment;
    int vertical;
} SvgKernRule;

typedef struct SvgTransform {
    double v[6];
} SvgTransform;

struct FontEngineSvgFontView {
    unsigned char *family;
    uint32_t family_length;
    unsigned char *style;
    uint32_t style_length;
    double units_per_em;
    double ascent;
    double descent;
    FontEngineMetrics face_metrics;
    double default_advance;
    double missing_advance;
    double horizontal_origin_x, horizontal_origin_y;
    double vertical_advance, vertical_origin_x, vertical_origin_y;
    unsigned int vertical_flags;
    uint32_t style_mask, weight_mask, width_mask, variant_mask;
    double *font_sizes;
    uint32_t font_size_count;
    SvgUnicodeRange *unicode_ranges;
    uint32_t unicode_range_count;
    struct SvgReferenceIndex *references;
    uint32_t reference_steps;
    double missing_vertical_advance, missing_vertical_origin_x, missing_vertical_origin_y;
    unsigned int missing_vertical_flags;
    SvgStoredGlyph *glyphs;
    uint32_t glyph_count;
    uint32_t glyph_capacity;
    SvgGlyphIndexEntry *unicode_index;
    uint32_t unicode_index_count;
    FontEngineSvgPathCommand *missing_commands;
    int missing_has_graphics;
    uint32_t missing_command_count;
    uint32_t missing_command_capacity;
    SvgKernRule *kern_rules;
    uint32_t kern_count;
    uint32_t kern_capacity;
};

FontEngineStatus fe_svg_font_parse_xml(const unsigned char *bytes, uint32_t byte_count,
                                           uint32_t face_index, FontEngineSvgFontView *view);
int fe_svg_font_parse_path(const unsigned char *bytes, uint32_t byte_count,
                            FontEngineSvgPathCommand **commands, uint32_t *command_count,
                            uint32_t *command_capacity, uint32_t maximum_total);
int fe_svg_font_parse_number(const unsigned char *bytes, uint32_t byte_count, uint32_t *position,
                              double *value, int comma_separators);
int fe_svg_font_append_command(FontEngineSvgPathCommand **commands, uint32_t *command_count,
                                uint32_t *command_capacity, const FontEngineSvgPathCommand *command);
int fe_svg_font_display_none(const SvgXmlToken *token);
int fe_svg_font_visibility_hidden(const SvgXmlToken *token, int inherited);
int fe_svg_font_nonrendering(SvgXmlSlice name);
int fe_svg_font_add_kern(FontEngineSvgFontView *view, const SvgXmlToken *token, int vertical);
int fe_svg_font_descriptors(FontEngineSvgFontView *view, const SvgXmlToken *token);
int fe_svg_font_sizes(FontEngineSvgFontView *view, const SvgXmlToken *token);
int fe_svg_font_unicode_ranges(FontEngineSvgFontView *view, const SvgXmlToken *token);
int fe_svg_font_glyph_in_range(const FontEngineSvgFontView *view, const unsigned char *text,
                                uint32_t length);
int fe_svg_font_append_use(FontEngineSvgFontView *view, const unsigned char *document,
                            uint32_t document_length, const SvgXmlToken *token,
                            const SvgTransform *parent, int hidden, FontEngineSvgPathCommand **commands,
                            uint32_t *count, uint32_t *capacity, uint32_t *total);
int fe_svg_font_has_graphics(const FontEngineSvgFontView *view, uint32_t glyph_id);
void fe_svg_font_clear_references(FontEngineSvgFontView *view);
void fe_svg_font_clear_kern(FontEngineSvgFontView *view);
void fe_svg_transform_identity(SvgTransform *matrix);
int fe_svg_transform_multiply(SvgTransform *result, const SvgTransform *a, const SvgTransform *b);
int fe_svg_transform_parse(const SvgXmlToken *token, const SvgTransform *parent,
                            SvgTransform *result);
int fe_svg_symbol_transform(const SvgXmlToken *symbol, const SvgXmlToken *use,
                             const SvgTransform *parent, SvgTransform *result, int *empty);
int fe_svg_core_use_dimensions(SvgXmlToken *replacement, const SvgXmlToken *target,
                                const SvgXmlToken *use);
int fe_svg_reference_svg_transform(const SvgXmlToken *svg, const SvgXmlToken *use,
                                    const SvgTransform *parent, SvgTransform *result, int *empty);
int fe_svg_transform_commands(const SvgTransform *matrix, FontEngineSvgPathCommand *commands,
                               uint32_t first, uint32_t end);
int fe_svg_font_append_shape(const SvgXmlToken *token, FontEngineSvgPathCommand **commands,
                              uint32_t *count, uint32_t *capacity, uint32_t *total,
                              const SvgTransform *transform);
int fe_svg_font_append_shape_viewport(const SvgXmlToken *token, FontEngineSvgPathCommand **commands,
                                       uint32_t *count, uint32_t *capacity, uint32_t *total,
                                       const SvgTransform *transform, double viewport_width,
                                       double viewport_height);

#endif
