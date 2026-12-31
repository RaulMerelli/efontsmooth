#ifndef FE_AMIGA_ANIM_READER_INTERNAL_H
#define FE_AMIGA_ANIM_READER_INTERNAL_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/abi/FontEngineAmigaStereoAbi.h"
#include "fontengine/reader/AmigaAnimIffReader.h"

typedef struct AmigaAnimFrame {
    uint32_t palette_count;
    uint32_t palette[256];
    FontEngineAmigaAnimStereoFrameInfo stereo;
} AmigaAnimFrame;

struct FontEngineAmigaAnimView {
    const unsigned char *bytes;
    uint32_t byte_count;
    uint32_t frame_count;
    uint32_t width, height, depth, masking, compression, halfbrite, ham;
    uint32_t pixel_count;
    uint32_t stereo;
    AmigaAnimFrame *frames;
    unsigned char *palette_indices;
    unsigned char *coverage;
};

void fe_amiga_anim_record_stereo(FontEngineAmigaAnimView *view, const AmigaAnimChunks *chunks);

#endif
