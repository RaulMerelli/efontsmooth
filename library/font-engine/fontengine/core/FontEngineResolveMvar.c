#include "fontengine/core/FontEngineInternal.h"

#define MVAR_TAG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

static void add_mvar_delta(const FontEngineReaderAbi *reader, const FontEngineFont *font,
                           uint32_t value_tag, double *metric)
{
    double delta;
    if (reader->sfnt_mvar_delta(font->sfnt_view, value_tag, &delta) == FONT_ENGINE_OK)
        *metric += delta;
}

void font_engine_apply_sfnt_mvar_metrics(FontEngineFont *font)
{
    const FontEngineReaderAbi *reader;
    if (font == 0 || font->sfnt_view == 0 || !font->has_sfnt_metrics)
        return;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->sfnt_mvar_delta == 0)
        return;
    if ((font->face_info.flags & FONT_ENGINE_FACE_INFO_TYPOGRAPHIC_METRICS) != 0u) {
        add_mvar_delta(reader, font, MVAR_TAG('h', 'a', 's', 'c'), &font->face_info.ascent);
        add_mvar_delta(reader, font, MVAR_TAG('h', 'd', 's', 'c'), &font->face_info.descent);
        add_mvar_delta(reader, font, MVAR_TAG('h', 'l', 'g', 'p'), &font->face_info.line_gap);
    }
    add_mvar_delta(reader, font, MVAR_TAG('x', 'h', 'g', 't'), &font->sfnt_metrics.x_height);
    add_mvar_delta(reader, font, MVAR_TAG('c', 'p', 'h', 't'), &font->sfnt_metrics.cap_height);
    add_mvar_delta(reader, font, MVAR_TAG('u', 'n', 'd', 'o'), &font->sfnt_metrics.underline_position);
    add_mvar_delta(reader, font, MVAR_TAG('u', 'n', 'd', 's'), &font->sfnt_metrics.underline_thickness);
    add_mvar_delta(reader, font, MVAR_TAG('s', 't', 'r', 'o'), &font->sfnt_metrics.strike_position);
    add_mvar_delta(reader, font, MVAR_TAG('s', 't', 'r', 's'), &font->sfnt_metrics.strike_thickness);
}
