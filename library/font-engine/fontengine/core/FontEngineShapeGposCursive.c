#include "fontengine/core/FontEngineShapeGpos.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include "fontengine/reader/SfntGposFlags.h"

static FontEngineStatus cursive_glyph_is_ignored(const SfntGposPlan *plan, uint16_t lookup_index,
                                                    uint16_t lookup_flags, const uint32_t *text,
                                                    uint32_t text_length, const FontEngineGlyph *glyph,
                                                    int *out_ignored)
{
    FontEngineStatus status =
        fe_sfnt_gpos_lookup_ignores_glyph(plan, lookup_index, glyph->glyph_id, out_ignored);
    if (status != FONT_ENGINE_OK)
        return status;
    if (*out_ignored == 0 && (lookup_flags & 0x0008u) != 0u && glyph->cluster_start < text_length) {
        uint16_t glyph_class = 0u;
        status = fe_sfnt_gpos_glyph_class(plan, glyph->glyph_id, &glyph_class);
        if (status != FONT_ENGINE_OK)
            return status;
        /* A subscript ligature may inherit a virama's source cluster.
           Classify the substituted glyph before falling back to Unicode. */
        if (glyph_class == 3u ||
            (glyph_class == 0u && font_engine_unicode_mark_class(text[glyph->cluster_start]) != 0))
            *out_ignored = 1;
    }
    return FONT_ENGINE_OK;
}

static int cursive_crosses_nonjoining_control(const uint32_t *text, uint32_t text_length,
                                              const FontEngineGlyph *first,
                                              const FontEngineGlyph *second)
{
    uint32_t position = first->cluster_start + first->cluster_length;
    if (position > text_length)
        return 1;
    while (position < second->cluster_start && position < text_length) {
        if (text[position] == 0x200cu)
            return 1;
        ++position;
    }
    return 0;
}

FontEngineStatus font_engine_shape_gpos_apply_cursive_run_adjustments(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t glyph_count, const uint32_t *text,
    uint32_t text_length, FontEngineTextDirection direction, double scale, FontEngineGlyphRun *run)
{
    uint32_t lookup_position;
    int right_to_left = direction == FONT_ENGINE_DIRECTION_RTL;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    int bottom_to_top = direction == FONT_ENGINE_DIRECTION_BTT;
    if (plan == 0 || run == 0 || (glyph_count != 0u && glyphs == 0) || (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (plan->cursive_active == 0u || glyph_count < 2u)
        return FONT_ENGINE_OK;
    for (lookup_position = 0u; lookup_position < plan->cursive_lookup_count; ++lookup_position) {
        uint16_t lookup_index = plan->cursive_lookup_indices[lookup_position];
        uint16_t flags = 0u;
        double ignored_x, ignored_y;
        FontEngineStatus status;
        uint32_t left;
        status = fe_sfnt_gpos_cursive_adjustment(plan, lookup_index, glyphs[0].glyph_id, glyphs[1].glyph_id,
                                                  &ignored_x, &ignored_y, &flags);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND)
            return status;
        if (vertical == 0 && (((flags & 0x0001u) != 0u) != (right_to_left != 0)))
            return FONT_ENGINE_UNSUPPORTED;
        if (vertical != 0) {
            int reverse = (flags & 0x0001u) != 0u;
            left = reverse ? glyph_count - 2u : 0u;
            for (;;) {
                uint32_t right = left + 1u;
                int ignored;
                status = cursive_glyph_is_ignored(plan, lookup_index, flags, text, text_length, &glyphs[left],
                                                  &ignored);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (ignored != 0) {
                    if (reverse == 0 || left == 0u)
                        break;
                    --left;
                    continue;
                }
                while (right < glyph_count) {
                    status = cursive_glyph_is_ignored(plan, lookup_index, flags, text, text_length,
                                                      &glyphs[right], &ignored);
                    if (status != FONT_ENGINE_OK)
                        return status;
                    if (ignored == 0)
                        break;
                    ++right;
                }
                if (right < glyph_count &&
                    fe_sfnt_gpos_default_feature_enabled(plan, 0x63757273u, glyphs[left].cluster_start) &&
                    !cursive_crosses_nonjoining_control(text, text_length, &glyphs[left], &glyphs[right])) {
                    status = fe_sfnt_gpos_cursive_adjustment(plan, lookup_index, glyphs[left].glyph_id,
                                                              glyphs[right].glyph_id, &ignored_x, &ignored_y,
                                                              &flags);
                    if (status == FONT_ENGINE_OK) {
                        double old_advance;
                        double cross_adjustment = (double)ignored_x * scale;
                        if (bottom_to_top != 0) {
                            old_advance = glyphs[right].advance_y;
                            glyphs[right].advance_y =
                                -(double)ignored_y * scale + glyphs[right].offset_y - glyphs[left].offset_y;
                            run->advance_y += glyphs[right].advance_y - old_advance;
                        } else {
                            old_advance = glyphs[left].advance_y;
                            glyphs[left].advance_y =
                                (double)ignored_y * scale + glyphs[left].offset_y - glyphs[right].offset_y;
                            run->advance_y += glyphs[left].advance_y - old_advance;
                        }
                        if ((flags & 0x0001u) != 0u)
                            glyphs[left].offset_x = glyphs[right].offset_x - cross_adjustment;
                        else
                            glyphs[right].offset_x = glyphs[left].offset_x + cross_adjustment;
                    } else if (status != FONT_ENGINE_NOT_FOUND) {
                        return status;
                    }
                }
                if (reverse != 0) {
                    if (left == 0u)
                        break;
                    --left;
                } else {
                    left = right;
                    if (left + 1u >= glyph_count)
                        break;
                }
            }
            continue;
        }
        if (right_to_left != 0) {
            left = glyph_count - 2u;
            for (;;) {
                uint32_t right;
                int ignored;
                status = cursive_glyph_is_ignored(plan, lookup_index, flags, text, text_length, &glyphs[left],
                                                  &ignored);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (ignored != 0) {
                    if (left == 0u)
                        break;
                    --left;
                    continue;
                }
                right = left + 1u;
                while (right < glyph_count) {
                    status = cursive_glyph_is_ignored(plan, lookup_index, flags, text, text_length,
                                                      &glyphs[right], &ignored);
                    if (status != FONT_ENGINE_OK)
                        return status;
                    if (ignored == 0)
                        break;
                    ++right;
                }
                if (right < glyph_count &&
                    fe_sfnt_gpos_default_feature_enabled(plan, 0x63757273u, glyphs[left].cluster_start) &&
                    !cursive_crosses_nonjoining_control(text, text_length, &glyphs[left], &glyphs[right])) {
                    status = fe_sfnt_gpos_cursive_adjustment(plan, lookup_index, glyphs[left].glyph_id,
                                                              glyphs[right].glyph_id, &ignored_x, &ignored_y,
                                                              &flags);
                    if (status == FONT_ENGINE_OK) {
                        double old_advance = glyphs[right].advance_x;
                        glyphs[right].advance_x =
                            -(double)ignored_x * scale + glyphs[right].offset_x - glyphs[left].offset_x;
                        run->advance_x += glyphs[right].advance_x - old_advance;
                        glyphs[left].offset_y = glyphs[right].offset_y - (double)ignored_y * scale;
                    } else if (status != FONT_ENGINE_NOT_FOUND) {
                        return status;
                    }
                }
                if (left == 0u)
                    break;
                --left;
            }
        } else {
            left = 0u;
            while (left + 1u < glyph_count) {
                uint32_t right = left + 1u;
                int ignored;
                while (left < glyph_count) {
                    status = cursive_glyph_is_ignored(plan, lookup_index, flags, text, text_length,
                                                      &glyphs[left], &ignored);
                    if (status != FONT_ENGINE_OK)
                        return status;
                    if (ignored == 0)
                        break;
                    ++left;
                }
                if (left + 1u >= glyph_count)
                    break;
                right = left + 1u;
                while (right < glyph_count) {
                    status = cursive_glyph_is_ignored(plan, lookup_index, flags, text, text_length,
                                                      &glyphs[right], &ignored);
                    if (status != FONT_ENGINE_OK)
                        return status;
                    if (ignored == 0)
                        break;
                    ++right;
                }
                if (right >= glyph_count)
                    break;
                if (!fe_sfnt_gpos_default_feature_enabled(plan, 0x63757273u, glyphs[left].cluster_start) ||
                    cursive_crosses_nonjoining_control(text, text_length, &glyphs[left], &glyphs[right])) {
                    left = right;
                    continue;
                }
                status =
                    fe_sfnt_gpos_cursive_adjustment(plan, lookup_index, glyphs[left].glyph_id,
                                                     glyphs[right].glyph_id, &ignored_x, &ignored_y, &flags);
                if (status == FONT_ENGINE_OK) {
                    double old_advance = glyphs[left].advance_x;
                    glyphs[left].advance_x =
                        (double)ignored_x * scale + glyphs[left].offset_x - glyphs[right].offset_x;
                    run->advance_x += glyphs[left].advance_x - old_advance;
                    glyphs[right].offset_y = glyphs[left].offset_y + (double)ignored_y * scale;
                } else if (status != FONT_ENGINE_NOT_FOUND) {
                    return status;
                }
                left = right;
            }
        }
    }
    return FONT_ENGINE_OK;
}
