#ifndef FE_PSF_FONT_READER_INTERNAL_H
#define FE_PSF_FONT_READER_INTERNAL_H

#include "fontengine/reader/PsfFontReader.h"

typedef struct PsfGlyph {
    uint32_t codepoint;
    uint32_t offset;
} PsfGlyph;

typedef struct PsfSequence {
    uint32_t first_codepoint;
    uint32_t glyph_index;
    uint32_t scalar_offset;
    uint32_t scalar_count;
} PsfSequence;

struct FontEnginePsfView {
    const unsigned char *bytes;
    uint32_t byte_count;
    PsfGlyph *glyphs;
    uint32_t glyph_count;
    uint32_t glyph_map_count;
    uint32_t glyph_map_capacity;
    PsfSequence *sequences;
    uint32_t sequence_count;
    uint32_t sequence_capacity;
    uint32_t *sequence_scalars;
    uint32_t sequence_scalar_count;
    uint32_t sequence_scalar_capacity;
    uint32_t version_number;
    uint32_t has_unicode_table;
    uint32_t has_sequences;
    uint32_t bytes_per_glyph;
    uint32_t header_size;
    uint32_t row_bytes;
    uint32_t width;
    uint32_t height;
};

FontEngineStatus font_engine_psf_read_unicode_table(FontEnginePsfView *view, uint32_t offset,
                                                           int psf1);
FontEngineStatus font_engine_psf_add_identity_mappings(FontEnginePsfView *view);
void font_engine_psf_sort_unicode(FontEnginePsfView *view);

#endif
