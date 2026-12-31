#include "fontengine/reader/BdfFontReaderInternal.h"
#include "fontengine/reader/PostscriptGlyphName.h"

uint32_t fe_bdf_named_codepoint(const unsigned char *name, uint32_t length)
{
    uint32_t codepoint;
    /* A font-specific encoding has no Unicode mapping of its own. */
    if (length >= 7u && name[0] == 'u' && name[1] == 'n' && name[2] == 'i' &&
        name[3] == '0' && name[4] == '0' && name[5] == '0' && name[6] == '0' &&
        (length == 7u || name[7] == '.'))
        return 0u;
    codepoint = fe_postscript_glyph_name_codepoint(name, length);
    return codepoint ? codepoint : BDF_UNMAPPED;
}

int fe_bdf_no_arguments(const BdfLine *line, uint32_t position)
{
    const unsigned char *extra;
    uint32_t length;
    return !fe_bdf_token(line, &position, &extra, &length);
}

int fe_bdf_valid_keyword_scope(const unsigned char *key, uint32_t length, int in_glyph)
{
    static const char *const global[] = {
        "STARTFONT", "FONT", "SIZE", "FONTBOUNDINGBOX", "METRICSSET", "CONTENTVERSION",
        "STARTPROPERTIES", "ENDPROPERTIES", "CHARS", "STARTCHAR", "ENDFONT", "FONT_ASCENT"
    };
    static const char *const glyph[] = {"ENCODING", "BBX", "ATTRIBUTES", "BITMAP", "ENDCHAR"};
    unsigned int index;
    for (index = 0u; index < sizeof(global) / sizeof(global[0]); ++index)
        if (fe_bdf_token_equal(key, length, global[index]))
            return !in_glyph;
    for (index = 0u; index < sizeof(glyph) / sizeof(glyph[0]); ++index)
        if (fe_bdf_token_equal(key, length, glyph[index]))
            return in_glyph;
    return 1;
}

int fe_bdf_read_encoding(const BdfLine *line, uint32_t position, uint32_t code_page, BdfGlyph *glyph, uint32_t *fields)
{
    const unsigned char *first, *second;
    uint32_t first_length, second_length, p = position;
    int32_t codepoint;
    if (!fe_bdf_mark_unique_field(fields, BDF_FIELD_ENCODING) ||
        !fe_bdf_token(line, &p, &first, &first_length) ||
        !fe_bdf_parse_integer(first, first_length, &codepoint)) {
        return 0;
    }
    if (codepoint == -1 && fe_bdf_token(line, &p, &second, &second_length)) {
        if (!fe_bdf_parse_integer(second, second_length, &codepoint)) {
            return 0;
        }
    }
    if (code_page == BDF_FONT_SPECIFIC) {
        if (codepoint < -1) return 0;
        glyph->codepoint = codepoint == -1 ? BDF_UNMAPPED : (uint32_t)codepoint;
    } else if (!fe_bdf_decode_encoding(code_page, &codepoint)) {
        return 0;
    } else if (codepoint == -1)
        glyph->codepoint = BDF_UNMAPPED;
    else if (fe_bdf_valid_scalar(codepoint))
        glyph->codepoint = (uint32_t)codepoint;
    else {
        return 0;
    }
    {
        const unsigned char *extra;
        uint32_t extra_length;
        if (fe_bdf_token(line, &p, &extra, &extra_length)) {
            return 0;
        }
    }
    return 1;
}
