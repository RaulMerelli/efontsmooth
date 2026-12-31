#ifndef FONT_ENGINE_WINDOWS_FON_READER_ABI_H
#define FONT_ENGINE_WINDOWS_FON_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineWindowsFonView FontEngineWindowsFonView;

typedef struct FontEngineWindowsFonInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t font_resource_count;
} FontEngineWindowsFonInfo;

typedef struct FontEngineWindowsFonResourceInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t resource_id;
    uint32_t payload_offset;
    uint32_t payload_size;
} FontEngineWindowsFonResourceInfo;

typedef struct FontEngineWindowsFonReaderAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineWindowsFonView **out_view);
    void (*close)(FontEngineWindowsFonView *view);
    FontEngineStatus (*info)(const FontEngineWindowsFonView *view,
                                FontEngineWindowsFonInfo *out_info);
    FontEngineStatus (*font_resource)(const FontEngineWindowsFonView *view, uint32_t index,
                                         FontEngineWindowsFonResourceInfo *out_info);
} FontEngineWindowsFonReaderAbi;

#endif
