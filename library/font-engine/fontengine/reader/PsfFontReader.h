#ifndef FE_PSF_FONT_READER_H
#define FE_PSF_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_psf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEnginePsfView **out_view);
void font_engine_close_psf(FontEnginePsfView *view);
FontEngineStatus font_engine_psf_info(const FontEnginePsfView *view,
                                             FontEnginePsfInfo *out_info);
FontEngineStatus font_engine_psf_glyph(const FontEnginePsfView *view, uint32_t codepoint,
                                              FontEnginePsfGlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_psf_find_glyph(const FontEnginePsfView *view, uint32_t codepoint,
                                                   uint32_t *out_glyph_index);
FontEngineStatus font_engine_psf_match_sequence(const FontEnginePsfView *view,
                                                       const uint32_t *text, uint32_t text_length,
                                                       uint32_t *out_glyph_index,
                                                       uint32_t *out_matched_length);
FontEngineStatus font_engine_psf_glyph_index(const FontEnginePsfView *view,
                                                    uint32_t glyph_index,
                                                    FontEnginePsfGlyphInfo *out_info,
                                                    unsigned char *pixels, uint32_t capacity,
                                                    uint32_t *out_required);

#endif
