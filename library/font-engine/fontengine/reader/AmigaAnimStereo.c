#include "fontengine/reader/AmigaAnimReaderInternal.h"

#include <string.h>

static uint32_t read_ticks(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

void fe_amiga_anim_record_stereo(FontEngineAmigaAnimView *view, const AmigaAnimChunks *chunks)
{
    uint32_t i;
    uint32_t has_stereo = 0u;
    view->stereo = 1u;
    for (i = 1u; i < view->frame_count; ++i) {
        uint32_t op = chunks[i].anhd_length == 40u ? view->bytes[chunks[i].anhd_offset] : 256u;
        if (op == 6u)
            has_stereo = 1u;
        else if (op != 0u)
            view->stereo = 0u;
    }
    view->stereo &= has_stereo;
    for (i = 0u; i < view->frame_count; ++i) {
        FontEngineAmigaAnimStereoFrameInfo *info = &view->frames[i].stereo;
        const unsigned char *header = view->bytes + chunks[i].anhd_offset;
        uint32_t back = 0u;
        info->struct_size = sizeof(*info);
        info->version = FONT_ENGINE_AMIGA_STEREO_ABI_VERSION;
        info->index = i;
        info->has_anhd = chunks[i].anhd_length == 40u;
        if (info->has_anhd) {
            info->operation = header[0];
            info->interleave = header[18];
            info->absolute_ticks = read_ticks(header + 10u);
            info->relative_ticks = read_ticks(header + 14u);
        }
        info->reference_frame = FE_AMIGA_ANIM_NO_FRAME;
        info->pair_index = FE_AMIGA_ANIM_NO_FRAME;
        if (i != 0u && info->operation != 0u) {
            back = info->operation == 6u ? 4u : info->interleave;
            if (back == 0u)
                back = 2u;
            info->reference_frame = i > back ? i - back : 0u;
        }
        if (view->stereo) {
            info->eye = (i & 1u) ? FE_AMIGA_ANIM_EYE_RIGHT : FE_AMIGA_ANIM_EYE_LEFT;
            info->pair_index = i / 2u;
        }
    }
}

static FontEngineStatus frame_info(const FontEngineAmigaAnimView *view, uint32_t index,
                                      FontEngineAmigaAnimStereoFrameInfo *out)
{
    if (view == 0 || out == 0 || out->struct_size < sizeof(*out))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->frame_count)
        return FONT_ENGINE_NOT_FOUND;
    *out = view->frames[index].stereo;
    return FONT_ENGINE_OK;
}

static FontEngineStatus pair(const FontEngineAmigaAnimView *view, uint32_t index,
                               FontEngineAmigaAnimStereoPair *out)
{
    FontEngineAmigaAnimStereoPair result;
    if (view == 0 || out == 0 || out->struct_size < sizeof(*out))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!view->stereo)
        return FONT_ENGINE_UNSUPPORTED;
    if (index >= (view->frame_count + 1u) / 2u)
        return FONT_ENGINE_NOT_FOUND;
    memset(&result, 0, sizeof(result));
    result.struct_size = sizeof(result);
    result.version = FONT_ENGINE_AMIGA_STEREO_ABI_VERSION;
    result.index = index;
    result.left_frame = index * 2u;
    result.right_frame = result.left_frame + 1u < view->frame_count ? result.left_frame + 1u
                                                                   : FE_AMIGA_ANIM_NO_FRAME;
    *out = result;
    return FONT_ENGINE_OK;
}

const FontEngineAmigaStereoAbi *font_engine_amiga_stereo_get_abi(uint32_t requested_version)
{
    static const FontEngineAmigaStereoAbi abi = {
        sizeof(FontEngineAmigaStereoAbi), FONT_ENGINE_AMIGA_STEREO_ABI_VERSION, frame_info, pair};
    return requested_version == FONT_ENGINE_AMIGA_STEREO_ABI_VERSION ? &abi : 0;
}
