#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/CffOutline.h"
#include "fontengine/reader/CffOutlineInternal.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntTrueTypeInternal.h"
#include "fontengine/reader/SfntTrueTypeOutline.h"
#include "fontengine/abi/FontEngineTypes.h"

FontEngineStatus fe_sfnt_outline_from_directory(const SfntDirectory *directory, uint32_t glyph_id,
                                                    const double *axis_coordinates, uint32_t axis_count,
                                                    FontEngineOutlineCommand *commands, uint32_t capacity,
                                                    uint32_t *out_count)
{
    if (directory == 0 || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (fe_sfnt_directory_find(directory, 0x676c7966u) != 0)
        return fe_sfnt_truetype_outline_from_directory(directory, glyph_id, axis_coordinates, axis_count,
                                                        commands, capacity, out_count);
    return fe_cff_outline_from_directory(directory, glyph_id, axis_coordinates, axis_count, commands,
                                          capacity, out_count);
}

FontEngineStatus font_engine_sfnt_view_glyph_outline_hinted(const FontEngineSfntView *view,
                                                                   uint32_t glyph_id, double ppem,
                                                                   double point_size, uint32_t hint_render_flags,
                                                                   FontEngineOutlineCommand *commands,
                                                                   uint32_t capacity, uint32_t *out_count,
                                                                   uint16_t *out_scan_control,
                                                                   uint16_t *out_scan_type)
{
    const SfntTable *head;
    if (view == 0 || out_count == 0 || (commands == 0 && capacity != 0u) ||
        !(ppem > 0.0) || ppem > 1000000.0)
        return FONT_ENGINE_UNSUPPORTED;
    if (fe_sfnt_directory_find(&view->directory, 0x676c7966u) == 0) {
        head = fe_sfnt_directory_find(&view->directory, 0x68656164u);
        if (head == 0 || head->length < 20u)
            return FONT_ENGINE_INVALID_FONT;
        if (out_scan_control != 0) *out_scan_control = 0u;
        if (out_scan_type != 0) *out_scan_type = 0u;
        return fe_cff_outline_resolved(&view->directory, glyph_id, view->normalized_axes,
                                      view->normalized_axis_count, ppem,
                                      (double)(((unsigned int)view->directory.bytes[head->offset + 18u] << 8) |
                                                view->directory.bytes[head->offset + 19u]),
                                      hint_render_flags, commands, capacity, out_count);
    }
    return fe_sfnt_truetype_outline_from_directory_hinted(&view->directory, glyph_id, view->normalized_axes,
                                                           view->normalized_axis_count, ppem, point_size, hint_render_flags,
                                                           view->truetype_hint_cache,
                                                           commands, capacity, out_count, out_scan_control,
                                                           out_scan_type);
}
