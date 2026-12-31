#include "fontengine/reader/ShpFontInternal.h"

#include <stdlib.h>
#include <string.h>

#define SHX_MAX_BYTES (16u * 1024u * 1024u)
#define SHX_MAX_TOTAL_PROGRAM (4u * 1024u * 1024u)

typedef struct ShxRecord {
    uint16_t code;
    uint32_t size;
    uint32_t offset;
} ShxRecord;

static uint16_t read_le16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] | ((uint16_t)bytes[offset + 1u] << 8));
}

static uint32_t read_le32(const unsigned char *bytes, uint32_t offset)
{
    return (uint32_t)read_le16(bytes, offset) | ((uint32_t)read_le16(bytes, offset + 2u) << 16);
}

int fe_shp_header_kind(const unsigned char *bytes, uint32_t byte_count, int *unicode, int *bigfont)
{
    uint32_t marker = 0u;
    uint32_t length;
    if (bytes == 0 || unicode == 0 || byte_count < 30u)
        return 0;
    while (marker + 2u < byte_count && marker < 28u &&
           !(bytes[marker] == '\r' && bytes[marker + 1u] == '\n' && bytes[marker + 2u] == 0x1au))
        ++marker;
    if (marker >= 28u || marker + 2u >= byte_count)
        return 0;
    length = marker;
    *unicode = 0;
    if (bigfont != 0) *bigfont = 0;
    if (length == 22u && memcmp(bytes, "AutoCAD-86 bigfont 1.0", length) == 0) {
        if (bigfont != 0) *bigfont = 1;
        return 1;
    }
    if ((length == 21u && memcmp(bytes, "AutoCAD-86 shapes 1.0", length) == 0) ||
        (length == 21u && memcmp(bytes, "AutoCAD-86 shapes 1.1", length) == 0))
        return 1;
    if (length == 22u && memcmp(bytes, "AutoCAD-86 unifont 1.0", length) == 0) {
        *unicode = 1;
        return 1;
    }
    return 0;
}

static int parse_metrics(const unsigned char *bytes, uint32_t length, int unicode,
                         FontEngineShpView *view)
{
    uint32_t name_end = 0u, expected = unicode ? 6u : 4u;
    while (name_end < length && bytes[name_end] != 0u) ++name_end;
    if (name_end == length || length - name_end - 1u != expected || name_end == 0u || name_end >= 256u)
        return 0;
    memcpy(view->name, bytes, name_end);
    view->name_length = name_end;
    view->above = bytes[name_end + 1u];
    view->below = bytes[name_end + 2u];
    view->modes = bytes[name_end + 3u];
    if (view->above == 0u || view->above > 127u || view->below > 127u ||
        (view->modes != 0u && view->modes != 2u)) return 0;
    if (unicode) {
        view->encoding = bytes[name_end + 4u];
        view->embedding_type = bytes[name_end + 5u];
        /* Autodesk UNIFONT: 2 denotes a shape file; embedding bits 1 and 2 may be combined. */
        if (view->encoding > 2u || view->embedding_type > 3u || bytes[name_end + 6u] != 0u) return 0;
    } else if (bytes[name_end + 4u] != 0u) {
        return 0;
    }
    return 1;
}

static int split_glyph(const unsigned char *bytes, uint32_t length, unsigned char *name,
                       uint32_t *name_length, uint32_t *program_offset)
{
    uint32_t end = 0u, index;
    *name_length = 0u;
    name[0] = 0u;
    if (length == 0u) return 0;
    if (bytes[0] == 0u) {
        *program_offset = 1u;
        return length > 1u;
    }
    while (end < length && bytes[end] != 0u) ++end;
    if (end > 0u && end < length) {
        if (end < 256u) {
            for (index = 0u; index < end; ++index)
                if (bytes[index] < 0x20u || bytes[index] > 0x7eu) break;
        } else {
            index = 0u;
        }
        if (index == end) {
            memcpy(name, bytes, end);
            name[end] = 0u;
            *name_length = end;
        }
        *program_offset = end + 1u;
        return *program_offset < length;
    }
    *program_offset = 0u;
    return 1;
}

static int validate_and_add(FontEngineShpView *view, uint16_t code,
                            const unsigned char *name, uint32_t name_length,
                            uint16_t *instructions, uint32_t instruction_count,
                            int bigfont, uint16_t **references, uint32_t *reference_count,
                            uint32_t *reference_capacity)
{
    ShpGlyph glyph;
    memset(&glyph, 0, sizeof(glyph));
    if (name_length >= sizeof(glyph.name) ||
        !fe_shp_validate_glyph(instructions, instruction_count, bigfont, references,
                                reference_count, reference_capacity))
        return 0;
    glyph.code = code;
    glyph.name_length = name_length;
    if (name_length != 0u) memcpy(glyph.name, name, name_length);
    glyph.instructions = instructions;
    glyph.instruction_count = instruction_count;
    return fe_shp_append_glyph(view, &glyph);
}

static int parse_unifont(const unsigned char *bytes, uint32_t byte_count,
                         FontEngineShpView *view)
{
    uint32_t count, info_length, offset, index, total = 0u;
    uint16_t *references = 0;
    uint32_t reference_count = 0u, reference_capacity = 0u;
    int ok = 0;
    unsigned char seen_codes[8192];
    memset(seen_codes, 0, sizeof(seen_codes));
    if (byte_count < 31u) return 0;
    count = read_le32(bytes, 25u);
    info_length = read_le16(bytes, 29u);
    if (count < 2u || count > 65536u || info_length == 0u || 31u + info_length > byte_count ||
        !parse_metrics(bytes + 31u, info_length, 1, view)) return 0;
    view->flags = 3u;
    offset = 31u + info_length;
    for (index = 1u; index < count; ++index) {
        uint16_t code, size, *instructions = 0;
        uint32_t program_offset, instruction_count = 0u, name_length = 0u;
        unsigned char name[256];
        if (offset > byte_count - 4u) goto done;
        code = read_le16(bytes, offset);
        if (seen_codes[code >> 3] & (unsigned char)(1u << (code & 7u))) goto done;
        seen_codes[code >> 3] |= (unsigned char)(1u << (code & 7u));
        size = read_le16(bytes, offset + 2u);
        offset += 4u;
        if (size == 0u || size > byte_count - offset || total > SHX_MAX_TOTAL_PROGRAM - size ||
            !split_glyph(bytes + offset, size, name, &name_length, &program_offset)) goto done;
        if (!fe_shp_parse_program(bytes + offset + program_offset, size - program_offset,
                                   1, 0, &instructions, &instruction_count)) goto done;
        if (!validate_and_add(view, code, name, name_length, instructions, instruction_count, 0,
                              &references, &reference_count, &reference_capacity)) {
            free(instructions);
            goto done;
        }
        total += size;
        offset += size;
    }
    for (index = 0u; index < reference_count; ++index)
        if ((seen_codes[references[index] >> 3] &
             (unsigned char)(1u << (references[index] & 7u))) == 0u)
            goto done;
    if (offset != byte_count && !(byte_count - offset == 3u &&
        ((memcmp(bytes + offset, "EOF", 3u) == 0) ||
         (memcmp(bytes + offset, "\r\n\x1a", 3u) == 0)))) goto done;
    ok = view->glyph_count != 0u;
done:
    free(references);
    return ok;
}

int fe_shp_parse_shx(const unsigned char *bytes, uint32_t byte_count,
                      FontEngineShpView *view)
{
    uint32_t marker = 0u, signature_end, trailer, count, directory_offset, offset;
    uint32_t index, total = 0u;
    int unicode = 0, bigfont = 0, shapes;
    uint16_t *references = 0;
    uint32_t reference_count = 0u, reference_capacity = 0u;
    unsigned char seen_codes[8192];
    int header_seen = 0;
    int ok = 0;
    ShxRecord *records = 0;
    if (bytes == 0 || view == 0 || byte_count < 32u || byte_count > SHX_MAX_BYTES ||
        !fe_shp_header_kind(bytes, byte_count, &unicode, &bigfont) || bigfont) return 0;
    while (marker + 2u < byte_count && !(bytes[marker] == '\r' && bytes[marker + 1u] == '\n' && bytes[marker + 2u] == 0x1au))
        ++marker;
    signature_end = marker + 3u;
    trailer = byte_count;
    if (byte_count >= 3u && (memcmp(bytes + byte_count - 3u, "EOF", 3u) == 0 ||
        memcmp(bytes + byte_count - 3u, "\r\n\x1a", 3u) == 0)) trailer -= 3u;
    if (unicode) {
        ok = parse_unifont(bytes, byte_count, view);
        return ok;
    }
    shapes = marker == 21u && memcmp(bytes, "AutoCAD-86 shapes 1.", 20u) == 0;
    directory_offset = signature_end;
    if (shapes) {
        uint16_t first, last;
        if (signature_end > trailer || trailer - signature_end < 6u) return 0;
        first = read_le16(bytes, signature_end);
        last = read_le16(bytes, signature_end + 2u);
        count = read_le16(bytes, signature_end + 4u);
        if (first > last || count == 0u || count > (uint32_t)(last - first + 1u)) return 0;
        directory_offset += 6u;
    } else {
        if (signature_end > trailer || trailer - signature_end < 2u) return 0;
        count = read_le16(bytes, signature_end);
        directory_offset += 2u;
    }
    if (count == 0u || count > 65535u || directory_offset > trailer ||
        count > (trailer - directory_offset) / 4u) return 0;
    records = (ShxRecord *)calloc(count, sizeof(*records));
    if (records == 0) return 0;
    memset(seen_codes, 0, sizeof(seen_codes));
    offset = directory_offset;
    for (index = 0u; index < count; ++index) {
        records[index].code = read_le16(bytes, offset);
        records[index].size = read_le16(bytes, offset + 2u);
        offset += 4u;
    }
    for (index = 0u; index < count; ++index) {
        unsigned char name[256];
        uint32_t name_length = 0u, program_offset, instruction_count = 0u;
        uint16_t *instructions = 0;
        if (seen_codes[records[index].code >> 3] & (unsigned char)(1u << (records[index].code & 7u)))
            goto done;
        if (records[index].size < 2u || offset > trailer || records[index].size > trailer - offset ||
            total > SHX_MAX_TOTAL_PROGRAM - records[index].size) goto done;
        seen_codes[records[index].code >> 3] |= (unsigned char)(1u << (records[index].code & 7u));
        if (records[index].code == 0u) {
            if (header_seen || !parse_metrics(bytes + offset, records[index].size, 0, view)) goto done;
            header_seen = 1;
            view->flags = 1u;
            seen_codes[0] &= 0xfeu;
        } else {
            if (!split_glyph(bytes + offset, records[index].size, name, &name_length, &program_offset) ||
                !fe_shp_parse_program(bytes + offset + program_offset, records[index].size - program_offset,
                                       0, 0, &instructions, &instruction_count) ||
                !validate_and_add(view, records[index].code, name, name_length, instructions,
                                  instruction_count, 0, &references, &reference_count, &reference_capacity)) {
                free(instructions);
                goto done;
            }
        }
        total += records[index].size;
        offset += records[index].size;
    }
    if (offset != trailer) goto done;
    for (index = 0u; index < reference_count; ++index)
        if ((seen_codes[references[index] >> 3] & (unsigned char)(1u << (references[index] & 7u))) == 0u)
            goto done;
    ok = header_seen && view->glyph_count != 0u;
done:
    free(records);
    free(references);
    return ok;
}

