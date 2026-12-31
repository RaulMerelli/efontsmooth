#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineGlyphImageSnf.h"

#include <stdlib.h>
#include <string.h>

static FontEngineStatus finish_reader_glyph(FontEngineStatus status, uint32_t required)
{
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
        return FONT_ENGINE_OK;
    return status;
}

FontEngineStatus font_engine_load_snf_bitmap(const FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader,
                                                    uint32_t codepoint, int load_samples,
                                                    FontEngineBitmapGlyph *out_glyph)
{
    FontEngineSnfGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;

    memset(out_glyph, 0, sizeof(*out_glyph));
    if (font->snf_view == 0 || !font->has_snf_bitmap_format || reader->snf_glyph_pixels == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->snf_glyph_pixels(font->snf_view, codepoint, &font->snf_bitmap_format,
                                      &info, 0, 0u, &required);
    status = finish_reader_glyph(status, required);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.right_bearing < info.left_bearing || info.ascent < 0 || info.descent < 0 ||
        (uint64_t)(uint32_t)(info.right_bearing - info.left_bearing) *
                (uint64_t)(uint32_t)(info.ascent + info.descent) != required)
        return FONT_ENGINE_INVALID_FONT;
    out_glyph->width = info.right_bearing - info.left_bearing;
    out_glyph->height = info.ascent + info.descent;
    out_glyph->bearing_x = info.left_bearing;
    out_glyph->bearing_y = info.ascent;
    out_glyph->sample_count = required;
    if (required > 67108864u)
        return FONT_ENGINE_INVALID_FONT;
    if (required != 0u && load_samples) {
        out_glyph->samples = (unsigned char *)malloc(required);
        if (out_glyph->samples == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        status = reader->snf_glyph_pixels(font->snf_view, codepoint, &font->snf_bitmap_format,
                                          &info, out_glyph->samples, required, &required);
        if (status != FONT_ENGINE_OK) {
            free(out_glyph->samples);
            out_glyph->samples = 0;
            return status;
        }
    }
    return FONT_ENGINE_OK;
}
