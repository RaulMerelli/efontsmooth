#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineAfmTrack.h"
#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/core/FontEngineLanguage.h"
#include "fontengine/core/FontEngineShapeSfnt.h"
#include "fontengine/core/FontEngineShapeLegacyBitmap.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/core/FontEngineUnicodeBidi.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include "fontengine/core/FontEngineUnicodeJoining.h"
#include "fontengine/core/FontEngineBidiResolve.h"
#include "fontengine/core/FontEngineUnicodeBidiPairs.h"
#include "fontengine/core/FontEnginePfmCodepage.h"
#include "fontengine/reader/SfntGsub.h"
#include "fontengine/reader/SfntMacCjk.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntOutline.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
static int is_rtl_scalar(uint32_t codepoint)
{
    FontEngineBidiClass bidi_class = font_engine_unicode_bidi_class(codepoint);
    return bidi_class == FONT_ENGINE_BIDI_R || bidi_class == FONT_ENGINE_BIDI_AL;
}
static int is_variation_selector(uint32_t codepoint)
{
    return (codepoint >= 0xfe00u && codepoint <= 0xfe0fu) || (codepoint >= 0xe0100u && codepoint <= 0xe01efu);
}
static int is_ltr_strong_scalar(uint32_t codepoint)
{
    return font_engine_unicode_bidi_class(codepoint) == FONT_ENGINE_BIDI_L;
}
FontEngineStatus font_engine_shape_unicode(FontEngine *engine, FontEngineFont *font,
                                                  const uint32_t *text, uint32_t text_length,
                                                  const FontEngineShapeRequest *request,
                                                  FontEngineGlyphRun *in_out_run)
{
    FontEngineTextDirection direction;
    uint32_t index, feature_index;
    uint32_t psf_sequence_end = 0u;
    uint32_t script_tag;
    uint32_t language_tag;
    int language_requested;
    int explicit_script_tag;
    uint32_t required_ltr = 0u, required_rtl = 0u, has_bidi_embedding = 0u;
    uint32_t has_bidi_an = 0u, has_bidi_bracket = 0u;
    int liga_enabled, kerning_enabled, vertical_kerning_enabled, liga_seen, kern_seen, vkrn_seen;
    double afm_track = 0.0;
    int afm_track_requested = 0;
    int exact_named_sequence;
    int arabic_run_candidate;
    FontEngineFeature gsub_features[64];
    FontEngineMacBitmapSfntView bitmap_view;
    uint32_t gsub_feature_count;
    int small_caps_enabled, small_caps_seen;
    script_tag = 0u;
    language_tag = 0u;
    language_requested = 0;
    explicit_script_tag = 0;
    if (engine == 0 || font == 0 || in_out_run == 0 || (text_length != 0u && text == 0) ||
        in_out_run->struct_size < (uint32_t)sizeof(*in_out_run) ||
        in_out_run->version != FONT_ENGINE_ABI_VERSION ||
        (in_out_run->glyph_capacity != 0u && in_out_run->glyphs == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    in_out_run->glyph_count = 0u;
    in_out_run->advance_x = 0.0;
    in_out_run->advance_y = 0.0;
    if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIMFONT)
        return font_engine_shape_amiga_animfont_request(font, text, text_length, request, in_out_run);
    if (font->source_kind != FONT_ENGINE_SOURCE_SFNT && font->source_kind != FONT_ENGINE_SOURCE_PSF &&
        font->source_kind != FONT_ENGINE_SOURCE_PCF && font->source_kind != FONT_ENGINE_SOURCE_BDF &&
        font->source_kind != FONT_ENGINE_SOURCE_BMF &&
        font->source_kind != FONT_ENGINE_SOURCE_WINDOWS_FNT &&
        font->source_kind != FONT_ENGINE_SOURCE_OS2_FNT &&
        font->source_kind != FONT_ENGINE_SOURCE_DWF && font->source_kind != FONT_ENGINE_SOURCE_FZX &&
        font->source_kind != FONT_ENGINE_SOURCE_VFONT && font->source_kind != FONT_ENGINE_SOURCE_PK &&
        font->source_kind != FONT_ENGINE_SOURCE_AMIGA_STRIKE &&
        font->source_kind != FONT_ENGINE_SOURCE_AMIGA_ANIM &&
        font->source_kind != FONT_ENGINE_SOURCE_SUN_NEWS &&
        font->source_kind != FONT_ENGINE_SOURCE_MAC_NFNT &&
        font->source_kind != FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT &&
        font->source_kind != FONT_ENGINE_SOURCE_SNF && font->source_kind != FONT_ENGINE_SOURCE_SFN &&
        font->source_kind != FONT_ENGINE_SOURCE_SVG_FONT &&
        font->source_kind != FONT_ENGINE_SOURCE_TYPE1 &&
        font->source_kind != FONT_ENGINE_SOURCE_TYPE3 &&
        font->source_kind != FONT_ENGINE_SOURCE_SHP && font->source_kind != FONT_ENGINE_SOURCE_AFM &&
        font->source_kind != FONT_ENGINE_SOURCE_PFM)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->source_kind == FONT_ENGINE_SOURCE_SFNT && font->sfnt_view == 0)
        return FONT_ENGINE_INVALID_FONT;
    direction = FONT_ENGINE_DIRECTION_AUTO;
    liga_enabled = (font->flags & FONT_ENGINE_FONT_NO_OPTIONAL_LIGATURES) == 0u;
    kerning_enabled = (font->flags & FONT_ENGINE_FONT_KERNING) != 0u;
    vertical_kerning_enabled = kerning_enabled;
    liga_seen = 0;
    kern_seen = 0;
    vkrn_seen = 0;
    small_caps_seen = 0;
    small_caps_enabled = (font->flags & FONT_ENGINE_FONT_SMALL_CAPS) != 0u;
    exact_named_sequence = 0;
    gsub_feature_count = 0u;
    if (request != 0) {
        if (request->struct_size < (uint32_t)offsetof(FontEngineShapeRequest, language_system_tag_flags) ||
            (request->struct_size >
                 (uint32_t)offsetof(FontEngineShapeRequest, language_system_tag_flags) &&
             request->struct_size < (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE &&
             request->struct_size != (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE) ||
            request->version != FONT_ENGINE_ABI_VERSION ||
            request->direction < FONT_ENGINE_DIRECTION_AUTO ||
            request->direction > FONT_ENGINE_DIRECTION_BTT ||
            (request->feature_count != 0u && request->features == 0))
            return FONT_ENGINE_INVALID_ARGUMENT;
        if (request->struct_size >= (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE &&
            request->struct_size < FONT_ENGINE_SHAPE_PFM_TRACK_SIZE &&
            request->struct_size != (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE)
            return FONT_ENGINE_INVALID_ARGUMENT;
        if (request->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE &&
            request->struct_size < FONT_ENGINE_SHAPE_AFM_TRACK_SIZE &&
            request->struct_size != FONT_ENGINE_SHAPE_PFM_TRACK_SIZE)
            return FONT_ENGINE_INVALID_ARGUMENT;
        if (request->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE) {
            uint32_t flags = request->pfm_track_flags;
            if ((flags & ~(FONT_ENGINE_SHAPE_HAS_PFM_TRACK | FONT_ENGINE_SHAPE_HAS_AFM_TRACK)) !=
                    0u ||
                flags == (FONT_ENGINE_SHAPE_HAS_PFM_TRACK | FONT_ENGINE_SHAPE_HAS_AFM_TRACK) ||
                ((flags & FONT_ENGINE_SHAPE_HAS_AFM_TRACK) != 0u &&
                 request->struct_size < FONT_ENGINE_SHAPE_AFM_TRACK_SIZE))
                return FONT_ENGINE_INVALID_ARGUMENT;
            if ((flags & FONT_ENGINE_SHAPE_HAS_PFM_TRACK) != 0u &&
                font->source_kind != FONT_ENGINE_SOURCE_PFM)
                return FONT_ENGINE_UNSUPPORTED;
            if ((flags & FONT_ENGINE_SHAPE_HAS_AFM_TRACK) != 0u) {
                FontEngineStatus track_status =
                    font_engine_afm_track_select(font, request, &afm_track);
                if (track_status != FONT_ENGINE_OK)
                    return track_status;
                afm_track_requested = 1;
            }
        }
        if (request->feature_count > 64u ||
            !font_engine_shape_direction_supported(font->source_kind, request->direction))
            return FONT_ENGINE_UNSUPPORTED;
        if (font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT &&
            request->struct_size >= (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE &&
            request->language_system_tag_flags != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        {
            FontEngineStatus language_status =
                font_engine_language_from_shape_request(request, &language_tag, &language_requested);
            if (language_status != FONT_ENGINE_OK)
                return language_status;
        }
        if (language_requested != 0 && font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
            font->source_kind != FONT_ENGINE_SOURCE_SVG_FONT)
            return FONT_ENGINE_UNSUPPORTED;
        script_tag = request->script_tag;
        explicit_script_tag = script_tag != 0u;
        direction = request->direction;
        for (feature_index = 0u; feature_index < request->feature_count; ++feature_index) {
            const FontEngineFeature *feature = &request->features[feature_index];
            if (!font_engine_shape_feature_range_valid(feature, text_length))
                return FONT_ENGINE_UNSUPPORTED;
            if (feature->tag == 0x6c696761u && font->source_kind != FONT_ENGINE_SOURCE_SFNT) {
                if (liga_seen || feature->start != 0u || feature->end != 0u || feature->value > 1u)
                    return FONT_ENGINE_UNSUPPORTED;
                liga_seen = 1;
                liga_enabled = feature->value != 0u;
            } else if (font->source_kind == FONT_ENGINE_SOURCE_SFNT &&
                       (feature->tag == 0x6b65726eu || feature->tag == 0x766b726eu)) {
                gsub_features[gsub_feature_count++] = *feature;
                if (feature->value != 0u) {
                    if (feature->tag == 0x6b65726eu)
                        kerning_enabled = 1;
                    else
                        vertical_kerning_enabled = 1;
                }
            } else if (feature->tag == 0x6b65726eu) {
                if (kern_seen || feature->start != 0u || feature->end != 0u)
                    return FONT_ENGINE_UNSUPPORTED;
                kern_seen = 1;
                kerning_enabled = feature->value != 0u;
            } else if (feature->tag == 0x766b726eu) {
                if (vkrn_seen || font->source_kind != FONT_ENGINE_SOURCE_SVG_FONT ||
                    feature->start != 0u || feature->end != 0u)
                    return FONT_ENGINE_UNSUPPORTED;
                vkrn_seen = 1;
                vertical_kerning_enabled = feature->value != 0u;
            } else if (feature->tag == 0x736d6370u && font->source_kind != FONT_ENGINE_SOURCE_SFNT) {
                if (small_caps_seen || feature->start != 0u || feature->end != 0u || feature->value > 1u ||
                    (font->svg_small_caps && feature->value == 0u))
                    return FONT_ENGINE_UNSUPPORTED;
                small_caps_seen = 1;
                small_caps_enabled = feature->value != 0u;
            } else {
                if (font->source_kind != FONT_ENGINE_SOURCE_SFNT ||
                    !font_engine_shape_sfnt_supports_feature(feature->tag))
                    return FONT_ENGINE_UNSUPPORTED;
                if (gsub_feature_count >= 64u)
                    return FONT_ENGINE_UNSUPPORTED;
                gsub_features[gsub_feature_count++] = *feature;
                if (feature->tag == 0x6c696761u && feature->value != 0u)
                    liga_enabled = 1;
            }
        }
    }
    if (small_caps_enabled != 0 && font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
        !(font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT && font->svg_small_caps))
        return FONT_ENGINE_UNSUPPORTED;
    if (gsub_feature_count != 0u && font->source_kind != FONT_ENGINE_SOURCE_SFNT)
        return FONT_ENGINE_UNSUPPORTED;
    if (explicit_script_tag != 0 && script_tag != 0x6c61746eu &&
        font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
        !(font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT &&
          ((font->mac_nfnt_script == 4 && script_tag == 0x61726162u) ||
           (font->mac_nfnt_script == 5 && script_tag == 0x68656272u) ||
           (font->mac_nfnt_script == 6 && script_tag == 0x6772656bu) ||
           (font->mac_nfnt_script == 7 && script_tag == 0x6379726cu) ||
           (font->mac_nfnt_script == 9 && (script_tag == 0x64657661u || script_tag == 0x64657632u)) ||
           (font->mac_nfnt_script == 10 && (script_tag == 0x67757275u || script_tag == 0x67757232u)) ||
           (font->mac_nfnt_script == 11 && (script_tag == 0x67756a72u || script_tag == 0x676a7232u)) ||
           (font->mac_nfnt_script == 21 && script_tag == 0x74686169u))))
        return FONT_ENGINE_UNSUPPORTED;
    if (text_length == 0u)
        return FONT_ENGINE_OK;
    /* A WorldScript transcoding sequence is one native glyph even when its
     * Unicode scalars have different bidi classes (for example U+F86A). */
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT && font->mac_nfnt_script &&
        (direction == FONT_ENGINE_DIRECTION_LTR || direction == FONT_ENGINE_DIRECTION_RTL)) {
        uint32_t consumed = 1u;
        uint32_t byte =
            font_engine_mac_script_sequence((uint32_t)font->mac_nfnt_script, text, text_length,
                                                direction == FONT_ENGINE_DIRECTION_RTL, &consumed);
        if (text_length == 1u || (byte != 0xffffffffu && consumed == text_length))
            return font_engine_shape_mac_nfnt(font, text, text_length, direction, kerning_enabled,
                                                  in_out_run);
        if (direction == FONT_ENGINE_DIRECTION_LTR) {
            uint32_t i;
            for (i = 0u; i < text_length; ++i) {
                FontEngineBidiClass cls = font_engine_unicode_bidi_class(text[i]);
                if (cls == FONT_ENGINE_BIDI_R || cls == FONT_ENGINE_BIDI_AL ||
                    cls == FONT_ENGINE_BIDI_B || cls == FONT_ENGINE_BIDI_S ||
                    cls >= FONT_ENGINE_BIDI_LRE)
                    break;
            }
            if (i == text_length) {
                FontEngineStatus native = font_engine_shape_mac_nfnt(
                    font, text, text_length, direction, kerning_enabled, in_out_run);
                if (native != FONT_ENGINE_NOT_FOUND)
                    return native;
            }
        }
    }
    /* Printable ASCII contains no bidi controls or combining marks. */
    if (font->source_kind == FONT_ENGINE_SOURCE_SFNT &&
        (direction == FONT_ENGINE_DIRECTION_AUTO || direction == FONT_ENGINE_DIRECTION_LTR) &&
        (script_tag == 0u || script_tag == 0x6c61746eu)) {
        int ascii_ltr = 1;
        for (index = 0u; index < text_length; ++index)
            if (text[index] < 0x20u || text[index] > 0x7eu) {
                ascii_ltr = 0;
                break;
            }
        if (ascii_ltr)
            return font_engine_shape_sfnt_dispatch(
                font, text, text_length, FONT_ENGINE_DIRECTION_LTR, liga_enabled, kerning_enabled,
                vertical_kerning_enabled, small_caps_enabled, 0x6c61746eu, language_tag, gsub_features,
                gsub_feature_count, in_out_run);
    }
    exact_named_sequence = font_engine_has_exact_named_sequence(font, text, text_length);
    arabic_run_candidate = (font->source_kind == FONT_ENGINE_SOURCE_SFNT ||
                            font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) &&
                           (script_tag == 0x61726162u || script_tag == 0x73797263u);
    if ((font->source_kind == FONT_ENGINE_SOURCE_SFNT ||
         font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) &&
        script_tag == 0u) {
        for (index = 0u; index < text_length; ++index) {
            uint32_t inferred = font_engine_shape_infer_script_tag(text[index]);
            if (inferred == 0x61726162u || inferred == 0x73797263u) {
                arabic_run_candidate = 1;
                break;
            }
        }
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT) {
        FontEngineStatus bitmap_status =
            font_engine_mac_bitmap_sfnt_open(font->source_bytes, font->source_byte_count, &bitmap_view);
        if (bitmap_status != FONT_ENGINE_OK)
            return bitmap_status;
    }
    for (index = 0u; index < text_length; ++index) {
        uint32_t codepoint = text[index];
        uint32_t consumed = 1u, native_glyph;
        int mark_class;
        int arabic_supported_scalar;
        FontEngineBidiClass bidi_class;
        uint32_t paired_bracket;
        int is_opening_bracket;
        if ((font->source_kind == FONT_ENGINE_SOURCE_SFNT &&
             font_engine_sfnt_view_mac_sequence(font->sfnt_view, text + index, text_length - index,
                                                    &consumed, &native_glyph)) ||
            (font->source_kind == FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT &&
             fe_sfnt_cmap_mac_sequence(&bitmap_view.directory, &bitmap_view.info, text + index,
                                        text_length - index, &consumed, &native_glyph))) {
            uint32_t i;
            for (i = 0u; i < consumed; ++i)
                if (text[index + i] < 0xf860u || text[index + i] > 0xf87fu) {
                    codepoint = text[index + i];
                    break;
                }
        }
        if (codepoint > 0x10ffffu || (codepoint >= 0xd800u && codepoint <= 0xdfffu))
            return FONT_ENGINE_INVALID_ARGUMENT;
        bidi_class = font_engine_unicode_bidi_class(codepoint);
        if (font_engine_unicode_bidi_bracket(codepoint, &paired_bracket, &is_opening_bracket))
            has_bidi_bracket = 1u;
        if (bidi_class == FONT_ENGINE_BIDI_LRE || bidi_class == FONT_ENGINE_BIDI_LRO ||
            bidi_class == FONT_ENGINE_BIDI_RLE || bidi_class == FONT_ENGINE_BIDI_RLO ||
            bidi_class == FONT_ENGINE_BIDI_PDF || bidi_class == FONT_ENGINE_BIDI_LRI ||
            bidi_class == FONT_ENGINE_BIDI_RLI || bidi_class == FONT_ENGINE_BIDI_FSI ||
            bidi_class == FONT_ENGINE_BIDI_PDI || bidi_class == FONT_ENGINE_BIDI_B ||
            bidi_class == FONT_ENGINE_BIDI_S) {
            has_bidi_embedding = 1u;
            continue;
        }
        mark_class = is_variation_selector(codepoint) ? 0 : font_engine_unicode_mark_class(codepoint);
        if (font->source_kind == FONT_ENGINE_SOURCE_PSF)
            exact_named_sequence =
                font_engine_psf_sequence_covers_at(font, text, text_length, index, &psf_sequence_end);
        arabic_supported_scalar =
            arabic_run_candidate != 0 && (font_engine_unicode_is_arabic_script_character(codepoint) ||
                                          mark_class == 1 || codepoint == 0x200cu || codepoint == 0x200du);
        /* WorldScript bitmap strikes use their native encoded glyphs, including
         * combining sequences. The bitmap shaper validates the complete mapping. */
        if (font->source_kind != FONT_ENGINE_SOURCE_MAC_NFNT || !font->mac_nfnt_script) {
            if ((mark_class == 2 &&
                 (font->source_kind != FONT_ENGINE_SOURCE_SFNT ||
                  (font_engine_shape_requires_complex_shaping(codepoint) &&
                   !font_engine_shape_is_supported_complex_scalar(codepoint, script_tag)))) ||
                (mark_class == 1 && exact_named_sequence == 0 &&
                 font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
                 font->source_kind != FONT_ENGINE_SOURCE_SVG_FONT))
                return FONT_ENGINE_UNSUPPORTED;
            if (font_engine_shape_requires_complex_shaping(codepoint) && arabic_supported_scalar == 0 &&
                exact_named_sequence == 0 &&
                !(font->source_kind == FONT_ENGINE_SOURCE_SFNT &&
                  font_engine_shape_is_supported_complex_scalar(codepoint, script_tag)) &&
                !(font->source_kind == FONT_ENGINE_SOURCE_SFNT &&
                  (codepoint == 0x200cu || codepoint == 0x200du)) &&
                !(mark_class == 1 && (font->source_kind == FONT_ENGINE_SOURCE_SFNT ||
                                      font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT)) &&
                !(font->source_kind == FONT_ENGINE_SOURCE_SFNT && is_variation_selector(codepoint) &&
                  index != 0u && !is_variation_selector(text[index - 1u])))
                return FONT_ENGINE_UNSUPPORTED;
        }
        if (bidi_class == FONT_ENGINE_BIDI_EN || bidi_class == FONT_ENGINE_BIDI_AN) {
            required_ltr = 1u;
            if (bidi_class == FONT_ENGINE_BIDI_AN)
                has_bidi_an = 1u;
        } else if (is_rtl_scalar(codepoint))
            required_rtl = 1u;
        else if (is_ltr_strong_scalar(codepoint))
            required_ltr = 1u;
        index += consumed - 1u;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_PFM && required_ltr != 0u && required_rtl != 0u &&
        request != 0 && request->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE &&
        request->pfm_track_flags != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (font_engine_shape_needs_mixed(font, text, text_length, script_tag, direction, required_ltr,
                                          required_rtl, has_bidi_embedding, has_bidi_an, has_bidi_bracket)) {
        if (afm_track_requested)
            return font_engine_afm_track_mixed(engine, font, text, text_length, request, afm_track,
                                                   direction, in_out_run);
        if (font->source_kind == FONT_ENGINE_SOURCE_PFM && request != 0 &&
            request->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE && request->pfm_track_flags != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        return font_engine_shape_mixed_direction(engine, font, text, text_length, request, in_out_run);
    }
    if (direction == FONT_ENGINE_DIRECTION_AUTO)
        direction = required_rtl != 0u ? FONT_ENGINE_DIRECTION_RTL : FONT_ENGINE_DIRECTION_LTR;
    if (script_tag == 0u && font->source_kind == FONT_ENGINE_SOURCE_SFNT) {
        for (index = 0u; index < text_length; ++index) {
            if (font_engine_unicode_mark_class(text[index]) == 0 && !is_variation_selector(text[index])) {
                script_tag = font_engine_shape_infer_script_tag(text[index]);
                if (script_tag != 0u)
                    break;
            }
        }
        /* A run consisting only of script-specific marks still uses that
           script's substitution and positioning tables. */
        if (script_tag == 0u) {
            for (index = 0u; index < text_length; ++index) {
                if (!is_variation_selector(text[index])) {
                    script_tag = font_engine_shape_infer_script_tag(text[index]);
                    if (script_tag != 0u)
                        break;
                }
            }
        }
        if (script_tag == 0u)
            script_tag = 0x6c61746eu;
    }
    if (script_tag == 0u)
        script_tag = 0x6c61746eu;
    if (font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) {
        return font_engine_svg_shape(
            font, font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), text, text_length,
            direction, kerning_enabled, vertical_kerning_enabled, liga_enabled,
            request != 0 ? request->language_utf8 : 0, request != 0 ? request->language_length : 0u,
            in_out_run);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1) {
        FontEngineStatus status = font_engine_type1_shape(
            font, font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), text, text_length,
            direction, kerning_enabled, liga_enabled, in_out_run);
        return font_engine_afm_track_apply(status, afm_track, direction, in_out_run);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3) {
        if (liga_seen != 0)
            return FONT_ENGINE_UNSUPPORTED;
        return font_engine_type3_shape(font, text, text_length, direction, in_out_run);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SHP) {
        if (liga_seen != 0)
            return FONT_ENGINE_UNSUPPORTED;
        return font_engine_shp_shape(font, text,
                                         font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION),
                                         text_length, direction, in_out_run);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_AFM) {
        FontEngineStatus status = font_engine_afm_shape(font, text, text_length, direction,
                                                               kerning_enabled, liga_enabled, in_out_run);
        return font_engine_afm_track_apply(status, afm_track, direction, in_out_run);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_PFM) {
        double track = 0.0;
        FontEngineStatus status;
        if (liga_seen != 0)
            return FONT_ENGINE_UNSUPPORTED;
        if (request != 0 && request->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE &&
            request->pfm_track_flags != 0u) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            if (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL)
                return FONT_ENGINE_UNSUPPORTED;
            status = reader->pfm_extended.track_value(font->pfm_view, request->pfm_track_degree,
                                                      request->pfm_track_size_device, &track);
            if (status != FONT_ENGINE_OK)
                return status;
        }
        status =
            font_engine_afm_shape(font, text, text_length, direction, kerning_enabled, 0, in_out_run);
        if (status == FONT_ENGINE_OK && track != 0.0) {
            uint32_t i;
            double adjustment = track * font->em_size / font->face_info.units_per_em;
            for (i = 0u; i + 1u < in_out_run->glyph_count; ++i)
                in_out_run->glyphs[i].advance_x += adjustment;
            if (in_out_run->glyph_count > 1u)
                in_out_run->advance_x += adjustment * (in_out_run->glyph_count - 1u);
        }
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_STRIKE)
        return font_engine_shape_amiga_strike(font, text, text_length, direction, in_out_run);
    if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIM)
        return font_engine_shape_amiga_anim(font, text, text_length, direction, in_out_run);
    if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIMFONT)
        return font_engine_shape_amiga_animfont(font, text, text_length, direction, in_out_run);
    if (font->source_kind == FONT_ENGINE_SOURCE_SUN_NEWS)
        return font_engine_shape_sun_news(font, text, text_length, direction, in_out_run);
    if (font->source_kind == FONT_ENGINE_SOURCE_SFN)
        return font_engine_sfn_shape(
            font, font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), text, text_length,
            direction, liga_enabled, kerning_enabled, in_out_run);
    if (font->source_kind == FONT_ENGINE_SOURCE_SNF) {
        if (liga_seen != 0)
            return FONT_ENGINE_UNSUPPORTED;
        return font_engine_shape_snf(font, text, text_length, direction, in_out_run);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT)
        return font_engine_shape_mac_bitmap_sfnt(font, text, text_length, direction, in_out_run);
    if (font->source_kind == FONT_ENGINE_SOURCE_BMF)
        return font_engine_shape_bmf(font, text, text_length, direction, kerning_enabled, in_out_run);
    if (font->source_kind == FONT_ENGINE_SOURCE_PSF || font->source_kind == FONT_ENGINE_SOURCE_BDF ||
        font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT ||
        font->source_kind == FONT_ENGINE_SOURCE_PCF ||
        font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT ||
        font->source_kind == FONT_ENGINE_SOURCE_OS2_FNT ||
        font->source_kind == FONT_ENGINE_SOURCE_DWF || font->source_kind == FONT_ENGINE_SOURCE_FZX ||
        font->source_kind == FONT_ENGINE_SOURCE_VFONT || font->source_kind == FONT_ENGINE_SOURCE_PK)
        return font_engine_shape_bitmap_extended(font, text, text_length, direction, kerning_enabled,
                                                     in_out_run);
    return font_engine_shape_sfnt_dispatch(
        font, text, text_length, direction, liga_enabled, kerning_enabled, vertical_kerning_enabled,
        small_caps_enabled, script_tag, language_tag, gsub_features, gsub_feature_count, in_out_run);
}
