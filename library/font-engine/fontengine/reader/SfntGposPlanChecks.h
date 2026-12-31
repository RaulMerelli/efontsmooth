#ifndef FE_SFNT_GPOS_PLAN_CHECKS_H
#define FE_SFNT_GPOS_PLAN_CHECKS_H

#include "fontengine/reader/SfntGpos.h"

FontEngineStatus fe_sfnt_gpos_selected_lookups_have_context(const SfntGposPlan *plan,
    const uint16_t *indices, uint16_t count, uint16_t *active);
FontEngineStatus fe_sfnt_gpos_selected_lookups_have_single_position(const SfntGposPlan *plan,
    const uint16_t *indices, uint16_t count, uint16_t *active);

#endif
