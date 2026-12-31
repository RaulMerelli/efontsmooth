#ifndef FONT_ENGINE_AMIGA_STEREO_ABI_H
#define FONT_ENGINE_AMIGA_STEREO_ABI_H

#include "fontengine/abi/FontEngineReaderAbi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_AMIGA_STEREO_ABI_VERSION 1u
#define FE_AMIGA_ANIM_NO_FRAME UINT32_MAX

enum {
    FE_AMIGA_ANIM_EYE_UNSPECIFIED = 0u,
    FE_AMIGA_ANIM_EYE_LEFT = 1u,
    FE_AMIGA_ANIM_EYE_RIGHT = 2u
};

/* Raw ANHD timing is in 1/60-second ticks. The first BODY may have no ANHD.
   A missing reference or pair is FE_AMIGA_ANIM_NO_FRAME. Eye and pair are
   assigned only for a stream whose delta frames all use stereo operation 6. */
typedef struct FontEngineAmigaAnimStereoFrameInfo {
    uint32_t struct_size, version;
    uint32_t index, operation, interleave, has_anhd;
    uint32_t absolute_ticks, relative_ticks;
    uint32_t reference_frame, eye, pair_index;
} FontEngineAmigaAnimStereoFrameInfo;

typedef struct FontEngineAmigaAnimStereoPair {
    uint32_t struct_size, version;
    uint32_t index, left_frame, right_frame;
} FontEngineAmigaAnimStereoPair;

typedef struct FontEngineAmigaStereoAbi {
    uint32_t struct_size, version;
    FontEngineStatus (*frame_info)(const FontEngineAmigaAnimView *view, uint32_t index,
                                     FontEngineAmigaAnimStereoFrameInfo *out_info);
    FontEngineStatus (*pair)(const FontEngineAmigaAnimView *view, uint32_t index,
                               FontEngineAmigaAnimStereoPair *out_pair);
} FontEngineAmigaStereoAbi;

FE_FONTENGINE_API const FontEngineAmigaStereoAbi *
font_engine_amiga_stereo_get_abi(uint32_t requested_version);

#ifdef __cplusplus
}
#endif
#endif
