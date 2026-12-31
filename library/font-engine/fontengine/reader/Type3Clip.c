#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <string.h>

/* Clips persist across graphics saves. The execution owns every snapshot. */
int fe_type3_clip_path(PsExecution *state, uint32_t opcode)
{
    PsClip *clip;
    uint32_t depth = state->state.clip == 0 ? 1u : state->state.clip->depth + 1u;
    if (depth > 64u || state->clip_count >= 4096u ||
        state->current_path_count > 100000u - state->clip_commands)
        return 0;
    clip = (PsClip *)calloc(1u, sizeof(*clip));
    if (clip == 0) return 0;
    if (state->current_path_count != 0u) {
        clip->commands = (FontEngineVectorCommand *)malloc(
            (size_t)state->current_path_count * sizeof(*clip->commands));
        if (clip->commands == 0) { free(clip); return 0; }
        memcpy(clip->commands, state->current_path,
               (size_t)state->current_path_count * sizeof(*clip->commands));
    }
    clip->previous = state->state.clip;
    clip->count = state->current_path_count;
    clip->depth = depth;
    clip->opcode = opcode;
    clip->allocated_next = state->allocated_clips;
    state->allocated_clips = clip;
    state->state.clip = clip;
    ++state->clip_count;
    state->clip_commands += clip->count;
    return 1;
}
