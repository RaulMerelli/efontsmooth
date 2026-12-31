#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/reader/SfntOutline.h"

#include <float.h>
#include <string.h>

void font_engine_gpos_plan_set_device_size(const FontEngineFont *font, SfntGposPlan *plan)
{
    double pixels_per_unit, pixel_em, scale;
    if (font == 0 || plan == 0)
        return;
    plan->device_ppem = 0u;
    plan->device_delta_scale = 0.0;
    pixels_per_unit = font->device_pixels_per_unit > 0.0 ? font->device_pixels_per_unit : 1.0;
    pixel_em = font->em_size * pixels_per_unit;
    if (pixel_em <= 0.0 || pixel_em > DBL_MAX || font->face_info.units_per_em <= 0.0)
        return;
    if (pixel_em + 0.5 <= 65535.0)
        plan->device_ppem = (uint16_t)(pixel_em + 0.5);
    scale = font->face_info.units_per_em / pixel_em;
    if (scale > 0.0 && scale <= DBL_MAX)
        plan->device_delta_scale = scale;
}

FontEngineStatus font_engine_script_plan_cache_get(FontEngineFont *font, uint32_t script_tag,
                                                          uint32_t language_tag,
                                                          FontEngineScriptPlanCacheEntry **out_entry)
{
    FontEngineScriptPlanCacheEntry *entry;
    uint32_t index, victim, oldest;
    FontEngineStatus status;
    if (font == 0 || out_entry == 0 || font->source_kind != FONT_ENGINE_SOURCE_SFNT ||
        font->sfnt_view == 0)
        return FONT_ENGINE_UNSUPPORTED;
    for (index = 0u; index < FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY; ++index) {
        entry = &font->script_plan_cache.entries[index];
        if (entry->valid != 0 && entry->script_tag == script_tag && entry->language_tag == language_tag) {
            victim = index;
            goto use_entry;
        }
    }
    victim = FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY;
    for (index = 0u; index < FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY; ++index) {
        if (font->script_plan_cache.entries[index].valid == 0) {
            victim = index;
            break;
        }
    }
    if (victim == FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY) {
        victim = 0u;
        oldest = font->script_plan_cache.entries[0].last_used;
        for (index = 1u; index < FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY; ++index) {
            if (font->script_plan_cache.entries[index].last_used < oldest) {
                oldest = font->script_plan_cache.entries[index].last_used;
                victim = index;
            }
        }
    }
    entry = &font->script_plan_cache.entries[victim];
    if (entry->valid != 0) {
        fe_sfnt_gsub_plan_dispose(&entry->gsub);
        fe_sfnt_gpos_plan_dispose(&entry->gpos);
    }
    memset(entry, 0, sizeof(*entry));
    status = font_engine_sfnt_view_gsub_plan_init(font->sfnt_view, script_tag, language_tag, &entry->gsub);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_gsub_plan_dispose(&entry->gsub);
        return status;
    }
    status = font_engine_sfnt_view_gpos_plan_init(font->sfnt_view, script_tag, language_tag, &entry->gpos);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_gsub_plan_dispose(&entry->gsub);
        fe_sfnt_gpos_plan_dispose(&entry->gpos);
        return status;
    }
    font_engine_gpos_plan_set_device_size(font, &entry->gpos);
    entry->script_tag = script_tag;
    entry->language_tag = language_tag;
    entry->gsub_status = FONT_ENGINE_OK;
    entry->gpos_status = FONT_ENGINE_OK;
    entry->valid = 1;
use_entry:
    if (font->script_plan_cache.age == 0xffffffffu) {
        for (index = 0u; index < FONT_ENGINE_SCRIPT_PLAN_CACHE_CAPACITY; ++index)
            font->script_plan_cache.entries[index].last_used = 0u;
        font->script_plan_cache.age = 0u;
    }
    entry->last_used = ++font->script_plan_cache.age;
    *out_entry = entry;
    return FONT_ENGINE_OK;
}
