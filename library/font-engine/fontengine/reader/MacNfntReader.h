#ifndef FE_MAC_NFNT_READER_H
#define FE_MAC_NFNT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_mac_nfnt(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineMacNfntView **out_view);
FontEngineStatus font_engine_open_mac_nfnt_with_color_table(
    const unsigned char *bytes, uint32_t byte_count, const unsigned char *color_table_bytes,
    uint32_t color_table_byte_count, FontEngineMacNfntView **out_view);
void font_engine_close_mac_nfnt(FontEngineMacNfntView *view);
FontEngineStatus font_engine_mac_nfnt_info(const FontEngineMacNfntView *view,
                                                  FontEngineMacNfntInfo *out_info);
FontEngineStatus font_engine_mac_nfnt_glyph(const FontEngineMacNfntView *view, uint32_t index,
                                                   FontEngineMacNfntGlyphInfo *out_info,
                                                   unsigned char *pixels, uint32_t capacity,
                                                   uint32_t *out_required);
FontEngineStatus font_engine_mac_nfnt_color_table(const FontEngineMacNfntView *view,
                                                        uint32_t *rgba, uint32_t rgba_capacity,
                                                        unsigned char *present, uint32_t present_capacity,
                                                        uint32_t *out_count);

#endif
