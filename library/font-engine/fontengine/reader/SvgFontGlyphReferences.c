#include "fontengine/reader/SvgFontReaderInternal.h"
#include "fontengine/abi/FontEngineSvgAlternatesAbi.h"

#include <string.h>

static int matches_name(const SvgStoredGlyph *glyph, const unsigned char *text, uint32_t length)
{
    uint32_t start = 0u;
    while (start < glyph->name_length) {
        uint32_t end = start, left, right;
        while (end < glyph->name_length && glyph->name[end] != ',')
            ++end;
        left = start;
        right = end;
        while (left < right && glyph->name[left] <= 32u)
            ++left;
        while (right > left && glyph->name[right - 1u] <= 32u)
            --right;
        if (right - left == length && memcmp(glyph->name + left, text, length) == 0)
            return 1;
        start = end + 1u;
    }
    return 0;
}

static FontEngineStatus find_reference(const FontEngineSvgFontView *view,
                                          FontEngineSvgReferenceKind kind, const unsigned char *text,
                                          uint32_t length, uint32_t *out)
{
    uint32_t i, found = 0xffffffffu;
    if (view == 0 || text == 0 || length == 0u || out == 0 ||
        (kind != FONT_ENGINE_SVG_REFERENCE_ID && kind != FONT_ENGINE_SVG_REFERENCE_NAME))
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (i = 0u; i < view->glyph_count; ++i) {
        const SvgStoredGlyph *glyph = &view->glyphs[i];
        int match = kind == FONT_ENGINE_SVG_REFERENCE_ID
                        ? glyph->id_length == length && glyph->id != 0 && memcmp(glyph->id, text, length) == 0
                        : matches_name(glyph, text, length);
        if (match) {
            if (found != 0xffffffffu)
                return FONT_ENGINE_NOT_FOUND;
            found = i;
        }
    }
    if (found == 0xffffffffu)
        return FONT_ENGINE_NOT_FOUND;
    *out = found;
    return FONT_ENGINE_OK;
}

static const FontEngineSvgReferenceAbi reference_abi = {(uint32_t)sizeof(FontEngineSvgReferenceAbi),
                                                           FONT_ENGINE_SVG_REFERENCE_ABI_VERSION,
                                                           find_reference};

const FontEngineSvgReferenceAbi *font_engine_svg_reference_get_abi(uint32_t version)
{
    return version == FONT_ENGINE_SVG_REFERENCE_ABI_VERSION ? &reference_abi : 0;
}
