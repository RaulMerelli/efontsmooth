#include "fontengine/core/FontEngineAmigaAnimFont.h"

#include <stdlib.h>
#include <string.h>

static FontEngineStatus animfont_sequence_length(FontEngine *engine, const FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader,
                                                    const uint32_t *text, uint32_t text_length,
                                                    const FontEngineAnimatedTextRequest *request,
                                                    uint32_t *frame_lengths, int64_t *frame_starts,
                                                    uint32_t *out_total_frames)
{
    uint32_t index, total_frames = 0u;
    int have_frame = 0;
    int64_t offset;
    if (request->composition == FONT_ENGINE_TEXT_ANIMATION_LEFT_TO_RIGHT)
        offset =
            (int64_t)font->amiga_animfont_map_info.frame_offset + (int64_t)request->frame_offset_adjustment;
    else
        offset = 0;
    for (index = 0u; index < text_length; ++index) {
        FontEngineAmigaAnimFontMapGlyph map_glyph;
        FontEngineAmigaAnimInfo brush_info;
        FontEngineAmigaAnimView *brush_view = 0;
        unsigned char *brush_bytes = 0;
        uint32_t brush_byte_count = 0u, frame_count = 0u;
        FontEngineStatus status;
        status = font_engine_amiga_animfont_map_glyph(font, text[index], &map_glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        if (map_glyph.has_brush != 0u) {
            status = font_engine_amiga_animfont_read_brush(
                engine, font->source_identity, reader, &font->amiga_animfont_map_info, &map_glyph,
                &brush_bytes, &brush_byte_count, &brush_view, &brush_info);
            if (status != FONT_ENGINE_OK)
                return status;
            frame_count = brush_info.frame_count;
            if (font->amiga_animfont_map_info.skip_first_frame != 0u)
                --frame_count;
            font_engine_amiga_animfont_close_brush(reader, brush_bytes, brush_view);
        }
        frame_lengths[index] = frame_count;
        frame_starts[index] = 0;
        if (frame_count == 0u)
            continue;
        if (request->composition == FONT_ENGINE_TEXT_ANIMATION_SIMULTANEOUS) {
            if (frame_count > total_frames)
                total_frames = frame_count;
        } else if (!have_frame) {
            total_frames = frame_count;
            have_frame = 1;
        } else {
            int64_t addition = (int64_t)frame_count + offset;
            uint64_t next_total;
            frame_starts[index] = (int64_t)total_frames + offset;
            if (addition > 0) {
                next_total = (uint64_t)total_frames + (uint64_t)addition;
                if (next_total > UINT32_MAX)
                    return FONT_ENGINE_INVALID_FONT;
                total_frames = (uint32_t)next_total;
            }
        }
    }
    *out_total_frames = total_frames;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_amiga_animfont_shape_animated_text(
    FontEngine *engine, FontEngineFont *font, const uint32_t *text, uint32_t text_length,
    const FontEngineShapeRequest *shape_request, const FontEngineAnimatedTextRequest *animation_request,
    FontEngineGlyphRun *in_out_run, uint32_t *frame_indices, uint32_t frame_capacity,
    uint32_t *out_frame_count)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    uint32_t *frame_lengths = 0, total_frames = 0u, index;
    int64_t *frame_starts = 0;
    FontEngineStatus status;
    if (engine == 0 || font == 0 || in_out_run == 0 || out_frame_count == 0 ||
        (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (font->amiga_animfont_map_view == 0 || reader == 0 ||
        reader->specialized.amiga.animfont_map.find_glyph == 0 ||
        reader->specialized.amiga.animation.open == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (in_out_run->struct_size < sizeof(*in_out_run) || in_out_run->version != FONT_ENGINE_ABI_VERSION ||
        animation_request == 0 || animation_request->struct_size < sizeof(*animation_request) ||
        animation_request->version != FONT_ENGINE_ABI_VERSION ||
        (animation_request->composition != FONT_ENGINE_TEXT_ANIMATION_SIMULTANEOUS &&
         animation_request->composition != FONT_ENGINE_TEXT_ANIMATION_LEFT_TO_RIGHT))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_frame_count = 0u;
    in_out_run->glyph_count = text_length;
    in_out_run->advance_x = 0.0;
    in_out_run->advance_y = 0.0;
    if (text_length != 0u) {
        if ((size_t)text_length > (size_t)-1 / sizeof(*frame_lengths) ||
            (size_t)text_length > (size_t)-1 / sizeof(*frame_starts))
            return FONT_ENGINE_OUT_OF_MEMORY;
        frame_lengths = (uint32_t *)calloc((size_t)text_length, sizeof(*frame_lengths));
        frame_starts = (int64_t *)calloc((size_t)text_length, sizeof(*frame_starts));
        if (frame_lengths == 0 || frame_starts == 0) {
            free(frame_lengths);
            free(frame_starts);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
    }
    status = animfont_sequence_length(engine, font, reader, text, text_length, animation_request,
                                      frame_lengths, frame_starts, &total_frames);
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    *out_frame_count = total_frames;
    if (total_frames == 0u) {
        in_out_run->glyph_count = 0u;
        status = FONT_ENGINE_OK;
        goto cleanup;
    }
    if (animation_request->frame_index >= total_frames) {
        status = FONT_ENGINE_INVALID_ARGUMENT;
        goto cleanup;
    }
    if (in_out_run->glyph_capacity < text_length ||
        (text_length != 0u &&
         (in_out_run->glyphs == 0 || frame_indices == 0 || frame_capacity < text_length))) {
        status = FONT_ENGINE_BUFFER_TOO_SMALL;
        goto cleanup;
    }
    status = font_engine_shape_amiga_animfont_request(font, text, text_length, shape_request, in_out_run);
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    for (index = 0u; index < text_length; ++index) {
        uint32_t local_frame = FONT_ENGINE_ANIMATION_GLYPH_HIDDEN;
        if (frame_lengths[index] != 0u) {
            if (animation_request->composition == FONT_ENGINE_TEXT_ANIMATION_SIMULTANEOUS) {
                local_frame = animation_request->frame_index;
                if (local_frame >= frame_lengths[index])
                    local_frame = frame_lengths[index] - 1u;
            } else {
                int64_t relative_frame = (int64_t)animation_request->frame_index - frame_starts[index];
                if (relative_frame >= 0 && (uint64_t)relative_frame < frame_lengths[index])
                    local_frame = (uint32_t)relative_frame;
            }
        }
        frame_indices[index] = local_frame;
    }
    if (shape_request != 0 && shape_request->direction == FONT_ENGINE_DIRECTION_RTL) {
        for (index = 0u; index < text_length / 2u; ++index) {
            uint32_t opposite = text_length - index - 1u;
            uint32_t temporary = frame_indices[index];
            frame_indices[index] = frame_indices[opposite];
            frame_indices[opposite] = temporary;
        }
    }
    status = FONT_ENGINE_OK;
cleanup:
    free(frame_lengths);
    free(frame_starts);
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) {
        in_out_run->glyph_count = 0u;
        in_out_run->advance_x = 0.0;
        in_out_run->advance_y = 0.0;
    }
    return status;
}
