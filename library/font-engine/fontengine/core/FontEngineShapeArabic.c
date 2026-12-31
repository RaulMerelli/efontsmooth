#include "fontengine/core/FontEngineShapeArabic.h"
#include "fontengine/core/FontEngineUnicodeJoining.h"
#include <string.h>

FontEngineStatus font_engine_shape_syriac_restore_controls(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text,
    uint32_t text_length, FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity)
{
    uint32_t index, position, controls = 0u, space = 0u;
    double advance;
    FontEngineStatus status;
    for (index = 0u; index < text_length; ++index)
        if (text[index] == 0x200cu || text[index] == 0x200du)
            ++controls;
    if (controls == 0u)
        return FONT_ENGINE_OK;
    if (controls > capacity - *count) {
        *count += controls;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    status = reader->glyph(font->sfnt_view, 0x0020u, &space, &advance);
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND)
        return status;
    position = 0u;
    for (index = 0u; index < text_length; ++index) {
        FontEngineGlyph *glyph;
        if (text[index] != 0x200cu && text[index] != 0x200du)
            continue;
        while (position < *count && glyphs[position].cluster_start < index)
            ++position;
        memmove(glyphs + position + 1u, glyphs + position, (size_t)(*count - position) * sizeof(*glyphs));
        glyph = glyphs + position;
        memset(glyph, 0, sizeof(*glyph));
        glyph->glyph_id = space;
        glyph->face_identity = font->face_identity;
        glyph->cluster_start = index;
        glyph->cluster_length = 1u;
        ++position;
        ++*count;
    }
    return FONT_ENGINE_OK;
}

static int joining_type_connects_next(FontEngineJoiningType type)
{
    return type == FONT_ENGINE_JOINING_L || type == FONT_ENGINE_JOINING_D ||
           type == FONT_ENGINE_JOINING_C;
}

static int joining_type_connects_previous(FontEngineJoiningType type)
{
    return type == FONT_ENGINE_JOINING_R || type == FONT_ENGINE_JOINING_D ||
           type == FONT_ENGINE_JOINING_C;
}

static int find_joining_neighbor(const uint32_t *text, uint32_t text_length, uint32_t position, int step,
                                 FontEngineJoiningType *out_type, uint32_t *out_scalar)
{
    while ((step < 0 && position != 0u) || (step > 0 && position + 1u < text_length)) {
        FontEngineJoiningType type;
        position = step < 0 ? position - 1u : position + 1u;
        if (text[position] == 0x200cu)
            return 0;
        type = font_engine_unicode_joining_type(text[position]);
        if (type == FONT_ENGINE_JOINING_T)
            continue;
        *out_type = type;
        if (out_scalar != 0)
            *out_scalar = text[position];
        return 1;
    }
    return 0;
}

uint32_t font_engine_arabic_form(const uint32_t *text, uint32_t text_length, uint32_t position)
{
    FontEngineJoiningType current, previous, next;
    uint32_t previous_scalar = 0u;
    int joins_previous, joins_next;
    current = font_engine_unicode_joining_type(text[position]);
    if (current == FONT_ENGINE_JOINING_U || current == FONT_ENGINE_JOINING_T)
        return 0u;
    joins_previous = 0;
    joins_next = 0;
    if (text[position] == 0x0710u &&
        find_joining_neighbor(text, text_length, position, -1, &previous, &previous_scalar)) {
        int next_letter = find_joining_neighbor(text, text_length, position, 1, &next, 0) &&
                          next != FONT_ENGINE_JOINING_U;
        if (joining_type_connects_next(previous))
            return next_letter ? 0x6d656432u : 0x66696e61u;
        if (previous == FONT_ENGINE_JOINING_R) {
            if (next_letter)
                return 0x69736f6cu;
            if (previous_scalar == 0x0715u || previous_scalar == 0x0716u ||
                previous_scalar == 0x072au || previous_scalar == 0x072fu)
                return 0x66696e33u;
            return 0x66696e32u;
        }
    }
    if (find_joining_neighbor(text, text_length, position, -1, &previous, 0))
        joins_previous = joining_type_connects_next(previous) && joining_type_connects_previous(current);
    if (find_joining_neighbor(text, text_length, position, 1, &next, 0))
        joins_next = joining_type_connects_next(current) && joining_type_connects_previous(next);
    if (joins_previous && joins_next)
        return 0x6d656469u;
    if (joins_previous)
        return 0x66696e61u;
    if (joins_next)
        return 0x696e6974u;
    return 0x69736f6cu;
}

FontEngineStatus font_engine_shape_arabic_forms(const SfntGsubPlan *plan, const uint32_t *text,
                                                       uint32_t text_length, FontEngineGlyph *glyphs,
                                                       uint32_t *glyph_count, uint32_t glyph_capacity)
{
    uint32_t index, previous_cluster;
    FontEngineStatus status;
    if (plan == 0 || (text_length != 0u && text == 0) || glyph_count == 0 ||
        (*glyph_count != 0u && glyphs == 0) || *glyph_count > glyph_capacity)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (plan->bytes == 0 || (plan->isol_active == 0u && plan->init_active == 0u && plan->medi_active == 0u &&
                             plan->fina_active == 0u && plan->fin2_active == 0u &&
                             plan->fin3_active == 0u && plan->med2_active == 0u))
        return FONT_ENGINE_OK;
    previous_cluster = (uint32_t)-1;
    for (index = 0u; index < *glyph_count; ++index) {
        uint32_t cluster = glyphs[index].cluster_start;
        uint32_t feature;
        if (cluster == previous_cluster)
            continue;
        previous_cluster = cluster;
        feature = font_engine_arabic_form(text, text_length, cluster);
        if (feature == 0u)
            continue;
        if ((feature == 0x69736f6cu && plan->isol_active == 0u) ||
            (feature == 0x696e6974u && plan->init_active == 0u) ||
            (feature == 0x6d656469u && plan->medi_active == 0u) ||
            (feature == 0x66696e61u && plan->fina_active == 0u) ||
            (feature == 0x66696e32u && plan->fin2_active == 0u) ||
            (feature == 0x66696e33u && plan->fin3_active == 0u) ||
            (feature == 0x6d656432u && plan->med2_active == 0u))
            continue;
        status = fe_sfnt_gsub_apply_feature_at(plan, feature, glyphs, glyph_count, glyph_capacity, index);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}
