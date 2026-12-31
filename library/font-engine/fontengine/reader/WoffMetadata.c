#include "fontengine/reader/WoffMetadata.h"
#include "fontengine/reader/ZlibInflate.h"

#include <brotli/decode.h>
#include <stdlib.h>
#include <string.h>

static uint32_t read_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int brotli_exact(const unsigned char *input, uint32_t length, unsigned char *output, uint32_t size)
{
    BrotliDecoderState *decoder = BrotliDecoderCreateInstance(0, 0, 0);
    BrotliDecoderResult result;
    size_t available_in = length, available_out = size, total = 0u;
    const unsigned char *next_in = input;
    unsigned char *next_out = output;
    if (decoder == 0)
        return -1;
    result =
        BrotliDecoderDecompressStream(decoder, &available_in, &next_in, &available_out, &next_out, &total);
    BrotliDecoderDestroyInstance(decoder);
    return result == BROTLI_DECODER_RESULT_SUCCESS && available_in == 0u && total == size;
}

FontEngineStatus fe_woff_read_block(const unsigned char *source, uint32_t source_size,
                                        FontEngineWoffBlock block, unsigned char *buffer,
                                        uint32_t capacity, uint32_t *out_required)
{
    uint32_t meta, compressed, original, private_offset, private_size, offset, size;
    int woff2, decoded;
    unsigned char *xml;
    if (source == 0 || source_size < 44u ||
        (memcmp(source, "wOFF", 4u) != 0 && memcmp(source, "wOF2", 4u) != 0))
        return FONT_ENGINE_UNSUPPORTED;
    woff2 = memcmp(source, "wOF2", 4u) == 0;
    if (woff2 && source_size < 48u)
        return FONT_ENGINE_NOT_FOUND;
    meta = read_be32(source + (woff2 ? 28u : 24u));
    compressed = read_be32(source + (woff2 ? 32u : 28u));
    original = read_be32(source + (woff2 ? 36u : 32u));
    private_offset = read_be32(source + (woff2 ? 40u : 36u));
    private_size = read_be32(source + (woff2 ? 44u : 40u));
    if (block == FONT_ENGINE_WOFF_PRIVATE_DATA) {
        offset = private_offset;
        size = private_size;
        if (offset == 0u || size == 0u || offset > source_size || size > source_size - offset)
            return FONT_ENGINE_NOT_FOUND;
        *out_required = size;
        if (capacity < size)
            return FONT_ENGINE_BUFFER_TOO_SMALL;
        memcpy(buffer, source + offset, size);
        return FONT_ENGINE_OK;
    }
    if (meta == 0u || compressed == 0u || original == 0u || meta > source_size ||
        compressed > source_size - meta)
        return FONT_ENGINE_NOT_FOUND;
    if (original > FE_WOFF_METADATA_MAX_BYTES)
        return FONT_ENGINE_UNSUPPORTED;
    xml = (unsigned char *)malloc(original);
    if (xml == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    decoded = woff2 ? brotli_exact(source + meta, compressed, xml, original)
                    : fe_zlib_inflate(source + meta, compressed, xml, original);
    if (decoded < 0) {
        free(xml);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    if (!decoded || !fe_woff_metadata_xml_valid(xml, original)) {
        free(xml);
        return FONT_ENGINE_NOT_FOUND;
    }
    *out_required = original;
    if (capacity < original) {
        free(xml);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    memcpy(buffer, xml, original);
    free(xml);
    return FONT_ENGINE_OK;
}
