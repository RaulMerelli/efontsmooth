#ifndef FONT_ENGINE_MAC_CONTAINER_H
#define FONT_ENGINE_MAC_CONTAINER_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_mac_container_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                                const FontEngineReaderAbi *reader,
                                                                uint32_t *out_count,
                                                                FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_mac_binhex_fork(const unsigned char *bytes, uint32_t size,
                                                   unsigned char **out_fork, uint32_t *out_size);

#endif
