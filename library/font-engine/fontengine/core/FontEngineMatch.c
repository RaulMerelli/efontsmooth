#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineEotInternal.h"
#include "fontengine/core/FontEngineUnicodeFold.h"
#include "fontengine/reader/SfntOutline.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static void discard_unselected_source_payload(FontEngine *engine, uint64_t selected_identity)
{
    FontEngineResolveSourceHandoff *handoff = engine->resolve_source_handoff;

    if (handoff != 0 && handoff->bytes != 0 &&
        (handoff->source_identity != selected_identity ||
         handoff->catalog_generation != engine->catalog_generation))
        font_engine_core_clear_resolve_source_handoff(handoff);
}
void font_engine_select_synthetic_style(FontEngineFont *font, const FontEngineFontRequest *request,
                                            const FontEngineCachedFace *cached)
{
    uint32_t axis;
    double angle;
    if (cached != 0 && cached->source_kind == FONT_ENGINE_SOURCE_EOT && (cached->eot_flags & 0x10u) != 0u)
        return;
    /* A real weight or variable weight axis takes precedence over synthesis. */
    if ((request->flags & FONT_ENGINE_FONT_NO_SYNTHETIC_WEIGHT) == 0u && request->weight >= 600u &&
        font->face_info.weight <= 500u &&
        (font->source_kind == FONT_ENGINE_SOURCE_SFNT ||
         font->source_kind == FONT_ENGINE_SOURCE_EOT ||
         font->source_kind == FONT_ENGINE_SOURCE_TYPE1) &&
        !(cached != 0 && cached->axes.axis[FE_AXIS_WEIGHT].present &&
          cached->axes.axis[FE_AXIS_WEIGHT].maximum > 500.0)) {
        font->synthetic_bold = 1;
        for (axis = 0u; axis < request->variation_axis_count; ++axis)
            if (request->variation_axes[axis].tag == 0x77676874u)
                font->synthetic_bold = 0;
    }
    if (font->style != FONT_ENGINE_STYLE_NORMAL || request->style == FONT_ENGINE_STYLE_NORMAL ||
        (font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
         font->source_kind != FONT_ENGINE_SOURCE_EOT &&
         font->source_kind != FONT_ENGINE_SOURCE_TYPE1))
        return;
    for (axis = 0u; axis < request->variation_axis_count; ++axis)
        if (request->variation_axes[axis].tag == 0x6974616cu ||
            request->variation_axes[axis].tag == 0x736c6e74u)
            return;
    if (request->style == FONT_ENGINE_STYLE_ITALIC) {
        font->synthetic_slant = 0.25;
        return;
    }
    angle = request->oblique_angle_degrees;
    /* Keep the transform finite at the CSS endpoints. */
    if (angle > 89.0)
        angle = 89.0;
    if (angle < -89.0)
        angle = -89.0;
    font->synthetic_slant = tan(angle * (3.14159265358979323846 / 180.0));
}
/* Encode the CSS weight search order, including variable-font ranges. */
static uint32_t weight_rank(uint32_t minimum, uint32_t maximum, uint32_t weight)
{
    if (weight >= minimum && weight <= maximum)
        return 0u;
    if (weight < 400u) {
        if (maximum < weight)
            return 1001u + weight - maximum;
        return 2002u + minimum - weight;
    }
    if (weight > 500u) {
        if (minimum > weight)
            return 1001u + minimum - weight;
        return 2002u + weight - maximum;
    }
    if (minimum > weight && minimum <= 500u)
        return 1001u + minimum - weight;
    if (maximum < weight)
        return 2002u + weight - maximum;
    return 3003u + minimum - weight;
}
static uint32_t face_weight_rank(const FontEngineCachedFace *face, uint32_t weight, uint32_t *selected)
{
    uint32_t i, best = 0xffffffffu;
    if (face->svg_weight_mask != 0u && !(face->property_flags & FONT_ENGINE_FACE_HAS_WEIGHT_RANGE)) {
        for (i = 0u; i < 9u; ++i) {
            uint32_t value = (i + 1u) * 100u;
            uint32_t rank;
            if (!(face->svg_weight_mask & (1u << i)))
                continue;
            rank = weight_rank(value, value, weight);
            if (rank < best) {
                best = rank;
                *selected = value;
            }
        }
        return best;
    }
    if (face->property_flags & FONT_ENGINE_FACE_HAS_WEIGHT_RANGE) {
        uint32_t lo = face->weight_min, hi = face->weight_max;
        *selected = weight < lo ? lo : weight > hi ? hi : weight;
        return weight_rank(lo, hi, weight);
    }
    if (face->axes.axis[FE_AXIS_WEIGHT].present) {
        double lo = face->axes.axis[FE_AXIS_WEIGHT].minimum;
        double hi = face->axes.axis[FE_AXIS_WEIGHT].maximum;
        if (lo >= 1.0 && hi <= 1000.0) {
            uint32_t minimum = (uint32_t)(lo + 0.5), maximum = (uint32_t)(hi + 0.5);
            *selected = weight < minimum ? minimum : weight > maximum ? maximum : weight;
            return weight_rank(minimum, maximum, weight);
        }
    }
    *selected = face->info.weight;
    return weight_rank(*selected, *selected, weight);
}
static const double svg_widths[] = {0.5, 0.625, 0.75, 0.875, 1.0, 1.125, 1.25, 1.5, 2.0};
static int face_width_rank(const FontEngineCachedFace *face, double width, double *distance)
{
    double minimum = face->info.width;
    double maximum = face->info.width;
    if ((face->property_flags & FONT_ENGINE_FACE_HAS_WIDTH_RANGE) != 0u) {
        minimum = face->width_min;
        maximum = face->width_max;
    } else if (face->axes.axis[FE_AXIS_WIDTH].present && face->axes.axis[FE_AXIS_WIDTH].minimum > 0.0) {
        minimum = face->axes.axis[FE_AXIS_WIDTH].minimum / 100.0;
        maximum = face->axes.axis[FE_AXIS_WIDTH].maximum / 100.0;
    }
    if (width < minimum) {
        *distance = minimum - width;
        return width > 1.0 ? 1 : 2;
    }
    if (width > maximum) {
        *distance = width - maximum;
        return width <= 1.0 ? 1 : 2;
    }
    *distance = 0.0;
    return 0;
}
static int selected_width_rank(const FontEngineCachedFace *face, double width, double *distance,
                               double *selected)
{
    uint32_t i;
    int best = 3;
    double best_distance = DBL_MAX;
    if (face->svg_width_mask && !(face->property_flags & FONT_ENGINE_FACE_HAS_WIDTH_RANGE)) {
        for (i = 0u; i < 9u; ++i) {
            FontEngineCachedFace candidate;
            double d;
            int rank;
            if (!(face->svg_width_mask & (1u << i)))
                continue;
            memset(&candidate, 0, sizeof(candidate));
            candidate.info.width = svg_widths[i];
            rank = face_width_rank(&candidate, width, &d);
            if (rank < best || (rank == best && d < best_distance)) {
                best = rank;
                best_distance = d;
                *selected = svg_widths[i];
            }
        }
        *distance = best_distance;
        return best;
    }
    *selected = face->info.width;
    if (face->property_flags & FONT_ENGINE_FACE_HAS_WIDTH_RANGE)
        *selected = width < face->width_min   ? face->width_min
                    : width > face->width_max ? face->width_max
                                              : width;
    else if (face->axes.axis[FE_AXIS_WIDTH].present && face->axes.axis[FE_AXIS_WIDTH].minimum > 0.0) {
        double lo = face->axes.axis[FE_AXIS_WIDTH].minimum / 100.0;
        double hi = face->axes.axis[FE_AXIS_WIDTH].maximum / 100.0;
        *selected = width < lo ? lo : width > hi ? hi : width;
    }
    return face_width_rank(face, width, distance);
}
static double face_oblique_distance(const FontEngineCachedFace *face, double angle)
{
    const FontEngineAxisRange *slant = &face->axes.axis[FE_AXIS_SLANT];
    if (!(face->property_flags & FONT_ENGINE_FACE_HAS_STYLE) && slant->present) {
        if (angle < -slant->maximum)
            return -slant->maximum - angle;
        if (angle > -slant->minimum)
            return angle + slant->minimum;
        return 0.0;
    }
    if ((face->property_flags & FONT_ENGINE_FACE_HAS_STYLE) == 0u ||
        face->property_style != FONT_ENGINE_STYLE_OBLIQUE)
        return 0.0;
    if (angle < face->oblique_min_degrees)
        return face->oblique_min_degrees - angle;
    if (angle > face->oblique_max_degrees)
        return angle - face->oblique_max_degrees;
    return 0.0;
}
static uint32_t face_style_rank(FontEngineFontStyle actual, FontEngineFontStyle requested)
{
    if (actual == requested)
        return 0u;
    /* A slanted request can use the other slanted style before an upright face. */
    if (requested != FONT_ENGINE_STYLE_NORMAL && actual != FONT_ENGINE_STYLE_NORMAL)
        return 1u;
    return requested == FONT_ENGINE_STYLE_NORMAL && actual == FONT_ENGINE_STYLE_OBLIQUE ? 1u : 2u;
}
static uint32_t face_variant_rank(const FontEngineCachedFace *face, uint32_t flags)
{
    uint32_t wanted = (flags & FONT_ENGINE_FONT_SMALL_CAPS) != 0u ? 2u : 1u;
    if (face->source_kind == FONT_ENGINE_SOURCE_SVG_FONT)
        return (face->svg_variant_mask & wanted) != 0u ? 0u : 1u;
    if (wanted == 2u && face->source_kind != FONT_ENGINE_SOURCE_SFNT)
        return 1u;
    return 0u;
}
static double face_size_distance(const FontEngineCachedFace *face, double pixels)
{
    uint32_t index;
    double distance = DBL_MAX;
    if (face->svg_size_count == 0u)
        return 0.0;
    for (index = 0u; index < face->svg_size_count; ++index) {
        double delta = fabs(face->svg_sizes[index] - pixels);
        if (delta < distance)
            distance = delta;
    }
    return distance < 1.0e-7 ? 0.0 : distance;
}
static uint32_t selected_style_rank(const FontEngineCachedFace *face, FontEngineFontStyle requested,
                                    double angle, FontEngineFontStyle *selected)
{
    uint32_t i, best = 0xffffffffu;
    if (face->svg_style_mask && !(face->property_flags & FONT_ENGINE_FACE_HAS_STYLE)) {
        for (i = 0u; i < 3u; ++i) {
            uint32_t rank;
            if (!(face->svg_style_mask & (1u << i)))
                continue;
            rank = face_style_rank((FontEngineFontStyle)i, requested);
            if (rank < best) {
                best = rank;
                *selected = (FontEngineFontStyle)i;
            }
        }
        return best;
    }
    *selected =
        (face->property_flags & FONT_ENGINE_FACE_HAS_STYLE) ? face->property_style : face->info.style;
    if (!(face->property_flags & FONT_ENGINE_FACE_HAS_STYLE)) {
        const FontEngineAxisRange *italic = &face->axes.axis[FE_AXIS_ITALIC];
        const FontEngineAxisRange *slant = &face->axes.axis[FE_AXIS_SLANT];
        if (requested == FONT_ENGINE_STYLE_ITALIC && italic->present && italic->maximum >= 1.0) {
            *selected = requested;
            return 0u;
        }
        if (requested != FONT_ENGINE_STYLE_NORMAL && slant->present &&
            ((requested == FONT_ENGINE_STYLE_ITALIC && slant->minimum < 0.0) ||
             (requested == FONT_ENGINE_STYLE_OBLIQUE && angle >= -slant->maximum &&
              angle <= -slant->minimum))) {
            *selected = FONT_ENGINE_STYLE_OBLIQUE;
            return face_style_rank(*selected, requested);
        }
        if (requested == FONT_ENGINE_STYLE_NORMAL &&
            ((italic->present && italic->minimum <= 0.0 && italic->maximum >= 0.0) ||
             (slant->present && slant->minimum <= 0.0 && slant->maximum >= 0.0))) {
            *selected = requested;
            return 0u;
        }
    }
    return face_style_rank(*selected, requested);
}
FontEngineStatus font_engine_find_face(FontEngine *engine, const FontEngineFontRequest *request,
                                              uint64_t *out_source, uint32_t *out_face,
                                              FontEngineFaceInfo *out_info, uint32_t *out_family)
{
    uint32_t source_count;
    uint32_t family_index;
    uint32_t source_index;
    uint32_t face_count;
    uint32_t face_index;
    uint32_t cache_index;
    uint32_t requested_code_page;
    uint32_t name_length;
    uint32_t best_weight;
    uint32_t wanted_weight;
    uint32_t style_penalty;
    uint32_t best_style_penalty;
    uint32_t variant_penalty, best_variant_penalty;
    uint32_t selected_weight, weight_rank_value;
    FontEngineFontStyle selected_style;
    double oblique_distance;
    double best_oblique_distance;
    double wanted_width;
    double width_distance;
    double best_width_distance;
    double selected_width;
    double best_strike_distance, strike_distance, requested_strike_size;
    double best_size_distance, size_distance, requested_css_pixels;
    int width_rank;
    int best_width_rank;
    uint16_t family_name[FONT_ENGINE_READER_NAME_CAPACITY];
    FontEngineHostSource source;
    FontEngineCachedFace *cached_face;
    FontEngineFaceInfo face_info;
    FontEngineStatus status;
    int found;
    int indexed_candidates;
    int family_indexed_candidates;
    indexed_candidates = engine->host.family_source_count != 0 && engine->host.family_source_at != 0;
    requested_code_page =
        request->struct_size >= (uint32_t)offsetof(FontEngineFontRequest, device_pixels_per_unit)
            ? request->code_page
            : 0u;
    wanted_weight = request->weight == 0u ? 400u : request->weight;
    wanted_width = request->width == 0.0 ? 1.0 : request->width;
    requested_strike_size =
        request->struct_size >= (uint32_t)offsetof(FontEngineFontRequest, snf_bitmap_format) &&
                request->point_size > 0.0
            ? request->point_size
            : request->em_size;
    requested_css_pixels =
        request->struct_size >= (uint32_t)offsetof(FontEngineFontRequest, snf_bitmap_format) &&
                request->point_size > 0.0
            ? request->point_size * (4.0 / 3.0)
            : request->em_size;
    for (family_index = 0u; family_index < request->family_count; ++family_index) {
        uint32_t family_name_index;
        family_indexed_candidates = indexed_candidates;
        for (family_name_index = 0u; family_name_index < request->families[family_index].name_length;
             ++family_name_index) {
            if (request->families[family_index].name[family_name_index] > 0x7fu) {
                family_indexed_candidates = 0;
                break;
            }
        }
        if (family_indexed_candidates) {
            status =
                engine->host.family_source_count(engine->host.context, request->families[family_index].name,
                                                 request->families[family_index].name_length, &source_count);
            if (status != FONT_ENGINE_OK)
                return status;
        } else {
            status = engine->host.source_count(engine->host.context, &source_count);
            if (status != FONT_ENGINE_OK)
                return status;
        }
        found = 0;
        best_weight = 0xffffffffu;
        best_style_penalty = 0xffffffffu;
        best_variant_penalty = 0xffffffffu;
        best_oblique_distance = DBL_MAX;
        best_width_distance = DBL_MAX;
        best_width_rank = 3;
        best_strike_distance = DBL_MAX;
        best_size_distance = DBL_MAX;
        for (source_index = 0u; source_index < source_count; ++source_index) {
            memset(&source, 0, sizeof(source));
            if (family_indexed_candidates)
                status = engine->host.family_source_at(
                    engine->host.context, request->families[family_index].name,
                    request->families[family_index].name_length, source_index, &source);
            else
                status = engine->host.source_at(engine->host.context, source_index, &source);
            if (status != FONT_ENGINE_OK)
                return status;
            if (source.identity == 0u)
                return FONT_ENGINE_INVALID_FONT;
            status = font_engine_core_source_face_count(engine, source.identity, &face_count);
            if (status != FONT_ENGINE_OK) {
                if (status == FONT_ENGINE_INVALID_FONT || status == FONT_ENGINE_UNSUPPORTED ||
                    status == FONT_ENGINE_NOT_FOUND)
                    continue;
                return status;
            }
            for (cache_index = 0u; cache_index < engine->face_count_size; ++cache_index) {
                if (engine->face_counts[cache_index].source_identity == source.identity)
                    break;
            }
            if (cache_index == engine->face_count_size)
                return FONT_ENGINE_NOT_FOUND;
            for (face_index = 0u; face_index < face_count; ++face_index) {
                int family_matches;
                const int family_alias =
                    (source.flags &
                     (FONT_ENGINE_HOST_SOURCE_APPLICATION | FONT_ENGINE_HOST_SOURCE_FAMILY_ALIAS)) ==
                    (FONT_ENGINE_HOST_SOURCE_APPLICATION | FONT_ENGINE_HOST_SOURCE_FAMILY_ALIAS);
                status = font_engine_core_source_face_name(
                    engine, source.identity, face_index, FONT_ENGINE_NAME_FAMILY, family_name,
                    FONT_ENGINE_READER_NAME_CAPACITY, &name_length);
                if (status == FONT_ENGINE_NOT_FOUND && !family_alias)
                    continue;
                if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND)
                    return status;
                cached_face = &engine->face_counts[cache_index].faces[face_index];
                family_matches = status == FONT_ENGINE_OK &&
                                 font_engine_family_name_equal(
                                     request->families[family_index].name,
                                     request->families[family_index].name_length, family_name, name_length);
                if (!family_matches && cached_face->source_kind == FONT_ENGINE_SOURCE_PFM) {
                    uint16_t decoded_name[FONT_ENGINE_READER_NAME_CAPACITY];
                    uint32_t decoded_length;
                    status = font_engine_pfm_family_name(cached_face, requested_code_page, decoded_name,
                                                             FONT_ENGINE_READER_NAME_CAPACITY,
                                                             &decoded_length);
                    if (status == FONT_ENGINE_OK)
                        family_matches = font_engine_family_name_equal(
                            request->families[family_index].name, request->families[family_index].name_length,
                            decoded_name, decoded_length);
                    else if (status != FONT_ENGINE_UNSUPPORTED && status != FONT_ENGINE_NOT_FOUND)
                        return status;
                }
                if (!family_matches && !family_alias)
                    continue;
                memset(&face_info, 0, sizeof(face_info));
                face_info.struct_size = (uint32_t)sizeof(face_info);
                face_info.version = FONT_ENGINE_ABI_VERSION;
                status =
                    font_engine_core_source_face_info(engine, source.identity, face_index, &face_info);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (cached_face->source_kind == FONT_ENGINE_SOURCE_EOT &&
                    (!font_engine_eot_face_allows_request(cached_face, request) ||
                     !font_engine_eot_face_matches_style(cached_face, request)))
                    continue;
                style_penalty = selected_style_rank(cached_face, request->style,
                                                    request->oblique_angle_degrees, &selected_style);
                face_info.style = selected_style;
                oblique_distance = request->style == FONT_ENGINE_STYLE_OBLIQUE
                                       ? face_oblique_distance(cached_face, request->oblique_angle_degrees)
                                       : 0.0;
                width_rank = selected_width_rank(cached_face, wanted_width, &width_distance, &selected_width);
                weight_rank_value = face_weight_rank(cached_face, wanted_weight, &selected_weight);
                variant_penalty = face_variant_rank(cached_face, request->flags);
                size_distance = face_size_distance(cached_face, requested_css_pixels);
                /* Restricted sizes use a 20% tolerance, as permitted by CSS2. */
                if (size_distance > requested_css_pixels * 0.2)
                    continue;
                strike_distance =
                    cached_face->resource_fond_point_size != 0u
                        ? fabs((double)cached_face->resource_fond_point_size - requested_strike_size)
                        : 0.0;
                face_info.weight = selected_weight;
                face_info.width = selected_width;
                /* CSS matches width, style, variant, weight and size. Preserve source order on ties. */
                if (!found || width_rank < best_width_rank ||
                    (width_rank == best_width_rank && width_distance < best_width_distance) ||
                    (width_rank == best_width_rank && width_distance == best_width_distance &&
                     style_penalty < best_style_penalty) ||
                    (width_rank == best_width_rank && width_distance == best_width_distance &&
                     style_penalty == best_style_penalty && oblique_distance < best_oblique_distance) ||
                    (width_rank == best_width_rank && width_distance == best_width_distance &&
                     style_penalty == best_style_penalty && oblique_distance == best_oblique_distance &&
                     variant_penalty < best_variant_penalty) ||
                    (width_rank == best_width_rank && width_distance == best_width_distance &&
                     style_penalty == best_style_penalty && oblique_distance == best_oblique_distance &&
                     variant_penalty == best_variant_penalty &&
                     weight_rank_value < best_weight) ||
                    (width_rank == best_width_rank && width_distance == best_width_distance &&
                     style_penalty == best_style_penalty && oblique_distance == best_oblique_distance &&
                     variant_penalty == best_variant_penalty &&
                     weight_rank_value == best_weight && size_distance < best_size_distance) ||
                    (width_rank == best_width_rank && width_distance == best_width_distance &&
                     style_penalty == best_style_penalty && oblique_distance == best_oblique_distance &&
                     variant_penalty == best_variant_penalty && weight_rank_value == best_weight &&
                     size_distance == best_size_distance && strike_distance < best_strike_distance)) {
                    *out_source = source.identity;
                    *out_face = face_index;
                    *out_info = face_info;
                    *out_family = family_index;
                    best_style_penalty = style_penalty;
                    best_variant_penalty = variant_penalty;
                    best_oblique_distance = oblique_distance;
                    best_weight = weight_rank_value;
                    best_width_rank = width_rank;
                    best_width_distance = width_distance;
                    best_strike_distance = strike_distance;
                    best_size_distance = size_distance;
                    found = 1;
                    if (style_penalty == 0u && oblique_distance == 0.0 && variant_penalty == 0u && best_weight == 0u &&
                        best_width_distance == 0.0 && best_strike_distance == 0.0 && best_size_distance == 0.0) {
                        discard_unselected_source_payload(engine, *out_source);
                        return FONT_ENGINE_OK;
                    }
                }
            }
            discard_unselected_source_payload(engine, found ? *out_source : 0u);
        }
        if (found)
            return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_NOT_FOUND;
}
