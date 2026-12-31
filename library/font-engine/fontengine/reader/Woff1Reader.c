#include "fontengine/reader/Woff1Reader.h"

#include "fontengine/reader/ZlibInflate.h"

#include <stdlib.h>
#include <string.h>

#define FE_WOFF_MAX_BYTES (64u * 1024u * 1024u)
#define FE_WOFF_MAX_TABLES 256u
#define FE_WOFF_HEADER_SIZE 44u
#define FE_WOFF_RECORD_SIZE 20u

typedef struct WoffTable {
    unsigned char tag[4];
    uint32_t checksum;
    uint32_t offset;
    uint32_t compressed_length;
    uint32_t original_length;
    uint32_t sfnt_offset;
} WoffTable;

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static void write_be16(unsigned char *bytes, uint16_t value)
{
    bytes[0] = (unsigned char)(value >> 8);
    bytes[1] = (unsigned char)value;
}

static void write_be32(unsigned char *bytes, uint32_t value)
{
    bytes[0] = (unsigned char)(value >> 24);
    bytes[1] = (unsigned char)(value >> 16);
    bytes[2] = (unsigned char)(value >> 8);
    bytes[3] = (unsigned char)value;
}

static int range_valid(uint32_t total, uint32_t offset, uint32_t length)
{
    return offset <= total && length <= total - offset;
}

static uint32_t aligned_size(uint32_t size)
{
    return (size + 3u) & ~3u;
}

static int table_data_layout_valid(const unsigned char *input, uint32_t input_size,
                                   const WoffTable *tables, uint32_t count, uint32_t data_start,
                                   uint32_t meta_offset, uint32_t meta_length, uint32_t private_offset,
                                   uint32_t private_length)
{
    uint32_t position = data_start;
    uint32_t index;
    uint32_t table_index;
    uint32_t data_end;
    uint32_t padded_end;

    for (index = 0u; index < count; ++index) {
        for (table_index = 0u; table_index < count; ++table_index) {
            if (tables[table_index].offset == position)
                break;
        }
        if (table_index == count)
            return 0;
        data_end = position + tables[table_index].compressed_length;
        padded_end = aligned_size(data_end);
        if (!range_valid(input_size, data_end, padded_end - data_end))
            return 0;
        while (data_end < padded_end) {
            if (input[data_end] != 0u)
                return 0;
            ++data_end;
        }
        position = padded_end;
    }

    if (meta_length != 0u) {
        if (meta_offset != position)
            return 0;
        position = meta_offset + meta_length;
    }

    if (private_length != 0u) {
        padded_end = aligned_size(position);
        if (private_offset != padded_end || private_offset + private_length != input_size)
            return 0;
        while (position < padded_end) {
            if (input[position] != 0u)
                return 0;
            ++position;
        }
    } else if (position != input_size) {
        return 0;
    }
    return 1;
}

static uint32_t sfnt_checksum(const unsigned char *bytes, uint32_t size)
{
    uint32_t sum;
    uint32_t offset;
    uint32_t word;

    sum = 0u;
    for (offset = 0u; offset < size; offset += 4u) {
        word = (uint32_t)bytes[offset] << 24;
        if (offset + 1u < size)
            word |= (uint32_t)bytes[offset + 1u] << 16;
        if (offset + 2u < size)
            word |= (uint32_t)bytes[offset + 2u] << 8;
        if (offset + 3u < size)
            word |= bytes[offset + 3u];
        sum += word;
    }
    return sum;
}

static int tag_is(const unsigned char tag[4], const char *expected)
{
    return tag[0] == (unsigned char)expected[0] && tag[1] == (unsigned char)expected[1] &&
           tag[2] == (unsigned char)expected[2] && tag[3] == (unsigned char)expected[3];
}

static int table_exists(const WoffTable *tables, uint32_t count, const char *tag)
{
    uint32_t index;

    for (index = 0u; index < count; ++index) {
        if (tag_is(tables[index].tag, tag))
            return 1;
    }
    return 0;
}

static int tags_in_order(const unsigned char left[4], const unsigned char right[4])
{
    unsigned int index;

    for (index = 0u; index < 4u; ++index) {
        if (left[index] < right[index])
            return 1;
        if (left[index] > right[index])
            return 0;
    }
    return 0;
}

static int ranges_overlap(uint32_t first_offset, uint32_t first_length, uint32_t second_offset,
                          uint32_t second_length)
{
    return first_length != 0u && second_length != 0u && first_offset < second_offset + second_length &&
           second_offset < first_offset + first_length;
}

static int read_header_and_tables(const unsigned char *input, uint32_t input_size, WoffTable *tables,
                                  uint32_t *out_count, uint32_t *out_sfnt_size, uint32_t *out_flavor)
{
    uint32_t count;
    uint32_t directory_end;
    uint32_t computed_size;
    uint32_t record;
    uint32_t index;
    uint32_t other;
    uint32_t meta_offset;
    uint32_t meta_length;
    uint32_t meta_original_length;
    uint32_t private_offset;
    uint32_t private_length;
    uint32_t data_start;
    uint32_t aligned_length;
    uint32_t flavor;

    if (input_size < FE_WOFF_HEADER_SIZE || read_be32(input) != 0x774f4646u ||
        read_be32(input + 8u) != input_size || read_be16(input + 14u) != 0u)
        return 0;
    count = read_be16(input + 12u);
    flavor = read_be32(input + 4u);
    if (count == 0u || count > FE_WOFF_MAX_TABLES ||
        count > (input_size - FE_WOFF_HEADER_SIZE) / FE_WOFF_RECORD_SIZE ||
        read_be32(input + 16u) > FE_WOFF_MAX_BYTES)
        return 0;
    directory_end = FE_WOFF_HEADER_SIZE + count * FE_WOFF_RECORD_SIZE;
    data_start = directory_end;
    computed_size = 12u + count * 16u;
    for (index = 0u; index < count; ++index) {
        record = FE_WOFF_HEADER_SIZE + index * FE_WOFF_RECORD_SIZE;
        memcpy(tables[index].tag, input + record, 4u);
        tables[index].offset = read_be32(input + record + 4u);
        tables[index].compressed_length = read_be32(input + record + 8u);
        tables[index].original_length = read_be32(input + record + 12u);
        tables[index].checksum = read_be32(input + record + 16u);
        if ((index != 0u && !tags_in_order(tables[index - 1u].tag, tables[index].tag)) ||
            (tables[index].offset & 3u) != 0u || tables[index].offset < data_start ||
            tables[index].compressed_length == 0u ||
            tables[index].compressed_length > tables[index].original_length ||
            tables[index].original_length > FE_WOFF_MAX_BYTES ||
            !range_valid(input_size, tables[index].offset, tables[index].compressed_length))
            return 0;
        aligned_length = aligned_size(tables[index].original_length);
        if (computed_size > FE_WOFF_MAX_BYTES - aligned_length)
            return 0;
        computed_size += aligned_length;
    }
    if (computed_size != read_be32(input + 16u))
        return 0;
    if ((flavor == 0x00010000u &&
         (table_exists(tables, count, "CFF ") || table_exists(tables, count, "CFF2"))) ||
        (flavor == 0x4f54544fu &&
         (table_exists(tables, count, "glyf") || table_exists(tables, count, "loca"))))
        return 0;
    meta_offset = read_be32(input + 24u);
    meta_length = read_be32(input + 28u);
    meta_original_length = read_be32(input + 32u);
    private_offset = read_be32(input + 36u);
    private_length = read_be32(input + 40u);
    if ((meta_offset == 0u) != (meta_length == 0u) ||
        (meta_offset == 0u && meta_original_length != 0u) ||
        (private_offset == 0u) != (private_length == 0u) ||
        (meta_length != 0u &&
         (meta_offset < data_start || !range_valid(input_size, meta_offset, meta_length))) ||
        (private_length != 0u &&
         (private_offset < data_start || !range_valid(input_size, private_offset, private_length))) ||
        ranges_overlap(meta_offset, meta_length, private_offset, private_length))
        return 0;
    for (index = 0u; index < count; ++index) {
        if (ranges_overlap(tables[index].offset, tables[index].compressed_length, meta_offset, meta_length) ||
            ranges_overlap(tables[index].offset, tables[index].compressed_length, private_offset,
                           private_length))
            return 0;
        for (other = index + 1u; other < count; ++other) {
            if (ranges_overlap(tables[index].offset, tables[index].compressed_length, tables[other].offset,
                               tables[other].compressed_length))
                return 0;
        }
    }
    if (!table_data_layout_valid(input, input_size, tables, count, data_start, meta_offset, meta_length,
                                 private_offset, private_length))
        return 0;
    *out_count = count;
    *out_sfnt_size = computed_size;
    *out_flavor = flavor;
    return 1;
}

static void write_sfnt_header(unsigned char *output, uint32_t count, uint32_t flavor)
{
    uint32_t power;
    uint16_t selector;

    power = 1u;
    selector = 0u;
    while (power * 2u <= count) {
        power *= 2u;
        ++selector;
    }
    write_be32(output, flavor);
    write_be16(output + 4u, (uint16_t)count);
    write_be16(output + 6u, (uint16_t)(power * 16u));
    write_be16(output + 8u, selector);
    write_be16(output + 10u, (uint16_t)(count * 16u - power * 16u));
}

Woff1Result fe_woff1_decode(const unsigned char *input, uint32_t input_size, unsigned char **out_sfnt,
                                uint32_t *out_sfnt_size)
{
    WoffTable tables[FE_WOFF_MAX_TABLES];
    unsigned char *output;
    uint32_t count;
    uint32_t sfnt_size;
    uint32_t flavor;
    uint32_t index;
    uint32_t directory_offset;
    uint32_t output_offset;
    uint32_t head_offset;
    uint32_t checksum;
    uint32_t adjustment;

    if (out_sfnt == 0 || out_sfnt_size == 0)
        return FE_WOFF1_INVALID;
    *out_sfnt = 0;
    *out_sfnt_size = 0u;
    if (input == 0 || input_size > FE_WOFF_MAX_BYTES ||
        !read_header_and_tables(input, input_size, tables, &count, &sfnt_size, &flavor))
        return FE_WOFF1_INVALID;
    output = (unsigned char *)calloc(sfnt_size, 1u);
    if (output == 0)
        return FE_WOFF1_OUT_OF_MEMORY;
    write_sfnt_header(output, count, flavor);
    directory_offset = 12u;
    output_offset = 12u + count * 16u;
    head_offset = 0xffffffffu;
    for (index = 0u; index < count; ++index) {
        tables[index].sfnt_offset = output_offset;
        memcpy(output + directory_offset, tables[index].tag, 4u);
        write_be32(output + directory_offset + 4u, tables[index].checksum);
        write_be32(output + directory_offset + 8u, output_offset);
        write_be32(output + directory_offset + 12u, tables[index].original_length);
        if (tag_is(tables[index].tag, "head"))
            head_offset = output_offset;
        directory_offset += 16u;
        output_offset += aligned_size(tables[index].original_length);
    }
    for (index = 0u; index < count; ++index) {
        unsigned char *table_bytes;
        table_bytes = output + tables[index].sfnt_offset;
        if (tables[index].compressed_length == tables[index].original_length) {
            memcpy(table_bytes, input + tables[index].offset, tables[index].original_length);
        } else if (!fe_zlib_inflate(input + tables[index].offset, tables[index].compressed_length,
                                     table_bytes, tables[index].original_length)) {
            free(output);
            return FE_WOFF1_INVALID;
        }
        if (tag_is(tables[index].tag, "head")) {
            if (tables[index].original_length < 12u) {
                free(output);
                return FE_WOFF1_INVALID;
            }
            memset(table_bytes + 8u, 0, 4u);
        }
        if (sfnt_checksum(table_bytes, tables[index].original_length) != tables[index].checksum) {
            free(output);
            return FE_WOFF1_INVALID;
        }
    }
    if (head_offset == 0xffffffffu) {
        free(output);
        return FE_WOFF1_INVALID;
    }
    checksum = sfnt_checksum(output, sfnt_size);
    adjustment = 0xb1b0afbAu - checksum;
    write_be32(output + head_offset + 8u, adjustment);
    *out_sfnt = output;
    *out_sfnt_size = sfnt_size;
    return FE_WOFF1_OK;
}
