#ifndef FE_FZX_FONT_READER_H
#define FE_FZX_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_fzx(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineFzxView **out_view);
void font_engine_close_fzx(FontEngineFzxView *view);
FontEngineStatus font_engine_fzx_info(const FontEngineFzxView *view,
                                             FontEngineFzxInfo *out_info);
FontEngineStatus font_engine_fzx_glyph(const FontEngineFzxView *view, uint32_t codepoint,
                                              FontEngineFzxGlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required);

#endif
