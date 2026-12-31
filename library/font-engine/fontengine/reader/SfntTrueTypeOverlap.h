#ifndef FE_SFNT_TRUETYPE_OVERLAP_H
#define FE_SFNT_TRUETYPE_OVERLAP_H

#include "fontengine/reader/SfntDirectory.h"

typedef struct SfntTrueTypeOverlapInfo {
    const unsigned char *loca;
    const unsigned char *glyf;
    uint32_t loca_length;
    uint32_t glyf_length;
    uint32_t glyph_count;
    int long_loca;
} SfntTrueTypeOverlapInfo;

void fe_sfnt_truetype_overlap_init(const SfntDirectory *directory, SfntTrueTypeOverlapInfo *info);
int fe_sfnt_truetype_has_overlap(const SfntTrueTypeOverlapInfo *info, uint32_t glyph_id);

#endif
