#include "fontengine/reader/CffOutlineInternal.h"

#include <math.h>

#define CFF_COORD_LIMIT 10000000.0

static uint16_t be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

int fe_cff_charstring_number(const unsigned char *bytes, uint32_t length, uint32_t *position, double *value)
{
    unsigned char code;
    if (*position >= length)
        return 0;
    code = bytes[(*position)++];
    if (code >= 32u && code <= 246u)
        *value = (double)((int)code - 139);
    else if (code >= 247u && code <= 250u) {
        if (*position >= length)
            return 0;
        *value = (double)(((int)code - 247) * 256 + bytes[(*position)++] + 108);
    } else if (code >= 251u && code <= 254u) {
        if (*position >= length)
            return 0;
        *value = (double)(-(((int)code - 251) * 256 + bytes[(*position)++] + 108));
    } else if (code == 28u) {
        uint16_t raw;
        if (length - *position < 2u)
            return 0;
        raw = be16(bytes + *position);
        *value = (raw & 0x8000u) != 0u ? -(double)((uint16_t)(~raw) + 1u) : (double)raw;
        *position += 2u;
    } else if (code == 255u) {
        uint32_t raw;
        if (length - *position < 4u)
            return 0;
        raw = be32(bytes + *position);
        *position += 4u;
        *value = (raw & 0x80000000u) != 0u ? -(double)((~raw) + 1u) / 65536.0 : (double)raw / 65536.0;
    } else
        return 0;
    return *value == *value && fabs(*value) <= CFF_COORD_LIMIT;
}

