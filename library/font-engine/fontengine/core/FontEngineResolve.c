#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineEotInternal.h"
#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include <stdlib.h>
#include <string.h>
FontEngineStatus font_engine_resolve_font(
    FontEngine *engine, const FontEngineFontRequest *request, FontEngineFont **out_font)
{
    FontEngineFont *font;
    FontEngineStatus status;
    uint64_t source_identity;
    uint32_t face_index, family_index;
    uint32_t wanted_weight;
    double wanted_width;
    FontEngineCachedFace *resolved_cached;
    FontEngineResolveSourceHandoff handoff;
    FontEngineResolveSourceHandoff *previous_handoff;
    if (out_font == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_font = 0;
    if (engine == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = font_engine_validate_request(request);
    if (status != FONT_ENGINE_OK)
        return status;
    wanted_weight = request->weight == 0u ? 400u : request->weight;
    wanted_width = request->width == 0.0 ? 1.0 : request->width;
    source_identity = 0u;
    face_index = 0u;
    family_index = 0u;
    previous_handoff = font_engine_core_begin_resolve_source_handoff(engine, &handoff);
    {
        FontEngineFaceInfo face_info;
        memset(&face_info, 0, sizeof(face_info));
        face_info.struct_size = (uint32_t)sizeof(face_info);
        face_info.version = FONT_ENGINE_ABI_VERSION;
        status = font_engine_find_face(engine, request, &source_identity, &face_index, &face_info, &family_index);
        if (status == FONT_ENGINE_NOT_FOUND) {
            status =
                font_engine_find_generic_face(engine, request, &source_identity, &face_index, &face_info);
            if (status == FONT_ENGINE_OK)
                family_index = 0xffffffffu;
        }
        if (status != FONT_ENGINE_OK) {
            font_engine_core_end_resolve_source_handoff(engine, &handoff, previous_handoff);
            return status;
        }
        font = (FontEngineFont *)calloc(1u, sizeof(*font));
        if (font == 0) {
            font_engine_core_end_resolve_source_handoff(engine, &handoff, previous_handoff);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        status = font_engine_core_read_resolved_source(
            engine, source_identity, &font->source_bytes, &font->source_byte_count, &font->source_blob);
        font_engine_core_end_resolve_source_handoff(engine, &handoff, previous_handoff);
        if (status != FONT_ENGINE_OK) {
            free(font);
            return status;
        }
        font->source_identity = source_identity;
        font->face_index = face_index;
        font->matched_family_index = family_index;
        font->face_info = face_info;
        resolved_cached = 0;
        {
            uint32_t cached_index;
            for (cached_index = 0u; cached_index < engine->face_count_size; ++cached_index) {
                uint32_t cached_face_index;
                for (cached_face_index = 0u; cached_face_index < engine->face_counts[cached_index].face_count;
                     ++cached_face_index) {
                    FontEngineCachedFace *cached =
                        &engine->face_counts[cached_index].faces[cached_face_index];
                    if (cached->source_identity == source_identity &&
                        cached->source_face_index == face_index) {
                        resolved_cached = cached;
                        font->face_identity = cached->face_identity;
                        font->source_kind = cached->source_kind;
                        font->sfnt_metrics = cached->sfnt_metrics;
                        font->has_sfnt_metrics = cached->has_sfnt_metrics;
                        if (cached->source_kind == FONT_ENGINE_SOURCE_SVG_FONT)
                            font->svg_small_caps = (cached->svg_variant_mask & 2u) != 0u &&
                                (((request->flags & FONT_ENGINE_FONT_SMALL_CAPS) != 0u) ||
                                 (cached->svg_variant_mask & 1u) == 0u);
                        if ((cached->property_flags & FONT_ENGINE_FACE_HAS_WEIGHT_RANGE) != 0u) {
                            if (wanted_weight < cached->weight_min)
                                font->face_info.weight = cached->weight_min;
                            else if (wanted_weight > cached->weight_max)
                                font->face_info.weight = cached->weight_max;
                            else
                                font->face_info.weight = wanted_weight;
                        }
                        if ((cached->property_flags & FONT_ENGINE_FACE_HAS_WIDTH_RANGE) != 0u) {
                            if (wanted_width < cached->width_min)
                                font->face_info.width = cached->width_min;
                            else if (wanted_width > cached->width_max)
                                font->face_info.width = cached->width_max;
                            else
                                font->face_info.width = wanted_width;
                        }
                        break;
                    }
                }
            }
        }
        status = font_engine_resolve_cached_resource_payload(font, resolved_cached);
        if (status != FONT_ENGINE_OK) {
            font_engine_core_release_font_source_bytes(font);
            free(font);
            return status;
        }
        font->em_size = request->em_size;
        font->device_pixels_per_unit =
            request->struct_size >= (uint32_t)offsetof(FontEngineFontRequest, point_size) &&
                    request->device_pixels_per_unit > 0.0
                ? request->device_pixels_per_unit
                : 1.0;
        font->point_size =
            request->struct_size >= (uint32_t)offsetof(FontEngineFontRequest, snf_bitmap_format) &&
                    request->point_size > 0.0
                ? request->point_size
                : 0.0;
        if (request->struct_size >= (uint32_t)sizeof(*request) && request->snf_bitmap_format != 0) {
            font->snf_bitmap_format = *request->snf_bitmap_format;
            font->has_snf_bitmap_format = 1;
        }
        font->letter_spacing = request->letter_spacing;
        font->word_spacing = request->word_spacing;
        font->code_page = request->code_page;
        font->oblique_angle_degrees = request->oblique_angle_degrees;
        if (resolved_cached != 0 &&
            (resolved_cached->property_flags & FONT_ENGINE_FACE_HAS_STYLE) != 0u &&
            resolved_cached->property_style == FONT_ENGINE_STYLE_OBLIQUE) {
            if (font->oblique_angle_degrees < resolved_cached->oblique_min_degrees)
                font->oblique_angle_degrees = resolved_cached->oblique_min_degrees;
            else if (font->oblique_angle_degrees > resolved_cached->oblique_max_degrees)
                font->oblique_angle_degrees = resolved_cached->oblique_max_degrees;
        }
        font->flags = request->flags;
        font->style = face_info.style;
        font_engine_select_synthetic_style(font, request, resolved_cached);
        if (font->face_identity == 0u) {
            font_engine_core_release_font_source_bytes(font);
            free(font->mac_fond_pairs);
            free(font);
            return FONT_ENGINE_NOT_FOUND;
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_EOT) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_open_eot_sfnt(engine, font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
            font->source_kind = FONT_ENGINE_SOURCE_SFNT;
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_svg_open_resolved_font(font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (request->variation_axis_count != 0u && reader->type1.open_instance != 0)
                status = reader->type1.open_instance(font->source_bytes, font->source_byte_count,
                                                     request->variation_axes, request->variation_axis_count,
                                                     &font->type1_view);
            else
                status = font_engine_type1_open_resolved_font(font, reader);
            if (status == FONT_ENGINE_OK)
                status = font_engine_type1_prepare_map(engine, font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_type3_open_resolved_font(font, reader);
            if (status == FONT_ENGINE_OK)
                status = font_engine_type3_prepare_map(font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_SHP) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_shp_open_resolved_font(font, reader);
            if (status == FONT_ENGINE_OK)
                status = font_engine_shp_prepare_map(font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_AFM) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_afm_open_resolved_font(font, reader);
            if (status == FONT_ENGINE_OK)
                status = font_engine_afm_prepare_map(font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_PFM) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_pfm_open_resolved_font(font, reader);
            if (status == FONT_ENGINE_OK)
                status = font_engine_pfm_prepare_map(font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
        }
        if (request->variation_axis_count != 0u && font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
            font->source_kind != FONT_ENGINE_SOURCE_TYPE1) {
            font_engine_release_font(engine, font);
            return FONT_ENGINE_UNSUPPORTED;
        }
        if (font->source_kind == FONT_ENGINE_SOURCE_SFNT) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->open_sfnt == 0 || reader->close_sfnt == 0 ||
                (request->variation_axis_count != 0u && reader->sfnt_set_variation_axes == 0)) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            if (font->sfnt_view == 0)
                status = reader->open_sfnt(font->source_bytes, font->source_byte_count, font->face_index,
                                           &font->sfnt_view);
            else
                status = FONT_ENGINE_OK;
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
            if (reader->sfnt_set_variation_axes != 0) {
                status = font_engine_resolve_axes(font, request, reader);
                if (status != FONT_ENGINE_OK) {
                    font_engine_release_font(engine, font);
                    return status;
                }
                font_engine_apply_sfnt_mvar_metrics(font);
            }
            status = font_engine_sfnt_gasp_behavior(font->sfnt_view,
                                                        font->em_size * font->device_pixels_per_unit,
                                                        &font->sfnt_gasp_behavior, &font->sfnt_gasp_version);
            if (status == FONT_ENGINE_OK)
                font->has_sfnt_gasp_behavior = 1;
            else if (status != FONT_ENGINE_NOT_FOUND) {
                font_engine_release_font(engine, font);
                return status;
            }
            font->gsub_plan_status =
                font_engine_sfnt_view_gsub_plan_init(font->sfnt_view, 0x6c61746eu, 0u, &font->gsub_plan);
            font->gpos_plan_status =
                font_engine_sfnt_view_gpos_plan_init(font->sfnt_view, 0x6c61746eu, 0u, &font->gpos_plan);
            if (font->gpos_plan_status == FONT_ENGINE_OK)
                font_engine_gpos_plan_set_device_size(font, &font->gpos_plan);
        } else if (font->source_kind == FONT_ENGINE_SOURCE_BDF) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->open_bdf == 0 || reader->close_bdf == 0) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            status = reader->open_bdf(font->source_bytes, font->source_byte_count, &font->bdf_view);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_BMF) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->open_bmf == 0 || reader->close_bmf == 0) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            status = reader->open_bmf(font->source_bytes, font->source_byte_count, &font->bmf_view);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->open_windows_fnt == 0 || reader->close_windows_fnt == 0 ||
                reader->windows_fnt_info == 0) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            status = reader->open_windows_fnt(font->source_bytes, font->source_byte_count,
                                              &font->windows_fnt_view);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
            memset(&font->windows_fnt_info, 0, sizeof(font->windows_fnt_info));
            font->windows_fnt_info.struct_size = (uint32_t)sizeof(font->windows_fnt_info);
            font->windows_fnt_info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->windows_fnt_info(font->windows_fnt_view, &font->windows_fnt_info);
            if (status != FONT_ENGINE_OK) {
                reader->close_windows_fnt(font->windows_fnt_view);
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_OS2_FNT) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->open_os2 == 0 || reader->close_os2 == 0 || reader->os2_info == 0) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            status = reader->open_os2(font->source_bytes, font->source_byte_count, &font->os2_view);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
            memset(&font->os2_info, 0, sizeof(font->os2_info));
            font->os2_info.struct_size = (uint32_t)sizeof(font->os2_info);
            font->os2_info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->os2_info(font->os2_view, &font->os2_info);
            if (status != FONT_ENGINE_OK) {
                reader->close_os2(font->os2_view);
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_DWF) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->open_dwf == 0 || reader->close_dwf == 0 || reader->dwf_info == 0) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            status = reader->open_dwf(font->source_bytes, font->source_byte_count, &font->dwf_view);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
            memset(&font->dwf_info, 0, sizeof(font->dwf_info));
            font->dwf_info.struct_size = (uint32_t)sizeof(font->dwf_info);
            font->dwf_info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->dwf_info(font->dwf_view, &font->dwf_info);
            if (status != FONT_ENGINE_OK) {
                reader->close_dwf(font->dwf_view);
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_PSF ||
                   font->source_kind == FONT_ENGINE_SOURCE_PCF ||
                   font->source_kind == FONT_ENGINE_SOURCE_SUN_NEWS ||
                   font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT ||
                   font->source_kind == FONT_ENGINE_SOURCE_VFONT ||
                   font->source_kind == FONT_ENGINE_SOURCE_FZX ||
                   font->source_kind == FONT_ENGINE_SOURCE_PK ||
                   font->source_kind == FONT_ENGINE_SOURCE_SNF) {
            status = font_engine_open_cached_bitmap_view(font);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font->mac_fond_pairs);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_STRIKE) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->specialized.amiga.strike.open == 0 ||
                reader->specialized.amiga.strike.close == 0 || reader->specialized.amiga.strike.info == 0) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            status = reader->specialized.amiga.strike.open(font->source_bytes, font->source_byte_count,
                                                           &font->amiga_view);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
            memset(&font->amiga_info, 0, sizeof(font->amiga_info));
            font->amiga_info.struct_size = (uint32_t)sizeof(font->amiga_info);
            font->amiga_info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->specialized.amiga.strike.info(font->amiga_view, &font->amiga_info);
            if (status != FONT_ENGINE_OK) {
                reader->specialized.amiga.strike.close(font->amiga_view);
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIM) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (reader == 0 || reader->specialized.amiga.animation.open == 0 ||
                reader->specialized.amiga.animation.close == 0 ||
                reader->specialized.amiga.animation.info == 0) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return FONT_ENGINE_UNSUPPORTED;
            }
            status = reader->specialized.amiga.animation.open(font->source_bytes, font->source_byte_count,
                                                              &font->amiga_anim_view);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
            memset(&font->amiga_anim_info, 0, sizeof(font->amiga_anim_info));
            font->amiga_anim_info.struct_size = (uint32_t)sizeof(font->amiga_anim_info);
            font->amiga_anim_info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->specialized.amiga.animation.info(font->amiga_anim_view, &font->amiga_anim_info);
            if (status != FONT_ENGINE_OK) {
                reader->specialized.amiga.animation.close(font->amiga_anim_view);
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIMFONT) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_amiga_animfont_open_resolved_font(font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_core_release_font_source_bytes(font);
                free(font);
                return status;
            }
        } else if (font->source_kind == FONT_ENGINE_SOURCE_SFN) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            status = font_engine_sfn_open_resolved_font(font, reader);
            if (status != FONT_ENGINE_OK) {
                font_engine_release_font(engine, font);
                return status;
            }
        }
        if (resolved_cached != 0 &&
            (resolved_cached->property_flags & FONT_ENGINE_FACE_HAS_CODEPOINT_RANGES) != 0u) {
            size_t range_bytes =
                (size_t)resolved_cached->codepoint_range_count * sizeof(FontEngineCodepointRange);
            font->codepoint_ranges = (FontEngineCodepointRange *)malloc(range_bytes);
            if (font->codepoint_ranges == 0) {
                font_engine_release_font(engine, font);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            memcpy(font->codepoint_ranges, resolved_cached->codepoint_ranges, range_bytes);
            font->codepoint_range_count = resolved_cached->codepoint_range_count;
            font->has_codepoint_range_override = 1;
        }
    }
    *out_font = font;
    return FONT_ENGINE_OK;
}
FontEngineStatus font_engine_font_info(FontEngine *engine, const FontEngineFont *font, FontEngineFontInfo *out_info)
{
    FontEngineFontInfo info;
    if (engine == 0 || font == 0 || out_info == 0 ||
        out_info->struct_size < (uint32_t)sizeof(FontEngineFontInfo) ||
        out_info->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_ABI_VERSION;
    info.primary_face_identity = font->face_identity;
    info.matched_family_index = font->matched_family_index;
    info.weight = font->face_info.weight;
    info.width = font->face_info.width;
    info.style = font->style;
    info.em_size = font->em_size;
    info.units_per_em = font->face_info.units_per_em;
    info.glyph_count = font->face_info.glyph_count;
    *out_info = info;
    return FONT_ENGINE_OK;
}
