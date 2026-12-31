#include "fontengine/core/FontEngineBidiResolve.h"
#include "fontengine/core/FontEngineBidiResolveRuns.h"
#include "fontengine/core/FontEngineUnicodeBidi.h"
#include "fontengine/core/FontEngineUnicodeBidiPairs.h"

#include <stdlib.h>
#include <string.h>

typedef union BidiWorkspaceAlignment {
    uint32_t word;
    double real;
    void *pointer;
    FontEngineBidiBracketPair pair;
} BidiWorkspaceAlignment;

static int bidi_is_strong(unsigned char bidi_class)
{
    return bidi_class == FONT_ENGINE_BIDI_L || bidi_class == FONT_ENGINE_BIDI_R ||
           bidi_class == FONT_ENGINE_BIDI_AL;
}

static void bidi_reverse(uint32_t *items, uint32_t first, uint32_t last)
{
    while (first < last) {
        uint32_t value = items[first];
        items[first] = items[last];
        items[last] = value;
        ++first;
        --last;
    }
}

static int bidi_is_embedding_control(unsigned char bidi_class)
{
    return bidi_class == FONT_ENGINE_BIDI_LRE || bidi_class == FONT_ENGINE_BIDI_LRO ||
           bidi_class == FONT_ENGINE_BIDI_RLE || bidi_class == FONT_ENGINE_BIDI_RLO ||
           bidi_class == FONT_ENGINE_BIDI_PDF;
}

static int bidi_isolate_direction(const uint32_t *text, uint32_t length, const uint32_t *matching_pdi,
                                  uint32_t initiator)
{
    uint32_t index = initiator + 1u;
    uint32_t end = matching_pdi[initiator] == 0xffffffffu ? length : matching_pdi[initiator];
    while (index < end) {
        FontEngineBidiClass bidi_class = font_engine_unicode_bidi_class(text[index]);
        if (bidi_class == FONT_ENGINE_BIDI_L)
            return 0;
        if (bidi_class == FONT_ENGINE_BIDI_R || bidi_class == FONT_ENGINE_BIDI_AL)
            return 1;
        if (bidi_class == FONT_ENGINE_BIDI_LRI || bidi_class == FONT_ENGINE_BIDI_RLI ||
            bidi_class == FONT_ENGINE_BIDI_FSI) {
            if (matching_pdi[index] == 0xffffffffu)
                break;
            index = matching_pdi[index] + 1u;
        } else
            ++index;
    }
    return 0;
}

static int bidi_is_paragraph_separator(unsigned char bidi_class)
{
    return bidi_class == FONT_ENGINE_BIDI_B;
}

static int bidi_is_l1_resettable(unsigned char bidi_class)
{
    return bidi_class == FONT_ENGINE_BIDI_WS || bidi_class == FONT_ENGINE_BIDI_LRI ||
           bidi_class == FONT_ENGINE_BIDI_RLI || bidi_class == FONT_ENGINE_BIDI_FSI ||
           bidi_class == FONT_ENGINE_BIDI_PDI;
}

static int bidi_resolve_paragraph(const uint32_t *text, uint32_t length, FontEngineTextDirection direction,
                                  unsigned char *levels, uint32_t *visual_order, uint32_t *visual_count,
                                  unsigned char *paragraph_level)
{
    unsigned char *classes, *active_classes, *active_levels, *original_active_levels;
    unsigned char *sequence_levels, *sequence_incoming, *sequence_classes;
    uint32_t *active_text, *active_indices, *matching_pdi, *isolate_stack;
    uint32_t *active_map, *next_active, *sequence_text, *sequence_active;
    FontEngineBidiBracketPair *bracket_pairs;
    unsigned char base_level;
    unsigned char stack_levels[126], stack_overrides[126], stack_isolates[126];
    uint32_t index, max_level, min_odd, level, active_count, stack_count;
    uint32_t overflow_embedding_count, overflow_isolate_count, valid_isolate_count, isolate_depth;
    unsigned char *workspace, *workspace_cursor;
    size_t byte_size, aligned_byte_size, word_size, pair_size, workspace_size, alignment_size;
    if (length == 0u) {
        if (visual_count != 0)
            *visual_count = 0u;
        return 1;
    }
    if (text == 0 || levels == 0 || visual_order == 0 || visual_count == 0 || paragraph_level == 0 ||
        (direction != FONT_ENGINE_DIRECTION_AUTO && direction != FONT_ENGINE_DIRECTION_LTR &&
         direction != FONT_ENGINE_DIRECTION_RTL) ||
        (size_t)length > ((size_t)-1) / 7u || (size_t)length > ((size_t)-1) / sizeof(*active_text) ||
        (size_t)length > ((size_t)-1) / sizeof(*bracket_pairs))
        return 0;
    byte_size = (size_t)length * 7u;
    word_size = (size_t)length * sizeof(*active_text);
    pair_size = (size_t)length * sizeof(*bracket_pairs);
    alignment_size = sizeof(BidiWorkspaceAlignment);
    if (byte_size > (size_t)-1 - (alignment_size - 1u))
        return 0;
    aligned_byte_size = ((byte_size + alignment_size - 1u) / alignment_size) * alignment_size;
    if (word_size > ((size_t)-1 - aligned_byte_size) / 8u)
        return 0;
    workspace_size = aligned_byte_size + word_size * 8u;
    if (pair_size > (size_t)-1 - workspace_size)
        return 0;
    workspace = (unsigned char *)malloc(workspace_size + pair_size);
    if (workspace == 0)
        return -1;
    workspace_cursor = workspace;
    classes = workspace_cursor;
    workspace_cursor += length;
    active_classes = workspace_cursor;
    workspace_cursor += length;
    active_levels = workspace_cursor;
    workspace_cursor += length;
    /* X10 sos/eos use the X1-X9 levels, before weak and neutral resolution changes them. */
    original_active_levels = workspace_cursor;
    workspace_cursor += length;
    sequence_levels = workspace_cursor;
    workspace_cursor += length;
    sequence_incoming = workspace_cursor;
    workspace_cursor += length;
    sequence_classes = workspace_cursor;
    workspace_cursor = workspace + aligned_byte_size;
    active_text = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    active_indices = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    matching_pdi = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    isolate_stack = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    active_map = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    next_active = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    sequence_text = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    sequence_active = (uint32_t *)workspace_cursor;
    workspace_cursor += word_size;
    bracket_pairs = (FontEngineBidiBracketPair *)workspace_cursor;
    memset(sequence_incoming, 0, (size_t)length);
    isolate_depth = 0u;
    for (index = 0u; index < length; ++index) {
        FontEngineBidiClass bidi_class = font_engine_unicode_bidi_class(text[index]);
        classes[index] = (unsigned char)bidi_class;
        if (bidi_is_paragraph_separator(classes[index])) {
            free(workspace);
            return 0;
        }
        matching_pdi[index] = 0xffffffffu;
        active_map[index] = 0xffffffffu;
        if (bidi_class == FONT_ENGINE_BIDI_LRI || bidi_class == FONT_ENGINE_BIDI_RLI ||
            bidi_class == FONT_ENGINE_BIDI_FSI)
            isolate_stack[isolate_depth++] = index;
        else if (bidi_class == FONT_ENGINE_BIDI_PDI && isolate_depth != 0u) {
            uint32_t initiator = isolate_stack[--isolate_depth];
            matching_pdi[initiator] = index;
        }
    }
    base_level = direction == FONT_ENGINE_DIRECTION_RTL ? 1u : 0u;
    if (direction == FONT_ENGINE_DIRECTION_AUTO) {
        for (index = 0u; index < length; ++index) {
            FontEngineBidiClass bidi_class = font_engine_unicode_bidi_class(text[index]);
            if (bidi_class == FONT_ENGINE_BIDI_LRI || bidi_class == FONT_ENGINE_BIDI_RLI ||
                bidi_class == FONT_ENGINE_BIDI_FSI) {
                if (matching_pdi[index] != 0xffffffffu)
                    index = matching_pdi[index];
                else
                    break;
                continue;
            }
            if (bidi_is_strong(classes[index])) {
                base_level = classes[index] == FONT_ENGINE_BIDI_L ? 0u : 1u;
                break;
            }
        }
    }
    stack_levels[0] = base_level;
    stack_overrides[0] = 0u;
    stack_isolates[0] = 0u;
    stack_count = 1u;
    overflow_embedding_count = 0u;
    overflow_isolate_count = 0u;
    valid_isolate_count = 0u;
    active_count = 0u;
    for (index = 0u; index < length; ++index) {
        unsigned char bidi_class = classes[index];
        unsigned char current_level = stack_levels[stack_count - 1u];
        if (bidi_class == FONT_ENGINE_BIDI_BN) {
            levels[index] = current_level;
            continue;
        }
        if (bidi_class == FONT_ENGINE_BIDI_PDF) {
            levels[index] = current_level;
            if (overflow_isolate_count != 0u) {
                /* PDF cannot terminate an embedding outside an isolate overflow scope. */
            } else if (overflow_embedding_count != 0u)
                --overflow_embedding_count;
            else if (stack_count > 1u && stack_isolates[stack_count - 1u] == 0u)
                --stack_count;
            continue;
        }
        /* X5/X6a apply an active override to isolate controls as well. */
        if (bidi_class == FONT_ENGINE_BIDI_PDI) {
            unsigned char resolved_class;
            if (overflow_isolate_count != 0u)
                --overflow_isolate_count;
            else if (valid_isolate_count != 0u) {
                overflow_embedding_count = 0u;
                while (stack_count > 1u && stack_isolates[stack_count - 1u] == 0u)
                    --stack_count;
                if (stack_count > 1u) {
                    --stack_count;
                    --valid_isolate_count;
                }
            }
            current_level = stack_levels[stack_count - 1u];
            levels[index] = current_level;
            resolved_class = stack_overrides[stack_count - 1u] != 0u
                                 ? (unsigned char)(stack_overrides[stack_count - 1u] - 1u)
                                 : bidi_class;
            active_classes[active_count] = resolved_class;
            active_levels[active_count] = current_level;
            original_active_levels[active_count] = current_level;
            active_text[active_count] = text[index];
            active_indices[active_count] = index;
            active_map[index] = active_count++;
            continue;
        }
        if (bidi_class == FONT_ENGINE_BIDI_LRI || bidi_class == FONT_ENGINE_BIDI_RLI ||
            bidi_class == FONT_ENGINE_BIDI_FSI) {
            unsigned char resolved_class;
            uint32_t next_level;
            int right_to_left = bidi_class == FONT_ENGINE_BIDI_RLI ||
                                (bidi_class == FONT_ENGINE_BIDI_FSI &&
                                 bidi_isolate_direction(text, length, matching_pdi, index));
            levels[index] = current_level;
            resolved_class = stack_overrides[stack_count - 1u] != 0u
                                 ? (unsigned char)(stack_overrides[stack_count - 1u] - 1u)
                                 : bidi_class;
            if (right_to_left != 0)
                next_level = ((uint32_t)current_level + 1u) | 1u;
            else
                next_level = ((uint32_t)current_level + 2u) & ~1u;
            if (next_level <= 125u && overflow_isolate_count == 0u && overflow_embedding_count == 0u &&
                stack_count < 126u) {
                stack_levels[stack_count] = (unsigned char)next_level;
                stack_overrides[stack_count] = 0u;
                stack_isolates[stack_count] = 1u;
                ++stack_count;
                ++valid_isolate_count;
            } else if (overflow_isolate_count != 0xffffffffu)
                ++overflow_isolate_count;
            active_classes[active_count] = resolved_class;
            active_levels[active_count] = current_level;
            original_active_levels[active_count] = current_level;
            active_text[active_count] = text[index];
            active_indices[active_count] = index;
            active_map[index] = active_count++;
            continue;
        }
        if (bidi_is_embedding_control(bidi_class)) {
            uint32_t next_level;
            levels[index] = current_level;
            if (overflow_isolate_count != 0u)
                continue;
            if (bidi_class == FONT_ENGINE_BIDI_LRE || bidi_class == FONT_ENGINE_BIDI_LRO)
                next_level = ((uint32_t)current_level + 2u) & ~1u;
            else
                next_level = ((uint32_t)current_level + 1u) | 1u;
            if (next_level <= 125u && overflow_embedding_count == 0u && stack_count < 126u) {
                stack_levels[stack_count] = (unsigned char)next_level;
                /* Zero means no override; encoded classes are stored as class + 1. */
                stack_overrides[stack_count] =
                    bidi_class == FONT_ENGINE_BIDI_LRO   ? (unsigned char)(FONT_ENGINE_BIDI_L + 1u)
                    : bidi_class == FONT_ENGINE_BIDI_RLO ? (unsigned char)(FONT_ENGINE_BIDI_R + 1u)
                                                             : 0u;
                stack_isolates[stack_count] = 0u;
                ++stack_count;
            } else if (overflow_embedding_count != 0xffffffffu)
                ++overflow_embedding_count;
            continue;
        }
        levels[index] = current_level;
        if (bidi_is_paragraph_separator(bidi_class))
            continue;
        if (stack_overrides[stack_count - 1u] != 0u)
            bidi_class = (unsigned char)(stack_overrides[stack_count - 1u] - 1u);
        active_classes[active_count] = bidi_class;
        active_levels[active_count] = current_level;
        original_active_levels[active_count] = current_level;
        active_text[active_count] = text[index];
        active_indices[active_count] = index;
        active_map[index] = active_count;
        ++active_count;
    }
    *paragraph_level = base_level;
    {
        uint32_t run_start = 0u;
        while (run_start < active_count) {
            uint32_t run_end = run_start + 1u, at;
            while (run_end < active_count && active_levels[run_end] == active_levels[run_start])
                ++run_end;
            for (at = run_start; at < run_end; ++at)
                next_active[at] = at + 1u < run_end ? at + 1u : 0xffffffffu;
            if (run_end > run_start) {
                uint32_t source = active_indices[run_end - 1u];
                unsigned char cls = classes[source];
                if ((cls == FONT_ENGINE_BIDI_LRI || cls == FONT_ENGINE_BIDI_RLI ||
                     cls == FONT_ENGINE_BIDI_FSI) &&
                    matching_pdi[source] != 0xffffffffu && active_map[matching_pdi[source]] != 0xffffffffu) {
                    uint32_t target = active_map[matching_pdi[source]];
                    if (target > 0u && active_levels[target - 1u] != active_levels[target]) {
                        next_active[run_end - 1u] = target;
                        sequence_incoming[target] = 1u;
                    }
                }
            }
            run_start = run_end;
        }
    }
    {
        uint32_t head;
        for (head = 0u; head < active_count; ++head) {
            uint32_t count = 0u, current, at;
            unsigned char sos_level, eos_level, sos, eos;
            if ((head != 0u && active_levels[head] == active_levels[head - 1u]) ||
                sequence_incoming[head] != 0u)
                continue;
            current = head;
            while (current != 0xffffffffu && count < active_count) {
                sequence_active[count] = current;
                sequence_text[count] = active_text[current];
                sequence_levels[count] = active_levels[current];
                sequence_classes[count] = active_classes[current];
                ++count;
                current = next_active[current];
            }
            if (count == 0u)
                continue;
            sos_level = original_active_levels[head];
            if (head != 0u && original_active_levels[head - 1u] > sos_level)
                sos_level = original_active_levels[head - 1u];
            else if (head == 0u && base_level > sos_level)
                sos_level = base_level;
            eos_level = original_active_levels[sequence_active[count - 1u]];
            current = sequence_active[count - 1u] + 1u;
            if (current < active_count && original_active_levels[current] > eos_level)
                eos_level = original_active_levels[current];
            else if (current >= active_count && base_level > eos_level)
                eos_level = base_level;
            if (classes[active_indices[sequence_active[count - 1u]]] == FONT_ENGINE_BIDI_LRI ||
                classes[active_indices[sequence_active[count - 1u]]] == FONT_ENGINE_BIDI_RLI ||
                classes[active_indices[sequence_active[count - 1u]]] == FONT_ENGINE_BIDI_FSI)
                eos_level = base_level;
            sos = (sos_level & 1u) != 0u ? FONT_ENGINE_BIDI_R : FONT_ENGINE_BIDI_L;
            eos = (eos_level & 1u) != 0u ? FONT_ENGINE_BIDI_R : FONT_ENGINE_BIDI_L;
            font_engine_bidi_resolve_level_run(sequence_text, count, sequence_classes, sequence_levels,
                                                   sos, eos, bracket_pairs);
            for (at = 0u; at < count; ++at) {
                current = sequence_active[at];
                active_classes[current] = sequence_classes[at];
                active_levels[current] = sequence_levels[at];
            }
        }
    }
    for (index = 0u; index < active_count; ++index) {
        uint32_t reset = index;
        uint32_t source_index = active_indices[index];
        if (classes[source_index] != FONT_ENGINE_BIDI_S)
            continue;
        active_levels[index] = base_level;
        while (reset != 0u && bidi_is_l1_resettable(classes[active_indices[reset - 1u]])) {
            --reset;
            active_levels[reset] = base_level;
        }
    }
    index = active_count;
    while (index != 0u && bidi_is_l1_resettable(classes[active_indices[index - 1u]])) {
        --index;
        active_levels[index] = base_level;
    }
    max_level = base_level;
    min_odd = (unsigned char)0xffu;
    for (index = 0u; index < active_count; ++index) {
        visual_order[index] = index;
        if (active_levels[index] > max_level)
            max_level = active_levels[index];
        if ((active_levels[index] & 1u) != 0u && active_levels[index] < min_odd)
            min_odd = active_levels[index];
    }
    if (min_odd != 0xffu) {
        level = max_level;
        while (level >= min_odd) {
            index = 0u;
            while (index < active_count) {
                uint32_t end;
                if (active_levels[visual_order[index]] < level) {
                    ++index;
                    continue;
                }
                end = index + 1u;
                while (end < active_count && active_levels[visual_order[end]] >= level)
                    ++end;
                bidi_reverse(visual_order, index, end - 1u);
                index = end;
            }
            if (level == 0u)
                break;
            --level;
        }
    }
    for (index = 0u; index < active_count; ++index) {
        uint32_t source_index = active_indices[index];
        levels[source_index] = active_levels[index];
    }
    for (index = 0u; index < active_count; ++index)
        visual_order[index] = active_indices[visual_order[index]];
    *visual_count = active_count;
    free(workspace);
    return 1;
}

int font_engine_unicode_bidi_resolve(const uint32_t *text, uint32_t length,
                                         FontEngineTextDirection direction, unsigned char *levels,
                                         uint32_t *visual_order, uint32_t *visual_count,
                                         unsigned char *paragraph_level)
{
    uint32_t paragraph_start = 0u, index, visual_total = 0u;
    int first_paragraph = 1;
    if (length == 0u) {
        if (visual_count != 0)
            *visual_count = 0u;
        if (paragraph_level != 0)
            *paragraph_level = direction == FONT_ENGINE_DIRECTION_RTL ? 1u : 0u;
        return 1;
    }
    if (text == 0 || levels == 0 || visual_order == 0 || visual_count == 0 || paragraph_level == 0 ||
        (direction != FONT_ENGINE_DIRECTION_AUTO && direction != FONT_ENGINE_DIRECTION_LTR &&
         direction != FONT_ENGINE_DIRECTION_RTL))
        return 0;
    for (index = 0u; index <= length; ++index) {
        int is_paragraph_end =
            index == length || font_engine_unicode_bidi_class(text[index]) == FONT_ENGINE_BIDI_B;
        if (is_paragraph_end != 0) {
            uint32_t paragraph_length = index - paragraph_start, paragraph_visual_count = 0u, at;
            unsigned char paragraph_base = direction == FONT_ENGINE_DIRECTION_RTL ? 1u : 0u;
            if (paragraph_length != 0u) {
                int status = bidi_resolve_paragraph(text + paragraph_start, paragraph_length, direction,
                                                    levels + paragraph_start, visual_order + visual_total,
                                                    &paragraph_visual_count, &paragraph_base);
                if (status <= 0)
                    return status;
                for (at = 0u; at < paragraph_visual_count; ++at)
                    visual_order[visual_total + at] += paragraph_start;
            }
            if (first_paragraph != 0) {
                *paragraph_level = paragraph_base;
                first_paragraph = 0;
            }
            visual_total += paragraph_visual_count;
            if (index < length)
                levels[index] = paragraph_base;
            paragraph_start = index + 1u;
        }
    }
    *visual_count = visual_total;
    return 1;
}
