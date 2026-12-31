#include "fontengine/reader/SfntVariation.h"

#include <stdlib.h>

typedef struct SfntMvarRecord {
    uint32_t value_tag;
    uint16_t outer_index;
    uint16_t inner_index;
} SfntMvarRecord;

struct SfntMvar {
    SfntHvar *store;
    uint16_t record_count;
    SfntMvarRecord *records;
};

static uint16_t mvar_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t mvar_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

FontEngineStatus fe_sfnt_mvar_open(const SfntDirectory *directory, const unsigned char *bytes,
                                       const double *coordinates, uint16_t axis_count, SfntMvar **out_mvar)
{
    const SfntTable *table;
    const unsigned char *table_bytes;
    SfntMvar *mvar;
    uint16_t record_size;
    uint16_t record_count;
    uint32_t store_offset;
    uint32_t index;
    FontEngineStatus status;

    if (directory == 0 || bytes == 0 || out_mvar == 0 || (axis_count != 0u && coordinates == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_mvar = 0;
    if (axis_count == 0u)
        return FONT_ENGINE_OK;
    table = fe_sfnt_directory_find(directory, 0x4d564152u);
    if (table == 0)
        return FONT_ENGINE_OK;
    if (table->length < 12u)
        return FONT_ENGINE_INVALID_FONT;
    table_bytes = bytes + table->offset;
    if (mvar_be16(table_bytes) != 1u || mvar_be16(table_bytes + 2u) != 0u ||
        mvar_be16(table_bytes + 4u) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    record_size = mvar_be16(table_bytes + 6u);
    record_count = mvar_be16(table_bytes + 8u);
    store_offset = mvar_be16(table_bytes + 10u);
    if (record_size == 0u || (uint32_t)record_count > (table->length - 12u) / record_size)
        return FONT_ENGINE_INVALID_FONT;
    if (record_count == 0u)
        return store_offset == 0u ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
    if (record_size < 8u || store_offset < 12u + (uint32_t)record_count * record_size ||
        store_offset >= table->length)
        return FONT_ENGINE_INVALID_FONT;
    mvar = (SfntMvar *)calloc(1u, sizeof(*mvar));
    if (mvar == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    mvar->record_count = record_count;
    mvar->records = (SfntMvarRecord *)calloc(record_count, sizeof(*mvar->records));
    if (mvar->records == 0) {
        fe_sfnt_mvar_close(mvar);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    status = fe_sfnt_item_variation_store_open(table_bytes, table->length, store_offset, coordinates,
                                                axis_count, &mvar->store);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_mvar_close(mvar);
        return status;
    }
    for (index = 0u; index < record_count; ++index) {
        const unsigned char *record = table_bytes + 12u + index * record_size;
        SfntMvarRecord *parsed = &mvar->records[index];
        double validation_delta;
        parsed->value_tag = mvar_be32(record);
        parsed->outer_index = mvar_be16(record + 4u);
        parsed->inner_index = mvar_be16(record + 6u);
        if ((index != 0u && parsed->value_tag <= mvar->records[index - 1u].value_tag) ||
            fe_sfnt_item_variation_store_delta(mvar->store, parsed->outer_index, parsed->inner_index,
                                                &validation_delta) != FONT_ENGINE_OK) {
            fe_sfnt_mvar_close(mvar);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    *out_mvar = mvar;
    return FONT_ENGINE_OK;
}

void fe_sfnt_mvar_close(SfntMvar *mvar)
{
    if (mvar == 0)
        return;
    fe_sfnt_hvar_close(mvar->store);
    free(mvar->records);
    free(mvar);
}

FontEngineStatus fe_sfnt_mvar_delta(const SfntMvar *mvar, uint32_t value_tag, double *out_delta)
{
    uint32_t lower = 0u;
    uint32_t upper;
    if (out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0.0;
    if (mvar == 0)
        return FONT_ENGINE_NOT_FOUND;
    upper = mvar->record_count;
    while (lower < upper) {
        const uint32_t middle = lower + (upper - lower) / 2u;
        if (mvar->records[middle].value_tag < value_tag)
            lower = middle + 1u;
        else
            upper = middle;
    }
    if (lower == mvar->record_count || mvar->records[lower].value_tag != value_tag)
        return FONT_ENGINE_NOT_FOUND;
    return fe_sfnt_item_variation_store_delta(mvar->store, mvar->records[lower].outer_index,
                                               mvar->records[lower].inner_index, out_delta);
}
