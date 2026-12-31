#ifndef FONT_ENGINE_SVG_KERNING_ABI_H
#define FONT_ENGINE_SVG_KERNING_ABI_H

#include "fontengine/abi/FontEngineSvgFontReaderAbi.h"
#include "fontengine/abi/FontEngineExport.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_SVG_KERNING_ABI_VERSION 1u

typedef struct FontEngineSvgKerningAbi {
    uint32_t struct_size;
    uint32_t version;
    FontEngineStatus (*pair)(const FontEngineSvgFontView *view, uint32_t first, uint32_t second,
                                int vertical, double *out_adjustment);
} FontEngineSvgKerningAbi;

FE_FONTENGINE_API const FontEngineSvgKerningAbi *
font_engine_svg_kerning_get_abi(uint32_t requested_version);

#ifdef __cplusplus
}
#endif

#endif
