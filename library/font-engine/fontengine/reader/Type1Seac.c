#include "fontengine/reader/Type1FontInternal.h"

#include <math.h>
#include <string.h>

#define TYPE1_SEAC_COORD_LIMIT 10000000.0

typedef struct Type1StandardName {
    uint32_t code;
    const char *name;
} Type1StandardName;

static const Type1StandardName standard_names[] = {
    {32u, "space"},
    {33u, "exclam"},
    {34u, "quotedbl"},
    {35u, "numbersign"},
    {36u, "dollar"},
    {37u, "percent"},
    {38u, "ampersand"},
    {39u, "quoteright"},
    {40u, "parenleft"},
    {41u, "parenright"},
    {42u, "asterisk"},
    {43u, "plus"},
    {44u, "comma"},
    {45u, "hyphen"},
    {46u, "period"},
    {47u, "slash"},
    {48u, "zero"},
    {49u, "one"},
    {50u, "two"},
    {51u, "three"},
    {52u, "four"},
    {53u, "five"},
    {54u, "six"},
    {55u, "seven"},
    {56u, "eight"},
    {57u, "nine"},
    {58u, "colon"},
    {59u, "semicolon"},
    {60u, "less"},
    {61u, "equal"},
    {62u, "greater"},
    {63u, "question"},
    {64u, "at"},
    {65u, "A"},
    {66u, "B"},
    {67u, "C"},
    {68u, "D"},
    {69u, "E"},
    {70u, "F"},
    {71u, "G"},
    {72u, "H"},
    {73u, "I"},
    {74u, "J"},
    {75u, "K"},
    {76u, "L"},
    {77u, "M"},
    {78u, "N"},
    {79u, "O"},
    {80u, "P"},
    {81u, "Q"},
    {82u, "R"},
    {83u, "S"},
    {84u, "T"},
    {85u, "U"},
    {86u, "V"},
    {87u, "W"},
    {88u, "X"},
    {89u, "Y"},
    {90u, "Z"},
    {91u, "bracketleft"},
    {92u, "backslash"},
    {93u, "bracketright"},
    {94u, "asciicircum"},
    {95u, "underscore"},
    {96u, "quoteleft"},
    {97u, "a"},
    {98u, "b"},
    {99u, "c"},
    {100u, "d"},
    {101u, "e"},
    {102u, "f"},
    {103u, "g"},
    {104u, "h"},
    {105u, "i"},
    {106u, "j"},
    {107u, "k"},
    {108u, "l"},
    {109u, "m"},
    {110u, "n"},
    {111u, "o"},
    {112u, "p"},
    {113u, "q"},
    {114u, "r"},
    {115u, "s"},
    {116u, "t"},
    {117u, "u"},
    {118u, "v"},
    {119u, "w"},
    {120u, "x"},
    {121u, "y"},
    {122u, "z"},
    {123u, "braceleft"},
    {124u, "bar"},
    {125u, "braceright"},
    {126u, "asciitilde"},
    {161u, "exclamdown"},
    {162u, "cent"},
    {163u, "sterling"},
    {164u, "fraction"},
    {165u, "yen"},
    {166u, "florin"},
    {167u, "section"},
    {168u, "currency"},
    {169u, "quotesingle"},
    {170u, "quotedblleft"},
    {171u, "guillemotleft"},
    {172u, "guilsinglleft"},
    {173u, "guilsinglright"},
    {174u, "fi"},
    {175u, "fl"},
    {177u, "endash"},
    {178u, "dagger"},
    {179u, "daggerdbl"},
    {180u, "periodcentered"},
    {182u, "paragraph"},
    {183u, "bullet"},
    {184u, "quotesinglbase"},
    {185u, "quotedblbase"},
    {186u, "quotedblright"},
    {187u, "guillemotright"},
    {188u, "ellipsis"},
    {189u, "perthousand"},
    {191u, "questiondown"},
    {193u, "grave"},
    {194u, "acute"},
    {195u, "circumflex"},
    {196u, "tilde"},
    {197u, "macron"},
    {198u, "breve"},
    {199u, "dotaccent"},
    {200u, "dieresis"},
    {202u, "ring"},
    {203u, "cedilla"},
    {205u, "hungarumlaut"},
    {206u, "ogonek"},
    {207u, "caron"},
    {208u, "emdash"},
    {225u, "AE"},
    {227u, "ordfeminine"},
    {232u, "Lslash"},
    {233u, "Oslash"},
    {234u, "OE"},
    {235u, "ordmasculine"},
    {241u, "ae"},
    {245u, "dotlessi"},
    {248u, "lslash"},
    {249u, "oslash"},
    {250u, "oe"},
    {251u, "germandbls"},
};

static const char *standard_name(uint32_t code)
{
    uint32_t index;
    for (index = 0u; index < (uint32_t)(sizeof(standard_names) / sizeof(standard_names[0])); ++index)
        if (standard_names[index].code == code)
            return standard_names[index].name;
    return 0;
}

static Type1Glyph *find_glyph(FontEngineType1View *view, const char *name)
{
    uint32_t index;
    size_t length = strlen(name);
    for (index = 0u; index < view->glyph_count; ++index)
        if (view->glyphs[index].name_length == (uint32_t)length &&
            memcmp(view->glyphs[index].name, name, length) == 0)
            return &view->glyphs[index];
    return 0;
}

static int append_translated(Type1Glyph *target, const Type1Glyph *source,
                             double dx, double dy)
{
    uint32_t index;
    uint32_t start = target->command_count;
    if (!fe_type1_copy_counters(target, source, dx, dy) ||
        !fe_type1_copy_flex(target, source, start, dx, dy))
        return 0;
    if (!source->hints_supported || !fe_type1_hint_event(target, start, 1, 0, 0.0, 0.0))
        target->hints_supported = 0u;
    for (index = 0u; index < source->hint_count; ++index) {
        const Type1HintEvent *event = &source->hint_events[index];
        if (!fe_type1_hint_event(target, start + event->command_index, event->reset, event->stem.vertical,
                                  event->stem.low + (event->stem.vertical ? dx : dy),
                                  event->stem.high - event->stem.low))
            return 0;
        if (target->hints_supported && event->stem.edge)
            target->hint_events[target->hint_count - 1u].stem.edge = event->stem.edge;
    }
    for (index = 0u; index < source->command_count; ++index) {
        const FontEngineOutlineCommand *command = &source->commands[index];
        double x1 = command->x1 + dx;
        double y1 = command->y1 + dy;
        double x2 = command->x2 + dx;
        double y2 = command->y2 + dy;
        double x3 = command->x3 + dx;
        double y3 = command->y3 + dy;
        if (x1 != x1 || y1 != y1 || x2 != x2 || y2 != y2 || x3 != x3 || y3 != y3 ||
            fabs(x1) > TYPE1_SEAC_COORD_LIMIT || fabs(y1) > TYPE1_SEAC_COORD_LIMIT ||
            fabs(x2) > TYPE1_SEAC_COORD_LIMIT || fabs(y2) > TYPE1_SEAC_COORD_LIMIT ||
            fabs(x3) > TYPE1_SEAC_COORD_LIMIT || fabs(y3) > TYPE1_SEAC_COORD_LIMIT ||
            !fe_type1_append_command(target, command->opcode, x1, y1, x2, y2, x3, y3))
            return 0;
    }
    return 1;
}

static int resolve_glyph(FontEngineType1View *view, Type1Glyph *glyph, uint32_t depth)
{
    const char *base_name;
    const char *accent_name;
    Type1Glyph *base;
    Type1Glyph *accent;
    double dx;
    if (glyph->seac_resolved)
        return 1;
    if (!glyph->seac_pending) {
        glyph->seac_resolved = 1u;
        return 1;
    }
    if (depth >= 16u || glyph->seac_resolving)
        return 0;
    base_name = standard_name(glyph->seac_base_code);
    accent_name = standard_name(glyph->seac_accent_code);
    if (base_name == 0 || accent_name == 0)
        return 0;
    base = find_glyph(view, base_name);
    accent = find_glyph(view, accent_name);
    if (base == 0 || accent == 0)
        return 0;
    glyph->seac_resolving = 1u;
    if (!resolve_glyph(view, base, depth + 1u) || !resolve_glyph(view, accent, depth + 1u)) {
        glyph->seac_resolving = 0u;
        return 0;
    }
    dx = glyph->seac_adx + base->sidebearing_x - glyph->seac_asb;
    if (!append_translated(glyph, base, 0.0, 0.0) ||
        !append_translated(glyph, accent, dx, glyph->seac_ady)) {
        glyph->seac_resolving = 0u;
        return 0;
    }
    glyph->advance = base->advance;
    glyph->seac_resolving = 0u;
    glyph->seac_resolved = 1u;
    return 1;
}

int fe_type1_resolve_seac(FontEngineType1View *view)
{
    uint32_t index;
    if (view == 0)
        return 0;
    for (index = 0u; index < view->glyph_count; ++index)
        if (!resolve_glyph(view, &view->glyphs[index], 0u))
            return 0;
    return 1;
}
