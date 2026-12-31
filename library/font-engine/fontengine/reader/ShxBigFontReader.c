#include "fontengine/reader/ShpFontInternal.h"

#include <stdlib.h>
#include <string.h>

#define SHX_BIGFONT_MAX_BYTES (16u * 1024u * 1024u)

typedef struct BigFontRecord {
    uint16_t code;
    uint32_t size;
    uint32_t offset;
} BigFontRecord;

static uint16_t read_le16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] | ((uint16_t)bytes[offset + 1u] << 8));
}

static uint32_t read_le32(const unsigned char *bytes, uint32_t offset)
{
    return (uint32_t)read_le16(bytes, offset) | ((uint32_t)read_le16(bytes, offset + 2u) << 16);
}

static int split_glyph(const unsigned char *bytes, uint32_t length, unsigned char *name,
                       uint32_t *name_length, uint32_t *program_offset)
{
    uint32_t end = 0u, index;
    *name_length = 0u;
    name[0] = 0u;
    if (length == 0u) return 0;
    if (bytes[0] == 0u) { *program_offset = 1u; return length > 1u; }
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

static int compare_record_offset(const void *left, const void *right)
{
    const BigFontRecord *a = (const BigFontRecord *)left;
    const BigFontRecord *b = (const BigFontRecord *)right;
    if (a->offset < b->offset) return -1;
    if (a->offset > b->offset) return 1;
    return 0;
}

static int parse_bigfont_metrics(const unsigned char *bytes, uint32_t length,
                                FontEngineShpView *view)
{
    uint32_t name_end = 0u, tail_start, tail_length;
    unsigned char above, below, modes;
    while (name_end < length && bytes[name_end] != 0u) ++name_end;
    if (name_end == length || name_end == 0u || name_end >= sizeof(view->name)) return 0;
    memcpy(view->name, bytes, name_end);
    view->name_length = name_end;
    tail_start = name_end + 1u;
    tail_length = length - tail_start;
    while (tail_length > 3u && bytes[tail_start] == 0u) {
        ++tail_start;
        --tail_length;
    }
    if (tail_length == 5u && bytes[tail_start + 1u] == 0u) {
        above = bytes[tail_start];
        below = 0u;
        modes = bytes[tail_start + 2u];
    } else if (tail_length == 4u) {
        above = bytes[tail_start];
        below = bytes[tail_start + 1u];
        modes = bytes[tail_start + 2u];
    } else if (tail_length == 3u) {
        above = bytes[tail_start];
        below = 0u;
        modes = bytes[tail_start + 1u];
    } else {
        return 0;
    }
    if (bytes[length - 1u] != 0u || above == 0u) return 0;
    view->above = above;
    view->below = below;
    view->modes = modes;
    return 1;
}

static int add_bigfont_glyph(FontEngineShpView *view, const unsigned char *bytes,
                             const BigFontRecord *record, uint16_t **references,
                             uint32_t *reference_count, uint32_t *reference_capacity)
{
    unsigned char name[256];
    uint32_t name_length, program_offset, instruction_count;
    uint16_t *instructions = 0;
    ShpGlyph glyph;
    if (!split_glyph(bytes + record->offset, record->size, name, &name_length, &program_offset) ||
        !fe_shp_parse_program(bytes + record->offset + program_offset, record->size - program_offset,
                               0, 1, &instructions, &instruction_count) ||
        !fe_shp_validate_glyph(instructions, instruction_count, 1, references,
                                reference_count, reference_capacity)) {
        free(instructions);
        return 0;
    }
    memset(&glyph, 0, sizeof(glyph));
    glyph.code = record->code;
    glyph.name_length = name_length;
    if (name_length != 0u) memcpy(glyph.name, name, name_length);
    glyph.instructions = instructions;
    glyph.instruction_count = instruction_count;
    if (!fe_shp_append_glyph(view, &glyph)) {
        free(instructions);
        return 0;
    }
    return 1;
}

int fe_shp_parse_bigfont(const unsigned char *bytes, uint32_t byte_count,
                          FontEngineShpView *view)
{
    uint32_t marker = 0u, signature_end, entry_size, record_count, range_count;
    uint32_t ranges_end, index_end, index, record_used = 0u, previous_end = 0u;
    uint32_t reference_count = 0u, reference_capacity = 0u;
    uint16_t *references = 0;
    BigFontRecord *records = 0;
    unsigned char seen_codes[8192];
    int header_seen = 0, success = 0, unicode = 0, bigfont = 0;
    if (bytes == 0 || view == 0 || byte_count > SHX_BIGFONT_MAX_BYTES || byte_count < 32u)
        return 0;
    if (!fe_shp_header_kind(bytes, byte_count, &unicode, &bigfont) || !bigfont) return 0;
    while (marker + 2u < byte_count && !(bytes[marker] == '\r' && bytes[marker + 1u] == '\n' && bytes[marker + 2u] == 0x1au))
        ++marker;
    signature_end = marker + 3u;
    if (signature_end < 3u || signature_end > byte_count || byte_count - signature_end < 6u)
        return 0;
    entry_size = read_le16(bytes, signature_end);
    record_count = read_le16(bytes, signature_end + 2u);
    range_count = read_le16(bytes, signature_end + 4u);
    if ((entry_size != 0u && entry_size != 8u) || record_count == 0u || range_count > 16u)
        return 0;
    if (range_count > (byte_count - signature_end - 6u) / 4u) return 0;
    ranges_end = signature_end + 6u + range_count * 4u;
    if (record_count > (byte_count - ranges_end) / 8u) return 0;
    index_end = ranges_end + record_count * 8u;
    for (index = 0u; index < range_count; ++index) {
        uint16_t first = read_le16(bytes, signature_end + 6u + index * 4u);
        uint16_t last = read_le16(bytes, signature_end + 8u + index * 4u);
        if (first > last || (index != 0u && first <= previous_end)) return 0;
        previous_end = last;
    }
    records = (BigFontRecord *)calloc(record_count, sizeof(*records));
    if (records == 0) return 0;
    memset(seen_codes, 0, sizeof(seen_codes));
    for (index = 0u; index < record_count; ++index) {
        uint32_t entry = ranges_end + index * 8u;
        BigFontRecord record;
        uint64_t end;
        record.code = read_le16(bytes, entry);
        record.size = read_le16(bytes, entry + 2u);
        record.offset = read_le32(bytes, entry + 4u);
        if (record.code == 0u && record.size == 0u && record.offset == 0u) continue;
        end = (uint64_t)record.offset + record.size;
        if (seen_codes[record.code >> 3] & (unsigned char)(1u << (record.code & 7u))) goto done;
        if (record.size < 2u || record.offset < index_end || end > byte_count) goto done;
        seen_codes[record.code >> 3] |= (unsigned char)(1u << (record.code & 7u));
        records[record_used++] = record;
    }
    qsort(records, record_used, sizeof(*records), compare_record_offset);
    for (index = 1u; index < record_used; ++index)
        if (records[index].offset < records[index - 1u].offset + records[index - 1u].size) goto done;
    for (index = 0u; index < record_used; ++index) {
        if (records[index].code == 0u) {
            if (header_seen || !parse_bigfont_metrics(bytes + records[index].offset,
                                                       records[index].size, view)) goto done;
            header_seen = 1;
            view->flags = 5u;
            seen_codes[0] &= 0xfeu;
            continue;
        }
        if (!add_bigfont_glyph(view, bytes, &records[index], &references,
                               &reference_count, &reference_capacity)) goto done;
    }
    if (!header_seen || view->glyph_count == 0u) goto done;
    for (index = 0u; index < reference_count; ++index)
        if ((seen_codes[references[index] >> 3] & (unsigned char)(1u << (references[index] & 7u))) == 0u)
            goto done;
    success = 1;
done:
    free(references);
    free(records);
    return success;
}
