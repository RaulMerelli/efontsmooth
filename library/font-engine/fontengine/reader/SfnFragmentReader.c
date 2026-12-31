#include "fontengine/reader/SfnFragmentReader.h"

#include <string.h>

static int range_fits(uint32_t offset, uint64_t length, uint32_t limit)
{
    return (uint64_t)offset + length <= limit;
}

static int read_command(const unsigned char *bytes, uint32_t data_end, uint32_t font_width,
                        uint32_t font_height, uint32_t *position, uint32_t type,
                        FontEngineSfnContourCommand *command)
{
    uint32_t count = type < 2u ? 2u : type == 2u ? 4u : 6u;
    if (!range_fits(*position, count, data_end))
        return 0;
    memset(command, 0, sizeof(*command));
    command->type = type;
    command->end_x = bytes[*position];
    command->end_y = bytes[*position + 1u];
    if (type >= 2u) {
        command->control1_x = bytes[*position + 2u];
        command->control1_y = bytes[*position + 3u];
    }
    if (type == 3u) {
        command->control2_x = bytes[*position + 4u];
        command->control2_y = bytes[*position + 5u];
    }
    if (command->end_x > font_width || command->end_y > font_height ||
        (type >= 2u && (command->control1_x > font_width || command->control1_y > font_height)) ||
        (type == 3u && (command->control2_x > font_width || command->control2_y > font_height)))
        return 0;
    *position += count;
    return 1;
}

static int parse_contour(const unsigned char *bytes, uint32_t data_end, uint32_t offset, uint32_t font_width,
                         uint32_t font_height, SfnFragmentData *fragment)
{
    uint32_t position = offset + 1u, count, command_bytes, index, parsed = 0u;
    uint32_t commands_offset;
    uint32_t first = bytes[offset];
    if ((first & 0x40u) != 0u) {
        if (!range_fits(position, 1u, data_end))
            return 0;
        count = (((first & 0x3fu) << 8) | bytes[position++]) + 1u;
    } else {
        count = (first & 0x3fu) + 1u;
    }
    if (count > 16384u)
        return 0;
    command_bytes = (count + 3u) / 4u;
    if (!range_fits(position, command_bytes, data_end))
        return 0;
    commands_offset = position;
    position += command_bytes;
    for (index = 0u; index < count; ++index) {
        uint32_t type = (bytes[commands_offset + index / 4u] >> ((index % 4u) * 2u)) & 3u;
        FontEngineSfnContourCommand command;
        if (index != 0u && type == 0u)
            break;
        if (!read_command(bytes, data_end, font_width, font_height, &position, type, &command))
            return 0;
        ++parsed;
    }
    if (parsed == 0u || (bytes[commands_offset] & 3u) != 0u)
        return 0;
    fragment->type = 0u;
    fragment->command_count = parsed;
    fragment->pixel_data_size = 0u;
    return 1;
}

int fe_sfn_fragment_parse(const unsigned char *bytes, uint32_t data_end, uint32_t fragment_offset,
                           uint32_t font_width, uint32_t font_height, SfnFragmentData *out_fragment)
{
    SfnFragmentData fragment;
    uint32_t first, position, count;
    if (bytes == 0 || out_fragment == 0 || fragment_offset >= data_end)
        return 0;
    memset(&fragment, 0, sizeof(fragment));
    fragment.offset = fragment_offset;
    first = bytes[fragment_offset];
    position = fragment_offset + 1u;
    if ((first & 0x80u) == 0u) {
        if (!parse_contour(bytes, data_end, fragment_offset, font_width, font_height, &fragment))
            return 0;
    } else if ((first & 0xe0u) == 0x80u) {
        if (!range_fits(position, 1u, data_end))
            return 0;
        fragment.type = 1u;
        fragment.width = ((first & 0x1fu) + 1u) * 8u;
        fragment.height = bytes[position++] + 1u;
        fragment.pixel_data_size = fragment.width / 8u * fragment.height;
        fragment.pixel_offset = position;
        fragment.encoded_size = fragment.pixel_data_size;
        if (!range_fits(position, fragment.pixel_data_size, data_end))
            return 0;
    } else if ((first & 0xe0u) == 0xa0u) {
        uint32_t input_end, produced = 0u;
        if (!range_fits(position, 3u, data_end))
            return 0;
        count = (((first & 0x1fu) << 8) | bytes[position++]) + 1u;
        fragment.width = bytes[position++] + 1u;
        fragment.height = bytes[position++] + 1u;
        fragment.pixel_data_size = fragment.width * fragment.height;
        fragment.pixel_offset = position;
        input_end = position + count;
        if (count > 8192u || !range_fits(position, count, data_end) || fragment.pixel_data_size > 65536u)
            return 0;
        while (position < input_end && produced < fragment.pixel_data_size) {
            uint32_t packet, packet_count;
            if (position >= input_end)
                return 0;
            packet = bytes[position++];
            packet_count = (packet & 0x7fu) + 1u;
            if (packet_count > fragment.pixel_data_size - produced)
                return 0;
            if ((packet & 0x80u) != 0u) {
                if (position >= input_end)
                    return 0;
                ++position;
            } else {
                if (!range_fits(position, packet_count, input_end))
                    return 0;
                position += packet_count;
            }
            produced += packet_count;
        }
        if (position != input_end || produced != fragment.pixel_data_size)
            return 0;
        fragment.type = 2u;
        fragment.encoded_size = count;
    } else if ((first & 0xe0u) == 0xc0u) {
        fragment.type = 3u;
        if (!range_fits(position, 1u, data_end))
            return 0;
        count = (((first & 3u) << 8) | bytes[position++]) + 1u;
        if (!range_fits(position, (uint64_t)count * 8u, data_end))
            return 0;
    } else {
        fragment.type = 3u;
        count = first & 0x1fu;
        if (!range_fits(position, count, data_end))
            return 0;
    }
    *out_fragment = fragment;
    return 1;
}

int fe_sfn_fragment_command(const unsigned char *bytes, uint32_t data_end,
                             const SfnFragmentData *fragment, uint32_t index,
                             FontEngineSfnContourCommand *out_command)
{
    uint32_t first, position, count, commands_offset, command_index;
    if (bytes == 0 || fragment == 0 || out_command == 0 || fragment->type != 0u ||
        index >= fragment->command_count)
        return 0;
    first = bytes[fragment->offset];
    position = fragment->offset + 1u;
    if ((first & 0x40u) != 0u) {
        count = (((first & 0x3fu) << 8) | bytes[position++]) + 1u;
    } else {
        count = (first & 0x3fu) + 1u;
    }
    commands_offset = position;
    position += (count + 3u) / 4u;
    for (command_index = 0u; command_index <= index; ++command_index) {
        uint32_t type = (bytes[commands_offset + command_index / 4u] >> ((command_index % 4u) * 2u)) & 3u;
        if (command_index != 0u && type == 0u)
            return 0;
        if (!read_command(bytes, data_end, UINT32_MAX, UINT32_MAX, &position, type, out_command))
            return 0;
    }
    return 1;
}

int fe_sfn_fragment_decode_pixels(const unsigned char *bytes, const SfnFragmentData *fragment,
                                   unsigned char *pixels)
{
    uint32_t position, end, produced = 0u;
    if (bytes == 0 || fragment == 0 || pixels == 0 || fragment->type == 0u || fragment->type == 3u)
        return 0;
    if (fragment->type == 1u) {
        memcpy(pixels, bytes + fragment->pixel_offset, fragment->pixel_data_size);
        return 1;
    }
    position = fragment->pixel_offset;
    end = position + fragment->encoded_size;
    while (position < end && produced < fragment->pixel_data_size) {
        uint32_t packet = bytes[position++];
        uint32_t count = (packet & 0x7fu) + 1u;
        if ((packet & 0x80u) != 0u) {
            memset(pixels + produced, bytes[position++], count);
        } else {
            memcpy(pixels + produced, bytes + position, count);
            position += count;
        }
        produced += count;
    }
    return position == end && produced == fragment->pixel_data_size;
}

int fe_sfn_fragment_palette_valid(const unsigned char *bytes, const SfnFragmentData *fragment,
                                   uint32_t color_count)
{
    uint32_t position, end, produced = 0u;
    if (bytes == 0 || fragment == 0 || fragment->type != 2u)
        return 1;
    position = fragment->pixel_offset;
    end = position + fragment->encoded_size;
    while (position < end && produced < fragment->pixel_data_size) {
        uint32_t packet = bytes[position++];
        uint32_t count = (packet & 0x7fu) + 1u, index;
        if ((packet & 0x80u) != 0u) {
            unsigned char color = bytes[position++];
            if (color < 254u && color >= color_count)
                return 0;
        } else {
            for (index = 0u; index < count; ++index)
                if (bytes[position + index] < 254u && bytes[position + index] >= color_count)
                    return 0;
            position += count;
        }
        produced += count;
    }
    return position == end && produced == fragment->pixel_data_size;
}
