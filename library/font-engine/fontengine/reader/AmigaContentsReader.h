#ifndef FE_AMIGA_CONTENTS_READER_H
#define FE_AMIGA_CONTENTS_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_amiga_contents(const unsigned char *bytes, uint32_t byte_count,
                                                        FontEngineAmigaContentsView **out_view);
void font_engine_close_amiga_contents(FontEngineAmigaContentsView *view);
FontEngineStatus font_engine_amiga_contents_info(const FontEngineAmigaContentsView *view,
                                                        FontEngineAmigaContentsInfo *out_info);
FontEngineStatus font_engine_amiga_contents_strike(const FontEngineAmigaContentsView *view,
                                                          uint32_t index,
                                                          FontEngineAmigaStrikeInfo *out_info);

#endif
