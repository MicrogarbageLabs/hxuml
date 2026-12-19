/* export.h -- fonts, measuring without a window, SVG and PNG output. */
#ifndef HXUML_EXPORT_H
#define HXUML_EXPORT_H

#include "diagram.h"

/* The sans fonts: regular, bold, italic (bold and italic may be NULL).
 * Looked for in order: HXUML_FONT, HXUML_FONT_BOLD and HXUML_FONT_ITALIC;
 * fonts/sans.ttf, sans-bold.ttf and sans-italic.ttf beside the program (a
 * portable copy ships its own, so it looks the same everywhere); the system's. */
typedef struct {
    unsigned char *ttf[3];
    size_t         size[3];
    char          *path[3];
} fontset;
int  fonts_load(fontset *f);          /* 0 if at least the regular one was found */
void fonts_free(fontset *f);

/* Text measuring and drawing straight from the font files (stb_truetype). */
typedef struct rfonts rfonts;
rfonts *rfonts_new(const fontset *f); /* NULL if f has no regular font */
void    rfonts_free(rfonts *r);
float   rfonts_measure(void *rfonts_ctx, const char *s, int bytes, float size, int style);

/* Writes the whole diagram. scale: pixels per unit for PNG (2 = sharp on
 * high-DPI screens). Returns 0, or -1 with a message in err. */
int export_svg(const doc *d, const char *path, rfonts *r, char *err, size_t errn);
int export_png(const doc *d, const char *path, rfonts *r, float scale, char *err, size_t errn);
char *svg_string(const doc *d, rfonts *r);      /* the SVG text; free it */

/* PNG from 0xAARRGGBB pixels, top row first */
int   png_write(const char *path, const uint32_t *argb, int w, int h);
unsigned char *png_encode(const uint32_t *argb, int w, int h, size_t *size);

#endif
