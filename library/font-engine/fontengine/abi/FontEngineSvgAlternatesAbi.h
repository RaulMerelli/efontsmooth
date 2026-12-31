#ifndef FONT_ENGINE_SVG_ALTERNATES_ABI_H
#define FONT_ENGINE_SVG_ALTERNATES_ABI_H

#include "fontengine/abi/FontEngineSvgFontReaderAbi.h"
#include "fontengine/abi/FontEngineExport.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum FontEngineSvgReferenceKind {
    FONT_ENGINE_SVG_REFERENCE_ID = 1,
    FONT_ENGINE_SVG_REFERENCE_NAME = 2
} FontEngineSvgReferenceKind;

/* Lookup is exact and case sensitive. An ambiguous name or ID is unavailable.
   IDs are the decoded SVG id attribute, without the leading '#'. Names are
   individual entries in the glyph-name list. Both spans are UTF-8. */
#define FONT_ENGINE_SVG_REFERENCE_ABI_VERSION 1u
typedef struct FontEngineSvgReferenceAbi {
    uint32_t struct_size, version;
    FontEngineStatus (*find)(const FontEngineSvgFontView *view, FontEngineSvgReferenceKind kind,
                                const unsigned char *text, uint32_t length, uint32_t *out_index);
} FontEngineSvgReferenceAbi;
FE_FONTENGINE_API const FontEngineSvgReferenceAbi *
font_engine_svg_reference_get_abi(uint32_t version);

struct FontEngine;
struct FontEngineFont;

/* The SVG document resolves hrefs and font properties to owned font handles
   before calling. A null font or absent target makes the reference unavailable.
   Coordinates are font units, with positive y upwards. Flags mark supplied
   coordinates; x/y are relative to the altGlyph origin, dx/dy are additive. */
enum {
    FONT_ENGINE_SVG_REF_X = 1u,
    FONT_ENGINE_SVG_REF_Y = 2u,
    FONT_ENGINE_SVG_REF_DX = 4u,
    FONT_ENGINE_SVG_REF_DY = 8u
};
typedef struct FontEngineSvgGlyphRef {
    const struct FontEngineFont *font;
    FontEngineSvgReferenceKind kind;
    const unsigned char *text;
    uint32_t length, position_flags;
    double x, y, dx, dy;
} FontEngineSvgGlyphRef;

/* Candidates are tried in array order. A candidate succeeds only if all of
   its references resolve. A direct reference is a one-element candidate.
   Supply references in visual order after document-level bidi processing. */
typedef struct FontEngineSvgGlyphCandidate {
    uint32_t first, count;
} FontEngineSvgGlyphCandidate;
enum {
    FONT_ENGINE_SVG_ALTERNATES_KERN = 1u
};
typedef struct FontEngineSvgAlternatesRequest {
    uint32_t struct_size, version;
    FontEngineTextDirection direction;
    uint32_t flags;
    const FontEngineSvgGlyphRef *references;
    uint32_t reference_count;
    const FontEngineSvgGlyphCandidate *candidates;
    uint32_t candidate_count;
} FontEngineSvgAlternatesRequest;

/* On NOT_FOUND the caller renders the original characters through shape_unicode.
   No partial candidate is returned. Output follows the supplied visual order;
   the caller maps the whole substitution to its original text range. Each
   glyph's face_identity belongs to the corresponding reference's font handle.
   On BUFFER_TOO_SMALL glyph_count is the required capacity. */
FE_FONTENGINE_API FontEngineStatus font_engine_shape_svg_alternates(
    struct FontEngine *engine, const FontEngineSvgAlternatesRequest *request,
    FontEngineGlyphRun *run);

#ifdef __cplusplus
}
#endif
#endif
