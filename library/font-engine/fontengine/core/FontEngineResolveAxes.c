#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

#define AXIS_TAG(a,b,c,d) ((uint32_t)(a)<<24 | (uint32_t)(b)<<16 | (uint32_t)(c)<<8 | (uint32_t)(d))

static const uint32_t axis_tags[FE_AXIS_COUNT] = {
    AXIS_TAG('w','g','h','t'), AXIS_TAG('w','d','t','h'), AXIS_TAG('i','t','a','l'),
    AXIS_TAG('s','l','n','t'), AXIS_TAG('o','p','s','z')
};

static uint16_t axis_u16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] << 8 | p[1]);
}

static double axis_fixed(const unsigned char *p)
{
    uint32_t n = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    return (double)(int32_t)n / 65536.0;
}

static int has_layout_variations(const FontEngineSfntView *view, uint32_t tag)
{
    const SfntTable *table = fe_sfnt_directory_find(&view->directory, tag);
    const unsigned char *p;
    if (table == 0 || table->length < 14u) return 0;
    p = view->directory.bytes + table->offset;
    return axis_u16(p) == 1u && axis_u16(p + 2) == 1u &&
           (p[10] != 0u || p[11] != 0u || p[12] != 0u || p[13] != 0u);
}

static int has_variation_store(const FontEngineSfntView *view, uint32_t tag, uint32_t offset)
{
    const SfntTable *table = fe_sfnt_directory_find(&view->directory, tag);
    const unsigned char *p;
    if (table == 0 || offset > table->length || table->length - offset < 4u) return 0;
    p = view->directory.bytes + table->offset;
    if (tag == AXIS_TAG('G','D','E','F') && (axis_u16(p) != 1u || axis_u16(p + 2) < 3u)) return 0;
    if (tag == AXIS_TAG('C','O','L','R') && axis_u16(p) != 1u) return 0;
    p += offset;
    return p[0] != 0u || p[1] != 0u || p[2] != 0u || p[3] != 0u;
}

void font_engine_read_axis_ranges(const FontEngineSfntView *view, FontEngineAxisRanges *ranges)
{
    const SfntTable *table;
    const unsigned char *p;
    uint32_t offset, count, size, i, j;
    if (view == 0 || ranges == 0) return;
    /* A bare fvar can describe metadata without any variable data. Layout can
       also vary independently of outlines and metrics. */
    if (fe_sfnt_directory_find(&view->directory, AXIS_TAG('g','v','a','r')) == 0 &&
        fe_sfnt_directory_find(&view->directory, AXIS_TAG('C','F','F','2')) == 0 &&
        fe_sfnt_directory_find(&view->directory, AXIS_TAG('H','V','A','R')) == 0 &&
        fe_sfnt_directory_find(&view->directory, AXIS_TAG('V','V','A','R')) == 0 &&
        fe_sfnt_directory_find(&view->directory, AXIS_TAG('M','V','A','R')) == 0 &&
        !has_layout_variations(view, AXIS_TAG('G','S','U','B')) &&
        !has_layout_variations(view, AXIS_TAG('G','P','O','S')) &&
        !has_variation_store(view, AXIS_TAG('G','D','E','F'), 14u) &&
        !has_variation_store(view, AXIS_TAG('C','O','L','R'), 30u))
        return;
    table = fe_sfnt_directory_find(&view->directory, AXIS_TAG('f','v','a','r'));
    if (table == 0 || table->length < 16u) return;
    p = view->directory.bytes + table->offset;
    offset = axis_u16(p + 4); count = axis_u16(p + 8); size = axis_u16(p + 10);
    if (offset < 16u || offset > table->length || size < 20u || count > (table->length - offset) / size) return;
    for (i = 0u; i < count; ++i) {
        const unsigned char *record = p + offset + i * size;
        uint32_t tag = (uint32_t)axis_u16(record) << 16 | axis_u16(record + 2);
        for (j = 0u; j < FE_AXIS_COUNT; ++j) {
            FontEngineAxisRange *range = &ranges->axis[j];
            double lo, normal, hi;
            if (tag != axis_tags[j]) continue;
            lo = axis_fixed(record + 4); normal = axis_fixed(record + 8); hi = axis_fixed(record + 12);
            if (lo <= normal && normal <= hi) {
                range->minimum = lo; range->normal = normal; range->maximum = hi; range->present = 1;
            }
        }
    }
}

static void add_axis(FontEngineVariationAxis *axes, uint32_t *count, const FontEngineAxisRanges *ranges,
                     uint32_t index, double value)
{
    const FontEngineAxisRange *range = &ranges->axis[index];
    uint32_t i;
    if (!range->present || *count >= 256u) return;
    for (i = 0u; i < *count; ++i) if (axes[i].tag == axis_tags[index]) return;
    if (value < range->minimum) value = range->minimum;
    if (value > range->maximum) value = range->maximum;
    if (value == range->normal) return;
    axes[*count].tag = axis_tags[index]; axes[*count].value = value; ++*count;
}

FontEngineStatus font_engine_resolve_axes(FontEngineFont *font, const FontEngineFontRequest *request,
    const FontEngineReaderAbi *reader)
{
    FontEngineAxisRanges parsed = {{{0.0, 0.0, 0.0, 0}}};
    const FontEngineAxisRanges *ranges = &parsed;
    FontEngineVariationAxis axes[256];
    uint32_t count = request->variation_axis_count, i;
    double angle = request->style == FONT_ENGINE_STYLE_OBLIQUE ? request->oblique_angle_degrees : 14.0;
    int explicit_style = 0;
    if (reader->sfnt_set_variation_axes == 0) return count ? FONT_ENGINE_UNSUPPORTED : FONT_ENGINE_OK;
    font_engine_read_axis_ranges(font->sfnt_view, &parsed);
    for (i = 0u; i < count; ++i) {
        axes[i] = request->variation_axes[i];
        if (axes[i].tag == axis_tags[FE_AXIS_ITALIC] || axes[i].tag == axis_tags[FE_AXIS_SLANT]) explicit_style = 1;
    }
    /* The selected values also respect any caller supplied face ranges. */
    add_axis(axes, &count, ranges, FE_AXIS_WEIGHT, font->face_info.weight);
    add_axis(axes, &count, ranges, FE_AXIS_WIDTH, font->face_info.width * 100.0);
    if (request->struct_size >= offsetof(FontEngineFontRequest, snf_bitmap_format) && request->point_size > 0.0)
        add_axis(axes, &count, ranges, FE_AXIS_OPTICAL, request->point_size);
    if (!explicit_style && font->synthetic_slant == 0.0) {
        if (request->style == FONT_ENGINE_STYLE_ITALIC && ranges->axis[FE_AXIS_ITALIC].present)
            add_axis(axes, &count, ranges, FE_AXIS_ITALIC, 1.0);
        else if (ranges->axis[FE_AXIS_SLANT].present)
            add_axis(axes, &count, ranges, FE_AXIS_SLANT, request->style == FONT_ENGINE_STYLE_NORMAL ? 0.0 : -angle);
        else if (ranges->axis[FE_AXIS_ITALIC].present && request->style == FONT_ENGINE_STYLE_NORMAL)
            add_axis(axes, &count, ranges, FE_AXIS_ITALIC, 0.0);
    }
    font->has_sfnt_variation = count != 0u;
    return reader->sfnt_set_variation_axes(font->sfnt_view, count ? axes : 0, count);
}
