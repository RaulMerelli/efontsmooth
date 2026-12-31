#ifndef FE_WINDOWS_FON_READER_H
#define FE_WINDOWS_FON_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_windows_fon_open(const unsigned char *bytes, uint32_t byte_count,
                                                     FontEngineWindowsFonView **out_view);
void font_engine_windows_fon_close(FontEngineWindowsFonView *view);
FontEngineStatus font_engine_windows_fon_info(const FontEngineWindowsFonView *view,
                                                     FontEngineWindowsFonInfo *out_info);
FontEngineStatus font_engine_windows_fon_resource(
    const FontEngineWindowsFonView *view, uint32_t index,
    FontEngineWindowsFonResourceInfo *out_info);

#endif
