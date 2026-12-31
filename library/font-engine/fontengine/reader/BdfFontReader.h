#ifndef FE_BDF_FONT_READER_H
#define FE_BDF_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_bdf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineBdfView **out_view);
void font_engine_close_bdf(FontEngineBdfView *view);
FontEngineStatus font_engine_bdf_info(const FontEngineBdfView *view,
                                             FontEngineBdfInfo *out_info);
FontEngineStatus font_engine_bdf_glyph(const FontEngineBdfView *view, uint32_t codepoint,
                                              FontEngineBdfGlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_bdf_glyph_at(const FontEngineBdfView *view, uint32_t index,
                                                 FontEngineBdfGlyphInfo *out_info, unsigned char *pixels,
                                                 uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_bdf_find_glyph(const FontEngineBdfView *view, uint32_t codepoint,
                                                  uint32_t *out_glyph_id);

#endif
