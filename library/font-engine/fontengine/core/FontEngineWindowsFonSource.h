#ifndef FONT_ENGINE_WINDOWS_FON_SOURCE_H
#define FONT_ENGINE_WINDOWS_FON_SOURCE_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_windows_fon_source_faces(
    const unsigned char *bytes, uint32_t byte_count, const FontEngineReaderAbi *reader,
    uint32_t *out_count, FontEngineCachedFace **out_faces);

#endif
