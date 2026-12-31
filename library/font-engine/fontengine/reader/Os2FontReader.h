#ifndef FE_OS2_FONT_READER_H
#define FE_OS2_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_os2(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineOs2View **out_view);
void font_engine_close_os2(FontEngineOs2View *view);
FontEngineStatus font_engine_os2_info(const FontEngineOs2View *view,
                                             FontEngineOs2Info *out_info);
FontEngineStatus font_engine_os2_glyph(const FontEngineOs2View *view, uint32_t index,
                                              FontEngineOs2GlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_os2_outline(const FontEngineOs2View *view, uint32_t index,
                                                FontEngineOutlineCommand *commands, uint32_t capacity,
                                                uint32_t *out_required, int32_t *out_advance);

#endif
