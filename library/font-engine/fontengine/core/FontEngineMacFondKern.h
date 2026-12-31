#ifndef FONT_ENGINE_MAC_FOND_KERN_H
#define FONT_ENGINE_MAC_FOND_KERN_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_load_mac_fond_kern(FontEngineFont *font,
                                                       const FontEngineCachedFace *cached);
FontEngineStatus font_engine_mac_fond_associate(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       const FontEngineMacResourceForkView *fork,
                                                       uint32_t resource_count,
                                                       FontEngineCachedFace *faces, uint32_t face_count);
double font_engine_mac_fond_kern(const FontEngineFont *font, uint32_t first, uint32_t second);

#endif
