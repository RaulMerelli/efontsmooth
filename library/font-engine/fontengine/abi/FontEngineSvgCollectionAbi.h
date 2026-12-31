#ifndef FONT_ENGINE_SVG_COLLECTION_ABI_H
#define FONT_ENGINE_SVG_COLLECTION_ABI_H

#include "fontengine/abi/FontEngineSvgFontReaderAbi.h"
#include "fontengine/abi/FontEngineExport.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_SVG_COLLECTION_ABI_VERSION 1u

typedef struct FontEngineSvgCollectionAbi {
    uint32_t struct_size;
    uint32_t version;
    /* Font indices follow document order. The input is consumed during the call. */
    FontEngineStatus (*count)(const unsigned char *bytes, uint32_t length, uint32_t *out_count);
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t length, uint32_t index,
                               FontEngineSvgFontView **out_view);
} FontEngineSvgCollectionAbi;

FE_FONTENGINE_API const FontEngineSvgCollectionAbi *font_engine_svg_collection_get_abi(uint32_t version);

#ifdef __cplusplus
}
#endif

#endif
