#include "fontengine/core/FontEngineSfntSvg.h"

#include <ctype.h>
#include <string.h>

/* Custom properties inherit their computed value from the element where they
   are defined. Keep the defining element and name while resolving references. */
typedef struct SvgVariableScope {
    uint32_t node;
    char name[256];
} SvgVariableScope;

static int variable_name_char(int c)
{
    return isalnum((unsigned char)c) || c == '-' || c == '_' || (unsigned char)c >= 128u;
}

static int append_text(char *out, uint32_t capacity, uint32_t *used, const char *text, size_t length)
{
    if (*used >= capacity || length >= capacity - *used)
        return -1;
    memcpy(out + *used, text, length);
    *used += (uint32_t)length;
    out[*used] = 0;
    return 1;
}

static int palette_value(const OtSvgDocument *doc, const char *name, char value[10])
{
    static const char digits[] = "0123456789abcdef";
    const char *p;
    uint32_t index = 0u, color, i;
    if (strncmp(name, "--color", 7u))
        return 0;
    p = name + 7;
    if (!*p || (*p == '0' && p[1]))
        return 0;
    while (*p) {
        if (!isdigit((unsigned char)*p) || index > 6553u)
            return 0;
        index = index * 10u + (uint32_t)(*p++ - '0');
    }
    if (index > 65535u || !doc->cpal ||
        font_engine_sfnt_color_palette_entry(doc->cpal, doc->cpal_length, doc->palette, (uint16_t)index,
                                                 doc->foreground, &color) != FONT_ENGINE_OK)
        return 0;
    value[0] = '#';
    for (i = 0u; i < 8u; ++i)
        value[i + 1u] = digits[(color >> (28u - 4u * i)) & 15u];
    value[9] = 0;
    return 1;
}

static int expand(const OtSvgDocument *doc, uint32_t node, const char *text, size_t length, char *out,
                  uint32_t capacity, uint32_t *used, SvgVariableScope *scopes, uint32_t scope_count,
                  uint32_t depth)
{
    size_t i = 0u;
    if (depth >= 32u)
        return 0;
    while (i < length) {
        size_t start, end, comma, name_start, name_end, k;
        uint32_t owner, j;
        char name[256], value[1024];
        uint32_t saved = *used;
        int found = 0, blocked = 0, status = 0;
        if (i + 4u > length || memcmp(text + i, "var(", 4u)) {
            start = i++;
            while (i < length && (i + 4u > length || memcmp(text + i, "var(", 4u)))
                ++i;
            if (append_text(out, capacity, used, text + start, i - start) < 0)
                return -1;
            continue;
        }
        start = i + 4u;
        end = start;
        comma = length;
        j = 0u;
        while (end < length) {
            if (text[end] == '(')
                ++j;
            else if (text[end] == ')') {
                if (!j)
                    break;
                --j;
            } else if (text[end] == ',' && !j && comma == length)
                comma = end;
            ++end;
        }
        if (end == length)
            return 0;
        name_start = start;
        name_end = comma < end ? comma : end;
        while (name_start < name_end && isspace((unsigned char)text[name_start]))
            ++name_start;
        while (name_end > name_start && isspace((unsigned char)text[name_end - 1u]))
            --name_end;
        if (name_end - name_start < 3u || name_end - name_start >= sizeof(name) || text[name_start] != '-' ||
            text[name_start + 1u] != '-')
            return 0;
        for (k = name_start + 2u; k < name_end; ++k)
            if (!variable_name_char(text[k]))
                return 0;
        memcpy(name, text + name_start, name_end - name_start);
        name[name_end - name_start] = 0;
        owner = node;
        while (owner < doc->count) {
            found = fe_svg_css_property(doc, owner, name, value, sizeof(value));
            if (found < 0)
                return -1;
            if (found && strcmp(value, "inherit") && strcmp(value, "unset")) {
                if (!strcmp(value, "initial")) {
                    found = 0;
                    blocked = 1;
                }
                break;
            }
            found = 0;
            owner = doc->nodes[owner].parent;
        }
        if (found) {
            for (j = 0u; j < scope_count; ++j)
                if (scopes[j].node == owner && !strcmp(scopes[j].name, name))
                    return -(int)(j + 2u);
            if (scope_count >= 32u)
                return 0;
            scopes[scope_count].node = owner;
            strcpy(scopes[scope_count].name, name);
            status = expand(doc, owner, value, strlen(value), out, capacity, used, scopes, scope_count + 1u,
                            depth + 1u);
            if (status == -(int)(scope_count + 2u))
                status = 0;
            else if (status < -1)
                return status;
        } else {
            char palette[10];
            if (!blocked && palette_value(doc, name, palette))
                status = append_text(out, capacity, used, palette, 9u);
        }
        if (status == 0 && comma < end) {
            *used = saved;
            out[saved] = 0;
            start = comma + 1u;
            while (start < end && isspace((unsigned char)text[start]))
                ++start;
            status = expand(doc, node, text + start, end - start, out, capacity, used, scopes, scope_count,
                            depth + 1u);
        }
        if (status <= 0)
            return status;
        i = end + 1u;
    }
    return 1;
}

int fe_svg_css_variables(const OtSvgDocument *doc, uint32_t node, const char *value, char *out,
                          uint32_t capacity)
{
    SvgVariableScope scopes[32];
    uint32_t used = 0u;
    if (!doc || node >= doc->count || !capacity)
        return -1;
    out[0] = 0;
    return expand(doc, node, value, strlen(value), out, capacity, &used, scopes, 0u, 0u) > 0;
}
