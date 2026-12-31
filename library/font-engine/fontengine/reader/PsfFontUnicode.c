#include "fontengine/reader/PsfFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define PSF_MAX_BYTES (64u * 1024u * 1024u)

static uint16_t read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int valid_scalar(uint32_t value)
{
    return value <= 0x10ffffu && !(value >= 0xd800u && value <= 0xdfffu);
}

static int utf8_first_scalar(const unsigned char *bytes, uint32_t length, uint32_t *out_scalar);

static int compare_glyphs(const void *left, const void *right)
{
    const PsfGlyph *a = (const PsfGlyph *)left;
    const PsfGlyph *b = (const PsfGlyph *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    if (a->offset < b->offset)
        return -1;
    if (a->offset > b->offset)
        return 1;
    return 0;
}

static int compare_sequences(const void *left, const void *right)
{
    const PsfSequence *a = (const PsfSequence *)left;
    const PsfSequence *b = (const PsfSequence *)right;
    if (a->first_codepoint < b->first_codepoint)
        return -1;
    if (a->first_codepoint > b->first_codepoint)
        return 1;
    if (a->scalar_count > b->scalar_count)
        return -1;
    if (a->scalar_count < b->scalar_count)
        return 1;
    if (a->glyph_index < b->glyph_index)
        return -1;
    if (a->glyph_index > b->glyph_index)
        return 1;
    return 0;
}

static FontEngineStatus reserve_sequence_scalars(FontEnginePsfView *view, uint32_t needed)
{
    uint32_t capacity;
    uint32_t *scalars;
    if (needed <= view->sequence_scalar_capacity)
        return FONT_ENGINE_OK;
    if (needed > PSF_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    capacity = view->sequence_scalar_capacity == 0u ? 32u : view->sequence_scalar_capacity;
    while (capacity < needed) {
        uint32_t next = capacity * 2u;
        if (next < capacity || next > PSF_MAX_BYTES) {
            capacity = PSF_MAX_BYTES;
            break;
        }
        capacity = next;
    }
    if ((size_t)capacity > ((size_t)-1) / sizeof(*scalars))
        return FONT_ENGINE_OUT_OF_MEMORY;
    scalars = (uint32_t *)realloc(view->sequence_scalars, (size_t)capacity * sizeof(*scalars));
    if (scalars == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->sequence_scalars = scalars;
    view->sequence_scalar_capacity = capacity;
    return FONT_ENGINE_OK;
}

static FontEngineStatus append_sequence_record(FontEnginePsfView *view, uint32_t glyph_index,
                                                  uint32_t scalar_offset, uint32_t scalar_count)
{
    PsfSequence *sequences;
    uint32_t capacity;
    if (glyph_index >= view->glyph_count || scalar_count == 0u ||
        scalar_offset > view->sequence_scalar_count ||
        scalar_count > view->sequence_scalar_count - scalar_offset)
        return FONT_ENGINE_INVALID_FONT;
    if (view->sequence_count == view->sequence_capacity) {
        capacity = view->sequence_capacity == 0u ? 16u : view->sequence_capacity * 2u;
        if (capacity < view->sequence_capacity || capacity > PSF_MAX_BYTES / sizeof(*sequences))
            capacity = PSF_MAX_BYTES / (uint32_t)sizeof(*sequences);
        if (capacity <= view->sequence_capacity || (size_t)capacity > ((size_t)-1) / sizeof(*sequences))
            return FONT_ENGINE_OUT_OF_MEMORY;
        sequences = (PsfSequence *)realloc(view->sequences, (size_t)capacity * sizeof(*sequences));
        if (sequences == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        view->sequences = sequences;
        view->sequence_capacity = capacity;
    }
    view->sequences[view->sequence_count].first_codepoint = view->sequence_scalars[scalar_offset];
    view->sequences[view->sequence_count].glyph_index = glyph_index;
    view->sequences[view->sequence_count].scalar_offset = scalar_offset;
    view->sequences[view->sequence_count].scalar_count = scalar_count;
    ++view->sequence_count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus append_psf1_sequence(FontEnginePsfView *view, uint32_t glyph_index,
                                                uint32_t byte_offset, uint32_t unit_count)
{
    uint32_t scalar_offset = view->sequence_scalar_count;
    uint32_t index;
    FontEngineStatus status;
    if (unit_count == 0u || unit_count > (view->byte_count - byte_offset) / 2u ||
        unit_count > PSF_MAX_BYTES - view->sequence_scalar_count)
        return FONT_ENGINE_INVALID_FONT;
    status = reserve_sequence_scalars(view, view->sequence_scalar_count + unit_count);
    if (status != FONT_ENGINE_OK)
        return status;
    for (index = 0u; index < unit_count; ++index) {
        uint32_t value = read_le16(view->bytes + byte_offset + index * 2u);
        if (value >= 0xd800u && value <= 0xdfffu)
            return FONT_ENGINE_INVALID_FONT;
        view->sequence_scalars[view->sequence_scalar_count++] = value;
    }
    return append_sequence_record(view, glyph_index, scalar_offset, unit_count);
}

static FontEngineStatus append_psf2_sequence(FontEnginePsfView *view, uint32_t glyph_index,
                                                uint32_t byte_offset, uint32_t byte_length)
{
    uint32_t scalar_offset = view->sequence_scalar_count;
    uint32_t cursor = 0u;
    FontEngineStatus status;
    if (byte_length == 0u || byte_length > PSF_MAX_BYTES - view->sequence_scalar_count)
        return FONT_ENGINE_INVALID_FONT;
    status = reserve_sequence_scalars(view, view->sequence_scalar_count + byte_length);
    if (status != FONT_ENGINE_OK)
        return status;
    while (cursor < byte_length) {
        uint32_t scalar, count;
        unsigned char first = view->bytes[byte_offset + cursor];
        if (first < 0x80u)
            count = 1u;
        else if (first <= 0xdfu)
            count = 2u;
        else if (first <= 0xefu)
            count = 3u;
        else
            count = 4u;
        if (!utf8_first_scalar(view->bytes + byte_offset + cursor, byte_length - cursor, &scalar))
            return FONT_ENGINE_INVALID_FONT;
        view->sequence_scalars[view->sequence_scalar_count++] = scalar;
        cursor += count;
    }
    return append_sequence_record(view, glyph_index, scalar_offset,
                                  view->sequence_scalar_count - scalar_offset);
}

static FontEngineStatus append_mapping(FontEnginePsfView *view, uint32_t glyph_index,
                                          uint32_t codepoint)
{
    PsfGlyph *glyphs;
    uint32_t capacity;
    if (glyph_index >= view->glyph_count || !valid_scalar(codepoint) ||
        view->glyph_map_count >= PSF_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    if (view->glyph_map_count == view->glyph_map_capacity) {
        capacity = view->glyph_map_capacity == 0u ? 256u : view->glyph_map_capacity * 2u;
        if (capacity < view->glyph_map_capacity || capacity > PSF_MAX_BYTES)
            capacity = PSF_MAX_BYTES;
        if ((size_t)capacity > ((size_t)-1) / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        glyphs = (PsfGlyph *)realloc(view->glyphs, (size_t)capacity * sizeof(*glyphs));
        if (glyphs == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        view->glyphs = glyphs;
        view->glyph_map_capacity = capacity;
    }
    view->glyphs[view->glyph_map_count].codepoint = codepoint;
    view->glyphs[view->glyph_map_count].offset = view->header_size + glyph_index * view->bytes_per_glyph;
    ++view->glyph_map_count;
    return FONT_ENGINE_OK;
}

static int utf8_first_scalar(const unsigned char *bytes, uint32_t length, uint32_t *out_scalar)
{
    uint32_t value, count, index, minimum;
    unsigned char first;

    if (length == 0u || out_scalar == 0)
        return 0;
    first = bytes[0];
    if (first < 0x80u) {
        value = first;
        count = 1u;
        minimum = 0u;
    } else if (first >= 0xc2u && first <= 0xdfu) {
        value = first & 0x1fu;
        count = 2u;
        minimum = 0x80u;
    } else if (first >= 0xe0u && first <= 0xefu) {
        value = first & 0x0fu;
        count = 3u;
        minimum = 0x800u;
    } else if (first >= 0xf0u && first <= 0xf4u) {
        value = first & 0x07u;
        count = 4u;
        minimum = 0x10000u;
    } else {
        return 0;
    }
    if (length < count)
        return 0;
    for (index = 1u; index < count; ++index) {
        if ((bytes[index] & 0xc0u) != 0x80u)
            return 0;
        value = (value << 6) | (bytes[index] & 0x3fu);
    }
    if (value < minimum || !valid_scalar(value))
        return 0;
    *out_scalar = value;
    return 1;
}

static int utf8_valid(const unsigned char *bytes, uint32_t length)
{
    uint32_t offset = 0u, scalar;
    while (offset < length) {
        uint32_t count;
        unsigned char first = bytes[offset];
        if (first < 0x80u)
            count = 1u;
        else if (first >= 0xc2u && first <= 0xdfu)
            count = 2u;
        else if (first >= 0xe0u && first <= 0xefu)
            count = 3u;
        else if (first >= 0xf0u && first <= 0xf4u)
            count = 4u;
        else
            return 0;
        if (offset + count > length || !utf8_first_scalar(bytes + offset, count, &scalar))
            return 0;
        offset += count;
    }
    return 1;
}

static FontEngineStatus append_utf8_mappings(FontEnginePsfView *view, uint32_t glyph_index,
                                                uint32_t offset, uint32_t length)
{
    uint32_t cursor = 0u;
    while (cursor < length) {
        uint32_t scalar, count;
        unsigned char first = view->bytes[offset + cursor];
        FontEngineStatus status;
        if (first < 0x80u)
            count = 1u;
        else if (first <= 0xdfu)
            count = 2u;
        else if (first <= 0xefu)
            count = 3u;
        else
            count = 4u;
        if (!utf8_first_scalar(view->bytes + offset + cursor, length - cursor, &scalar))
            return FONT_ENGINE_INVALID_FONT;
        status = append_mapping(view, glyph_index, scalar);
        if (status != FONT_ENGINE_OK)
            return status;
        cursor += count;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_psf_read_unicode_table(FontEnginePsfView *view, uint32_t offset,
                                                           int psf1)
{
    uint32_t glyph_index = 0u;
    uint32_t sequence_start = 0u;
    uint32_t sequence_length = 0u;
    int sequence = 0;
    uint32_t utf8_start = offset;

    if (psf1) {
        while (offset < view->byte_count) {
            uint16_t value;
            FontEngineStatus status;
            if (view->byte_count - offset < 2u)
                return FONT_ENGINE_INVALID_FONT;
            value = read_le16(view->bytes + offset);
            offset += 2u;
            if (value == 0xffffu) {
                if (glyph_index >= view->glyph_count)
                    return FONT_ENGINE_INVALID_FONT;
                if (sequence) {
                    status = append_psf1_sequence(view, glyph_index, sequence_start, sequence_length);
                    if (status != FONT_ENGINE_OK)
                        return status;
                }
                ++glyph_index;
                sequence = 0;
            } else if (value == 0xfffeu) {
                if (glyph_index >= view->glyph_count || view->has_sequences == 0u)
                    return FONT_ENGINE_INVALID_FONT;
                if (sequence) {
                    status = append_psf1_sequence(view, glyph_index, sequence_start, sequence_length);
                    if (status != FONT_ENGINE_OK)
                        return status;
                }
                sequence = 1;
                sequence_start = offset;
                sequence_length = 0u;
            } else {
                if (glyph_index >= view->glyph_count || (value >= 0xd800u && value <= 0xdfffu))
                    return FONT_ENGINE_INVALID_FONT;
                if (sequence) {
                    ++sequence_length;
                } else {
                    status = append_mapping(view, glyph_index, value);
                    if (status != FONT_ENGINE_OK)
                        return status;
                }
            }
        }
        return glyph_index == view->glyph_count ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
    }

    while (offset < view->byte_count) {
        unsigned char value = view->bytes[offset++];
        if (value == 0xffu || value == 0xfeu) {
            uint32_t length = offset - 1u - utf8_start;
            FontEngineStatus status = FONT_ENGINE_OK;
            if (glyph_index >= view->glyph_count ||
                (length != 0u && !utf8_valid(view->bytes + utf8_start, length)))
                return FONT_ENGINE_INVALID_FONT;
            if (sequence) {
                if (length == 0u)
                    return FONT_ENGINE_INVALID_FONT;
                status = append_psf2_sequence(view, glyph_index, utf8_start, length);
            } else if (length != 0u) {
                status = append_utf8_mappings(view, glyph_index, utf8_start, length);
            }
            if (status != FONT_ENGINE_OK)
                return status;
            if (value == 0xffu) {
                ++glyph_index;
                sequence = 0;
            } else {
                sequence = 1;
            }
            utf8_start = offset;
        }
    }
    return offset == utf8_start && glyph_index == view->glyph_count ? FONT_ENGINE_OK
                                                                    : FONT_ENGINE_INVALID_FONT;
}

FontEngineStatus font_engine_psf_add_identity_mappings(FontEnginePsfView *view)
{
    uint32_t index;
    FontEngineStatus status;
    if (view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (index = 0u; index < view->glyph_count; ++index) {
        if (!valid_scalar(index))
            continue;
        status = append_mapping(view, index, index);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

void font_engine_psf_sort_unicode(FontEnginePsfView *view)
{
    if (view == 0)
        return;
    if (view->glyph_map_count > 1u)
        qsort(view->glyphs, view->glyph_map_count, sizeof(*view->glyphs), compare_glyphs);
    if (view->sequence_count > 1u)
        qsort(view->sequences, view->sequence_count, sizeof(*view->sequences), compare_sequences);
}
