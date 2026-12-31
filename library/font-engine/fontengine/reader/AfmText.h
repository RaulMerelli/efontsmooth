#ifndef FE_AFM_TEXT_H
#define FE_AFM_TEXT_H

#include "fontengine/abi/FontEngineTypes.h"

void fe_afm_trim_span(const unsigned char *bytes, uint32_t *start, uint32_t *length);
int fe_afm_parse_number(const unsigned char *bytes, uint32_t length, double *out_value);
int fe_afm_parse_integer(const unsigned char *bytes, uint32_t length, int32_t minimum, uint32_t maximum,
                          int32_t *out_value);
int fe_afm_parse_hex_code(const unsigned char *bytes, uint32_t length, int32_t *out_value);

#endif
