#include "fontengine/core/FontEngineSfntSvg.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int image_number(const SvgXmlToken *t, const char *name, double extent, double *value)
{
    char text[96];
    int found = fe_ot_svg_attribute(t, name, text, sizeof(text));
    *value = 0.0;
    return found == 0 || (found == 1 && fe_ot_svg_length(text, extent, value));
}

static int digit(unsigned char c)
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

static unsigned char *image_data(const SvgXmlToken *t, uint32_t *type, uint32_t *length)
{
    const SvgXmlAttribute *a = fe_svg_xml_attribute(t, "href");
    unsigned char *text, *out;
    uint32_t n, i, used = 0u, accum = 0u, bits = 0u, padding = 0u;
    size_t prefix;
    if (!a)
        return 0;
    text = fe_svg_xml_decode(a->value.bytes, a->value.length, &n);
    if (!text)
        return 0;
    if (n >= 22u && memcmp(text, "data:image/png;base64,", 22u) == 0) {
        *type = FONT_ENGINE_IMAGE_PNG;
        prefix = 22u;
    } else if (n >= 23u && memcmp(text, "data:image/jpeg;base64,", 23u) == 0) {
        *type = FONT_ENGINE_IMAGE_JPEG;
        prefix = 23u;
    } else {
        free(text);
        return 0;
    }
    out = (unsigned char *)malloc(n - prefix + 1u);
    if (!out) {
        free(text);
        return 0;
    }
    for (i = (uint32_t)prefix; i < n; ++i) {
        int d;
        if (isspace((unsigned char)text[i]))
            continue;
        if (text[i] == '=') {
            if (++padding > 2u)
                goto fail;
            continue;
        }
        d = digit(text[i]);
        if (d < 0 || padding)
            goto fail;
        accum = (accum << 6) | (uint32_t)d;
        bits += 6u;
        if (bits >= 8u) {
            bits -= 8u;
            out[used++] = (unsigned char)(accum >> bits);
        }
    }
    if (!used || (padding && (bits != padding * 2u || (accum & ((1u << bits) - 1u)) != 0u)) ||
        (!padding && bits != 0u))
        goto fail;
    free(text);
    *length = used;
    return out;
fail:
    free(text);
    free(out);
    return 0;
}

int fe_ot_svg_add_image(const SvgXmlToken *t, const SvgTransform *m, const OtSvgDocument *doc,
                         OtSvgLayer *layer)
{
    double x, y, w, h, sx, sy, ox, oy, iw, ih, l, r, top, bot, d, a, b, c, e, tx, ty;
    double points[4][2];
    char align[96];
    uint32_t type, length, i;
    int found;
    unsigned char *data;
    if (!image_number(t, "x", doc->viewport_width, &x) || !image_number(t, "y", doc->viewport_height, &y) ||
        !image_number(t, "width", doc->viewport_width, &w) ||
        !image_number(t, "height", doc->viewport_height, &h) || w < 0.0 || h < 0.0)
        return 0;
    if (w == 0.0 || h == 0.0)
        return 1;
    data = image_data(t, &type, &length);
    if (!data)
        return 0;
    if (font_engine_image_decode(type, data, length, &layer->image) != FONT_ENGINE_OK) {
        free(data);
        return 0;
    }
    free(data);
    sx = w / layer->image.width;
    sy = h / layer->image.height;
    ox = x;
    oy = y;
    found = fe_ot_svg_attribute(t, "preserveAspectRatio", align, sizeof(align));
    if (found < 0)
        return 0;
    if (!found || strcmp(align, "none") != 0) {
        double scale = found && strstr(align, "slice") ? fmax(sx, sy) : fmin(sx, sy);
        const char *p = found ? align : "xMidYMid";
        ox += (w - layer->image.width * scale) * (strstr(p, "xMin") ? 0.0 : strstr(p, "xMax") ? 1.0 : 0.5);
        oy += (h - layer->image.height * scale) * (strstr(p, "YMin") ? 0.0 : strstr(p, "YMax") ? 1.0 : 0.5);
        sx = sy = scale;
    }
    iw = layer->image.width * sx;
    ih = layer->image.height * sy;
    l = fmax(x, ox);
    r = fmin(x + w, ox + iw);
    top = fmax(y, oy);
    bot = fmin(y + h, oy + ih);
    a = m->v[0] * sx;
    b = m->v[1] * sx;
    c = m->v[2] * sy;
    e = m->v[3] * sy;
    tx = m->v[0] * ox + m->v[2] * oy + m->v[4];
    ty = m->v[1] * ox + m->v[3] * oy + m->v[5];
    d = a * e - b * c;
    if (!(fabs(d) > 1.0e-20))
        return 0;
    layer->image_inverse[0] = e / d;
    layer->image_inverse[1] = -b / d;
    layer->image_inverse[2] = -c / d;
    layer->image_inverse[3] = a / d;
    layer->image_inverse[4] = (-e * tx + c * ty) / d;
    layer->image_inverse[5] = (b * tx - a * ty) / d;
    points[0][0] = l;
    points[0][1] = top;
    points[1][0] = r;
    points[1][1] = top;
    points[2][0] = r;
    points[2][1] = bot;
    points[3][0] = l;
    points[3][1] = bot;
    layer->commands = (FontEngineOutlineCommand *)calloc(5u, sizeof(*layer->commands));
    if (!layer->commands)
        return 0;
    layer->count = 5u;
    for (i = 0u; i < 4u; ++i) {
        double px = points[i][0], py = points[i][1];
        layer->commands[i].opcode = i ? FONT_ENGINE_OUTLINE_LINE : FONT_ENGINE_OUTLINE_MOVE;
        layer->commands[i].x1 = m->v[0] * px + m->v[2] * py + m->v[4];
        layer->commands[i].y1 = -(m->v[1] * px + m->v[3] * py + m->v[5]);
    }
    layer->commands[4].opcode = FONT_ENGINE_OUTLINE_CLOSE;
    return 1;
}

void fe_ot_svg_image_sample(const OtSvgLayer *layer, double x, double y, unsigned char rgba[4])
{
    const double *m = layer->image_inverse;
    const FontEngineImage *im = &layer->image;
    double u = m[0] * x + m[2] * y + m[4] - 0.5, v = m[1] * x + m[3] * y + m[5] - 0.5;
    double sums[4] = {0, 0, 0, 0};
    int ix, iy, dx, dy, k;
    if (!(u >= -1.0 && v >= -1.0 && u <= im->width && v <= im->height)) {
        memset(rgba, 0, 4u);
        return;
    }
    ix = (int)floor(u);
    iy = (int)floor(v);
    for (dy = 0; dy < 2; ++dy)
        for (dx = 0; dx < 2; ++dx) {
            int xx = ix + dx, yy = iy + dy;
            double weight = (dx ? u - ix : 1.0 - (u - ix)) * (dy ? v - iy : 1.0 - (v - iy));
            const unsigned char *p;
            if (xx < 0)
                xx = 0;
            if (yy < 0)
                yy = 0;
            if ((uint32_t)xx >= im->width)
                xx = (int)im->width - 1;
            if ((uint32_t)yy >= im->height)
                yy = (int)im->height - 1;
            p = im->rgba + ((size_t)yy * im->width + (unsigned int)xx) * 4u;
            for (k = 0; k < 3; ++k)
                sums[k] += weight * p[k] * p[3];
            sums[3] += weight * p[3];
        }
    for (k = 0; k < 3; ++k)
        rgba[k] = sums[3] > 0.0 ? (unsigned char)(sums[k] / sums[3] + 0.5) : 0u;
    rgba[3] = (unsigned char)(sums[3] + 0.5);
}
