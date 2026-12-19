/* export.c -- fonts, a software rasteriser for PNG, and SVG. Both draw
 * through the same painter as the screen. */
#include "export.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "third_party/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* ---- finding fonts ------------------------------------------------------------- */

static const char *const LINUX_FONTS[3][8] = {
    { "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
      "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf", NULL },
    { "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
      "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
      "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf", "/System/Library/Fonts/Supplemental/Arial Bold.ttf", NULL },
    { "/usr/share/fonts/truetype/dejavu/DejaVuSans-Oblique.ttf", "/usr/share/fonts/TTF/DejaVuSans-Oblique.ttf", "/usr/share/fonts/dejavu/DejaVuSans-Oblique.ttf",
      "/usr/share/fonts/truetype/noto/NotoSans-Italic.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf",
      "/usr/share/fonts/liberation-sans/LiberationSans-Italic.ttf", "/System/Library/Fonts/Supplemental/Arial Italic.ttf", NULL },
};
static const char *const WIN_FONTS[3][3] = {
    { "segoeui.ttf", "arial.ttf", NULL }, { "segoeuib.ttf", "arialbd.ttf", NULL }, { "segoeuii.ttf", "ariali.ttf", NULL },
};

static const char *const BUNDLED[3] = { "sans.ttf", "sans-bold.ttf", "sans-italic.ttf" };

int fonts_load(fontset *f) {
    memset(f, 0, sizeof *f);
    static const char *const ENV[3] = { "HXUML_FONT", "HXUML_FONT_BOLD", "HXUML_FONT_ITALIC" };
    char *dir = exe_dir();
    for (int k = 0; k < 3; k++) {
        const char *env = getenv(ENV[k]);
        if (env && *env && (f->ttf[k] = (unsigned char *)read_file(env, &f->size[k]))) { f->path[k] = xstrdup(env); continue; }
        if (dir) {
            char *p = xprintf("%s/fonts/%s", dir, BUNDLED[k]);
            if ((f->ttf[k] = (unsigned char *)read_file(p, &f->size[k]))) { f->path[k] = p; continue; }
            free(p);
        }
#ifdef _WIN32
        const char *windir = getenv("WINDIR");
        for (int i = 0; WIN_FONTS[k][i] && !f->ttf[k]; i++) {
            char *p = xprintf("%s\\Fonts\\%s", windir ? windir : "C:\\Windows", WIN_FONTS[k][i]);
            if ((f->ttf[k] = (unsigned char *)read_file(p, &f->size[k]))) f->path[k] = p; else free(p);
        }
#else
        (void)WIN_FONTS;
#endif
        for (int i = 0; LINUX_FONTS[k][i] && !f->ttf[k]; i++)
            if ((f->ttf[k] = (unsigned char *)read_file(LINUX_FONTS[k][i], &f->size[k]))) f->path[k] = xstrdup(LINUX_FONTS[k][i]);
    }
    free(dir);
    return f->ttf[0] ? 0 : -1;
}

void fonts_free(fontset *f) {
    for (int k = 0; k < 3; k++) { free(f->ttf[k]); free(f->path[k]); }
    memset(f, 0, sizeof *f);
}

/* ---- fonts through stb_truetype --------------------------------------------------- */

struct rfonts {
    stbtt_fontinfo info[3];
    int            have[3];
    char           family[64];   /* the regular font's family name, for SVG */
};

/* The font's family name (name table entry 1, Windows Unicode English),
 * reduced to plain ASCII so it is safe inside an SVG attribute. */
static void font_family(const stbtt_fontinfo *f, char *out, size_t n) {
    int len = 0;
    const char *s = stbtt_GetFontNameString(f, &len, STBTT_PLATFORM_ID_MICROSOFT, STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH, 1);
    size_t o = 0;
    for (int i = 0; s && i + 1 < len && o + 1 < n; i += 2) {
        unsigned c = ((unsigned char)s[i] << 8) | (unsigned char)s[i + 1];
        if (c >= 0x20 && c < 0x7F && c != '"' && c != '&' && c != '<' && c != '>' && c != ',') out[o++] = (char)c;
    }
    out[o] = 0;
}

rfonts *rfonts_new(const fontset *f) {
    if (!f || !f->ttf[0]) return NULL;
    rfonts *r = xcalloc(1, sizeof *r);
    for (int k = 0; k < 3; k++)
        if (f->ttf[k]) r->have[k] = stbtt_InitFont(&r->info[k], f->ttf[k], stbtt_GetFontOffsetForIndex(f->ttf[k], 0));
    if (!r->have[0]) { free(r); return NULL; }
    font_family(&r->info[0], r->family, sizeof r->family);
    return r;
}

void rfonts_free(rfonts *r) { free(r); }

static int pick(const rfonts *r, int style) {
    if ((style & TS_BOLD) && r->have[1]) return 1;
    if ((style & TS_ITALIC) && r->have[2]) return 2;
    return 0;
}

static int utf8_next(const char **s, const char *end) {
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p++, n = 0;
    if (c < 0x80) n = 0;
    else if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; }
    else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; }
    else if ((c & 0xF8) == 0xF0) { c &= 0x07; n = 3; }
    else { *s = (const char *)p; return 0xFFFD; }
    for (int i = 0; i < n; i++) {
        if ((const char *)p >= end || (*p & 0xC0) != 0x80) { *s = (const char *)p; return 0xFFFD; }
        c = (c << 6) | (*p++ & 0x3F);
    }
    *s = (const char *)p;
    return c;
}

float rfonts_measure(void *ctx, const char *s, int bytes, float size, int style) {
    rfonts *r = ctx;
    if (bytes < 0) bytes = (int)strlen(s);
    if (!r) return size * 0.56f * (float)bytes;
    const stbtt_fontinfo *f = &r->info[pick(r, style)];
    float scale = stbtt_ScaleForMappingEmToPixels(f, size);
    const char *p = s, *end = s + bytes;
    float x = 0;
    int prev = 0;
    while (p < end) {
        int c = utf8_next(&p, end), adv, lsb;
        if (prev) x += scale * (float)stbtt_GetCodepointKernAdvance(f, prev, c);
        stbtt_GetCodepointHMetrics(f, c, &adv, &lsb);
        x += scale * (float)adv;
        prev = c;
    }
    if ((style & TS_BOLD) && !r->have[1]) x += 0.05f * size * (float)bytes * 0.2f;
    return x;
}

/* ---- the rasteriser ----------------------------------------------------------------
 * Signed-area accumulation (as font-rs does it): every edge adds the area
 * it covers to a buffer, a running sum along each row gives the coverage.
 * One shape at a time, in the box it covers. */

typedef struct {
    uint32_t *px;
    int       w, h;
    float     scale, ox, oy;       /* pixel = (unit - o) * scale */
    rfonts   *fonts;
    float    *acc;                 /* (w + 2) * h */
    int       bx0, by0, bx1, by1;  /* the box touched since the last composite */
} raster;

static void acc_reset_box(raster *r) { r->bx0 = r->w; r->by0 = r->h; r->bx1 = 0; r->by1 = 0; }

static void acc_line(raster *r, float x0, float y0, float x1, float y1) {
    if (y0 == y1) return;
    float dir = 1;
    if (y0 > y1) { dir = -1; float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    float W = (float)r->w;
    float dxdy = (x1 - x0) / (y1 - y0);
    float x = x0;
    if (y0 < 0) { x -= y0 * dxdy; y0 = 0; }
    if (y1 > (float)r->h) y1 = (float)r->h;
    if (y0 >= y1) return;
    int stride = r->w + 2;
    int ys = (int)y0, ye = (int)ceilf(y1);
    if (ys < r->by0) r->by0 = ys;
    if (ye > r->by1) r->by1 = ye;
    r->bx0 = 0; r->bx1 = r->w;
    for (int y = ys; y < ye; y++) {
        float *row = r->acc + (size_t)y * (size_t)stride;
        float dy = fminf((float)y + 1, y1) - fmaxf((float)y, y0);
        float xnext = x + dxdy * dy;
        float d = dy * dir;
        float xa = x < xnext ? x : xnext, xb = x < xnext ? xnext : x;
        if (xa < 0) xa = 0;
        if (xb < 0) xb = 0;
        if (xa > W) xa = W;
        if (xb > W) xb = W;
        float xaf = floorf(xa);
        int xai = (int)xaf;
        float xbc = ceilf(xb);
        int xbi = (int)xbc;
        if (xbi <= xai + 1) {
            float xmf = 0.5f * (xa + xb) - xaf;
            row[xai] += d - d * xmf;
            row[xai + 1] += d * xmf;
        } else {
            float s = 1.0f / (xb - xa);
            float x0f = xa - xaf;
            float a0 = 0.5f * s * (1 - x0f) * (1 - x0f);
            float x1f = xb - xbc + 1;
            float am = 0.5f * s * x1f * x1f;
            row[xai] += d * a0;
            if (xbi == xai + 2) row[xai + 1] += d * (1 - a0 - am);
            else {
                float a1 = s * (1.5f - x0f);
                row[xai + 1] += d * (a1 - a0);
                for (int xi = xai + 2; xi < xbi - 1; xi++) row[xi] += d * s;
                float a2 = a1 + (float)(xbi - xai - 3) * s;
                row[xbi - 1] += d * (1 - a2 - am);
            }
            row[xbi] += d * am;
        }
        x = xnext;
    }
}

static void acc_poly(raster *r, const float *xy, int n) {          /* xy in pixels, closed */
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        acc_line(r, xy[2 * i], xy[2 * i + 1], xy[2 * j], xy[2 * j + 1]);
    }
}

static void composite(raster *r, uint32_t color) {
    int stride = r->w + 2;
    float ca = (float)(color >> 24) / 255.0f;
    float cr = (float)(color >> 16 & 255), cg = (float)(color >> 8 & 255), cb = (float)(color & 255);
    for (int y = r->by0; y < r->by1; y++) {
        float *row = r->acc + (size_t)y * (size_t)stride;
        float sum = 0;
        uint32_t *out = r->px + (size_t)y * (size_t)r->w;
        for (int x = 0; x <= r->w; x++) {
            sum += row[x];
            row[x] = 0;
            if (x >= r->w) continue;
            float cov = fabsf(sum);
            if (cov < 0.002f) continue;
            if (cov > 1) cov = 1;
            float a = cov * ca;
            uint32_t d = out[x];
            float da = (float)(d >> 24) / 255.0f;
            float oa = a + da * (1 - a);
            if (oa <= 0) continue;
            float or_ = (cr * a + (float)(d >> 16 & 255) * da * (1 - a)) / oa;
            float og = (cg * a + (float)(d >> 8 & 255) * da * (1 - a)) / oa;
            float ob = (cb * a + (float)(d & 255) * da * (1 - a)) / oa;
            out[x] = ((uint32_t)(oa * 255 + 0.5f) << 24) | ((uint32_t)(or_ + 0.5f) << 16) | ((uint32_t)(og + 0.5f) << 8) | (uint32_t)(ob + 0.5f);
        }
        row[r->w + 1] = 0;
    }
    acc_reset_box(r);
}

static float signed_area(const float *xy, int n) {
    float a = 0;
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; a += xy[2 * i] * xy[2 * j + 1] - xy[2 * j] * xy[2 * i + 1]; }
    return a / 2;
}

/* a convex piece of a stroke, wound positively so pieces add up */
static void acc_piece(raster *r, float *xy, int n) {
    if (signed_area(xy, n) < 0)
        for (int a = 0, b = n - 1; a < b; a++, b--) { float t0 = xy[2 * a], t1 = xy[2 * a + 1]; xy[2 * a] = xy[2 * b]; xy[2 * a + 1] = xy[2 * b + 1]; xy[2 * b] = t0; xy[2 * b + 1] = t1; }
    acc_poly(r, xy, n);
}

static void acc_disc(raster *r, float x, float y, float rad) {
    float pts[2 * 16];
    for (int i = 0; i < 16; i++) { float a = 6.2831853f * (float)i / 16; pts[2 * i] = x + rad * cosf(a); pts[2 * i + 1] = y + rad * sinf(a); }
    acc_piece(r, pts, 16);
}

/* strokes are drawn by pieces that overlap (segments and round joins); overlaps
 * would add, so each stroke goes into its own coverage and is clamped */
static void stroke_px(raster *r, const float *xy, int n, int closed, float width, uint32_t color) {
    float hw = width / 2;
    if (hw < 0.35f) hw = 0.35f;
    int segs = closed ? n : n - 1;
    for (int i = 0; i < segs; i++) {
        int j = (i + 1) % n;
        float x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * j], y1 = xy[2 * j + 1];
        float dx = x1 - x0, dy = y1 - y0, len = hypotf(dx, dy);
        if (len < 1e-4f) continue;
        float nx = -dy / len * hw, ny = dx / len * hw;
        float q[8] = { x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny };
        acc_piece(r, q, 4);
        if (i > 0 || closed) acc_disc(r, x0, y0, hw);
    }
    composite(r, color);
}

static void to_px(const raster *r, const float *xy, int n, float *out) {
    for (int i = 0; i < n; i++) { out[2 * i] = (xy[2 * i] - r->ox) * r->scale; out[2 * i + 1] = (xy[2 * i + 1] - r->oy) * r->scale; }
}

static void r_poly(void *ctx, const float *xy, int n, int closed, uint32_t fill, uint32_t line, float width) {
    raster *r = ctx;
    if (n < 2) return;
    float *p = xmalloc(sizeof(float) * 2 * (size_t)n);
    to_px(r, xy, n, p);
    if (closed && (fill >> 24) && n >= 3) { acc_poly(r, p, n); composite(r, fill); }
    if (line >> 24) stroke_px(r, p, n, closed, width * r->scale, line);
    free(p);
}

static int ellipse_pts(float x, float y, float w, float h, float *pts, int max) {
    int n = max;
    for (int i = 0; i < n; i++) {
        float a = 6.2831853f * (float)i / (float)n;
        pts[2 * i] = x + w / 2 + w / 2 * cosf(a);
        pts[2 * i + 1] = y + h / 2 + h / 2 * sinf(a);
    }
    return n;
}

static void r_ellipse(void *ctx, float x, float y, float w, float h, uint32_t fill, uint32_t line, float width) {
    float pts[2 * 72];
    int n = ellipse_pts(x, y, w, h, pts, 72);
    r_poly(ctx, pts, n, 1, fill, line, width);
}

static int rrect_pts(float x, float y, float w, float h, float rad, float *pts) {
    if (rad > w / 2) rad = w / 2;
    if (rad > h / 2) rad = h / 2;
    if (rad < 0.5f) {
        float q[8] = { x, y, x + w, y, x + w, y + h, x, y + h };
        memcpy(pts, q, sizeof q);
        return 4;
    }
    int n = 0;
    const float cxs[4] = { x + w - rad, x + w - rad, x + rad, x + rad }, cys[4] = { y + rad, y + h - rad, y + h - rad, y + rad };
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= 8; i++) {
            float a = -1.5707963f + 1.5707963f * ((float)c + (float)i / 8);
            pts[2 * n] = cxs[c] + rad * cosf(a); pts[2 * n + 1] = cys[c] + rad * sinf(a); n++;
        }
    return n;
}

static void r_rect(void *ctx, float x, float y, float w, float h, float rad, uint32_t fill, uint32_t line, float width) {
    float pts[2 * 40];
    int n = rrect_pts(x, y, w, h, rad, pts);
    r_poly(ctx, pts, n, 1, fill, line, width);
}

static void r_text(void *ctx, float x, float baseline, const char *s, int bytes, float size, int style, uint32_t color) {
    raster *r = ctx;
    if (!r->fonts) return;
    int k = pick(r->fonts, style);
    const stbtt_fontinfo *f = &r->fonts->info[k];
    int fake_bold = (style & TS_BOLD) && k != 1;
    float px = size * r->scale;
    float scale = stbtt_ScaleForMappingEmToPixels(f, px);
    float pen = (x - r->ox) * r->scale, by = (baseline - r->oy) * r->scale;
    const char *p = s, *end = s + bytes;
    int prev = 0;
    float ca = (float)(color >> 24) / 255.0f;
    while (p < end) {
        int c = utf8_next(&p, end), adv, lsb;
        if (prev) pen += scale * (float)stbtt_GetCodepointKernAdvance(f, prev, c);
        stbtt_GetCodepointHMetrics(f, c, &adv, &lsb);
        float fx = pen - floorf(pen), fy = by - floorf(by);
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBoxSubpixel(f, c, scale, scale, fx, fy, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0 && gw < 2000 && gh < 2000) {
            unsigned char *bm = xcalloc((size_t)gw * (size_t)gh, 1);
            stbtt_MakeCodepointBitmapSubpixel(f, bm, gw, gh, gw, scale, scale, fx, fy, c);
            int ox = (int)floorf(pen) + x0, oy = (int)floorf(by) + y0;
            for (int pass = 0; pass <= fake_bold; pass++)
                for (int yy = 0; yy < gh; yy++) {
                    int ty = oy + yy;
                    if (ty < 0 || ty >= r->h) continue;
                    for (int xx = 0; xx < gw; xx++) {
                        int tx = ox + xx + pass;
                        if (tx < 0 || tx >= r->w) continue;
                        float a = (float)bm[yy * gw + xx] / 255.0f * ca;
                        if (a <= 0) continue;
                        uint32_t *o = &r->px[(size_t)ty * (size_t)r->w + (size_t)tx], d = *o;
                        float da = (float)(d >> 24) / 255.0f, oa = a + da * (1 - a);
                        uint32_t rr = (uint32_t)(((float)(color >> 16 & 255) * a + (float)(d >> 16 & 255) * da * (1 - a)) / oa + 0.5f);
                        uint32_t gg = (uint32_t)(((float)(color >> 8 & 255) * a + (float)(d >> 8 & 255) * da * (1 - a)) / oa + 0.5f);
                        uint32_t bb = (uint32_t)(((float)(color & 255) * a + (float)(d & 255) * da * (1 - a)) / oa + 0.5f);
                        *o = ((uint32_t)(oa * 255 + 0.5f) << 24) | (rr << 16) | (gg << 8) | bb;
                    }
                }
            free(bm);
        }
        pen += scale * (float)adv;
        prev = c;
    }
}

static float raster_measure(void *ctx, const char *s, int bytes, float size, int style) {
    return rfonts_measure(((raster *)ctx)->fonts, s, bytes, size, style);
}

int export_png(const doc *d, const char *path, rfonts *fonts, float scale, char *err, size_t errn) {
    if (!fonts) { snprintf(err, errn, "no font found for PNG text (set HXUML_FONT to a .ttf)"); return -1; }
    painter m = { .ctx = fonts, .measure = rfonts_measure };
    float x0, y0, x1, y1;
    dia_bounds(d, &m, &x0, &y0, &x1, &y1);
    float margin = 20;
    x0 -= margin; y0 -= margin; x1 += margin; y1 += margin;
    if (scale <= 0) scale = 2;
    int w = (int)ceilf((x1 - x0) * scale), h = (int)ceilf((y1 - y0) * scale);
    if (w < 1 || h < 1 || (double)w * (double)h > 200e6) { snprintf(err, errn, "the picture would be %d x %d pixels", w, h); return -1; }
    raster r = { .w = w, .h = h, .scale = scale, .ox = x0, .oy = y0, .fonts = fonts };
    r.px = xmalloc(sizeof(uint32_t) * (size_t)w * (size_t)h);
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++) r.px[i] = PAPER;
    r.acc = xcalloc((size_t)(w + 2) * (size_t)h, sizeof(float));
    acc_reset_box(&r);
    painter draw = { .ctx = &r, .measure = raster_measure, .poly = r_poly, .ellipse = r_ellipse, .rect = r_rect, .text = r_text };
    dia_draw(d, &draw);
    int rc = png_write(path, r.px, w, h);
    free(r.px); free(r.acc);
    if (rc) snprintf(err, errn, "can't write %s", path);
    return rc;
}


/* ---- SVG ------------------------------------------------------------------------------ */

typedef struct { buf b; rfonts *fonts; } svgw;

static void svg_color(buf *b, const char *attr, uint32_t c) {
    if (!(c >> 24)) { buf_printf(b, " %s=\"none\"", attr); return; }
    buf_printf(b, " %s=\"#%06X\"", attr, (unsigned)(c & 0xFFFFFF));
    if ((c >> 24) != 255) buf_printf(b, " %s-opacity=\"%.3f\"", attr, (double)(c >> 24) / 255.0);
}

static void svg_paint(buf *b, uint32_t fill, uint32_t line, float width) {
    svg_color(b, "fill", fill);
    svg_color(b, "stroke", line);
    if (line >> 24) buf_printf(b, " stroke-width=\"%.2f\" stroke-linejoin=\"round\" stroke-linecap=\"round\"", (double)width);
}

static float s_measure(void *ctx, const char *s, int bytes, float size, int style) { return rfonts_measure(((svgw *)ctx)->fonts, s, bytes, size, style); }

static void s_poly(void *ctx, const float *xy, int n, int closed, uint32_t fill, uint32_t line, float width) {
    buf *b = &((svgw *)ctx)->b;
    buf_puts(b, closed ? "<polygon points=\"" : "<polyline points=\"");
    for (int i = 0; i < n; i++) buf_printf(b, "%s%.2f,%.2f", i ? " " : "", (double)xy[2 * i], (double)xy[2 * i + 1]);
    buf_putc(b, '"');
    svg_paint(b, closed ? fill : 0, line, width);
    buf_puts(b, "/>\n");
}

static void s_ellipse(void *ctx, float x, float y, float w, float h, uint32_t fill, uint32_t line, float width) {
    buf *b = &((svgw *)ctx)->b;
    buf_printf(b, "<ellipse cx=\"%.2f\" cy=\"%.2f\" rx=\"%.2f\" ry=\"%.2f\"", (double)(x + w / 2), (double)(y + h / 2), (double)(w / 2), (double)(h / 2));
    svg_paint(b, fill, line, width);
    buf_puts(b, "/>\n");
}

static void s_rect(void *ctx, float x, float y, float w, float h, float rad, uint32_t fill, uint32_t line, float width) {
    buf *b = &((svgw *)ctx)->b;
    buf_printf(b, "<rect x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\"", (double)x, (double)y, (double)w, (double)h);
    if (rad > 0) buf_printf(b, " rx=\"%.2f\"", (double)rad);
    svg_paint(b, fill, line, width);
    buf_puts(b, "/>\n");
}

static void xml_text(buf *b, const char *s, int n) {
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (c == '<') buf_puts(b, "&lt;");
        else if (c == '>') buf_puts(b, "&gt;");
        else if (c == '&') buf_puts(b, "&amp;");
        else if (c == '"') buf_puts(b, "&quot;");
        else buf_putc(b, c);
    }
}

static void s_text(void *ctx, float x, float baseline, const char *s, int bytes, float size, int style, uint32_t color) {
    buf *b = &((svgw *)ctx)->b;
    buf_printf(b, "<text x=\"%.2f\" y=\"%.2f\" font-size=\"%.1f\"", (double)x, (double)baseline, (double)size);
    if (style & TS_BOLD) buf_puts(b, " font-weight=\"bold\"");
    if (style & TS_ITALIC) buf_puts(b, " font-style=\"italic\"");
    svg_color(b, "fill", color);
    buf_puts(b, " xml:space=\"preserve\">");
    xml_text(b, s, bytes);
    buf_puts(b, "</text>\n");
}

char *svg_string(const doc *d, rfonts *fonts) {
    svgw w = { .fonts = fonts };
    painter p = { .ctx = &w, .measure = s_measure, .poly = s_poly, .ellipse = s_ellipse, .rect = s_rect, .text = s_text };
    float x0, y0, x1, y1;
    dia_bounds(d, &p, &x0, &y0, &x1, &y1);
    float m = 20;
    x0 -= m; y0 -= m; x1 += m; y1 += m;
    buf_printf(&w.b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                     "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%.0f\" height=\"%.0f\" viewBox=\"%.2f %.2f %.2f %.2f\" "
                     "font-family=\"%s%sDejaVu Sans, Segoe UI, Arial, Helvetica, sans-serif\">\n",
               (double)(x1 - x0), (double)(y1 - y0), (double)x0, (double)y0, (double)(x1 - x0), (double)(y1 - y0),
               /* text was measured with this font, so a viewer should use it first */
               fonts && fonts->family[0] ? fonts->family : "", fonts && fonts->family[0] ? ", " : "");
    if (d->title[0]) { buf_puts(&w.b, "<title>"); xml_text(&w.b, d->title, (int)strlen(d->title)); buf_puts(&w.b, "</title>\n"); }
    buf_printf(&w.b, "<rect x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\" fill=\"#FFFFFF\"/>\n", (double)x0, (double)y0, (double)(x1 - x0), (double)(y1 - y0));
    dia_draw(d, &p);
    buf_puts(&w.b, "</svg>\n");
    return buf_take(&w.b);
}

int export_svg(const doc *d, const char *path, rfonts *fonts, char *err, size_t errn) {
    char *s = svg_string(d, fonts);
    int rc = write_file(path, s, strlen(s));
    free(s);
    if (rc) snprintf(err, errn, "can't write %s", path);
    return rc;
}
