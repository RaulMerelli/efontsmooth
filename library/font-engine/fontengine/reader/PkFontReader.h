#ifndef FE_PK_FONT_READER_H
#define FE_PK_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_pk(const unsigned char *bytes, uint32_t byte_count,
                                            FontEnginePkView **out_view);
void font_engine_close_pk(FontEnginePkView *view);
FontEngineStatus font_engine_pk_info(const FontEnginePkView *view, FontEnginePkInfo *out_info);
FontEngineStatus font_engine_pk_glyph(const FontEnginePkView *view, uint32_t codepoint,
                                             FontEnginePkGlyphInfo *out_info, unsigned char *pixels,
                                             uint32_t capacity, uint32_t *out_required);

#endif
