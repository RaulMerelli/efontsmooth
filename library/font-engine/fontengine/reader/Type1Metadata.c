#include "fontengine/reader/Type1FontInternal.h"

#include <string.h>

typedef struct Type1MetadataCursor {
    const unsigned char *bytes;
    uint32_t length;
    uint32_t position;
} Type1MetadataCursor;

static int metadata_space(unsigned char value)
{
    return value == 0u || value == 9u || value == 10u || value == 12u || value == 13u || value == 32u;
}

static void metadata_skip_space(Type1MetadataCursor *cursor)
{
    while (cursor->position < cursor->length) {
        unsigned char value = cursor->bytes[cursor->position];
        if (value == '%') {
            while (cursor->position < cursor->length && cursor->bytes[cursor->position] != '\n' &&
                   cursor->bytes[cursor->position] != '\r')
                ++cursor->position;
        } else if (metadata_space(value))
            ++cursor->position;
        else
            break;
    }
}

static int metadata_read_string(Type1MetadataCursor *cursor, unsigned char *out, uint32_t capacity,
                                uint32_t *out_length)
{
    uint32_t length = 0u;
    uint32_t depth = 1u;
    int too_long = 0;

    if (cursor->position >= cursor->length || cursor->bytes[cursor->position] != '(')
        return 0;
    ++cursor->position;
    while (cursor->position < cursor->length) {
        unsigned char value = cursor->bytes[cursor->position++];
        if (value == '\\') {
            unsigned int digits = 0u;
            unsigned int octal = 0u;
            if (cursor->position >= cursor->length)
                return 0;
            value = cursor->bytes[cursor->position++];
            if (value == '\r' || value == '\n') {
                if (value == '\r' && cursor->position < cursor->length &&
                    cursor->bytes[cursor->position] == '\n')
                    ++cursor->position;
                continue;
            }
            if (value >= '0' && value <= '7') {
                octal = (unsigned int)(value - '0');
                digits = 1u;
                while (digits < 3u && cursor->position < cursor->length &&
                       cursor->bytes[cursor->position] >= '0' && cursor->bytes[cursor->position] <= '7') {
                    octal = octal * 8u + (unsigned int)(cursor->bytes[cursor->position] - '0');
                    ++cursor->position;
                    ++digits;
                }
                value = (unsigned char)octal;
            } else if (value == 'n')
                value = '\n';
            else if (value == 'r')
                value = '\r';
            else if (value == 't')
                value = '\t';
            else if (value == 'b')
                value = '\b';
            else if (value == 'f')
                value = '\f';
        } else if (value == '(')
            ++depth;
        else if (value == ')') {
            --depth;
            if (depth == 0u) {
                *out_length = too_long ? 0u : length;
                return 1;
            }
        }
        if (length < capacity)
            out[length] = value;
        else
            too_long = 1;
        ++length;
    }
    return 0;
}

static int metadata_name_is(const unsigned char *bytes, uint32_t length, const char *name)
{
    size_t name_length = strlen(name);
    return length == name_length && memcmp(bytes, name, name_length) == 0;
}

int fe_type1_parse_name_strings(const unsigned char *bytes, uint32_t length,
                                 FontEngineType1View *view)
{
    Type1MetadataCursor cursor;
    uint32_t array_depth = 0u, procedure_depth = 0u;

    if (bytes == 0 || view == 0)
        return 0;
    cursor.bytes = bytes;
    cursor.length = length;
    cursor.position = 0u;
    while (cursor.position < cursor.length) {
        const unsigned char *name;
        uint32_t name_length;
        unsigned char *target = 0;
        uint32_t target_capacity = 0u;
        uint32_t *target_length = 0;
        uint32_t start;

        metadata_skip_space(&cursor);
        if (cursor.position >= cursor.length)
            break;
        if (cursor.bytes[cursor.position] == '(') {
            unsigned char ignored[1];
            uint32_t ignored_length;
            if (!metadata_read_string(&cursor, ignored, sizeof(ignored), &ignored_length))
                return 0;
            continue;
        }
        if (cursor.bytes[cursor.position] == '[' || cursor.bytes[cursor.position] == '{') {
            if (cursor.bytes[cursor.position++] == '[') ++array_depth;
            else ++procedure_depth;
            continue;
        }
        if (cursor.bytes[cursor.position] == ']' || cursor.bytes[cursor.position] == '}') {
            if (cursor.bytes[cursor.position++] == ']') {
                if (array_depth != 0u) --array_depth;
            } else if (procedure_depth != 0u)
                --procedure_depth;
            continue;
        }
        if ((array_depth != 0u || procedure_depth != 0u) && cursor.bytes[cursor.position] == '/') {
            ++cursor.position;
            while (cursor.position < cursor.length && !metadata_space(cursor.bytes[cursor.position]) &&
                   cursor.bytes[cursor.position] != '/' && cursor.bytes[cursor.position] != '[' &&
                   cursor.bytes[cursor.position] != ']' && cursor.bytes[cursor.position] != '{' &&
                   cursor.bytes[cursor.position] != '}' && cursor.bytes[cursor.position] != '(' &&
                   cursor.bytes[cursor.position] != ')' && cursor.bytes[cursor.position] != '<' &&
                   cursor.bytes[cursor.position] != '>')
                ++cursor.position;
            continue;
        }
        if (cursor.bytes[cursor.position] != '/') {
            ++cursor.position;
            continue;
        }
        start = ++cursor.position;
        while (cursor.position < cursor.length && !metadata_space(cursor.bytes[cursor.position]) &&
               cursor.bytes[cursor.position] != '/' && cursor.bytes[cursor.position] != '[' &&
               cursor.bytes[cursor.position] != ']' && cursor.bytes[cursor.position] != '{' &&
               cursor.bytes[cursor.position] != '}' && cursor.bytes[cursor.position] != '(' &&
               cursor.bytes[cursor.position] != ')' && cursor.bytes[cursor.position] != '<' &&
               cursor.bytes[cursor.position] != '>')
            ++cursor.position;
        name = cursor.bytes + start;
        name_length = cursor.position - start;
        if (metadata_name_is(name, name_length, "FamilyName")) {
            target = view->family_name;
            target_capacity = sizeof(view->family_name);
            target_length = &view->family_name_length;
        } else if (metadata_name_is(name, name_length, "FullName")) {
            target = view->full_name;
            target_capacity = sizeof(view->full_name);
            target_length = &view->full_name_length;
        } else if (metadata_name_is(name, name_length, "Weight")) {
            target = view->weight_name;
            target_capacity = sizeof(view->weight_name);
            target_length = &view->weight_name_length;
        }
        if (target != 0) {
            metadata_skip_space(&cursor);
            if (!metadata_read_string(&cursor, target, target_capacity, target_length))
                return 0;
        }
    }
    return 1;
}
