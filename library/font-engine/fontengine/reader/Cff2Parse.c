#include "fontengine/reader/CffOutlineInternal.h"

#include <math.h>

#define CFF2_DICT_STACK 513u

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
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
        *value = (double)(int16_t)read_be16(bytes + *position);
        *position += 2u;
    } else if (code == 29u) {
        if (length - *position < 4u)
            return 0;
        *value = (double)(int32_t)read_be32(bytes + *position);
        *position += 4u;
    } else if (code == 30u)
        return fe_cff_dict_real(bytes, length, position, value);
    else
        return 0;
    return *value == *value;
}

static int dict_offset(uint32_t count, const double *stack, uint32_t *offset)
{
    if (count != 1u || stack[0] != stack[0] || stack[0] < 0.0 || stack[0] > 4294967295.0 ||
        stack[0] != (double)(uint32_t)stack[0])
        return 0;
    *offset = (uint32_t)stack[0];
    return 1;
}

static int dict_is_number(unsigned char op)
{
    return (op >= 28u && op <= 30u) || (op >= 32u && op <= 254u);
}

static int parse_top_dict(const unsigned char *bytes, uint32_t length, uint32_t *out_charstrings,
                          uint32_t *out_fd_array, uint32_t *out_fd_select, uint32_t *out_variation_store,
                          uint32_t *out_stack_limit, unsigned int units_per_em)
{
    double stack[CFF2_DICT_STACK];
    uint32_t count = 0u;
    uint32_t position = 0u;
    int has_charstrings = 0;
    int has_fd_array = 0;
    int has_fd_select = 0;
    int has_variation_store = 0;
    int has_matrix = 0;
    *out_stack_limit = 513u;
    if (units_per_em < 16u || units_per_em > 16384u)
        return 0;

    while (position < length) {
        const unsigned char op = bytes[position];
        if (dict_is_number(op)) {
            double value;
            if (count >= CFF2_DICT_STACK || !dict_number(bytes, length, &position, &value))
                return 0;
            stack[count++] = value;
            continue;
        }
        ++position;
        if (op == 17u) {
            if (has_charstrings || !dict_offset(count, stack, out_charstrings))
                return 0;
            has_charstrings = 1;
        } else if (op == 12u) {
            unsigned char escape;
            if (position >= length)
                return 0;
            escape = bytes[position++];
            if (escape == 36u || escape == 37u) {
                if (escape == 36u) {
                    if (has_fd_array || !dict_offset(count, stack, out_fd_array))
                        return 0;
                    has_fd_array = 1;
                } else {
                    if (has_fd_select || !dict_offset(count, stack, out_fd_select) || *out_fd_select == 0u)
                        return 0;
                    has_fd_select = 1;
                }
            } else if (escape == 7u) {
                double expected = 1.0 / (double)units_per_em;
                if (has_matrix || count != 6u || fabs(stack[0] - expected) > expected * 0.00001 ||
                    stack[1] != 0.0 || stack[2] != 0.0 || stack[3] != stack[0] || stack[4] != 0.0 ||
                    stack[5] != 0.0)
                    return 0;
                has_matrix = 1;
            }
        } else if (op == 24u) {
            if (has_variation_store || !dict_offset(count, stack, out_variation_store) ||
                *out_variation_store == 0u)
                return 0;
            has_variation_store = 1;
        }
        /* Unknown operators are ignored and clear the DICT operand stack. */
        count = 0u;
    }
    return count == 0u && has_charstrings && has_fd_array && (has_matrix || units_per_em == 1000u);
}

static int parse_private(const unsigned char *bytes, uint32_t length, uint32_t size, uint32_t offset,
                         CffIndex *local_subrs, uint32_t *out_variation_index,
                         const Cff2VariationStore *store, CffHintPrivate *hints)
{
    double stack[CFF2_DICT_STACK];
    uint32_t count = 0u;
    uint32_t position = 0u;
    uint32_t seen = 0u, escaped_seen = 0u;
    *out_variation_index = 0u;
    if (size == 0u)
        return 1;
    if (offset > length || size > length - offset)
        return 0;
    while (position < size) {
        const unsigned char op = bytes[offset + position];
        if (dict_is_number(op)) {
            double value;
            if (count >= CFF2_DICT_STACK || !dict_number(bytes + offset, size, &position, &value))
                return 0;
            stack[count++] = value;
            continue;
        }
        ++position;
        if ((op >= 6u && op <= 11u) || op == 19u || op == 22u) {
            uint32_t bit = 1u << op;
            if (seen & bit)
                return 0;
            seen |= bit;
            if ((op == 7u && !(seen & (1u << 6))) ||
                (op == 9u && !(seen & (1u << 8))))
                return 0;
        }
        if (op == 22u) {
            if (count != 1u || stack[0] < 0.0 || stack[0] > 4294967295.0 ||
                stack[0] != (double)(uint32_t)stack[0] || (uint32_t)stack[0] >= store->data_count)
                return 0;
            *out_variation_index = (uint32_t)stack[0];
        } else if (op == 23u) {
            if (!fe_cff2_blend(store, *out_variation_index, stack, &count))
                return 0;
            continue;
        } else if (op == 19u) {
            uint32_t next;
            if (count != 1u || stack[0] < 0.0 || stack[0] > (double)(length - offset) ||
                stack[0] != (double)(uint32_t)stack[0])
                return 0;
            if (!fe_cff_index_open(bytes, length, offset + (uint32_t)stack[0], 1, local_subrs, &next))
                return 0;
        } else if (op == 12u) {
            unsigned int escape;
            if (position >= size)
                return 0;
            escape = bytes[offset + position++];
            if ((escape >= 9u && escape <= 13u) || escape == 17u || escape == 18u) {
                uint32_t bit = 1u << escape;
                if (escaped_seen & bit)
                    return 0;
                escaped_seen |= bit;
            }
            fe_cff_hint_private_read(hints, op, escape, stack, count);
        } else
            fe_cff_hint_private_read(hints, op, 0u, stack, count);
        count = 0u;
    }
    return count == 0u;
}

static int parse_font_dict(const unsigned char *bytes, uint32_t length, const CffIndex *font_dicts,
                           uint32_t fd, CffIndex *local_subrs, uint32_t *out_variation_index,
                           const Cff2VariationStore *store, CffHintPrivate *hints)
{
    const unsigned char *dict;
    uint32_t dict_length;
    uint32_t position = 0u;
    double stack[CFF2_DICT_STACK];
    uint32_t count = 0u;
    uint32_t private_size = 0u;
    uint32_t private_offset = 0u;
    int has_private = 0;
    if (!fe_cff_index_item(font_dicts, fd, &dict, &dict_length))
        return 0;
    while (position < dict_length) {
        const unsigned char op = dict[position];
        if (dict_is_number(op)) {
            double value;
            if (count >= CFF2_DICT_STACK || !dict_number(dict, dict_length, &position, &value))
                return 0;
            stack[count++] = value;
            continue;
        }
        ++position;
        if (op == 18u) {
            if (has_private || count != 2u || stack[0] < 0.0 || stack[0] > (double)length ||
                stack[1] < 0.0 || stack[1] > (double)length ||
                stack[0] != (double)(uint32_t)stack[0] || stack[1] != (double)(uint32_t)stack[1])
                return 0;
            private_size = (uint32_t)stack[0];
            private_offset = (uint32_t)stack[1];
            if ((private_size == 0u) != (private_offset == 0u) || private_size > length - private_offset)
                return 0;
            has_private = 1;
        } else if (op == 12u) {
            if (position >= dict_length)
                return 0;
            ++position;
        }
        count = 0u;
    }
    return count == 0u && has_private &&
           parse_private(bytes, length, private_size, private_offset, local_subrs, out_variation_index, store,
                         hints);
}

int fe_cff2_parse_glyph(const SfntDirectory *directory, uint32_t glyph_id, CffIndex *local_subrs,
                         CffIndex *global_subrs, const unsigned char **charstring,
                         uint32_t *charstring_length, uint32_t *out_stack_limit,
                         const double *axis_coordinates, uint32_t axis_count,
                         Cff2VariationStore *out_variation_store, CffHintPrivate *hints)
{
    const SfntTable *table;
    const SfntTable *head;
    const unsigned char *bytes;
    uint32_t length;
    uint32_t header_size;
    uint32_t top_size;
    uint32_t global_offset;
    uint32_t charstrings_offset = 0u;
    uint32_t fd_array_offset = 0u;
    uint32_t fd_select_offset = 0u;
    uint32_t variation_store_offset = 0u;
    uint32_t variation_index = 0u;
    uint32_t fd = 0u;
    uint32_t index_next;
    uint32_t fd_next;
    CffIndex font_dicts;
    CffIndex charstrings;

    if (directory == 0 || local_subrs == 0 || global_subrs == 0 || charstring == 0 ||
        charstring_length == 0 || out_stack_limit == 0 || out_variation_store == 0)
        return 0;
    memset(out_variation_store, 0, sizeof(*out_variation_store));
    *out_stack_limit = 513u;
    table = fe_sfnt_directory_find(directory, 0x43464632u);
    if (table == 0)
        return -1;
    head = fe_sfnt_directory_find(directory, 0x68656164u);
    if (table->length < 5u || head == 0 || head->length < 20u)
        return 0;
    bytes = directory->bytes + table->offset;
    length = table->length;
    header_size = bytes[2];
    top_size = read_be16(bytes + 3u);
    if (bytes[0] != 2u || header_size < 5u || header_size > length || top_size > length - header_size ||
        !parse_top_dict(bytes + header_size, top_size, &charstrings_offset, &fd_array_offset,
                        &fd_select_offset, &variation_store_offset, out_stack_limit,
                        read_be16(directory->bytes + head->offset + 18u)))
        return 0;
    if (!fe_cff2_variation_store_parse(directory, bytes, length, variation_store_offset, axis_coordinates,
                                        axis_count, out_variation_store))
        return 0;
    global_offset = header_size + top_size;
    if (!fe_cff_index_open(bytes, length, global_offset, 1, global_subrs, &index_next) ||
        !fe_cff_index_open(bytes, length, fd_array_offset, 1, &font_dicts, &fd_next) ||
        font_dicts.count == 0u ||
        !fe_cff_index_open(bytes, length, charstrings_offset, 1, &charstrings, &index_next) ||
        charstrings.count == 0u || !fe_cff_glyph_count_matches(directory, charstrings.count))
        goto unsupported;
    if (font_dicts.count == 1u) {
        if (fd_select_offset != 0u)
            goto unsupported;
    } else if (fd_select_offset == 0u || !fe_cff_fd_select(bytes, length, fd_select_offset, glyph_id,
                                                            charstrings.count, font_dicts.count, 1, &fd))
        goto unsupported;
    memset(local_subrs, 0, sizeof(*local_subrs));
    if (!parse_font_dict(bytes, length, &font_dicts, fd, local_subrs, &variation_index, out_variation_store,
                         hints) ||
        (variation_index != 0u && variation_index >= out_variation_store->data_count))
        goto unsupported;
    if (glyph_id >= charstrings.count ||
        !fe_cff_index_item(&charstrings, glyph_id, charstring, charstring_length))
        goto invalid;
    out_variation_store->default_index = variation_index;
    return 1;
unsupported:
    fe_cff2_variation_store_destroy(out_variation_store);
    return -1;
invalid:
    fe_cff2_variation_store_destroy(out_variation_store);
    return 0;
}
