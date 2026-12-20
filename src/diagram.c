/* diagram.c -- sizing, layout, routing and drawing. See diagram.h. */
#include "diagram.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FS_LABEL 13.0f
#define FS_BODY  12.0f
#define FS_SMALL 10.5f
#define LH(sz)   ((sz) * 1.35f)
#define ASC(sz)  ((sz) * 0.78f)        /* baseline below the top of a line */
#define PAD      20.0f                 /* inside a container */
#define GAP_X    44.0f                 /* between nodes in a layer */
#define GAP_Y    64.0f                 /* between layers */
#define MSG_GAP  38.0f                 /* between sequence messages */
#define NODE3D   10.0f                 /* depth of a deployment node */

static const float PI = 3.14159265f;

/* ---- text ---------------------------------------------------------------------- */

/* "<<x>>" shows as guillemets; returns s, or tmp holding the replacement */
static const char *guil(const char *s, int *n, char *tmp, int cap) {
    if (*n < 4 || !memchr(s, '<', (size_t)*n)) return s;
    int o = 0, found = 0;
    for (int i = 0; i < *n && o < cap - 3; i++) {
        if (i + 1 < *n && ((s[i] == '<' && s[i + 1] == '<') || (s[i] == '>' && s[i + 1] == '>'))) {
            tmp[o++] = (char)0xC2; tmp[o++] = s[i] == '<' ? (char)0xAB : (char)0xBB; i++; found = 1;
        } else tmp[o++] = s[i];
    }
    if (!found) return s;
    *n = o;
    return tmp;
}

static float tw(const painter *p, const char *s, int n, float size, int style) {
    if (n < 0) n = (int)strlen(s);
    if (!n) return 0;
    char tmp[512];
    s = guil(s, &n, tmp, sizeof tmp);
    return p->measure ? p->measure(p->ctx, s, n, size, style) : size * 0.56f * (float)n;
}

/* the lines of a body, up to the next "--" (or the end): returns where the next compartment starts or NULL */
typedef struct { const char *s; int n; } line;

static int split_lines(const char *s, line *out, int max) {
    int n = 0;
    if (!*s) return 0;
    for (;;) {
        const char *e = strchr(s, '\n');
        int len = e ? (int)(e - s) : (int)strlen(s);
        if (n < max) out[n++] = (line){ s, len };
        if (!e) break;
        s = e + 1;
    }
    return n;
}

static int is_sep(line l) {
    int i = 0;
    while (i < l.n && (l.s[i] == ' ' || l.s[i] == '\t')) i++;
    return l.n - i == 2 && l.s[i] == '-' && l.s[i + 1] == '-';
}

#define MAXL 256

static float lines_w(const painter *p, line *l, int n, float size) {
    float w = 0;
    for (int i = 0; i < n; i++) { if (is_sep(l[i])) continue; float x = tw(p, l[i].s, l[i].n, size, 0); if (x > w) w = x; }
    return w;
}

static int text_lines(line *l, int n) { int k = 0; for (int i = 0; i < n; i++) k += !is_sep(l[i]); return k; }

/* the stereotype shown, guillemets included, or "" */
static void stereo_text(const node *n, char *out, size_t cap) {
    const char *s = n->stereo;
    if (!s[0] && n->shape == SH_INTERFACE) s = "interface";
    if (!s[0] && n->shape == SH_ENUM) s = "enumeration";
    if (s[0]) snprintf(out, cap, "\xC2\xAB%s\xC2\xBB", s); else out[0] = 0;
}

static int label_style(const node *n) {
    switch (n->shape) {
    case SH_CLASS: case SH_INTERFACE: case SH_ENUM: case SH_PACKAGE: case SH_BOUNDARY: case SH_COMPONENT:
    case SH_NODE: case SH_FRAME: return TS_BOLD;
    }
    return 0;
}


/* label lines: the label may hold \n */
static int label_lines(const node *n, line *l, int max) { return split_lines(n->label, l, max); }

/* height of the header block: stereotype + label */
static float header_h(const painter *p, const node *n, float *w) {
    char st[256];
    stereo_text(n, st, sizeof st);
    line l[MAXL];
    int nl = label_lines(n, l, MAXL);
    float h = 0, ww = 0;
    if (st[0]) { h += LH(FS_SMALL); ww = tw(p, st, -1, FS_SMALL, 0); }
    for (int i = 0; i < nl; i++) { float x = tw(p, l[i].s, l[i].n, FS_LABEL, label_style(n)); if (x > ww) ww = x; }
    h += LH(FS_LABEL) * (float)nl;
    if (w) *w = ww;
    return h;
}

/* ---- natural sizes --------------------------------------------------------------- */

static void natural(const doc *d, int i, const painter *p, float *ow, float *oh) {
    const node *n = &d->nodes[i];
    line body[MAXL];
    int nb = split_lines(n->body, body, MAXL);
    float bw = lines_w(p, body, nb, FS_BODY), bh = LH(FS_BODY) * (float)text_lines(body, nb);
    float hw, hh = header_h(p, n, &hw);
    float w = 0, h = 0;
    switch (n->shape) {
    case SH_CLASS: case SH_INTERFACE: case SH_ENUM: case SH_OBJECT: {
        w = fmaxf(hw, bw) + 24;
        h = 8 + hh + 6;
        int comps = 1;
        for (int k = 0; k < nb; k++) comps += is_sep(body[k]);
        if (!nb) comps = n->shape == SH_OBJECT ? 0 : n->shape == SH_ENUM ? 1 : 2;
        h += bh + (float)comps * 12;
        w = fmaxf(w, n->shape == SH_OBJECT ? 90 : 110);
        break;
    }
    case SH_NOTE: w = fmaxf(fmaxf(hw, bw) + 30, 80); h = fmaxf(hh + bh + 18, 36); break;
    case SH_PACKAGE: w = fmaxf(fmaxf(hw + 40, bw + 24), 120); h = fmaxf(22 + 12 + bh + 12, 70); break;
    case SH_ACTOR: w = fmaxf(hw + 8, 44); h = 54 + hh; break;
    case SH_USECASE: case SH_ELLIPSE: w = fmaxf(fmaxf(hw, bw) * 1.25f + 36, 110); h = fmaxf(hh + bh + 26, 50); break;
    case SH_BOUNDARY: w = fmaxf(hw + 30, 220); h = 160; break;
    case SH_FRAME: w = fmaxf(hw + 60, 200); h = 120; break;
    case SH_LIFELINE: w = fmaxf(fmaxf(hw, bw) + 26, 80); h = hh + bh + 16; break;
    case SH_STATE: w = fmaxf(fmaxf(hw, bw) + 32, 100); h = 10 + hh + (nb ? 8 + bh : 0) + 10; h = fmaxf(h, 40); break;
    case SH_START: w = h = 22; break;
    case SH_END: w = h = 24; break;
    case SH_CHOICE: w = h = 38; break;
    case SH_FORK: if (d->dir == DIR_RIGHT) { w = 8; h = 80; } else { w = 80; h = 8; } break;
    case SH_ACTION: w = fmaxf(fmaxf(hw, bw) + 36, 100); h = fmaxf(hh + bh + 20, 40); break;
    case SH_COMPONENT: w = fmaxf(fmaxf(hw, bw) + 64, 130); h = fmaxf(hh + bh + 26, 56); break;
    case SH_NODE: w = fmaxf(fmaxf(hw, bw) + 34, 130) + NODE3D; h = fmaxf(hh + bh + 30, 66) + NODE3D; break;
    case SH_DATABASE: w = fmaxf(fmaxf(hw, bw) + 30, 90); h = hh + bh + 44; break;
    case SH_QUEUE: w = fmaxf(fmaxf(hw, bw) + 54, 120); h = fmaxf(hh + bh + 22, 44); break;
    case SH_CLOUD: w = fmaxf(fmaxf(hw, bw) * 1.3f + 60, 140); h = fmaxf(hh + bh + 54, 80); break;
    case SH_ARTIFACT: w = fmaxf(fmaxf(hw, bw) + 50, 110); h = fmaxf(hh + bh + 20, 44); break;
    case SH_RECT: w = fmaxf(fmaxf(hw, bw) + 26, 80); h = fmaxf(hh + bh + 20, 36); break;
    case SH_TEXT: w = fmaxf(hw, bw) + 8; h = hh + bh + 8; break;
    }
    *ow = ceilf(w);
    *oh = ceilf(h);
}

/* top padding of a container: room for its title */
static float title_pad(const node *n, const painter *p) {
    float hh = ceilf(header_h(p, n, NULL));
    switch (n->shape) {
    case SH_PACKAGE: return 22 + 12;
    case SH_NODE: return NODE3D + hh + 14;
    case SH_FRAME: return hh + 16;
    case SH_COMPONENT: return hh + 22;
    case SH_CLOUD: return hh + 20;
    }
    return hh + 16;
}

/* ---- sequence diagrams ------------------------------------------------------------- */

int dia_is_participant(const doc *d, int i) {
    int sh = d->nodes[i].shape;
    if (sh == SH_LIFELINE) return 1;
    if (strcmp(d->kind, "sequence")) return 0;
    if (d->nodes[i].parent >= 0) return 0;
    return !(sh == SH_NOTE || sh == SH_FRAME || sh == SH_TEXT || sh == SH_START || sh == SH_END ||
             sh == SH_CHOICE || sh == SH_FORK || sh == SH_BOUNDARY || sh == SH_PACKAGE);
}

int dia_is_message(const doc *d, int e) {
    return dia_is_participant(d, d->edges[e].from) && dia_is_participant(d, d->edges[e].to);
}

int dia_is_span_frame(const doc *d, int i) {
    const node *n = &d->nodes[i];
    return n->span_a[0] && doc_find_edge(d, n->span_a) >= 0 && doc_find_edge(d, n->span_b) >= 0;
}

float dia_seq_bottom(const doc *d) {
    float bottom = 0, head = 0;
    int any = 0;
    for (int i = 0; i < d->nn; i++)
        if (dia_is_participant(d, i)) { any = 1; float b = d->nodes[i].y + d->nodes[i].h; if (b > head) head = b; }
    if (!any) return 0;
    bottom = head + 60;
    for (int e = 0; e < d->ne; e++)
        if (dia_is_message(d, e)) {
            float b = d->edges[e].y + (d->edges[e].from == d->edges[e].to ? 24 : 0) + 34;
            if (b > bottom) bottom = b;
        }
    for (int i = 0; i < d->nn; i++)
        if (dia_is_span_frame(d, i)) { float b = d->nodes[i].y + d->nodes[i].h + 20; if (b > bottom) bottom = b; }
    return bottom;
}

static float cx(const node *n) { return n->x + n->w / 2; }
static float cy(const node *n) { return n->y + n->h / 2; }

/* message index range a frame spans */
static void span_range(const doc *d, int i, int *a, int *b) {
    *a = doc_find_edge(d, d->nodes[i].span_a);
    *b = doc_find_edge(d, d->nodes[i].span_b);
    if (*a > *b) { int t = *a; *a = *b; *b = t; }
}

/* ---- activation bars ----------------------------------------------------------------
 * Worked out from the messages, in the order written, so a file needs nothing extra:
 *   - a call (=>) or a message (->) starts a bar on the receiver;
 *   - a reply (..>) back to the one that started it ends it, with any inside it;
 *   - a self-message makes a short bar on top of the sender's;
 *   - a bar nothing ends goes on to just past the last message its participant
 *     sent or received while it was the top one;
 *   - an `else` starts the next operand of an alt as the last one started: bars
 *     the last operand ended are open again (if they began at or before its
 *     first message), and bars it began and left open end.
 * Nested bars step right by half a bar. */

#define BAR_W  10.0f
#define SELF_H 24.0f            /* a self-message's drop */

typedef struct { int node, caller, opener, closer, depth; float y0, y1, last; } bar;

static float msg_end(const doc *d, int e) { return d->edges[e].y + (d->edges[e].from == d->edges[e].to ? SELF_H : 0); }

/* the smallest span frame holding message e, -1 if none */
static int frame_of(const doc *d, int e) {
    int best = -1, len = 1 << 30;
    for (int i = 0; i < d->nn; i++) {
        if (!dia_is_span_frame(d, i)) continue;
        int a = doc_find_edge(d, d->nodes[i].span_a), b = doc_find_edge(d, d->nodes[i].span_b);
        if (a > b) { int t = a; a = b; b = t; }
        if (e >= a && e <= b && b - a < len) { len = b - a; best = i; }
    }
    return best;
}

static void bar_end(bar *b, int closer, float y) {
    b->closer = closer;
    b->y1 = y >= 0 ? y : fmaxf(b->last + 12, b->y0 + 20);
}

/* every bar, malloc'd (free it); *n how many */
static bar *activations(const doc *d, int *n) {
    bar *bars = xmalloc(sizeof(bar) * (size_t)(d->ne + 1));
    int nb = 0;
    for (int e = 0; e < d->ne; e++) {
        if (!dia_is_message(d, e)) continue;
        const edge *m = &d->edges[e];
        if (m->divider[0]) {
            int f = frame_of(d, e);
            if (f >= 0) {
                int a = doc_find_edge(d, d->nodes[f].span_a), b = doc_find_edge(d, d->nodes[f].span_b);
                if (a > b) a = b;
                int start = a;               /* where the operand before this one began */
                for (int k = a + 1; k < e; k++) if (d->edges[k].divider[0] && dia_is_message(d, k) && frame_of(d, k) == f) start = k;
                for (int k = 0; k < nb; k++) {
                    bar *x = &bars[k];
                    if (x->closer < 0 && x->opener > start) bar_end(x, e, -1);
                    else if (x->closer >= start && x->closer < e && x->opener <= start && x->closer != x->opener) { x->closer = -1; x->y1 = -1; }   /* not a self-call's */
                }
            }
        }
        float y = m->y, ye = msg_end(d, e);
        /* the bars on top of the two ends are busy until now */
        for (int end = 0; end < 2; end++) {
            int who = end ? m->to : m->from;
            for (int k = nb - 1; k >= 0; k--) if (bars[k].node == who && bars[k].closer < 0) { bars[k].last = fmaxf(bars[k].last, end ? ye : y); break; }
        }
        int open_on_to = 0;
        for (int k = 0; k < nb; k++) if (bars[k].node == m->to && bars[k].closer < 0) open_on_to++;
        if (m->from == m->to) {
            /* the bar under it, if any, reaches past this one */
            for (int k = nb - 1; k >= 0; k--) if (bars[k].node == m->to && bars[k].closer < 0) { bars[k].last = fmaxf(bars[k].last, ye + 10); break; }
            bars[nb++] = (bar){ m->to, m->from, e, e, open_on_to, ye - 8, ye + 14, ye + 14 };
        } else if (m->arrow == AR_SYNC || m->arrow == AR_NAV) {
            bars[nb++] = (bar){ m->to, m->from, e, -1, open_on_to, y, -1, y };
        } else if (m->arrow == AR_DEP) {
            /* a reply ends the sender's bar for that caller, and those above it */
            int k = nb - 1;
            while (k >= 0 && !(bars[k].node == m->from && bars[k].caller == m->to && bars[k].closer < 0)) k--;
            if (k >= 0)
                for (int j = nb - 1; j >= k; j--) if (bars[j].node == m->from && bars[j].closer < 0) bar_end(&bars[j], e, j == k ? y : -1);
        }
    }
    for (int k = 0; k < nb; k++) if (bars[k].closer < 0) bar_end(&bars[k], d->ne, -1);
    *n = nb;
    return bars;
}

static float bar_x(const doc *d, const bar *b) { return d->nodes[b->node].x + d->nodes[b->node].w / 2 - BAR_W / 2 + (float)b->depth * BAR_W / 2; }

/* where a message at y leaves or meets node i's lifeline, coming from the side of x:
   the edge of the deepest bar there, or the lifeline itself */
static float lifeline_x(const doc *d, const bar *bars, int nb, int i, float y, float toward) {
    const bar *best = NULL;
    for (int k = 0; k < nb; k++) {
        const bar *b = &bars[k];
        if (b->node == i && y >= b->y0 - 0.5f && y <= b->y1 + 0.5f && (!best || b->depth > best->depth)) best = b;
    }
    float c = d->nodes[i].x + d->nodes[i].w / 2;
    if (!best) return c;
    float x0 = bar_x(d, best);
    return toward >= c ? x0 + BAR_W : x0;
}

static void seq_layout(doc *d, const painter *p) {
    int any = 0;
    float top = 1e9f, right = -1e9f;
    for (int i = 0; i < d->nn; i++) {
        if (!dia_is_participant(d, i)) continue;
        any = 1;
        if (d->nodes[i].has_pos) { if (d->nodes[i].y < top) top = d->nodes[i].y; if (d->nodes[i].x + d->nodes[i].w > right) right = d->nodes[i].x + d->nodes[i].w; }
    }
    if (!any) return;
    if (top > 1e8f) top = 40;
    /* heads, left to right in the order written, far enough apart for the messages between them */
    int prev = -1;
    float x = right > -1e8f ? right + 60 : 40;
    for (int i = 0; i < d->nn; i++) {
        if (!dia_is_participant(d, i)) continue;
        node *n = &d->nodes[i];
        if (!n->has_pos) {
            float gap = 60;
            if (prev >= 0)
                for (int e = 0; e < d->ne; e++) {
                    const edge *m = &d->edges[e];
                    if ((m->from == prev && m->to == i) || (m->from == i && m->to == prev)) {
                        float lw = tw(p, m->label, -1, FS_BODY, 0) + 30 - (d->nodes[prev].w + n->w) / 2;
                        if (lw > gap) gap = lw;
                    }
                }
            n->x = roundf(prev >= 0 ? d->nodes[prev].x + d->nodes[prev].w + gap : x);
            n->y = top;
            n->has_pos = 1;
        }
        prev = i;
    }
    /* heads are aligned at the bottom so lifelines start together */
    float head_bottom = 0;
    for (int i = 0; i < d->nn; i++) if (dia_is_participant(d, i) && d->nodes[i].y + d->nodes[i].h > head_bottom) head_bottom = d->nodes[i].y + d->nodes[i].h;
    /* messages: each below the last, with room for frames that start or end around it */
    float y = head_bottom + 16;
    for (int e = 0; e < d->ne; e++) {
        if (!dia_is_message(d, e)) continue;
        edge *m = &d->edges[e];
        float need = MSG_GAP;
        for (int i = 0; i < d->nn; i++) {
            if (!dia_is_span_frame(d, i)) continue;
            int a, b;
            span_range(d, i, &a, &b);
            if (a == e) need += 44;
        }
        if (m->divider[0]) need += 40;
        if (m->label[0] && strchr(m->label, '\n')) need += LH(FS_BODY);
        if (!m->has_y) m->y = roundf(y + need);
        else if (m->y < head_bottom + 10) m->y = head_bottom + 10;
        y = m->y + (m->from == m->to ? 24 : 0);
        for (int i = 0; i < d->nn; i++) {
            if (!dia_is_span_frame(d, i)) continue;
            int a, b;
            span_range(d, i, &a, &b);
            if (b == e) y += 18;
        }
    }
    /* frames over messages: derived from what they span */
    for (int i = 0; i < d->nn; i++) {
        if (!dia_is_span_frame(d, i)) continue;
        int a, b;
        span_range(d, i, &a, &b);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int e = a; e <= b; e++) {
            if (!dia_is_message(d, e)) continue;
            const edge *m = &d->edges[e];
            float fx = cx(&d->nodes[m->from]), tx = cx(&d->nodes[m->to]);
            x0 = fminf(x0, fminf(fx, tx)); x1 = fmaxf(x1, fmaxf(fx, tx) + (m->from == m->to ? 30 + tw(p, m->label, -1, FS_BODY, 0) : 0));
            y0 = fminf(y0, m->y); y1 = fmaxf(y1, m->y + (m->from == m->to ? 24 : 0));
        }
        if (x0 > x1) continue;
        /* frames inside this one push it out */
        int inner = 0;
        for (int k = 0; k < d->nn; k++) {
            if (k == i || !dia_is_span_frame(d, k)) continue;
            int ka, kb;
            span_range(d, k, &ka, &kb);
            if (ka >= a && kb <= b && (ka > a || kb < b || k > i)) inner++;
        }
        float m = 40 + 10 * (float)inner;
        node *n = &d->nodes[i];
        float hh = header_h(p, n, NULL);
        n->x = roundf(x0 - m); n->w = roundf(x1 + m) - n->x;
        n->y = roundf(y0 - hh - 36 - 10 * (float)inner); n->h = roundf(y1 + 14 + 6 * (float)inner) - n->y;
        n->has_pos = 1;
    }
}

/* ---- layered layout ---------------------------------------------------------------- */

/* the item at this level that holds node i (i itself, or an ancestor whose parent is `level`) */
static int item_of(const doc *d, int i, int level) {
    for (int k = 0; i >= 0 && k <= d->nn; k++) {
        if (d->nodes[i].parent == level) return i;
        i = d->nodes[i].parent;
    }
    return -1;
}

static void fit_container(doc *d, int c, const painter *p);

typedef struct { int u, v, weak; } link;

static void place_level(doc *d, int level, const painter *p, float ox, float oy) {
    int nitems = 0;
    int *items = xmalloc(sizeof(int) * (size_t)(d->nn + 1));
    for (int i = 0; i < d->nn; i++)
        if (d->nodes[i].parent == level && !d->nodes[i].has_pos && !dia_is_participant(d, i) && !dia_is_span_frame(d, i))
            items[nitems++] = i;
    /* containers among them get their insides first, so their size is known */
    for (int k = 0; k < nitems; k++) {
        int c = items[k];
        if (!doc_has_children(d, c)) continue;
        node *n = &d->nodes[c];
        n->x = 0; n->y = 0;
        place_level(d, c, p, PAD, title_pad(n, p));
        fit_container(d, c, p);
    }
    if (!nitems) { free(items); return; }
    int *slot = xmalloc(sizeof(int) * (size_t)d->nn);           /* node -> item index, -1 */
    for (int i = 0; i < d->nn; i++) slot[i] = -1;
    for (int k = 0; k < nitems; k++) slot[items[k]] = k;
    link *links = xmalloc(sizeof(link) * (size_t)(d->ne + 1));
    int nl = 0;
    for (int e = 0; e < d->ne; e++) {
        const edge *g = &d->edges[e];
        int a = item_of(d, g->from, level), b = item_of(d, g->to, level);
        if (a < 0 || b < 0 || a == b || slot[a] < 0 || slot[b] < 0) continue;
        int up = g->arrow == AR_INHERIT || g->arrow == AR_REALIZE;
        links[nl++] = (link){ up ? slot[b] : slot[a], up ? slot[a] : slot[b], g->arrow == AR_DASH };
    }
    /* ranks: longest path over the links, cycles broken where a DFS finds them */
    int *rank = xcalloc((size_t)nitems, sizeof(int));
    char *state = xcalloc((size_t)nitems, 1);
    char *back = xcalloc((size_t)(nl + 1), 1);
    int *stack = xmalloc(sizeof(int) * (size_t)(nitems * 2 + 2));
    for (int s = 0; s < nitems; s++) {
        if (state[s]) continue;
        /* iterative DFS: stack holds node, next link to look at */
        int sp = 0;
        stack[sp++] = s; stack[sp++] = 0; state[s] = 1;
        while (sp) {
            int u = stack[sp - 2], li = stack[sp - 1];
            if (li >= nl) { state[u] = 2; sp -= 2; continue; }
            stack[sp - 1] = li + 1;
            if (links[li].weak || links[li].u != u) continue;
            int v = links[li].v;
            if (state[v] == 1) back[li] = 1;
            else if (!state[v]) { state[v] = 1; stack[sp++] = v; stack[sp++] = 0; }
        }
    }
    for (int it = 0; it < nitems; it++) {                     /* Bellman-Ford style; the graph is a DAG now */
        int changed = 0;
        for (int li = 0; li < nl; li++) {
            if (back[li] || links[li].weak) continue;
            if (rank[links[li].v] < rank[links[li].u] + 1) { rank[links[li].v] = rank[links[li].u] + 1; changed = 1; }
        }
        if (!changed) break;
    }
    /* nodes tied only by dashed links (notes) sit beside what they're tied to */
    for (int k = 0; k < nitems; k++) {
        int strong = 0, other = -1;
        for (int li = 0; li < nl; li++) {
            if (links[li].u != k && links[li].v != k) continue;
            if (!links[li].weak) strong = 1; else other = links[li].u == k ? links[li].v : links[li].u;
        }
        if (!strong && other >= 0) rank[k] = rank[other];
    }
    int nranks = 0;
    for (int k = 0; k < nitems; k++) if (rank[k] + 1 > nranks) nranks = rank[k] + 1;
    /* order inside ranks: barycentres, sweeping down and up */
    float *pos = xmalloc(sizeof(float) * (size_t)nitems);
    {
        int *count = xcalloc((size_t)nranks, sizeof(int));
        for (int k = 0; k < nitems; k++) pos[k] = (float)count[rank[k]]++;
        free(count);
    }
    float *bary = xmalloc(sizeof(float) * (size_t)nitems);
    int *order = xmalloc(sizeof(int) * (size_t)nitems);
    for (int sweep = 0; sweep < 8; sweep++) {
        int down = !(sweep & 1);
        for (int k = 0; k < nitems; k++) {
            float sum = 0; int cnt = 0;
            for (int li = 0; li < nl; li++) {
                int a = links[li].u, b = links[li].v, other = -1;
                if (a == k) other = b; else if (b == k) other = a; else continue;
                if (rank[other] == rank[k] + (down ? -1 : 1)) { sum += pos[other]; cnt++; }
            }
            bary[k] = cnt ? sum / (float)cnt : pos[k];
        }
        for (int r = 0; r < nranks; r++) {
            int n = 0;
            for (int k = 0; k < nitems; k++) if (rank[k] == r) order[n++] = k;
            for (int a = 1; a < n; a++)                       /* insertion sort, stable */
                for (int b = a; b > 0 && (bary[order[b]] < bary[order[b - 1]] - 1e-4f ||
                     (fabsf(bary[order[b]] - bary[order[b - 1]]) <= 1e-4f && pos[order[b]] < pos[order[b - 1]])); b--) {
                    int t = order[b]; order[b] = order[b - 1]; order[b - 1] = t;
                }
            for (int a = 0; a < n; a++) pos[order[a]] = (float)a;
        }
    }
    /* coordinates: along = across the layers, depth = down the layers */
    int right = d->dir == DIR_RIGHT;
    float *along = xmalloc(sizeof(float) * (size_t)nitems);
    float depth = 0;
    float *layer_at = xmalloc(sizeof(float) * (size_t)(nranks + 1));
    float *layer_th = xmalloc(sizeof(float) * (size_t)(nranks + 1));
    for (int r = 0; r < nranks; r++) {
        float thick = 0;
        for (int k = 0; k < nitems; k++) if (rank[k] == r) {
            const node *n = &d->nodes[items[k]];
            float t = right ? n->w : n->h;
            if (t > thick) thick = t;
        }
        layer_at[r] = depth;
        layer_th[r] = thick;
        float gap = GAP_Y;
        if (right) {                                          /* labels sit on horizontal lines: give them room */
            for (int li = 0; li < nl; li++) {
                if (rank[links[li].u] != r && rank[links[li].v] != r) continue;
                for (int e = 0; e < d->ne; e++) {
                    int a = item_of(d, d->edges[e].from, level), b = item_of(d, d->edges[e].to, level);
                    if (a < 0 || b < 0 || slot[a] < 0 || slot[b] < 0) continue;
                    if ((rank[slot[a]] == r) != (rank[slot[b]] == r)) {
                        float lw = tw(p, d->edges[e].label, -1, FS_BODY, 0) + 30;
                        if (lw > gap) gap = lw;
                    }
                }
            }
        }
        depth += thick + gap;
    }
    /* first pass: packed in order; then nudged toward the middle of their neighbours */
    for (int pass = 0; pass < 3; pass++) {
        for (int rr = 0; rr < nranks; rr++) {
            int r = pass == 1 ? nranks - 1 - rr : rr;
            int n = 0;
            for (int k = 0; k < nitems; k++) if (rank[k] == r) order[n++] = k;
            for (int a = 1; a < n; a++)
                for (int b = a; b > 0 && pos[order[b]] < pos[order[b - 1]]; b--) { int t = order[b]; order[b] = order[b - 1]; order[b - 1] = t; }
            float edge_at = -1e9f;
            for (int a = 0; a < n; a++) {
                int k = order[a];
                const node *nd = &d->nodes[items[k]];
                float size = right ? nd->h : nd->w;
                float want = a == 0 ? 0 : edge_at;
                if (pass > 0) {
                    float sum = 0; int cnt = 0;
                    for (int li = 0; li < nl; li++) {
                        int other = links[li].u == k ? links[li].v : links[li].v == k ? links[li].u : -1;
                        if (other < 0 || rank[other] == r) continue;
                        if (pass == 1 ? rank[other] < r : rank[other] > r) continue;   /* toward the side already placed */
                        const node *on = &d->nodes[items[other]];
                        sum += along[other] + (right ? on->h : on->w) / 2; cnt++;
                    }
                    if (cnt) want = sum / (float)cnt - size / 2;
                    else want = along[k];
                }
                if (a > 0 && want < edge_at) want = edge_at;
                along[k] = want;
                edge_at = want + size + GAP_X;
            }
        }
    }
    float minv = 1e9f;
    for (int k = 0; k < nitems; k++) if (along[k] < minv) minv = along[k];
    for (int k = 0; k < nitems; k++) {
        node *n = &d->nodes[items[k]];
        float a = along[k] - minv;
        float t = layer_at[rank[k]] + (layer_th[rank[k]] - (right ? n->w : n->h)) / 2;
        float nx = roundf(right ? ox + t : ox + a), ny = roundf(right ? oy + a : oy + t);
        doc_move(d, items[k], nx - n->x, ny - n->y);
        n->has_pos = 1;
    }
    free(items); free(slot); free(links); free(rank); free(state); free(back); free(stack);
    free(pos); free(bary); free(order); free(along); free(layer_at); free(layer_th);
}

static void fit_container(doc *d, int c, const painter *p) {
    node *n = &d->nodes[c];
    if (n->has_size || !doc_has_children(d, c)) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < d->nn; i++) {
        if (d->nodes[i].parent != c) continue;
        const node *k = &d->nodes[i];
        x0 = fminf(x0, k->x); y0 = fminf(y0, k->y);
        x1 = fmaxf(x1, k->x + k->w); y1 = fmaxf(y1, k->y + k->h);
    }
    float hw;
    header_h(p, n, &hw);
    float top = title_pad(n, p);
    float nw = fmaxf(x1 - x0 + 2 * PAD + (n->shape == SH_NODE ? NODE3D : 0), hw + 50);
    n->x = floorf(x0 - PAD);
    n->y = floorf(y0 - top);
    n->w = ceilf(x0 - PAD + nw) - n->x;
    n->h = ceilf(y1 + PAD) - n->y;
    n->has_pos = 1;
}

void dia_update(doc *d, const painter *p) {
    /* sizes from text */
    for (int i = 0; i < d->nn; i++) {
        node *n = &d->nodes[i];
        if (!n->has_size) natural(d, i, p, &n->w, &n->h);
    }
    /* participants and messages first: everything else goes beside them */
    seq_layout(d, p);
    /* containers that are placed but hold unplaced nodes: lay those out inside */
    int maxdepth = 0;
    for (int i = 0; i < d->nn; i++) { int k = doc_depth(d, i); if (k > maxdepth) maxdepth = k; }
    for (int depth = maxdepth; depth >= 0; depth--)
        for (int c = 0; c < d->nn; c++) {
            if (doc_depth(d, c) != depth || !d->nodes[c].has_pos || !doc_has_children(d, c)) continue;
            node *n = &d->nodes[c];
            float ox = n->x + PAD, oy = n->y + title_pad(n, p);
            /* below anything already placed inside */
            int placed = 0;
            for (int i = 0; i < d->nn; i++)
                if (d->nodes[i].parent == c && d->nodes[i].has_pos) { placed = 1; if (d->nodes[i].y + d->nodes[i].h + GAP_Y > oy) oy = d->nodes[i].y + d->nodes[i].h + GAP_Y; }
            (void)placed;
            place_level(d, c, p, ox, oy);
        }
    /* top level: below whatever is placed already */
    float ox = 40, oy = 40, fx0 = 1e9f, fy1 = -1e9f;
    int fixed = 0;
    for (int i = 0; i < d->nn; i++) {
        const node *n = &d->nodes[i];
        if (n->parent >= 0 || !n->has_pos) continue;
        fixed = 1;
        fx0 = fminf(fx0, n->x);
        fy1 = fmaxf(fy1, n->y + n->h);
    }
    if (fixed) {
        float sb = dia_seq_bottom(d);
        if (sb > fy1) fy1 = sb;
        ox = fx0; oy = fy1 + GAP_Y;
        /* in a sequence diagram, the rest (notes) goes to the right of the lifelines */
        float px1 = -1e9f, py0 = 1e9f;
        for (int i = 0; i < d->nn; i++)
            if (dia_is_participant(d, i)) { px1 = fmaxf(px1, d->nodes[i].x + d->nodes[i].w); py0 = fminf(py0, d->nodes[i].y); }
        for (int e = 0; e < d->ne; e++)
            if (dia_is_message(d, e) && d->edges[e].from == d->edges[e].to) px1 = fmaxf(px1, cx(&d->nodes[d->edges[e].from]) + 60);
        if (px1 > -1e8f) { ox = px1 + 60; oy = py0; }
    }
    place_level(d, -1, p, ox, oy);
    /* containers fit what they hold, deepest first */
    maxdepth = 0;
    for (int i = 0; i < d->nn; i++) { int k = doc_depth(d, i); if (k > maxdepth) maxdepth = k; }
    for (int depth = maxdepth; depth >= 0; depth--)
        for (int c = 0; c < d->nn; c++) if (doc_depth(d, c) == depth) fit_container(d, c, p);
    seq_layout(d, p);                                         /* frames follow their messages */
}

void dia_relayout(doc *d, const painter *p) {
    for (int i = 0; i < d->nn; i++) d->nodes[i].has_pos = 0;
    for (int e = 0; e < d->ne; e++) { d->edges[e].has_y = 0; doc_via_clear(&d->edges[e]); }
    dia_update(d, p);
}

/* ---- routing --------------------------------------------------------------------------- */

static int outline_kind(int sh) {        /* 0 box, 1 ellipse, 2 diamond */
    switch (sh) {
    case SH_USECASE: case SH_ELLIPSE: case SH_START: case SH_END: case SH_CLOUD: return 1;
    case SH_CHOICE: return 2;
    }
    return 0;
}

/* where the line from the centre of n toward (tx, ty) leaves its outline */
static void clip_out(const node *n, float tx, float ty, float *ox, float *oy) {
    float x = cx(n), y = cy(n), dx = tx - x, dy = ty - y;
    float hw = n->w / 2, hh = n->h / 2;
    if (n->shape == SH_NODE) { hw -= NODE3D / 2; x -= NODE3D / 2; y += NODE3D / 2; hh -= NODE3D / 2; dx = tx - x; dy = ty - y; }
    if (fabsf(dx) < 1e-3f && fabsf(dy) < 1e-3f) { *ox = x; *oy = y; return; }
    float t;
    switch (outline_kind(n->shape)) {
    case 1: t = 1.0f / sqrtf((dx * dx) / (hw * hw) + (dy * dy) / (hh * hh)); break;
    case 2: t = 1.0f / (fabsf(dx) / hw + fabsf(dy) / hh); break;
    default: {
        float tx1 = fabsf(dx) > 1e-6f ? hw / fabsf(dx) : 1e9f, ty1 = fabsf(dy) > 1e-6f ? hh / fabsf(dy) : 1e9f;
        t = fminf(tx1, ty1);
    }
    }
    if (t > 1) t = 1;                     /* the target is inside */
    *ox = x + dx * t;
    *oy = y + dy * t;
}

/* through the bend points; at right angles, turning between each two, if ortho */
static int bent_path(const doc *d, const edge *e, float *xy, int max) {
    const node *a = &d->nodes[e->from], *b = &d->nodes[e->to];
    int n = 0, cap = max / 2;
    float px = cx(a), py = cy(a);
    xy[n * 2] = px; xy[n * 2 + 1] = py; n++;
    for (int k = 0; k <= e->nvia && n < cap - 1; k++) {
        float qx = k < e->nvia ? e->via[2 * k] : cx(b), qy = k < e->nvia ? e->via[2 * k + 1] : cy(b);
        if (e->ortho && fabsf(qx - px) > 0.5f && fabsf(qy - py) > 0.5f && n < cap - 2) {
            /* across, then down; the last turn into the target goes the other way so it meets it square */
            int last = k == e->nvia;
            xy[n * 2] = last ? px : qx; xy[n * 2 + 1] = last ? qy : py; n++;
        }
        xy[n * 2] = qx; xy[n * 2 + 1] = qy; n++;
        px = qx; py = qy;
    }
    /* the ends: where the first and last legs cross the nodes' outlines */
    clip_out(a, xy[2], xy[3], &xy[0], &xy[1]);
    clip_out(b, xy[2 * n - 4], xy[2 * n - 3], &xy[2 * n - 2], &xy[2 * n - 1]);
    return n;
}

int dia_edge_path(const doc *d, int ei, float *xy, int max) {
    const edge *e = &d->edges[ei];
    const node *a = &d->nodes[e->from], *b = &d->nodes[e->to];
    if (max < 8) return 0;
    if (dia_is_message(d, ei)) {
        int nb;
        bar *bars = activations(d, &nb);
        float y = e->y;
        if (e->from == e->to) {
            float ax = lifeline_x(d, bars, nb, e->from, y - 1, 1e9f), bx = lifeline_x(d, bars, nb, e->from, y + SELF_H, 1e9f);
            float out = fmaxf(ax, bx) + 34;
            xy[0] = ax; xy[1] = y; xy[2] = out; xy[3] = y; xy[4] = out; xy[5] = y + SELF_H; xy[6] = bx; xy[7] = y + SELF_H;
            free(bars);
            return 4;
        }
        float ax = lifeline_x(d, bars, nb, e->from, y, cx(b)), bx = lifeline_x(d, bars, nb, e->to, y, cx(a));
        free(bars);
        xy[0] = ax; xy[1] = y; xy[2] = bx; xy[3] = y;
        return 2;
    }
    if (e->from == e->to) {               /* a loop over the top right corner */
        float x1 = a->x + a->w, y0 = a->y;
        float k = fminf(28, fminf(a->w, a->h) / 2);
        xy[0] = x1 - k; xy[1] = y0; xy[2] = x1 - k; xy[3] = y0 - 26; xy[4] = x1 + 26; xy[5] = y0 - 26;
        xy[6] = x1 + 26; xy[7] = y0 + k; xy[8] = x1; xy[9] = y0 + k;
        return max >= 10 ? 5 : 4;
    }
    if (e->nvia) return bent_path(d, e, xy, max);
    /* parallel edges between the same two nodes are spread apart */
    int count = 0, index = 0;
    for (int k = 0; k < d->ne; k++) {
        const edge *o = &d->edges[k];
        if ((o->from == e->from && o->to == e->to) || (o->from == e->to && o->to == e->from)) {
            if (k == ei) index = count;
            count++;
        }
    }
    float ax = cx(a), ay = cy(a), bx = cx(b), by = cy(b);
    if (e->ortho) {
        float dx = bx - ax, dy = by - ay;
        int vertical = fabsf(dy) - (a->h + b->h) / 2 > fabsf(dx) - (a->w + b->w) / 2;
        if (vertical) {
            float ox0 = fmaxf(a->x, b->x), ox1 = fminf(a->x + a->w, b->x + b->w);
            float sa = dy > 0 ? a->y + a->h : a->y, sb = dy > 0 ? b->y : b->y + b->h;
            if (ox1 - ox0 > 16) { float x = (ox0 + ox1) / 2; xy[0] = x; xy[1] = sa; xy[2] = x; xy[3] = sb; return 2; }
            float my = (sa + sb) / 2;
            xy[0] = ax; xy[1] = sa; xy[2] = ax; xy[3] = my; xy[4] = bx; xy[5] = my; xy[6] = bx; xy[7] = sb;
            return 4;
        } else {
            float oy0 = fmaxf(a->y, b->y), oy1 = fminf(a->y + a->h, b->y + b->h);
            float sa = dx > 0 ? a->x + a->w : a->x, sb = dx > 0 ? b->x : b->x + b->w;
            if (oy1 - oy0 > 16) { float y = (oy0 + oy1) / 2; xy[0] = sa; xy[1] = y; xy[2] = sb; xy[3] = y; return 2; }
            float mx = (sa + sb) / 2;
            xy[0] = sa; xy[1] = ay; xy[2] = mx; xy[3] = ay; xy[4] = mx; xy[5] = by; xy[6] = sb; xy[7] = by;
            return 4;
        }
    }
    if (count > 1) {
        float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
        if (len > 1) {
            float off = ((float)index - (float)(count - 1) / 2) * 16;
            /* the same side whichever way each edge points */
            float sgn = (e->from < e->to) ? 1.0f : -1.0f;
            float nx = -dy / len * off * sgn, ny = dx / len * off * sgn;
            ax += nx; ay += ny; bx += nx; by += ny;
        }
    }
    /* clip from the offset line: shift the node centres temporarily */
    node ta = *a, tb = *b;
    ta.x += ax - cx(a); ta.y += ay - cy(a);
    tb.x += bx - cx(b); tb.y += by - cy(b);
    clip_out(&ta, bx, by, &xy[0], &xy[1]);
    clip_out(&tb, ax, ay, &xy[2], &xy[3]);
    return 2;
}

static void path_point_at(const float *xy, int n, float frac, float *px, float *py, float *dx, float *dy) {
    float total = 0;
    for (int i = 1; i < n; i++) total += hypotf(xy[2 * i] - xy[2 * i - 2], xy[2 * i + 1] - xy[2 * i - 1]);
    float want = total * frac, run = 0;
    for (int i = 1; i < n; i++) {
        float sx = xy[2 * i] - xy[2 * i - 2], sy = xy[2 * i + 1] - xy[2 * i - 1], len = hypotf(sx, sy);
        if (run + len >= want || i == n - 1) {
            float t = len > 0 ? (want - run) / len : 0;
            if (t > 1) t = 1;
            *px = xy[2 * i - 2] + sx * t; *py = xy[2 * i - 1] + sy * t;
            *dx = len > 0 ? sx / len : 1; *dy = len > 0 ? sy / len : 0;
            return;
        }
        run += len;
    }
    *px = xy[0]; *py = xy[1]; *dx = 1; *dy = 0;
}

void dia_edge_label_at(const doc *d, int e, float *x, float *y) {
    float xy[DIA_PATH_MAX], dx, dy;
    int n = dia_edge_path(d, e, xy, DIA_PATH_MAX);
    if (dia_is_message(d, e)) {
        if (d->edges[e].from == d->edges[e].to) { *x = xy[2] + 6; *y = xy[1] + 4; return; }
        *x = (xy[0] + xy[2]) / 2; *y = xy[1] - 6;
        return;
    }
    path_point_at(xy, n, 0.5f, x, y, &dx, &dy);
}

/* ---- hit testing ------------------------------------------------------------------------ */

static int draw_order(const doc *d, int *order) {
    /* containers by depth, then the rest by depth: later is on top */
    int n = 0, maxdepth = 0;
    for (int i = 0; i < d->nn; i++) { int k = doc_depth(d, i); if (k > maxdepth) maxdepth = k; }
    for (int pass = 0; pass < 2; pass++)
        for (int depth = 0; depth <= maxdepth; depth++)
            for (int i = 0; i < d->nn; i++) {
                int cont = doc_has_children(d, i) || dia_is_span_frame(d, i) || d->nodes[i].shape == SH_BOUNDARY ||
                           (d->nodes[i].shape == SH_FRAME);
                if (cont == !pass && doc_depth(d, i) == depth) order[n++] = i;
            }
    return n;
}

static int inside(const node *n, float x, float y, float slack) {
    return x >= n->x - slack && y >= n->y - slack && x < n->x + n->w + slack && y < n->y + n->h + slack;
}

int dia_node_at(const doc *d, float x, float y) {
    if (!d->nn) return -1;
    int *order = xmalloc(sizeof(int) * (size_t)d->nn);
    int n = draw_order(d, order), hit = -1;
    for (int k = n - 1; k >= 0 && hit < 0; k--) {
        int i = order[k];
        const node *nd = &d->nodes[i];
        if (!inside(nd, x, y, 0)) continue;
        /* frames, boundaries and filled containers are hit on their edge or title only, so you can draw inside */
        if (nd->shape == SH_FRAME || nd->shape == SH_BOUNDARY || dia_is_span_frame(d, i)) {
            float in = 8;
            int border = x < nd->x + in || y < nd->y + in || x > nd->x + nd->w - in || y > nd->y + nd->h - in;
            if (!border && y > nd->y + 28) continue;
        }
        hit = i;
    }
    free(order);
    return hit;
}

static float seg_dist(float px, float py, float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    float t = l2 > 0 ? ((px - x0) * dx + (py - y0) * dy) / l2 : 0;
    if (t < 0) t = 0; else if (t > 1) t = 1;
    return hypotf(px - (x0 + dx * t), py - (y0 + dy * t));
}

int dia_edge_at(const doc *d, float x, float y, float tol) {
    int best = -1;
    float bd = tol;
    for (int e = 0; e < d->ne; e++) {
        float xy[DIA_PATH_MAX];
        int n = dia_edge_path(d, e, xy, DIA_PATH_MAX);
        for (int i = 1; i < n; i++) {
            float dist = seg_dist(x, y, xy[2 * i - 2], xy[2 * i - 1], xy[2 * i], xy[2 * i + 1]);
            if (dist < bd) { bd = dist; best = e; }
        }
        if (d->edges[e].label[0]) {
            float lx, ly;
            dia_edge_label_at(d, e, &lx, &ly);
            if (fabsf(x - lx) < 30 && fabsf(y - ly) < 10 && best < 0) best = e;
        }
    }
    return best;
}

void dia_bounds(const doc *d, const painter *p, float *x0, float *y0, float *x1, float *y1) {
    float a = 1e9f, b = 1e9f, c = -1e9f, e = -1e9f;
    for (int i = 0; i < d->nn; i++) {
        const node *n = &d->nodes[i];
        a = fminf(a, n->x); b = fminf(b, n->y); c = fmaxf(c, n->x + n->w); e = fmaxf(e, n->y + n->h);
        if (SHAPES[n->shape].unlabelled && n->label[0]) c = fmaxf(c, n->x + n->w + 6 + tw(p, n->label, -1, FS_BODY, 0));
    }
    for (int k = 0; k < d->ne; k++) {
        float xy[DIA_PATH_MAX];
        int n = dia_edge_path(d, k, xy, DIA_PATH_MAX);
        for (int i = 0; i < n; i++) { a = fminf(a, xy[2 * i]); c = fmaxf(c, xy[2 * i]); b = fminf(b, xy[2 * i + 1]); e = fmaxf(e, xy[2 * i + 1]); }
        if (d->edges[k].label[0]) {
            float lx, ly, w = tw(p, d->edges[k].label, -1, FS_BODY, 0);
            dia_edge_label_at(d, k, &lx, &ly);
            a = fminf(a, lx - w / 2 - 6); c = fmaxf(c, lx + w + 6); b = fminf(b, ly - 16);
        }
    }
    float sb = dia_seq_bottom(d);
    if (sb > e) e = sb;
    if (a > c) { a = b = 0; c = e = 100; }
    *x0 = a; *y0 = b; *x1 = c; *y1 = e;
}

/* ---- drawing ---------------------------------------------------------------------------- */

static void dline(const painter *p, float x0, float y0, float x1, float y1, uint32_t col, float w, int dashed) {
    if (!dashed) { float xy[4] = { x0, y0, x1, y1 }; p->poly(p->ctx, xy, 2, 0, 0, col, w); return; }
    float dx = x1 - x0, dy = y1 - y0, len = hypotf(dx, dy);
    if (len < 0.01f) return;
    float on = 6, off = 4;
    for (float t = 0; t < len; t += on + off) {
        float t1 = fminf(t + on, len);
        float xy[4] = { x0 + dx * t / len, y0 + dy * t / len, x0 + dx * t1 / len, y0 + dy * t1 / len };
        p->poly(p->ctx, xy, 2, 0, 0, col, w);
    }
}

static void dpolyline(const painter *p, const float *xy, int n, uint32_t col, float w, int dashed) {
    if (!dashed) { p->poly(p->ctx, xy, n, 0, 0, col, w); return; }
    for (int i = 1; i < n; i++) dline(p, xy[2 * i - 2], xy[2 * i - 1], xy[2 * i], xy[2 * i + 1], col, w, 1);
}

static void text_at(const painter *p, float x, float top, const char *s, int n, float size, int style, uint32_t col, int align /* -1 left 0 centre */) {
    if (n < 0) n = (int)strlen(s);
    if (!n) return;
    char tmp[512];
    s = guil(s, &n, tmp, sizeof tmp);
    float w = tw(p, s, n, size, style);
    float tx = align == 0 ? x - w / 2 : x;
    p->text(p->ctx, tx, top + ASC(size) + (LH(size) - size) / 2 - 1, s, n, size, style, col);
}

static uint32_t def_fill(int sh) {
    switch (sh) {
    case SH_CLASS: case SH_OBJECT: case SH_CHOICE: return 0xFFFFF8E6u;
    case SH_INTERFACE: return 0xFFEAF5EAu;
    case SH_ENUM: return 0xFFF2EDFAu;
    case SH_PACKAGE: case SH_NODE: return 0xFFF2F4F7u;
    case SH_NOTE: return 0xFFFFF3B0u;
    case SH_USECASE: case SH_LIFELINE: case SH_STATE: case SH_ACTION: case SH_COMPONENT: return 0xFFEAF2FEu;
    case SH_START: case SH_END: case SH_FORK: return INK_TEXT;
    case SH_DATABASE: case SH_QUEUE: return 0xFFFFEFE3u;
    case SH_CLOUD: return 0xFFF0F6FFu;
    case SH_ARTIFACT: case SH_RECT: case SH_ELLIPSE: return 0xFFFFFFFFu;
    }
    return 0;                             /* actor, boundary, frame, text: none */
}

/* the label and body centred in a box */
static void centred_block(const painter *p, const node *n, float x, float y, float w, float h, uint32_t tc, int sep_line, uint32_t lc) {
    char st[256];
    stereo_text(n, st, sizeof st);
    line l[MAXL], body[MAXL];
    int nl = label_lines(n, l, MAXL), nb = split_lines(n->body, body, MAXL);
    float hh = header_h(p, n, NULL), bh = LH(FS_BODY) * (float)text_lines(body, nb);
    float gap = nb && sep_line ? 10 : 0;
    float ty = y + (h - hh - bh - gap) / 2;
    float mid = x + w / 2;
    if (st[0]) { text_at(p, mid, ty, st, -1, FS_SMALL, 0, tc, 0); ty += LH(FS_SMALL); }
    for (int i = 0; i < nl; i++) { text_at(p, mid, ty, l[i].s, l[i].n, FS_LABEL, label_style(n), tc, 0); ty += LH(FS_LABEL); }
    if (nb && sep_line) { dline(p, x, ty + gap / 2, x + w, ty + gap / 2, lc, 1, 0); ty += gap; }
    for (int i = 0; i < nb; i++) {
        if (is_sep(body[i])) continue;
        text_at(p, mid, ty, body[i].s, body[i].n, FS_BODY, 0, tc, 0);
        ty += LH(FS_BODY);
    }
}

/* the title at the top left of a container */
static float title_block(const painter *p, const node *n, float x, float y, uint32_t tc) {
    char st[256];
    stereo_text(n, st, sizeof st);
    line l[MAXL];
    int nl = label_lines(n, l, MAXL);
    if (st[0]) { text_at(p, x, y, st, -1, FS_SMALL, 0, tc, -1); y += LH(FS_SMALL); }
    for (int i = 0; i < nl; i++) { text_at(p, x, y, l[i].s, l[i].n, FS_LABEL, label_style(n), tc, -1); y += LH(FS_LABEL); }
    return y;
}

static void cylinder(const painter *p, float x, float y, float w, float h, float cap, uint32_t fill, uint32_t lc) {
    /* the body as one outline: top half-ellipse is drawn as a full ellipse after */
    float pts[2 * 80];
    int n = 0;
    float rx = w / 2, ry = cap / 2, ccx = x + rx;
    for (int i = 0; i <= 32; i++) {   /* bottom: left to right along the lower half of the bottom ellipse */
        float a = PI - PI * (float)i / 32;
        pts[2 * n] = ccx + rx * cosf(a); pts[2 * n + 1] = y + h - ry + ry * sinf(a); n++;
    }
    for (int i = 0; i <= 32; i++) {   /* top: right to left along the upper half */
        float a = -PI * (float)i / 32;
        pts[2 * n] = ccx + rx * cosf(a); pts[2 * n + 1] = y + ry + ry * sinf(a); n++;
    }
    p->poly(p->ctx, pts, n, 1, fill, lc, 1.3f);
    p->ellipse(p->ctx, x, y, w, cap, fill, lc, 1.3f);
}

/* a frame's name tag: drawn with the frame, and again over the lifelines' activation bars */
static void frame_tag(const node *n, const painter *p) {
    uint32_t fill = n->fill ? n->fill : def_fill(n->shape);
    uint32_t lc = n->line ? n->line : INK, tc = n->text ? n->text : INK_TEXT;
    float lw, hh = header_h(p, n, &lw);
    float tw2 = lw + 22, th = hh + 8, x = n->x, y = n->y;
    float tag[] = { x, y, x + tw2, y, x + tw2, y + th - 7, x + tw2 - 7, y + th, x, y + th };
    p->poly(p->ctx, tag, 5, 1, fill ? fill : PAPER, lc, 1.2f);
    title_block(p, n, x + 8, y + 4, tc);
}

static void draw_node(const doc *d, int i, const painter *p) {
    const node *n = &d->nodes[i];
    uint32_t fill = n->fill ? n->fill : def_fill(n->shape);
    uint32_t lc = n->line ? n->line : INK;
    uint32_t tc = n->text ? n->text : INK_TEXT;
    float x = n->x, y = n->y, w = n->w, h = n->h;
    int holds = doc_has_children(d, i);
    line body[MAXL];
    int nb = split_lines(n->body, body, MAXL);
    switch (n->shape) {
    case SH_CLASS: case SH_INTERFACE: case SH_ENUM: case SH_OBJECT: {
        p->rect(p->ctx, x, y, w, h, 2, fill, lc, 1.3f);
        char st[256];
        stereo_text(n, st, sizeof st);
        line l[MAXL];
        int nl = label_lines(n, l, MAXL);
        float ty = y + 8, mid = x + w / 2;
        if (st[0]) { text_at(p, mid, ty, st, -1, FS_SMALL, 0, tc, 0); ty += LH(FS_SMALL); }
        int style = n->shape == SH_OBJECT ? 0 : TS_BOLD;
        if (n->shape == SH_CLASS && !strcmp(n->stereo, "abstract")) style |= TS_ITALIC;
        for (int k = 0; k < nl; k++) {
            text_at(p, mid, ty, l[k].s, l[k].n, FS_LABEL, style, tc, 0);
            if (n->shape == SH_OBJECT) {
                float lw = tw(p, l[k].s, l[k].n, FS_LABEL, style);
                dline(p, mid - lw / 2, ty + LH(FS_LABEL) - 2, mid + lw / 2, ty + LH(FS_LABEL) - 2, tc, 1, 0);
            }
            ty += LH(FS_LABEL);
        }
        ty += 6;
        int comps = nb ? 1 : n->shape == SH_OBJECT ? 0 : n->shape == SH_ENUM ? 1 : 2;
        if (comps) dline(p, x, ty, x + w, ty, lc, 1, 0);
        if (!nb) { if (comps == 2) dline(p, x, ty + 12, x + w, ty + 12, lc, 1, 0); break; }
        ty += 6;
        for (int k = 0; k < nb; k++) {
            if (is_sep(body[k])) { ty += 6; dline(p, x, ty, x + w, ty, lc, 1, 0); ty += 6; continue; }
            text_at(p, x + 10, ty, body[k].s, body[k].n, FS_BODY, 0, tc, -1);
            ty += LH(FS_BODY);
        }
        break;
    }
    case SH_NOTE: {
        float f = 12;
        float pts[] = { x, y, x + w - f, y, x + w, y + f, x + w, y + h, x, y + h };
        p->poly(p->ctx, pts, 5, 1, fill, lc, 1.2f);
        float fold[] = { x + w - f, y, x + w - f, y + f, x + w, y + f };
        p->poly(p->ctx, fold, 3, 0, 0, lc, 1.2f);
        float ty = y + 8;
        line l[MAXL];
        int nl = label_lines(n, l, MAXL);
        for (int k = 0; k < nl; k++) { text_at(p, x + 10, ty, l[k].s, l[k].n, FS_BODY, TS_BOLD, tc, -1); ty += LH(FS_BODY); }
        for (int k = 0; k < nb; k++) { if (!is_sep(body[k])) text_at(p, x + 10, ty, body[k].s, body[k].n, FS_BODY, 0, tc, -1); ty += LH(FS_BODY); }
        break;
    }
    case SH_PACKAGE: {
        float tabw, tabh = 22;
        header_h(p, n, &tabw);
        tabw = fminf(tabw + 20, w * 0.8f);
        p->rect(p->ctx, x, y, tabw, tabh, 0, fill, lc, 1.3f);
        p->rect(p->ctx, x, y + tabh - 1, w, h - tabh + 1, 0, fill, lc, 1.3f);
        line l[MAXL];
        int nl = label_lines(n, l, MAXL);
        if (nl) text_at(p, x + 10, y + 3, l[0].s, l[0].n, FS_LABEL, TS_BOLD, tc, -1);
        if (!holds) {
            float ty = y + tabh + (h - tabh - LH(FS_BODY) * (float)text_lines(body, nb)) / 2;
            for (int k = 0; k < nb; k++) { if (!is_sep(body[k])) { text_at(p, x + w / 2, ty, body[k].s, body[k].n, FS_BODY, 0, tc, 0); ty += LH(FS_BODY); } }
        }
        break;
    }
    case SH_ACTOR: {
        float mid = x + w / 2, hr = 7;
        p->ellipse(p->ctx, mid - hr, y + 2, 2 * hr, 2 * hr, fill ? fill : PAPER, lc, 1.5f);
        dline(p, mid, y + 2 + 2 * hr, mid, y + 34, lc, 1.5f, 0);
        dline(p, mid - 13, y + 22, mid + 13, y + 22, lc, 1.5f, 0);
        dline(p, mid, y + 34, mid - 11, y + 50, lc, 1.5f, 0);
        dline(p, mid, y + 34, mid + 11, y + 50, lc, 1.5f, 0);
        char st[256];
        stereo_text(n, st, sizeof st);
        float ty = y + 54;
        if (st[0]) { text_at(p, mid, ty, st, -1, FS_SMALL, 0, tc, 0); ty += LH(FS_SMALL); }
        line l[MAXL];
        int nl = label_lines(n, l, MAXL);
        for (int k = 0; k < nl; k++) { text_at(p, mid, ty, l[k].s, l[k].n, FS_LABEL, 0, tc, 0); ty += LH(FS_LABEL); }
        break;
    }
    case SH_USECASE: case SH_ELLIPSE:
        p->ellipse(p->ctx, x, y, w, h, fill, lc, 1.3f);
        centred_block(p, n, x, y, w, h, tc, 0, lc);
        break;
    case SH_BOUNDARY:
        p->rect(p->ctx, x, y, w, h, 0, fill, lc, 1.4f);
        title_block(p, n, x + 12, y + 8, tc);
        break;
    case SH_FRAME:
        p->rect(p->ctx, x, y, w, h, 0, fill, lc, 1.2f);
        frame_tag(n, p);
        break;
    case SH_LIFELINE:
        p->rect(p->ctx, x, y, w, h, 2, fill, lc, 1.3f);
        centred_block(p, n, x, y, w, h, tc, 0, lc);
        break;
    case SH_STATE: {
        p->rect(p->ctx, x, y, w, h, 12, fill, lc, 1.3f);
        if (holds) { float ty = title_block(p, n, x + 12, y + 8, tc); dline(p, x, ty + 4, x + w, ty + 4, lc, 1, 0); }
        else if (!nb) centred_block(p, n, x, y, w, h, tc, 0, lc);
        else {
            float ty = y + 10, mid = x + w / 2;
            line l[MAXL];
            int nl = label_lines(n, l, MAXL);
            for (int k = 0; k < nl; k++) { text_at(p, mid, ty, l[k].s, l[k].n, FS_LABEL, 0, tc, 0); ty += LH(FS_LABEL); }
            ty += 4;
            dline(p, x, ty, x + w, ty, lc, 1, 0);
            ty += 4;
            for (int k = 0; k < nb; k++) { if (!is_sep(body[k])) { text_at(p, x + 12, ty, body[k].s, body[k].n, FS_BODY, 0, tc, -1); ty += LH(FS_BODY); } }
        }
        break;
    }
    case SH_START: p->ellipse(p->ctx, x, y, w, h, fill, 0, 0); break;
    case SH_END:
        p->ellipse(p->ctx, x, y, w, h, PAPER, lc, 1.5f);
        p->ellipse(p->ctx, x + 5, y + 5, w - 10, h - 10, fill, 0, 0);
        break;
    case SH_CHOICE: {
        float pts[] = { x + w / 2, y, x + w, y + h / 2, x + w / 2, y + h, x, y + h / 2 };
        p->poly(p->ctx, pts, 4, 1, fill, lc, 1.3f);
        break;
    }
    case SH_FORK: p->rect(p->ctx, x, y, w, h, 2, fill, 0, 0); break;
    case SH_ACTION:
        p->rect(p->ctx, x, y, w, h, fminf(14, h / 2), fill, lc, 1.3f);
        centred_block(p, n, x, y, w, h, tc, 0, lc);
        break;
    case SH_COMPONENT: {
        p->rect(p->ctx, x, y, w, h, 2, fill, lc, 1.3f);
        float ix = x + w - 26, iy = y + 8;              /* the component icon */
        p->rect(p->ctx, ix + 4, iy, 16, 18, 0, fill, lc, 1);
        p->rect(p->ctx, ix, iy + 3, 9, 4, 0, fill, lc, 1);
        p->rect(p->ctx, ix, iy + 11, 9, 4, 0, fill, lc, 1);
        if (holds) title_block(p, n, x + 12, y + 8, tc);
        else centred_block(p, n, x, y, w - 18, h, tc, 0, lc);
        break;
    }
    case SH_NODE: {
        float k = NODE3D;
        float top[] = { x, y + k, x + k, y, x + w, y, x + w - k, y + k };
        float side[] = { x + w - k, y + k, x + w, y, x + w, y + h - k, x + w - k, y + h };
        uint32_t shade = (fill & 0xFF000000u) | (((fill >> 16 & 255) * 9 / 10) << 16) | (((fill >> 8 & 255) * 9 / 10) << 8) | ((fill & 255) * 9 / 10);
        p->poly(p->ctx, top, 4, 1, shade, lc, 1.2f);
        p->poly(p->ctx, side, 4, 1, shade, lc, 1.2f);
        p->rect(p->ctx, x, y + k, w - k, h - k, 0, fill, lc, 1.3f);
        if (holds) title_block(p, n, x + 10, y + k + 7, tc);
        else centred_block(p, n, x, y + k, w - k, h - k, tc, 0, lc);
        break;
    }
    case SH_DATABASE: {
        float cap = fminf(16, h / 3);
        cylinder(p, x, y, w, h, cap, fill, lc);
        centred_block(p, n, x, y + cap, w, h - cap, tc, 0, lc);
        break;
    }
    case SH_QUEUE: {
        float cap = fminf(14, w / 4), ry = h / 2;
        float pts[2 * 70];
        int m = 0;
        for (int k = 0; k <= 32; k++) {        /* left cap: top, round the left, to the bottom */
            float a = -PI / 2 - PI * (float)k / 32;
            pts[2 * m] = x + cap / 2 + cap / 2 * cosf(a); pts[2 * m + 1] = y + ry + ry * sinf(a); m++;
        }
        for (int k = 0; k <= 32; k++) {        /* right cap: bottom, round the right, to the top */
            float a = PI / 2 - PI * (float)k / 32;
            pts[2 * m] = x + w - cap / 2 + cap / 2 * cosf(a); pts[2 * m + 1] = y + ry + ry * sinf(a); m++;
        }
        p->poly(p->ctx, pts, m, 1, fill, lc, 1.3f);
        p->ellipse(p->ctx, x + w - cap, y, cap, h, fill, lc, 1.3f);
        centred_block(p, n, x, y, w - cap, h, tc, 0, lc);
        break;
    }
    case SH_CLOUD: {
        if (holds) {                       /* a region: rounded, with a small cloud by its title */
            p->rect(p->ctx, x, y, w, h, 16, fill, lc, 1.3f);
            float ix = x + 14, iy = y + 9;
            p->ellipse(p->ctx, ix, iy + 5, 12, 9, PAPER, lc, 1);
            p->ellipse(p->ctx, ix + 10, iy + 5, 12, 9, PAPER, lc, 1);
            p->ellipse(p->ctx, ix + 5, iy, 12, 11, PAPER, lc, 1);
            p->rect(p->ctx, ix + 3, iy + 6, 16, 7, 0, PAPER, 0, 0);
            title_block(p, n, x + 42, y + 8, tc);
            break;
        }
        /* bumps around an ellipse */
        float pts[2 * 200];
        int m = 0, bumps = 9;
        float ccx = x + w / 2, ccy = y + h / 2, rx = w / 2 * 0.86f, ry = h / 2 * 0.80f;
        for (int b = 0; b < bumps; b++) {
            float a0 = 2 * PI * (float)b / (float)bumps, a1 = 2 * PI * (float)(b + 1) / (float)bumps, am = (a0 + a1) / 2;
            float x0 = ccx + rx * cosf(a0), y0 = ccy + ry * sinf(a0), x1 = ccx + rx * cosf(a1), y1 = ccy + ry * sinf(a1);
            float qx = ccx + rx * 1.32f * cosf(am), qy = ccy + ry * 1.36f * sinf(am);
            for (int s = 0; s < 16; s++) {
                float t = (float)s / 16, u = 1 - t;
                pts[2 * m] = u * u * x0 + 2 * u * t * qx + t * t * x1;
                pts[2 * m + 1] = u * u * y0 + 2 * u * t * qy + t * t * y1;
                m++;
            }
        }
        p->poly(p->ctx, pts, m, 1, fill, lc, 1.3f);
        centred_block(p, n, x, y, w, h, tc, 0, lc);
        break;
    }
    case SH_ARTIFACT: {
        p->rect(p->ctx, x, y, w, h, 0, fill, lc, 1.3f);
        float ix = x + w - 22, iy = y + 7, f = 5;
        float doc_[] = { ix, iy, ix + 9, iy, ix + 9 + f, iy + f, ix + 9 + f, iy + 18, ix, iy + 18 };
        p->poly(p->ctx, doc_, 5, 1, fill, lc, 1);
        centred_block(p, n, x, y, w - 16, h, tc, 0, lc);
        break;
    }
    case SH_RECT:
        p->rect(p->ctx, x, y, w, h, 3, fill, lc, 1.3f);
        if (holds) title_block(p, n, x + 12, y + 8, tc);
        else centred_block(p, n, x, y, w, h, tc, 0, lc);
        break;
    case SH_TEXT:
        if (fill) p->rect(p->ctx, x, y, w, h, 0, fill, 0, 0);
        centred_block(p, n, x, y, w, h, tc, 0, lc);
        break;
    }
    /* unlabelled shapes show a label beside them when they have one */
    if (SHAPES[n->shape].unlabelled && n->label[0]) {
        line l[MAXL];
        int nl = label_lines(n, l, MAXL);
        float ty = n->shape == SH_FORK && d->dir != DIR_RIGHT ? y - LH(FS_BODY) * (float)nl - 2 : y + h / 2 - LH(FS_BODY) * (float)nl / 2;
        float tx = n->shape == SH_FORK && d->dir != DIR_RIGHT ? x + w + 6 : x + w + 6;
        if (n->shape == SH_FORK && d->dir != DIR_RIGHT) ty = y - 2 - LH(FS_BODY) * (float)nl + LH(FS_BODY);
        for (int k = 0; k < nl; k++) { text_at(p, tx, ty, l[k].s, l[k].n, FS_BODY, 0, tc, -1); ty += LH(FS_BODY); }
    }
}

/* arrowheads and diamonds: at (x, y), pointing along (dx, dy); returns how far back the line should stop */
static float end_mark(const painter *p, int kind, float x, float y, float dx, float dy, uint32_t col) {
    float nx = -dy, ny = dx;
    switch (kind) {
    case 1: {   /* open */
        float L = 11, W = 5.5f;
        float pts[] = { x - dx * L + nx * W, y - dy * L + ny * W, x, y, x - dx * L - nx * W, y - dy * L - ny * W };
        p->poly(p->ctx, pts, 3, 0, 0, col, 1.4f);
        return 0;
    }
    case 2: {   /* filled */
        float L = 12, W = 5;
        float pts[] = { x, y, x - dx * L + nx * W, y - dy * L + ny * W, x - dx * L - nx * W, y - dy * L - ny * W };
        p->poly(p->ctx, pts, 3, 1, col, col, 1);
        return L - 1;
    }
    case 3: {   /* hollow triangle */
        float L = 15, W = 8;
        float pts[] = { x, y, x - dx * L + nx * W, y - dy * L + ny * W, x - dx * L - nx * W, y - dy * L - ny * W };
        p->poly(p->ctx, pts, 3, 1, PAPER, col, 1.3f);
        return L;
    }
    case 4: case 5: {   /* diamond: hollow, filled */
        float L = 22, W = 6.5f;
        float pts[] = { x, y, x - dx * L / 2 + nx * W, y - dy * L / 2 + ny * W, x - dx * L, y - dy * L,
                        x - dx * L / 2 - nx * W, y - dy * L / 2 - ny * W };
        p->poly(p->ctx, pts, 4, 1, kind == 5 ? col : PAPER, col, 1.3f);
        return L;
    }
    }
    return 0;
}

static void edge_ends(int arrow, int *at_from, int *at_to) {
    *at_from = 0; *at_to = 0;
    switch (arrow) {
    case AR_NAV: case AR_DEP: *at_to = 1; break;
    case AR_SYNC: *at_to = 2; break;
    case AR_BOTH: *at_to = 1; *at_from = 1; break;
    case AR_INHERIT: case AR_REALIZE: *at_to = 3; break;
    case AR_AGGREG: *at_from = 4; break;
    case AR_COMPOSE: *at_from = 5; break;
    }
}

static void label_box(const painter *p, float x, float top, const char *s, float size, uint32_t col, int align) {
    line l[MAXL];
    int nl = split_lines(s, l, MAXL);
    float w = 0;
    for (int k = 0; k < nl; k++) { float a = tw(p, l[k].s, l[k].n, size, 0); if (a > w) w = a; }
    float h = LH(size) * (float)nl;
    float bx = align == 0 ? x - w / 2 : x;
    p->rect(p->ctx, bx - 3, top, w + 6, h, 3, 0xE6FFFFFFu, 0, 0);
    for (int k = 0; k < nl; k++) text_at(p, align == 0 ? x : x, top + LH(size) * (float)k, l[k].s, l[k].n, size, 0, col, align);
}

static void draw_edge(const doc *d, int ei, const painter *p, int labels) {
    const edge *e = &d->edges[ei];
    uint32_t col = e->line ? e->line : INK;
    float xy[DIA_PATH_MAX];
    int n = dia_edge_path(d, ei, xy, DIA_PATH_MAX);
    if (n < 2) return;
    int af, at;
    edge_ends(e->arrow, &af, &at);
    if (!labels) {
        float pts[16];
        memcpy(pts, xy, sizeof(float) * 2 * (size_t)n);
        float dx = xy[2 * n - 2] - xy[2 * n - 4], dy = xy[2 * n - 1] - xy[2 * n - 3], len = hypotf(dx, dy);
        if (len > 0.01f) { dx /= len; dy /= len; } else { dx = 1; dy = 0; }
        float back = end_mark(p, at, xy[2 * n - 2], xy[2 * n - 1], dx, dy, col);
        if (back > 0 && back < len) { pts[2 * n - 2] -= dx * back; pts[2 * n - 1] -= dy * back; }
        float fx = xy[0] - xy[2], fy = xy[1] - xy[3], fl = hypotf(fx, fy);
        if (fl > 0.01f) { fx /= fl; fy /= fl; } else { fx = -1; fy = 0; }
        back = end_mark(p, af, xy[0], xy[1], fx, fy, col);
        if (back > 0 && back < fl) { pts[0] -= fx * back; pts[1] -= fy * back; }
        dpolyline(p, pts, n, col, 1.3f, arrow_dashed(e->arrow));
        return;
    }
    if (e->label[0]) {
        float lx, ly;
        dia_edge_label_at(d, ei, &lx, &ly);
        line l[MAXL];
        int nl = split_lines(e->label, l, MAXL);
        if (dia_is_message(d, ei)) {
            if (e->from == e->to) label_box(p, lx, ly - LH(FS_BODY) * (float)nl / 2 - 6, e->label, FS_BODY, INK_TEXT, -1);
            else label_box(p, lx, ly - LH(FS_BODY) * (float)nl + 2, e->label, FS_BODY, INK_TEXT, 0);
        } else label_box(p, lx, ly - LH(FS_BODY) * (float)nl / 2, e->label, FS_BODY, INK_TEXT, 0);
    }
    for (int end = 0; end < 2; end++) {
        const char *s = end ? e->head : e->tail;
        if (!s[0]) continue;
        float px = end ? xy[2 * n - 2] : xy[0], py = end ? xy[2 * n - 1] : xy[1];
        float qx = end ? xy[2 * n - 4] : xy[2], qy = end ? xy[2 * n - 3] : xy[3];
        float dx = qx - px, dy = qy - py, len = hypotf(dx, dy);
        if (len > 0.01f) { dx /= len; dy /= len; }
        float w = tw(p, s, -1, FS_SMALL, 0);
        /* along the line, then to one side of it */
        float ax = px + dx * 16, ay = py + dy * 16;
        float sx = -dy, sy = dx;
        if (sy > 0 || (fabsf(sy) < 1e-3f && sx < 0)) { sx = -sx; sy = -sy; }   /* above / right */
        ax += sx * 10; ay += sy * 10;
        float lx = sx < -0.3f ? ax - w : sx > 0.3f ? ax : ax - w / 2;
        text_at(p, lx, ay - LH(FS_SMALL) / 2, s, -1, FS_SMALL, 0, INK_TEXT, -1);
    }
}

static void draw_dividers(const doc *d, const painter *p) {
    for (int e = 0; e < d->ne; e++) {
        const edge *m = &d->edges[e];
        if (!m->divider[0] || !dia_is_message(d, e)) continue;
        int best = -1;
        float area = 1e18f;
        for (int i = 0; i < d->nn; i++) {
            if (!dia_is_span_frame(d, i)) continue;
            int a, b;
            span_range(d, i, &a, &b);
            if (e < a || e > b) continue;
            float ar = d->nodes[i].w * d->nodes[i].h;
            if (ar < area) { area = ar; best = i; }
        }
        float y = m->y - 46;
        float x0, x1;
        if (best >= 0) { x0 = d->nodes[best].x; x1 = x0 + d->nodes[best].w; }
        else { float a = cx(&d->nodes[m->from]), b = cx(&d->nodes[m->to]); x0 = fminf(a, b) - 30; x1 = fmaxf(a, b) + 30; }
        uint32_t col = best >= 0 && d->nodes[best].line ? d->nodes[best].line : INK;
        dline(p, x0, y, x1, y, col, 1, 1);
        label_box(p, x0 + 8, y + 2, m->divider, FS_BODY, INK_TEXT, -1);   /* on a backing, over the bars */
    }
}

void dia_draw(const doc *d, const painter *p) {
    if (!d->nn) return;
    int *order = xmalloc(sizeof(int) * (size_t)d->nn);
    int n = draw_order(d, order);
    int first_leaf = n;
    for (int k = 0; k < n; k++) {
        int i = order[k];
        int cont = doc_has_children(d, i) || dia_is_span_frame(d, i) || d->nodes[i].shape == SH_BOUNDARY || d->nodes[i].shape == SH_FRAME;
        if (!cont) { first_leaf = k; break; }
        draw_node(d, i, p);
    }
    /* lifelines */
    float bottom = dia_seq_bottom(d);
    for (int i = 0; i < d->nn; i++)
        if (dia_is_participant(d, i)) {
            const node *nd = &d->nodes[i];
            dline(p, cx(nd), nd->y + nd->h, cx(nd), bottom, nd->line ? nd->line : 0xFF7A8794u, 1.1f, 1);
        }
    /* activation bars over them, the deeper ones on top */
    int nb;
    bar *bars = activations(d, &nb);
    for (int depth = 0, more = 1; more; depth++) {
        more = 0;
        for (int k = 0; k < nb; k++) {
            if (bars[k].depth > depth) more = 1;
            if (bars[k].depth != depth) continue;
            const node *nd = &d->nodes[bars[k].node];
            p->rect(p->ctx, bar_x(d, &bars[k]), bars[k].y0, BAR_W, bars[k].y1 - bars[k].y0, 0, PAPER, nd->line ? nd->line : INK, 1);
        }
    }
    if (nb) for (int i = 0; i < d->nn; i++) if (dia_is_span_frame(d, i)) frame_tag(&d->nodes[i], p);
    free(bars);
    for (int e = 0; e < d->ne; e++) draw_edge(d, e, p, 0);
    for (int k = first_leaf; k < n; k++) draw_node(d, order[k], p);
    draw_dividers(d, p);
    for (int e = 0; e < d->ne; e++) draw_edge(d, e, p, 1);
    free(order);
}

void dia_arrow_sample(const painter *p, int arrow, float x0, float y, float x1, uint32_t col) {
    int af, at;
    edge_ends(arrow, &af, &at);
    float a = x0, b = x1;
    float back = end_mark(p, at, x1, y, 1, 0, col);
    b -= back;
    back = end_mark(p, af, x0, y, -1, 0, col);
    a += back;
    dline(p, a, y, b, y, col, 1.3f, arrow_dashed(arrow));
}

void dia_draw_node(const doc *d, int i, const painter *p) { draw_node(d, i, p); }
