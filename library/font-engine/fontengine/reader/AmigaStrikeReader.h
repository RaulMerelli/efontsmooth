#ifndef FE_AMIGA_STRIKE_READER_H
#define FE_AMIGA_STRIKE_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_amiga_strike(const unsigned char *bytes, uint32_t byte_count,
                                                      FontEngineAmigaStrikeView **out_view);
void font_engine_close_amiga_strike(FontEngineAmigaStrikeView *view);
FontEngineStatus font_engine_amiga_strike_info(const FontEngineAmigaStrikeView *view,
                                                      FontEngineAmigaBitmapStrikeInfo *out_info);
FontEngineStatus font_engine_amiga_strike_glyph(const FontEngineAmigaStrikeView *view,
                                                       uint32_t index, FontEngineAmigaGlyphInfo *out_info,
                                                       unsigned char *pixels, uint32_t capacity,
                                                       uint32_t *out_required);

#endif
