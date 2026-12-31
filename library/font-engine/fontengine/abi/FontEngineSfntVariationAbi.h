#ifndef FONT_ENGINE_SFNT_VARIATION_ABI_H
#define FONT_ENGINE_SFNT_VARIATION_ABI_H

#include "fontengine/abi/FontEngineReaderAbi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_SFNT_VARIATION_ABI_VERSION 1u

typedef struct FontEngineSfntVariationAbi {
    uint32_t struct_size;
    uint32_t version;
    /* HVAR right and VVAR bottom side-bearing deltas use font design units. */
    FontEngineStatus (*hvar_rsb_delta)(const FontEngineSfntView *view, uint32_t glyph_id,
                                          double *out_delta);
    FontEngineStatus (*vvar_bsb_delta)(const FontEngineSfntView *view, uint32_t glyph_id,
                                          double *out_delta);
} FontEngineSfntVariationAbi;

FE_FONTENGINE_API const FontEngineSfntVariationAbi *
font_engine_sfnt_variation_get_abi(uint32_t requested_version);

#ifdef __cplusplus
}
#endif

#endif
