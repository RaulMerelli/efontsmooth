#include "fontengine/core/FontEngineMacFondKern.h"
#include "fontengine/core/FontEnginePfmCodepage.h"

#include <stdlib.h>
#include <string.h>

typedef struct FondAssociation {
    uint32_t offset, size, style, family_id, point_size;
    uint32_t resource_index;
    int ambiguous;
} FondAssociation;

static void apply_fond_face(FontEngineCachedFace *face, const FondAssociation *entry,
                            const unsigned char *name, uint32_t name_length)
{
    uint32_t i, script = entry->family_id >= 16384u ? (entry->family_id - 16384u) / 512u + 1u : 0u;
    face->resource_fond_offset = entry->offset;
    face->resource_fond_size = entry->size;
    face->resource_fond_style = entry->style;
    face->resource_fond_family_id = entry->family_id;
    face->resource_fond_point_size = entry->point_size;
    /* A strike's bitmap dimensions are pixels at its nominal point size. */
    face->info.units_per_em = (double)entry->point_size;
    face->info.weight = (entry->style & 1u) != 0u ? 700u : 400u;
    face->info.style =
        (entry->style & 2u) != 0u ? FONT_ENGINE_STYLE_ITALIC : FONT_ENGINE_STYLE_NORMAL;
    face->info.width = (entry->style & 32u) != 0u ? 0.75 : (entry->style & 64u) != 0u ? 1.25 : 1.0;
    if (name_length == 0u)
        return;
    face->resource_fond_symbol = name_length == 6u && memcmp(name, "Symbol", 6u) == 0;
    for (i = 0u; i < name_length; ++i) {
        uint32_t codepoint = script ? font_engine_mac_script_codepoint(script, name[i])
                                    : font_engine_pfm_codepage(77u, name[i]);
        if (codepoint > 0xffffu)
            return;
    }
    for (i = 0u; i < name_length; ++i)
        face->family[i] = (uint16_t)(script ? font_engine_mac_script_codepoint(script, name[i])
                                            : font_engine_pfm_codepage(77u, name[i]));
    face->family_length = (uint16_t)name_length;
}

/* Associate bitmap strikes by the resource IDs in FOND, not by the FOND ID. */
FontEngineStatus font_engine_mac_fond_associate(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       const FontEngineMacResourceForkView *fork,
                                                       uint32_t resource_count,
                                                       FontEngineCachedFace *faces, uint32_t face_count)
{
    FondAssociation *associations = 0;
    FontEngineStatus status = FONT_ENGINE_OK;
    uint32_t i;
    if (reader->mac.open_fond == 0 || reader->mac.close_fond == 0 || reader->mac.fond_info == 0 ||
        reader->mac.fond_association == 0)
        return FONT_ENGINE_OK;
    for (i = 0u; i < resource_count; ++i) {
        FontEngineMacResourceInfo resource;
        FontEngineMacFondView *view = 0;
        FontEngineMacFondInfo info;
        uint32_t j;
        memset(&resource, 0, sizeof(resource));
        resource.struct_size = (uint32_t)sizeof(resource);
        resource.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.resource_fork_entry(fork, i, &resource, 0, 0u, 0, 0u);
        if (status != FONT_ENGINE_OK)
            break;
        if (memcmp(resource.type, "FOND", 4u) != 0)
            continue;
        if (resource.payload_offset > byte_count ||
            resource.payload_size > byte_count - resource.payload_offset) {
            status = FONT_ENGINE_INVALID_FONT;
            break;
        }
        status = reader->mac.open_fond(bytes + resource.payload_offset, resource.payload_size, &view);
        if (status == FONT_ENGINE_INVALID_FONT || status == FONT_ENGINE_UNSUPPORTED) {
            status = FONT_ENGINE_OK;
            continue;
        }
        if (status != FONT_ENGINE_OK)
            break;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.fond_info(view, &info);
        if (status == FONT_ENGINE_OK && associations == 0) {
            associations = (FondAssociation *)calloc(65536u, sizeof(*associations));
            if (associations == 0)
                status = FONT_ENGINE_OUT_OF_MEMORY;
        }
        for (j = 0u; status == FONT_ENGINE_OK && j < info.association_count; ++j) {
            FontEngineMacFondAssociation item;
            FondAssociation *entry;
            memset(&item, 0, sizeof(item));
            item.struct_size = (uint32_t)sizeof(item);
            item.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->mac.fond_association(view, j, &item);
            if (status != FONT_ENGINE_OK || item.point_size == 0u)
                continue;
            entry = &associations[(uint16_t)item.resource_id];
            if (entry->size != 0u && (entry->offset != resource.payload_offset || entry->style != item.style))
                entry->ambiguous = 1;
            entry->offset = resource.payload_offset;
            entry->size = resource.payload_size;
            entry->style = item.style;
            entry->family_id = info.family_id;
            entry->point_size = item.point_size;
            entry->resource_index = i;
        }
        reader->mac.close_fond(view);
        if (status != FONT_ENGINE_OK)
            break;
    }
    if (status == FONT_ENGINE_OK && associations != 0) {
        for (i = 0u; i < face_count; ++i) {
            const FondAssociation *entry = &associations[(uint16_t)faces[i].resource_id];
            if (faces[i].source_kind == FONT_ENGINE_SOURCE_MAC_NFNT && entry->size != 0u &&
                !entry->ambiguous) {
                FontEngineMacResourceInfo resource;
                unsigned char name[256];
                memset(&resource, 0, sizeof(resource));
                resource.struct_size = (uint32_t)sizeof(resource);
                resource.version = FONT_ENGINE_READER_ABI_VERSION;
                status = reader->mac.resource_fork_entry(fork, entry->resource_index, &resource, name,
                                                         sizeof(name), 0, 0u);
                if (status != FONT_ENGINE_OK)
                    break;
                apply_fond_face(&faces[i], entry, name, resource.name_size);
            }
        }
    }
    free(associations);
    return status;
}

static int compare_pairs(const void *left, const void *right)
{
    const FontEngineMacFondKernPair *a = (const FontEngineMacFondKernPair *)left;
    const FontEngineMacFondKernPair *b = (const FontEngineMacFondKernPair *)right;
    if (a->first_code != b->first_code)
        return a->first_code < b->first_code ? -1 : 1;
    return a->second_code < b->second_code ? -1 : (a->second_code > b->second_code ? 1 : 0);
}

FontEngineStatus font_engine_load_mac_fond_kern(FontEngineFont *font,
                                                       const FontEngineCachedFace *cached)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineMacFondView *view = 0;
    FontEngineStatus status;
    uint32_t index;
    if (reader == 0 || reader->mac.open_fond == 0 || reader->mac.close_fond == 0 ||
        reader->mac.fond_kern_entry == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (cached->resource_fond_offset > font->source_byte_count ||
        cached->resource_fond_size > font->source_byte_count - cached->resource_fond_offset)
        return FONT_ENGINE_INVALID_FONT;
    status = reader->mac.open_fond(font->source_bytes + cached->resource_fond_offset,
                                   cached->resource_fond_size, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    for (index = 0u;; ++index) {
        FontEngineMacFondKernInfo info;
        uint32_t count = 0u;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.fond_kern_entry(view, index, &info, 0, 0u, &count);
        if (status == FONT_ENGINE_NOT_FOUND) {
            status = FONT_ENGINE_OK;
            break;
        }
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL)
            break;
        /* Association bits 8-9 describe strike depth, not the QuickDraw style. */
        if (info.style != (cached->resource_fond_style & 0x00ffu) || count == 0u) {
            status = FONT_ENGINE_OK;
            continue;
        }
        font->mac_fond_pairs =
            (FontEngineMacFondKernPair *)malloc((size_t)count * sizeof(*font->mac_fond_pairs));
        if (font->mac_fond_pairs == 0) {
            status = FONT_ENGINE_OUT_OF_MEMORY;
            break;
        }
        status = reader->mac.fond_kern_entry(view, index, &info, font->mac_fond_pairs, count, &count);
        if (status == FONT_ENGINE_OK) {
            font->mac_fond_pair_count = count;
            qsort(font->mac_fond_pairs, count, sizeof(*font->mac_fond_pairs), compare_pairs);
        } else {
            free(font->mac_fond_pairs);
            font->mac_fond_pairs = 0;
        }
        break;
    }
    reader->mac.close_fond(view);
    return status;
}

double font_engine_mac_fond_kern(const FontEngineFont *font, uint32_t first, uint32_t second)
{
    FontEngineMacFondKernPair key;
    const FontEngineMacFondKernPair *pair;
    if (font->mac_fond_pair_count == 0u || first > 255u || second > 255u)
        return 0.0;
    key.first_code = first;
    key.second_code = second;
    key.width_4_12 = 0;
    pair = (const FontEngineMacFondKernPair *)bsearch(
        &key, font->mac_fond_pairs, font->mac_fond_pair_count, sizeof(key), compare_pairs);
    return pair == 0 ? 0.0 : (double)pair->width_4_12 * font->em_size / 4096.0;
}
