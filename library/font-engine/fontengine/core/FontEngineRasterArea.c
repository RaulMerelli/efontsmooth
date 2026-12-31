#include "fontengine/core/FontEngineRasterArea.h"
#include "fontengine/core/FontEngineInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static double maximum(double left, double right)
{
    return left > right ? left : right;
}

static double minimum(double left, double right)
{
    return left < right ? left : right;
}

static double clamp_parameter(double value)
{
    if (value < 0.0)
        return 0.0;
    if (value > 1.0)
        return 1.0;
    return value;
}

static void add_left_cover(const FontRasterEdge *edge, double start, double end, double *row_cover)
{
    if (end > start)
        row_cover[0] += (edge->end_y - edge->start_y) * (end - start);
}

static void accumulate_edge_row(const FontRasterEdge *edge, int row, int width, double *row_cover,
                                double *row_area)
{
    double min_y = minimum(edge->start_y, edge->end_y);
    double max_y = maximum(edge->start_y, edge->end_y);
    double dx, dy, top, bottom;
    double t_start, t_end, x_start, x_end, min_x, max_x;
    int first_cell, last_cell, cell;
    dx = edge->end_x - edge->start_x;
    dy = edge->end_y - edge->start_y;
    top = maximum(min_y, (double)row);
    bottom = minimum(max_y, (double)(row + 1));
    if (bottom <= top || dy == 0.0)
        return;
    if (dy > 0.0) {
        t_start = (top - edge->start_y) / dy;
        t_end = (bottom - edge->start_y) / dy;
    } else {
        t_start = (bottom - edge->start_y) / dy;
        t_end = (top - edge->start_y) / dy;
    }
    t_start = clamp_parameter(t_start);
    t_end = clamp_parameter(t_end);
    if (t_end <= t_start)
        return;
    x_start = edge->start_x + dx * t_start;
    x_end = edge->start_x + dx * t_end;
    min_x = minimum(x_start, x_end);
    max_x = maximum(x_start, x_end);
    if (max_x <= 0.0) {
        add_left_cover(edge, t_start, t_end, row_cover);
        return;
    }
    if (min_x < 0.0) {
        double crossing = clamp_parameter((0.0 - edge->start_x) / dx);
        if (dx > 0.0)
            add_left_cover(edge, t_start, minimum(t_end, crossing), row_cover);
        else
            add_left_cover(edge, maximum(t_start, crossing), t_end, row_cover);
    }
    if (min_x >= (double)width)
        return;
    if (dx == 0.0) {
        int column;
        if (x_start < 0.0 || x_start >= (double)width)
            return;
        column = (int)x_start;
        row_cover[column + 1] += dy * (t_end - t_start);
        row_area[column + 1] += 2.0 * (x_start - (double)column) * dy * (t_end - t_start);
        return;
    }
    /* Most flattened glyph edges stay within a single pixel cell. */
    if (min_x > 0.0 && max_x < (double)width) {
        int column = (int)min_x;
        if (min_x > (double)column && max_x < (double)(column + 1)) {
            double segment_dy = dy * (t_end - t_start);
            row_cover[column + 1] += segment_dy;
            row_area[column + 1] += ((x_start - (double)column) + (x_end - (double)column)) * segment_dy;
            return;
        }
    }
    if (min_x <= 0.0)
        first_cell = 0;
    else
        first_cell = (int)min_x;
    if (max_x >= (double)width)
        last_cell = width - 1;
    else {
        last_cell = (int)max_x;
        if (max_x == (double)last_cell)
            --last_cell;
    }
    {
        double first_t = ((double)first_cell - edge->start_x) / dx;
        double step_t = 1.0 / dx;
        for (cell = first_cell; cell <= last_cell; ++cell) {
            double boundary_start = (double)cell;
            double second_t = first_t + step_t;
            double segment_start = maximum(t_start, minimum(first_t, second_t));
            double segment_end = minimum(t_end, maximum(first_t, second_t));
            double first_x, second_x, segment_dy;
            if (segment_end <= segment_start)
                first_t = second_t;
            else {
                first_x = edge->start_x + dx * segment_start - boundary_start;
                second_x = edge->start_x + dx * segment_end - boundary_start;
                segment_dy = dy * (segment_end - segment_start);
                row_cover[cell + 1] += segment_dy;
                row_area[cell + 1] += (first_x + second_x) * segment_dy;
                first_t = second_t;
            }
        }
    }
}

static unsigned char cell_coverage(double winding, double area, int even_odd)
{
    double value = fabs(winding - area * 0.5);
    int scaled;
    if (!even_odd && value >= 1.0)
        return 255u;
    scaled = even_odd ? (int)floor(value * 256.0) : (int)(value * 256.0);
    if (even_odd) {
        scaled %= 512;
        if (scaled > 256)
            scaled = 512 - scaled;
        if (scaled == 256)
            scaled = 255;
    } else if (scaled > 255) {
        scaled = 255;
    }
    if (scaled < 0)
        scaled = 0;
    return (unsigned char)scaled;
}

/* Small glyphs are faster when each edge visits only the rows it crosses.
   Accumulation order within each row stays identical to the row sweep. */
static FontEngineStatus rasterize_small_area(const FontRasterEdge *edges, uint32_t edge_count,
                                                unsigned char *coverage, int width, int height,
                                                int stride, int even_odd, int binary)
{
    double local[1024], *storage = local, *areas;
    size_t row_count = (size_t)width + 1u;
    size_t cells = row_count * (size_t)height;
    uint32_t index;
    int row, column;
    if (cells > sizeof(local) / (2u * sizeof(local[0]))) {
        storage = (double *)malloc(cells * 2u * sizeof(*storage));
        if (storage == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
    }
    memset(storage, 0, cells * 2u * sizeof(*storage));
    areas = storage + cells;
    for (index = 0u; index < edge_count; ++index) {
        const FontRasterEdge *edge = &edges[index];
        double top = maximum(0.0, minimum(edge->start_y, edge->end_y));
        double bottom = minimum((double)height, maximum(edge->start_y, edge->end_y));
        int first, end;
        if (bottom <= top || edge->start_y == edge->end_y)
            continue;
        first = (int)floor(top);
        end = (int)ceil(bottom);
        for (row = first; row < end; ++row)
            accumulate_edge_row(edge, row, width, storage + (size_t)row * row_count,
                                areas + (size_t)row * row_count);
    }
    for (row = 0; row < height; ++row) {
        const double *covers = storage + (size_t)row * row_count;
        const double *row_areas = areas + (size_t)row * row_count;
        double winding = covers[0];
        for (column = 0; column < width; ++column) {
            unsigned char value;
            winding += covers[column + 1];
            value = cell_coverage(winding, row_areas[column + 1], even_odd);
            coverage[(size_t)row * (size_t)stride + (size_t)column] =
                binary ? (value >= 128u ? 255u : 0u) : value;
        }
    }
    if (storage != local)
        free(storage);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_rasterize_area_edges(const FontRasterEdge *edges, uint32_t edge_count,
                                                         unsigned char *coverage, int width, int height,
                                                         int stride, uint32_t option_flags)
{
    double *row_cover, *row_area;
    double local_row_cover[257], local_row_area[257];
    size_t row_count;
    uint32_t edge_index;
    int row, column;
    int rows_are_local = 0;
    int even_odd = (option_flags & FONT_ENGINE_INTERNAL_FILL_EVEN_ODD) != 0u;
    int binary =
        (option_flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)) != 0u;
    if ((edge_count != 0u && edges == 0) || (width != 0 && height != 0 && coverage == 0) || width < 0 ||
        height < 0 || stride < width)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (width == 0 || height == 0 || edge_count == 0u)
        return FONT_ENGINE_OK;
    if (width < 4096 && (size_t)height <= 4096u / ((size_t)width + 1u))
        return rasterize_small_area(edges, edge_count, coverage, width, height, stride, even_odd, binary);
    if ((size_t)width + 1u > ((size_t)-1) / sizeof(*row_cover))
        return FONT_ENGINE_OUT_OF_MEMORY;
    row_count = (size_t)width + 1u;
    if (width <= 256) {
        row_cover = local_row_cover;
        row_area = local_row_area;
        rows_are_local = 1;
    } else {
        row_cover = (double *)malloc(row_count * sizeof(*row_cover));
        row_area = (double *)malloc(row_count * sizeof(*row_area));
        if (row_cover == 0 || row_area == 0) {
            free(row_cover);
            free(row_area);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
    }
    for (row = 0; row < height; ++row) {
        double winding;
        memset(row_cover, 0, row_count * sizeof(*row_cover));
        memset(row_area, 0, row_count * sizeof(*row_area));
        for (edge_index = 0u; edge_index < edge_count; ++edge_index)
            accumulate_edge_row(&edges[edge_index], row, width, row_cover, row_area);
        winding = row_cover[0];
        for (column = 0; column < width; ++column) {
            unsigned char value;
            winding += row_cover[column + 1];
            value = cell_coverage(winding, row_area[column + 1], even_odd);
            coverage[(size_t)row * (size_t)stride + (size_t)column] =
                binary ? (value >= 128u ? 255u : 0u) : value;
        }
    }
    if (!rows_are_local) {
        free(row_cover);
        free(row_area);
    }
    return FONT_ENGINE_OK;
}
