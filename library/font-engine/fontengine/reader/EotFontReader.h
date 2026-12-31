#ifndef FE_EOT_FONT_READER_H
#define FE_EOT_FONT_READER_H

#include "fontengine/abi/FontEngineEotReaderAbi.h"

FontEngineStatus font_engine_open_eot(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineEotView **out_view);
void font_engine_close_eot(FontEngineEotView *view);
FontEngineStatus font_engine_eot_info(const FontEngineEotView *view,
                                             FontEngineEotInfo *out_info);

#endif
