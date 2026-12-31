#include "fontengine/reader/ZlibInflate.h"
#include "fontengine/reader/DeflateInflate.h"

#include <stdlib.h>
#include <string.h>

#define FE_DEFLATE_MAX_NODES 8192
#define FE_DEFLATE_MAX_BITS 15

typedef struct DeflateBits {
    const unsigned char *bytes;
    uint32_t size;
    uint32_t bit_position;
} DeflateBits;

typedef struct DeflateHuffman {
    short child[FE_DEFLATE_MAX_NODES][2];
    short symbol[FE_DEFLATE_MAX_NODES];
    int node_count;
    int max_bits;
} DeflateHuffman;

static int read_bits(DeflateBits *bits, unsigned int count, unsigned int *value)
{
    unsigned int result;
    unsigned int index;
    unsigned int bit;

    if (bits == 0 || value == 0 || count > 16u || bits->bit_position > bits->size * 8u ||
        count > bits->size * 8u - bits->bit_position)
        return 0;
    result = 0u;
    for (index = 0u; index < count; ++index) {
        bit = (unsigned int)((bits->bytes[bits->bit_position >> 3] >> (bits->bit_position & 7u)) & 1u);
        result |= bit << index;
        ++bits->bit_position;
    }
    *value = result;
    return 1;
}

static int build_huffman(DeflateHuffman *tree, const unsigned char *lengths, unsigned int count,
                         unsigned int allowed_bits)
{
    unsigned int counts[FE_DEFLATE_MAX_BITS + 1];
    unsigned int next_code[FE_DEFLATE_MAX_BITS + 1];
    unsigned int code;
    unsigned int bits;
    unsigned int symbol;
    unsigned int reversed;
    unsigned int index;
    int node;
    int child;
    int bit;

    if (tree == 0 || lengths == 0 || count == 0u || allowed_bits == 0u || allowed_bits > FE_DEFLATE_MAX_BITS)
        return 0;
    memset(counts, 0, sizeof(counts));
    tree->node_count = 1;
    tree->max_bits = 0;
    for (index = 0u; index < FE_DEFLATE_MAX_NODES; ++index) {
        tree->child[index][0] = -1;
        tree->child[index][1] = -1;
        tree->symbol[index] = -1;
    }
    for (symbol = 0u; symbol < count; ++symbol) {
        bits = lengths[symbol];
        if (bits > allowed_bits)
            return 0;
        if (bits != 0u) {
            ++counts[bits];
            if ((int)bits > tree->max_bits)
                tree->max_bits = (int)bits;
        }
    }
    if (tree->max_bits == 0)
        return 0;
    code = 0u;
    counts[0] = 0u;
    for (bits = 1u; bits <= allowed_bits; ++bits) {
        code = (code + counts[bits - 1u]) << 1;
        if (code + counts[bits] > (1u << bits))
            return 0;
        next_code[bits] = code;
    }
    for (symbol = 0u; symbol < count; ++symbol) {
        bits = lengths[symbol];
        if (bits == 0u)
            continue;
        code = next_code[bits]++;
        reversed = 0u;
        for (index = 0u; index < bits; ++index) {
            reversed = (reversed << 1) | (code & 1u);
            code >>= 1;
        }
        node = 0;
        for (index = 0u; index < bits; ++index) {
            bit = (int)((reversed >> index) & 1u);
            if (tree->symbol[node] >= 0)
                return 0;
            child = tree->child[node][bit];
            if (child < 0) {
                if (tree->node_count >= FE_DEFLATE_MAX_NODES)
                    return 0;
                child = tree->node_count++;
                tree->child[node][bit] = (short)child;
            }
            node = child;
        }
        if (tree->symbol[node] >= 0 || tree->child[node][0] >= 0 || tree->child[node][1] >= 0)
            return 0;
        tree->symbol[node] = (short)symbol;
    }
    return 1;
}

static int decode_symbol(DeflateBits *bits, const DeflateHuffman *tree, unsigned int *symbol)
{
    int node;
    int child;
    int depth;
    unsigned int bit;

    if (bits == 0 || tree == 0 || symbol == 0)
        return 0;
    node = 0;
    for (depth = 0; depth < tree->max_bits; ++depth) {
        if (!read_bits(bits, 1u, &bit))
            return 0;
        child = tree->child[node][bit];
        if (child < 0)
            return 0;
        node = child;
        if (tree->symbol[node] >= 0) {
            *symbol = (unsigned int)tree->symbol[node];
            return 1;
        }
    }
    return 0;
}

static int fixed_trees(DeflateHuffman *literal, DeflateHuffman *distance)
{
    unsigned char literal_lengths[288];
    unsigned char distance_lengths[32];
    unsigned int index;

    for (index = 0u; index <= 143u; ++index)
        literal_lengths[index] = 8u;
    for (index = 144u; index <= 255u; ++index)
        literal_lengths[index] = 9u;
    for (index = 256u; index <= 279u; ++index)
        literal_lengths[index] = 7u;
    for (index = 280u; index <= 287u; ++index)
        literal_lengths[index] = 8u;
    for (index = 0u; index < 32u; ++index)
        distance_lengths[index] = 5u;
    return build_huffman(literal, literal_lengths, 288u, 15u) &&
           build_huffman(distance, distance_lengths, 32u, 15u);
}

static int dynamic_trees(DeflateBits *bits, DeflateHuffman *literal, DeflateHuffman *distance)
{
    static const unsigned char code_order[19] = {16u, 17u, 18u, 0u, 8u,  7u, 9u,  6u, 10u, 5u,
                                                 11u, 4u,  12u, 3u, 13u, 2u, 14u, 1u, 15u};
    unsigned char code_lengths[19];
    unsigned char lengths[286 + 32];
    DeflateHuffman code_tree;
    unsigned int literal_count;
    unsigned int distance_count;
    unsigned int code_count;
    unsigned int value;
    unsigned int symbol;
    unsigned int repeat;
    unsigned int total;
    unsigned int index;

    if (!read_bits(bits, 5u, &value))
        return 0;
    literal_count = value + 257u;
    if (!read_bits(bits, 5u, &value))
        return 0;
    distance_count = value + 1u;
    if (!read_bits(bits, 4u, &value))
        return 0;
    code_count = value + 4u;
    if (literal_count > 286u || distance_count > 32u)
        return 0;
    memset(code_lengths, 0, sizeof(code_lengths));
    for (index = 0u; index < code_count; ++index) {
        if (!read_bits(bits, 3u, &value))
            return 0;
        code_lengths[code_order[index]] = (unsigned char)value;
    }
    if (!build_huffman(&code_tree, code_lengths, 19u, 7u))
        return 0;
    total = literal_count + distance_count;
    index = 0u;
    while (index < total) {
        if (!decode_symbol(bits, &code_tree, &symbol))
            return 0;
        if (symbol <= 15u) {
            lengths[index++] = (unsigned char)symbol;
            continue;
        }
        if (symbol == 16u) {
            if (index == 0u || !read_bits(bits, 2u, &value))
                return 0;
            repeat = value + 3u;
            value = lengths[index - 1u];
        } else if (symbol == 17u) {
            if (!read_bits(bits, 3u, &value))
                return 0;
            repeat = value + 3u;
            value = 0u;
        } else if (symbol == 18u) {
            if (!read_bits(bits, 7u, &value))
                return 0;
            repeat = value + 11u;
            value = 0u;
        } else {
            return 0;
        }
        if (repeat > total - index)
            return 0;
        while (repeat-- != 0u)
            lengths[index++] = (unsigned char)value;
    }
    if (lengths[256] == 0u)
        return 0;
    return build_huffman(literal, lengths, literal_count, 15u) &&
           build_huffman(distance, lengths + literal_count, distance_count, 15u);
}

static int decode_compressed_block(DeflateBits *bits, const DeflateHuffman *literal,
                                   const DeflateHuffman *distance, unsigned char *output,
                                   uint32_t output_size, uint32_t *output_position)
{
    static const unsigned short length_base[29] = {3u,  4u,  5u,  6u,   7u,   8u,   9u,   10u,  11u, 13u,
                                                   15u, 17u, 19u, 23u,  27u,  31u,  35u,  43u,  51u, 59u,
                                                   67u, 83u, 99u, 115u, 131u, 163u, 195u, 227u, 258u};
    static const unsigned char length_extra[29] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 1u, 1u, 1u, 1u, 2u, 2u, 2u,
                                                   2u, 3u, 3u, 3u, 3u, 4u, 4u, 4u, 4u, 5u, 5u, 5u, 5u, 0u};
    static const unsigned short distance_base[30] = {1u,    2u,    3u,    4u,     5u,     7u,    9u,    13u,
                                                     17u,   25u,   33u,   49u,    65u,    97u,   129u,  193u,
                                                     257u,  385u,  513u,  769u,   1025u,  1537u, 2049u, 3073u,
                                                     4097u, 6145u, 8193u, 12289u, 16385u, 24577u};
    static const unsigned char distance_extra[30] = {0u, 0u, 0u,  0u,  1u,  1u,  2u,  2u,  3u,  3u,
                                                     4u, 4u, 5u,  5u,  6u,  6u,  7u,  7u,  8u,  8u,
                                                     9u, 9u, 10u, 10u, 11u, 11u, 12u, 12u, 13u, 13u};
    uint32_t position;
    unsigned int symbol;
    unsigned int extra;
    unsigned int length;
    unsigned int distance_value;
    unsigned int index;

    position = *output_position;
    for (;;) {
        if (!decode_symbol(bits, literal, &symbol))
            return 0;
        if (symbol < 256u) {
            if (position >= output_size)
                return 0;
            if (output != 0)
                output[position] = (unsigned char)symbol;
            ++position;
            continue;
        }
        if (symbol == 256u)
            break;
        if (symbol < 257u || symbol > 285u)
            return 0;
        symbol -= 257u;
        length = length_base[symbol];
        if (length_extra[symbol] != 0u) {
            if (!read_bits(bits, length_extra[symbol], &extra))
                return 0;
            length += extra;
        }
        if (!decode_symbol(bits, distance, &symbol) || symbol >= 30u)
            return 0;
        distance_value = distance_base[symbol];
        if (distance_extra[symbol] != 0u) {
            if (!read_bits(bits, distance_extra[symbol], &extra))
                return 0;
            distance_value += extra;
        }
        if (distance_value == 0u || distance_value > position || length > output_size - position)
            return 0;
        for (index = 0u; index < length; ++index) {
            if (output != 0)
                output[position] = output[position - distance_value];
            ++position;
        }
    }
    *output_position = position;
    return 1;
}

static uint32_t adler32(const unsigned char *bytes, uint32_t size)
{
    uint32_t first;
    uint32_t second;
    uint32_t index;

    first = 1u;
    second = 0u;
    for (index = 0u; index < size; ++index) {
        first += bytes[index];
        if (first >= 65521u)
            first -= 65521u;
        second += first;
        if (second >= 65521u)
            second %= 65521u;
    }
    return (second << 16) | first;
}

int fe_deflate_inflate(const unsigned char *input, uint32_t input_size, unsigned char *output,
                        uint32_t output_capacity, uint32_t *out_input_size, uint32_t *out_output_size)
{
    DeflateBits bits;
    DeflateHuffman literal;
    DeflateHuffman distance;
    uint32_t output_position;
    unsigned int final_block;
    unsigned int block_type;
    unsigned int value;
    unsigned int length;
    unsigned int inverse_length;
    uint32_t index;

    if (input == 0 || out_input_size == 0 || out_output_size == 0 || input_size == 0u)
        return 0;
    *out_input_size = 0u;
    *out_output_size = 0u;
    bits.bytes = input;
    bits.size = input_size;
    bits.bit_position = 0u;
    output_position = 0u;
    final_block = 0u;
    while (!final_block) {
        if (!read_bits(&bits, 1u, &final_block) || !read_bits(&bits, 2u, &block_type))
            return 0;
        if (block_type == 0u) {
            bits.bit_position = (bits.bit_position + 7u) & ~7u;
            if (!read_bits(&bits, 16u, &length) || !read_bits(&bits, 16u, &inverse_length) ||
                (length ^ 0xffffu) != inverse_length || length > output_capacity - output_position)
                return 0;
            for (index = 0u; index < length; ++index) {
                if (!read_bits(&bits, 8u, &value))
                    return 0;
                if (output != 0)
                    output[output_position] = (unsigned char)value;
                ++output_position;
            }
        } else if (block_type == 1u) {
            if (!fixed_trees(&literal, &distance) ||
                !decode_compressed_block(&bits, &literal, &distance, output, output_capacity, &output_position))
                return 0;
        } else if (block_type == 2u) {
            if (!dynamic_trees(&bits, &literal, &distance) ||
                !decode_compressed_block(&bits, &literal, &distance, output, output_capacity, &output_position))
                return 0;
        } else {
            return 0;
        }
    }
    if (output_position > output_capacity || bits.bit_position > UINT32_MAX - 7u)
        return 0;
    *out_input_size = (bits.bit_position + 7u) / 8u;
    *out_output_size = output_position;
    return *out_input_size <= input_size;
}

int fe_zlib_inflate(const unsigned char *input, uint32_t input_size, unsigned char *output,
                     uint32_t output_size)
{
    uint32_t expected_adler, actual_adler, deflate_size, inflated_size;
    if (input == 0 || output == 0 || input_size < 6u || (input[0] & 15u) != 8u || (input[0] >> 4) > 7u ||
        ((((unsigned int)input[0] << 8) | input[1]) % 31u) != 0u || (input[1] & 32u) != 0u)
        return 0;
    if (!fe_deflate_inflate(input + 2u, input_size - 6u, output, output_size, &deflate_size, &inflated_size) ||
        deflate_size != input_size - 6u || inflated_size != output_size)
        return 0;
    expected_adler = ((uint32_t)input[input_size - 4u] << 24) | ((uint32_t)input[input_size - 3u] << 16) |
                     ((uint32_t)input[input_size - 2u] << 8) | input[input_size - 1u];
    actual_adler = adler32(output, output_size);
    return actual_adler == expected_adler;
}
