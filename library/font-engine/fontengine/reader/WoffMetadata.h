#ifndef FE_WOFF_METADATA_H
#define FE_WOFF_METADATA_H

#include "fontengine/abi/FontEngineTypes.h"
#include "fontengine/abi/FontEngineWoffAbi.h"

#define FE_WOFF_METADATA_MAX_BYTES (16u * 1024u * 1024u)

int fe_woff_metadata_xml_valid(const unsigned char *bytes, uint32_t length);
FontEngineStatus fe_woff_read_block(const unsigned char *source, uint32_t source_size,
                                        FontEngineWoffBlock block, unsigned char *buffer,
                                        uint32_t capacity, uint32_t *out_required);
#endif
