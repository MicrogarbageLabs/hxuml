/* diagram.h -- sizing, laying out, routing and drawing a doc.
 *
 * Drawing goes through a painter, so the screen (hxui on the GPU), SVG
 * and PNG export all draw exactly the same picture. Coordinates are
 * diagram units: 1 unit is 1 dp (1/96 inch) at 100% zoom. */
#ifndef HXUML_DIAGRAM_H
#define HXUML_DIAGRAM_H

#include "doc.h"

enum { TS_BOLD = 1, TS_ITALIC = 2 };

typedef struct painter {
    void *ctx;
    float (*measure)(void *ctx, const char *s, int bytes, float size, int style);   /* width */
    /* a polygon (closed) or polyline; fill/line 0 (alpha 0): none */
    void  (*poly)(void *ctx, const float *xy, int n, int closed, uint32_t fill, uint32_t line, float width);
    void  (*ellipse)(void *ctx, float x, float y, float w, float h, uint32_t fill, uint32_t line, float width);
    void  (*rect)(void *ctx, float x, float y, float w, float h, float radius, uint32_t fill, uint32_t line, float width);
    void  (*text)(void *ctx, float x, float baseline, const char *s, int bytes, float size, int style, uint32_t color);
} painter;

#define PAPER     0xFFFFFFFFu
#define INK       0xFF2E3A48u
#define INK_TEXT  0xFF1C2530u

/* Sizes nodes from their text, places nodes that have no position, fits
 * containers around what they hold, and spaces sequence messages. Call
 * after loading and after every change. Only `measure` is used. */
void dia_update(doc *d, const painter *p);
/* Forgets every position (and message height, and bend point), then dia_update. */
void dia_relayout(doc *d, const painter *p);

void dia_draw(const doc *d, const painter *p);

/* Hit tests, in diagram units. */
int  dia_node_at(const doc *d, float x, float y);              /* the topmost, -1 for none */
int  dia_edge_at(const doc *d, float x, float y, float tol);   /* -1 for none */
#define DIA_PATH_MAX (8 * DOC_MAX_VIA + 16)   /* floats: enough for any edge's route */
int  dia_edge_path(const doc *d, int e, float *xy, int max);   /* the route into xy (max floats, DIA_PATH_MAX is enough): returns the point count */
void dia_bounds(const doc *d, const painter *p, float *x0, float *y0, float *x1, float *y1);
void dia_edge_label_at(const doc *d, int e, float *x, float *y);   /* where its label goes */

int   dia_is_participant(const doc *d, int i);   /* has a lifeline (sequence diagrams) */
float dia_seq_bottom(const doc *d);              /* where lifelines end */
int   dia_is_message(const doc *d, int e);       /* an edge between two participants */
int   dia_is_span_frame(const doc *d, int i);    /* a frame placed over messages (span) */

/* for the palette: one connector drawn from x0 to x1, and one node on its own */
void dia_arrow_sample(const painter *p, int arrow, float x0, float y, float x1, uint32_t col);
void dia_draw_node(const doc *d, int i, const painter *p);

#endif
