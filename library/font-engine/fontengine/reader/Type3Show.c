#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Adobe StandardEncoding, with .notdef in unassigned slots. */
void fe_type3_standard_encoding(unsigned char encoding[256][256])
{
    static const char *const ascii[] = {
        "space",      "exclam",    "quotedbl",   "numbersign", "dollar", "percent", "ampersand",
        "quoteright", "parenleft", "parenright", "asterisk",   "plus",   "comma",   "hyphen",
        "period",     "slash",     "zero",       "one",        "two",    "three",   "four",
        "five",       "six",       "seven",      "eight",      "nine",   "colon",   "semicolon",
        "less",       "equal",     "greater",    "question",   "at"};
    static const char *const punctuation[] = {"bracketleft", "backslash",  "bracketright",
                                              "asciicircum", "underscore", "quoteleft"};
    static const struct {
        unsigned int code;
        const char *name;
    } high[] = {{161, "exclamdown"},
                {162, "cent"},
                {163, "sterling"},
                {164, "fraction"},
                {165, "yen"},
                {166, "florin"},
                {167, "section"},
                {168, "currency"},
                {169, "quotesingle"},
                {170, "quotedblleft"},
                {171, "guillemotleft"},
                {172, "guilsinglleft"},
                {173, "guilsinglright"},
                {174, "fi"},
                {175, "fl"},
                {177, "endash"},
                {178, "dagger"},
                {179, "daggerdbl"},
                {180, "periodcentered"},
                {182, "paragraph"},
                {183, "bullet"},
                {184, "quotesinglbase"},
                {185, "quotedblbase"},
                {186, "quotedblright"},
                {187, "guillemotright"},
                {188, "ellipsis"},
                {189, "perthousand"},
                {191, "questiondown"},
                {193, "grave"},
                {194, "acute"},
                {195, "circumflex"},
                {196, "tilde"},
                {197, "macron"},
                {198, "breve"},
                {199, "dotaccent"},
                {200, "dieresis"},
                {202, "ring"},
                {203, "cedilla"},
                {205, "hungarumlaut"},
                {206, "ogonek"},
                {207, "caron"},
                {208, "emdash"},
                {225, "AE"},
                {227, "ordfeminine"},
                {232, "Lslash"},
                {233, "Oslash"},
                {234, "OE"},
                {235, "ordmasculine"},
                {241, "ae"},
                {245, "dotlessi"},
                {248, "lslash"},
                {249, "oslash"},
                {250, "oe"},
                {251, "germandbls"}};
    unsigned int i;
    memset(encoding, 0, 256u * 256u);
    for (i = 0u; i < sizeof(ascii) / sizeof(ascii[0]); ++i)
        strcpy((char *)encoding[32u + i], ascii[i]);
    for (i = 'A'; i <= 'Z'; ++i)
        encoding[i][0] = (unsigned char)i;
    for (i = 'a'; i <= 'z'; ++i)
        encoding[i][0] = (unsigned char)i;
    for (i = 0u; i < sizeof(punctuation) / sizeof(punctuation[0]); ++i)
        strcpy((char *)encoding[91u + i], punctuation[i]);
    strcpy((char *)encoding[123], "braceleft");
    strcpy((char *)encoding[124], "bar");
    strcpy((char *)encoding[125], "braceright");
    strcpy((char *)encoding[126], "asciitilde");
    for (i = 0u; i < sizeof(high) / sizeof(high[0]); ++i)
        strcpy((char *)encoding[high[i].code], high[i].name);
}

static int named(const PsValue *value, const char *name)
{
    return value->kind == FE_PS_NAME && value->length == strlen(name) &&
           memcmp(value->bytes, name, value->length) == 0;
}

static void encoding_name(unsigned char destination[256], const PsValue *name)
{
    memset(destination, 0, 256u);
    if (name->kind == FE_PS_NAME && !name->executable && name->length < 256u)
        memcpy(destination, name->bytes, name->length);
}

static int evaluate_encoding(const unsigned char *bytes, uint32_t length, uint32_t start, uint32_t *end,
                             FontEngineType3View *view)
{
    PsExecution *state;
    PsValue token, key, value, item;
    uint32_t position = start, code;
    unsigned char (*names)[256];
    int ok = 0, found = 0;
    while (position < length) {
        if (!fe_type3_read_value(bytes, length, &position, &token))
            return 0;
        if (token.kind == FE_PS_NAME && token.executable && named(&token, "def")) {
            found = 1;
            break;
        }
    }
    if (!found)
        return 0;
    state = (PsExecution *)calloc(1u, sizeof(*state));
    names = (unsigned char (*)[256])calloc(256u, 256u);
    if (state == 0 || names == 0) {
        free(state);
        free(names);
        return 0;
    }
    state->font_view = view;
    if (!fe_type3_execute(bytes + start, position - start, state, 0u))
        goto done;
    memset(&key, 0, sizeof(key));
    key.kind = FE_PS_NAME;
    memcpy(key.bytes, "Encoding", 8u);
    key.length = 8u;
    if (!fe_type3_dictionary_local(state, &key, &value) || value.kind != FE_PS_ARRAY ||
        value.number_count > 256u)
        goto done;
    for (code = 0u; code < value.number_count; ++code) {
        if (!fe_type3_array_get(state, &value, code, &item))
            goto done;
        encoding_name(names[code], &item);
    }
    memcpy(view->encoding, names, 256u * 256u);
    *end = position;
    ok = 1;
done:
    fe_type3_execution_clear(state);
    free(names);
    free(state);
    return ok;
}

void fe_type3_show_encoding(const unsigned char *bytes, uint32_t length, FontEngineType3View *view)
{
    uint32_t position = 0u;
    fe_type3_standard_encoding(view->encoding);
    while (position < length) {
        PsValue token, a, b, op;
        uint32_t start;
        fe_type3_skip_space(bytes, length, &position);
        start = position;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            break;
        if (!named(&token, "Encoding"))
            continue;
        if (!token.executable && evaluate_encoding(bytes, length, start, &position, view))
            continue;
        if (!fe_type3_read_value(bytes, length, &position, &a))
            break;
        if (!token.executable) {
            if (named(&a, "StandardEncoding")) {
                fe_type3_standard_encoding(view->encoding);
            } else if (named(&a, "[")) {
                unsigned int code = 0u;
                memset(view->encoding, 0, sizeof(view->encoding));
                while (code < 256u && fe_type3_read_value(bytes, length, &position, &b) && !named(&b, "]"))
                    encoding_name(view->encoding[code++], &b);
            } else {
                /* An explicitly constructed encoding starts with .notdef entries. */
                memset(view->encoding, 0, sizeof(view->encoding));
                /* Subsequent Encoding code /name put operations populate the array. */
            }
        } else if (a.kind == FE_PS_NUMBER && a.number >= 0.0 && a.number < 256.0 &&
                   a.number == floor(a.number) && fe_type3_read_value(bytes, length, &position, &b) &&
                   fe_type3_read_value(bytes, length, &position, &op) && named(&op, "put")) {
            encoding_name(view->encoding[(unsigned int)a.number], &b);
        }
    }
}

static int same_name(const unsigned char *name, uint32_t length, const unsigned char *other)
{
    return length == strlen((const char *)other) && memcmp(name, other, length) == 0;
}

static int build_shown_glyph(PsExecution *state, const PsProcedure *procedure, uint32_t code,
                             PsExecution *child)
{
    const unsigned char *name = state->font_view->encoding[code];
    uint32_t length = (uint32_t)strlen((const char *)name);
    int built;
    if (procedure != 0) {
        name = procedure->name;
        length = procedure->name_length;
    } else if (length == 0u) {
        name = (const unsigned char *)".notdef";
        length = 7u;
    }
    built = fe_type3_build_glyph(state->procedures, state->procedure_count, name, length, child);
    if (built < 0)
        built = fe_type3_build_char(state->procedures, state->procedure_count, code, child);
    if (built < 0 && procedure != 0)
        built = fe_type3_execute(procedure->bytes, procedure->length, child, state->glyph_depth + 1u);
    return built;
}

static int selected_font(const PsExecution *state)
{
    const FontEngineType3View *view = state->font_view;
    return view != 0 && state->state.font_name_length != 0u &&
           state->state.font_name_length == view->name_length &&
           memcmp(state->state.font_name, view->name, view->name_length) == 0;
}

static void glyph_advance(const PsExecution *state, double advance, double advance_y, double *dx,
                          double *dy)
{
    const double *matrix = state->font_view->matrix;
    const double *f = state->state.font_matrix;
    double x = matrix[0] * advance + matrix[2] * advance_y;
    double y = matrix[1] * advance + matrix[3] * advance_y;
    *dx = f[0] * x + f[2] * y;
    *dy = f[1] * x + f[3] * y;
}

static int show_text(PsExecution *state, const PsValue *text, const double *displacements,
                     uint32_t count, int mode, double ax, double ay, int character, double cx, double cy)
{
    const FontEngineType3View *view = state->font_view;
    const unsigned char *text_bytes = fe_type3_string_data(state, text);
    double x, y;
    uint32_t i;
    if (text_bytes == 0 || !fe_type3_readable(state, text))
        return 0;
    if (displacements != 0 && (mode < 0 || mode > 2 || text->length > count / (mode == 2 ? 2u : 1u)))
        return 0;
    if (text->length == 0u)
        return 1;
    if (!selected_font(state)) {
        const FontEngineType3View *resource = fe_type3_find_resource(state);
        if (resource == 0)
            return -1; /* External font: the caller records an unresolved text run. */
        return fe_type3_resource_show(state, resource, text, displacements, count, mode,
                                       ax, ay, character, cx, cy);
    }
    if (state->current_path_count == 0u)
        return 0;
    x = y = 0.0;
    if (state->glyph_depth >= 16u ||
        (state->current_path_count != 0u && !fe_type3_current_point(state, &x, &y)))
        return 0;
    for (i = 0u; i < text->length; ++i) {
        const unsigned char *name = view->encoding[text_bytes[i]];
        const PsProcedure *procedure = 0, *notdef = 0;
        PsExecution *child;
        FontEngineVectorCommand move;
        double advance, advance_y, dx, dy, a, b, c, d, tx, ty;
        const double *f = state->state.font_matrix;
        uint32_t j;
        int built;
        for (j = 0u; j < state->procedure_count; ++j) {
            const PsProcedure *p = &state->procedures[j];
            if (!p->charproc)
                continue;
            if (p->name_length == 7u && memcmp(p->name, ".notdef", 7u) == 0)
                notdef = p;
            if (same_name(p->name, p->name_length, name))
                procedure = p;
        }
        if (procedure == 0)
            procedure = notdef;
        if (state->operations >= 2000000u)
            return 0;
        child = (PsExecution *)calloc(1u, sizeof(*child));
        if (child == 0)
            return 0;
        child->procedures = state->procedures;
        child->procedure_count = state->procedure_count;
        child->font_view = view;
        child->glyph = state->glyph;
        child->glyph_depth = state->glyph_depth + 1u;
        child->operations = state->operations;
        child->state = state->state;
        a = f[0] * view->matrix[0] + f[2] * view->matrix[1];
        b = f[1] * view->matrix[0] + f[3] * view->matrix[1];
        c = f[0] * view->matrix[2] + f[2] * view->matrix[3];
        d = f[1] * view->matrix[2] + f[3] * view->matrix[3];
        child->state.scale_x = state->state.scale_x * a + state->state.skew_x * b;
        child->state.skew_y = state->state.skew_y * a + state->state.scale_y * b;
        child->state.skew_x = state->state.scale_x * c + state->state.skew_x * d;
        child->state.scale_y = state->state.skew_y * c + state->state.scale_y * d;
        tx = f[0] * view->matrix[4] + f[2] * view->matrix[5] + f[4];
        ty = f[1] * view->matrix[4] + f[3] * view->matrix[5] + f[5];
        child->state.offset_x = x + tx;
        child->state.offset_y = y + ty;
        if (!fe_type3_transform_point(&state->state, &child->state.offset_x, &child->state.offset_y)) {
            free(child);
            return 0;
        }
        built = build_shown_glyph(state, procedure, text_bytes[i], child);
        advance = child->width_set ? child->advance : view->default_advance;
        advance_y = child->width_set ? child->advance_y : view->default_advance_y;
        state->operations = child->operations;
        if (built <= 0 || (!child->width_set && !view->has_default_advance)) {
            fe_type3_execution_clear(child);
            free(child);
            return 0;
        }
        fe_type3_execution_clear(child);
        free(child);
        if (displacements != 0) {
            dx = mode == 1 ? 0.0 : displacements[i * (mode == 2 ? 2u : 1u)];
            dy = mode == 0 ? 0.0 : displacements[i * (mode == 2 ? 2u : 1u) + (mode == 2 ? 1u : 0u)];
        } else {
            glyph_advance(state, advance, advance_y, &dx, &dy);
            dx += ax + (text_bytes[i] == character ? cx : 0.0);
            dy += ay + (text_bytes[i] == character ? cy : 0.0);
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

int fe_type3_show_positioned(PsExecution *state, const PsValue *text, const double *displacements,
                              uint32_t count, int mode)
{
    return show_text(state, text, displacements, count, mode, 0.0, 0.0, -1, 0.0, 0.0);
}

int fe_type3_show_spaced(PsExecution *state, const PsValue *text, double ax, double ay, int character,
                          double cx, double cy)
{
    return show_text(state, text, 0, 0u, 0, ax, ay, character, cx, cy);
}

int fe_type3_show(PsExecution *state, const PsValue *text)
{
    return fe_type3_show_positioned(state, text, 0, 0u, 0);
}

int fe_type3_stringwidth(PsExecution *state)
{
    PsValue text, result;
    const unsigned char *text_bytes;
    double x = 0.0, y = 0.0;
    uint32_t i;
    if (state->stack_count == 0u || state->stack_count > 255u || state->glyph_depth >= 16u)
        return 0;
    text = state->stack[--state->stack_count];
    if (!selected_font(state)) {
        const FontEngineType3View *resource = fe_type3_find_resource(state);
        if (resource == 0 || !fe_type3_resource_width(state, resource, &text, &x, &y))
            return 0;
        goto result;
    }
    text_bytes = fe_type3_string_data(state, &text);
    if (text_bytes == 0 || state->stack_count > 254u)
        return 0;
    for (i = 0u; i < text.length; ++i) {
        const unsigned char *name = state->font_view->encoding[text_bytes[i]];
        const PsProcedure *procedure = 0, *notdef = 0;
        PsExecution *child;
        uint32_t j;
        int built;
        double advance, advance_y, dx, dy;
        for (j = 0u; j < state->procedure_count; ++j) {
            const PsProcedure *p = &state->procedures[j];
            if (!p->charproc)
                continue;
            if (p->name_length == 7u && memcmp(p->name, ".notdef", 7u) == 0)
                notdef = p;
            if (same_name(p->name, p->name_length, name))
                procedure = p;
        }
        if (procedure == 0)
            procedure = notdef;
        if (state->operations >= 2000000u)
            return 0;
        child = (PsExecution *)calloc(1u, sizeof(*child));
        if (child == 0)
            return 0;
        child->procedures = state->procedures;
        child->procedure_count = state->procedure_count;
        child->font_view = state->font_view;
        child->glyph = state->glyph;
        child->glyph_depth = state->glyph_depth + 1u;
        child->operations = state->operations;
        child->state.scale_x = child->state.scale_y = child->state.line_width = 1.0;
        child->state.miter_limit = 10.0;
        child->state.font_size = 1.0;
        child->state.font_matrix[0] = child->state.font_matrix[3] = 1000.0;
        child->state.font_matrix[1] = child->state.font_matrix[2] = 0.0;
        child->state.font_matrix[4] = child->state.font_matrix[5] = 0.0;
        /* Discard the temporary glyph's paint operations. */
        {
            Type3Glyph temporary;
            memset(&temporary, 0, sizeof(temporary));
            child->glyph = &temporary;
            built = build_shown_glyph(state, procedure, text_bytes[i], child);
            advance = child->width_set ? child->advance : state->font_view->default_advance;
            advance_y = child->width_set ? child->advance_y : state->font_view->default_advance_y;
            if (!child->width_set && !state->font_view->has_default_advance)
                built = 0;
            for (j = 0u; j < temporary.text_run_count; ++j) {
                free(temporary.text_runs[j].family);
                free(temporary.text_runs[j].text);
            }
            free(temporary.text_runs);
            free(temporary.commands);
        }
        state->operations = child->operations;
        fe_type3_execution_clear(child);
        free(child);
        if (built <= 0)
            return 0;
        glyph_advance(state, advance, advance_y, &dx, &dy);
        x += dx;
        y += dy;
    }
result:
    memset(&result, 0, sizeof(result));
    result.kind = FE_PS_NUMBER;
    result.number = x;
    state->stack[state->stack_count++] = result;
    result.number = y;
    state->stack[state->stack_count++] = result;
    return 1;
}
