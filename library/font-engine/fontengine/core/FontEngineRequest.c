#include "fontengine/core/FontEngineInternal.h"
#include <float.h>
#include <stddef.h>

static int finite_positive(double value)
{
    return value > 0.0 && value <= DBL_MAX;
}
static int valid_snf_bitmap_format(const FontEngineSnfBitmapFormat *format)
{
    if (format == 0)
        return 1;
    return format->struct_size >= sizeof(*format) &&
           format->version == FONT_ENGINE_SNF_BITMAP_FORMAT_VERSION &&
           (format->bit_order == FONT_ENGINE_SNF_ORDER_MSB_FIRST ||
            format->bit_order == FONT_ENGINE_SNF_ORDER_LSB_FIRST) &&
           (format->byte_order == FONT_ENGINE_SNF_ORDER_MSB_FIRST ||
            format->byte_order == FONT_ENGINE_SNF_ORDER_LSB_FIRST) &&
           (format->glyph_pad == 1u || format->glyph_pad == 2u || format->glyph_pad == 4u ||
            format->glyph_pad == 8u) &&
           (format->scan_unit == 1u || format->scan_unit == 2u || format->scan_unit == 4u) &&
           format->scan_unit <= format->glyph_pad;
}
static int finite_number(double value)
{
    return value >= -DBL_MAX && value <= DBL_MAX;
}
FontEngineStatus font_engine_validate_request(const FontEngineFontRequest *request)
{
    uint32_t index, legacy_size, device_scale_size, point_size_end, snf_options_end, document_url_end;
    legacy_size = (uint32_t)offsetof(FontEngineFontRequest, device_pixels_per_unit);
    device_scale_size = (uint32_t)offsetof(FontEngineFontRequest, point_size);
    point_size_end = (uint32_t)offsetof(FontEngineFontRequest, snf_bitmap_format);
    snf_options_end = (uint32_t)offsetof(FontEngineFontRequest, document_url);
    document_url_end = (uint32_t)sizeof(*request);
    if (request == 0 || request->struct_size < legacy_size ||
        (request->struct_size > legacy_size && request->struct_size < device_scale_size) ||
        (request->struct_size > device_scale_size && request->struct_size < point_size_end) ||
        (request->struct_size > point_size_end && request->struct_size < snf_options_end) ||
        (request->struct_size > snf_options_end && request->struct_size < document_url_end) ||
        request->version != FONT_ENGINE_ABI_VERSION || request->family_count == 0u ||
        request->families == 0 || !finite_positive(request->em_size) ||
        !finite_number(request->letter_spacing) || !finite_number(request->word_spacing) ||
        !finite_number(request->oblique_angle_degrees) || request->oblique_angle_degrees < -90.0 ||
        request->oblique_angle_degrees > 90.0 ||
        (request->style != FONT_ENGINE_STYLE_OBLIQUE && request->oblique_angle_degrees != 0.0) ||
        request->weight > 1000u || !finite_number(request->width) || request->width < 0.0 ||
        (int)request->style < (int)FONT_ENGINE_STYLE_NORMAL ||
        request->style > FONT_ENGINE_STYLE_OBLIQUE || request->variation_axis_count > 256u ||
        (request->variation_axis_count != 0u && request->variation_axes == 0) ||
        (request->variation_axis_count == 0u && request->variation_axes != 0) ||
        (int)request->fallback_class < (int)FONT_ENGINE_FALLBACK_NONE ||
        request->fallback_class > FONT_ENGINE_FALLBACK_FANGSONG)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (request->struct_size >= device_scale_size &&
        (!finite_number(request->device_pixels_per_unit) || request->device_pixels_per_unit < 0.0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (request->struct_size >= point_size_end &&
        (!finite_number(request->point_size) || request->point_size < 0.0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (request->struct_size >= snf_options_end && !valid_snf_bitmap_format(request->snf_bitmap_format))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (request->struct_size >= document_url_end &&
        ((request->document_url == 0) != (request->document_url_length == 0u)))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((request->flags &
         ~(FONT_ENGINE_FONT_SMALL_CAPS | FONT_ENGINE_FONT_KERNING |
           FONT_ENGINE_FONT_NO_OPTIONAL_LIGATURES | FONT_ENGINE_FONT_NO_SYNTHETIC_WEIGHT)) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    for (index = 0u; index < request->family_count; ++index) {
        if (request->families[index].name == 0 || request->families[index].name_length == 0u)
            return FONT_ENGINE_INVALID_ARGUMENT;
    }
    for (index = 0u; index < request->variation_axis_count; ++index) {
        if (request->variation_axes[index].tag == 0u || !finite_number(request->variation_axes[index].value))
            return FONT_ENGINE_INVALID_ARGUMENT;
    }
    return FONT_ENGINE_OK;
}
