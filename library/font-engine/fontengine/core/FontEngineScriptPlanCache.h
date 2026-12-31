#ifndef FONT_ENGINE_SCRIPT_PLAN_CACHE_H
#define FONT_ENGINE_SCRIPT_PLAN_CACHE_H

#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGsub.h"

#define FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY 4u

typedef struct FontEngineScriptPlanCacheEntry {
    uint32_t script_tag;
    uint32_t language_tag;
    uint32_t last_used;
    int valid;
    FontEngineStatus gsub_status;
    FontEngineStatus gpos_status;
    SfntGsubPlan gsub;
    SfntGposPlan gpos;
} FontEngineScriptPlanCacheEntry;

typedef struct FontEngineScriptPlanCache {
    uint32_t age;
    FontEngineScriptPlanCacheEntry entries[FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY];
} FontEngineScriptPlanCache;

FontEngineStatus font_engine_script_plan_cache_get(FontEngineFont *font, uint32_t script_tag,
                                                          uint32_t language_tag,
                                                          FontEngineScriptPlanCacheEntry **out_entry);
void font_engine_gpos_plan_set_device_size(const FontEngineFont *font, SfntGposPlan *plan);

#endif
