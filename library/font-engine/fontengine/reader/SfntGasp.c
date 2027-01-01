#include "fontengine/reader/SfntGasp.h"

#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <math.h>

static uint16_t gasp_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t gasp_tag(unsigned char digit)
{
    return 0x67737000u | (uint32_t)digit;
}

static FontEngineStatus gasp_read(const SfntDirectory *directory, uint16_t *out_version,
                                     uint16_t *out_count, const unsigned char **out_table)
{
    const SfntTable *table;
    const unsigned char *bytes;
    uint16_t version, count;
    uint32_t index, previous = 0u;
    if (directory == 0 || out_version == 0 || out_count == 0 || out_table == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    table = fe_sfnt_directory_find(directory, 0x67617370u);
    if (table == 0)
        return FONT_ENGINE_NOT_FOUND;
    if (table->length < 4u)
        return FONT_ENGINE_INVALID_FONT;
    bytes = directory->bytes + table->offset;
    version = gasp_be16(bytes);
    count = gasp_be16(bytes + 2u);
    if (version > 1u || count == 0u || count > (table->length - 4u) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const uint16_t maximum = gasp_be16(bytes + 4u + index * 4u);
        const uint16_t behavior = gasp_be16(bytes + 6u + index * 4u);
        const uint16_t allowed = version == 0u ? 0x0003u : 0x000fu;
        /* Some Windows 98 fonts end a version-zero table with an empty
           record. Keep the preceding ranges and leave larger sizes unset. */
        if (version == 0u && index > 0u && index + 1u == count &&
            maximum == 0u && behavior == 0u) {
            *out_version = version;
            *out_count = (uint16_t)index;
            *out_table = bytes;
            return FONT_ENGINE_OK;
        }
        if ((index != 0u && maximum <= previous) || (behavior & (uint16_t)~allowed) != 0u)
            return FONT_ENGINE_INVALID_FONT;
        previous = maximum;
    }
    if (previous != 0xffffu)
        return FONT_ENGINE_INVALID_FONT;
    *out_version = version;
    *out_count = count;
    *out_table = bytes;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gasp_validate(const SfntDirectory *directory)
{
    uint16_t version, count;
    const unsigned char *table;
    FontEngineStatus status = gasp_read(directory, &version, &count, &table);
    (void)version;
    (void)count;
    (void)table;
    return status == FONT_ENGINE_NOT_FOUND ? FONT_ENGINE_OK : status;
}

FontEngineStatus font_engine_sfnt_gasp_behavior(const FontEngineSfntView *view, double ppem,
                                                       uint16_t *out_behavior, uint16_t *out_version)
{
    uint16_t version, count;
    const unsigned char *table;
    uint32_t index, previous_maximum = 0u;
    uint32_t ppem_integer;
    FontEngineStatus status;
    if (view == 0 || out_behavior == 0 || out_version == 0 || !(ppem >= 0.0) || ppem > 65535.0 ||
        ppem != ppem)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_behavior = 0u;
    status = gasp_read(&view->directory, &version, &count, &table);
    if (status != FONT_ENGINE_OK)
        return status;
    ppem_integer = (uint32_t)floor(ppem + 0.5);
    if (ppem_integer > 65535u)
        ppem_integer = 65535u;
    for (index = 0u; index < count; ++index) {
        uint32_t maximum = gasp_be16(table + 4u + index * 4u);
        const uint16_t behavior = gasp_be16(table + 6u + index * 4u);
        double delta = 0.0;
        if (index + 1u < count && index < 10u) {
            const FontEngineStatus delta_status =
                font_engine_sfnt_mvar_delta(view, gasp_tag((unsigned char)('0' + index)), &delta);
            if (delta_status != FONT_ENGINE_OK && delta_status != FONT_ENGINE_NOT_FOUND)
                return delta_status;
            if (delta_status == FONT_ENGINE_OK) {
                const double rounded = delta < 0.0 ? ceil(delta - 0.5) : floor(delta + 0.5);
                if (rounded < -(double)maximum || rounded > (double)(65535u - maximum))
                    return FONT_ENGINE_INVALID_FONT;
                maximum = (uint32_t)((int32_t)maximum + (int32_t)rounded);
            }
        }
        if (index != 0u) {
            if (maximum <= previous_maximum)
                return FONT_ENGINE_INVALID_FONT;
        }
        previous_maximum = maximum;
        if (ppem_integer <= maximum) {
            *out_behavior = behavior;
            *out_version = version;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}
