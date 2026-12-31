#ifndef FE_TYPE1_FONT_READER_H
#define FE_TYPE1_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_type1(const unsigned char *bytes, uint32_t byte_count,
                                               FontEngineType1View **out_view);
FontEngineStatus font_engine_open_type1_instance(const unsigned char *bytes, uint32_t byte_count,
    const FontEngineVariationAxis *axes, uint32_t axis_count, FontEngineType1View **out_view);
void font_engine_close_type1(FontEngineType1View *view);
FontEngineStatus font_engine_type1_info(const FontEngineType1View *view,
                                                FontEngineType1Info *out_info);
FontEngineStatus font_engine_type1_glyph(const FontEngineType1View *view, uint32_t index,
                                                 FontEngineType1GlyphInfo *out_info);
FontEngineStatus font_engine_type1_glyph_outline(const FontEngineType1View *view, uint32_t index,
                                                         FontEngineOutlineCommand *commands,
                                                         uint32_t capacity, uint32_t *out_required);

#endif
