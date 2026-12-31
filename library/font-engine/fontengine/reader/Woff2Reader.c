#include "fontengine/reader/Woff2Reader.h"

#include <brotli/decode.h>

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define FE_WOFF2_MAX_BYTES (64u * 1024u * 1024u)
#define FE_WOFF2_MAX_TABLES 256u
#define FE_WOFF2_HEADER_SIZE 48u

static const char kWoff2KnownTags[63][4] = {
    "cmap", "head", "hhea", "hmtx", "maxp", "name", "OS/2", "post", "cvt ", "fpgm", "glyf", "loca", "prep",
    "CFF ", "VORG", "EBDT", "EBLC", "gasp", "hdmx", "kern", "LTSH", "PCLT", "VDMX", "vhea", "vmtx", "BASE",
    "GDEF", "GPOS", "GSUB", "EBSC", "JSTF", "MATH", "CBDT", "CBLC", "COLR", "CPAL", "SVG ", "sbix", "acnt",
    "avar", "bdat", "bloc", "bsln", "cvar", "fdsc", "feat", "fmtx", "fvar", "gvar", "hsty", "just", "lcar",
    "mort", "morx", "opbd", "prop", "trak", "Zapf", "Silf", "Glat", "Gloc", "Feat", "Sill"};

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

static uint32_t round4(uint32_t value)
{
    return (value + 3u) & ~3u;
}

static int zero_padding(const unsigned char *input, uint32_t start, uint32_t end)
{
    uint32_t offset;

    if (end < start || end - start > 3u)
        return 0;
    for (offset = start; offset < end; ++offset) {
        if (input[offset] != 0u)
            return 0;
    }
    return 1;
}

static int read_base128(const unsigned char *bytes, uint32_t byte_count, uint32_t *position, uint32_t *value)
{
    uint32_t result;
    uint32_t index;
    unsigned char code;

    result = 0u;
    for (index = 0u; index < 5u; ++index) {
        if (*position >= byte_count)
            return 0;
        code = bytes[(*position)++];
        if ((index == 0u && code == 0x80u) || (result & 0xfe000000u) != 0u)
            return 0;
        result = (result << 7) | (uint32_t)(code & 0x7fu);
        if ((code & 0x80u) == 0u) {
            *value = result;
            return 1;
        }
    }
    return 0;
}

static int table_is(const Woff2Table *table, const char tag[4])
{
    return table->tag == read_be32((const unsigned char *)tag);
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

static int read_table_directory(const unsigned char *input, uint32_t input_size, uint32_t *position,
                                Woff2Table *tables, uint32_t count, int collection,
                                uint32_t *out_stream_size)
{
    uint32_t index;
    uint32_t tag_index;
    uint32_t original_length;
    uint32_t transformed_length;
    uint32_t stream_size;
    uint32_t prior;
    uint32_t transformed;
    uint32_t glyf_index;
    uint32_t loca_index;
    unsigned char flags;
    unsigned char transform_version;

    stream_size = 0u;
    glyf_index = 0xffffffffu;
    loca_index = 0xffffffffu;
    for (index = 0u; index < count; ++index) {
        memset(&tables[index], 0, sizeof(tables[index]));
        if (*position >= input_size)
            return 0;
        flags = input[(*position)++];
        tag_index = flags & 0x3fu;
        transform_version = (unsigned char)(flags >> 6);
        if (tag_index == 0x3fu) {
            if (!range_valid(input_size, *position, 4u))
                return 0;
            tables[index].tag = read_be32(input + *position);
            *position += 4u;
        } else {
            tables[index].tag = read_be32((const unsigned char *)kWoff2KnownTags[tag_index]);
        }
        for (prior = 0u; prior < index; ++prior) {
            if (!collection && tables[prior].tag == tables[index].tag)
                return 0;
        }
        if (!read_base128(input, input_size, position, &original_length))
            return 0;
        transformed = 0u;
        if (table_is(&tables[index], "glyf") || table_is(&tables[index], "loca")) {
            if (transform_version == 0u)
                transformed = 1u;
            else if (transform_version != 3u)
                return 0;
        } else if (table_is(&tables[index], "hmtx")) {
            if (transform_version == 1u)
                transformed = 1u;
            else if (transform_version != 0u)
                return 2;
        } else if (transform_version != 0u) {
            return 2;
        }
        transformed_length = original_length;
        if (transformed != 0u) {
            if (!read_base128(input, input_size, position, &transformed_length))
                return 0;
            if (table_is(&tables[index], "loca") && transformed_length != 0u)
                return 0;
            if ((table_is(&tables[index], "glyf") || table_is(&tables[index], "hmtx")) &&
                transformed_length == 0u)
                return 0;
        }
        if (transformed_length > FE_WOFF2_MAX_BYTES - stream_size)
            return 0;
        tables[index].original_length = original_length;
        tables[index].stream_offset = stream_size;
        tables[index].stream_length = transformed_length;
        tables[index].transform_version = transform_version;
        tables[index].transformed = (unsigned char)transformed;
        stream_size += transformed_length;
        if (table_is(&tables[index], "glyf"))
            glyf_index = index;
        else if (table_is(&tables[index], "loca"))
            loca_index = index;
    }
    if (!collection) {
        if ((glyf_index == 0xffffffffu) != (loca_index == 0xffffffffu))
            return 0;
        if (glyf_index != 0xffffffffu &&
            (loca_index <= glyf_index || tables[glyf_index].transformed != tables[loca_index].transformed))
            return 0;
    }
    *out_stream_size = stream_size;
    return 1;
}

static void sort_tables(Woff2Table *tables, uint32_t count)
{
    Woff2Table current;
    uint32_t index;
    uint32_t prior;

    for (index = 1u; index < count; ++index) {
        current = tables[index];
        prior = index;
        while (prior != 0u && tables[prior - 1u].tag > current.tag) {
            tables[prior] = tables[prior - 1u];
            --prior;
        }
        tables[prior] = current;
    }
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

static int read_auxiliary_ranges(const unsigned char *input, uint32_t input_size, uint32_t compressed_offset,
                                 uint32_t compressed_length)
{
    uint32_t block_end;
    uint32_t source_offset;
    uint32_t meta_offset;
    uint32_t meta_length;
    uint32_t meta_original_length;
    uint32_t private_offset;
    uint32_t private_length;

    block_end = compressed_offset + compressed_length;
    source_offset = round4(block_end);
    meta_offset = read_be32(input + 28u);
    meta_length = read_be32(input + 32u);
    meta_original_length = read_be32(input + 36u);
    private_offset = read_be32(input + 40u);
    private_length = read_be32(input + 44u);
    if ((meta_offset == 0u) != (meta_length == 0u) ||
        (meta_offset == 0u && meta_original_length != 0u) ||
        (private_offset == 0u) != (private_length == 0u))
        return 0;
    if (meta_offset != 0u) {
        if (meta_offset != source_offset || source_offset > input_size ||
            !zero_padding(input, block_end, meta_offset) ||
            !range_valid(input_size, meta_offset, meta_length))
            return 0;
        block_end = meta_offset + meta_length;
        source_offset = round4(block_end);
    }
    if (private_offset != 0u) {
        if (private_offset != source_offset || source_offset > input_size ||
            !zero_padding(input, block_end, private_offset) ||
            !range_valid(input_size, private_offset, private_length))
            return 0;
        block_end = private_offset + private_length;
        return block_end == input_size;
    }
    return input_size >= block_end && input_size <= round4(block_end) &&
           zero_padding(input, block_end, input_size);
}

Woff2Result fe_woff2_face_count(const unsigned char *input, uint32_t input_size, uint32_t *out_face_count)
{
    Woff2Table tables[FE_WOFF2_MAX_TABLES];
    Woff2Face face;
    uint32_t position;
    uint32_t table_count;
    uint32_t stream_size;
    int directory_status;

    if (out_face_count == 0)
        return FE_WOFF2_INVALID;
    *out_face_count = 0u;
    if (input == 0 || input_size < FE_WOFF2_HEADER_SIZE || input_size > FE_WOFF2_MAX_BYTES ||
        read_be32(input) != 0x774f4632u || read_be32(input + 8u) != input_size)
        return FE_WOFF2_INVALID;
    if (read_be32(input + 4u) != 0x74746366u) {
        *out_face_count = 1u;
        return FE_WOFF2_OK;
    }

    table_count = read_be16(input + 12u);
    if (table_count == 0u || table_count > FE_WOFF2_MAX_TABLES || read_be32(input + 20u) == 0u)
        return FE_WOFF2_INVALID;
    position = FE_WOFF2_HEADER_SIZE;
    directory_status =
        read_table_directory(input, input_size, &position, tables, table_count, 1, &stream_size);
    if (directory_status == 2)
        return FE_WOFF2_UNSUPPORTED;
    if (directory_status == 0 ||
        !fe_woff2_read_collection(input, input_size, &position, tables, table_count, 0u, &face))
        return FE_WOFF2_INVALID;
    *out_face_count = face.collection_face_count;
    return FE_WOFF2_OK;
}

Woff2Result fe_woff2_decode(const unsigned char *input, uint32_t input_size, unsigned char **out_sfnt,
                                uint32_t face_index, uint32_t *out_sfnt_size)
{
    Woff2Table tables[FE_WOFF2_MAX_TABLES];
    Woff2Table selected_tables[FE_WOFF2_MAX_TABLES];
    Woff2Face selected_face;
    unsigned char *stream;
    unsigned char *output;
    BrotliDecoderState *decoder;
    BrotliDecoderResult decoder_result;
    const uint8_t *next_in;
    uint8_t *next_out;
    uint32_t position;
    uint32_t count;
    uint32_t flavor;
    uint32_t compressed_length;
    uint32_t compressed_offset;
    uint32_t stream_size;
    uint32_t sfnt_size;
    uint32_t directory_offset;
    uint32_t output_offset;
    uint32_t head_offset;
    uint32_t index;
    uint32_t length;
    uint32_t checksum;
    uint32_t adjustment;
    uint32_t output_table_count;
    uint32_t selected_index;
    uint32_t collection;
    size_t available_in;
    size_t available_out;
    size_t total_out;

    if (out_sfnt == 0 || out_sfnt_size == 0)
        return FE_WOFF2_INVALID;
    *out_sfnt = 0;
    *out_sfnt_size = 0u;
    if (input == 0 || input_size < FE_WOFF2_HEADER_SIZE || input_size > FE_WOFF2_MAX_BYTES ||
        read_be32(input) != 0x774f4632u || read_be32(input + 8u) != input_size)
        return FE_WOFF2_INVALID;
    flavor = read_be32(input + 4u);
    collection = flavor == 0x74746366u;
    if (!collection && face_index != 0u)
        return FE_WOFF2_INVALID;
    count = read_be16(input + 12u);
    compressed_length = read_be32(input + 20u);
    if (count == 0u || count > FE_WOFF2_MAX_TABLES || compressed_length == 0u)
        return FE_WOFF2_INVALID;
    position = FE_WOFF2_HEADER_SIZE;
    length = read_table_directory(input, input_size, &position, tables, count, collection, &stream_size);
    if (length == 2u)
        return FE_WOFF2_UNSUPPORTED;
    if (length == 0u)
        return FE_WOFF2_INVALID;
    output_table_count = count;
    if (collection != 0u) {
        if (!fe_woff2_read_collection(input, input_size, &position, tables, count, face_index,
                                       &selected_face)) {
            return FE_WOFF2_INVALID;
        }
        output_table_count = selected_face.table_count;
        flavor = selected_face.flavor;
        for (selected_index = 0u; selected_index < output_table_count; ++selected_index)
            selected_tables[selected_index] = tables[selected_face.table_indices[selected_index]];
        memcpy(tables, selected_tables, output_table_count * sizeof(tables[0]));
    }
    if (!range_valid(input_size, position, compressed_length) ||
        !read_auxiliary_ranges(input, input_size, position, compressed_length)) {
        return FE_WOFF2_INVALID;
    }
    compressed_offset = position;
    stream = (unsigned char *)malloc((size_t)stream_size + 1u);
    if (stream == 0)
        return FE_WOFF2_OUT_OF_MEMORY;
    decoder = BrotliDecoderCreateInstance(0, 0, 0);
    if (decoder == 0) {
        free(stream);
        return FE_WOFF2_OUT_OF_MEMORY;
    }
    available_in = compressed_length;
    next_in = input + compressed_offset;
    available_out = (size_t)stream_size + 1u;
    next_out = stream;
    total_out = 0u;
    decoder_result = BrotliDecoderDecompressStream(decoder, &available_in, &next_in, &available_out,
                                                   &next_out, &total_out);
    BrotliDecoderDestroyInstance(decoder);
    if (decoder_result != BROTLI_DECODER_RESULT_SUCCESS || available_in != 0u ||
        total_out != (size_t)stream_size) {
        free(stream);
        return FE_WOFF2_INVALID;
    }
    if (!fe_woff2_reconstruct_tables(tables, output_table_count, stream)) {
        free(stream);
        return FE_WOFF2_INVALID;
    }
    sfnt_size = 12u + output_table_count * 16u;
    for (index = 0u; index < output_table_count; ++index) {
        length = (tables[index].original_length + 3u) & ~3u;
        if (length > FE_WOFF2_MAX_BYTES - sfnt_size) {
            free(stream);
            fe_woff2_free_transformed_tables(tables, output_table_count);
            return FE_WOFF2_INVALID;
        }
        sfnt_size += length;
    }
    sort_tables(tables, output_table_count);
    output = (unsigned char *)calloc(sfnt_size, 1u);
    if (output == 0) {
        free(stream);
        fe_woff2_free_transformed_tables(tables, output_table_count);
        return FE_WOFF2_OUT_OF_MEMORY;
    }
    write_sfnt_header(output, output_table_count, flavor);
    directory_offset = 12u;
    output_offset = 12u + output_table_count * 16u;
    head_offset = 0xffffffffu;
    for (index = 0u; index < output_table_count; ++index) {
        tables[index].sfnt_offset = output_offset;
        write_be32(output + directory_offset, tables[index].tag);
        write_be32(output + directory_offset + 8u, output_offset);
        write_be32(output + directory_offset + 12u, tables[index].original_length);
        if (table_is(&tables[index], "head"))
            head_offset = output_offset;
        directory_offset += 16u;
        output_offset += (tables[index].original_length + 3u) & ~3u;
    }
    for (index = 0u; index < output_table_count; ++index) {
        unsigned char *table_bytes;
        table_bytes = output + tables[index].sfnt_offset;
        if (tables[index].transformed_bytes)
            memcpy(table_bytes, tables[index].transformed_bytes, tables[index].original_length);
        else
            memcpy(table_bytes, stream + tables[index].stream_offset, tables[index].original_length);
        if (table_is(&tables[index], "head")) {
            if (tables[index].original_length < 12u) {
                free(stream);
                free(output);
                fe_woff2_free_transformed_tables(tables, output_table_count);
                return FE_WOFF2_INVALID;
            }
            memset(table_bytes + 8u, 0, 4u);
        }
        checksum = sfnt_checksum(table_bytes, tables[index].original_length);
        write_be32(output + 12u + index * 16u + 4u, checksum);
    }
    free(stream);
    fe_woff2_free_transformed_tables(tables, output_table_count);
    if (head_offset == 0xffffffffu) {
        free(output);
        return FE_WOFF2_INVALID;
    }
    checksum = sfnt_checksum(output, sfnt_size);
    adjustment = 0xb1b0afbAu - checksum;
    write_be32(output + head_offset + 8u, adjustment);
    *out_sfnt = output;
    *out_sfnt_size = sfnt_size;
    return FE_WOFF2_OK;
}
