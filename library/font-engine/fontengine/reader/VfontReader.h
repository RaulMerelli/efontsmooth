#ifndef FE_VFONT_READER_H
#define FE_VFONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_vfont(const unsigned char *bytes, uint32_t byte_count,
                                               FontEngineVfontView **out_view);
void font_engine_close_vfont(FontEngineVfontView *view);
FontEngineStatus font_engine_vfont_info(const FontEngineVfontView *view,
                                               FontEngineVfontInfo *out_info);
FontEngineStatus font_engine_vfont_glyph(const FontEngineVfontView *view, uint32_t codepoint,
                                                FontEngineVfontGlyphInfo *out_info, unsigned char *pixels,
                                                uint32_t capacity, uint32_t *out_required);

#endif
