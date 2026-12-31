#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGposPlanChecks.h"
#include "fontengine/reader/SfntLangSys.h"
#include "fontengine/reader/SfntGposNested.h"
#include "fontengine/reader/SfntFeatureVariations.h"

#include <stdlib.h>
#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int32_t read_be16_signed(const unsigned char *bytes)
{
    uint16_t value = read_be16(bytes);
    return (value & 0x8000u) != 0u ? (int32_t)value - 65536 : (int32_t)value;
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static uint32_t read_tag(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

FontEngineStatus fe_sfnt_gpos_append_feature_lookups(const unsigned char *bytes, uint32_t length,
                                                         uint32_t feature_list, uint32_t lookup_count,
                                                         uint32_t substitution, uint16_t feature_index,
                                                         uint32_t wanted_tag, uint16_t **indices,
                                                         uint16_t *index_count, uint16_t *index_capacity)
{
    const unsigned char *record;
    uint32_t feature_table, count, index;
    if (!has_bytes(length, feature_list, 2u))
        return FONT_ENGINE_INVALID_FONT;
    count = read_be16(bytes + feature_list);
    if (feature_index >= count || count > (length - feature_list - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    record = bytes + feature_list + 2u + (uint32_t)feature_index * 6u;
    if (read_tag(record) != wanted_tag)
        return FONT_ENGINE_OK;
    feature_table = feature_list + read_be16(record + 4u);
    if (substitution != 0u) {
        uint32_t alternate;
        FontEngineStatus status = fe_sfnt_feature_variation_alternate(
            bytes, length, substitution, feature_index, (uint16_t)count, &alternate);
        if (status != FONT_ENGINE_OK)
            return status;
        if (alternate != 0u)
            feature_table = alternate;
    }
    if (!has_bytes(length, feature_table, 4u))
        return FONT_ENGINE_INVALID_FONT;
    count = read_be16(bytes + feature_table + 2u);
    if (count > (length - feature_table - 4u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        uint16_t lookup_index = read_be16(bytes + feature_table + 4u + index * 2u);
        uint16_t current;
        uint16_t *replacement;
        uint32_t capacity;
        if (lookup_index >= lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        for (current = 0u; current < *index_count; ++current)
            if ((*indices)[current] == lookup_index)
                break;
        if (current != *index_count)
            continue;
        if (*index_count == *index_capacity) {
            capacity = *index_capacity == 0u ? 8u : (uint32_t)*index_capacity * 2u;
            if (capacity > 65535u)
                capacity = 65535u;
            if (capacity <= *index_capacity || capacity > ((uint32_t)-1) / sizeof(**indices))
                return FONT_ENGINE_OUT_OF_MEMORY;
            replacement = (uint16_t *)realloc(*indices, (size_t)capacity * sizeof(**indices));
            if (replacement == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            *indices = replacement;
            *index_capacity = (uint16_t)capacity;
        }
        (*indices)[(*index_count)++] = lookup_index;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus append_indic_lookups(const unsigned char *bytes, uint32_t length,
                                                uint32_t features, uint32_t lookup_count,
                                                uint32_t substitution, uint16_t feature, uint16_t **indices,
                                                uint16_t *count, uint16_t *capacity)
{
    static const uint32_t tags[] = {0x6162766du, 0x626c776du, 0x64697374u};
    uint32_t i;
    for (i = 0u; i < sizeof(tags) / sizeof(tags[0]); ++i) {
        FontEngineStatus status = fe_sfnt_gpos_append_feature_lookups(
            bytes, length, features, lookup_count, substitution, feature, tags[i], indices, count, capacity);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus selected_lookups_use_glyph_filtering(const SfntGposPlan *plan,
                                                                const uint16_t *lookup_indices,
                                                                uint16_t count, uint16_t *out_active)
{
    uint32_t index;
    *out_active = 0u;
    for (index = 0u; index < count; ++index) {
        uint32_t lookup;
        if (lookup_indices[index] >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        lookup = plan->lookup_list_offset + read_be16(plan->bytes + plan->lookup_list_offset + 2u +
                                                      (uint32_t)lookup_indices[index] * 2u);
        if (!has_bytes(plan->length, lookup, 4u))
            return FONT_ENGINE_INVALID_FONT;
        if ((read_be16(plan->bytes + lookup + 2u) & 0xff1eu) != 0u)
            *out_active = 1u;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_plan_init(const SfntDirectory *directory, const double *axis_coordinates,
                                            uint16_t axis_count, uint32_t script_tag, uint32_t language_tag,
                                            SfntGposPlan *out_plan)
{
    const SfntTable *table;
    const unsigned char *bytes;
    uint16_t major, minor, required_feature, feature_count, lookup_count;
    uint16_t index_count = 0u, index_capacity = 0u, vertical_count = 0u, vertical_capacity = 0u;
    uint16_t mark_count = 0u, mark_capacity = 0u;
    uint16_t mark_to_mark_count = 0u, mark_to_mark_capacity = 0u;
    uint16_t cursive_count = 0u, cursive_capacity = 0u;
    int indic = script_tag == 0x64657632u || script_tag == 0x64657661u || script_tag == 0x626e6732u ||
                script_tag == 0x62656e67u || script_tag == 0x676a7232u || script_tag == 0x67756a72u ||
                script_tag == 0x67757232u || script_tag == 0x67757275u || script_tag == 0x6f727932u ||
                script_tag == 0x6f727961u || script_tag == 0x746d6c32u || script_tag == 0x74616d6cu ||
                script_tag == 0x74656c32u || script_tag == 0x74656c75u || script_tag == 0x6b6e6432u ||
                script_tag == 0x6b6e6461u || script_tag == 0x6d6c6d32u || script_tag == 0x6d6c796du;
    int thai_lao = script_tag == 0x74686169u || script_tag == 0x6c616f20u;
    uint32_t script_list, feature_list, lookup_list, script_table, feature_variations;
    uint32_t lang_system, index, list_count;
    uint32_t required_tag = 0u;
    FontEngineStatus status;
    if (directory == 0 || out_plan == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_plan, 0, sizeof(*out_plan));
    table = fe_sfnt_directory_find(directory, 0x47504f53u);
    if (table == 0)
        return FONT_ENGINE_OK;
    out_plan->directory = directory;
    out_plan->axis_coordinates = axis_coordinates;
    out_plan->axis_count = axis_count;
    if (table->length < 10u)
        return FONT_ENGINE_INVALID_FONT;
    bytes = directory->bytes + table->offset;
    major = read_be16(bytes);
    minor = read_be16(bytes + 2u);
    if (major != 1u || minor > 1u || (minor == 1u && table->length < 14u))
        return FONT_ENGINE_INVALID_FONT;
    feature_variations = minor == 1u ? read_be32(bytes + 10u) : 0u;
    if (feature_variations != 0u && feature_variations >= table->length)
        return FONT_ENGINE_INVALID_FONT;
    script_list = read_be16(bytes + 4u);
    feature_list = read_be16(bytes + 6u);
    lookup_list = read_be16(bytes + 8u);
    if (!has_bytes(table->length, script_list, 2u) || !has_bytes(table->length, feature_list, 2u) ||
        !has_bytes(table->length, lookup_list, 2u))
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_langsys_select_script(bytes, table->length, script_list, script_tag, &script_table);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (!has_bytes(table->length, script_table, 4u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_count = read_be16(bytes + lookup_list);
    if (lookup_count > (table->length - lookup_list - 2u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    out_plan->bytes = bytes;
    out_plan->length = table->length;
    out_plan->lookup_list_offset = lookup_list;
    out_plan->lookup_count = lookup_count;
    status = fe_sfnt_feature_variations_select(bytes, table->length, feature_variations, axis_coordinates,
                                                axis_count, &out_plan->feature_substitution_offset);
    if (status != FONT_ENGINE_OK)
        goto fail;
    status = fe_sfnt_gdef_view_init(directory, &out_plan->gdef);
    if (status != FONT_ENGINE_OK)
        return status;
    if (out_plan->gdef.item_variation_store_offset != 0u && axis_count != 0u) {
        status = fe_sfnt_item_variation_store_open(out_plan->gdef.bytes, out_plan->gdef.length,
                                                    out_plan->gdef.item_variation_store_offset,
                                                    axis_coordinates, axis_count, &out_plan->variation_store);
        if (status != FONT_ENGINE_OK)
            goto fail;
    }
    feature_count = read_be16(bytes + feature_list);
    if (feature_count > (table->length - feature_list - 2u) / 6u)
        goto invalid_font;
    required_feature = 0xffffu;
    status = fe_sfnt_langsys_select(bytes, table->length, script_table, language_tag, &lang_system);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        goto fail;
    if (read_be16(bytes + lang_system) != 0u)
        goto invalid_font;
    out_plan->feature_list_offset = feature_list;
    out_plan->langsys_offset = lang_system;
    required_feature = read_be16(bytes + lang_system + 2u);
    list_count = read_be16(bytes + lang_system + 4u);
    if (list_count > (table->length - lang_system - 6u) / 2u)
        goto invalid_font;
    if (required_feature != 0xffffu) {
        if (required_feature >= feature_count)
            goto invalid_font;
        required_tag = read_tag(bytes + feature_list + 2u + (uint32_t)required_feature * 6u);
        status = fe_sfnt_gpos_append_feature_lookups(
            bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
            required_feature, required_tag, &out_plan->lookup_indices, &index_count, &index_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(bytes, table->length, feature_list, lookup_count,
                                                      out_plan->feature_substitution_offset, required_feature,
                                                      required_tag, &out_plan->vertical_lookup_indices,
                                                      &vertical_count, &vertical_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        if (thai_lao) {
            status = fe_sfnt_gpos_append_feature_lookups(
                bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
                required_feature, 0x6d61726bu, &out_plan->lookup_indices, &index_count, &index_capacity);
            if (status != FONT_ENGINE_OK)
                goto fail;
            status = fe_sfnt_gpos_append_feature_lookups(
                bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
                required_feature, 0x6d6b6d6bu, &out_plan->lookup_indices, &index_count, &index_capacity);
            if (status != FONT_ENGINE_OK)
                goto fail;
        }
        if (indic) {
            status = append_indic_lookups(bytes, table->length, feature_list, lookup_count,
                                          out_plan->feature_substitution_offset, required_feature,
                                          &out_plan->lookup_indices, &index_count, &index_capacity);
            if (status != FONT_ENGINE_OK)
                goto fail;
        }
        status = fe_sfnt_gpos_append_feature_lookups(
            bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
            required_feature, 0x6b65726eu, &out_plan->lookup_indices, &index_count, &index_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(bytes, table->length, feature_list, lookup_count,
                                                      out_plan->feature_substitution_offset, required_feature,
                                                      0x766b726eu, &out_plan->vertical_lookup_indices,
                                                      &vertical_count, &vertical_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(
            bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
            required_feature, 0x6d61726bu, &out_plan->mark_lookup_indices, &mark_count, &mark_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(bytes, table->length, feature_list, lookup_count,
                                                      out_plan->feature_substitution_offset, required_feature,
                                                      0x6d6b6d6bu, &out_plan->mark_to_mark_lookup_indices,
                                                      &mark_to_mark_count, &mark_to_mark_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(bytes, table->length, feature_list, lookup_count,
                                                      out_plan->feature_substitution_offset, required_feature,
                                                      0x63757273u, &out_plan->cursive_lookup_indices,
                                                      &cursive_count, &cursive_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
    }
    for (index = 0u; index < list_count; ++index) {
        uint16_t feature_index = read_be16(bytes + lang_system + 6u + index * 2u);
        if (required_tag != 0u) {
            static const uint32_t positioning_tags[] = {0x6d61726bu, 0x6d6b6d6bu, 0x63757273u};
            uint32_t tag_index;
            for (tag_index = 0u; tag_index < 3u; ++tag_index) {
                status = fe_sfnt_gpos_append_feature_lookups(
                    bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
                    feature_index, positioning_tags[tag_index], &out_plan->lookup_indices, &index_count,
                    &index_capacity);
                if (status != FONT_ENGINE_OK)
                    goto fail;
                status = fe_sfnt_gpos_append_feature_lookups(
                    bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
                    feature_index, positioning_tags[tag_index], &out_plan->vertical_lookup_indices,
                    &vertical_count, &vertical_capacity);
                if (status != FONT_ENGINE_OK)
                    goto fail;
            }
        }
        if (thai_lao) {
            status = fe_sfnt_gpos_append_feature_lookups(
                bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
                feature_index, 0x6d61726bu, &out_plan->lookup_indices, &index_count, &index_capacity);
            if (status != FONT_ENGINE_OK)
                goto fail;
            status = fe_sfnt_gpos_append_feature_lookups(
                bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
                feature_index, 0x6d6b6d6bu, &out_plan->lookup_indices, &index_count, &index_capacity);
            if (status != FONT_ENGINE_OK)
                goto fail;
        }
        if (indic) {
            status = append_indic_lookups(bytes, table->length, feature_list, lookup_count,
                                          out_plan->feature_substitution_offset, feature_index,
                                          &out_plan->lookup_indices, &index_count, &index_capacity);
            if (status != FONT_ENGINE_OK)
                goto fail;
        }
        status = fe_sfnt_gpos_append_feature_lookups(
            bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
            feature_index, 0x6b65726eu, &out_plan->lookup_indices, &index_count, &index_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(bytes, table->length, feature_list, lookup_count,
                                                      out_plan->feature_substitution_offset, feature_index,
                                                      0x766b726eu, &out_plan->vertical_lookup_indices,
                                                      &vertical_count, &vertical_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(
            bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
            feature_index, 0x6d61726bu, &out_plan->mark_lookup_indices, &mark_count, &mark_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(bytes, table->length, feature_list, lookup_count,
                                                      out_plan->feature_substitution_offset, feature_index,
                                                      0x6d6b6d6bu, &out_plan->mark_to_mark_lookup_indices,
                                                      &mark_to_mark_count, &mark_to_mark_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
        status = fe_sfnt_gpos_append_feature_lookups(
            bytes, table->length, feature_list, lookup_count, out_plan->feature_substitution_offset,
            feature_index, 0x63757273u, &out_plan->cursive_lookup_indices, &cursive_count, &cursive_capacity);
        if (status != FONT_ENGINE_OK)
            goto fail;
    }
    for (index = 1u; index < index_count; ++index) {
        uint16_t value = out_plan->lookup_indices[index];
        uint32_t position = index;
        while (position != 0u && out_plan->lookup_indices[position - 1u] > value) {
            out_plan->lookup_indices[position] = out_plan->lookup_indices[position - 1u];
            --position;
        }
        out_plan->lookup_indices[position] = value;
    }
    out_plan->feature_lookup_count = index_count;
    out_plan->active = index_count != 0u;
    out_plan->indic_active = indic && index_count != 0u;
    out_plan->ordered_active =
        out_plan->indic_active || (index_count != 0u && (thai_lao || required_tag != 0u));
    out_plan->required_active = required_tag != 0u && index_count != 0u;
    for (index = 1u; index < vertical_count; ++index) {
        uint16_t value = out_plan->vertical_lookup_indices[index];
        uint32_t position = index;
        while (position != 0u && out_plan->vertical_lookup_indices[position - 1u] > value) {
            out_plan->vertical_lookup_indices[position] = out_plan->vertical_lookup_indices[position - 1u];
            --position;
        }
        out_plan->vertical_lookup_indices[position] = value;
    }
    out_plan->vertical_lookup_count = vertical_count;
    out_plan->vertical_active = vertical_count != 0u;
    for (index = 1u; index < mark_count; ++index) {
        uint16_t value = out_plan->mark_lookup_indices[index];
        uint32_t position = index;
        while (position != 0u && out_plan->mark_lookup_indices[position - 1u] > value) {
            out_plan->mark_lookup_indices[position] = out_plan->mark_lookup_indices[position - 1u];
            --position;
        }
        out_plan->mark_lookup_indices[position] = value;
    }
    out_plan->mark_lookup_count = mark_count;
    out_plan->mark_active = mark_count != 0u;
    for (index = 1u; index < mark_to_mark_count; ++index) {
        uint16_t value = out_plan->mark_to_mark_lookup_indices[index];
        uint32_t position = index;
        while (position != 0u && out_plan->mark_to_mark_lookup_indices[position - 1u] > value) {
            out_plan->mark_to_mark_lookup_indices[position] =
                out_plan->mark_to_mark_lookup_indices[position - 1u];
            --position;
        }
        out_plan->mark_to_mark_lookup_indices[position] = value;
    }
    out_plan->mark_to_mark_lookup_count = mark_to_mark_count;
    out_plan->mark_to_mark_active = mark_to_mark_count != 0u;
    for (index = 1u; index < cursive_count; ++index) {
        uint16_t value = out_plan->cursive_lookup_indices[index];
        uint32_t position = index;
        while (position != 0u && out_plan->cursive_lookup_indices[position - 1u] > value) {
            out_plan->cursive_lookup_indices[position] = out_plan->cursive_lookup_indices[position - 1u];
            --position;
        }
        out_plan->cursive_lookup_indices[position] = value;
    }
    out_plan->cursive_lookup_count = cursive_count;
    out_plan->cursive_active = cursive_count != 0u;
    status = selected_lookups_use_glyph_filtering(out_plan, out_plan->lookup_indices, index_count,
                                                  &out_plan->glyph_filtering_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    status = selected_lookups_use_glyph_filtering(out_plan, out_plan->vertical_lookup_indices, vertical_count,
                                                  &out_plan->vertical_glyph_filtering_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    status = fe_sfnt_gpos_selected_lookups_have_context(out_plan, out_plan->lookup_indices, index_count,
                                                         &out_plan->contextual_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    if (out_plan->ordered_active)
        out_plan->contextual_active = 1u;
    status = fe_sfnt_gpos_selected_lookups_have_context(
        out_plan, out_plan->vertical_lookup_indices, vertical_count, &out_plan->vertical_contextual_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    if (required_tag != 0u && vertical_count != 0u)
        out_plan->vertical_contextual_active = 1u;
    status = fe_sfnt_gpos_selected_lookups_have_single_position(
        out_plan, out_plan->lookup_indices, index_count, &out_plan->single_position_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    status = fe_sfnt_gpos_selected_lookups_have_single_position(out_plan, out_plan->vertical_lookup_indices,
                                                                 vertical_count,
                                                                 &out_plan->vertical_single_position_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    status = fe_sfnt_gpos_pair_check_consumption(out_plan, out_plan->lookup_indices, index_count,
                                                  &out_plan->pair_skip_second_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    status = fe_sfnt_gpos_pair_check_consumption(out_plan, out_plan->vertical_lookup_indices, vertical_count,
                                                  &out_plan->vertical_pair_skip_second_active);
    if (status != FONT_ENGINE_OK)
        goto fail;
    out_plan->point_cache = fe_sfnt_gpos_point_cache_create();
    if (out_plan->point_cache == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto fail;
    }
    return FONT_ENGINE_OK;
invalid_font:
    status = FONT_ENGINE_INVALID_FONT;
fail:
    fe_sfnt_hvar_close(out_plan->variation_store);
    fe_sfnt_gpos_point_cache_dispose(out_plan->point_cache);
    free(out_plan->lookup_indices);
    free(out_plan->vertical_lookup_indices);
    free(out_plan->mark_lookup_indices);
    free(out_plan->mark_to_mark_lookup_indices);
    free(out_plan->cursive_lookup_indices);
    memset(out_plan, 0, sizeof(*out_plan));
    return status;
}

void fe_sfnt_gpos_plan_dispose(SfntGposPlan *plan)
{
    if (plan == 0)
        return;
    fe_sfnt_hvar_close(plan->variation_store);
    fe_sfnt_gpos_point_cache_dispose(plan->point_cache);
    free(plan->lookup_indices);
    free(plan->vertical_lookup_indices);
    free(plan->mark_lookup_indices);
    free(plan->mark_to_mark_lookup_indices);
    free(plan->cursive_lookup_indices);
    memset(plan, 0, sizeof(*plan));
}
