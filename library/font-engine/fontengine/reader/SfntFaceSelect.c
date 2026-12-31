#include "fontengine/reader/SfntFaceSelect.h"
#include "fontengine/reader/SfntDsig.h"

#define FE_TTC_FACE_LIMIT 4096u
#define FE_TTC_DSIG_TAG 0x44534947u

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int ttc_dsig_is_valid(const unsigned char *bytes, uint32_t byte_count,
                             uint32_t header_end)
{
    uint32_t tag;
    uint32_t length;
    uint32_t offset;
    uint32_t index;

    if (header_end > byte_count || byte_count - header_end < 12u)
        return 0;
    tag = read_be32(bytes + header_end);
    length = read_be32(bytes + header_end + 4u);
    offset = read_be32(bytes + header_end + 8u);
    if (tag == 0u && length == 0u && offset == 0u)
        return 1;
    if (tag != FE_TTC_DSIG_TAG || length < 8u || offset < header_end + 12u ||
        (offset & 3u) != 0u || offset > byte_count || length > byte_count - offset ||
        byte_count - offset - length > 3u)
        return 0;
    for (index = 0u; index < byte_count - offset - length; ++index)
        if (bytes[offset + length + index] != 0u)
            return 0;
    return fe_sfnt_dsig_validate(bytes + offset, length);
}

int fe_sfnt_select_face_offset(const unsigned char *bytes, uint32_t byte_count, uint32_t face_index,
                                uint32_t *out_offset)
{
    uint32_t count;
    uint32_t version;
    uint32_t header_size;

    if (bytes == 0 || byte_count < 4u || out_offset == 0)
        return 0;
    if (read_be32(bytes) != 0x74746366u) {
        if (face_index != 0u)
            return 0;
        *out_offset = 0u;
        return 1;
    }
    if (byte_count < 12u)
        return 0;
    version = read_be32(bytes + 4u);
    count = read_be32(bytes + 8u);
    if ((version != 0x00010000u && version != 0x00020000u) || count == 0u || count > FE_TTC_FACE_LIMIT ||
        face_index >= count || count > (byte_count - 12u) / 4u)
        return 0;
    header_size = 12u + count * 4u;
    if (version == 0x00020000u) {
        if (header_size > byte_count || byte_count - header_size < 12u)
            return 0;
        if (!ttc_dsig_is_valid(bytes, byte_count, header_size))
            return 0;
        header_size += 12u;
    }
    *out_offset = read_be32(bytes + 12u + face_index * 4u);
    return *out_offset >= header_size && *out_offset <= byte_count && byte_count - *out_offset >= 12u;
}
