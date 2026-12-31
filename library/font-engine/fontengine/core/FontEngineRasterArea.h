#ifndef FONT_ENGINE_RASTER_AREA_H
#define FONT_ENGINE_RASTER_AREA_H

#include "fontengine/abi/FontEngineAbi.h"

typedef struct FontRasterEdge {
    double start_x;
    double start_y;
    double end_x;
    double end_y;
    int winding;
} FontRasterEdge;

FontEngineStatus font_engine_rasterize_exact_fill(const FontRasterEdge *edges, uint32_t edge_count,
                                                         unsigned char *coverage, int width, int height,
                                                         int stride, uint32_t option_flags);
FontEngineStatus font_engine_rasterize_exact_intersection(
    const FontRasterEdge *edges, uint32_t edge_count, const uint32_t *ends, const uint32_t *even_odd,
    uint32_t group_count, unsigned char *coverage, int width, int height, int stride, uint32_t option_flags);

FontEngineStatus font_engine_rasterize_scanline_edges(const FontRasterEdge *edges,
                                                             uint32_t edge_count, unsigned char *coverage,
                                                             int width, int height, int stride,
                                                             double sample_offset);

#define FONT_ENGINE_INTERNAL_LCD 0x08000000u
#define FONT_ENGINE_INTERNAL_LCD_SYMMETRIC 0x04000000u
#define FONT_ENGINE_INTERNAL_LCD_BGR 0x02000000u
#define FONT_ENGINE_INTERNAL_LCD_MASK                                                                    \
    (FONT_ENGINE_INTERNAL_LCD | FONT_ENGINE_INTERNAL_LCD_SYMMETRIC | FONT_ENGINE_INTERNAL_LCD_BGR)

FontEngineStatus font_engine_rasterize_lcd_edges(const FontRasterEdge *edges, uint32_t edge_count,
                                                        unsigned char *rgb, int width, int height, int stride,
                                                        int symmetric, int bgr);

FontEngineStatus font_engine_rasterize_area_edges(const FontRasterEdge *edges, uint32_t edge_count,
                                                         unsigned char *coverage, int width, int height,
                                                         int stride, uint32_t option_flags);
FontEngineStatus font_engine_rasterize_area_edges_with_tt_scan(
    const FontRasterEdge *edges, uint32_t edge_count, unsigned char *coverage, int width, int height,
    int stride, uint32_t option_flags, uint16_t scan_control, uint16_t scan_type, double ppem);
FontEngineStatus font_engine_rasterize_outline_commands_with_tt_scan(
    const FontEngineOutlineCommand *commands, uint32_t command_count, int origin_x, int origin_y,
    double subpixel_x, double subpixel_y, unsigned char *coverage, int width, int height, int stride,
    uint32_t option_flags, uint16_t scan_control, uint16_t scan_type, double ppem);

#endif
