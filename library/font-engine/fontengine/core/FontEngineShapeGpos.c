#include "fontengine/core/FontEngineShapeGpos.h"
#include "fontengine/core/FontEngineShapeGposMarks.h"
#include "fontengine/reader/SfntGposFlags.h"
#include "fontengine/core/FontEngineUnicodeMark.h"

#include <stdlib.h>
#include <string.h>

static int cursive_crosses_nonjoining_control(const uint32_t *text, uint32_t text_length,
                                              const FontEngineGlyph *first,
                                              const FontEngineGlyph *second);

FontEngineStatus font_engine_shape_gpos_apply_pair_run_adjustments(const SfntGposPlan *plan,
                                                                          FontEngineGlyph *glyphs,
                                                                          uint32_t glyph_count, int vertical,
                                                                          double scale,
                                                                          FontEngineGlyphRun *run)
{
    SfntGposGlyphAdjustment *adjustments;
    uint32_t index;
    FontEngineStatus status;
    if (glyph_count == 0u)
        return FONT_ENGINE_OK;
    if ((size_t)glyph_count > (size_t)-1 / sizeof(*adjustments))
        return FONT_ENGINE_OUT_OF_MEMORY;
    adjustments = (SfntGposGlyphAdjustment *)malloc((size_t)glyph_count * sizeof(*adjustments));
    if (adjustments == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = fe_sfnt_gpos_pair_run_adjustments(plan, glyphs, glyph_count, vertical, adjustments);
    if (status == FONT_ENGINE_OK) {
        for (index = 0u; index < glyph_count; ++index) {
            glyphs[index].offset_x += (double)adjustments[index].x_placement * scale;
            glyphs[index].offset_y += (double)adjustments[index].y_placement * scale;
            glyphs[index].advance_x += (double)adjustments[index].x_advance * scale;
            glyphs[index].advance_y += (double)adjustments[index].y_advance * scale;
            run->advance_x += (double)adjustments[index].x_advance * scale;
            run->advance_y += (double)adjustments[index].y_advance * scale;
        }
    }
    free(adjustments);
    return status;
}

FontEngineStatus font_engine_shape_gpos_apply_context_run_adjustments(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t glyph_count, const uint32_t *text,
    uint32_t text_length, const uint32_t *ligature_component_counts, FontEngineTextDirection direction,
    double scale, FontEngineGlyphRun *run)
{
    SfntGposGlyphAdjustment *adjustments;
    SfntGposDeferredActions deferred_actions;
    uint32_t *mark_parents = 0;
    uint32_t index, pair_skip_index = (uint32_t)-1;
    uint16_t pair_skip_lookup = 0u;
    FontEngineStatus status;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    int right_to_left = direction == FONT_ENGINE_DIRECTION_RTL;
    int bottom_to_top = direction == FONT_ENGINE_DIRECTION_BTT;
    memset(&deferred_actions, 0, sizeof(deferred_actions));
    if (plan == 0 || run == 0 || (glyph_count != 0u && glyphs == 0) || (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_count == 0u)
        return FONT_ENGINE_OK;
    if ((size_t)glyph_count > (size_t)-1 / sizeof(*adjustments))
        return FONT_ENGINE_OUT_OF_MEMORY;
    adjustments = (SfntGposGlyphAdjustment *)malloc((size_t)glyph_count * sizeof(*adjustments));
    if (adjustments == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = fe_sfnt_gpos_context_run_adjustments(plan, glyphs, glyph_count, vertical, adjustments,
                                                   &deferred_actions);
    if (status == FONT_ENGINE_OK) {
        for (index = 0u; index < glyph_count; ++index) {
            glyphs[index].offset_x += (double)adjustments[index].x_placement * scale;
            glyphs[index].offset_y += (double)adjustments[index].y_placement * scale;
            glyphs[index].advance_x += (double)adjustments[index].x_advance * scale;
            glyphs[index].advance_y += (double)adjustments[index].y_advance * scale;
            run->advance_x += (double)adjustments[index].x_advance * scale;
            run->advance_y += (double)adjustments[index].y_advance * scale;
        }
    }
    free(adjustments);
    if (status == FONT_ENGINE_OK) {
        int has_mark_actions = 0;
        for (index = 0u; index < deferred_actions.count; ++index)
            if (deferred_actions.items[index].lookup_type >= 4u &&
                deferred_actions.items[index].lookup_type <= 6u)
                has_mark_actions = 1;
        if (has_mark_actions != 0) {
            status = fe_sfnt_gpos_validate_glyph_classes(plan);
            if (status != FONT_ENGINE_OK) {
                fe_sfnt_gpos_deferred_actions_dispose(&deferred_actions);
                return status;
            }
            mark_parents = font_engine_shape_gpos_mark_parents_create(glyph_count);
            if (mark_parents == 0) {
                fe_sfnt_gpos_deferred_actions_dispose(&deferred_actions);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
        }
        for (index = 0u; index < deferred_actions.count; ++index) {
            const SfntGposDeferredAction *action = &deferred_actions.items[index];
            uint32_t left = action->glyph_index, right;
            uint16_t flags = 0u;
            double anchor_x, anchor_y;
            /* Top-level pairs with a second value record advance past that glyph.
               Nested lookups address a particular glyph without advancing the run. */
            if (action->nesting_depth == 1u && pair_skip_index != (uint32_t)-1) {
                if (action->lookup_index != pair_skip_lookup || left > pair_skip_index)
                    pair_skip_index = (uint32_t)-1;
                else if (action->lookup_type == 2u && left == pair_skip_index) {
                    pair_skip_index = (uint32_t)-1;
                    continue;
                }
            }
            if (action->lookup_type == 1u) {
                SfntGposAdjustment single;
                int ignored;
                if (plan->kerning_range_active &&
                    !fe_sfnt_gpos_kerning_enabled(plan, vertical, glyphs[left].cluster_start))
                    continue;
                memset(&single, 0, sizeof(single));
                status = fe_sfnt_gpos_single_lookup_adjustment(plan, action->lookup_index,
                                                                glyphs[left].glyph_id, &single, &flags);
                if (status == FONT_ENGINE_NOT_FOUND) {
                    status = FONT_ENGINE_OK;
                    continue;
                }
                if (status != FONT_ENGINE_OK)
                    break;
                status = fe_sfnt_gpos_lookup_ignores_glyph(plan, action->lookup_index, glyphs[left].glyph_id,
                                                            &ignored);
                if (status != FONT_ENGINE_OK)
                    break;
                if (ignored)
                    continue;
                glyphs[left].offset_x += (double)single.x_placement[0] * scale;
                glyphs[left].offset_y += (double)single.y_placement[0] * scale;
                glyphs[left].advance_x += (double)single.x_advance[0] * scale;
                glyphs[left].advance_y += (double)single.y_advance[0] * scale;
                run->advance_x += (double)single.x_advance[0] * scale;
                run->advance_y += (double)single.y_advance[0] * scale;
                continue;
            }
            if (action->lookup_type == 2u) {
                SfntGposAdjustment pair;
                uint32_t second_index = left + 1u;
                int ignored, consume_second;
                status = fe_sfnt_gpos_lookup_ignores_glyph(plan, action->lookup_index, glyphs[left].glyph_id,
                                                            &ignored);
                if (status != FONT_ENGINE_OK)
                    break;
                if (ignored)
                    continue;
                while (second_index < glyph_count) {
                    uint32_t cluster = glyphs[second_index].cluster_start;
                    if (cluster < text_length && (text[cluster] == 0x200cu || text[cluster] == 0x200du)) {
                        ++second_index;
                        continue;
                    }
                    status = fe_sfnt_gpos_lookup_ignores_glyph(plan, action->lookup_index,
                                                                glyphs[second_index].glyph_id, &ignored);
                    if (status != FONT_ENGINE_OK)
                        break;
                    if (!ignored)
                        break;
                    ++second_index;
                }
                if (status != FONT_ENGINE_OK)
                    break;
                if (second_index >= glyph_count)
                    continue;
                if (plan->kerning_range_active &&
                    (!fe_sfnt_gpos_kerning_enabled(plan, vertical, glyphs[left].cluster_start) ||
                     !fe_sfnt_gpos_kerning_enabled(plan, vertical, glyphs[second_index].cluster_start)))
                    continue;
                memset(&pair, 0, sizeof(pair));
                status = fe_sfnt_gpos_pair_lookup_adjustment_next(
                    plan, action->lookup_index, glyphs[left].glyph_id, glyphs[second_index].glyph_id,
                    &pair, &consume_second);
                if (status == FONT_ENGINE_NOT_FOUND) {
                    status = FONT_ENGINE_OK;
                    continue;
                }
                if (status != FONT_ENGINE_OK)
                    break;
                if (consume_second && action->nesting_depth == 1u) {
                    pair_skip_index = second_index;
                    pair_skip_lookup = action->lookup_index;
                }
                glyphs[left].offset_x += (double)pair.x_placement[0] * scale;
                glyphs[left].offset_y += (double)pair.y_placement[0] * scale;
                glyphs[left].advance_x += (double)pair.x_advance[0] * scale;
                glyphs[left].advance_y += (double)pair.y_advance[0] * scale;
                glyphs[second_index].offset_x += (double)pair.x_placement[1] * scale;
                glyphs[second_index].offset_y += (double)pair.y_placement[1] * scale;
                glyphs[second_index].advance_x += (double)pair.x_advance[1] * scale;
                glyphs[second_index].advance_y += (double)pair.y_advance[1] * scale;
                run->advance_x += (double)(pair.x_advance[0] + pair.x_advance[1]) * scale;
                run->advance_y += (double)(pair.y_advance[0] + pair.y_advance[1]) * scale;
                continue;
            }
            if (action->lookup_type >= 4u && action->lookup_type <= 6u) {
                uint32_t base_index;
                uint32_t component_index = 0u;
                uint32_t candidate_index;
                uint16_t mark_class;
                uint16_t mark_filtering_set;
                int base_found = 0;
                int found = 0;
                if (left == 0u)
                    continue;
                status = fe_sfnt_gpos_mark_lookup_adjustment(
                    plan, action->lookup_index, action->lookup_type, glyphs[left - 1u].glyph_id,
                    glyphs[left].glyph_id, 0u, &anchor_x, &anchor_y, &flags, &mark_filtering_set, &found);
                if (status != FONT_ENGINE_OK)
                    break;
                status = fe_sfnt_gpos_glyph_class(plan, glyphs[left].glyph_id, &mark_class);
                if (status != FONT_ENGINE_OK)
                    break;
                if (!font_engine_shape_glyph_is_mark(plan, text, text_length, &glyphs[left]) &&
                    mark_class != 3u && !(plan->indic_active && glyphs[left].advance_x == 0.0))
                    continue;
                if ((flags & 0x0008u) == 0u) {
                    if ((flags & 0x0010u) != 0u) {
                        int contains;
                        status = fe_sfnt_gpos_mark_filtering_set_contains(plan, mark_filtering_set,
                                                                           glyphs[left].glyph_id, &contains);
                        if (status != FONT_ENGINE_OK)
                            break;
                        if (contains == 0)
                            continue;
                    } else if ((flags & 0xff00u) != 0u) {
                        uint16_t attachment_class;
                        status = fe_sfnt_gpos_mark_attachment_class(plan, glyphs[left].glyph_id,
                                                                     &attachment_class);
                        if (status != FONT_ENGINE_OK)
                            break;
                        if (attachment_class != (flags >> 8))
                            continue;
                    }
                }
                candidate_index = left;
                while (candidate_index > 0u) {
                    uint16_t candidate_class;
                    int candidate_is_mark, candidate_is_ligature, candidate_is_base, ignored;
                    --candidate_index;
                    status =
                        fe_sfnt_gpos_glyph_class(plan, glyphs[candidate_index].glyph_id, &candidate_class);
                    if (status != FONT_ENGINE_OK)
                        break;
                    candidate_is_mark =
                        candidate_class == 3u ||
                        (!plan->indic_active && font_engine_shape_glyph_is_mark(
                                                    plan, text, text_length, &glyphs[candidate_index]));
                    candidate_is_ligature =
                        candidate_class == 2u || (candidate_class == 0u && !candidate_is_mark &&
                                                  glyphs[candidate_index].cluster_length > 1u);
                    candidate_is_base =
                        candidate_class == 1u ||
                        (candidate_class == 0u && !candidate_is_mark && !candidate_is_ligature);
                    ignored = ((flags & 0x0002u) != 0u && candidate_is_base) ||
                              ((flags & 0x0004u) != 0u && candidate_is_ligature) ||
                              ((flags & 0x0008u) != 0u && candidate_is_mark);
                    if (candidate_is_mark && (flags & 0x0008u) == 0u) {
                        if ((flags & 0x0010u) != 0u) {
                            int contains;
                            status = fe_sfnt_gpos_mark_filtering_set_contains(
                                plan, mark_filtering_set, glyphs[candidate_index].glyph_id, &contains);
                            if (status != FONT_ENGINE_OK)
                                break;
                            if (contains == 0)
                                ignored = 1;
                        } else if ((flags & 0xff00u) != 0u) {
                            uint16_t attachment_class;
                            status = fe_sfnt_gpos_mark_attachment_class(
                                plan, glyphs[candidate_index].glyph_id, &attachment_class);
                            if (status != FONT_ENGINE_OK)
                                break;
                            if (attachment_class != (flags >> 8))
                                ignored = 1;
                        }
                    }
                    if (ignored != 0)
                        continue;
                    if (candidate_is_mark && action->lookup_type != 6u)
                        continue;
                    if ((action->lookup_type == 4u && candidate_is_base) ||
                        (action->lookup_type == 5u && candidate_is_ligature) ||
                        (action->lookup_type == 6u && candidate_is_mark)) {
                        base_index = candidate_index;
                        base_found = 1;
                        break;
                    }
                    break;
                }
                if (status != FONT_ENGINE_OK)
                    break;
                if (base_found == 0)
                    continue;
                if (action->lookup_type == 5u && ligature_component_counts != 0 &&
                    ligature_component_counts[base_index] > 1u)
                    component_index = font_engine_ligature_mark_component(
                        text, text_length, &glyphs[base_index], &glyphs[left],
                        ligature_component_counts[base_index]);
                status = fe_sfnt_gpos_mark_lookup_adjustment(
                    plan, action->lookup_index, action->lookup_type, glyphs[base_index].glyph_id,
                    glyphs[left].glyph_id, component_index, &anchor_x, &anchor_y, &flags, &mark_filtering_set,
                    &found);
                if (status != FONT_ENGINE_OK)
                    break;
                if (found == 0)
                    continue;
                {
                    double advance_x = 0.0, advance_y = 0.0;
                    font_engine_shape_gpos_mark_displacement(glyphs, base_index, left, right_to_left,
                                                                 &advance_x, &advance_y);
                    if (right_to_left) {
                        advance_x = -advance_x;
                        advance_y = -advance_y;
                    }
                    /* Inherit the cross axis now; resolve the advance axis after all lookups. */
                    glyphs[left].offset_x = (double)anchor_x * scale - advance_x;
                    glyphs[left].offset_y = (double)anchor_y * scale - advance_y;
                    if (vertical)
                        glyphs[left].offset_x += glyphs[base_index].offset_x;
                    else
                        glyphs[left].offset_y += glyphs[base_index].offset_y;
                    mark_parents[left] = base_index;
                }
                continue;
            }
            if (action->lookup_type != 3u) {
                status = FONT_ENGINE_UNSUPPORTED;
                break;
            }
            if (left + 1u >= glyph_count)
                continue;
            {
                int ignored;
                status = fe_sfnt_gpos_lookup_ignores_glyph(plan, action->lookup_index, glyphs[left].glyph_id,
                                                            &ignored);
                if (status != FONT_ENGINE_OK)
                    break;
                if (ignored == 0 && (flags & 0x0008u) != 0u &&
                    font_engine_shape_glyph_is_mark(plan, text, text_length, &glyphs[left]))
                    ignored = 1;
                if (ignored != 0)
                    continue;
            }
            status =
                fe_sfnt_gpos_cursive_adjustment(plan, action->lookup_index, glyphs[left].glyph_id,
                                                 glyphs[left + 1u].glyph_id, &anchor_x, &anchor_y, &flags);
            if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND)
                break;
            if (status == FONT_ENGINE_NOT_FOUND && (flags & 0xff1eu) == 0u) {
                status = FONT_ENGINE_OK;
                continue;
            }
            if (vertical == 0 && (((flags & 0x0001u) != 0u) != (right_to_left != 0))) {
                status = FONT_ENGINE_UNSUPPORTED;
                break;
            }
            right = left + 1u;
            while (right < glyph_count) {
                int ignored;
                status = fe_sfnt_gpos_lookup_ignores_glyph(plan, action->lookup_index,
                                                            glyphs[right].glyph_id, &ignored);
                if (status != FONT_ENGINE_OK)
                    break;
                if (ignored == 0 && (flags & 0x0008u) != 0u &&
                    font_engine_shape_glyph_is_mark(plan, text, text_length, &glyphs[right]))
                    ignored = 1;
                if (ignored == 0)
                    break;
                ++right;
            }
            if (status != FONT_ENGINE_OK)
                break;
            if (right >= glyph_count ||
                cursive_crosses_nonjoining_control(text, text_length, &glyphs[left], &glyphs[right]))
                continue;
            status = fe_sfnt_gpos_cursive_adjustment(plan, action->lookup_index, glyphs[left].glyph_id,
                                                      glyphs[right].glyph_id, &anchor_x, &anchor_y, &flags);
            if (status == FONT_ENGINE_NOT_FOUND) {
                status = FONT_ENGINE_OK;
                continue;
            }
            if (status != FONT_ENGINE_OK)
                break;
            if (vertical != 0) {
                double old_advance;
                if (bottom_to_top != 0) {
                    old_advance = glyphs[right].advance_y;
                    glyphs[right].advance_y =
                        -(double)anchor_y * scale + glyphs[right].offset_y - glyphs[left].offset_y;
                    run->advance_y += glyphs[right].advance_y - old_advance;
                } else {
                    old_advance = glyphs[left].advance_y;
                    glyphs[left].advance_y =
                        (double)anchor_y * scale + glyphs[left].offset_y - glyphs[right].offset_y;
                    run->advance_y += glyphs[left].advance_y - old_advance;
                }
                if ((flags & 0x0001u) != 0u)
                    glyphs[left].offset_x = glyphs[right].offset_x - (double)anchor_x * scale;
                else
                    glyphs[right].offset_x = glyphs[left].offset_x + (double)anchor_x * scale;
            } else if (right_to_left != 0) {
                double old_advance = glyphs[right].advance_x;
                glyphs[right].advance_x =
                    -(double)anchor_x * scale + glyphs[right].offset_x - glyphs[left].offset_x;
                run->advance_x += glyphs[right].advance_x - old_advance;
                glyphs[left].offset_y = glyphs[right].offset_y - (double)anchor_y * scale;
            } else {
                double old_advance = glyphs[left].advance_x;
                glyphs[left].advance_x =
                    (double)anchor_x * scale + glyphs[left].offset_x - glyphs[right].offset_x;
                run->advance_x += glyphs[left].advance_x - old_advance;
                glyphs[right].offset_y = glyphs[left].offset_y + (double)anchor_y * scale;
            }
        }
    }
    if (status == FONT_ENGINE_OK)
        font_engine_shape_gpos_mark_parents_resolve(glyphs, glyph_count, mark_parents, vertical);
    free(mark_parents);
    fe_sfnt_gpos_deferred_actions_dispose(&deferred_actions);
    return status;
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

