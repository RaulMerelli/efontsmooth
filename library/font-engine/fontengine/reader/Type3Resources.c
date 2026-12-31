#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE3_RESOURCE_LIMIT 32u
#define TYPE3_RESOURCE_BYTES (64u * 1024u * 1024u)

typedef struct Type3Resource {
    const unsigned char *body;
    uint32_t length;
    uint32_t start, end;
    unsigned char name[256];
    uint32_t name_length;
    unsigned int kind;
    unsigned int status;
    FontEngineType3View *view;
} Type3Resource;

struct Type3Resources {
    uint32_t count;
    uint32_t depth;
    Type3Resource entries[TYPE3_RESOURCE_LIMIT];
};

static int starts(const unsigned char *line, uint32_t length, const char *prefix)
{
    size_t n = strlen(prefix);
    return n <= length && memcmp(line, prefix, n) == 0;
}

/* DSC identifies resources by name. The first font is the requested font, as in
   the original single-font reader. Other fonts are loaded only when selected. */
static int collect(const unsigned char *bytes, uint32_t length, Type3Resources *resources)
{
    uint32_t pos = 0u, active = TYPE3_RESOURCE_LIMIT;
    while (pos < length) {
        uint32_t start = pos, end, next, name_start, name_end;
        unsigned int kind = 0u;
        while (pos < length && bytes[pos] != '\n' && bytes[pos] != '\r')
            ++pos;
        end = pos;
        if (pos < length && bytes[pos] == '\r')
            ++pos;
        if (pos < length && bytes[pos] == '\n')
            ++pos;
        next = pos;
        if (starts(bytes + start, end - start, "%%BeginFont:")) {
            kind = 1u;
            name_start = start + 12u;
        } else if (starts(bytes + start, end - start, "%%BeginResource:")) {
            name_start = start + 16u;
            while (name_start < end && (bytes[name_start] == ' ' || bytes[name_start] == '\t'))
                ++name_start;
            if (end - name_start < 4u || memcmp(bytes + name_start, "font", 4u) != 0 ||
                (end - name_start > 4u && bytes[name_start + 4u] != ' ' && bytes[name_start + 4u] != '\t'))
                continue;
            kind = 2u;
            name_start += 4u;
        } else {
            if (active != TYPE3_RESOURCE_LIMIT &&
                ((resources->entries[active].kind == 1u && starts(bytes + start, end - start, "%%EndFont")) ||
                 (resources->entries[active].kind == 2u &&
                  starts(bytes + start, end - start, "%%EndResource")))) {
                Type3Resource *entry = &resources->entries[active];
                entry->length = start - (uint32_t)(entry->body - bytes);
                entry->end = next;
                active = TYPE3_RESOURCE_LIMIT;
            }
            continue;
        }
        if (active != TYPE3_RESOURCE_LIMIT || resources->count == TYPE3_RESOURCE_LIMIT)
            return 0;
        while (name_start < end && (bytes[name_start] == ' ' || bytes[name_start] == '\t'))
            ++name_start;
        name_end = name_start;
        while (name_end < end && bytes[name_end] != ' ' && bytes[name_end] != '\t')
            ++name_end;
        if (name_end == name_start || name_end - name_start > 255u)
            return 0;
        active = resources->count++;
        resources->entries[active].kind = kind;
        resources->entries[active].body = bytes + next;
        resources->entries[active].start = start;
        resources->entries[active].name_length = name_end - name_start;
        memcpy(resources->entries[active].name, bytes + name_start, name_end - name_start);
    }
    return active == TYPE3_RESOURCE_LIMIT;
}

const FontEngineType3View *fe_type3_find_resource(const PsExecution *state)
{
    Type3Resources *resources;
    uint32_t i;
    if (state->font_view == 0 || state->font_view->resources == 0)
        return 0;
    resources = state->font_view->resources;
    for (i = 0u; i < resources->count; ++i) {
        Type3Resource *entry = &resources->entries[i];
        if (entry->name_length != state->state.font_name_length ||
            memcmp(entry->name, state->state.font_name, entry->name_length) != 0)
            continue;
        if (entry->status == 0) {
            FontEngineType3View *view;
            if (resources->depth >= 16u)
                return 0;
            view = (FontEngineType3View *)calloc(1u, sizeof(*view));
            if (view == 0)
                return 0;
            entry->view = view;
            entry->status = 1u;
            view->resources = resources;
            view->units_per_em = 1000.0;
            view->ascent = 800.0;
            view->descent = -200.0;
            ++resources->depth;
            if (!fe_type3_parse_font_body(entry->body, entry->length, view) ||
                view->name_length != entry->name_length ||
                memcmp(view->name, entry->name, entry->name_length) != 0)
                entry->status = 3u;
            else
                entry->status = 2u;
            --resources->depth;
        }
        return entry->status == 2u ? entry->view : 0;
    }
    return 0;
}

/* An unwrapped main font can follow DSC font resources. Remove resource
   blocks before scanning or parsing the main font's PostScript source. */
static unsigned char *main_source(const unsigned char *bytes, uint32_t length,
                                  const Type3Resources *resources)
{
    unsigned char *source = (unsigned char *)malloc(length);
    uint32_t i, pos = 0u;
    int has_type = 0, has_name = 0;
    if (source == 0)
        return 0;
    memcpy(source, bytes, length);
    for (i = 0u; i < resources->count; ++i) {
        const Type3Resource *entry = &resources->entries[i];
        memset(source + entry->start, ' ', entry->end - entry->start);
    }
    while (pos < length) {
        PsValue value;
        if (!fe_type3_read_value(source, length, &pos, &value))
            break;
        if (value.kind != FE_PS_NAME || value.executable)
            continue;
        if (value.length == 8u && memcmp(value.bytes, "FontType", 8u) == 0)
            has_type = 1;
        if (value.length == 8u && memcmp(value.bytes, "FontName", 8u) == 0)
            has_name = 1;
    }
    if (has_type && has_name)
        return source;
    free(source);
    return 0;
}

int fe_type3_parse_font(const unsigned char *bytes, uint32_t length, FontEngineType3View *view)
{
    Type3Resources *resources;
    uint32_t i;
    int result = 0;
    unsigned char *source = 0;
    if (bytes == 0 || view == 0 || length == 0 || length > TYPE3_RESOURCE_BYTES)
        return 0;
    resources = (Type3Resources *)calloc(1u, sizeof(*resources));
    if (resources == 0)
        return 0;
    if (!collect(bytes, length, resources))
        goto done;
    if (resources->count == 0) {
        result = fe_type3_parse_font_body(bytes, length, view);
        goto done;
    }
    /* Ambiguous DSC names cannot safely identify a resource. */
    for (i = 0u; i < resources->count; ++i) {
        uint32_t j;
        for (j = 0u; j < i; ++j)
            if (resources->entries[i].name_length == resources->entries[j].name_length &&
                memcmp(resources->entries[i].name, resources->entries[j].name,
                       resources->entries[i].name_length) == 0)
                goto done;
    }
    view->resources = resources;
    source = main_source(bytes, length, resources);
    if (source != 0) {
        result = fe_type3_parse_font_body(source, length, view);
    } else {
        /* Preserve the reader's first-font selection for a wrapped input. */
        resources->entries[0].status = 1u;
        result = fe_type3_parse_font_body(resources->entries[0].body, resources->entries[0].length, view);
        if (result && (view->name_length != resources->entries[0].name_length ||
                       memcmp(view->name, resources->entries[0].name, view->name_length) != 0))
            result = 0;
    }
done:
    free(source);
    view->resources = 0;
    for (i = 0u; i < resources->count; ++i) {
        FontEngineType3View *child = resources->entries[i].view;
        if (child != 0) {
            child->resources = 0;
            fe_type3_release(child);
            free(child);
        }
    }
    free(resources);
    return result;
}

int fe_type3_resource_glyph(const FontEngineType3View *view, uint32_t code,
                             const Type3Glyph **out_glyph)
{
    const Type3Glyph *notdef = 0;
    const unsigned char *name;
    size_t length;
    uint32_t i;
    if (view == 0 || code > 255u || out_glyph == 0)
        return 0;
    name = view->encoding[code];
    length = strlen((const char *)name);
    for (i = 0u; i < view->glyph_count; ++i) {
        const Type3Glyph *glyph = &view->glyphs[i];
        if (glyph->name_length == 7u && memcmp(glyph->name, ".notdef", 7u) == 0)
            notdef = glyph;
        if (length != 0u && glyph->name_length == length && memcmp(glyph->name, name, length) == 0) {
            *out_glyph = glyph;
            return 1;
        }
    }
    *out_glyph = notdef;
    return notdef != 0;
}

static int map_point(PsExecution *state, const FontEngineType3View *view, double x, double y,
                     double *px, double *py)
{
    const double *f = state->state.font_matrix;
    double a = *px / view->units_per_em, b = *py / view->units_per_em;
    *px = x + f[0] * a + f[2] * b + f[4];
    *py = y + f[1] * a + f[3] * b + f[5];
    return fe_type3_transform_point(&state->state, px, py);
}

static int append_clips(PsExecution *state)
{
    const PsClip *clips[64], *clip = state->state.clip;
    uint32_t count = 0u, i;
    FontEngineVectorCommand marker;
    while (clip != 0) {
        if (count == 64u)
            return 0;
        clips[count++] = clip;
        clip = clip->previous;
    }
    while (count != 0u) {
        clip = clips[--count];
        for (i = 0u; i < clip->count; ++i)
            if (!fe_type3_append_paint(state, &clip->commands[i]))
                return 0;
        memset(&marker, 0, sizeof(marker));
        marker.opcode = (FontEngineVectorCommandOpcode)clip->opcode;
        if (!fe_type3_append_paint(state, &marker))
            return 0;
    }
    return 1;
}

int fe_type3_show_resource_glyph(PsExecution *state, const FontEngineType3View *view,
                                  const Type3Glyph *glyph, double x, double y)
{
    const double *f = state->state.font_matrix;
    double det = (f[0] * f[3] - f[1] * f[2]) *
                 (state->state.scale_x * state->state.scale_y - state->state.skew_x * state->state.skew_y);
    double stroke_scale = sqrt(fabs(det)) / view->units_per_em;
    uint32_t i, path_start = 0u, output_path_start = 0u;
    int group_start = 1;
    double placement[6];
    placement[0] = state->state.scale_x * f[0] + state->state.skew_x * f[1];
    placement[1] = state->state.skew_y * f[0] + state->state.scale_y * f[1];
    placement[2] = state->state.scale_x * f[2] + state->state.skew_x * f[3];
    placement[3] = state->state.skew_y * f[2] + state->state.scale_y * f[3];
    placement[4] = 0.0;
    placement[5] = 0.0;
    if (glyph->text_run_count != 0u || state->color_transform_active)
        return 0;
    if (state->state.no_paint)
        return 1;
    if (glyph->has_color)
        state->glyph->has_color = 1;
    for (i = 0u; i < glyph->command_count; ++i) {
        FontEngineVectorCommand c = glyph->commands[i];
        int paint = c.opcode == FONT_ENGINE_VECTOR_FILL || c.opcode == FONT_ENGINE_VECTOR_EOFILL ||
                    c.opcode == FONT_ENGINE_VECTOR_STROKE;
        if (group_start) {
            if (!append_clips(state))
                return 0;
            if (state->glyph->has_color) {
                FontEngineVectorCommand color;
                memset(&color, 0, sizeof(color));
                color.opcode = FONT_ENGINE_VECTOR_COLOR;
                color.x1 = state->state.explicit_color ? state->state.color[0] : -1.0;
                color.y1 = state->state.color[1];
                color.x2 = state->state.color[2];
                if (!fe_type3_append_paint(state, &color))
                    return 0;
            }
            group_start = 0;
        }
        if (i == path_start)
            output_path_start = state->glyph->command_count;
        if (c.opcode == FONT_ENGINE_VECTOR_MOVE || c.opcode == FONT_ENGINE_VECTOR_LINE ||
            c.opcode == FONT_ENGINE_VECTOR_CUBIC) {
            if (!map_point(state, view, x, y, &c.x1, &c.y1))
                return 0;
        }
        if (c.opcode == FONT_ENGINE_VECTOR_CUBIC &&
            (!map_point(state, view, x, y, &c.x2, &c.y2) || !map_point(state, view, x, y, &c.x3, &c.y3)))
            return 0;
        if (c.opcode == FONT_ENGINE_VECTOR_STROKE && c.stroke_width != 0.0 &&
            !fe_type3_similarity(placement)) {
            FontEngineVectorCommand *expanded = 0;
            double identity[6] = {1, 0, 0, 1, 0, 0};
            uint32_t n = 0u, j;
            const double *parent = state->font_view->matrix;
            double magnitude = state->font_view->units_per_em / view->units_per_em *
                               (fabs(parent[0] * placement[0] + parent[2] * placement[1]) +
                                fabs(parent[1] * placement[0] + parent[3] * placement[1]) +
                                fabs(parent[0] * placement[2] + parent[2] * placement[3]) +
                                fabs(parent[1] * placement[2] + parent[3] * placement[3]));
            if (!fe_type3_affine_stroke(glyph->commands + path_start, i - path_start, c.stroke_width,
                                         c.line_cap, (uint32_t)c.x2, c.y2, identity, magnitude, &expanded,
                                         &n))
                return 0;
            /* Replace the mapped centerline already appended for this paint. */
            state->glyph->command_count = output_path_start;
            for (j = 0u; j < n; ++j) {
                FontEngineVectorCommand *v = &expanded[j];
                if ((v->opcode == FONT_ENGINE_VECTOR_MOVE || v->opcode == FONT_ENGINE_VECTOR_LINE ||
                     v->opcode == FONT_ENGINE_VECTOR_CUBIC) &&
                    !map_point(state, view, x, y, &v->x1, &v->y1)) {
                    free(expanded);
                    return 0;
                }
                if (v->opcode == FONT_ENGINE_VECTOR_CUBIC &&
                    (!map_point(state, view, x, y, &v->x2, &v->y2) ||
                     !map_point(state, view, x, y, &v->x3, &v->y3))) {
                    free(expanded);
                    return 0;
                }
                if (!fe_type3_append_paint(state, v)) {
                    free(expanded);
                    return 0;
                }
            }
            free(expanded);
            group_start = 1;
            path_start = i + 1u;
            continue;
        }
        if (c.opcode == FONT_ENGINE_VECTOR_STROKE)
            c.stroke_width *= stroke_scale;
        if (c.opcode == FONT_ENGINE_VECTOR_COLOR && c.x1 < 0.0 && state->state.explicit_color) {
            c.x1 = state->state.color[0];
            c.y1 = state->state.color[1];
            c.x2 = state->state.color[2];
        }
        if (!fe_type3_append_paint(state, &c))
            return 0;
        if (paint) {
            group_start = 1;
            path_start = i + 1u;
        } else if (c.opcode == FONT_ENGINE_VECTOR_CLIP || c.opcode == FONT_ENGINE_VECTOR_EOCLIP ||
                   c.opcode == FONT_ENGINE_VECTOR_COLOR)
            path_start = i + 1u;
    }
    return 1;
}
static void resource_advance(const PsExecution *state, const FontEngineType3View *view,
                             const Type3Glyph *glyph, double *dx, double *dy)
{
    const double *f = state->state.font_matrix;
    double x = glyph->advance / view->units_per_em, y = glyph->advance_y / view->units_per_em;
    *dx = f[0] * x + f[2] * y;
    *dy = f[1] * x + f[3] * y;
}

int fe_type3_resource_width(PsExecution *state, const FontEngineType3View *view,
                             const PsValue *text, double *dx, double *dy)
{
    const unsigned char *bytes = fe_type3_string_data(state, text);
    uint32_t i;
    if (bytes == 0 || !fe_type3_readable(state, text))
        return 0;
    *dx = *dy = 0.0;
    for (i = 0u; i < text->length; ++i) {
        const Type3Glyph *glyph;
        double x, y;
        if (!fe_type3_resource_glyph(view, bytes[i], &glyph))
            return 0;
        resource_advance(state, view, glyph, &x, &y);
        *dx += x;
        *dy += y;
    }
    return fabs(*dx) <= 1.0e12 && fabs(*dy) <= 1.0e12;
}

int fe_type3_resource_show(PsExecution *state, const FontEngineType3View *view, const PsValue *text,
                            const double *positions, uint32_t count, int mode, double ax, double ay,
                            int character, double cx, double cy)
{
    const unsigned char *bytes = fe_type3_string_data(state, text);
    double x, y;
    uint32_t i;
    if (bytes == 0 || !fe_type3_readable(state, text) || state->current_path_count == 0 ||
        !fe_type3_current_point(state, &x, &y) ||
        (positions != 0 && (mode < 0 || mode > 2 || text->length > count / (mode == 2 ? 2u : 1u))))
        return 0;
    for (i = 0u; i < text->length; ++i) {
        const Type3Glyph *glyph;
        FontEngineVectorCommand move;
        double dx, dy;
        if (!fe_type3_resource_glyph(view, bytes[i], &glyph))
            return 0;
        if (glyph->text_run_count != 0u)
            return -1;
        if (!fe_type3_show_resource_glyph(state, view, glyph, x, y))
            return 0;
        if (positions != 0) {
            dx = mode == 1 ? 0.0 : positions[i * (mode == 2 ? 2u : 1u)];
            dy = mode == 0 ? 0.0 : positions[i * (mode == 2 ? 2u : 1u) + (mode == 2 ? 1u : 0u)];
        } else {
            resource_advance(state, view, glyph, &dx, &dy);
            dx += ax + (bytes[i] == character ? cx : 0.0);
            dy += ay + (bytes[i] == character ? cy : 0.0);
        }
        x += dx;
        y += dy;
        memset(&move, 0, sizeof(move));
        move.opcode = FONT_ENGINE_VECTOR_MOVE;
        move.x1 = x;
        move.y1 = y;
        if (!fe_type3_append_mapped(state, move))
            return 0;
    }
    return 1;
}
