#ifndef FE_MAC_RESOURCE_FORK_READER_H
#define FE_MAC_RESOURCE_FORK_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_mac_resource_fork(const unsigned char *bytes, uint32_t byte_count,
                                                           FontEngineMacResourceForkView **out_view);
void font_engine_close_mac_resource_fork(FontEngineMacResourceForkView *view);
FontEngineStatus font_engine_mac_resource_fork_info(const FontEngineMacResourceForkView *view,
                                                           FontEngineMacResourceForkInfo *out_info);
FontEngineStatus font_engine_mac_resource_fork_entry(
    const FontEngineMacResourceForkView *view, uint32_t index, FontEngineMacResourceInfo *out_info,
    unsigned char *name, uint32_t name_capacity, unsigned char *payload, uint32_t payload_capacity);

#endif
