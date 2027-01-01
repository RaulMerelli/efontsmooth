#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntDsig.h"

#include <string.h>

#define FE_SFNT_DIRECTORY_LIMIT 256u
#define FE_SFNT_HEADER_SIZE 12u
#define FE_SFNT_RECORD_SIZE 16u

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
           (uint32_t)bytes[3];
}

static uint32_t tag_slot(uint32_t tag)
{
    return (tag ^ (tag >> 7) ^ (tag >> 20)) & 127u;
}

static int range_is_valid(uint32_t total, uint32_t offset, uint32_t length)
{
    return offset <= total && length <= total - offset;
}

static uint32_t glyph_image_table(uint32_t tag)
{
    switch (tag) {
    case 0x434f4c52u: return FE_SFNT_IMAGE_COLR; /* COLR */
    case 0x43424454u: case 0x43424c43u: return FE_SFNT_IMAGE_CBDT; /* CBDT, CBLC */
    case 0x45424454u: case 0x45424c43u: return FE_SFNT_IMAGE_EBDT; /* EBDT, EBLC */
    case 0x73626978u: return FE_SFNT_IMAGE_SBIX; /* sbix */
    case 0x626c6f63u: case 0x62646174u: return FE_SFNT_IMAGE_MAC; /* bloc, bdat */
    case 0x53564720u: return FE_SFNT_IMAGE_SVG; /* SVG */
    default: return 0u;
    }
}

int fe_sfnt_directory_records(const unsigned char *header, uint32_t header_length, uint32_t byte_count,
                              SfntDirectory *out_directory)
{
    SfntDirectory *parsed = out_directory;
    uint32_t record_offset;
    uint32_t count;
    uint32_t index;

    if (header == 0 || out_directory == 0 || header_length < FE_SFNT_HEADER_SIZE) {
        return 0;
    }

    count = (uint32_t)read_be16(header + 4u);
    if (count == 0u || count > FE_SFNT_DIRECTORY_LIMIT ||
        count > (header_length - FE_SFNT_HEADER_SIZE) / FE_SFNT_RECORD_SIZE) {
        return 0;
    }

    memset(parsed, 0, sizeof(*parsed));
    parsed->byte_count = byte_count;
    parsed->scaler = read_be32(header);
    if (parsed->scaler != 0x00010000u && parsed->scaler != 0x74727565u && parsed->scaler != 0x4f54544fu &&
        parsed->scaler != 0x74797031u)
        return 0;
    parsed->table_count = count;
    parsed->tags_sorted = 1;
    record_offset = FE_SFNT_HEADER_SIZE;

    for (index = 0u; index < count; ++index) {
        const unsigned char *record = header + record_offset + index * FE_SFNT_RECORD_SIZE;
        SfntTable *table = &parsed->tables[index];

        table->tag = read_be32(record);
        table->checksum = read_be32(record + 4u);
        table->offset = read_be32(record + 8u);
        table->length = read_be32(record + 12u);
        {
            uint32_t slot = tag_slot(table->tag);
            if (parsed->tag_slots[slot] == 0u)
                parsed->tag_slots[slot] = (uint16_t)(index + 1u);
        }
        if (index != 0u && parsed->tables[index - 1u].tag >= table->tag)
            parsed->tags_sorted = 0;
        parsed->glyph_image_tables |= glyph_image_table(table->tag);
        if (!range_is_valid(byte_count, table->offset, table->length)) {
            return 0;
        }
    }

    return 1;
}

int fe_sfnt_directory_parse(const unsigned char *bytes, uint32_t byte_count, uint32_t offset,
                             SfntDirectory *out_directory)
{
    SfntDirectory parsed;
    uint32_t i;
    if (bytes == 0 || out_directory == 0 || offset > byte_count ||
        !fe_sfnt_directory_records(bytes + offset, byte_count - offset, byte_count, &parsed))
        return 0;
    for (i = 0u; i < parsed.table_count; ++i) {
        const SfntTable *table = &parsed.tables[i];
        if (table->tag == 0x44534947u && !fe_sfnt_dsig_validate(bytes + table->offset, table->length))
            return 0;
    }
    parsed.bytes = bytes;
    *out_directory = parsed;
    return 1;
}

const SfntTable *fe_sfnt_directory_find(const SfntDirectory *directory, uint32_t tag)
{
    uint32_t index;
    uint16_t slot;

    if (directory == 0 || directory->table_count > FE_SFNT_DIRECTORY_LIMIT) {
        return 0;
    }
    slot = directory->tag_slots[tag_slot(tag)];
    if (slot == 0u)
        return 0;
    if (slot <= directory->table_count && directory->tables[slot - 1u].tag == tag)
        return &directory->tables[slot - 1u];
    if (directory->tags_sorted) {
        uint32_t low = 0u, high = directory->table_count;
        while (low < high) {
            uint32_t middle = low + (high - low) / 2u;
            uint32_t found = directory->tables[middle].tag;
            if (found == tag)
                return &directory->tables[middle];
            if (found < tag)
                low = middle + 1u;
            else
                high = middle;
        }
        return 0;
    }
    for (index = 0u; index < directory->table_count; ++index) {
        if (directory->tables[index].tag == tag) {
            return &directory->tables[index];
        }
    }
    return 0;
}
