#ifndef FE_WINDOWS_FNT_READER_H
#define FE_WINDOWS_FNT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_windows_fnt(const unsigned char *bytes, uint32_t byte_count,
                                                     FontEngineWindowsFntView **out_view);
void font_engine_close_windows_fnt(FontEngineWindowsFntView *view);
FontEngineStatus font_engine_windows_fnt_info(const FontEngineWindowsFntView *view,
                                                     FontEngineWindowsFntInfo *out_info);
FontEngineStatus font_engine_windows_fnt_glyph(const FontEngineWindowsFntView *view,
                                                      uint32_t codepoint,
                                                      FontEngineWindowsFntGlyphInfo *out_info,
                                                      unsigned char *pixels, uint32_t capacity,
                                                      uint32_t *out_required);
FontEngineStatus font_engine_windows_fnt_glyph_rgba(
    const FontEngineWindowsFntView *view, uint32_t codepoint, FontEngineWindowsFntGlyphInfo *out_info,
    unsigned char *pixels, uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_windows_fnt_vector_outline(const FontEngineWindowsFntView *view,
                                                               uint32_t codepoint,
                                                               FontEngineOutlineCommand *commands,
                                                               uint32_t capacity, uint32_t *out_required,
                                                               int32_t *out_advance);

#endif
