#ifndef FE_SNF_FONT_READER_H
#define FE_SNF_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_snf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineSnfView **out_view);
void font_engine_close_snf(FontEngineSnfView *view);
FontEngineStatus font_engine_snf_info(const FontEngineSnfView *view,
                                             FontEngineSnfInfo *out_info);
FontEngineStatus font_engine_snf_glyph(const FontEngineSnfView *view, uint32_t codepoint,
                                              FontEngineSnfGlyphInfo *out_info);
FontEngineStatus font_engine_snf_glyph_pixels(
    const FontEngineSnfView *view, uint32_t codepoint,
    const FontEngineSnfBitmapFormat *format, FontEngineSnfGlyphInfo *out_info,
    unsigned char *pixels, uint32_t capacity, uint32_t *out_required);

#endif
