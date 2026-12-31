#ifndef FE_BDF_KOI8_H
#define FE_BDF_KOI8_H

#include <stdint.h>

#define FE_BDF_KOI8_R 0x30001u
#define FE_BDF_KOI8_U 0x30002u

uint32_t fe_bdf_koi8_unicode(uint32_t code_page, uint32_t code);

#endif
