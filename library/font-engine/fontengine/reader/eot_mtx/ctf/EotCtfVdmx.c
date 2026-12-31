#include "EotCtfVdmx.h"

#include <stdlib.h>
#include <string.h>

#define FE_EOT_VDMX_HEADER_SIZE 6u
#define FE_EOT_VDMX_MAX_BYTES (128u * 1024u * 1024u)

struct VdmxGroup {
    uint16_t source_offset;
    uint16_t record_count;
    int16_t y_max_multiplier;
    int16_t y_min_multiplier;
    unsigned char start_size;
    unsigned char end_size;
    uint32_t data_bit_position;
    uint32_t output_offset;
};

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
}

static int16_t read_be_s16(const unsigned char *bytes)
{
    uint16_t value = read_be16(bytes);
    int32_t signed_value = value;
    if (signed_value >= 32768) {
        signed_value -= 65536;
    }
    return (int16_t)signed_value;
}

static void write_be16(unsigned char *bytes, uint16_t value)
{
    bytes[0] = (unsigned char)(value >> 8);
    bytes[1] = (unsigned char)value;
}

static int read_magnitude_value(const unsigned char *bytes, uint32_t byte_count, uint32_t *bit_position,
                                int32_t *out_value)
{
    uint32_t magnitude = 0u;
    uint32_t bit;

    do {
        if (*bit_position >= byte_count * 8u) {
            return 0;
        }
        bit = (uint32_t)((bytes[*bit_position >> 3] >> (*bit_position & 7u)) & 1u);
        ++*bit_position;
        if (bit != 0u) {
            if (magnitude == 32768u) {
                return 0;
            }
            ++magnitude;
        }
    } while (bit != 0u);

    if (magnitude == 0u) {
        *out_value = 0;
        return 1;
    }
    if (*bit_position >= byte_count * 8u) {
        return 0;
    }
    bit = (uint32_t)((bytes[*bit_position >> 3] >> (*bit_position & 7u)) & 1u);
    ++*bit_position;
    *out_value = bit != 0u ? -(int32_t)magnitude : (int32_t)magnitude;
    return 1;
}

static int compare_offsets(const void *left, const void *right)
{
    uint16_t a = *(const uint16_t *)left;
    uint16_t b = *(const uint16_t *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

static int find_group(const struct VdmxGroup *groups, unsigned group_count, uint16_t offset)
{
    unsigned low = 0u;
    unsigned high = group_count;
    while (low < high) {
        unsigned middle = low + (high - low) / 2u;
        if (groups[middle].source_offset < offset) {
            low = middle + 1u;
        } else {
            high = middle;
        }
    }
    if (low < group_count && groups[low].source_offset == offset) {
        return (int)low;
    }
    return -1;
}

static enum EOTError inspect_group(const unsigned char *input, unsigned input_size,
                                   uint32_t input_group_position, struct VdmxGroup *group,
                                   uint32_t *out_next_byte)
{
    uint32_t bit_position;
    int32_t predicted_ppem = 8;
    unsigned record;

    if (input_group_position + 6u > input_size) {
        return EOT_CORRUPT_FILE;
    }
    group->record_count = read_be16(input + input_group_position);
    group->y_max_multiplier = read_be_s16(input + input_group_position + 2u);
    group->y_min_multiplier = read_be_s16(input + input_group_position + 4u);
    if (group->record_count == 0u) {
        return EOT_CORRUPT_FILE;
    }
    bit_position = (input_group_position + 6u) * 8u;
    group->data_bit_position = bit_position;
    for (record = 0u; record < (unsigned)group->record_count; ++record) {
        int32_t ppem_error;
        int32_t y_max_error;
        int32_t y_min_error;
        int32_t ppem;
        int32_t predicted_y_max;
        int32_t predicted_y_min;
        if (!read_magnitude_value(input, input_size, &bit_position, &ppem_error) ||
            !read_magnitude_value(input, input_size, &bit_position, &y_max_error) ||
            !read_magnitude_value(input, input_size, &bit_position, &y_min_error)) {
            return EOT_CORRUPT_FILE;
        }
        ppem = predicted_ppem + ppem_error;
        if (ppem <= 0 || ppem > 65535 || (record > 0u && ppem <= group->end_size)) {
            return EOT_CORRUPT_FILE;
        }
        predicted_y_max = (ppem * (int32_t)group->y_max_multiplier + 1024) / 2048;
        predicted_y_min = -((ppem * (int32_t)group->y_min_multiplier + 1024) / 2048);
        predicted_y_max += y_max_error;
        predicted_y_min += y_min_error;
        if (predicted_y_max < -32768 || predicted_y_max > 32767 || predicted_y_min < -32768 ||
            predicted_y_min > 32767) {
            return EOT_CORRUPT_FILE;
        }
        if (record == 0u) {
            group->start_size = (unsigned char)(ppem > 255 ? 255 : ppem);
        }
        group->end_size = (unsigned char)(ppem > 255 ? 255 : ppem);
        predicted_ppem = ppem + 1;
    }
    *out_next_byte = (bit_position + 7u) / 8u;
    return EOT_SUCCESS;
}

static enum EOTError write_group(const unsigned char *input, unsigned input_size, unsigned char *output,
                                 const struct VdmxGroup *group)
{
    uint32_t bit_position = group->data_bit_position;
    int32_t predicted_ppem = 8;
    unsigned record;
    unsigned char *out = output + group->output_offset;

    write_be16(out, group->record_count);
    out[2] = group->start_size;
    out[3] = group->end_size;
    out += 4;
    for (record = 0u; record < (unsigned)group->record_count; ++record) {
        int32_t ppem_error;
        int32_t y_max_error;
        int32_t y_min_error;
        int32_t ppem;
        int32_t y_max;
        int32_t y_min;
        if (!read_magnitude_value(input, input_size, &bit_position, &ppem_error) ||
            !read_magnitude_value(input, input_size, &bit_position, &y_max_error) ||
            !read_magnitude_value(input, input_size, &bit_position, &y_min_error)) {
            return EOT_CORRUPT_FILE;
        }
        ppem = predicted_ppem + ppem_error;
        y_max = (ppem * (int32_t)group->y_max_multiplier + 1024) / 2048 + y_max_error;
        y_min = -((ppem * (int32_t)group->y_min_multiplier + 1024) / 2048) + y_min_error;
        write_be16(out, (uint16_t)ppem);
        write_be16(out + 2u, (uint16_t)y_max);
        write_be16(out + 4u, (uint16_t)y_min);
        out += 6;
        predicted_ppem = ppem + 1;
    }
    return EOT_SUCCESS;
}

static enum EOTError restore_uncompressed_table(struct SFNTTable *table, uint16_t version)
{
    uint16_t original_version;
    if (table->bufSize < FE_EOT_VDMX_HEADER_SIZE) {
        return EOT_CORRUPT_FILE;
    }
    original_version = (uint16_t)(0xffffu - version);
    write_be16(table->buf, original_version);
    return EOT_SUCCESS;
}

enum EOTError fe_eot_ctf_unpack_vdmx(struct SFNTTable *table)
{
    uint16_t version;
    uint16_t group_count;
    uint16_t ratio_count;
    uint32_t header_size;
    uint16_t *offsets;
    struct VdmxGroup *groups;
    unsigned unique_count;
    unsigned i;
    uint32_t output_size;
    uint32_t input_group_position;
    unsigned char *output;
    enum EOTError result;

    if (table == NULL || table->buf == NULL || table->bufSize < FE_EOT_VDMX_HEADER_SIZE ||
        table->bufSize > FE_EOT_VDMX_MAX_BYTES) {
        return EOT_CORRUPT_FILE;
    }
    version = read_be16(table->buf);
    if (version >= 0xfffeu) {
        return restore_uncompressed_table(table, version);
    }
    if (version > 1u) {
        return EOT_CORRUPT_FILE;
    }
    group_count = read_be16(table->buf + 2u);
    ratio_count = read_be16(table->buf + 4u);
    header_size = FE_EOT_VDMX_HEADER_SIZE + (uint32_t)ratio_count * 6u;
    if (group_count == 0u || ratio_count == 0u || header_size > table->bufSize) {
        return EOT_CORRUPT_FILE;
    }
    offsets = (uint16_t *)malloc((size_t)ratio_count * sizeof(uint16_t));
    groups = (struct VdmxGroup *)calloc((size_t)ratio_count, sizeof(struct VdmxGroup));
    if (offsets == NULL || groups == NULL) {
        free(offsets);
        free(groups);
        return EOT_CANT_ALLOCATE_MEMORY;
    }
    for (i = 0u; i < (unsigned)ratio_count; ++i) {
        offsets[i] = read_be16(table->buf + FE_EOT_VDMX_HEADER_SIZE + (uint32_t)ratio_count * 4u + i * 2u);
    }
    qsort(offsets, ratio_count, sizeof(uint16_t), compare_offsets);
    unique_count = 0u;
    for (i = 0u; i < (unsigned)ratio_count; ++i) {
        if (i == 0u || offsets[i] != offsets[i - 1u]) {
            groups[unique_count].source_offset = offsets[i];
            ++unique_count;
        }
    }
    if (unique_count != (unsigned)group_count) {
        free(offsets);
        free(groups);
        return EOT_CORRUPT_FILE;
    }
    output_size = header_size;
    input_group_position = read_be16(table->buf + FE_EOT_VDMX_HEADER_SIZE + (uint32_t)ratio_count * 4u);
    for (i = 0u; i < unique_count; ++i) {
        uint32_t next_byte;
        uint32_t group_size;
        if (input_group_position < header_size) {
            free(offsets);
            free(groups);
            return EOT_CORRUPT_FILE;
        }
        result = inspect_group(table->buf, table->bufSize, input_group_position, &groups[i], &next_byte);
        if (result != EOT_SUCCESS) {
            free(offsets);
            free(groups);
            return EOT_CORRUPT_FILE;
        }
        input_group_position = next_byte;
        group_size = 4u + (uint32_t)groups[i].record_count * 6u;
        if (output_size > FE_EOT_VDMX_MAX_BYTES - group_size) {
            free(offsets);
            free(groups);
            return EOT_CORRUPT_FILE;
        }
        groups[i].output_offset = output_size;
        output_size += group_size;
    }
    output = (unsigned char *)calloc(1u, output_size);
    if (output == NULL) {
        free(offsets);
        free(groups);
        return EOT_CANT_ALLOCATE_MEMORY;
    }
    memcpy(output, table->buf, header_size);
    for (i = 0u; i < (unsigned)ratio_count; ++i) {
        uint16_t source_offset =
            read_be16(table->buf + FE_EOT_VDMX_HEADER_SIZE + (uint32_t)ratio_count * 4u + i * 2u);
        int group_index = find_group(groups, unique_count, source_offset);
        uint32_t output_offset_position = FE_EOT_VDMX_HEADER_SIZE + (uint32_t)ratio_count * 4u + i * 2u;
        if (group_index < 0 || groups[group_index].output_offset > 65535u) {
            free(offsets);
            free(groups);
            free(output);
            return EOT_CORRUPT_FILE;
        }
        write_be16(output + output_offset_position, (uint16_t)groups[group_index].output_offset);
    }
    for (i = 0u; i < unique_count; ++i) {
        result = write_group(table->buf, table->bufSize, output, &groups[i]);
        if (result != EOT_SUCCESS) {
            free(offsets);
            free(groups);
            free(output);
            return result;
        }
    }
    free(offsets);
    free(groups);
    free(table->buf);
    table->buf = output;
    table->bufSize = output_size;
    return EOT_SUCCESS;
}
