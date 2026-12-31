#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

typedef struct Type1AfmName {
    uint32_t index, length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
} Type1AfmName;

static int compare_names(const void *left, const void *right)
{
    const Type1AfmName *a = (const Type1AfmName *)left, *b = (const Type1AfmName *)right;
    uint32_t length = a->length < b->length ? a->length : b->length;
    int result = memcmp(a->name, b->name, length);
    return result != 0 ? result : a->length < b->length ? -1 : a->length != b->length;
}

/* A companion is usable only when its PostScript font name matches the outline. */
FontEngineStatus font_engine_type1_prepare_kerning(FontEngine *engine, FontEngineFont *font,
                                                          const FontEngineReaderAbi *reader)
{
    static const uint16_t suffix[] = {'.', 'a', 'f', 'm'};
    FontEngineType1Info type1;
    FontEngineType1GlyphInfo glyph;
    FontEngineAfmInfo afm;
    FontEngineAfmGlyphInfo afm_glyph;
    FontEngineAfmView *view = 0;
    Type1AfmName *names = 0, key;
    uint32_t required = 0u, actual = 0u, i;
    unsigned char *bytes = 0;
    uint32_t *indices = 0, *glyphs = 0;
    FontEngineStatus status;
    if (engine == 0 || font == 0 || reader == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (engine->host.read_sibling_source == 0 || reader->open_afm == 0 || reader->close_afm == 0 ||
        reader->afm_info == 0 || reader->afm_glyph_at == 0 || reader->afm_kerning == 0)
        return FONT_ENGINE_OK;
    status = engine->host.read_sibling_source(engine->host.context, font->source_identity, suffix, 4u, 0, 0u,
                                             &required);
    if ((status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) || required == 0u ||
        required > FONT_ENGINE_MAX_SOURCE_BYTES)
        return FONT_ENGINE_OK;
    bytes = (unsigned char *)malloc(required);
    if (bytes == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = engine->host.read_sibling_source(engine->host.context, font->source_identity, suffix, 4u, bytes,
                                             required, &actual);
    if (status != FONT_ENGINE_OK || actual == 0u || actual > required)
        goto ignore;
    status = reader->open_afm(bytes, actual, &view);
    if (status != FONT_ENGINE_OK)
        goto ignore;
    memset(&type1, 0, sizeof(type1));
    type1.struct_size = (uint32_t)sizeof(type1);
    type1.version = FONT_ENGINE_READER_ABI_VERSION;
    memset(&afm, 0, sizeof(afm));
    afm.struct_size = (uint32_t)sizeof(afm);
    afm.version = FONT_ENGINE_READER_ABI_VERSION;
    if (reader->type1.info(font->type1_view, &type1) != FONT_ENGINE_OK ||
        reader->afm_info(view, &afm) != FONT_ENGINE_OK || type1.name_length == 0u ||
        type1.name_length > sizeof(type1.name) || type1.name_length != afm.font_name_length ||
        memcmp(type1.name, afm.font_name, type1.name_length) != 0 || afm.glyph_count == 0u ||
        afm.glyph_count > 65536u || type1.glyph_count == 0u || type1.glyph_count > 65536u)
        goto ignore;
    names = (Type1AfmName *)calloc(afm.glyph_count, sizeof(*names));
    indices = (uint32_t *)malloc((size_t)type1.glyph_count * sizeof(*indices));
    glyphs = (uint32_t *)malloc((size_t)afm.glyph_count * sizeof(*glyphs));
    if (names == 0 || indices == 0 || glyphs == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto failure;
    }
    for (i = 0u; i < afm.glyph_count; ++i)
        glyphs[i] = (uint32_t)-1;
    for (i = 0u; i < afm.glyph_count; ++i) {
        memset(&afm_glyph, 0, sizeof(afm_glyph));
        afm_glyph.struct_size = (uint32_t)sizeof(afm_glyph);
        afm_glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        if (reader->afm_glyph_at(view, i, &afm_glyph) != FONT_ENGINE_OK ||
            afm_glyph.name_length > sizeof(names[i].name))
            goto ignore;
        names[i].index = i;
        names[i].length = afm_glyph.name_length;
        memcpy(names[i].name, afm_glyph.name, names[i].length);
    }
    qsort(names, afm.glyph_count, sizeof(*names), compare_names);
    for (i = 0u; i < type1.glyph_count; ++i) {
        Type1AfmName *found;
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = (uint32_t)sizeof(glyph);
        glyph.version = FONT_ENGINE_READER_ABI_VERSION;
        if (reader->type1.glyph(font->type1_view, i, &glyph) != FONT_ENGINE_OK ||
            glyph.name_length > sizeof(key.name))
            goto ignore;
        key.length = glyph.name_length;
        memcpy(key.name, glyph.name, key.length);
        found = (Type1AfmName *)bsearch(&key, names, afm.glyph_count, sizeof(*names), compare_names);
        indices[i] = found != 0 ? found->index : (uint32_t)-1;
        if (found != 0)
            glyphs[found->index] = i;
    }
    free(names);
    font->afm_view = view;
    font->type1_afm_bytes = bytes;
    font->type1_afm_indices = indices;
    font->type1_afm_glyphs = glyphs;
    return fe_afm_ligatures_prepare(font, reader);
ignore:
    status = FONT_ENGINE_OK; /* An absent, invalid or unrelated sidecar is optional. */
failure:
    if (view != 0)
        reader->close_afm(view);
    free(names);
    free(indices);
    free(glyphs);
    free(bytes);
    return status;
}
