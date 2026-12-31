#ifndef FE_MAC_FOND_READER_H
#define FE_MAC_FOND_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_mac_fond(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineMacFondView **out_view);
void font_engine_close_mac_fond(FontEngineMacFondView *view);
FontEngineStatus font_engine_mac_fond_info(const FontEngineMacFondView *view,
                                                  FontEngineMacFondInfo *out_info);
FontEngineStatus font_engine_mac_fond_association(const FontEngineMacFondView *view, uint32_t index,
                                                         FontEngineMacFondAssociation *out_info);
FontEngineStatus font_engine_mac_fond_width_entry(const FontEngineMacFondView *view, uint32_t index,
                                                         FontEngineMacFondWidthInfo *out_info,
                                                         uint16_t *widths, uint32_t capacity,
                                                         uint32_t *out_required);
FontEngineStatus font_engine_mac_fond_kern_entry(const FontEngineMacFondView *view, uint32_t index,
                                                        FontEngineMacFondKernInfo *out_info,
                                                        FontEngineMacFondKernPair *pairs,
                                                        uint32_t capacity, uint32_t *out_required);

#endif
