#ifndef FONT_ENGINE_TYPES_H
#define FONT_ENGINE_TYPES_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_ABI_VERSION 6u

typedef enum FontEngineStatus {
    FONT_ENGINE_OK = 0,
    FONT_ENGINE_INVALID_ARGUMENT = 1,
    FONT_ENGINE_NOT_FOUND = 2,
    FONT_ENGINE_UNSUPPORTED = 3,
    FONT_ENGINE_BUFFER_TOO_SMALL = 4,
    FONT_ENGINE_OUT_OF_MEMORY = 5,
    FONT_ENGINE_INVALID_FONT = 6
} FontEngineStatus;

typedef struct FontEngineFamily {
    /* UTF-16 code units; length excludes any terminator. */
    const uint16_t *name;
    uint32_t name_length;
} FontEngineFamily;

typedef enum FontEngineFontStyle {
    FONT_ENGINE_STYLE_NORMAL = 0,
    FONT_ENGINE_STYLE_ITALIC = 1,
    FONT_ENGINE_STYLE_OBLIQUE = 2
} FontEngineFontStyle;

typedef struct FontEngineCodepointRange {
    /* Inclusive Unicode scalar values; surrogates and values above U+10FFFF are invalid. */
    uint32_t first_codepoint;
    uint32_t last_codepoint;
} FontEngineCodepointRange;

/* Optional caller metadata for a source face; parsed file metadata remains engine-owned. */
typedef struct FontEngineFaceProperties {
    /* Set both fields to the current ABI version; unknown trailing fields are ignored. */
    uint32_t struct_size;
    uint32_t version;
    /* Flags identify caller overrides; unflagged values are ignored. */
    uint32_t flags;
    /* All pointers are borrowed for the call; the engine copies selected values. */
    const uint16_t *family;
    uint32_t family_length;
    /* Font-weight range, inclusive, in the OpenType 1-1000 scale. */
    uint32_t weight_min;
    uint32_t weight_max;
    /* Relative width range, inclusive; 1.0 is normal width. */
    double width_min;
    double width_max;
    /* Oblique angles apply only when style is OBLIQUE; otherwise both are zero. */
    FontEngineFontStyle style;
    double oblique_min_degrees;
    double oblique_max_degrees;
    const FontEngineCodepointRange *codepoint_ranges;
    uint32_t codepoint_range_count;
} FontEngineFaceProperties;

enum {
    FONT_ENGINE_FACE_HAS_FAMILY = 1u,
    FONT_ENGINE_FACE_HAS_WEIGHT_RANGE = 2u,
    FONT_ENGINE_FACE_HAS_WIDTH_RANGE = 4u,
    FONT_ENGINE_FACE_HAS_STYLE = 8u,
    FONT_ENGINE_FACE_HAS_CODEPOINT_RANGES = 16u
};

typedef enum FontEngineFallbackClass {
    FONT_ENGINE_FALLBACK_NONE = 0,
    FONT_ENGINE_FALLBACK_SERIF = 1,
    FONT_ENGINE_FALLBACK_SANS_SERIF = 2,
    FONT_ENGINE_FALLBACK_MONOSPACE = 3,
    FONT_ENGINE_FALLBACK_CURSIVE = 4,
    FONT_ENGINE_FALLBACK_DECORATIVE = 5,
    FONT_ENGINE_FALLBACK_SYSTEM_UI = 6,
    FONT_ENGINE_FALLBACK_UI_SERIF = 7,
    FONT_ENGINE_FALLBACK_UI_SANS_SERIF = 8,
    FONT_ENGINE_FALLBACK_UI_MONOSPACE = 9,
    FONT_ENGINE_FALLBACK_UI_ROUNDED = 10,
    FONT_ENGINE_FALLBACK_EMOJI = 11,
    FONT_ENGINE_FALLBACK_MATH = 12,
    FONT_ENGINE_FALLBACK_FANGSONG = 13
} FontEngineFallbackClass;

typedef struct FontEngineVariationAxis {
    /* Four-byte OpenType axis tag in big-endian byte order. */
    uint32_t tag;
    double value;
} FontEngineVariationAxis;

typedef struct FontEngineSnfBitmapFormat {
    uint32_t struct_size;
    uint32_t version;
    uint32_t bit_order;
    uint32_t byte_order;
    uint32_t glyph_pad;
    uint32_t scan_unit;
} FontEngineSnfBitmapFormat;

enum {
    FONT_ENGINE_SNF_BITMAP_FORMAT_VERSION = 1u,
    FONT_ENGINE_SNF_ORDER_MSB_FIRST = 1u,
    FONT_ENGINE_SNF_ORDER_LSB_FIRST = 2u
};

typedef struct FontEngineFontRequest {
    /* Set both fields to the current ABI version. */
    uint32_t struct_size;
    uint32_t version;
    /* Arrays are borrowed for resolve_font; names are UTF-16 code units without terminators. */
    /* Families are ordered from highest to lowest caller preference. */
    const FontEngineFamily *families;
    uint32_t family_count;
    /* Positive client-space units per em; metrics and positions use these units. */
    double em_size;
    double letter_spacing;
    double word_spacing;
    /* Weight 0 means 400; otherwise 1-1000. Width 0 means 1.0 (normal). */
    uint32_t weight;
    double width;
    FontEngineFontStyle style;
    double oblique_angle_degrees;
    uint32_t flags;
    /* Used after named families fail; NONE selects the engine's default class. */
    FontEngineFallbackClass fallback_class;
    const FontEngineVariationAxis *variation_axes;
    uint32_t variation_axis_count;
    /* Code page for legacy packed-code sources and Windows FNT DEFAULT/OEM charsets; zero when absent. */
    uint32_t code_page;
    /* Optional device pixels per client-space unit; zero keeps the 1:1 default. */
    double device_pixels_per_unit;
    /* Optional typographic point size; zero means that the caller has no point-size value. */
    double point_size;
    /* Optional SNF source-server bitmap layout; copied by resolve_font. */
    const FontEngineSnfBitmapFormat *snf_bitmap_format;
    /* Optional page URL for source policies such as EOT RootString. Borrowed for resolve_font. */
    const uint16_t *document_url;
    uint32_t document_url_length;
} FontEngineFontRequest;

enum {
    FONT_ENGINE_FONT_SMALL_CAPS = 1u,
    FONT_ENGINE_FONT_KERNING = 2u,
    FONT_ENGINE_FONT_NO_OPTIONAL_LIGATURES = 4u,
    /* Disable synthetic bold when the selected face has no bold weight. */
    FONT_ENGINE_FONT_NO_SYNTHETIC_WEIGHT = 8u
};

typedef enum FontEngineTextDirection {
    FONT_ENGINE_DIRECTION_AUTO = 0,
    FONT_ENGINE_DIRECTION_LTR = 1,
    FONT_ENGINE_DIRECTION_RTL = 2,
    FONT_ENGINE_DIRECTION_TTB = 3,
    FONT_ENGINE_DIRECTION_BTT = 4
} FontEngineTextDirection;

typedef struct FontEngineFeature {
    /* OpenType tags are four ASCII bytes in big-endian order. */
    uint32_t tag;
    uint32_t value;
    /* Unicode-scalar range, end exclusive; zero/zero applies to all text. */
    uint32_t start;
    uint32_t end;
} FontEngineFeature;

typedef struct FontEngineShapeRequest {
    /* Set both fields to the current ABI version. Optional trailing fields are read by struct_size. */
    uint32_t struct_size;
    uint32_t version;
    FontEngineTextDirection direction;
    /* OpenType script tag, or zero to infer it from the text. */
    uint32_t script_tag;
    /* Optional BCP 47 language tag, such as en or en-US. Borrowed for the call. */
    const char *language_utf8;
    uint32_t language_length;
    /* Borrowed for shape_unicode. */
    const FontEngineFeature *features;
    uint32_t feature_count;
    /* Optional explicit OpenType language-system tag; overrides language_utf8. */
    /* Tags are four printable ASCII bytes in big-endian order; zero selects the Script default. */
    uint32_t language_system_tag_flags;
    uint32_t language_system_tag;
    /* Optional PFM track selection. Size is in the font's device units.
       The flags select PFM or AFM tracking explicitly. AFM uses the resolved
       font's point_size and the trailing afm_track_degree instead. */
    double pfm_track_size_device;
    uint32_t pfm_track_flags;
    int32_t pfm_track_degree;
    int32_t afm_track_degree;
} FontEngineShapeRequest;

enum {
    FONT_ENGINE_SHAPE_HAS_PFM_TRACK = 1u,
    FONT_ENGINE_SHAPE_HAS_AFM_TRACK = 2u
};
#define FONT_ENGINE_SHAPE_PFM_TRACK_SIZE ((uint32_t)offsetof(FontEngineShapeRequest, afm_track_degree))
#define FONT_ENGINE_SHAPE_AFM_TRACK_SIZE                                                                 \
    ((uint32_t)(offsetof(FontEngineShapeRequest, afm_track_degree) + sizeof(int32_t)))
#define FONT_ENGINE_SHAPE_LANGUAGE_SIZE                                                                  \
    ((offsetof(FontEngineShapeRequest, language_system_tag) + sizeof(uint32_t) + sizeof(void *) - 1u) &   \
     ~(sizeof(void *) - 1u))

typedef enum FontEngineTextAnimationComposition {
    FONT_ENGINE_TEXT_ANIMATION_SIMULTANEOUS = 0,
    FONT_ENGINE_TEXT_ANIMATION_LEFT_TO_RIGHT = 1
} FontEngineTextAnimationComposition;

typedef struct FontEngineAnimatedTextRequest {
    uint32_t struct_size;
    uint32_t version;
    FontEngineTextAnimationComposition composition;
    /* Zero-based frame in the composed text animation. */
    uint32_t frame_index;
    /* Additional AnimText sequence offset; added to the map's frame_offset. */
    int32_t frame_offset_adjustment;
} FontEngineAnimatedTextRequest;

/* Returned for glyphs with no brush, or outside their segment in a sequential composition. */
#define FONT_ENGINE_ANIMATION_GLYPH_HIDDEN UINT32_MAX

enum {
    FONT_ENGINE_SHAPE_HAS_LANGUAGE_SYSTEM_TAG = 1u
};

typedef struct FontEngineMetrics {
    /* Caller sets struct_size and version; the engine fills the known prefix. */
    uint32_t struct_size;
    uint32_t version;
    /* All metrics and shaped positions use the request's client-space units. */
    /* Ascent and descent are positive; line_gap retains its sign. */
    /* Underline position is positive below baseline; strike position above it. */
    /* Decoration thicknesses are nonnegative. */
    double ascent;
    double descent;
    double line_gap;
    double x_height;
    double cap_height;
    double underline_position;
    double underline_thickness;
    double strike_position;
    double strike_thickness;
} FontEngineMetrics;

typedef struct FontEngineFontInfo {
    /* Caller sets struct_size and version; the engine fills the known prefix. */
    uint32_t struct_size;
    uint32_t version;
    uint64_t primary_face_identity;
    /* Index into the request family list, or 0xffffffffu for a generic fallback. */
    uint32_t matched_family_index;
    uint32_t weight;
    double width;
    FontEngineFontStyle style;
    double em_size;
    double units_per_em;
    uint32_t glyph_count;
} FontEngineFontInfo;

typedef struct FontEngineFaceInfo {
    /* Caller sets struct_size and version; the engine fills the known prefix. */
    uint32_t struct_size;
    uint32_t version;
    uint32_t face_index;
    uint32_t flags;
    uint32_t weight;
    double width;
    FontEngineFontStyle style;
    double units_per_em;
    uint32_t glyph_count;
    double ascent;
    double descent;
    double line_gap;
} FontEngineFaceInfo;

enum {
    FONT_ENGINE_FACE_INFO_UNICODE = 1u,
    FONT_ENGINE_FACE_INFO_BITMAP = 2u,
    FONT_ENGINE_FACE_INFO_OUTLINE = 4u,
    FONT_ENGINE_FACE_INFO_COLOR = 8u,
    FONT_ENGINE_FACE_INFO_VARIABLE = 16u,
    FONT_ENGINE_FACE_INFO_METADATA_ONLY = 32u,
    FONT_ENGINE_FACE_INFO_TYPOGRAPHIC_METRICS = 64u
};

typedef enum FontEngineNameKind {
    FONT_ENGINE_NAME_FAMILY = 0,
    FONT_ENGINE_NAME_SUBFAMILY = 1,
    FONT_ENGINE_NAME_FULL = 2,
    FONT_ENGINE_NAME_POSTSCRIPT = 3
} FontEngineNameKind;

typedef struct FontEngineGlyph {
    uint32_t glyph_id;
    /* Engine-owned face identity; used to retrieve fallback-face glyph data. */
    uint64_t face_identity;
    /* Cluster range is measured in Unicode scalars of the input string. */
    uint32_t cluster_start;
    uint32_t cluster_length;
    double advance_x;
    double advance_y;
    double offset_x;
    double offset_y;
} FontEngineGlyph;

typedef struct FontEngineGlyphMetrics {
    /* Caller sets struct_size/version. Values use the resolved request's client-space units. */
    uint32_t struct_size;
    uint32_t version;
    uint32_t flags;
    uint32_t reserved;
    double advance_x;
    double advance_y;
    double side_bearing_left;
    double side_bearing_right;
    double side_bearing_top;
    double side_bearing_bottom;
    double bounds_left;
    double bounds_top;
    double bounds_right;
    double bounds_bottom;
} FontEngineGlyphMetrics;

enum {
    /* Horizontal advance and left side bearing are valid. */
    FONT_ENGINE_GLYPH_METRICS_HORIZONTAL = 1u,
    /* Vertical advance is valid. */
    FONT_ENGINE_GLYPH_METRICS_VERTICAL = 2u,
    /* Outline bounds are valid. */
    FONT_ENGINE_GLYPH_METRICS_BOUNDS = 4u,
    /* Horizontal right side bearing is valid. */
    FONT_ENGINE_GLYPH_METRICS_HORIZONTAL_BEARINGS = 8u,
    /* Vertical top and bottom side bearings are valid. */
    FONT_ENGINE_GLYPH_METRICS_VERTICAL_BEARINGS = 16u
};

typedef struct FontEngineGlyphRun {
    /* Caller sets struct_size and version. */
    uint32_t struct_size;
    uint32_t version;
    /* Caller-owned output storage. BUFFER_TOO_SMALL sets glyph_count to required count. */
    FontEngineGlyph *glyphs;
    uint32_t glyph_capacity;
    uint32_t glyph_count;
    double advance_x;
    double advance_y;
} FontEngineGlyphRun;

typedef enum FontEnginePixelFormat {
    FONT_ENGINE_PIXEL_RGBA8 = 1,
    /* Interleaved R, G, B 8-bit subpixel coverage; stride is width * 3. */
    FONT_ENGINE_PIXEL_LCD_COVERAGE_RGB8 = 2,
    /* Uncolored grayscale glyph coverage; stride is width. */
    FONT_ENGINE_PIXEL_COVERAGE_A8 = 3,
    /* Intrinsic color glyph pixels in straight R, G, B, A order. */
    FONT_ENGINE_PIXEL_RGBA8_COLOR = 4,
    /* Intrinsic color pixels whose fractional device phase is already rasterized. */
    FONT_ENGINE_PIXEL_RGBA8_COLOR_PHASED = 5
} FontEnginePixelFormat;

typedef struct FontEngineGlyphImageInfo {
    /* Caller sets struct_size and version; output stride is bytes and rows are top-down. */
    uint32_t struct_size;
    uint32_t version;
    uint32_t required_bytes;
    int32_t width;
    int32_t height;
    int32_t stride;
    int32_t bearing_x;
    int32_t bearing_y;
    FontEnginePixelFormat pixel_format;
} FontEngineGlyphImageInfo;

typedef struct FontEngineGlyphRenderOptions {
    uint32_t struct_size;
    uint32_t version;
    uint32_t flags;
    /* 0xffffffff selects the font's default palette. */
    uint32_t palette_index;
    /* Packed 0xRRGGBBAA; used by foreground/current-color glyph layers. */
    uint32_t foreground_rgba;
    /* Optional 1/64-pixel raster phase. Present only when struct_size includes both fields. */
    double subpixel_x;
    double subpixel_y;
    /* Optional zero-based AnimFont playback frame. Missing selects its first displayed frame. */
    uint32_t animation_frame_index;
    /* Optional straight 0xRRGGBBAA background for QuickDraw NFNT/FONT.
       Read only with RENDER_MAC_NFNT_BACKGROUND and BACKGROUND_SIZE. */
    uint32_t background_rgba;
} FontEngineGlyphRenderOptions;

#define FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE                                                       \
    ((uint32_t)(offsetof(FontEngineGlyphRenderOptions, foreground_rgba) + sizeof(uint32_t)))
#define FONT_ENGINE_GLYPH_RENDER_OPTIONS_PHASE_SIZE                                                      \
    ((uint32_t)(offsetof(FontEngineGlyphRenderOptions, subpixel_y) + sizeof(double)))
#define FONT_ENGINE_GLYPH_RENDER_OPTIONS_ANIMATION_SIZE                                                  \
    ((uint32_t)(offsetof(FontEngineGlyphRenderOptions, animation_frame_index) + sizeof(uint32_t)))

#define FONT_ENGINE_GLYPH_RENDER_OPTIONS_BACKGROUND_SIZE                                                 \
    ((uint32_t)(offsetof(FontEngineGlyphRenderOptions, background_rgba) + sizeof(uint32_t)))

/* The flag is required even if struct_size includes the field. Older structs
   can contain tail padding at the same offset. */
#define FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND_VALUE(options)                                            \
    ((options) != 0 && ((options)->flags & FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND) != 0u &&              \
             (options)->struct_size >= FONT_ENGINE_GLYPH_RENDER_OPTIONS_BACKGROUND_SIZE                  \
         ? (options)->background_rgba                                                                        \
         : 0u)

#define FONT_ENGINE_RENDER_SUBPIXEL_X(options)                                                           \
    ((options) != 0 && (options)->struct_size >= FONT_ENGINE_GLYPH_RENDER_OPTIONS_PHASE_SIZE             \
         ? (options)->subpixel_x                                                                             \
         : 0.0)
#define FONT_ENGINE_RENDER_SUBPIXEL_Y(options)                                                           \
    ((options) != 0 && (options)->struct_size >= FONT_ENGINE_GLYPH_RENDER_OPTIONS_PHASE_SIZE             \
         ? (options)->subpixel_y                                                                             \
         : 0.0)
#define FONT_ENGINE_RENDER_ANIMATION_FRAME(options)                                                      \
    ((options) != 0 && (options)->struct_size >= FONT_ENGINE_GLYPH_RENDER_OPTIONS_ANIMATION_SIZE         \
         ? (options)->animation_frame_index                                                                  \
         : 0u)

enum {
    /* Execute the SFNT hint program; return its error instead of silently falling back. */
    FONT_ENGINE_RENDER_HINTED = 1u,
    FONT_ENGINE_RENDER_MONOCHROME = 2u,
    FONT_ENGINE_RENDER_NO_ANTIALIAS = 4u,
    /* Request horizontal RGB LCD coverage; the host must select LCD only on an eligible target. */
    FONT_ENGINE_RENDER_LCD = 8u,
    /* Select BGR subpixel order when LCD is requested. */
    FONT_ENGINE_RENDER_LCD_BGR = 16u,
    /* Select vertical stripe orientation when LCD is requested. */
    FONT_ENGINE_RENDER_LCD_VERTICAL = 32u,
    /* Request grayscale coverage even when the font's gasp table omits DOGRAY. */
    FONT_ENGINE_RENDER_GRAYSCALE = 64u,
    /* Prefer one-byte grayscale coverage for monochrome SFNT outlines. */
    FONT_ENGINE_RENDER_COVERAGE_A8 = 128u,
    /* Disable font-requested hinting, including SFNT gasp defaults. */
    FONT_ENGINE_RENDER_NO_HINTING = 256u,
    /* Enable TrueType ClearType hint rules for horizontal LCD output. */
    FONT_ENGINE_RENDER_CLEARTYPE = 512u,
    /* Apply LCD compatible TrueType hinting with the standard LCD filter. */
    FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING = 1024u,
    /* Render the upright vertical SHP/SHX program at its top-center origin.
       Use with TTB shaping. Other source kinds return UNSUPPORTED. */
    FONT_ENGINE_RENDER_SHP_VERTICAL = 2048u,
    /* Opt in to QuickDraw NFNT/FONT background and missing color interpolation.
       Requires BACKGROUND_SIZE; absent flag preserves legacy transparent coverage.
       Missing entries interpolate straight RGBA by index rank. A single missing
       entry uses the background. Explicit fctb colors retain foreground alpha. */
    FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND = 4096u
};

typedef enum FontEngineOutlineOpcode {
    FONT_ENGINE_OUTLINE_MOVE = 0,
    FONT_ENGINE_OUTLINE_LINE = 1,
    FONT_ENGINE_OUTLINE_QUADRATIC = 2,
    FONT_ENGINE_OUTLINE_CUBIC = 3,
    FONT_ENGINE_OUTLINE_CLOSE = 4
} FontEngineOutlineOpcode;

typedef struct FontEngineOutlineCommand {
    FontEngineOutlineOpcode opcode;
    double x1, y1, x2, y2, x3, y3;
} FontEngineOutlineCommand;

typedef enum FontEngineVectorCommandOpcode {
    FONT_ENGINE_VECTOR_MOVE = 0,
    FONT_ENGINE_VECTOR_LINE = 1,
    FONT_ENGINE_VECTOR_CUBIC = 2,
    FONT_ENGINE_VECTOR_CLOSE = 3,
    FONT_ENGINE_VECTOR_FILL = 4,
    FONT_ENGINE_VECTOR_STROKE = 5,
    FONT_ENGINE_VECTOR_EOFILL = 6,
    /* A clip path intersects the preceding clips for the next paint operation only. */
    FONT_ENGINE_VECTOR_CLIP = 7,
    FONT_ENGINE_VECTOR_EOCLIP = 8,
    /* Type 3 paint color: x1/y1/x2 are RGB in [0,1]; x1 < 0 uses foreground. */
    FONT_ENGINE_VECTOR_COLOR = 9
} FontEngineVectorCommandOpcode;

typedef struct FontEngineVectorCommand {
    FontEngineVectorCommandOpcode opcode;
    /* STROKE uses x2 for join (0 miter, 1 round, 2 bevel), y2 for miter limit. */
    double x1, y1, x2, y2, x3, y3;
    double stroke_width;
    uint32_t line_cap;
} FontEngineVectorCommand;

#ifdef __cplusplus
}
#endif

#endif
