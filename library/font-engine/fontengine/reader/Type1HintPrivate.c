#include "fontengine/reader/Type1FontInternal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct HintCursor {
    const unsigned char *bytes;
    uint32_t length;
    uint32_t position;
} HintCursor;

/* Read PostScript tokens before Subrs and CharStrings, skipping strings and comments. */
static int token(HintCursor *c, const unsigned char **out, uint32_t *length)
{
    uint32_t start;
    unsigned char ch;
    while (c->position < c->length) {
        ch = c->bytes[c->position];
        if (ch == '%') {
            while (c->position < c->length && c->bytes[c->position] != '\n' && c->bytes[c->position] != '\r')
                ++c->position;
        } else if (ch == 0 || isspace(ch)) ++c->position;
        else break;
    }
    if (c->position == c->length) return 0;
    start = c->position++;
    ch = c->bytes[start];
    if (ch == '(') {
        unsigned int depth = 1u;
        while (c->position < c->length && depth != 0u) {
            ch = c->bytes[c->position++];
            if (ch == '\\' && c->position < c->length) ++c->position;
            else if (ch == '(') ++depth;
            else if (ch == ')') --depth;
        }
    } else if (ch != '[' && ch != ']' && ch != '{' && ch != '}' && ch != '<' && ch != '>') {
        while (c->position < c->length) {
            ch = c->bytes[c->position];
            if (ch == 0 || isspace(ch) || strchr("%()[]{}<>/", ch) != 0) break;
            ++c->position;
        }
    }
    *out = c->bytes + start;
    *length = c->position - start;
    return 1;
}

static int equal(const unsigned char *s, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(s, name, length) == 0;
}

static int number(const unsigned char *s, uint32_t length, double *out)
{
    char buffer[64], *end;
    double value;
    if (length == 0u || length >= sizeof(buffer)) return 0;
    memcpy(buffer, s, length);
    buffer[length] = 0;
    value = strtod(buffer, &end);
    if (end != buffer + length || value != value || fabs(value) > 1.0e9) return 0;
    *out = value;
    return 1;
}

static int values(HintCursor *c, double *out, uint32_t capacity, uint32_t *count, int array)
{
    const unsigned char *s;
    uint32_t n;
    *count = 0u;
    if (!token(c, &s, &n)) return 0;
    if (array && !equal(s, n, "[")) return 0;
    if (!array) {
        if (!number(s, n, out)) return 0;
        *count = 1u;
        return 1;
    }
    while (token(c, &s, &n)) {
        if (equal(s, n, "]")) return 1;
        if (*count >= capacity || !number(s, n, &out[*count])) return 0;
        ++*count;
    }
    return 0;
}

int fe_type1_read_hints(const Type1Program *program, FontEngineType1View *view)
{
    HintCursor c;
    CffHintPrivate *h = &view->hints;
    const unsigned char *s;
    uint32_t n, depth = 0u, count, i;
    double v[14];
    fe_cff_hint_private_init(h);
    view->hints_supported = 1;
    c.bytes = program->private_text;
    c.length = program->private_length;
    c.position = 0u;
    while (token(&c, &s, &n)) {
        int kind = -1, array = 0;
        if (equal(s, n, "{")) { ++depth; continue; }
        if (equal(s, n, "}")) { if (depth != 0u) --depth; continue; }
        if (depth != 0u) continue;
        if (equal(s, n, "/Subrs") || equal(s, n, "/CharStrings")) break;
        if (equal(s, n, "/BlueValues")) { kind = 0; array = 1; }
        else if (equal(s, n, "/OtherBlues")) { kind = 1; array = 1; }
        else if (equal(s, n, "/StdHW")) { kind = 2; array = 1; }
        else if (equal(s, n, "/StdVW")) { kind = 3; array = 1; }
        else if (equal(s, n, "/StemSnapH")) { kind = 4; array = 1; }
        else if (equal(s, n, "/StemSnapV")) { kind = 5; array = 1; }
        else if (equal(s, n, "/BlueScale")) kind = 6;
        else if (equal(s, n, "/BlueShift")) kind = 7;
        else if (equal(s, n, "/BlueFuzz")) kind = 8;
        else if (equal(s, n, "/FamilyBlues")) { kind = 9; array = 1; }
        else if (equal(s, n, "/FamilyOtherBlues")) { kind = 10; array = 1; }
        if (kind < 0) continue;
        if (!values(&c, v, 14u, &count, array)) { view->hints_supported = 0; break; }
        if (kind <= 1) {
            if ((count & 1u) != 0u || count > (kind == 0 ? 14u : 10u) ||
                h->zone_count + count / 2u > 12u) { view->hints_supported = 0; break; }
            for (i = 0u; i < count; i += 2u) {
                uint32_t z = h->zone_count++;
                if (v[i] > v[i + 1u]) { view->hints_supported = 0; break; }
                h->zones[z * 2u] = v[i]; h->zones[z * 2u + 1u] = v[i + 1u];
                h->zone_top[z] = (unsigned char)(kind == 0 && i != 0u);
            }
        } else if (kind == 2 || kind == 3) {
            if (count != 1u || v[0] <= 0.0) { view->hints_supported = 0; break; }
            h->standard[kind == 2 ? 1 : 0] = v[0];
        } else if (kind == 4 || kind == 5) {
            uint32_t axis = kind == 4 ? 1u : 0u;
            if (count > 12u) { view->hints_supported = 0; break; }
            h->snap_count[axis] = count;
            for (i = 0u; i < count; ++i) h->snaps[axis][i] = v[i];
        } else if (kind >= 9) {
            if ((count & 1u) != 0u || count > (kind == 9 ? 14u : 10u)
                || h->family_count + count / 2u > 12u) { view->hints_supported = 0; break; }
            for (i = 0u; i < count; i += 2u) {
                uint32_t z = h->family_count++;
                if (v[i] > v[i + 1u]) { view->hints_supported = 0; break; }
                h->family_zones[z * 2u] = v[i]; h->family_zones[z * 2u + 1u] = v[i + 1u];
                h->family_top[z] = (unsigned char)(kind == 9 && i != 0u);
            }
        } else {
            if (count != 1u || v[0] < 0.0) { view->hints_supported = 0; break; }
            if (kind == 6) h->blue_scale = v[0];
            else if (kind == 7) h->blue_shift = v[0];
            else h->blue_fuzz = v[0];
        }
    }
    return 1;
}
