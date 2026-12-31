#ifndef FE_AMIGA_ANIM_IFF_READER_H
#define FE_AMIGA_ANIM_IFF_READER_H

#include <stdint.h>

#define FE_AMIGA_ANIM_MAX_FRAMES 8192u

typedef struct AmigaAnimChunks {
    uint32_t bmhd_offset, bmhd_length;
    uint32_t anhd_offset, anhd_length;
    uint32_t cmap_offset, cmap_length;
    uint32_t camg_offset, camg_length;
    uint32_t body_offset, body_length;
    uint32_t delta_offset, delta_length;
} AmigaAnimChunks;

int fe_amiga_anim_count_frames(const unsigned char *bytes, uint32_t size, uint32_t *out_count);
int fe_amiga_anim_parse_chunks(const unsigned char *bytes, uint32_t start, uint32_t end,
                                AmigaAnimChunks *chunks);

#endif
