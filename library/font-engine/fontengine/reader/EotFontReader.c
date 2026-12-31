#include "fontengine/reader/EotFontReader.h"
#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/EotMtxBlocks.h"
#include "eot_mtx/writeFontFile.h"

#include <stdlib.h>
#include <string.h>

#define FE_EOT_MAX_BYTES (128u * 1024u * 1024u)
#define FE_EOT_COMPRESSED 0x00000004u
#define FE_EOT_EMBEDEUDC 0x00000020u
#define FE_EOT_XOR 0x10000000u
#define FE_EOT_ROOT_CHECKSUM_XOR 0x50475342u

struct FontEngineEotView {
    FontEngineEotInfo info;
    unsigned char *owned_sfnt;
    unsigned char *owned_eudc_sfnt;
    unsigned char *owned_family;
    unsigned char *owned_style;
};

static uint16_t read_le16(const unsigned char *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t read_le32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int valid_eot_header(const unsigned char *bytes, uint32_t size)
{
    uint32_t version;
    uint32_t flags;
    uint32_t index;

    if (bytes == 0 || size < 82u || size > FE_EOT_MAX_BYTES)
        return 0;
    version = read_le32(bytes + 8u);
    flags = read_le32(bytes + 12u);
    if (version != 0x00010000u && version != 0x00020001u && version != 0x00020002u)
        return 0;
    if (version == 0x00010000u && (flags & FE_EOT_EMBEDEUDC) != 0u)
        return 0;
    if (read_le32(bytes) != size || read_le32(bytes + 4u) > size - 82u || read_le16(bytes + 34u) != 0x504cu ||
        read_le16(bytes + 80u) != 0u)
        return 0;
    for (index = 64u; index < 80u; index += 4u)
        if (read_le32(bytes + index) != 0u)
            return 0;
    return 1;
}

static int append_utf8(unsigned char *out, uint32_t *length, uint32_t codepoint)
{
    uint32_t at = *length;
    if (codepoint <= 0x7fu) {
        out[at++] = (unsigned char)codepoint;
    } else if (codepoint <= 0x7ffu) {
        out[at++] = (unsigned char)(0xc0u | (codepoint >> 6));
        out[at++] = (unsigned char)(0x80u | (codepoint & 0x3fu));
    } else if (codepoint <= 0xffffu) {
        out[at++] = (unsigned char)(0xe0u | (codepoint >> 12));
        out[at++] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
        out[at++] = (unsigned char)(0x80u | (codepoint & 0x3fu));
    } else if (codepoint <= 0x10ffffu) {
        out[at++] = (unsigned char)(0xf0u | (codepoint >> 18));
        out[at++] = (unsigned char)(0x80u | ((codepoint >> 12) & 0x3fu));
        out[at++] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
        out[at++] = (unsigned char)(0x80u | (codepoint & 0x3fu));
    } else {
        return 0;
    }
    *length = at;
    return 1;
}

static int take_string(const unsigned char *bytes, uint32_t size, uint32_t *offset, unsigned char **out_text,
                       uint32_t *out_length)
{
    uint32_t length;
    uint32_t input;
    uint32_t output = 0u;
    unsigned char *text;

    if (*offset > size || size - *offset < 4u || read_le16(bytes + *offset) != 0u)
        return 0;
    length = read_le16(bytes + *offset + 2u);
    *offset += 4u;
    if ((length & 1u) != 0u || length > size - *offset)
        return 0;
    text = (unsigned char *)malloc((size_t)length * 2u + 1u);
    if (text == 0)
        return 0;
    for (input = 0u; input < length; input += 2u) {
        uint32_t codepoint = read_le16(bytes + *offset + input);
        if (codepoint >= 0xd800u && codepoint <= 0xdbffu) {
            uint32_t low;
            if (length - input < 4u) {
                free(text);
                return 0;
            }
            low = read_le16(bytes + *offset + input + 2u);
            if (low < 0xdc00u || low > 0xdfffu) {
                free(text);
                return 0;
            }
            codepoint = 0x10000u + ((codepoint - 0xd800u) << 10) + (low - 0xdc00u);
            input += 2u;
        } else if (codepoint >= 0xdc00u && codepoint <= 0xdfffu) {
            free(text);
            return 0;
        }
        if (!append_utf8(text, &output, codepoint)) {
            free(text);
            return 0;
        }
    }
    text[output] = 0u;
    *offset += length;
    *out_text = text;
    *out_length = output;
    return 1;
}

static int take_root_string(const unsigned char *bytes, uint32_t size, uint32_t *offset,
                            const unsigned char **root_bytes, uint32_t *root_size)
{
    uint32_t length;
    if (*offset > size || size - *offset < 4u || read_le16(bytes + *offset) != 0u)
        return 0;
    length = read_le16(bytes + *offset + 2u);
    *offset += 4u;
    if ((length & 1u) != 0u || length > size - *offset)
        return 0;
    *root_bytes = bytes + *offset;
    *root_size = length;
    *offset += length;
    return 1;
}

static uint32_t root_string_checksum(const unsigned char *bytes, uint32_t size)
{
    uint32_t checksum = 0u;
    uint32_t index;
    for (index = 0u; index < size; ++index)
        checksum += bytes[index];
    return checksum ^ FE_EOT_ROOT_CHECKSUM_XOR;
}

static FontEngineStatus decode_font_data(const unsigned char *bytes, uint32_t byte_count, uint32_t flags,
                                            unsigned char **owned_bytes, const unsigned char **out_bytes,
                                            uint32_t *out_byte_count)
{
    if (owned_bytes == 0 || out_bytes == 0 || out_byte_count == 0 || (bytes == 0 && byte_count != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *owned_bytes = 0;
    *out_bytes = 0;
    *out_byte_count = 0u;
    if (byte_count == 0u)
        return FONT_ENGINE_OK;
    if ((flags & FE_EOT_COMPRESSED) != 0u) {
        EotMtxBlocks blocks;
        const unsigned char xor_mask = (flags & FE_EOT_XOR) != 0u ? 0x50u : 0u;
        enum EOTError eot_status;
        unsigned decoded_size = 0u;
        if (!fe_eot_mtx_split_blocks(bytes, byte_count, xor_mask, &blocks))
            return FONT_ENGINE_INVALID_FONT;
        eot_status = writeFontBuffer((unsigned char *)bytes, byte_count, 1, (flags & FE_EOT_XOR) != 0u,
                                     owned_bytes, &decoded_size);
        if (eot_status == EOT_CANT_ALLOCATE_MEMORY)
            return FONT_ENGINE_OUT_OF_MEMORY;
        if (eot_status != EOT_SUCCESS)
            return FONT_ENGINE_INVALID_FONT;
        *out_bytes = *owned_bytes;
        *out_byte_count = (uint32_t)decoded_size;
        return FONT_ENGINE_OK;
    }
    if ((flags & FE_EOT_XOR) != 0u) {
        uint32_t index;
        *owned_bytes = (unsigned char *)malloc(byte_count);
        if (*owned_bytes == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        for (index = 0u; index < byte_count; ++index)
            (*owned_bytes)[index] = (unsigned char)(bytes[index] ^ 0x50u);
        *out_bytes = *owned_bytes;
    } else {
        *out_bytes = bytes;
    }
    *out_byte_count = byte_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_eot(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineEotView **out_view)
{
    FontEngineEotView *view;
    unsigned char *ignored_one = 0;
    unsigned char *ignored_two = 0;
    uint32_t ignored_length;
    uint32_t version;
    uint32_t flags;
    uint32_t font_size;
    FontEngineStatus decode_status;
    uint32_t eudc_size = 0u;
    uint32_t eudc_flags = 0u;
    uint32_t eudc_codepage = 0u;
    uint32_t offset = 80u;
    const unsigned char *root_bytes = 0;
    uint32_t root_size = 0u;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (!valid_eot_header(bytes, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    version = read_le32(bytes + 8u);
    flags = read_le32(bytes + 12u);
    font_size = read_le32(bytes + 4u);
    view = (FontEngineEotView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (!take_string(bytes, byte_count, &offset, &view->owned_family, &view->info.family_length) ||
        !take_string(bytes, byte_count, &offset, &view->owned_style, &view->info.style_length) ||
        !take_string(bytes, byte_count, &offset, &ignored_one, &ignored_length) ||
        !take_string(bytes, byte_count, &offset, &ignored_two, &ignored_length))
        goto invalid;
    view->info.family_utf8 = view->owned_family;
    view->info.style_utf8 = view->owned_style;
    free(ignored_one);
    free(ignored_two);
    ignored_one = 0;
    ignored_two = 0;
    if (version != 0x00010000u && !take_root_string(bytes, byte_count, &offset, &root_bytes, &root_size))
        goto invalid;
    if (version == 0x00020002u) {
        uint32_t signature_size;
        if (offset > byte_count || byte_count - offset < 20u)
            goto invalid;
        if (read_le32(bytes + offset) != root_string_checksum(root_bytes, root_size))
            goto invalid;
        eudc_codepage = read_le32(bytes + offset + 4u);
        if (read_le16(bytes + offset + 8u) != 0u)
            goto invalid;
        signature_size = read_le16(bytes + offset + 10u);
        if (signature_size != 0u)
            goto invalid;
        offset += 12u;
        if (offset > byte_count || byte_count - offset < 8u)
            goto invalid;
        eudc_flags = read_le32(bytes + offset);
        eudc_size = read_le32(bytes + offset + 4u);
        offset += 8u;
        if (eudc_size > byte_count - offset)
            goto invalid;
        /* The container XOR flag applies to both font data arrays. */
        decode_status = decode_font_data(bytes + offset, eudc_size, eudc_flags | (flags & FE_EOT_XOR),
                                         &view->owned_eudc_sfnt,
                                         &view->info.eudc_sfnt_bytes, &view->info.eudc_sfnt_byte_count);
        if (decode_status == FONT_ENGINE_OUT_OF_MEMORY)
            goto memory_error;
        if (decode_status != FONT_ENGINE_OK)
            goto invalid;
        offset += eudc_size;
    }
    if (offset > byte_count || byte_count - offset != font_size)
        goto invalid;
    decode_status = decode_font_data(bytes + offset, font_size, flags, &view->owned_sfnt,
                                     &view->info.sfnt_bytes, &view->info.sfnt_byte_count);
    if (decode_status == FONT_ENGINE_OUT_OF_MEMORY)
        goto memory_error;
    if (decode_status != FONT_ENGINE_OK)
        goto invalid;
    view->info.root_string_utf16le_bytes = root_bytes;
    view->info.root_string_byte_count = root_size;
    view->info.eudc_codepage = eudc_codepage;
    view->info.eudc_flags = eudc_flags;
    view->info.fs_type = read_le16(bytes + 32u);
    view->info.struct_size = (uint32_t)sizeof(view->info);
    view->info.version = FONT_ENGINE_READER_ABI_VERSION;
    view->info.eot_version = version;
    view->info.flags = flags;
    *out_view = view;
    return FONT_ENGINE_OK;

memory_error:
    free(ignored_one);
    free(ignored_two);
    free(view->owned_eudc_sfnt);
    free(view->owned_sfnt);
    free(view->owned_family);
    free(view->owned_style);
    free(view);
    return FONT_ENGINE_OUT_OF_MEMORY;
invalid:
    free(ignored_one);
    free(ignored_two);
    free(view->owned_eudc_sfnt);
    free(view->owned_sfnt);
    free(view->owned_family);
    free(view->owned_style);
    free(view);
    return FONT_ENGINE_INVALID_FONT;
}

void font_engine_close_eot(FontEngineEotView *view)
{
    if (view != 0) {
        free((void *)view->info.family_utf8);
        free((void *)view->info.style_utf8);
        free(view->owned_sfnt);
        free(view->owned_eudc_sfnt);
        free(view);
    }
}

FontEngineStatus font_engine_eot_info(const FontEngineEotView *view, FontEngineEotInfo *out_info)
{
    uint32_t caller_size;
    if (view == 0 || out_info == 0 || out_info->struct_size < FONT_ENGINE_EOT_INFO_V1_SIZE ||
        out_info->version != FONT_ENGINE_READER_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    caller_size = out_info->struct_size;
    if (caller_size > sizeof(view->info))
        caller_size = (uint32_t)sizeof(view->info);
    memcpy(out_info, &view->info, caller_size);
    return FONT_ENGINE_OK;
}
