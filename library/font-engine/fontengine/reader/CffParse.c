#include "fontengine/reader/CffOutlineInternal.h"

#include <float.h>
#include <math.h>
#include <string.h>

#define CFF_LIMIT 65535u

static uint16_t be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

int fe_cff_glyph_count_matches(const SfntDirectory *directory, uint32_t count)
{
    const SfntTable *maxp = fe_sfnt_directory_find(directory, 0x6d617870u);
    return maxp != 0 && maxp->length >= 6u &&
           (uint32_t)be16(directory->bytes + maxp->offset + 4u) == count;
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int span(const SfntDirectory *directory, uint32_t tag, const unsigned char **bytes,
                uint32_t *length)
{
    const SfntTable *table = fe_sfnt_directory_find(directory, tag);
    if (table == 0)
        return 0;
    *bytes = directory->bytes + table->offset;
    *length = table->length;
    return 1;
}

int fe_cff_index_open(const unsigned char *bytes, uint32_t length, uint32_t offset, int cff2,
                       CffIndex *index, uint32_t *next)
{
    uint32_t count;
    uint32_t off_size;
    uint32_t offsets;
    uint32_t data;
    uint32_t array_bytes;
    uint32_t first_offset = 0u;
    uint32_t final_offset;
    uint32_t i;

    uint32_t count_size = cff2 ? 4u : 2u;
    if (bytes == 0 || index == 0 || next == 0 || offset > length || length - offset < count_size)
        return 0;
    count = cff2 ? be32(bytes + offset) : be16(bytes + offset);
    offsets = offset + count_size;
    if (count == 0u) {
        index->bytes = bytes;
        index->length = length;
        index->count = 0u;
        index->offsets = 0u;
        index->data = offsets;
        index->off_size = 0u;
        index->last_offset = 0u;
        *next = offsets;
        return 1;
    }
    if (count > CFF_LIMIT || offsets >= length)
        return 0;
    off_size = bytes[offsets++];
    if (off_size == 0u || off_size > 4u || count + 1u > (length - offsets) / off_size)
        return 0;
    array_bytes = (count + 1u) * off_size;
    data = offsets + array_bytes;
    for (i = 0u; i < off_size; ++i)
        first_offset = (first_offset << 8) | bytes[offsets + i];
    final_offset = 0u;
    for (i = 0u; i < off_size; ++i)
        final_offset = (final_offset << 8) | bytes[offsets + count * off_size + i];
    if (first_offset != 1u || final_offset == 0u || final_offset - 1u > length - data)
        return 0;
    index->bytes = bytes;
    index->length = length;
    index->count = count;
    index->offsets = offsets;
    index->data = data;
    index->off_size = off_size;
    index->last_offset = final_offset;
    *next = data + final_offset - 1u;
    return 1;
}

int fe_cff_index_item(const CffIndex *index, uint32_t item, const unsigned char **bytes, uint32_t *length)
{
    uint32_t begin = 0u;
    uint32_t end = 0u;
    uint32_t i;
    uint32_t at;
    if (item >= index->count || index->off_size == 0u)
        return 0;
    at = index->offsets + item * index->off_size;
    for (i = 0u; i < index->off_size; ++i)
        begin = (begin << 8) | index->bytes[at + i];
    at += index->off_size;
    for (i = 0u; i < index->off_size; ++i)
        end = (end << 8) | index->bytes[at + i];
    /* Check the selected range against the INDEX, not the enclosing CFF table.
     * Validation is lazy so large CJK INDEXes are not rescanned per glyph. */
    if (begin == 0u || end < begin || end > index->last_offset ||
        end - 1u > index->length - index->data)
        return 0;
    *bytes = index->bytes + index->data + begin - 1u;
    *length = end - begin;
    return 1;
}

static int dict_number(const unsigned char *bytes, uint32_t length, uint32_t *position, double *value)
{
    unsigned char code;
    if (*position >= length)
        return 0;
    code = bytes[(*position)++];
    if (code >= 32u && code <= 246u)
        *value = (double)((int)code - 139);
    else if (code >= 247u && code <= 250u) {
        if (*position >= length)
            return 0;
        *value = (double)(((int)code - 247) * 256 + bytes[(*position)++] + 108);
    } else if (code >= 251u && code <= 254u) {
        if (*position >= length)
            return 0;
        *value = (double)(-(((int)code - 251) * 256 + bytes[(*position)++] + 108));
    } else if (code == 28u) {
        if (length - *position < 2u)
            return 0;
        *value = (double)(int16_t)be16(bytes + *position);
        *position += 2u;
    } else if (code == 29u) {
        if (length - *position < 4u)
            return 0;
        *value = (double)(int32_t)be32(bytes + *position);
        *position += 4u;
    } else if (code == 30u)
        return fe_cff_dict_real(bytes, length, position, value);
    else
        return 0;
    return 1;
}

static int read_matrix(CffMatrix *matrix, const double *operands, uint32_t count)
{
    uint32_t i;
    if (count != 6u)
        return 0;
    for (i = 0u; i < 6u; ++i) {
        if (!(fabs(operands[i]) <= DBL_MAX))
            return 0;
        matrix->v[i] = operands[i];
    }
    return 1;
}

static void compose_matrix(CffMatrix *out, const CffMatrix *top, const CffMatrix *sub)
{
    const double *a = top->v;
    const double *b = sub->v;
    out->v[0] = a[0] * b[0] + a[2] * b[1];
    out->v[1] = a[1] * b[0] + a[3] * b[1];
    out->v[2] = a[0] * b[2] + a[2] * b[3];
    out->v[3] = a[1] * b[2] + a[3] * b[3];
    out->v[4] = a[0] * b[4] + a[2] * b[5] + a[4];
    out->v[5] = a[1] * b[4] + a[3] * b[5] + a[5];
}

/* Express CFF coordinates in the same design units as the SFNT metrics. */
static int normalize_matrix(CffMatrix *matrix)
{
    double scale = fabs(matrix->v[3]);
    uint32_t i;
    if (scale == 0.0)
        scale = fabs(matrix->v[1]);
    if (!(scale > 0.0 && scale <= DBL_MAX))
        return 0;
    for (i = 0u; i < 6u; ++i) {
        matrix->v[i] /= scale;
        if (!(fabs(matrix->v[i]) <= DBL_MAX))
            return 0;
    }
    return 1;
}

static int parse_private(const unsigned char *cff, uint32_t cff_length, uint32_t private_size,
                         uint32_t private_offset, CffIndex *local_subrs, CffHintPrivate *hints)
{
    double operands[48];
    uint32_t count = 0u;
    uint32_t position = 0u;
    const unsigned char *bytes;
    if (private_size == 0u)
        return 1;
    if (private_offset > cff_length || private_size > cff_length - private_offset)
        return 0;
    bytes = cff + private_offset;
    while (position < private_size) {
        unsigned char op = bytes[position];
        if (op >= 28u || op == 255u) {
            double value;
            if (count >= 48u || !dict_number(bytes, private_size, &position, &value))
                return 0;
            operands[count++] = value;
            continue;
        }
        ++position;
        if (op == 19u && count == 1u && operands[0] >= 0.0 &&
            operands[0] <= (double)(cff_length - private_offset)) {
            uint32_t next;
            if (!fe_cff_index_open(cff, cff_length, private_offset + (uint32_t)operands[0], 0, local_subrs, &next))
                return 0;
        } else if (op == 12u) {
            unsigned int escape;
            if (position >= private_size)
                return 0;
            escape = bytes[position++];
            fe_cff_hint_private_read(hints, op, escape, operands, count);
        } else
            fe_cff_hint_private_read(hints, op, 0u, operands, count);
        count = 0u;
    }
    return 1;
}

static int parse_font_dict(const unsigned char *cff, uint32_t cff_length, const CffIndex *font_dicts,
                           uint32_t fd, CffIndex *local_subrs, CffMatrix *matrix, int *has_matrix,
                           CffHintPrivate *hints)
{
    const unsigned char *bytes;
    uint32_t length;
    uint32_t position = 0u;
    double operands[48];
    uint32_t count = 0u;
    uint32_t private_size = 0u;
    uint32_t private_offset = 0u;
    if (!fe_cff_index_item(font_dicts, fd, &bytes, &length))
        return 0;
    while (position < length) {
        unsigned char op = bytes[position];
        if (op >= 28u || op == 255u) {
            double value;
            if (count >= 48u || !dict_number(bytes, length, &position, &value))
                return 0;
            operands[count++] = value;
            continue;
        }
        ++position;
        if (op == 18u && count == 2u && operands[0] >= 0.0 && operands[1] >= 0.0 && operands[0] <= 65535.0 &&
            operands[1] <= (double)cff_length) {
            private_size = (uint32_t)operands[0];
            private_offset = (uint32_t)operands[1];
        } else if (op == 12u) {
            if (position >= length)
                return 0;
            if (bytes[position++] == 7u) {
                if (*has_matrix || !read_matrix(matrix, operands, count))
                    return 0;
                *has_matrix = 1;
            }
        }
        count = 0u;
    }
    return parse_private(cff, cff_length, private_size, private_offset, local_subrs, hints);
}

static int parse_top_dict(const SfntDirectory *directory, const unsigned char *cff, uint32_t cff_length, const unsigned char *bytes,
                          uint32_t length, uint32_t glyph_id, CffIndex *chars, CffIndex *local_subrs,
                          uint32_t *private_size_out, uint32_t *private_offset_out, uint32_t *fd_array_offset,
                          uint32_t *fd_select_offset, int *cid_keyed, CffMatrix *matrix, int *has_matrix,
                          CffHintPrivate *hints)
{
    double operands[48];
    uint32_t count = 0u;
    uint32_t position = 0u;
    uint32_t charstrings_offset = 0u;
    uint32_t private_size = 0u;
    uint32_t private_offset = 0u;
    int have_charstrings = 0;
    *cid_keyed = 0;
    *has_matrix = 0;
    *fd_array_offset = 0u;
    *fd_select_offset = 0u;
    *private_size_out = 0u;
    *private_offset_out = 0u;
    while (position < length) {
        unsigned char op = bytes[position];
        if (op >= 28u || op == 255u) {
            double value;
            if (count >= 48u || !dict_number(bytes, length, &position, &value))
                return 0;
            operands[count++] = value;
            continue;
        }
        ++position;
        if (op == 12u) {
            unsigned char escape;
            if (position >= length)
                return 0;
            escape = bytes[position++];
            if (escape == 7u) {
                if (*has_matrix || !read_matrix(matrix, operands, count))
                    return 0;
                *has_matrix = 1;
            }
            /* OpenType CFF requires Type 2 charstrings. */
            if (escape == 6u && (count != 1u || operands[0] != 2.0))
                return 0;
            if (escape == 30u && count == 3u)
                *cid_keyed = 1;
            else if ((escape == 36u || escape == 37u) && count == 1u && operands[0] >= 0.0 &&
                     operands[0] <= (double)cff_length) {
                if (escape == 36u)
                    *fd_array_offset = (uint32_t)operands[0];
                else
                    *fd_select_offset = (uint32_t)operands[0];
            }
        } else if (op == 17u && count == 1u && operands[0] >= 0.0 && operands[0] <= (double)cff_length) {
            charstrings_offset = (uint32_t)operands[0];
            have_charstrings = 1;
        } else if (op == 18u && count == 2u && operands[0] >= 0.0 && operands[1] >= 0.0 &&
                   operands[0] <= 65535.0 && operands[1] <= (double)cff_length) {
            private_size = (uint32_t)operands[0];
            private_offset = (uint32_t)operands[1];
        }
        count = 0u;
    }
    if (!have_charstrings || !fe_cff_index_open(cff, cff_length, charstrings_offset, 0, chars, &position) ||
        chars->count == 0u || !fe_cff_glyph_count_matches(directory, chars->count) || glyph_id >= chars->count)
        return 0;
    *private_size_out = private_size;
    *private_offset_out = private_offset;
    if (!*cid_keyed)
        return parse_private(cff, cff_length, private_size, private_offset, local_subrs, hints);
    return *fd_array_offset != 0u && *fd_select_offset != 0u;
}

int fe_cff_parse_glyph(const SfntDirectory *directory, uint32_t glyph_id, CffIndex *local_subrs,
                        CffIndex *global_subrs, const unsigned char **charstring, uint32_t *charstring_length,
                        uint32_t *out_stack_limit, const double *axis_coordinates, uint32_t axis_count,
                        Cff2VariationStore *out_variation_store, CffMatrix *out_matrix, CffHintPrivate *hints)
{
    const unsigned char *bytes;
    uint32_t length;
    uint32_t cursor;
    CffIndex names;
    CffIndex tops;
    CffIndex strings;
    CffIndex chars;
    CffIndex font_dicts;
    const unsigned char *top_dict;
    uint32_t top_length;
    uint32_t private_size;
    uint32_t private_offset;
    uint32_t fd_array_offset;
    uint32_t fd_select_offset;
    uint32_t fd;
    int cid_keyed;
    int has_matrix;
    if (out_stack_limit == 0 || out_variation_store == 0 || out_matrix == 0)
        return 0;
    memset(out_matrix, 0, sizeof(*out_matrix));
    out_matrix->v[0] = out_matrix->v[3] = 1.0;
    *out_stack_limit = 48u;
    memset(out_variation_store, 0, sizeof(*out_variation_store));
    if (directory != 0 && fe_sfnt_directory_find(directory, 0x43464632u) != 0)
        return fe_cff2_parse_glyph(directory, glyph_id, local_subrs, global_subrs, charstring,
                                    charstring_length, out_stack_limit, axis_coordinates, axis_count,
                                    out_variation_store, hints);
    if (!span(directory, 0x43464620u, &bytes, &length) || length < 4u || bytes[0] != 1u || bytes[2] < 4u ||
        bytes[2] > length || bytes[3] == 0u)
        return -1;
    memset(local_subrs, 0, sizeof(*local_subrs));
    memset(global_subrs, 0, sizeof(*global_subrs));
    out_matrix->v[0] = out_matrix->v[3] = 0.001;
    cursor = bytes[2];
    /* OpenType CFF contains exactly one font in its FontSet. */
    if (!fe_cff_index_open(bytes, length, cursor, 0, &names, &cursor) || names.count != 1u ||
        !fe_cff_index_open(bytes, length, cursor, 0, &tops, &cursor) || tops.count != 1u ||
        !fe_cff_index_open(bytes, length, cursor, 0, &strings, &cursor) ||
        !fe_cff_index_open(bytes, length, cursor, 0, global_subrs, &cursor) ||
        !fe_cff_index_item(&tops, 0u, &top_dict, &top_length) ||
        !parse_top_dict(directory, bytes, length, top_dict, top_length, glyph_id, &chars, local_subrs, &private_size,
                        &private_offset, &fd_array_offset, &fd_select_offset, &cid_keyed, out_matrix, &has_matrix, hints))
        return 0;
    if (cid_keyed) {
        uint32_t next;
        CffMatrix sub_matrix;
        int has_sub_matrix = 0;
        if (!fe_cff_index_open(bytes, length, fd_array_offset, 0, &font_dicts, &next) ||
            !fe_cff_fd_select(bytes, length, fd_select_offset, glyph_id, chars.count, font_dicts.count, 0,
                               &fd) ||
            !parse_font_dict(bytes, length, &font_dicts, fd, local_subrs, &sub_matrix, &has_sub_matrix, hints))
            return 0;
        if (has_sub_matrix) {
            if (has_matrix) {
                CffMatrix combined;
                compose_matrix(&combined, out_matrix, &sub_matrix);
                *out_matrix = combined;
            } else
                *out_matrix = sub_matrix;
        }
    }
    if (!normalize_matrix(out_matrix) || !fe_cff_index_item(&chars, glyph_id, charstring, charstring_length))
        return 0;
    return 1;
}
