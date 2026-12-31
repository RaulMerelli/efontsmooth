#ifndef FE_SFNT_LEGACY_CODEPAGE_H
#define FE_SFNT_LEGACY_CODEPAGE_H

#include <stdint.h>

typedef struct SfntLegacyCodepage {
    const uint32_t *decode;
    uint32_t decode_count;
    const uint32_t *encode;
    uint32_t encode_count;
} SfntLegacyCodepage;

extern const SfntLegacyCodepage fe_sfnt_cp932, fe_sfnt_cp936, fe_sfnt_cp949;
extern const SfntLegacyCodepage fe_sfnt_cp950, fe_sfnt_cp1361;

uint32_t fe_sfnt_legacy_decode(uint32_t codepage, uint32_t code);
uint32_t fe_sfnt_legacy_encode(uint32_t codepage, uint32_t scalar);

#endif
