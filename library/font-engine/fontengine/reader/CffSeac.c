#include "fontengine/reader/CffOutlineInternal.h"

#include <math.h>
#include <string.h>

#define CFF_SEAC_COORD_LIMIT 10000000.0

/* StandardEncoding and predefined charset data from Adobe TN 5176, Appendices B and C. */
static const uint16_t expert_charset[166] = {
    0,   1,   229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 13,  14,  15,  99,  239, 240, 241, 242, 243,
    244, 245, 246, 247, 248, 27,  28,  249, 250, 251, 252, 253, 254, 255, 256, 257, 258, 259, 260, 261, 262,
    263, 264, 265, 266, 109, 110, 267, 268, 269, 270, 271, 272, 273, 274, 275, 276, 277, 278, 279, 280, 281,
    282, 283, 284, 285, 286, 287, 288, 289, 290, 291, 292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302,
    303, 304, 305, 306, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 158, 155, 163, 319, 320,
    321, 322, 323, 324, 325, 326, 150, 164, 169, 327, 328, 329, 330, 331, 332, 333, 334, 335, 336, 337, 338,
    339, 340, 341, 342, 343, 344, 345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356, 357, 358, 359,
    360, 361, 362, 363, 364, 365, 366, 367, 368, 369, 370, 371, 372, 373, 374, 375, 376, 377, 378};

static const uint16_t expert_subset_charset[87] = {
    0,   1,   231, 232, 235, 236, 237, 238, 13,  14,  15,  99,  239, 240, 241, 242, 243, 244,
    245, 246, 247, 248, 27,  28,  249, 250, 251, 253, 254, 255, 256, 257, 258, 259, 260, 261,
    262, 263, 264, 265, 266, 109, 110, 267, 268, 269, 270, 272, 300, 301, 302, 305, 314, 315,
    158, 155, 163, 320, 321, 322, 323, 324, 325, 326, 150, 164, 169, 327, 328, 329, 330, 331,
    332, 333, 334, 335, 336, 337, 338, 339, 340, 341, 342, 343, 344, 345, 346};

static const uint16_t standard_encoding[256] = {
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   2,   3,   4,   5,   6,   7,   8,
    9,   10,  11,  12,  13,  14,  15,  16,  17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,
    29,  30,  31,  32,  33,  34,  35,  36,  37,  38,  39,  40,  41,  42,  43,  44,  45,  46,  47,  48,
    49,  50,  51,  52,  53,  54,  55,  56,  57,  58,  59,  60,  61,  62,  63,  64,  65,  66,  67,  68,
    69,  70,  71,  72,  73,  74,  75,  76,  77,  78,  79,  80,  81,  82,  83,  84,  85,  86,  87,  88,
    89,  90,  91,  92,  93,  94,  95,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   96,  97,  98,  99,  100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 0,   111, 112, 113,
    114, 0,   115, 116, 117, 118, 119, 120, 121, 122, 0,   123, 0,   124, 125, 126, 127, 128, 129, 130,
    131, 0,   132, 133, 0,   134, 135, 136, 137, 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   138, 0,   139, 0,   0,   0,   0,   140, 141, 142, 143, 0,   0,   0,   0,
    0,   144, 0,   0,   0,   145, 0,   0,   146, 147, 148, 149, 0,   0,   0,   0};

static uint16_t be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int dict_number(const unsigned char *bytes, uint32_t length, uint32_t *position, double *out_value)
{
    unsigned char code = bytes[(*position)++];
    if (code >= 32u && code <= 246u)
        *out_value = (double)((int)code - 139);
    else if (code >= 247u && code <= 250u) {
        if (*position >= length)
            return 0;
        *out_value = (double)(((int)code - 247) * 256 + bytes[(*position)++] + 108);
    } else if (code >= 251u && code <= 254u) {
        if (*position >= length)
            return 0;
        *out_value = (double)(-(((int)code - 251) * 256 + bytes[(*position)++] + 108));
    } else if (code == 28u) {
        if (length - *position < 2u)
            return 0;
        *out_value = (double)(int16_t)be16(bytes + *position);
        *position += 2u;
    } else if (code == 29u) {
        uint32_t value;
        if (length - *position < 4u)
            return 0;
        value = ((uint32_t)bytes[*position] << 24) | ((uint32_t)bytes[*position + 1u] << 16) |
                ((uint32_t)bytes[*position + 2u] << 8) | bytes[*position + 3u];
        *position += 4u;
        *out_value = (double)(int32_t)value;
    } else if (code == 30u) {
        int done = 0;
        while (*position < length && !done) {
            unsigned char pair = bytes[(*position)++];
            unsigned char high = pair >> 4;
            unsigned char low = pair & 15u;
            done = high == 15u || low == 15u;
        }
        *out_value = 0.0;
        if (!done)
            return 0;
    } else if (code == 255u) {
        uint32_t value;
        if (length - *position < 4u)
            return 0;
        value = ((uint32_t)bytes[*position] << 24) | ((uint32_t)bytes[*position + 1u] << 16) |
                ((uint32_t)bytes[*position + 2u] << 8) | bytes[*position + 3u];
        *position += 4u;
        *out_value = (double)(int32_t)value / 65536.0;
    } else
        return 0;
    return 1;
}

static int parse_top_dict(const unsigned char *bytes, uint32_t length, const unsigned char **out_top,
                          uint32_t *out_top_length, uint32_t *out_charset, uint32_t *out_glyph_count,
                          int *out_cid)
{
    uint32_t cursor;
    uint32_t number_count = 0u;
    uint32_t charstrings_offset = 0u;
    uint32_t charset = 0u;
    double operands[48];
    CffIndex names;
    CffIndex tops;
    CffIndex strings;
    CffIndex globals;
    const unsigned char *top;
    uint32_t top_length;
    if (length < 4u || bytes[0] != 1u || bytes[2] < 4u || bytes[2] > length || bytes[3] == 0)
        return 0;
    cursor = bytes[2];
    if (!fe_cff_index_open(bytes, length, cursor, 0, &names, &cursor) || names.count == 0 ||
        !fe_cff_index_open(bytes, length, cursor, 0, &tops, &cursor) || tops.count == 0 ||
        !fe_cff_index_open(bytes, length, cursor, 0, &strings, &cursor) ||
        !fe_cff_index_open(bytes, length, cursor, 0, &globals, &cursor) ||
        !fe_cff_index_item(&tops, 0u, &top, &top_length))
        return 0;
    cursor = 0u;
    *out_cid = 0;
    while (cursor < top_length) {
        unsigned char op = top[cursor];
        if (op >= 28u || op == 255u) {
            if (number_count >= 48u || !dict_number(top, top_length, &cursor, &operands[number_count++]))
                return 0;
            continue;
        }
        ++cursor;
        if (op == 12u) {
            if (cursor >= top_length)
                return 0;
            if (top[cursor++] == 30u && number_count == 3u)
                *out_cid = 1;
        } else if (op == 15u && number_count == 1u && operands[0] >= 0.0 && operands[0] <= (double)length &&
                   operands[0] == (double)(uint32_t)operands[0])
            charset = (uint32_t)operands[0];
        else if (op == 17u && number_count == 1u && operands[0] >= 0.0 && operands[0] <= (double)length &&
                 operands[0] == (double)(uint32_t)operands[0])
            charstrings_offset = (uint32_t)operands[0];
        number_count = 0u;
    }
    {
        CffIndex chars;
        if (charstrings_offset == 0 || !fe_cff_index_open(bytes, length, charstrings_offset, 0, &chars, &cursor) ||
            chars.count == 0)
            return 0;
        *out_top = top;
        *out_top_length = top_length;
        *out_charset = charset;
        *out_glyph_count = chars.count;
    }
    return 1;
}

static FontEngineStatus sid_to_glyph(const unsigned char *bytes, uint32_t length, uint32_t charset_offset,
                                        uint32_t glyph_count, uint16_t sid, uint32_t *out_glyph)
{
    uint32_t glyph = 1u;
    uint32_t cursor;
    uint32_t range_count;
    uint32_t matching_glyph = 0u;
    uint16_t first;
    uint32_t left;
    if (charset_offset <= 2u) {
        const uint16_t *predefined = 0;
        uint32_t predefined_count = 0u;
        if (charset_offset == 0)
            predefined_count = 229u;
        else if (charset_offset == 1u) {
            predefined = expert_charset;
            predefined_count = 166u;
        } else {
            predefined = expert_subset_charset;
            predefined_count = 87u;
        }
        if (glyph_count > predefined_count)
            return FONT_ENGINE_INVALID_FONT;
        for (glyph = 1u; glyph < glyph_count; ++glyph) {
            uint16_t current = charset_offset == 0 ? (uint16_t)glyph : predefined[glyph];
            if (current == sid) {
                *out_glyph = glyph;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    if (charset_offset >= length)
        return FONT_ENGINE_INVALID_FONT;
    cursor = charset_offset + 1u;
    if (bytes[charset_offset] == 0) {
        while (glyph < glyph_count) {
            if (length - cursor < 2u)
                return FONT_ENGINE_INVALID_FONT;
            if (be16(bytes + cursor) == sid)
                matching_glyph = glyph;
            cursor += 2u;
            ++glyph;
        }
        if (matching_glyph == 0)
            return FONT_ENGINE_NOT_FOUND;
        *out_glyph = matching_glyph;
        return FONT_ENGINE_OK;
    }
    if (bytes[charset_offset] != 1u && bytes[charset_offset] != 2u)
        return FONT_ENGINE_INVALID_FONT;
    while (glyph < glyph_count) {
        uint32_t range_size = bytes[charset_offset] == 1u ? 3u : 4u;
        if (length - cursor < range_size)
            return FONT_ENGINE_INVALID_FONT;
        first = be16(bytes + cursor);
        left = bytes[charset_offset] == 1u ? bytes[cursor + 2u] : be16(bytes + cursor + 2u);
        cursor += range_size;
        if (left >= glyph_count - glyph || left > 65535u - (uint32_t)first)
            return FONT_ENGINE_INVALID_FONT;
        range_count = left + 1u;
        if (sid >= first && (uint32_t)sid - first < range_count)
            matching_glyph = glyph + (uint32_t)sid - first;
        glyph += range_count;
    }
    if (matching_glyph == 0)
        return FONT_ENGINE_NOT_FOUND;
    *out_glyph = matching_glyph;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_cff_seac_glyph_ids(const SfntDirectory *directory, uint32_t base_code,
                                           uint32_t accent_code, uint32_t *out_base_glyph,
                                           uint32_t *out_accent_glyph)
{
    const SfntTable *table;
    const unsigned char *top;
    uint32_t top_length;
    uint32_t charset;
    uint32_t glyph_count;
    uint16_t base_sid;
    uint16_t accent_sid;
    int cid;
    FontEngineStatus status;
    if (directory == 0 || out_base_glyph == 0 || out_accent_glyph == 0 || base_code >= 256u ||
        accent_code >= 256u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    table = fe_sfnt_directory_find(directory, 0x43464620u);
    if (table == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (!parse_top_dict(directory->bytes + table->offset, table->length, &top, &top_length, &charset,
                        &glyph_count, &cid))
        return FONT_ENGINE_INVALID_FONT;
    if (cid)
        return FONT_ENGINE_UNSUPPORTED;
    base_sid = standard_encoding[base_code];
    accent_sid = standard_encoding[accent_code];
    if (base_sid == 0 || accent_sid == 0)
        return FONT_ENGINE_NOT_FOUND;
    status = sid_to_glyph(directory->bytes + table->offset, table->length, charset, glyph_count, base_sid,
                          out_base_glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    return sid_to_glyph(directory->bytes + table->offset, table->length, charset, glyph_count, accent_sid,
                        out_accent_glyph);
}

static int translate_outline(FontEngineOutlineCommand *commands, uint32_t count, double x, double y)
{
    uint32_t index;
    for (index = 0u; index < count; ++index) {
        FontEngineOutlineCommand *command = &commands[index];
        if (command->opcode == FONT_ENGINE_OUTLINE_MOVE ||
            command->opcode == FONT_ENGINE_OUTLINE_LINE) {
            command->x1 += x;
            command->y1 += y;
        } else if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            command->x1 += x;
            command->y1 += y;
            command->x2 += x;
            command->y2 += y;
            command->x3 += x;
            command->y3 += y;
        }
        if (command->x1 != command->x1 || command->y1 != command->y1 ||
            fabs(command->x1) > CFF_SEAC_COORD_LIMIT || fabs(command->y1) > CFF_SEAC_COORD_LIMIT ||
            fabs(command->x2) > CFF_SEAC_COORD_LIMIT || fabs(command->y2) > CFF_SEAC_COORD_LIMIT ||
            fabs(command->x3) > CFF_SEAC_COORD_LIMIT || fabs(command->y3) > CFF_SEAC_COORD_LIMIT)
            return 0;
    }
    return 1;
}

FontEngineStatus fe_cff_outline_resolved(const SfntDirectory *directory, uint32_t glyph_id,
                                                   const double *axis_coordinates, uint32_t axis_count,
                                                   double ppem, double units_per_em, uint32_t flags,
                                                   FontEngineOutlineCommand *commands, uint32_t capacity,
                                                   uint32_t *out_count)
{
    CffSeacData seac;
    CffSeacData base_seac;
    CffSeacData accent_seac;
    uint32_t base_glyph;
    uint32_t accent_glyph;
    uint32_t base_count;
    uint32_t accent_count;
    FontEngineStatus status;
    if (out_count == 0 || (commands == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    status = fe_cff_outline_scaled_raw(directory, glyph_id, axis_coordinates, axis_count, ppem, units_per_em, flags, commands, capacity,
                                 out_count, &seac);
    if (status != FONT_ENGINE_OK || !seac.present)
        return status;
    status = fe_cff_seac_glyph_ids(directory, seac.base_code, seac.accent_code, &base_glyph, &accent_glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    status = fe_cff_outline_scaled_raw(directory, base_glyph, axis_coordinates, axis_count, ppem, units_per_em, flags, 0, 0u, &base_count,
                                 &base_seac);
    if ((status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) || base_seac.present)
        return status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL
                   ? FONT_ENGINE_UNSUPPORTED
                   : status;
    status = fe_cff_outline_scaled_raw(directory, accent_glyph, axis_coordinates, axis_count, ppem, units_per_em, flags, 0, 0u, &accent_count,
                                 &accent_seac);
    if ((status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) || accent_seac.present)
        return status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL
                   ? FONT_ENGINE_UNSUPPORTED
                   : status;
    if (base_count > UINT32_MAX - accent_count)
        return FONT_ENGINE_INVALID_FONT;
    *out_count = base_count + accent_count;
    if (capacity < *out_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (*out_count == 0)
        return FONT_ENGINE_OK;
    status = fe_cff_outline_scaled_raw(directory, base_glyph, axis_coordinates, axis_count, ppem, units_per_em, flags, commands, base_count,
                                 &base_count, 0);
    if (status != FONT_ENGINE_OK)
        return status;
    status = fe_cff_outline_scaled_raw(directory, accent_glyph, axis_coordinates, axis_count, ppem, units_per_em, flags, commands + base_count,
                                 accent_count, &accent_count, 0);
    if (status != FONT_ENGINE_OK)
        return status;
    if (!translate_outline(commands + base_count, accent_count, seac.adx, seac.ady))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_cff_outline_from_directory(const SfntDirectory *directory, uint32_t glyph_id,
                                                   const double *axis_coordinates, uint32_t axis_count,
                                                   FontEngineOutlineCommand *commands, uint32_t capacity,
                                                   uint32_t *out_count)
{
    return fe_cff_outline_resolved(directory, glyph_id, axis_coordinates, axis_count, 0.0, 0.0, 0u,
                                    commands, capacity, out_count);
}
