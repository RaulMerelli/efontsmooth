#include "fontengine/reader/Woff2Reader.h"

#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int read_255_ushort(const unsigned char *bytes, uint32_t size, uint32_t *position, uint32_t *value)
{
    unsigned char code;

    if (*position >= size)
        return 0;
    code = bytes[(*position)++];
    if (code == 253u) {
        if (size - *position < 2u)
            return 0;
        *value = read_be16(bytes + *position);
        *position += 2u;
    } else if (code == 254u || code == 255u) {
        if (*position >= size)
            return 0;
        *value = (uint32_t)bytes[(*position)++] + (code == 254u ? 506u : 253u);
    } else {
        *value = code;
    }
    return 1;
}

int fe_woff2_read_collection(const unsigned char *input, uint32_t input_size, uint32_t *position,
                              const Woff2Table *tables, uint32_t table_count, uint32_t face_index,
                              Woff2Face *out_face)
{
    uint32_t version;
    uint32_t face_count;
    uint32_t face;
    uint32_t entry_count;
    uint32_t table_index;
    uint32_t index;
    Woff2Face current;
    uint16_t prior_index;
    uint16_t face_glyf_index;
    uint16_t face_loca_index;
    uint16_t glyf_loca_pairs[256];
    uint16_t loca_glyf_pairs[256];
    unsigned char referenced[256];
    uint16_t seen[256];

    if (!input || !position || !tables || !table_count || !out_face)
        return 0;
    memset(referenced, 0, sizeof(referenced));
    memset(glyf_loca_pairs, 0xff, sizeof(glyf_loca_pairs));
    memset(loca_glyf_pairs, 0xff, sizeof(loca_glyf_pairs));
    if (*position > input_size || input_size - *position < 6u)
        return 0;
    version = read_be32(input + *position);
    *position += 4u;
    if (version != 0x00010000u && version != 0x00020000u)
        return 0;
    if (!read_255_ushort(input, input_size, position, &face_count) || !face_count || face_count > 256u ||
        face_index >= face_count)
        return 0;

    for (face = 0u; face < face_count; ++face) {
        if (!read_255_ushort(input, input_size, position, &entry_count) || !entry_count ||
            entry_count > table_count || input_size - *position < 4u)
            return 0;
        memset(&current, 0, sizeof(current));
        current.flavor = read_be32(input + *position);
        *position += 4u;
        current.table_count = entry_count;
        face_glyf_index = 0xffffu;
        face_loca_index = 0xffffu;
        for (index = 0u; index < entry_count; ++index) {
            if (!read_255_ushort(input, input_size, position, &table_index) || table_index >= table_count)
                return 0;
            for (prior_index = 0u; prior_index < index; ++prior_index) {
                if (seen[prior_index] == table_index ||
                    tables[seen[prior_index]].tag == tables[table_index].tag)
                    return 0;
            }
            seen[index] = (uint16_t)table_index;
            referenced[table_index] = 1u;
            if (tables[table_index].tag == 0x676c7966u)
                face_glyf_index = (uint16_t)table_index;
            else if (tables[table_index].tag == 0x6c6f6361u)
                face_loca_index = (uint16_t)table_index;
            if (face == face_index) {
                current.table_indices[index] = (uint16_t)table_index;
            }
        }
        if ((face_glyf_index == 0xffffu) != (face_loca_index == 0xffffu))
            return 0;
        if (face_glyf_index != 0xffffu) {
            if (face_loca_index != (uint16_t)(face_glyf_index + 1u) ||
                tables[face_glyf_index].transformed != tables[face_loca_index].transformed)
                return 0;
            if ((glyf_loca_pairs[face_glyf_index] != 0xffffu &&
                 glyf_loca_pairs[face_glyf_index] != face_loca_index) ||
                (loca_glyf_pairs[face_loca_index] != 0xffffu &&
                 loca_glyf_pairs[face_loca_index] != face_glyf_index))
                return 0;
            glyf_loca_pairs[face_glyf_index] = face_loca_index;
            loca_glyf_pairs[face_loca_index] = face_glyf_index;
        }
        if (face == face_index)
            *out_face = current;
    }

    for (table_index = 0u; table_index < table_count; ++table_index) {
        if (!referenced[table_index])
            return 0;
    }
    out_face->collection_face_count = face_count;
    return 1;
}
