#include "fontengine/core/FontEngineSfntSvg.h"
#include "fontengine/core/FontEngineRasterize.h"

#include <stdlib.h>
#include <string.h>

static double clamp_opacity(double x) { return x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x; }

static void over(unsigned char *dst, const unsigned char *src, double opacity)
{
    unsigned int sa=(unsigned int)(src[3]*clamp_opacity(opacity)+0.5), da=dst[3];
    unsigned int a=sa+(da*(255u-sa)+127u)/255u, c;
    if (!a) { memset(dst,0,4u); return; }
    for (c=0u;c<3u;++c) {
        unsigned int v=src[c]*sa*255u+dst[c]*da*(255u-sa);
        dst[c]=(unsigned char)((v+a*127u)/(a*255u));
    }
    dst[3]=(unsigned char)a;
}

FontEngineStatus fe_ot_svg_render_layers(const OtSvgLayer *layers, uint32_t count, double scale, double px, double py,
                                         int left, int top, uint32_t width, uint32_t height, unsigned char *rgba)
{
    unsigned char *groups[32], *mask = 0;
    double opacity[32];
    int kind[32];
    uint32_t depth=0u, i, bytes=width*height*4u, pixels=width*height;
    FontEngineStatus status=FONT_ENGINE_OK;
    memset(groups,0,sizeof(groups));
    for (i=0u;i<count;++i) {
        const OtSvgLayer *layer=&layers[i];
        unsigned char *target=depth ? groups[depth-1u] : rgba;
        uint32_t j;
        if (layer->operation == 1 || layer->operation == 3 || layer->operation == 4) {
            if (depth >= 32u || (uint64_t)(depth+1u)*bytes > 268435456u) { status=FONT_ENGINE_OUT_OF_MEMORY; break; }
            groups[depth]=(unsigned char *)calloc(bytes,1u);
            if (!groups[depth]) { status=FONT_ENGINE_OUT_OF_MEMORY; break; }
            kind[depth]=layer->operation; opacity[depth++]=layer->opacity;
        } else if (layer->operation == 2) {
            if (!depth || kind[depth-1u] != 1) { status=FONT_ENGINE_INVALID_FONT; break; }
            --depth; target=depth ? groups[depth-1u] : rgba;
            for (j=0u;j<pixels;++j) over(target+j*4u,groups[depth]+j*4u,opacity[depth]);
            free(groups[depth]); groups[depth]=0;
        } else if (layer->operation == 5) {
            unsigned char *clip, *surface;
            if (depth < 2u || kind[depth-1u] != 4 || kind[depth-2u] != 3) {
                status=FONT_ENGINE_INVALID_FONT; break;
            }
            clip=groups[--depth]; groups[depth]=0;
            surface=groups[--depth]; groups[depth]=0;
            target=depth ? groups[depth-1u] : rgba;
            for (j=0u;j<pixels;++j) {
                surface[j*4u+3u]=(unsigned char)((surface[j*4u+3u]*clip[j*4u+3u]+127u)/255u);
                over(target+j*4u,surface+j*4u,1.0);
            }
            free(clip); free(surface);
        } else {
            mask=(unsigned char *)malloc(pixels);
            if (!mask) { status=FONT_ENGINE_OUT_OF_MEMORY; break; }
            if (layer->stroke_width > 0.0)
                status=fe_ot_svg_stroke(layer,scale,px,py,left,top,mask,(int)width,(int)height);
            else
                status=font_engine_rasterize_outline_commands_phase(layer->commands,layer->count,scale,
                           left,top,px,py,mask,(int)width,(int)height,(int)width,
                           layer->even_odd ? FONT_ENGINE_INTERNAL_FILL_EVEN_ODD : 0u);
            if (status == FONT_ENGINE_OK) for (j=0u;j<pixels;++j) {
                unsigned char color[4];
                double x=((double)left+(j%width)+0.5-px)/scale;
                double y=((double)top+(j/width)+0.5-py)/scale;
                if (!mask[j]) continue;
                if (layer->image.rgba) fe_ot_svg_image_sample(layer,x,y,color);
                else fe_ot_svg_paint_sample(&layer->paint,x,y,color);
                color[3]=(unsigned char)(((unsigned int)color[3]*mask[j]+127u)/255u);
                over(target+j*4u,color,layer->opacity);
            }
            free(mask); mask=0;
            if (status != FONT_ENGINE_OK) break;
        }
    }
    while (depth) free(groups[--depth]);
    return status;
}

