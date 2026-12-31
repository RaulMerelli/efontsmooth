#ifndef FE_BDF_CJK_H
#define FE_BDF_CJK_H

#include <stdint.h>

#define FE_BDF_JIS0201 0x20001u
#define FE_BDF_JIS0208 0x20002u
#define FE_BDF_GB2312  0x20003u
#define FE_BDF_KSC5601 0x20004u
#define FE_BDF_CJK_GRID_SIZE (94u * 94u)

extern const uint16_t fe_bdf_jis0208[FE_BDF_CJK_GRID_SIZE];
extern const uint16_t fe_bdf_gb2312[FE_BDF_CJK_GRID_SIZE];
extern const uint16_t fe_bdf_ksc5601[FE_BDF_CJK_GRID_SIZE];

int fe_bdf_is_cjk(uint32_t code_page);
uint32_t fe_bdf_cjk_unicode(uint32_t code_page, uint32_t code);
uint32_t fe_bdf_xlfd_codepage(const unsigned char *name, uint32_t length);

#endif
