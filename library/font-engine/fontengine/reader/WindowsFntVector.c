#include "fontengine/reader/WindowsFntReaderInternal.h"

#include <string.h>

static uint16_t read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int vector_starts_with_line(const FontEngineWindowsFntView *view, uint32_t index)
{
    uint32_t start = view->offsets[index];
    uint32_t end = index + 1u < view->glyph_count ? view->offsets[index + 1u] : view->final_offset;
    if (start == end)
        return 0;
    if (view->pixel_height > 128u || view->maximum_width > 128u)
        return read_le16(view->bytes + start) != 0x8000u;
    return view->bytes[start] != 0x80u;
}

static uint32_t vector_command_count(const FontEngineWindowsFntView *view, uint32_t index)
{
    uint32_t start = view->offsets[index], end, pos, count = 0u;
    uint32_t next = index + 1u;
    int coordinate_bytes = view->pixel_height > 128u || view->maximum_width > 128u ? 2 : 1;
    if (vector_starts_with_line(view, index))
        ++count;
    if (next < view->glyph_count)
        end = view->offsets[next];
    else
        end = view->final_offset;
    pos = start;
    while (pos < end) {
        int dx, dy;
        if (coordinate_bytes == 1) {
            dx = (int)(signed char)view->bytes[pos++];
            if (dx == -128) {
                continue;
            }
            if (pos >= end)
                break;
            dy = (int)(signed char)view->bytes[pos++];
        } else {
            if (end - pos < 2u)
                break;
            dx = (int)(int16_t)read_le16(view->bytes + pos);
            pos += 2u;
            if (dx == -32768) {
                continue;
            }
            if (end - pos < 2u)
                break;
            dy = (int)(int16_t)read_le16(view->bytes + pos);
            pos += 2u;
        }
        ++count;
        (void)dx;
        (void)dy;
    }
    return count;
}

FontEngineStatus font_engine_windows_fnt_vector_outline(const FontEngineWindowsFntView *view,
                                                               uint32_t codepoint,
                                                               FontEngineOutlineCommand *commands,
                                                               uint32_t capacity, uint32_t *out_required,
                                                               int32_t *out_advance)
{
    uint32_t index, required, start, end, pos, out = 0u;
    double x = 0.0, y = 0.0;
    int y_offset;
    int coordinate_bytes, pen_down = 0;
    if (view == 0 || out_required == 0 || out_advance == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    *out_advance = 0;
    if ((view->type & 1u) == 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (codepoint < view->first || codepoint > view->last)
        return FONT_ENGINE_NOT_FOUND;
    index = codepoint - view->first;
    *out_advance = (int32_t)view->widths[index];
    required = vector_command_count(view, index);
    *out_required = required;
    if (capacity < required || (required != 0u && commands == 0))
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    start = view->offsets[index];
    end = index + 1u < view->glyph_count ? view->offsets[index + 1u] : view->final_offset;
    pos = start;
    coordinate_bytes = view->pixel_height > 128u || view->maximum_width > 128u ? 2 : 1;
    y_offset = (int)view->pixel_height - (int)view->ascent;
    /* A first vector without a pen-up marker starts at the cell origin. */
    if (vector_starts_with_line(view, index)) {
        memset(&commands[out], 0, sizeof(commands[out]));
        commands[out].opcode = FONT_ENGINE_OUTLINE_MOVE;
        commands[out].y1 = (double)y_offset;
        ++out;
        pen_down = 1;
    }
    while (pos < end) {
        int dx, dy;
        if (coordinate_bytes == 1) {
            dx = (int)(signed char)view->bytes[pos++];
            if (dx == -128) {
                pen_down = 0;
                continue;
            }
            if (pos >= end)
                break;
            dy = (int)(signed char)view->bytes[pos++];
        } else {
            if (end - pos < 2u)
                break;
            dx = (int)(int16_t)read_le16(view->bytes + pos);
            pos += 2u;
            if (dx == -32768) {
                pen_down = 0;
                continue;
            }
            if (end - pos < 2u)
                break;
            dy = (int)(int16_t)read_le16(view->bytes + pos);
            pos += 2u;
        }
        x += (double)dx;
        y += (double)dy;
        memset(&commands[out], 0, sizeof(commands[out]));
        if (pen_down) {
            commands[out].opcode = FONT_ENGINE_OUTLINE_LINE;
            commands[out].x1 = x;
            commands[out].y1 = y + (double)y_offset;
            ++out;
        } else {
            commands[out].opcode = FONT_ENGINE_OUTLINE_MOVE;
            commands[out].x1 = x;
            commands[out].y1 = y + (double)y_offset;
            ++out;
        }
        pen_down = 1;
    }
    return FONT_ENGINE_OK;
}
