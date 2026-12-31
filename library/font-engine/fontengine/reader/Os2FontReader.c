#include "fontengine/reader/Os2FontReader.h"
#include "fontengine/reader/Os2OutlineReader.h"

#include <stdlib.h>
#include <string.h>

#define OS2_SIGNATURE_SIZE 20u
#define OS2_METRICS_SIZE 168u
#define OS2_DEFINITION_SIZE 28u
#define OS2_MAX_BYTES (64u * 1024u * 1024u)
#define OS2_MAX_CELLS 65536u
#define OS2_MAX_DIMENSION 4096u
#define OS2_OUTLINE_FLAG 0x0001u
#define OS2_MISSING_SIGNED (-32768)

typedef struct Os2Metrics {
    uint32_t metrics_offset;
    uint32_t definition_offset;
    uint32_t cell_array_offset;
    uint32_t definition_size;
    uint32_t cell_count;
    uint32_t first_character;
    uint32_t last_character;
    uint32_t default_character;
    uint32_t break_character;
    uint32_t code_page;
    uint32_t em_units;
    uint32_t ascent;
    uint32_t descent;
    uint32_t outline_count;
    int32_t cell_width;
    int32_t cell_height;
    int32_t cell_increment;
    int32_t a_space;
    uint32_t b_space;
    int32_t c_space;
    uint16_t cell_size;
    uint16_t definition_flags;
} Os2Metrics;

struct FontEngineOs2View {
    const unsigned char *bytes;
    uint32_t byte_count;
    Os2Metrics metrics;
    uint32_t *outline_glyph_offsets;
    uint32_t *sorted_outline_offsets;
    uint32_t sorted_outline_count;
};

static uint32_t read_le32(const unsigned char *p);

static int compare_offsets(const void *left, const void *right)
{
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : a > b ? 1 : 0;
}

static int build_outline_index(FontEngineOs2View *view)
{
    const Os2Metrics *m = &view->metrics;
    uint32_t i, definition_end;
    if ((m->definition_flags & OS2_OUTLINE_FLAG) == 0u)
        return 1;
    definition_end = m->definition_offset + m->definition_size;
    view->outline_glyph_offsets =
        (uint32_t *)calloc((size_t)m->outline_count, sizeof(*view->outline_glyph_offsets));
    view->sorted_outline_offsets =
        (uint32_t *)malloc((size_t)m->outline_count * sizeof(*view->sorted_outline_offsets));
    if (view->outline_glyph_offsets == 0 || view->sorted_outline_offsets == 0)
        return -1;
    for (i = 0u; i < m->outline_count; ++i) {
        const uint32_t entry = m->cell_array_offset + i * m->cell_size;
        const uint32_t offset = read_le32(view->bytes + entry);
        if (offset != 0u) {
            if (offset < m->cell_array_offset + m->outline_count * m->cell_size || offset >= definition_end)
                return 0;
            view->outline_glyph_offsets[i] = offset;
            view->sorted_outline_offsets[view->sorted_outline_count++] = offset;
        }
    }
    qsort(view->sorted_outline_offsets, view->sorted_outline_count, sizeof(*view->sorted_outline_offsets),
          compare_offsets);
    return 1;
}

static uint16_t read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t read_les16(const unsigned char *p)
{
    return (int16_t)read_le16(p);
}

static uint32_t read_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int marker_offset(const unsigned char *bytes, uint32_t length, uint32_t *out_offset)
{
    uint32_t offset;

    if (length < 17u)
        return 0;
    for (offset = 8u; offset <= 24u && offset + 9u <= length; ++offset) {
        if (memcmp(bytes + offset, "OS/2 FONT", 9u) == 0) {
            *out_offset = offset;
            return 1;
        }
    }
    return 0;
}

static int header_fits(const unsigned char *bytes, uint32_t length, const Os2Metrics *m, uint32_t offset)
{
    uint16_t cell_size;
    uint32_t count;
    uint64_t end;

    if (offset < m->metrics_offset + 136u || offset > length || length - offset < OS2_DEFINITION_SIZE)
        return 0;
    cell_size = read_le16(bytes + offset + 12u);
    if (cell_size != 6u && cell_size != 10u)
        return 0;
    count = (m->definition_flags & OS2_OUTLINE_FLAG) != 0u ? m->outline_count : m->cell_count;
    end = (uint64_t)offset + OS2_DEFINITION_SIZE + (uint64_t)count * cell_size;
    return end <= length;
}

static int parse_metrics(const unsigned char *bytes, uint32_t length, Os2Metrics *m)
{
    uint32_t marker;
    uint32_t metrics_size;
    uint32_t active_count;
    uint32_t candidate;

    if (bytes == 0 || m == 0 || !marker_offset(bytes, length, &marker) ||
        length < OS2_SIGNATURE_SIZE + OS2_METRICS_SIZE + OS2_DEFINITION_SIZE)
        return 0;
    memset(m, 0, sizeof(*m));
    m->metrics_offset = marker >= 8u && marker - 8u <= 16u ? marker + 12u : OS2_SIGNATURE_SIZE;
    if (m->metrics_offset > length || length - m->metrics_offset < OS2_METRICS_SIZE)
        return 0;
    m->first_character = read_le16(bytes + m->metrics_offset + 114u);
    m->last_character = read_le16(bytes + m->metrics_offset + 116u);
    m->default_character = read_le16(bytes + m->metrics_offset + 118u);
    m->break_character = read_le16(bytes + m->metrics_offset + 120u);
    m->code_page = read_le16(bytes + m->metrics_offset + 74u);
    m->em_units = (uint32_t)(read_les16(bytes + m->metrics_offset + 76u) < 0
                                 ? -read_les16(bytes + m->metrics_offset + 76u)
                                 : read_les16(bytes + m->metrics_offset + 76u));
    m->ascent = (uint32_t)(read_les16(bytes + m->metrics_offset + 80u) < 0
                               ? -read_les16(bytes + m->metrics_offset + 80u)
                               : read_les16(bytes + m->metrics_offset + 80u));
    m->descent = (uint32_t)(read_les16(bytes + m->metrics_offset + 82u) < 0
                                ? -read_les16(bytes + m->metrics_offset + 82u)
                                : read_les16(bytes + m->metrics_offset + 82u));
    m->definition_flags = read_le16(bytes + m->metrics_offset + 130u);
    if (m->last_character < m->first_character)
        return 0;
    m->cell_count = m->last_character - m->first_character + 1u;
    if (m->cell_count == 0u || m->cell_count > OS2_MAX_CELLS)
        return 0;
    m->outline_count = m->last_character > 0u ? m->last_character : m->cell_count;
    if (m->outline_count > OS2_MAX_CELLS)
        return 0;

    metrics_size = read_le32(bytes + m->metrics_offset + 4u);
    if (metrics_size < 136u || metrics_size > length - m->metrics_offset - OS2_DEFINITION_SIZE)
        metrics_size = OS2_METRICS_SIZE;
    m->definition_offset = m->metrics_offset + metrics_size;
    if (!header_fits(bytes, length, m, m->definition_offset)) {
        const uint32_t canonical = m->metrics_offset + OS2_METRICS_SIZE;
        if (header_fits(bytes, length, m, canonical)) {
            m->definition_offset = canonical;
        } else {
            const uint32_t start = m->metrics_offset + 136u;
            const uint32_t end = length - OS2_DEFINITION_SIZE < m->metrics_offset + 512u
                                     ? length - OS2_DEFINITION_SIZE
                                     : m->metrics_offset + 512u;
            int found = 0;
            for (candidate = start; candidate <= end; candidate += 2u) {
                if (header_fits(bytes, length, m, candidate)) {
                    m->definition_offset = candidate;
                    found = 1;
                    break;
                }
            }
            if (!found)
                return 0;
        }
    }
    m->definition_size = read_le32(bytes + m->definition_offset + 4u);
    if (m->definition_size == 0u || m->definition_size > length - m->definition_offset)
        m->definition_size = length - m->definition_offset;
    m->cell_size = read_le16(bytes + m->definition_offset + 12u);
    {
        const int16_t cell_width = read_les16(bytes + m->definition_offset + 14u);
        const int16_t cell_height = read_les16(bytes + m->definition_offset + 16u);
        const int16_t cell_increment = read_les16(bytes + m->definition_offset + 18u);
        m->cell_width = cell_width < 0 ? -(int32_t)cell_width : cell_width;
        m->cell_height = cell_height < 0 ? -(int32_t)cell_height : cell_height;
        m->cell_increment = cell_increment < 0 ? -(int32_t)cell_increment : cell_increment;
    }
    m->a_space = read_les16(bytes + m->definition_offset + 20u);
    m->b_space = read_le16(bytes + m->definition_offset + 22u);
    m->c_space = read_les16(bytes + m->definition_offset + 24u);
    if (m->cell_height == 0 || m->cell_height > (int32_t)OS2_MAX_DIMENSION)
        return 0;
    m->cell_array_offset = m->definition_offset + OS2_DEFINITION_SIZE;
    active_count = (m->definition_flags & OS2_OUTLINE_FLAG) != 0u ? m->outline_count : m->cell_count;
    if ((uint64_t)m->cell_array_offset + (uint64_t)active_count * m->cell_size > length)
        return 0;
    return 1;
}

static int bitmap_plausible(const unsigned char *bytes, uint32_t length, const Os2Metrics *m)
{
    uint32_t samples = m->cell_count < 32u ? m->cell_count : 32u;
    uint32_t plausible = 0u;
    uint32_t nonempty = 0u;
    uint32_t index;

    if ((m->definition_flags & OS2_OUTLINE_FLAG) != 0u)
        return 1;
    for (index = 0u; index < samples; ++index) {
        const uint32_t entry = m->cell_array_offset + index * m->cell_size;
        const uint32_t offset = read_le32(bytes + entry);
        int32_t width = read_le16(bytes + entry + (m->cell_size == 6u ? 4u : 6u));
        uint64_t end;
        if (width == 0 || width == 0x8000) {
            width = (int32_t)m->b_space;
            if (width == 0 || width == 0x8000)
                width = m->cell_width > 0 ? m->cell_width : m->cell_increment;
        }
        if (width <= 0)
            continue;
        ++nonempty;
        end = (uint64_t)offset + (uint64_t)((width + 7) / 8) * (uint32_t)m->cell_height;
        if (offset < length && end <= length)
            ++plausible;
    }
    return nonempty != 0u && plausible * 4u >= nonempty * 3u;
}

FontEngineStatus font_engine_open_os2(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineOs2View **out_view)
{
    FontEngineOs2View *view;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u || byte_count > OS2_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEngineOs2View *)malloc(sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    memset(view, 0, sizeof(*view));
    view->bytes = bytes;
    view->byte_count = byte_count;
    if (!parse_metrics(bytes, byte_count, &view->metrics) ||
        !bitmap_plausible(bytes, byte_count, &view->metrics)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    {
        int index_status = build_outline_index(view);
        if (index_status <= 0) {
            free(view->outline_glyph_offsets);
            free(view->sorted_outline_offsets);
            free(view);
            return index_status < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
        }
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_os2(FontEngineOs2View *view)
{
    if (view == 0)
        return;
    free(view->outline_glyph_offsets);
    free(view->sorted_outline_offsets);
    free(view);
}

FontEngineStatus font_engine_os2_info(const FontEngineOs2View *view, FontEngineOs2Info *out_info)
{
    FontEngineOs2Info info;
    const uint32_t name_offset = view != 0 ? view->metrics.metrics_offset + 40u : 0u;
    uint32_t name_length = 0u;

    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.code_page = view->metrics.code_page;
    info.first_character = view->metrics.first_character;
    info.last_character = view->metrics.last_character;
    info.default_character = view->metrics.default_character;
    info.break_character = view->metrics.break_character;
    info.glyph_count = (view->metrics.definition_flags & OS2_OUTLINE_FLAG) != 0u ? view->metrics.outline_count
                                                                                 : view->metrics.cell_count;
    info.em_units = (int32_t)view->metrics.em_units;
    info.ascent = (int32_t)view->metrics.ascent;
    info.descent = (int32_t)view->metrics.descent;
    info.cell_height = view->metrics.cell_height;
    info.default_cell_width = view->metrics.cell_width;
    info.default_advance = view->metrics.cell_increment;
    info.cell_record_size = view->metrics.cell_size;
    info.definition_flags = view->metrics.definition_flags;
    while (name_length < 32u && view->bytes[name_offset + name_length] != 0u)
        ++name_length;
    info.family_length = (uint16_t)name_length;
    memcpy(info.family_raw, view->bytes + name_offset, name_length);
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_os2_glyph(const FontEngineOs2View *view, uint32_t index,
                                              FontEngineOs2GlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required)
{
    const Os2Metrics *m;
    const unsigned char *entry;
    FontEngineOs2GlyphInfo info;
    uint32_t offset;
    uint32_t required;
    int32_t a = 0;
    int32_t b;
    int32_t c = 0;
    int32_t advance;
    uint32_t row;
    uint32_t column;

    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    m = &view->metrics;
    if ((m->definition_flags & OS2_OUTLINE_FLAG) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (index >= m->cell_count)
        return FONT_ENGINE_NOT_FOUND;
    entry = view->bytes + m->cell_array_offset + index * m->cell_size;
    offset = read_le32(entry);
    if (m->cell_size == 6u) {
        b = read_le16(entry + 4u);
        if (b <= 0)
            b = m->cell_width > 0 ? m->cell_width : m->cell_increment;
    } else {
        a = read_les16(entry + 4u);
        b = read_le16(entry + 6u);
        c = read_les16(entry + 8u);
        if (a == OS2_MISSING_SIGNED)
            a = m->a_space == OS2_MISSING_SIGNED ? 0 : m->a_space;
        if (b == 0x8000 || b == 0)
            b = (m->b_space == 0x8000 || m->b_space == 0) ? m->cell_width : (int32_t)m->b_space;
        if (c == OS2_MISSING_SIGNED)
            c = m->c_space == OS2_MISSING_SIGNED ? 0 : m->c_space;
    }
    if (b <= 0)
        b = m->cell_width > 0 ? m->cell_width : 1;
    if (b > (int32_t)OS2_MAX_DIMENSION)
        return FONT_ENGINE_INVALID_FONT;
    advance = a + b + c;
    if (advance <= 0)
        advance = m->cell_increment > 0 ? m->cell_increment : b;
    required = (uint32_t)b * (uint32_t)m->cell_height;
    if (offset >= view->byte_count ||
        (uint64_t)offset + (uint64_t)((b + 7) / 8) * (uint32_t)m->cell_height > view->byte_count)
        return FONT_ENGINE_INVALID_FONT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.codepoint = m->first_character + index;
    info.required_pixel_count = required;
    info.width = b;
    info.height = m->cell_height;
    info.bearing_x = a;
    info.advance = advance > 0 ? advance : b;
    *out_info = info;
    *out_required = required;
    if (pixels == 0 || capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(pixels, 0, required);
    for (row = 0u; row < (uint32_t)m->cell_height; ++row) {
        for (column = 0u; column < (uint32_t)((b + 7) / 8); ++column) {
            const unsigned char value = view->bytes[offset + column * (uint32_t)m->cell_height + row];
            uint32_t bit;
            for (bit = 0u; bit < 8u; ++bit) {
                const uint32_t x = column * 8u + bit;
                if (x >= (uint32_t)b)
                    break;
                if ((value & (0x80u >> bit)) != 0u)
                    pixels[row * (uint32_t)b + x] = 255u;
            }
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_os2_outline(const FontEngineOs2View *view, uint32_t index,
                                                FontEngineOutlineCommand *commands, uint32_t capacity,
                                                uint32_t *out_required, int32_t *out_advance)
{
    const Os2Metrics *m;
    const unsigned char *entry;
    uint32_t offset, end, low, high;
    int32_t a = 0, b = 0, c = 0, advance;
    if (view == 0 || out_required == 0 || out_advance == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    *out_advance = 0;
    m = &view->metrics;
    if ((m->definition_flags & OS2_OUTLINE_FLAG) == 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (index >= m->outline_count)
        return FONT_ENGINE_NOT_FOUND;
    entry = view->bytes + m->cell_array_offset + index * m->cell_size;
    if (m->cell_size == 6u) {
        b = read_le16(entry + 4u);
        if (b == 0 || b == 0x8000)
            b = m->cell_width > 0 ? m->cell_width : m->cell_increment;
    } else {
        a = read_les16(entry + 4u);
        b = read_le16(entry + 6u);
        c = read_les16(entry + 8u);
        if (a == OS2_MISSING_SIGNED)
            a = m->a_space == OS2_MISSING_SIGNED ? 0 : m->a_space;
        if (b == 0 || b == 0x8000)
            b = (m->b_space == 0 || m->b_space == 0x8000) ? m->cell_width : (int32_t)m->b_space;
        if (c == OS2_MISSING_SIGNED)
            c = m->c_space == OS2_MISSING_SIGNED ? 0 : m->c_space;
    }
    if (b <= 0)
        b = m->cell_width > 0 ? m->cell_width : 1;
    advance = a + b + c;
    if (advance <= 0)
        advance = m->cell_increment > 0 ? m->cell_increment : b;
    *out_advance = advance > 0 ? advance : 1;
    offset = view->outline_glyph_offsets[index];
    if (offset == 0u)
        return FONT_ENGINE_OK;
    low = 0u;
    high = view->sorted_outline_count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        if (view->sorted_outline_offsets[middle] <= offset)
            low = middle + 1u;
        else
            high = middle;
    }
    end = low < view->sorted_outline_count ? view->sorted_outline_offsets[low]
                                           : m->definition_offset + m->definition_size;
    if (offset >= end || end > view->byte_count)
        return FONT_ENGINE_INVALID_FONT;
    return font_engine_os2_decode_outline(view->bytes + offset, end - offset, (int32_t)m->ascent,
                                              commands, capacity, out_required);
}
