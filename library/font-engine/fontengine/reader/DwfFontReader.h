#ifndef FE_DWF_FONT_READER_H
#define FE_DWF_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_dwf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineDwfView **out_view);
void font_engine_close_dwf(FontEngineDwfView *view);
FontEngineStatus font_engine_dwf_info(const FontEngineDwfView *view,
                                             FontEngineDwfInfo *out_info);
FontEngineStatus font_engine_dwf_glyph(const FontEngineDwfView *view, uint32_t index,
                                              FontEngineDwfGlyphInfo *out_info, unsigned char *coverage,
                                              uint32_t capacity, uint32_t *out_required);

#endif
