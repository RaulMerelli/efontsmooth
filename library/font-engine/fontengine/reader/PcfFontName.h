#ifndef FE_PCF_FONT_NAME_H
#define FE_PCF_FONT_NAME_H

#include "fontengine/abi/FontEngineReaderAbi.h"

int fe_pcf_parse_name(const unsigned char *data, uint32_t size, uint32_t format,
                       unsigned char *out_name, uint32_t capacity, uint32_t *out_length, uint32_t *out_code_page);

#endif
