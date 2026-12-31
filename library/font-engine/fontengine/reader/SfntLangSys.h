#ifndef FE_SFNT_LANGSYS_H
#define FE_SFNT_LANGSYS_H

#include "fontengine/abi/FontEngineTypes.h"

FontEngineStatus fe_sfnt_langsys_select(const unsigned char *bytes, uint32_t length, uint32_t script_table,
                                            uint32_t requested_tag, uint32_t *out_langsys);
FontEngineStatus fe_sfnt_langsys_select_script(const unsigned char *bytes, uint32_t length,
                                                   uint32_t script_list, uint32_t requested_tag,
                                                   uint32_t *out_script);

#endif
