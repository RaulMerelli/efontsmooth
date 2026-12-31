#include "fontengine/reader/CffOutlineInternal.h"

#include <math.h>
#include <string.h>

#define CFF_STACK 513u
#define CFF_DEPTH 10u
#define CFF_COMMANDS 131072u
#define CFF_COORD_LIMIT 10000000.0

static void transform_point(const CffMatrix *matrix, double *x, double *y, int translate)
{
    double old_x = *x, old_y = *y;
    const double *m = matrix->v;
    *x = m[0] * old_x + m[2] * old_y + (translate ? m[4] : 0.0);
    *y = m[1] * old_x + m[3] * old_y + (translate ? m[5] : 0.0);
}

static int append(CffVm *vm, FontEngineOutlineOpcode opcode, double x1, double y1, double x2, double y2,
                  double x3, double y3)
{
    FontEngineOutlineCommand *command;
    if (vm->transform && opcode != FONT_ENGINE_OUTLINE_CLOSE) {
        transform_point(&vm->matrix, &x1, &y1, 1);
        if (opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            transform_point(&vm->matrix, &x2, &y2, 1);
            transform_point(&vm->matrix, &x3, &y3, 1);
        }
    }
    if (vm->hints != 0 && opcode != FONT_ENGINE_OUTLINE_CLOSE) {
        x1 = fe_cff_hint_coordinate(vm, x1, 1);
        y1 = fe_cff_hint_coordinate(vm, y1, 0);
        if (opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            x2 = fe_cff_hint_coordinate(vm, x2, 1);
            y2 = fe_cff_hint_coordinate(vm, y2, 0);
            x3 = fe_cff_hint_coordinate(vm, x3, 1);
            y3 = fe_cff_hint_coordinate(vm, y3, 0);
        }
    }
    if (x1 != x1 || y1 != y1 || x2 != x2 || y2 != y2 || x3 != x3 || y3 != y3)
        return 0;
    if (vm->count >= CFF_COMMANDS || fabs(x1) > CFF_COORD_LIMIT || fabs(y1) > CFF_COORD_LIMIT ||
        fabs(x2) > CFF_COORD_LIMIT || fabs(y2) > CFF_COORD_LIMIT || fabs(x3) > CFF_COORD_LIMIT ||
        fabs(y3) > CFF_COORD_LIMIT)
        return 0;
    if (vm->commands != 0 && vm->count < vm->capacity) {
        command = &vm->commands[vm->count];
        memset(command, 0, sizeof(*command));
        command->opcode = opcode;
        command->x1 = x1;
        command->y1 = y1;
        command->x2 = x2;
        command->y2 = y2;
        command->x3 = x3;
        command->y3 = y3;
    }
    ++vm->count;
    return 1;
}

static int move(CffVm *vm, double dx, double dy)
{
    if (vm->contour_open && !append(vm, FONT_ENGINE_OUTLINE_CLOSE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0))
        return 0;
    vm->x += dx;
    vm->y += dy;
    vm->contour_open = 1;
    return append(vm, FONT_ENGINE_OUTLINE_MOVE, vm->x, vm->y, 0.0, 0.0, 0.0, 0.0);
}

static int line(CffVm *vm, double dx, double dy)
{
    if (!vm->contour_open)
        return 0;
    vm->x += dx;
    vm->y += dy;
    vm->contour_open = 1;
    return append(vm, FONT_ENGINE_OUTLINE_LINE, vm->x, vm->y, 0.0, 0.0, 0.0, 0.0);
}

static int curve(CffVm *vm, double dx1, double dy1, double dx2, double dy2, double dx3, double dy3)
{
    double x1 = vm->x + dx1;
    double y1 = vm->y + dy1;
    double x2 = x1 + dx2;
    double y2 = y1 + dy2;
    if (!vm->contour_open)
        return 0;
    vm->x = x2 + dx3;
    vm->y = y2 + dy3;
    vm->contour_open = 1;
    return append(vm, FONT_ENGINE_OUTLINE_CUBIC, x1, y1, x2, y2, vm->x, vm->y);
}

static int subr_bias(uint32_t count)
{
    if (count < 1240u)
        return 107;
    if (count < 33900u)
        return 1131;
    return 32768;
}

static int execute(CffVm *vm, const CffIndex *local, const CffIndex *global, const unsigned char *bytes,
                   uint32_t length, uint32_t depth, int subroutine);

static int call_subr(CffVm *vm, const CffIndex *subrs, const CffIndex *local, const CffIndex *global,
                     uint32_t depth)
{
    double operand;
    int64_t index;
    const unsigned char *bytes;
    uint32_t length;
    if (vm->stack_count == 0u || depth >= CFF_DEPTH)
        return 0;
    operand = vm->stack[--vm->stack_count];
    if (operand != (double)(int64_t)operand)
        return 0;
    index = (int64_t)operand + subr_bias(subrs->count);
    if (index < 0 || (uint64_t)index >= subrs->count ||
        !fe_cff_index_item(subrs, (uint32_t)index, &bytes, &length))
        return 0;
    return execute(vm, local, global, bytes, length, depth + 1u, 1);
}

static int execute(CffVm *vm, const CffIndex *local, const CffIndex *global, const unsigned char *bytes,
                   uint32_t length, uint32_t depth, int subroutine)
{
    uint32_t pos = 0u;
    if (depth > CFF_DEPTH)
        return 0;
    while (pos < length) {
        unsigned char op = bytes[pos];
        if (op >= 32u || op == 28u || op == 255u) {
            double value;
            if (vm->stack_limit == 0u || vm->stack_limit > CFF_STACK || vm->stack_count >= vm->stack_limit ||
                !fe_cff_charstring_number(bytes, length, &pos, &value))
                return 0;
            vm->stack[vm->stack_count++] = value;
            continue;
        }
        ++pos;
        if (vm->cff2 && op == 15u) {
            double selected;
            if (vm->variation_index_seen || vm->blend_seen || vm->variation_store == 0 ||
                vm->variation_store->data_count == 0u || vm->stack_count != 1u)
                return 0;
            selected = vm->stack[0];
            if (selected < 0.0 || selected >= (double)vm->variation_store->data_count ||
                selected != (double)(uint32_t)selected)
                return 0;
            vm->variation_index = (uint32_t)selected;
            vm->variation_index_seen = 1;
            vm->stack_count = 0u;
        } else if (vm->cff2 && op == 16u) {
            if (!fe_cff2_blend(vm->variation_store, vm->variation_index, vm->stack, &vm->stack_count))
                return 0;
            vm->blend_seen = 1;
        } else if (op == 1u || op == 3u || op == 18u || op == 23u) {
            if (vm->count != 0u || vm->contour_open)
                return 0;
            if ((vm->stack_count & 1u) != 0u && !vm->cff2 && !vm->width_seen) {
                --vm->stack_count;
                memmove(vm->stack, vm->stack + 1u, vm->stack_count * sizeof(double));
            }
            vm->width_seen = 1;
            if ((vm->stack_count & 1u) != 0u)
                return 0;
            if (!fe_cff_record_stems(vm, op == 3u || op == 23u))
                return 0;
        } else if (op == 19u || op == 20u) {
            if ((vm->stack_count & 1u) != 0u && !vm->cff2 && !vm->width_seen) {
                --vm->stack_count;
                memmove(vm->stack, vm->stack + 1u, vm->stack_count * sizeof(double));
            }
            vm->width_seen = 1;
            if ((vm->stack_count & 1u) != 0u || !fe_cff_consume_mask(vm, bytes, length, &pos, op))
                return 0;
        } else if (op == 4u || op == 22u || op == 21u) {
            uint32_t need = op == 21u ? 2u : 1u;
            if (vm->stack_count == need + 1u && !vm->cff2 && !vm->width_seen)
                memmove(vm->stack, vm->stack + 1u, need * sizeof(double)), --vm->stack_count;
            vm->width_seen = 1;
            if (vm->stack_count != need)
                return 0;
            if (op == 4u) {
                if (!move(vm, 0.0, vm->stack[0]))
                    return 0;
            } else if (op == 22u) {
                if (!move(vm, vm->stack[0], 0.0))
                    return 0;
            } else if (!move(vm, vm->stack[0], vm->stack[1]))
                return 0;
            vm->stack_count = 0u;
        } else if (op == 5u) {
            uint32_t i;
            if (vm->stack_count == 0u || (vm->stack_count & 1u) != 0u)
                return 0;
            for (i = 0u; i < vm->stack_count; i += 2u)
                if (!line(vm, vm->stack[i], vm->stack[i + 1u]))
                    return 0;
            vm->stack_count = 0u;
        } else if (op == 6u || op == 7u) {
            uint32_t i;
            int horizontal = op == 6u;
            if (vm->stack_count == 0u)
                return 0;
            for (i = 0u; i < vm->stack_count; ++i) {
                if (!line(vm, horizontal ? vm->stack[i] : 0.0, horizontal ? 0.0 : vm->stack[i]))
                    return 0;
                horizontal = !horizontal;
            }
            vm->stack_count = 0u;
        } else if (op == 8u) {
            uint32_t i;
            if (vm->stack_count == 0u || vm->stack_count % 6u != 0u)
                return 0;
            for (i = 0u; i < vm->stack_count; i += 6u)
                if (!curve(vm, vm->stack[i], vm->stack[i + 1u], vm->stack[i + 2u], vm->stack[i + 3u],
                           vm->stack[i + 4u], vm->stack[i + 5u]))
                    return 0;
            vm->stack_count = 0u;
        } else if (op == 10u || op == 29u) {
            if (!call_subr(vm, op == 10u ? local : global, local, global, depth))
                return 0;
            if (vm->ended)
                return pos == length;
        } else if (op == 11u) {
            if (fe_cff2_ignore_unknown_operator(vm))
                continue;
            return subroutine && pos == length;
        } else if (op == 14u) {
            uint32_t first = 0u;
            if (fe_cff2_ignore_unknown_operator(vm))
                continue;
            if (vm->stack_count == 4u || (vm->stack_count == 5u && !vm->width_seen)) {
                double base_code;
                double accent_code;
                if (vm->count != 0u || vm->contour_open)
                    return 0;
                first = vm->stack_count - 4u;
                base_code = vm->stack[first + 2u];
                accent_code = vm->stack[first + 3u];
                if (base_code < 0.0 || base_code > 255.0 || base_code != (double)(uint32_t)base_code ||
                    accent_code < 0.0 || accent_code > 255.0 || accent_code != (double)(uint32_t)accent_code)
                    return 0;
                vm->has_seac = 1;
                vm->seac_adx = vm->stack[first];
                vm->seac_ady = vm->stack[first + 1u];
                vm->seac_base_code = (uint32_t)base_code;
                vm->seac_accent_code = (uint32_t)accent_code;
            } else if (vm->stack_count != 0u && (vm->stack_count != 1u || vm->width_seen))
                return 0;
            vm->stack_count = 0u;
            if (vm->contour_open && !append(vm, FONT_ENGINE_OUTLINE_CLOSE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0))
                return 0;
            vm->contour_open = 0;
            vm->ended = 1;
            return pos == length;
        } else if (op == 24u) {
            uint32_t i;
            if (vm->stack_count < 8u || (vm->stack_count - 2u) % 6u != 0u)
                return 0;
            for (i = 0u; i + 2u < vm->stack_count; i += 6u)
                if (!curve(vm, vm->stack[i], vm->stack[i + 1u], vm->stack[i + 2u], vm->stack[i + 3u],
                           vm->stack[i + 4u], vm->stack[i + 5u]))
                    return 0;
            if (!line(vm, vm->stack[vm->stack_count - 2u], vm->stack[vm->stack_count - 1u]))
                return 0;
            vm->stack_count = 0u;
        } else if (op == 25u) {
            uint32_t line_count;
            uint32_t i;
            if (vm->stack_count < 8u || (vm->stack_count - 6u) % 2u != 0u)
                return 0;
            line_count = vm->stack_count - 6u;
            for (i = 0u; i < line_count; i += 2u)
                if (!line(vm, vm->stack[i], vm->stack[i + 1u]))
                    return 0;
            if (!curve(vm, vm->stack[line_count], vm->stack[line_count + 1u], vm->stack[line_count + 2u],
                       vm->stack[line_count + 3u], vm->stack[line_count + 4u], vm->stack[line_count + 5u]))
                return 0;
            vm->stack_count = 0u;
        } else if (op == 26u || op == 27u) {
            uint32_t i = 0u;
            double first = 0.0;
            if (vm->stack_count < 4u || vm->stack_count % 4u > 1u)
                return 0;
            if (vm->stack_count % 4u != 0u)
                first = vm->stack[i++];
            while (i < vm->stack_count) {
                if (op == 26u) {
                    if (!curve(vm, first, vm->stack[i], vm->stack[i + 1u], vm->stack[i + 2u], 0.0,
                               vm->stack[i + 3u]))
                        return 0;
                } else if (!curve(vm, vm->stack[i], first, vm->stack[i + 1u], vm->stack[i + 2u],
                                  vm->stack[i + 3u], 0.0))
                    return 0;
                first = 0.0;
                i += 4u;
            }
            vm->stack_count = 0u;
        } else if (op == 30u || op == 31u) {
            uint32_t i = 0u;
            int horizontal = op == 31u;
            int has_final_extra;
            if (vm->stack_count < 4u || vm->stack_count % 4u > 1u)
                return 0;
            has_final_extra = vm->stack_count % 4u != 0u;
            while (i + 3u < vm->stack_count) {
                double extra = 0.0;
                if (i + 5u == vm->stack_count && has_final_extra)
                    extra = vm->stack[i + 4u];
                if (horizontal) {
                    if (!curve(vm, vm->stack[i], 0.0, vm->stack[i + 1u], vm->stack[i + 2u], extra,
                               vm->stack[i + 3u]))
                        return 0;
                } else if (!curve(vm, 0.0, vm->stack[i], vm->stack[i + 1u], vm->stack[i + 2u],
                                  vm->stack[i + 3u], extra))
                    return 0;
                horizontal = !horizontal;
                i += 4u;
            }
            vm->stack_count = 0u;
        } else if (op == 12u) {
            unsigned char escape;
            if (pos >= length)
                return 0;
            escape = bytes[pos++];
            if (escape == 0u && !vm->cff2 && vm->stack_count == 0u) {
                continue;
            } else if (escape == 34u || escape == 35u || escape == 36u || escape == 37u) {
                double a[13], delta[12], depth = 50.0;
                uint32_t i;
                uint32_t required = escape == 34u ? 7u : escape == 35u ? 13u : escape == 36u ? 9u : 11u;
                if (vm->stack_count != required)
                    return 0;
                for (i = 0u; i < required; ++i)
                    a[i] = vm->stack[i];
                memset(delta, 0, sizeof(delta));
                if (escape == 34u) {
                    delta[0] = a[0]; delta[2] = a[1]; delta[3] = a[2]; delta[4] = a[3];
                    delta[6] = a[4]; delta[8] = a[5]; delta[9] = -a[2]; delta[10] = a[6];
                } else if (escape == 35u) {
                    for (i = 0u; i < 12u; ++i) delta[i] = a[i];
                    depth = a[12];
                } else if (escape == 36u) {
                    delta[0] = a[0]; delta[1] = a[1]; delta[2] = a[2]; delta[3] = a[3]; delta[4] = a[4];
                    delta[6] = a[5]; delta[8] = a[6]; delta[9] = a[7]; delta[10] = a[8];
                    delta[11] = -(a[1] + a[3] + a[7]);
                } else {
                    double sum_x = a[0] + a[2] + a[4] + a[6] + a[8];
                    double sum_y = a[1] + a[3] + a[5] + a[7] + a[9];
                    for (i = 0u; i < 10u; ++i) delta[i] = a[i];
                    if (fabs(sum_x) > fabs(sum_y)) {
                        delta[10] = a[10]; delta[11] = -sum_y;
                    } else {
                        delta[10] = -sum_x; delta[11] = a[10];
                    }
                }
                if (fe_cff_flex_is_flat(vm, delta, depth)) {
                    double dx = 0.0, dy = 0.0;
                    for (i = 0u; i < 12u; i += 2u) { dx += delta[i]; dy += delta[i + 1u]; }
                    if (!line(vm, dx, dy))
                        return 0;
                } else {
                    if (!curve(vm, delta[0], delta[1], delta[2], delta[3], delta[4], delta[5]) ||
                        !curve(vm, delta[6], delta[7], delta[8], delta[9], delta[10], delta[11]))
                        return 0;
                }
                vm->stack_count = 0u;
            } else if (fe_cff2_ignore_unknown_operator(vm))
                continue;
            else if (!fe_cff_stack_escape(vm, escape))
                return 0;
        } else if (fe_cff2_ignore_unknown_operator(vm))
            continue;
        else
            return 0;
    }
    if (subroutine)
        return vm->cff2;
    if (!vm->cff2)
        return 0;
    if (vm->cff2 && vm->contour_open) {
        if (!append(vm, FONT_ENGINE_OUTLINE_CLOSE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0))
            return 0;
        vm->contour_open = 0;
    }
    return 1;
}

FontEngineStatus fe_cff_outline_scaled_raw(const SfntDirectory *directory, uint32_t glyph_id,
                                        const double *axis_coordinates, uint32_t axis_count,
                                        double ppem, double units_per_em, uint32_t flags,
                                        FontEngineOutlineCommand *commands, uint32_t capacity,
                                        uint32_t *out_count, CffSeacData *out_seac)
{
    CffIndex local_subrs;
    CffIndex global_subrs;
    Cff2VariationStore variation_store;
    CffMatrix matrix;
    CffVm vm;
    CffHintState hint_state;
    CffHintPrivate private_hints;
    const unsigned char *charstring;
    uint32_t charstring_length;
    uint32_t stack_limit;
    int result;
    if (directory == 0 || out_count == 0 || (commands == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    if (out_seac != 0)
        memset(out_seac, 0, sizeof(*out_seac));
    if (ppem > 0.0)
        fe_cff_hint_private_init(&private_hints);
    result =
        fe_cff_parse_glyph(directory, glyph_id, &local_subrs, &global_subrs, &charstring, &charstring_length,
                            &stack_limit, axis_coordinates, axis_count, &variation_store, &matrix,
                            ppem > 0.0 ? &private_hints : 0);
    if (result < 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (result == 0)
        return FONT_ENGINE_INVALID_FONT;
    memset(&vm, 0, sizeof(vm));
    vm.commands = commands;
    vm.matrix = matrix;
    vm.transform = matrix.v[0] != 1.0 || matrix.v[1] != 0.0 || matrix.v[2] != 0.0 ||
                   matrix.v[3] != 1.0 || matrix.v[4] != 0.0 || matrix.v[5] != 0.0;
    if (ppem > 0.0) {
        if (!(units_per_em > 0.0) || matrix.v[1] != 0.0 || matrix.v[2] != 0.0 ||
            matrix.v[0] <= 0.0 || matrix.v[3] <= 0.0) {
            fe_cff2_variation_store_destroy(&variation_store);
            return FONT_ENGINE_UNSUPPORTED;
        }
        if (vm.transform)
            fe_cff_hint_transform_zones(&private_hints, matrix.v[3], matrix.v[5]);
        memset(&hint_state, 0, sizeof(hint_state));
        vm.hints = &hint_state;
        hint_state.enabled = 1;
        hint_state.ppem = ppem;
        hint_state.units_per_em = units_per_em;
        hint_state.flags = flags;
        hint_state.private_dict = private_hints;
    }
    vm.capacity = capacity;
    vm.random_state = 0x9e3779b9u;
    vm.cff2 = fe_sfnt_directory_find(directory, 0x43464632u) != 0;
    vm.stack_limit = stack_limit;
    vm.variation_store = vm.cff2 ? &variation_store : 0;
    vm.variation_index = variation_store.default_index;
    if (!execute(&vm, &local_subrs, &global_subrs, charstring, charstring_length, 0u, 0)) {
        fe_cff2_variation_store_destroy(&variation_store);
        return FONT_ENGINE_UNSUPPORTED;
    }
    *out_count = vm.count;
    if (out_seac != 0 && vm.has_seac) {
        out_seac->present = 1;
        out_seac->adx = vm.seac_adx;
        out_seac->ady = vm.seac_ady;
        if (vm.transform)
            transform_point(&vm.matrix, &out_seac->adx, &out_seac->ady, 0);
        out_seac->base_code = vm.seac_base_code;
        out_seac->accent_code = vm.seac_accent_code;
    }
    fe_cff2_variation_store_destroy(&variation_store);
    if (capacity < vm.count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    return FONT_ENGINE_OK;
}
