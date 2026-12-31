#ifndef FE_PCF_FONT_READER_H
#define FE_PCF_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_pcf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEnginePcfView **out_view);
void font_engine_close_pcf(FontEnginePcfView *view);
FontEngineStatus font_engine_pcf_info(const FontEnginePcfView *view,
                                             FontEnginePcfInfo *out_info);
FontEngineStatus font_engine_pcf_glyph(const FontEnginePcfView *view, uint32_t codepoint,
                                              FontEnginePcfGlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required);

#endif
