#ifndef FE_BMF_FONT_READER_H
#define FE_BMF_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_bmf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineBmfView **out_view);
void font_engine_close_bmf(FontEngineBmfView *view);
FontEngineStatus font_engine_bmf_info(const FontEngineBmfView *view,
                                             FontEngineBmfInfo *out_info);
FontEngineStatus font_engine_bmf_glyph(const FontEngineBmfView *view, uint32_t codepoint,
                                              FontEngineBmfGlyphInfo *out_info, unsigned char *samples,
                                              uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_bmf_kerning(const FontEngineBmfView *view, uint32_t left_codepoint,
                                                uint32_t right_codepoint, int32_t *out_adjustment);

#endif
