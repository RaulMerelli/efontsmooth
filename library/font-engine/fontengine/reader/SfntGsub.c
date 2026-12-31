#include "fontengine/reader/SfntGsub.h"
#include "fontengine/reader/SfntLangSys.h"
#include "fontengine/reader/SfntFeatureVariations.h"

#include <stdlib.h>
#include <string.h>

static uint16_t u16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t tag(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static FontEngineStatus selected_script(const unsigned char *b, uint32_t n, uint32_t list,
                                           uint32_t requested, uint32_t *out)
{
    uint32_t count, i, fallback = 0xffffffffu, legacy = 0xffffffffu;
    if (!range(n, list, 2u))
        return FONT_ENGINE_INVALID_FONT;
    count = u16(b + list);
    if (count > (n - list - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    if (count > (n - list - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (i = 0; i < count; ++i) {
        const unsigned char *r = b + list + 2u + i * 6u;
        if (tag(r) == requested) {
            fallback = u16(r + 4u);
            break;
        }
        if (tag(r) == 0x44464c54u)
            fallback = u16(r + 4u);
        if (requested == 0x64657632u && tag(r) == 0x64657661u)
            legacy = u16(r + 4u);
        if (requested == 0x626e6732u && tag(r) == 0x62656e67u)
            legacy = u16(r + 4u);
        if (requested == 0x676a7232u && tag(r) == 0x67756a72u)
            legacy = u16(r + 4u);
        if ((requested == 0x67757232u && tag(r) == 0x67757275u) ||
            (requested == 0x6f727932u && tag(r) == 0x6f727961u) ||
            (requested == 0x746d6c32u && tag(r) == 0x74616d6cu) ||
            (requested == 0x74656c32u && tag(r) == 0x74656c75u) ||
            (requested == 0x6b6e6432u && tag(r) == 0x6b6e6461u) ||
            (requested == 0x6d6c6d32u && tag(r) == 0x6d6c796du))
            legacy = u16(r + 4u);
    }
    if (i == count && legacy != 0xffffffffu)
        fallback = legacy;
    if (fallback == 0xffffffffu)
        return FONT_ENGINE_NOT_FOUND;
    *out = list + fallback;
    return range(n, *out, 4u) ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
}

static FontEngineStatus append_feature(const unsigned char *b, uint32_t n, uint32_t features,
                                          uint32_t substitution, uint32_t feature_index,
                                          uint32_t lookup_count, uint32_t wanted_tag, uint16_t **items,
                                          uint16_t *count, uint16_t *capacity)
{
    const unsigned char *r;
    uint32_t total, table, i;
    if (!range(n, features, 2u))
        return FONT_ENGINE_INVALID_FONT;
    total = u16(b + features);
    if (feature_index >= total || total > (n - features - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    r = b + features + 2u + feature_index * 6u;
    if (tag(r) != wanted_tag)
        return FONT_ENGINE_OK;
    table = features + u16(r + 4u);
    if (substitution != 0u) {
        uint32_t alternate;
        FontEngineStatus status = fe_sfnt_feature_variation_alternate(
            b, n, substitution, (uint16_t)feature_index, (uint16_t)total, &alternate);
        if (status != FONT_ENGINE_OK)
            return status;
        if (alternate != 0u)
            table = alternate;
    }
    if (!range(n, table, 4u))
        return FONT_ENGINE_INVALID_FONT;
    total = u16(b + table + 2u);
    if (total > (n - table - 4u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (i = 0; i < total; ++i) {
        uint16_t index = u16(b + table + 4u + i * 2u), j;
        uint16_t *replacement;
        uint32_t next;
        if (index >= lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        for (j = 0; j < *count && (*items)[j] != index; ++j) {
        }
        if (j != *count)
            continue;
        if (*count == *capacity) {
            next = *capacity == 0u ? 4u : (uint32_t)*capacity * 2u;
            if (next > 65535u)
                return FONT_ENGINE_INVALID_FONT;
            replacement = (uint16_t *)realloc(*items, (size_t)next * sizeof(uint16_t));
            if (replacement == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            *items = replacement;
            *capacity = (uint16_t)next;
        }
        (*items)[(*count)++] = index;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus langsys_has_feature(const unsigned char *bytes, uint32_t length,
                                               uint32_t feature_list, uint32_t langsys, uint32_t wanted_tag,
                                               uint16_t *out_found)
{
    uint32_t count, index, feature_index;
    uint16_t required;
    if (out_found == 0 || !range(length, langsys, 6u) || !range(length, feature_list, 2u))
        return FONT_ENGINE_INVALID_FONT;
    *out_found = 0u;
    count = u16(bytes + feature_list);
    if (count > (length - feature_list - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    required = u16(bytes + langsys + 2u);
    if (required != 0xffffu) {
        if (required >= count)
            return FONT_ENGINE_INVALID_FONT;
        if (tag(bytes + feature_list + 2u + (uint32_t)required * 6u) == wanted_tag)
            *out_found = 1u;
    }
    count = u16(bytes + langsys + 4u);
    if (count > (length - langsys - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record;
        feature_index = u16(bytes + langsys + 6u + index * 2u);
        if (feature_index >= u16(bytes + feature_list))
            return FONT_ENGINE_INVALID_FONT;
        record = bytes + feature_list + 2u + feature_index * 6u;
        if (tag(record) == wanted_tag)
            *out_found = 1u;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_plan_init(const SfntDirectory *d, const double *axis_coordinates,
                                            uint16_t axis_count, uint32_t script, uint32_t language_tag,
                                            SfntGsubPlan *out)
{
    const SfntTable *t;
    const unsigned char *b;
    uint32_t n, scripts, features, lookups, script_table, lang, feature_variations;
    uint16_t script_count, required, i, capacity = 0u, small_caps_capacity = 0u;
    FontEngineStatus s;
    if (d == 0 || out == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out, 0, sizeof(*out));
    out->script_tag = script;
    t = fe_sfnt_directory_find(d, 0x47535542u);
    if (t == 0)
        return FONT_ENGINE_OK;
    if (t->length < 10u)
        return FONT_ENGINE_INVALID_FONT;
    b = d->bytes + t->offset;
    n = t->length;
    if (u16(b) != 1u || u16(b + 2u) > 1u || (u16(b + 2u) == 1u && n < 14u))
        return FONT_ENGINE_UNSUPPORTED;
    feature_variations =
        u16(b + 2u) == 1u
            ? (((uint32_t)b[10] << 24) | ((uint32_t)b[11] << 16) | ((uint32_t)b[12] << 8) | b[13])
            : 0u;
    if (feature_variations != 0u && feature_variations >= n)
        return FONT_ENGINE_INVALID_FONT;
    s = fe_sfnt_gdef_view_init(d, &out->gdef);
    if (s != FONT_ENGINE_OK)
        return s;
    s = fe_sfnt_gdef_validate_classes(&out->gdef);
    if (s != FONT_ENGINE_OK)
        return s;
    scripts = u16(b + 4u);
    features = u16(b + 6u);
    lookups = u16(b + 8u);
    if (!range(n, scripts, 2u) || !range(n, features, 2u) || !range(n, lookups, 2u))
        return FONT_ENGINE_INVALID_FONT;
    out->bytes = b;
    out->length = n;
    s = fe_sfnt_feature_variations_select(b, n, feature_variations, axis_coordinates, axis_count,
                                           &out->feature_substitution_offset);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = selected_script(b, n, scripts, script, &script_table);
    if (s == FONT_ENGINE_NOT_FOUND && script != 0x44464c54u)
        s = selected_script(b, n, scripts, 0x44464c54u, &script_table);
    if (s == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (s != FONT_ENGINE_OK)
        return s;
    s = fe_sfnt_langsys_select(b, n, script_table, language_tag, &lang);
    if (s == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (s != FONT_ENGINE_OK)
        return s;
    required = u16(b + lang + 2u);
    script_count = u16(b + lang + 4u);
    if (required != 0xffffu) {
        uint32_t feature_count;
        if (!range(n, features, 2u))
            return FONT_ENGINE_INVALID_FONT;
        feature_count = u16(b + features);
        if (feature_count > (n - features - 2u) / 6u || required >= feature_count)
            return FONT_ENGINE_INVALID_FONT;
        out->required_feature_tag = tag(b + features + 2u + (uint32_t)required * 6u);
    }
    if (script_count > (n - lang - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    s = langsys_has_feature(b, n, features, lang, 0x7276726eu, &out->rvrn_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x72636c74u, &out->rclt_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x6c6f636cu, &out->locl_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x63636d70u, &out->ccmp_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x69736f6cu, &out->isol_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x696e6974u, &out->init_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x6d656469u, &out->medi_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x66696e61u, &out->fina_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x66696e32u, &out->fin2_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x66696e33u, &out->fin3_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x6d656432u, &out->med2_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x726c6967u, &out->rlig_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x63616c74u, &out->calt_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x636c6967u, &out->clig_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x76657274u, &out->vert_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    s = langsys_has_feature(b, n, features, lang, 0x76727432u, &out->vrt2_active);
    if (s != FONT_ENGINE_OK)
        goto fail;
    if (required != 0xffffu) {
        s = append_feature(b, n, features, out->feature_substitution_offset, required, u16(b + lookups),
                           0x6c696761u, &out->lookup_indices, &out->feature_lookup_count, &capacity);
        if (s != FONT_ENGINE_OK)
            goto fail;
        s = append_feature(b, n, features, out->feature_substitution_offset, required, u16(b + lookups),
                           0x736d6370u, &out->small_caps_lookup_indices, &out->small_caps_lookup_count,
                           &small_caps_capacity);
        if (s != FONT_ENGINE_OK)
            goto fail;
    }
    for (i = 0u; i < script_count; ++i) {
        uint32_t feature_index = u16(b + lang + 6u + (uint32_t)i * 2u);
        s = append_feature(b, n, features, out->feature_substitution_offset, feature_index, u16(b + lookups),
                           0x6c696761u, &out->lookup_indices, &out->feature_lookup_count, &capacity);
        if (s != FONT_ENGINE_OK)
            goto fail;
        s = append_feature(b, n, features, out->feature_substitution_offset, feature_index, u16(b + lookups),
                           0x736d6370u, &out->small_caps_lookup_indices, &out->small_caps_lookup_count,
                           &small_caps_capacity);
        if (s != FONT_ENGINE_OK)
            goto fail;
    }
    out->bytes = b;
    out->length = n;
    out->lookup_list_offset = lookups;
    out->feature_list_offset = features;
    out->langsys_offset = lang;
    out->lookup_count = u16(b + lookups);
    out->active = out->feature_lookup_count != 0u || out->rvrn_active != 0u || out->rclt_active != 0u ||
                  out->locl_active != 0u || out->ccmp_active != 0u ||
                  out->isol_active != 0u || out->init_active != 0u || out->medi_active != 0u ||
                  out->fina_active != 0u || out->fin2_active != 0u || out->fin3_active != 0u ||
                  out->med2_active != 0u || out->rlig_active != 0u || out->calt_active != 0u ||
                  out->clig_active != 0u;
    out->small_caps_active = out->small_caps_lookup_count != 0u;
    for (i = 1u; i < out->feature_lookup_count; ++i) {
        uint16_t value = out->lookup_indices[i], j = i;
        while (j != 0u && out->lookup_indices[j - 1u] > value) {
            out->lookup_indices[j] = out->lookup_indices[j - 1u];
            --j;
        }
        out->lookup_indices[j] = value;
    }
    for (i = 1u; i < out->small_caps_lookup_count; ++i) {
        uint16_t value = out->small_caps_lookup_indices[i], j = i;
        while (j != 0u && out->small_caps_lookup_indices[j - 1u] > value) {
            out->small_caps_lookup_indices[j] = out->small_caps_lookup_indices[j - 1u];
            --j;
        }
        out->small_caps_lookup_indices[j] = value;
    }
    return FONT_ENGINE_OK;
fail:
    free(out->lookup_indices);
    free(out->small_caps_lookup_indices);
    memset(out, 0, sizeof(*out));
    return s;
}

void fe_sfnt_gsub_plan_dispose(SfntGsubPlan *plan)
{
    if (plan == 0)
        return;
    free(plan->lookup_indices);
    free(plan->small_caps_lookup_indices);
    memset(plan, 0, sizeof(*plan));
}

FontEngineStatus fe_sfnt_gsub_apply_lookup(const SfntGsubPlan *p, uint16_t index,
                                               FontEngineGlyph *g, uint32_t *count,
                                               uint32_t glyph_capacity)
{
    const unsigned char *b = p->bytes;
    uint32_t lookup, suboffsets;
    uint16_t type, flags, subcount;
    FontEngineStatus s;
    if (index >= p->lookup_count ||
        !range(p->length, p->lookup_list_offset, 2u + (uint32_t)p->lookup_count * 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookup = p->lookup_list_offset + u16(b + p->lookup_list_offset + 2u + (uint32_t)index * 2u);
    if (!range(p->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(b + lookup);
    flags = u16(b + lookup + 2u);
    subcount = u16(b + lookup + 4u);
    /* The supported LTR scan does not implement RTL lookup semantics.
       GDEF filtering is handled when matching glyphs. */
    if ((flags & (uint16_t)~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (subcount > (p->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    suboffsets = lookup + 6u;
    if (type == 6u)
        return fe_sfnt_gsub_apply_context_lookup(p, index, g, count, glyph_capacity);
    if (type == 7u && subcount != 0u) {
        uint32_t first_sub = lookup + u16(b + suboffsets);
        if (!range(p->length, first_sub, 8u) || u16(b + first_sub) != 1u)
            return FONT_ENGINE_INVALID_FONT;
        if (u16(b + first_sub + 2u) == 6u)
            return fe_sfnt_gsub_apply_context_lookup(p, index, g, count, glyph_capacity);
    }
    if (type != 4u && type != 7u)
        return FONT_ENGINE_UNSUPPORTED;
    {
        uint32_t at = 0u;
        while (at < *count) {
            uint32_t removed = 0u;
            s = fe_sfnt_gsub_apply_ligature_lookup_at(p, index, g, count, at, &removed);
            if (s != FONT_ENGINE_OK)
                return s;
            ++at;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_liga(const SfntGsubPlan *plan, FontEngineGlyph *glyphs,
                                             uint32_t glyph_count, uint32_t *out_count,
                                             uint32_t glyph_capacity)
{
    uint16_t i;
    FontEngineStatus s;
    if (plan == 0 || out_count == 0 || (glyph_count != 0u && glyphs == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = glyph_count;
    if (plan->active == 0u)
        return FONT_ENGINE_OK;
    for (i = 0u; i < plan->feature_lookup_count; ++i) {
        s = fe_sfnt_gsub_apply_feature_lookup(plan, plan->lookup_indices[i], glyphs, out_count,
                                               glyph_capacity);
        if (s != FONT_ENGINE_OK)
            return s;
    }
    return FONT_ENGINE_OK;
}
