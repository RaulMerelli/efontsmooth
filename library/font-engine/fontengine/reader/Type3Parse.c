#include "fontengine/reader/Type3FontInternal.h"
#include "fontengine/reader/PostscriptGlyphName.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE3_MAX_BYTES (64u * 1024u * 1024u)
#define TYPE3_MAX_GLYPHS 65536u
#define TYPE3_MAX_TOTAL_COMMANDS 1000000u

static int same_value(const PsValue *value, const char *text)
{
    size_t length;
    if (text[0] == '/')
        ++text;
    length = strlen(text);
    return value->kind == FE_PS_NAME && value->length == length && memcmp(value->bytes, text, length) == 0;
}

static int read_metrics(const unsigned char *bytes, uint32_t length, FontEngineType3View *view)
{
    uint32_t position = 0u;
    uint32_t flags = 0u;
    while (position < length) {
        PsValue token;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            break;
        if (same_value(&token, "/FontType")) {
            PsValue value;
            if (!fe_type3_read_value(bytes, length, &position, &value) || value.kind != FE_PS_NUMBER ||
                value.number != 3.0)
                return 0;
            flags |= 1u;
        } else if (same_value(&token, "/FontName")) {
            PsValue value;
            if (!fe_type3_read_value(bytes, length, &position, &value) || value.kind != FE_PS_NAME ||
                value.executable || value.length == 0u || value.length > sizeof(view->name))
                return 0;
            memcpy(view->name, value.bytes, value.length);
            view->name_length = value.length;
            flags |= 2u;
        } else if (same_value(&token, "/FontMatrix")) {
            PsValue bracket, value;
            uint32_t index;
            double magnitude;
            if (!fe_type3_read_value(bytes, length, &position, &bracket) || !same_value(&bracket, "["))
                return 0;
            for (index = 0u; index < 6u; ++index) {
                if (!fe_type3_read_value(bytes, length, &position, &value) || value.kind != FE_PS_NUMBER ||
                    !(fabs(value.number) <= 10000000.0))
                    return 0;
                view->matrix[index] = value.number;
            }
            if (!fe_type3_read_value(bytes, length, &position, &value) || !same_value(&value, "]"))
                return 0;
            magnitude = sqrt(view->matrix[0] * view->matrix[0] + view->matrix[1] * view->matrix[1]);
            if (!(magnitude >= 1.0e-9) ||
                fabs(view->matrix[0] * view->matrix[3] - view->matrix[1] * view->matrix[2]) < 1.0e-18)
                return 0;
            view->units_per_em = 1.0 / magnitude;
            flags |= 4u;
        } else if (same_value(&token, "/FontBBox")) {
            PsValue bracket, item[4], close;
            uint32_t index;
            if (!fe_type3_read_value(bytes, length, &position, &bracket) ||
                !(same_value(&bracket, "[") || same_value(&bracket, "{")))
                return 0;
            for (index = 0u; index < 4u; ++index)
                if (!fe_type3_read_value(bytes, length, &position, &item[index]) ||
                    item[index].kind != FE_PS_NUMBER || fabs(item[index].number) > 10000000.0)
                    return 0;
            if (!fe_type3_read_value(bytes, length, &position, &close) ||
                !same_value(&close, same_value(&bracket, "[") ? "]" : "}"))
                return 0;
            view->descent = item[1].number;
            view->ascent = item[3].number;
            for (index = 0u; index < 4u; ++index)
                view->bbox[index] = item[index].number;
            view->has_bbox = 1;
            if (view->ascent <= view->descent || item[2].number < item[0].number)
                return 0;
        }
    }
    return (flags & 7u) == 7u;
}

static int append_glyph(FontEngineType3View *view, const Type3Glyph *glyph)
{
    Type3Glyph *replacement;
    uint32_t capacity;
    if (view->glyph_count >= TYPE3_MAX_GLYPHS)
        return 0;
    if (view->glyph_count == view->glyph_capacity) {
        capacity = view->glyph_capacity == 0u ? 32u : view->glyph_capacity * 2u;
        if (capacity > TYPE3_MAX_GLYPHS)
            capacity = TYPE3_MAX_GLYPHS;
        replacement = (Type3Glyph *)realloc(view->glyphs, (size_t)capacity * sizeof(*replacement));
        if (replacement == 0)
            return 0;
        view->glyphs = replacement;
        view->glyph_capacity = capacity;
    }
    view->glyphs[view->glyph_count++] = *glyph;
    return 1;
}

static void release_glyph(Type3Glyph *glyph)
{
    uint32_t index;
    free(glyph->commands);
    for (index = 0u; index < glyph->text_run_count; ++index) {
        free(glyph->text_runs[index].family);
        free(glyph->text_runs[index].text);
    }
    free(glyph->text_runs);
}

static void init_execution(PsExecution *state, Type3Glyph *glyph, const PsProcedure *procedures,
                           uint32_t procedure_count)
{
    memset(state, 0, sizeof(*state));
    state->procedures = procedures;
    state->procedure_count = procedure_count;
    state->glyph = glyph;
    state->state.scale_x = 1.0;
    state->state.scale_y = 1.0;
    state->state.line_width = 1.0;
    state->state.flatness = 1.0;
    state->state.miter_limit = 10.0;
    state->state.font_size = 1000.0;
    state->state.font_matrix[0] = state->state.font_matrix[3] = 1000.0;
}

static void apply_explicit_encoding(const unsigned char *bytes, uint32_t length, FontEngineType3View *view)
{
    uint32_t position = 0u;
    while (position < length) {
        PsValue token, code, name, operation;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            return;
        if (!same_value(&token, "Encoding"))
            continue;
        if (!fe_type3_read_value(bytes, length, &position, &code) ||
            !fe_type3_read_value(bytes, length, &position, &name) ||
            !fe_type3_read_value(bytes, length, &position, &operation))
            return;
        if (code.kind != FE_PS_NUMBER || code.number < 0.0 || code.number > 255.0 ||
            floor(code.number) != code.number || name.kind != FE_PS_NAME || name.executable ||
            !same_value(&operation, "put"))
            continue;
        {
            uint32_t index;
            for (index = 0u; index < view->glyph_count; ++index) {
                Type3Glyph *glyph = &view->glyphs[index];
                if (glyph->codepoint == 0u && glyph->name_length == name.length &&
                    memcmp(glyph->name, name.bytes, name.length) == 0)
                    glyph->codepoint = (uint32_t)code.number;
            }
        }
    }
}

static int parse_char_procs(const unsigned char *bytes, uint32_t length, uint32_t start,
                            const PsProcedure *procedures, uint32_t procedure_count,
                            FontEngineType3View *view)
{
    uint32_t position = start;
    uint32_t total_commands = 0u;
    uint32_t index;
    int found_notdef = 0;
    int found_begin = 0;
    int literal_dictionary = 0;
    while (position < length) {
        PsValue token;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            return 0;
        if (same_value(&token, "begin") || same_value(&token, "<<")) {
            literal_dictionary = same_value(&token, "<<");
            found_begin = 1;
            break;
        }
    }
    if (!found_begin)
        return 0;
    while (position < length) {
        PsValue token;
        const unsigned char *body;
        uint32_t body_length;
        Type3Glyph glyph;
        PsExecution *state;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            break;
        if (same_value(&token, literal_dictionary ? ">>" : "end"))
            break;
        if (token.kind != FE_PS_NAME || token.executable || token.length == 0u ||
            token.length > sizeof(glyph.name) ||
            !fe_type3_read_procedure(bytes, length, &position, &body, &body_length))
            return 0;
        memset(&glyph, 0, sizeof(glyph));
        memcpy(glyph.name, token.bytes, token.length);
        glyph.name_length = token.length;
        glyph.codepoint = fe_postscript_glyph_name_codepoint(glyph.name, glyph.name_length);
        state = (PsExecution *)calloc(1u, sizeof(*state));
        if (state == 0)
            return 0;
        init_execution(state, &glyph, procedures, procedure_count);
        state->font_view = view;
        {
            int built =
                fe_type3_build_glyph(procedures, procedure_count, glyph.name, glyph.name_length, state);
            if (built < 0)
                built = fe_type3_build_named_char(procedures, procedure_count, glyph.name, glyph.name_length,
                                                   state);
            if (built < 0)
                built = fe_type3_execute(body, body_length, state, 0u);
            if (!built || (!state->width_set && !view->has_default_advance)) {
                fe_type3_execution_clear(state);
                free(state);
                release_glyph(&glyph);
                return 0;
            }
        }
        glyph.advance = state->width_set ? state->advance : view->default_advance;
        glyph.advance_y = state->width_set ? state->advance_y : view->default_advance_y;
        glyph.secondary_advance_x = state->width_set ? state->secondary_advance_x : glyph.advance;
        glyph.secondary_advance_y = state->width_set ? state->secondary_advance_y : glyph.advance_y;
        glyph.secondary_origin_x = state->secondary_origin_x;
        glyph.secondary_origin_y = state->secondary_origin_y;
        if (glyph.has_color)
            view->has_color = 1;
        fe_type3_execution_clear(state);
        free(state);
        total_commands += glyph.command_count;
        if (total_commands > TYPE3_MAX_TOTAL_COMMANDS) {
            release_glyph(&glyph);
            return 0;
        }
        if (glyph.name_length == 7u && memcmp(glyph.name, ".notdef", 7u) == 0)
            found_notdef = 1;
        for (index = 0u; index < view->glyph_count; ++index)
            if (view->glyphs[index].name_length == glyph.name_length &&
                memcmp(view->glyphs[index].name, glyph.name, glyph.name_length) == 0)
                break;
        if (index != view->glyph_count || !append_glyph(view, &glyph)) {
            release_glyph(&glyph);
            return 0;
        }
        fe_type3_skip_space(bytes, length, &position);
        if (literal_dictionary)
            continue;
        if (length - position >= 4u && memcmp(bytes + position, "bind", 4u) == 0)
            position += 4u;
        if (!fe_type3_read_value(bytes, length, &position, &token) ||
            (!same_value(&token, "def") && !same_value(&token, "put"))) {
            return 0;
        }
    }
    return found_notdef && view->glyph_count != 0u;
}

static int parse_character_defs(const unsigned char *bytes, uint32_t length, uint32_t marker,
                                const PsProcedure *procedures, uint32_t procedure_count,
                                FontEngineType3View *view)
{
    typedef struct Definition {
        unsigned char name[256];
        uint32_t name_length;
        const unsigned char *body;
        uint32_t length;
    } Definition;
    Definition *definitions = 0;
    uint32_t definition_count = 0u, definition_capacity = 0u, position = marker, index, code;
    int found_end = 0;
    while (position < length) {
        PsValue token;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            return 0;
        if (same_value(&token, "begin"))
            break;
    }
    while (position < length) {
        PsValue token;
        const unsigned char *body;
        uint32_t body_length;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            break;
        if (same_value(&token, "end")) {
            found_end = 1;
            break;
        }
        if (token.kind != FE_PS_NAME || token.executable || token.length == 0u || token.length > 256u ||
            !fe_type3_read_procedure(bytes, length, &position, &body, &body_length))
            goto fail;
        if (definition_count == definition_capacity) {
            Definition *replacement;
            uint32_t capacity = definition_capacity == 0u ? 16u : definition_capacity * 2u;
            replacement = (Definition *)realloc(definitions, (size_t)capacity * sizeof(*definitions));
            if (replacement == 0)
                goto fail;
            definitions = replacement;
            definition_capacity = capacity;
        }
        memcpy(definitions[definition_count].name, token.bytes, token.length);
        definitions[definition_count].name_length = token.length;
        definitions[definition_count].body = body;
        definitions[definition_count].length = body_length;
        ++definition_count;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            goto fail;
    }
    if (!found_end)
        goto fail;
    for (code = 0u; code < 256u; ++code) {
        for (index = 0u; index < definition_count; ++index) {
            Type3Glyph glyph;
            PsExecution *state;
            if (view->encoding[code][0] == 0u ||
                definitions[index].name_length != strlen((const char *)view->encoding[code]) ||
                memcmp(definitions[index].name, view->encoding[code], definitions[index].name_length) != 0)
                continue;
            memset(&glyph, 0, sizeof(glyph));
            memcpy(glyph.name, definitions[index].name, definitions[index].name_length);
            glyph.name_length = definitions[index].name_length;
            glyph.codepoint = fe_postscript_glyph_name_codepoint(glyph.name, glyph.name_length);
            if (glyph.codepoint == 0u)
                glyph.codepoint = code;
            glyph.advance = 600.0;
            state = (PsExecution *)calloc(1u, sizeof(*state));
            if (state == 0)
                goto fail;
            init_execution(state, &glyph, procedures, procedure_count);
            state->font_view = view;
            state->advance = glyph.advance;
            state->secondary_advance_x = glyph.advance;
            state->width_set = 1;
            if (!fe_type3_execute(definitions[index].body, definitions[index].length, state, 0u)) {
                fe_type3_execution_clear(state);
                free(state);
                release_glyph(&glyph);
                goto fail;
            }
            glyph.advance = state->advance;
            glyph.advance_y = state->advance_y;
            glyph.secondary_advance_x = state->secondary_advance_x;
            glyph.secondary_advance_y = state->secondary_advance_y;
            glyph.secondary_origin_x = state->secondary_origin_x;
            glyph.secondary_origin_y = state->secondary_origin_y;
            fe_type3_execution_clear(state);
            free(state);
            if (!append_glyph(view, &glyph)) {
                release_glyph(&glyph);
                goto fail;
            }
            break;
        }
    }
    free(definitions);
    return view->glyph_count != 0u;
fail:
    free(definitions);
    return 0;
}

/* Type 3 fonts may construct glyphs without a CharProcs dictionary. */
static int parse_build_procedures(const PsProcedure *procedures, uint32_t count,
                                  FontEngineType3View *view)
{
    uint32_t code, i, total_commands = 0u;
    int found = 0;
    for (i = 0u; i < count && !found; ++i) {
        const PsProcedure *p = &procedures[i];
        if (!p->charproc && ((p->name_length == 10u && memcmp(p->name, "BuildGlyph", 10u) == 0) ||
                             (p->name_length == 9u && memcmp(p->name, "BuildChar", 9u) == 0)))
            found = 1;
    }
    if (!found)
        return 0;
    for (code = 0u; code < 256u; ++code) {
        const unsigned char *name = view->encoding[code];
        uint32_t length = (uint32_t)strlen((const char *)name);
        Type3Glyph glyph;
        PsExecution *state;
        int built;
        if (length == 0u) {
            name = (const unsigned char *)".notdef";
            length = 7u;
        }
        for (i = 0u; i < view->glyph_count; ++i)
            if (view->glyphs[i].name_length == length && memcmp(view->glyphs[i].name, name, length) == 0)
                break;
        if (i != view->glyph_count)
            continue;
        memset(&glyph, 0, sizeof(glyph));
        memcpy(glyph.name, name, length);
        glyph.name_length = length;
        glyph.codepoint = fe_postscript_glyph_name_codepoint(name, length);
        if (glyph.codepoint == 0u && !(length == 7u && memcmp(name, ".notdef", 7u) == 0))
            glyph.codepoint = code;
        state = (PsExecution *)calloc(1u, sizeof(*state));
        if (state == 0)
            return 0;
        init_execution(state, &glyph, procedures, count);
        state->font_view = view;
        built = fe_type3_build_glyph(procedures, count, name, length, state);
        if (built < 0)
            built = fe_type3_build_char(procedures, count, code, state);
        if (built <= 0 || !state->width_set) {
            fe_type3_execution_clear(state);
            free(state);
            release_glyph(&glyph);
            return 0;
        }
        glyph.advance = state->advance;
        glyph.advance_y = state->advance_y;
        glyph.secondary_advance_x = state->secondary_advance_x;
        glyph.secondary_advance_y = state->secondary_advance_y;
        glyph.secondary_origin_x = state->secondary_origin_x;
        glyph.secondary_origin_y = state->secondary_origin_y;
        if (glyph.has_color)
            view->has_color = 1;
        fe_type3_execution_clear(state);
        free(state);
        total_commands += glyph.command_count;
        if (total_commands > TYPE3_MAX_TOTAL_COMMANDS || !append_glyph(view, &glyph)) {
            release_glyph(&glyph);
            return 0;
        }
    }
    return view->glyph_count != 0u;
}

int fe_type3_parse_font_body(const unsigned char *bytes, uint32_t byte_count, FontEngineType3View *view)
{
    PsProcedure *procedures = 0;
    uint32_t procedure_count = 0u;
    uint32_t position = 0u;
    uint32_t charprocs_start = 0u;
    uint32_t characterdefs_start = 0u;
    uint32_t index;
    int success;
    if (bytes == 0 || view == 0 || byte_count == 0u || byte_count > TYPE3_MAX_BYTES ||
        !read_metrics(bytes, byte_count, view)) {
        return 0;
    }
    fe_type3_globals(bytes, byte_count, view);
    fe_type3_show_encoding(bytes, byte_count, view);
    while (position < byte_count) {
        PsValue token;
        if (!fe_type3_read_value(bytes, byte_count, &position, &token))
            break;
        if (!token.executable && same_value(&token, "/CharProcs"))
            charprocs_start = position;
        else if (same_value(&token, "CharacterDefs"))
            characterdefs_start = position;
    }
    if (!fe_type3_collect_procedures(bytes, byte_count, &procedures, &procedure_count)) {
        return 0;
    }
    if (charprocs_start != 0u) {
        view->has_default_advance =
            fe_type3_buildglyph_advance(bytes, byte_count, &view->default_advance, &view->default_advance_y);
        success = parse_char_procs(bytes, byte_count, charprocs_start, procedures, procedure_count, view);
    } else if (characterdefs_start != 0u)
        success =
            parse_character_defs(bytes, byte_count, characterdefs_start, procedures, procedure_count, view);
    else
        success = parse_build_procedures(procedures, procedure_count, view);
    free(procedures);
    if (!success)
        return 0;
    if (charprocs_start != 0u)
        apply_explicit_encoding(bytes, byte_count, view);
    for (index = 0u; index < view->glyph_count; ++index)
        if (view->glyphs[index].command_count > TYPE3_MAX_TOTAL_COMMANDS)
            return 0;
    return fe_type3_apply_font_matrix(view);
}

void fe_type3_release(FontEngineType3View *view)
{
    uint32_t glyph_index;
    if (view == 0)
        return;
    for (glyph_index = 0u; glyph_index < view->glyph_count; ++glyph_index) {
        Type3Glyph *glyph = &view->glyphs[glyph_index];
        release_glyph(glyph);
    }
    free(view->glyphs);
    memset(view, 0, sizeof(*view));
}
