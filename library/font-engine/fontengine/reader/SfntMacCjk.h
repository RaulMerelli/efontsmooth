#ifndef FE_SFNT_MAC_CJK_H
#define FE_SFNT_MAC_CJK_H

#include "fontengine/reader/SfntFontInfo.h"
#include <stdint.h>

typedef struct SfntMacCjkTable {
    const uint32_t *decode;
    uint32_t decode_count;
    const uint32_t *encode;
    uint32_t encode_count;
    const uint32_t *sequences;
    uint32_t sequence_count;
    const uint32_t *sequence_data;
    const uint32_t *sequence_index;
} SfntMacCjkTable;

extern const SfntMacCjkTable fe_sfnt_mac_japanese, fe_sfnt_mac_chintrad;
extern const SfntMacCjkTable fe_sfnt_mac_korean, fe_sfnt_mac_chinsimp;

int fe_sfnt_mac_cjk_encoding(uint32_t encoding);
uint32_t fe_sfnt_mac_cjk_encode(uint32_t encoding, uint32_t scalar);
uint32_t fe_sfnt_mac_cjk_sequence(uint32_t encoding, const uint32_t *text, uint32_t length,
                                     uint32_t max_length, uint32_t *consumed);
int fe_sfnt_cmap_mac_sequence(const SfntDirectory *directory, const SfntFontInfo *info,
                                 const uint32_t *text, uint32_t length, uint32_t *consumed, uint32_t *glyph);
void fe_sfnt_cmap_mac_analysis(const SfntDirectory *directory, const SfntFontInfo *info,
                                const uint32_t *text, uint32_t length, uint32_t *analysis);
uint32_t fe_sfnt_mac_cjk_decode(uint32_t encoding, uint32_t code, uint16_t *out, uint32_t capacity);

#endif
