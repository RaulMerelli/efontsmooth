#include "EotCtfHdmx.h"

#include <stdlib.h>
#include <string.h>

#define FE_EOT_HDMX_HEADER_SIZE 8u
#define FE_EOT_MAX_TABLE_BYTES (128u * 1024u * 1024u)

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
}

static void write_be16(unsigned char *bytes, uint16_t value)
{
    bytes[0] = (unsigned char)(value >> 8);
    bytes[1] = (unsigned char)value;
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
           (uint32_t)bytes[3];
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

static uint16_t glyph_advance(const struct SFNTTable *hmtx, uint16_t metric_count, uint16_t glyph)
{
    uint16_t metric = glyph < metric_count ? glyph : (uint16_t)(metric_count - 1u);
    return read_be16(hmtx->buf + (uint32_t)metric * 4u);
}

static int predicted_advance(uint16_t advance, uint16_t units_per_em, unsigned ppem, unsigned *out_advance)
{
    unsigned long scaled;
    if (units_per_em == 0u) {
        return 0;
    }
    scaled = 64UL * (unsigned long)ppem * (unsigned long)advance;
    scaled = (scaled + (unsigned long)units_per_em / 2UL) / (unsigned long)units_per_em;
    scaled = (scaled + 32UL) / 64UL;
    if (scaled > 255UL) {
        return 0;
    }
    *out_advance = (unsigned)scaled;
    return 1;
}

static enum EOTError restore_uncompressed_table(struct SFNTTable *table, uint16_t version)
{
    uint16_t original_version;
    if (table->bufSize < FE_EOT_HDMX_HEADER_SIZE) {
        return EOT_CORRUPT_FILE;
    }
    original_version = (uint16_t)(0xffffu - version);
    write_be16(table->buf, original_version);
    return EOT_SUCCESS;
}

enum EOTError fe_eot_ctf_unpack_hdmx(struct SFNTTable *table, const struct SFNTTable *head,
                                      const struct TTFmaxpData *maxp, const struct SFNTTable *hhea,
                                      const struct SFNTTable *hmtx)
{
    uint16_t version;
    uint16_t record_count;
    uint32_t record_size;
    uint32_t records_header_size;
    uint32_t output_size;
    uint16_t metric_count;
    unsigned char *output;
    uint32_t bit_position;
    uint16_t record;
    unsigned glyph;
    uint16_t units_per_em;

    if (table == NULL || head == NULL || maxp == NULL || hhea == NULL || hmtx == NULL || table->buf == NULL ||
        hhea->buf == NULL || hmtx->buf == NULL || table->bufSize < FE_EOT_HDMX_HEADER_SIZE ||
        head->buf == NULL || head->bufSize < 20u || hhea->bufSize < 36u) {
        return EOT_CORRUPT_FILE;
    }
    version = read_be16(table->buf);
    if (version >= 0xfffeu) {
        return restore_uncompressed_table(table, version);
    }
    if (version > 1u) {
        return EOT_CORRUPT_FILE;
    }
    record_count = read_be16(table->buf + 2u);
    record_size = read_be32(table->buf + 4u);
    metric_count = read_be16(hhea->buf + 34u);
    units_per_em = read_be16(head->buf + 18u);
    if (record_count == 0u || record_count > (table->bufSize - FE_EOT_HDMX_HEADER_SIZE) / 2u ||
        record_size < (uint32_t)maxp->numGlyphs + 2u || record_size > FE_EOT_MAX_TABLE_BYTES ||
        record_count > (FE_EOT_MAX_TABLE_BYTES - FE_EOT_HDMX_HEADER_SIZE) / record_size ||
        units_per_em == 0u || metric_count == 0u || metric_count > maxp->numGlyphs ||
        hmtx->bufSize < (uint32_t)metric_count * 4u + (uint32_t)(maxp->numGlyphs - metric_count) * 2u) {
        return EOT_CORRUPT_FILE;
    }
    records_header_size = FE_EOT_HDMX_HEADER_SIZE + (uint32_t)record_count * 2u;
    if (records_header_size > table->bufSize) {
        return EOT_CORRUPT_FILE;
    }
    output_size = FE_EOT_HDMX_HEADER_SIZE + (uint32_t)record_count * record_size;
    output = (unsigned char *)calloc(1u, output_size);
    if (output == NULL) {
        return EOT_CANT_ALLOCATE_MEMORY;
    }
    memcpy(output, table->buf, FE_EOT_HDMX_HEADER_SIZE);
    write_be16(output, version);
    bit_position = records_header_size * 8u;
    for (record = 0u; record < record_count; ++record) {
        const unsigned char *record_header = table->buf + FE_EOT_HDMX_HEADER_SIZE + (uint32_t)record * 2u;
        unsigned char *record_output = output + FE_EOT_HDMX_HEADER_SIZE + (uint32_t)record * record_size;
        unsigned ppem = record_header[0];
        unsigned max_width = record_header[1];
        record_output[0] = (unsigned char)ppem;
        record_output[1] = (unsigned char)max_width;
        for (glyph = 0u; glyph < (unsigned)maxp->numGlyphs; ++glyph) {
            int32_t surprise;
            unsigned predicted;
            int32_t width;
            if (!read_magnitude_value(table->buf, table->bufSize, &bit_position, &surprise) ||
                !predicted_advance(glyph_advance(hmtx, metric_count, (uint16_t)glyph), units_per_em, ppem,
                                   &predicted)) {
                free(output);
                return EOT_CORRUPT_FILE;
            }
            width = (int32_t)predicted + surprise;
            if (width < 0 || width > 255) {
                free(output);
                return EOT_CORRUPT_FILE;
            }
            record_output[2u + glyph] = (unsigned char)width;
        }
    }
    free(table->buf);
    table->buf = output;
    table->bufSize = output_size;
    return EOT_SUCCESS;
}
