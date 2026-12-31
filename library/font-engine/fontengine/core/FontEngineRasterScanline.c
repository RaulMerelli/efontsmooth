#include "fontengine/core/FontEngineRasterArea.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct RasterCrossing {
    double x;
    int winding;
} RasterCrossing;

static int compare_crossings(const void *left, const void *right)
{
    const RasterCrossing *a = (const RasterCrossing *)left;
    const RasterCrossing *b = (const RasterCrossing *)right;
    return a->x < b->x ? -1 : a->x > b->x ? 1 : 0;
}

/* Integrate horizontal coverage on one scanline per physical pixel row. */
FontEngineStatus font_engine_rasterize_scanline_edges(const FontRasterEdge *edges,
                                                             uint32_t edge_count, unsigned char *coverage,
                                                             int width, int height, int stride,
                                                             double sample_offset)
{
    RasterCrossing local[64], *crossings = local;
    double local_row[257], *row = local_row;
    uint32_t i;
    int y, x;
    if ((edge_count != 0u && edges == 0) || width < 0 || height < 0 || stride < width ||
        (width != 0 && height != 0 && coverage == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (width == 0 || height == 0 || edge_count == 0u)
        return FONT_ENGINE_OK;
    if ((size_t)edge_count > (size_t)-1 / sizeof(*crossings) || (size_t)width > (size_t)-1 / sizeof(*row))
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (edge_count > 64u)
        crossings = (RasterCrossing *)malloc((size_t)edge_count * sizeof(*crossings));
    if (width > 257)
        row = (double *)malloc((size_t)width * sizeof(*row));
    if (crossings == 0 || row == 0) {
        if (crossings != local)
            free(crossings);
        if (row != local_row)
            free(row);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (y = 0; y < height; ++y) {
        uint32_t count = 0u;
        int winding = 0;
        double start = 0.0, scan = (double)y + sample_offset;
        memset(row, 0, (size_t)width * sizeof(*row));
        for (i = 0u; i < edge_count; ++i) {
            double a = edges[i].start_y, b = edges[i].end_y;
            if ((a <= scan && scan < b) || (b <= scan && scan < a)) {
                crossings[count].x =
                    edges[i].start_x + (scan - a) * (edges[i].end_x - edges[i].start_x) / (b - a);
                crossings[count++].winding = edges[i].winding;
            }
        }
        qsort(crossings, count, sizeof(*crossings), compare_crossings);
        for (i = 0u; i < count; ++i) {
            int previous = winding;
            double end = crossings[i].x;
            winding += crossings[i].winding;
            if (previous == 0 && winding != 0)
                start = end;
            else if (previous != 0 && winding == 0) {
                double left = start < 0.0 ? 0.0 : start;
                double right = end > width ? (double)width : end;
                if (right <= left)
                    continue;
                for (x = (int)left; x < width && (double)x < right; ++x) {
                    double lo = left > x ? left : (double)x;
                    double hi = right < x + 1.0 ? right : x + 1.0;
                    row[x] += hi - lo;
                }
            }
        }
        for (x = 0; x < width; ++x)
            coverage[(size_t)y * (size_t)stride + (size_t)x] =
                (unsigned char)(row[x] >= 1.0 ? 255 : (int)(row[x] * 255.0 + 0.5));
    }
    if (crossings != local)
        free(crossings);
    if (row != local_row)
        free(row);
    return FONT_ENGINE_OK;
}

/* Each channel averages six horizontal sample centers in a displaced pixel-wide
 * box. Symmetric coverage weights the five vertical sample rows. */
static int lcd_sample_index(double x, int width, int right_edge)
{
    if (x <= -1.0 / 3.0)
        return -2;
    if (x >= (double)width + 1.0 / 3.0)
        return width * 6 + 2;
    /* Include a sample exactly on either boundary of the filled span. */
    return right_edge ? (int)floor(x * 6.0 - 0.5) + 1 : (int)ceil(x * 6.0 - 0.5);
}

static void lcd_accumulate_span(unsigned char *counts, int width, double left, double right, int weight)
{
    int first = lcd_sample_index(left, width, 0), end = lcd_sample_index(right, width, 1);
    int x, channel, first_x, end_x;
    if (right <= left)
        return;
    if (end <= first)
        return;
    first_x = first > 7 ? (first - 7) / 6 : 0;
    end_x = (end + 7) / 6;
    if (end_x > width)
        end_x = width;
    for (x = first_x; x < end_x; ++x) {
        for (channel = 0; channel < 3; ++channel) {
            int lo = 6 * x - 2 + 2 * channel, hi = lo + 6;
            if (lo < first)
                lo = first;
            if (hi > end)
                hi = end;
            if (hi > lo)
                counts[x * 3 + channel] = (unsigned char)(counts[x * 3 + channel] + (hi - lo) * weight);
        }
    }
}

FontEngineStatus font_engine_rasterize_lcd_edges(const FontRasterEdge *edges, uint32_t edge_count,
                                                        unsigned char *rgb, int width, int height, int stride,
                                                        int symmetric, int bgr)
{
    RasterCrossing local[64], *crossings = local;
    unsigned char local_counts[384], *counts = local_counts;
    uint32_t i;
    /* Five vertical rows with a symmetric window, normalized to 36. */
    static const int symmetric_weights[5] = {4, 9, 10, 9, 4};
    int x, y, subrow, rows = symmetric ? 5 : 1, denominator = symmetric ? 216 : 6;
    if ((edge_count != 0u && edges == 0) || width < 0 || width > 10922 || height < 0 || stride < width * 3 ||
        (width != 0 && height != 0 && rgb == 0) ||
        (height != 0 && (size_t)stride > (size_t)-1 / (size_t)height))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (width == 0 || height == 0)
        return FONT_ENGINE_OK;
    if ((size_t)edge_count > (size_t)-1 / sizeof(*crossings))
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (edge_count > 64u)
        crossings = (RasterCrossing *)malloc((size_t)edge_count * sizeof(*crossings));
    if (width * 3 > (int)sizeof(local_counts))
        counts = (unsigned char *)malloc((size_t)width * 3u);
    if (crossings == 0 || counts == 0) {
        if (crossings != local)
            free(crossings);
        if (counts != local_counts)
            free(counts);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (y = 0; y < height; ++y) {
        memset(counts, 0, (size_t)width * 3u);
        for (subrow = 0; subrow < rows; ++subrow) {
            double scan = (double)y + ((double)subrow + 0.5) / rows, start = 0.0;
            uint32_t count = 0u;
            int winding = 0;
            for (i = 0u; i < edge_count; ++i) {
                double a = edges[i].start_y, b = edges[i].end_y;
                if ((a <= scan && scan < b) || (b <= scan && scan < a)) {
                    crossings[count].x =
                        edges[i].start_x + (scan - a) * (edges[i].end_x - edges[i].start_x) / (b - a);
                    crossings[count++].winding = edges[i].winding;
                }
            }
            qsort(crossings, count, sizeof(*crossings), compare_crossings);
            /* Coincident crossings form one boundary. Applying them together
             * avoids counting a sample twice at a shared contour edge. */
            for (i = 0u; i < count;) {
                int previous = winding;
                double boundary = crossings[i].x;
                do {
                    winding += crossings[i++].winding;
                } while (i < count && crossings[i].x == boundary);
                if (previous == 0 && winding != 0)
                    start = boundary;
                else if (previous != 0 && winding == 0)
                    lcd_accumulate_span(counts, width, start, boundary, symmetric ? symmetric_weights[subrow] : 1);
            }
        }
        for (x = 0; x < width; ++x) {
            int channel;
            for (channel = 0; channel < 3; ++channel) {
                int destination = bgr ? 2 - channel : channel;
                rgb[(size_t)y * (size_t)stride + (size_t)x * 3u + (size_t)destination] =
                    (unsigned char)((counts[x * 3 + channel] * 255 + denominator / 2) / denominator);
            }
        }
    }
    if (crossings != local)
        free(crossings);
    if (counts != local_counts)
        free(counts);
    return FONT_ENGINE_OK;
}
