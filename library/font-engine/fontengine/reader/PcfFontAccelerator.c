#include "fontengine/reader/PcfFontReaderInternal.h"

#define PCF_ACCEL_W_INKBOUNDS 0x00000100u

static uint16_t read16(const unsigned char *bytes, int big_endian)
{
    return big_endian ? (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1])
                      : (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t read32(const unsigned char *bytes, int big_endian)
{
    if (big_endian)
        return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static void read_bounds(const unsigned char *data, int big_endian, FontEnginePcfBounds *bounds)
{
    bounds->left = (int16_t)read16(data, big_endian);
    bounds->right = (int16_t)read16(data + 2u, big_endian);
    bounds->advance = (int16_t)read16(data + 4u, big_endian);
    bounds->ascent = (int16_t)read16(data + 6u, big_endian);
    bounds->descent = (int16_t)read16(data + 8u, big_endian);
    bounds->attributes = read16(data + 10u, big_endian);
}

int fe_pcf_read_accelerator(const unsigned char *data, uint32_t size, uint32_t table_type,
                             uint32_t format, PcfAccelerator *accelerator)
{
    uint32_t index, required_size;
    int big_endian;
    int32_t ascent, descent;

    if (data == 0 || accelerator == 0 || (format & ~0x13fu) != 0u)
        return 0;
    required_size = (format & 0xffffff00u) == PCF_ACCEL_W_INKBOUNDS ? 72u : 48u;
    if (size < required_size)
        return 0;
    for (index = 4u; index < 11u; ++index)
        if (data[index] > 1u)
            return 0;
    big_endian = (format & 4u) != 0u;
    ascent = (int32_t)read32(data + 12u, big_endian);
    descent = (int32_t)read32(data + 16u, big_endian);
    if (ascent < 0 || descent < 0 || ascent > 4096 || descent > 4096)
        return 0;
    accelerator->table_type = table_type;
    accelerator->format = format;
    for (index = 4u; index < 11u; ++index)
        accelerator->flags |= (uint32_t)data[index] << (index - 4u);
    accelerator->has_ink_bounds = (format & 0xffffff00u) == PCF_ACCEL_W_INKBOUNDS;
    accelerator->max_overlap = (int32_t)read32(data + 20u, big_endian);
    accelerator->ascent = ascent;
    accelerator->descent = descent;
    read_bounds(data + 24u, big_endian, &accelerator->min_bounds);
    read_bounds(data + 36u, big_endian, &accelerator->max_bounds);
    if (accelerator->has_ink_bounds) {
        read_bounds(data + 48u, big_endian, &accelerator->ink_min_bounds);
        read_bounds(data + 60u, big_endian, &accelerator->ink_max_bounds);
    } else {
        accelerator->ink_min_bounds = accelerator->min_bounds;
        accelerator->ink_max_bounds = accelerator->max_bounds;
    }
    return 1;
}
