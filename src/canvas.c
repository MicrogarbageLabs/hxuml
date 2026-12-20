/* canvas.c -- the diagram on screen: drawing, selecting, moving, resizing,
 * connecting, panning and zooming. */
#include "app.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HANDLE   HXU_DP(8)      /* the resize square */
#define LINK_R   HXU_DP(7)      /* the blue connect dot */
#define LINK_OFF HXU_DP(14)     /* how far right of the node it sits */

static int movable(app *a, int i) { return !dia_is_span_frame(&a->d, i); }

static int single_sel(app *a) {
    int k = -1;
    for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) { if (k >= 0) return -1; k = i; }
    return k;
}

typedef struct { hxu_unit x, y, w, h; } vrect;
static vrect node_view(app *a, int i) {
    const node *n = &a->d.nodes[i];
    return (vrect){ doc_to_view_x(a, n->x), doc_to_view_y(a, n->y), HXU_DP(n->w * a->zoom), HXU_DP(n->h * a->zoom) };
}

/* the node whose connect dot is shown */
static int link_node(app *a) {
    if (a->mode == MODE_CONNECT) return a->drag_node;
    if (a->hover_node >= 0 && movable(a, a->hover_node)) return a->hover_node;
    int s = single_sel(a);
    return s >= 0 && movable(a, s) ? s : -1;
}

static int on_link(app *a, int i, hxu_unit x, hxu_unit y) {
    if (i < 0) return 0;
    vrect r = node_view(a, i);
    hxu_unit cx = r.x + r.w + LINK_OFF, cy = r.y + r.h / 2;
    float dx = HXU_TO_DP(x - cx), dy = HXU_TO_DP(y - cy);
    return dx * dx + dy * dy <= HXU_TO_DP(LINK_R + HXU_DP(3)) * HXU_TO_DP(LINK_R + HXU_DP(3));
}

static int on_resize(app *a, int i, hxu_unit x, hxu_unit y) {
    if (i < 0 || !movable(a, i)) return 0;
    vrect r = node_view(a, i);
    return x >= r.x + r.w - HANDLE && x <= r.x + r.w + HANDLE / 2 && y >= r.y + r.h - HANDLE && y <= r.y + r.h + HANDLE / 2;
}

/* ---- bend points: the selected edge's squares (its bends) and dots (halfway along each leg, to make one) ---- */

#define BEND_R HXU_DP(5)

static int bendable(app *a, int e) {
    return e >= 0 && e < a->d.ne && !dia_is_message(&a->d, e) && a->d.edges[e].from != a->d.edges[e].to;
}

/* the dots: the middle of each leg of the route, and the bend point a new one there would be (its index) */
static int add_spots(app *a, int e, float *xy, int *at, int max) {
    float p[DIA_PATH_MAX];
    int n = dia_edge_path(&a->d, e, p, DIA_PATH_MAX), vi = 0, k = 0;
    const edge *ed = &a->d.edges[e];
    for (int j = 0; j + 1 < n && k < max; j++) {
        if (j > 0 && vi < ed->nvia && fabsf(p[2 * j] - ed->via[2 * vi]) < 0.01f && fabsf(p[2 * j + 1] - ed->via[2 * vi + 1]) < 0.01f) vi++;
        float len = hypotf(p[2 * j + 2] - p[2 * j], p[2 * j + 3] - p[2 * j + 1]);
        if (len * a->zoom < 24) continue;            /* too short to hold a dot apart from its ends */
        xy[2 * k] = (p[2 * j] + p[2 * j + 2]) / 2;
        xy[2 * k + 1] = (p[2 * j + 1] + p[2 * j + 3]) / 2;
        at[k++] = vi;
    }
    return k;
}

static int near_view(app *a, float dx, float dy, hxu_unit px, hxu_unit py) {
    hxu_unit x = doc_to_view_x(a, dx), y = doc_to_view_y(a, dy);
    float ex = HXU_TO_DP(px - x), ey = HXU_TO_DP(py - y), r = HXU_TO_DP(BEND_R) + 3;
    return ex * ex + ey * ey <= r * r;
}

static int bend_at(app *a, hxu_unit px, hxu_unit py) {
    if (!bendable(a, a->sel_edge)) return -1;
    const edge *e = &a->d.edges[a->sel_edge];
    for (int k = e->nvia - 1; k >= 0; k--) if (near_view(a, e->via[2 * k], e->via[2 * k + 1], px, py)) return k;
    return -1;
}

/* a dot under the pointer: the index the new bend point would have, -1 for none */
static int add_at(app *a, hxu_unit px, hxu_unit py, float *x, float *y) {
    if (!bendable(a, a->sel_edge)) return -1;
    float xy[2 * (DOC_MAX_VIA + 8)];
    int at[DOC_MAX_VIA + 8];
    int n = add_spots(a, a->sel_edge, xy, at, DOC_MAX_VIA + 8);
    for (int k = 0; k < n; k++) if (near_view(a, xy[2 * k], xy[2 * k + 1], px, py)) { *x = xy[2 * k]; *y = xy[2 * k + 1]; return at[k]; }
    return -1;
}

/* ---- drawing ----------------------------------------------------------------------------------- */

static void canvas_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_fill(c, b, 0, C_CANVAS);
    float step = 20 * a->zoom;
    if (a->grid && step >= 9) {
        float x0 = floorf(a->ox / 20) * 20, y0 = floorf(a->oy / 20) * 20;
        hxu_unit dot = HXU_DP(1.6f);
        for (float y = y0; doc_to_view_y(a, y) < b.h; y += 20)
            for (float x = x0; doc_to_view_x(a, x) < b.w; x += 20)
                hxu_fill(c, (hxu_rect){ doc_to_view_x(a, x) - dot / 2, doc_to_view_y(a, y) - dot / 2, dot, dot }, dot / 2, C_GRID);
    }
    painter p;
    painter_for(a, &p, c);
    if (!a->d.nn) {
        const char *hint = "Drag a shape here from the left, or paste .hxuml text with Ctrl+V";
        hxu_unit w = text_w(a, 0, HXU_DP(15), hint);
        hxu_draw_text(c, a->font[0], HXU_DP(15), (b.w - w) / 2, b.h / 2, hint, -1, 0xFF9AA3AEu);
    }
    dia_draw(&a->d, &p);

    /* the selected edge */
    if (a->sel_edge >= 0 && a->sel_edge < a->d.ne) {
        float xy[DIA_PATH_MAX];
        int n = dia_edge_path(&a->d, a->sel_edge, xy, DIA_PATH_MAX);
        for (int i = 1; i < n; i++)
            hxu_line(c, doc_to_view_x(a, xy[2 * i - 2]), doc_to_view_y(a, xy[2 * i - 1]), doc_to_view_x(a, xy[2 * i]), doc_to_view_y(a, xy[2 * i + 1]),
                     HXU_DP(6), HXU_CAP_ROUND, 0x553D8BFFu);
        for (int k = 0; k < n; k += n - 1) {
            hxu_unit x = doc_to_view_x(a, xy[2 * k]), y = doc_to_view_y(a, xy[2 * k + 1]);
            hxu_fill_ellipse(c, (hxu_rect){ x - HXU_DP(4), y - HXU_DP(4), HXU_DP(8), HXU_DP(8) }, C_PICK);
            if (n < 2) break;
        }
        if (bendable(a, a->sel_edge) && a->mode != MODE_MOVE) {
            const edge *ed = &a->d.edges[a->sel_edge];
            if (a->mode != MODE_BEND) {
                float dots[2 * (DOC_MAX_VIA + 8)];
                int at[DOC_MAX_VIA + 8];
                int nd = add_spots(a, a->sel_edge, dots, at, DOC_MAX_VIA + 8);
                for (int k = 0; k < nd; k++) {
                    hxu_rect r = { doc_to_view_x(a, dots[2 * k]) - HXU_DP(3.5f), doc_to_view_y(a, dots[2 * k + 1]) - HXU_DP(3.5f), HXU_DP(7), HXU_DP(7) };
                    hxu_fill_ellipse(c, r, 0xFFFFFFFFu);
                    hxu_stroke_ellipse(c, r, HXU_DP(1.3f), C_PICK);
                }
            }
            for (int k = 0; k < ed->nvia; k++) {
                hxu_rect r = { doc_to_view_x(a, ed->via[2 * k]) - BEND_R, doc_to_view_y(a, ed->via[2 * k + 1]) - BEND_R, 2 * BEND_R, 2 * BEND_R };
                hxu_fill(c, r, HXU_DP(1.5f), 0xFFFFFFFFu);
                hxu_stroke(c, r, HXU_DP(1.5f), HXU_DP(1.6f), C_PICK);
            }
        }
    }
    /* selected nodes */
    int one = single_sel(a);
    for (int i = 0; i < a->d.nn; i++) {
        if (!a->sel[i]) continue;
        vrect r = node_view(a, i);
        hxu_stroke(c, (hxu_rect){ r.x - HXU_DP(4), r.y - HXU_DP(4), r.w + HXU_DP(8), r.h + HXU_DP(8) }, HXU_DP(4), HXU_DP(1.5f), C_PICK);
        if (i == one && movable(a, i))
            hxu_fill(c, (hxu_rect){ r.x + r.w - HANDLE / 2, r.y + r.h - HANDLE / 2, HANDLE, HANDLE }, HXU_DP(2), C_PICK);
    }
    /* the connect dot */
    int ln = link_node(a);
    if (ln >= 0 && a->mode != MODE_MOVE && a->mode != MODE_RESIZE) {
        vrect r = node_view(a, ln);
        hxu_unit cx = r.x + r.w + LINK_OFF, cy = r.y + r.h / 2;
        hxu_fill_ellipse(c, (hxu_rect){ cx - LINK_R, cy - LINK_R, 2 * LINK_R, 2 * LINK_R }, C_PICK);
        hxu_line(c, cx - HXU_DP(3), cy, cx + HXU_DP(3), cy, HXU_DP(1.6f), HXU_CAP_ROUND, 0xFFFFFFFFu);
        hxu_line(c, cx + HXU_DP(0.5f), cy - HXU_DP(3), cx + HXU_DP(3.2f), cy, HXU_DP(1.6f), HXU_CAP_ROUND, 0xFFFFFFFFu);
        hxu_line(c, cx + HXU_DP(0.5f), cy + HXU_DP(3), cx + HXU_DP(3.2f), cy, HXU_DP(1.6f), HXU_CAP_ROUND, 0xFFFFFFFFu);
    }
    if (a->mode == MODE_CONNECT && a->drag_node >= 0) {
        vrect r = node_view(a, a->drag_node);
        hxu_unit x0 = r.x + r.w / 2, y0 = r.y + r.h / 2;
        int t = dia_node_at(&a->d, a->last_x, a->last_y);
        if (t >= 0) {
            vrect tr = node_view(a, t);
            hxu_stroke(c, (hxu_rect){ tr.x - HXU_DP(3), tr.y - HXU_DP(3), tr.w + HXU_DP(6), tr.h + HXU_DP(6) }, HXU_DP(4), HXU_DP(2), C_PICK);
        }
        hxu_line(c, x0, y0, doc_to_view_x(a, a->last_x), doc_to_view_y(a, a->last_y), HXU_DP(1.6f), HXU_CAP_ROUND, C_PICK);
    }
    if (a->mode == MODE_RUBBER) {
        float x0 = fminf(a->down_x, a->last_x), y0 = fminf(a->down_y, a->last_y);
        float x1 = fmaxf(a->down_x, a->last_x), y1 = fmaxf(a->down_y, a->last_y);
        hxu_rect r = { doc_to_view_x(a, x0), doc_to_view_y(a, y0), HXU_DP((x1 - x0) * a->zoom), HXU_DP((y1 - y0) * a->zoom) };
        hxu_fill(c, r, 0, 0x223D8BFFu);
        hxu_stroke(c, r, 0, HXU_DP(1), C_PICK);
    }
    if (a->pal_down >= 0 && a->drop_over) {
        hxu_unit x = doc_to_view_x(a, a->drop_x), y = doc_to_view_y(a, a->drop_y);
        hxu_unit w = HXU_DP(100 * a->zoom), h = HXU_DP(56 * a->zoom);
        hxu_rect r = { x - w / 2, y - h / 2, w, h };
        hxu_fill(c, r, HXU_DP(4), 0x223D8BFFu);
        hxu_stroke(c, r, HXU_DP(4), HXU_DP(1.5f), C_PICK);
    }
}

/* ---- interaction --------------------------------------------------------------------------------- */

static void start_move(app *a) {
    app_sel_grow(a);
    for (int i = 0; i < a->d.nn; i++) { a->start_xy[2 * i] = a->d.nodes[i].x; a->start_xy[2 * i + 1] = a->d.nodes[i].y; }
    for (int e = 0; e < a->nvia0; e++) free(a->via0[e]);
    a->nvia0 = a->d.ne;
    a->via0 = xrealloc(a->via0, sizeof(float *) * (size_t)(a->nvia0 + 1));
    for (int e = 0; e < a->d.ne; e++) {
        const edge *ed = &a->d.edges[e];
        a->via0[e] = ed->nvia ? xmalloc(sizeof(float) * 2 * (size_t)ed->nvia) : NULL;
        if (ed->nvia) memcpy(a->via0[e], ed->via, sizeof(float) * 2 * (size_t)ed->nvia);
    }
    a->moved = 0;
}

static int is_mover(app *a, int i) {
    if (!a->sel[i] || !movable(a, i)) return 0;
    for (int p = a->d.nodes[i].parent, k = 0; p >= 0 && k < a->d.nn; p = a->d.nodes[p].parent, k++) if (a->sel[p]) return 0;
    return 1;
}

/* node k goes with the nodes being moved */
static int moving(app *a, int k) {
    for (int i = 0; i < a->d.nn; i++) if (is_mover(a, i) && doc_is_inside(&a->d, k, i)) return 1;
    return 0;
}

/* an edge whose two ends both move takes its bends along; base: where they started (NULL: where they are) */
static void move_bends(app *a, float dx, float dy, int from_start) {
    for (int e = 0; e < a->d.ne; e++) {
        edge *ed = &a->d.edges[e];
        if (!ed->nvia || !moving(a, ed->from) || !moving(a, ed->to)) continue;
        const float *base = from_start && e < a->nvia0 && a->via0[e] ? a->via0[e] : ed->via;
        for (int k = 0; k < ed->nvia; k++) { ed->via[2 * k] = base[2 * k] + dx; ed->via[2 * k + 1] = base[2 * k + 1] + dy; }
    }
}

static void move_to(app *a, float dx, float dy) {
    if (a->snap && a->drag_node >= 0) {
        float nx = a->start_xy[2 * a->drag_node] + dx, ny = a->start_xy[2 * a->drag_node + 1] + dy;
        dx += roundf(nx / 10) * 10 - nx;
        dy += roundf(ny / 10) * 10 - ny;
    }
    for (int i = 0; i < a->d.nn; i++) {
        if (!is_mover(a, i)) continue;
        node *n = &a->d.nodes[i];
        doc_move(&a->d, i, a->start_xy[2 * i] + dx - n->x, a->start_xy[2 * i + 1] + dy - n->y);
    }
    move_bends(a, dx, dy, 1);
}

/* after a move: each moved node belongs to the container its centre landed in */
static void reparent(app *a) {
    for (int i = 0; i < a->d.nn; i++) {
        if (!is_mover(a, i) || dia_is_participant(&a->d, i)) continue;
        node *n = &a->d.nodes[i];
        float cx = n->x + n->w / 2, cy = n->y + n->h / 2;
        int best = -1, depth = -1;
        for (int k = 0; k < a->d.nn; k++) {
            const node *c = &a->d.nodes[k];
            if (doc_is_inside(&a->d, k, i) || dia_is_span_frame(&a->d, k) || a->sel[k]) continue;
            if (!SHAPES[c->shape].container && !doc_has_children(&a->d, k)) continue;
            if (cx < c->x || cy < c->y || cx > c->x + c->w || cy > c->y + c->h) continue;
            int dk = doc_depth(&a->d, k);
            if (dk > depth) { depth = dk; best = k; }
        }
        n->parent = best;
    }
}

static void connect_to(app *a, float x, float y) {
    int src = a->drag_node;
    if (src < 0) return;
    int t = dia_node_at(&a->d, x, y);
    const node *s = &a->d.nodes[src];
    float sx = s->x + s->w / 2, sy = s->y + s->h / 2;
    if (t == src && hypotf(x - sx, y - sy) < fmaxf(s->w, s->h) / 2 && !a->moved) return;   /* a click on the dot */
    int made = -1;
    if (t < 0) {
        if (hypotf(x - sx, y - sy) < 40) return;
        /* into empty space: a new node like the first, connected to it */
        int shape = s->shape;
        if (shape == SH_START) shape = SH_ACTION;
        if (shape == SH_ACTOR && dia_is_participant(&a->d, src)) shape = SH_LIFELINE;
        int k = doc_add_node(&a->d, NULL, shape);
        node *n = &a->d.nodes[k];
        n->has_pos = 1;
        dia_update(&a->d, &a->measurer);
        n = &a->d.nodes[k];
        n->x = x - n->w / 2; n->y = y - n->h / 2;
        if (dia_is_participant(&a->d, k)) n->y = a->d.nodes[src].y;
        if (a->snap) { n->x = roundf(n->x / 10) * 10; n->y = roundf(n->y / 10) * 10; }
        n->parent = a->d.nodes[src].parent;
        t = made = k;
    }
    int e = doc_add_edge(&a->d, src, t, a->cur_arrow);
    if (dia_is_message(&a->d, e)) {
        a->d.edges[e].has_y = 1;
        a->d.edges[e].y = made >= 0 ? sy + 60 : y;
        if (made >= 0) {   /* below the lowest message so far */
            float low = 0;
            for (int k = 0; k < a->d.ne; k++) if (k != e && dia_is_message(&a->d, k) && a->d.edges[k].y > low) low = a->d.edges[k].y;
            if (low > 0) a->d.edges[e].y = low + 38;
        }
    }
    app_select_none(a);
    app_sel_grow(a);
    if (made >= 0) a->sel[made] = 1; else a->sel_edge = e;
    app_changed(a);
    if (made >= 0) editor_open_node(a, made);
    else app_status(a, 0, "connected: double-click the line to label it, right-click to change its kind");
}

static void double_click(app *a, float x, float y) {
    int b = bend_at(a, doc_to_view_x(a, x), doc_to_view_y(a, y));
    if (b >= 0) {
        doc_via_remove(&a->d.edges[a->sel_edge], b);
        app_changed(a);
        app_status(a, 0, "removed a bend point");
        return;
    }
    int i = dia_node_at(&a->d, x, y);
    int e = i < 0 ? dia_edge_at(&a->d, x, y, 6 / a->zoom) : -1;
    if (i >= 0) { app_select_none(a); app_sel_grow(a); a->sel[i] = 1; editor_open_node(a, i); }
    else if (e >= 0) { app_select_none(a); a->sel_edge = e; editor_open_edge(a, e); }
    else app_add_node(a, a->cur_shape, x, y, 1);
}

static int canvas_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET) {
        /* keys typed in the editor reach it first; here only the canvas's own */
        return 0;
    }
    switch (e->type) {
    case HXU_EV_POINTER_DOWN: {
        hxu_pointer *p = e->data;
        float x, y;
        view_to_doc(a, p->x, p->y, &x, &y);
        if (a->ed_mode) editor_commit(a);
        hxu_focus(s);
        a->down_x = a->last_x = x;
        a->down_y = a->last_y = y;
        if (p->button == HXU_BUTTON_MIDDLE || (p->button == HXU_BUTTON_LEFT && a->space_down)) {
            a->mode = MODE_PAN;
            a->gx0 = HXU_TO_DP(p->gx); a->gy0 = HXU_TO_DP(p->gy);
            a->pan_ox = a->ox; a->pan_oy = a->oy;
            hxu_set_cursor(a->ui, HXU_CURSOR_MOVE);
            return 1;
        }
        int i = dia_node_at(&a->d, x, y);
        if (p->button == HXU_BUTTON_RIGHT) {
            int ed = i < 0 ? dia_edge_at(&a->d, x, y, 6 / a->zoom) : -1;
            if (i >= 0 && !a->sel[i]) { app_select_none(a); a->sel[i] = 1; }
            if (ed >= 0) { app_select_none(a); a->sel_edge = ed; }
            if (i < 0 && ed < 0) app_select_none(a);
            hxu_invalidate(s);
            context_menu(a, p->gx, p->gy, i, ed);
            return 1;
        }
        if (p->button != HXU_BUTTON_LEFT) return 1;
        uint64_t now = hxu_time_us(a->ui);
        int twice = now - a->last_click_us < 450000 && fabsf(x - a->last_click_x) * a->zoom < 5 && fabsf(y - a->last_click_y) * a->zoom < 5;
        /* a dot on the selected line: a new bend, even straight after the click that selected the line
           (if the pointer doesn't move, a double-click still edits the label) */
        float bx, by;
        int bk = bend_at(a, p->x, p->y) < 0 ? add_at(a, p->x, p->y, &bx, &by) : -1;
        if (bk >= 0 && (bk = doc_via_insert(&a->d.edges[a->sel_edge], bk, bx, by)) >= 0) {
            a->mode = MODE_BEND;
            a->bend_k = bk;
            a->bend_new = twice ? 2 : 1;
            a->moved = 0;
            a->last_click_us = twice ? 0 : now;
            a->last_click_x = x; a->last_click_y = y;
            hxu_set_cursor(a->ui, HXU_CURSOR_MOVE);
            hxu_invalidate(s);
            return 1;
        }
        if (twice) {
            a->last_click_us = 0;
            a->mode = MODE_NONE;
            double_click(a, x, y);
            return 1;
        }
        a->last_click_us = now;
        a->last_click_x = x; a->last_click_y = y;
        bk = bend_at(a, p->x, p->y);
        if (bk >= 0) {
            a->bend_new = 0;
            a->mode = MODE_BEND;
            a->bend_k = bk;
            a->moved = 0;
            hxu_set_cursor(a->ui, HXU_CURSOR_MOVE);
            hxu_invalidate(s);
            return 1;
        }
        int one = single_sel(a);
        if (on_resize(a, one, p->x, p->y)) {
            a->mode = MODE_RESIZE;
            a->drag_node = one;
            return 1;
        }
        int ln = link_node(a);
        if (on_link(a, ln, p->x, p->y)) {
            a->mode = MODE_CONNECT;
            a->drag_node = ln;
            a->moved = 0;
            hxu_set_cursor(a->ui, HXU_CURSOR_CROSSHAIR);
            hxu_invalidate(s);
            return 1;
        }
        int shift = p->mods & HXU_MOD_SHIFT;
        if (i >= 0) {
            a->sel_edge = -1;
            if (shift) a->sel[i] = !a->sel[i];
            else if (!a->sel[i]) { app_select_none(a); a->sel[i] = 1; }
            a->mode = MODE_MOVE;
            a->drag_node = i;
            start_move(a);
            hxu_invalidate(s);
            return 1;
        }
        int ed = dia_edge_at(&a->d, x, y, 6 / a->zoom);
        if (ed >= 0) {
            app_select_none(a);
            a->sel_edge = ed;
            if (dia_is_message(&a->d, ed)) { a->mode = MODE_MSG; a->drag_node = ed; a->moved = 0; }
            else if (bendable(a, ed)) app_status(a, 0, "drag a dot on the line to bend it there, drag a square to move a bend, double-click a square to remove it");
            hxu_invalidate(s);
            return 1;
        }
        if (!shift) app_select_none(a);
        a->mode = MODE_RUBBER;
        hxu_invalidate(s);
        return 1;
    }
    case HXU_EV_POINTER_MOVE: {
        hxu_pointer *p = e->data;
        float x, y;
        view_to_doc(a, p->x, p->y, &x, &y);
        a->last_x = x; a->last_y = y;
        switch (a->mode) {
        case MODE_NONE: {
            int i = dia_node_at(&a->d, x, y);
            int keep = a->hover_node >= 0 && a->hover_node < a->d.nn && on_link(a, a->hover_node, p->x, p->y);
            if (keep) i = a->hover_node;
            if (i != a->hover_node) { a->hover_node = i; hxu_invalidate(s); }
            int one = single_sel(a);
            float hx, hy;
            int cur = bend_at(a, p->x, p->y) >= 0 || add_at(a, p->x, p->y, &hx, &hy) >= 0 ? HXU_CURSOR_MOVE
                    : on_resize(a, one, p->x, p->y) ? HXU_CURSOR_RESIZE_NWSE
                    : on_link(a, link_node(a), p->x, p->y) ? HXU_CURSOR_CROSSHAIR : HXU_CURSOR_ARROW;
            hxu_set_cursor(a->ui, cur);
            return 1;
        }
        case MODE_PAN:
            a->ox = a->pan_ox - (HXU_TO_DP(p->gx) - a->gx0) / a->zoom;
            a->oy = a->pan_oy - (HXU_TO_DP(p->gy) - a->gy0) / a->zoom;
            break;
        case MODE_MOVE: {
            float dx = x - a->down_x, dy = y - a->down_y;
            if (!a->moved && hypotf(dx, dy) * a->zoom < 3) return 1;
            a->moved = 1;
            move_to(a, dx, dy);
            break;
        }
        case MODE_RESIZE: {
            node *n = &a->d.nodes[a->drag_node];
            float w = x - n->x, h = y - n->y;
            if (a->snap) { w = roundf((n->x + w) / 10) * 10 - n->x; h = roundf((n->y + h) / 10) * 10 - n->y; }
            n->w = fmaxf(w, 12); n->h = fmaxf(h, 6);
            n->has_size = 1;
            break;
        }
        case MODE_MSG: {
            edge *m = &a->d.edges[a->drag_node];
            m->y = a->snap ? roundf(y / 2) * 2 : y;
            m->has_y = 1;
            a->moved = 1;
            dia_update(&a->d, &a->measurer);         /* frames follow */
            break;
        }
        case MODE_CONNECT: if (hypotf(x - a->down_x, y - a->down_y) * a->zoom > 8) a->moved = 1; break;
        case MODE_BEND: {
            if (!a->moved && hypotf(x - a->down_x, y - a->down_y) * a->zoom < 3) return 1;
            edge *ed = &a->d.edges[a->sel_edge];
            if (a->bend_k >= ed->nvia) break;
            ed->via[2 * a->bend_k] = a->snap ? roundf(x / 10) * 10 : x;
            ed->via[2 * a->bend_k + 1] = a->snap ? roundf(y / 10) * 10 : y;
            a->moved = 1;
            break;
        }
        }
        hxu_invalidate(s);
        return 1;
    }
    case HXU_EV_POINTER_UP: {
        hxu_pointer *p = e->data;
        float x, y;
        view_to_doc(a, p->x, p->y, &x, &y);
        int mode = a->mode;
        a->mode = MODE_NONE;
        hxu_set_cursor(a->ui, HXU_CURSOR_ARROW);
        switch (mode) {
        case MODE_MOVE:
            if (a->moved) { reparent(a); app_changed(a); }
            else if (!(p->mods & HXU_MOD_SHIFT) && a->drag_node >= 0) { app_select_none(a); a->sel[a->drag_node] = 1; }
            break;
        case MODE_RESIZE: app_changed(a); break;
        case MODE_MSG: if (a->moved) app_changed(a); break;
        case MODE_CONNECT: connect_to(a, x, y); break;
        case MODE_BEND:
            if (a->moved) app_changed(a);
            else if (a->bend_new) {
                doc_via_remove(&a->d.edges[a->sel_edge], a->bend_k);   /* a click on a dot: no bend */
                if (a->bend_new == 2) editor_open_edge(a, a->sel_edge);
            }
            break;
        case MODE_RUBBER: {
            float x0 = fminf(a->down_x, x), y0 = fminf(a->down_y, y), x1 = fmaxf(a->down_x, x), y1 = fmaxf(a->down_y, y);
            for (int i = 0; i < a->d.nn; i++) {
                const node *n = &a->d.nodes[i];
                if (n->x >= x0 && n->y >= y0 && n->x + n->w <= x1 && n->y + n->h <= y1) a->sel[i] = 1;
            }
            break;
        }
        }
        a->drag_node = -1;
        hxu_invalidate(s);
        hxu_invalidate(a->status);
        return 1;
    }
    case HXU_EV_LEAVE:
        if (a->mode == MODE_NONE && a->hover_node >= 0) { a->hover_node = -1; hxu_invalidate(s); }
        return 1;
    case HXU_EV_WHEEL: {
        hxu_pointer *p = e->data;
        if (p->mods & HXU_MOD_CTRL) app_zoom_at(a, powf(1.0015f, -(float)p->wheel_y), HXU_TO_DP(p->x), HXU_TO_DP(p->y));
        else if (p->mods & HXU_MOD_SHIFT) a->ox += (float)(p->wheel_y + p->wheel_x) / 120.0f * 50 / a->zoom;
        else { a->ox += (float)p->wheel_x / 120.0f * 50 / a->zoom; a->oy += (float)p->wheel_y / 120.0f * 50 / a->zoom; }
        hxu_invalidate(s);
        hxu_invalidate(a->status);
        return 1;
    }
    case HXU_EV_KEY_DOWN: {
        hxu_key *k = e->data;
        if (k->mods & (HXU_MOD_CTRL | HXU_MOD_ALT)) return 0;
        float step = k->mods & HXU_MOD_SHIFT ? 10 : 1;
        float dx = 0, dy = 0;
        switch (k->key) {
        case HXU_KEY_SPACE: a->space_down = 1; return 1;
        case HXU_KEY_ESCAPE:
            if (a->mode != MODE_NONE) { a->mode = MODE_NONE; app_changed(a); }
            app_select_none(a);
            hxu_invalidate(s);
            return 1;
        case HXU_KEY_LEFT: dx = -step; break;
        case HXU_KEY_RIGHT: dx = step; break;
        case HXU_KEY_UP: dy = -step; break;
        case HXU_KEY_DOWN: dy = step; break;
        case HXU_KEY_TAB: {                       /* the next node */
            int one = single_sel(a), n = a->d.nn;
            if (!n) return 1;
            int next = one < 0 ? 0 : (one + (k->mods & HXU_MOD_SHIFT ? n - 1 : 1)) % n;
            app_select_none(a);
            a->sel[next] = 1;
            hxu_invalidate(s);
            return 1;
        }
        default: return 0;
        }
        int any = 0;
        for (int i = 0; i < a->d.nn; i++) if (is_mover(a, i)) any = 1;
        if (any) move_bends(a, dx, dy, 0);
        for (int i = 0; i < a->d.nn; i++) if (is_mover(a, i)) doc_move(&a->d, i, dx, dy);
        if (!any && a->sel_edge >= 0 && dia_is_message(&a->d, a->sel_edge)) {
            a->d.edges[a->sel_edge].y += dy; a->d.edges[a->sel_edge].has_y = 1; any = 1;
        }
        if (any) app_changed(a);
        return 1;
    }
    case HXU_EV_KEY_UP: {
        hxu_key *k = e->data;
        if (k->key == HXU_KEY_SPACE) { a->space_down = 0; return 1; }
        return 0;
    }
    }
    return 0;
}

void canvas_build(app *a) {
    /* a surface's own drawing isn't clipped, only its children: the box clips the canvas */
    a->canvas_box = hxu_surface_new(hxu_root(a->ui), &(hxu_surface_desc){ .name = "view", .flags = HXU_CLIP, .user = a });
    a->canvas = hxu_surface_new(a->canvas_box, &(hxu_surface_desc){ .name = "canvas", .anchor = HXU_STRETCH,
        .flags = HXU_FOCUSABLE, .draw = canvas_draw, .on = canvas_on, .user = a });
}

/* ---- spots, for tutorials ------------------------------------------------------------------------ */

/* ID: a node; ID.link: its connect dot; FROM>TO: the middle of the first line between them;
   FROM>TO.bendN, FROM>TO.dotN: that line's Nth bend point, or the Nth dot that makes one (the line must be selected) */
int canvas_spot(app *a, const char *name, hxu_rect *r) {
    char id[128];
    const char *gt = strchr(name, '>');
    if (gt) {
        size_t n = (size_t)(gt - name);
        if (n >= sizeof id) return -1;
        memcpy(id, name, n); id[n] = 0;
        /* FROM>TO.bendN: its Nth bend point's square; FROM>TO.dotN: the Nth dot that makes one */
        char to[128];
        snprintf(to, sizeof to, "%s", gt + 1);
        int bend = 0, dot = 0;
        char *suffix = strrchr(to, '.');
        if (suffix && !strncmp(suffix, ".bend", 5) && atoi(suffix + 5) > 0) { bend = atoi(suffix + 5); *suffix = 0; }
        else if (suffix && !strncmp(suffix, ".dot", 4) && atoi(suffix + 4) > 0) { dot = atoi(suffix + 4); *suffix = 0; }
        int f = doc_find(&a->d, id), t = doc_find(&a->d, to);
        for (int e = 0; f >= 0 && t >= 0 && e < a->d.ne; e++) {
            if (a->d.edges[e].from != f || a->d.edges[e].to != t) continue;
            if (bend || dot) {
                float pt[2 * (DOC_MAX_VIA + 8)];
                int at[DOC_MAX_VIA + 8], np = 0;
                const float *xy = pt;
                if (bend) { np = a->d.edges[e].nvia; xy = a->d.edges[e].via; }
                else np = add_spots(a, e, pt, at, DOC_MAX_VIA + 8);
                int k = (bend ? bend : dot) - 1;
                if (k >= np) return -1;
                *r = (hxu_rect){ doc_to_view_x(a, xy[2 * k]) - HXU_DP(3), doc_to_view_y(a, xy[2 * k + 1]) - HXU_DP(3), HXU_DP(6), HXU_DP(6) };
                return 0;
            }
            float xy[DIA_PATH_MAX];
            int np = dia_edge_path(&a->d, e, xy, DIA_PATH_MAX);
            if (np < 2) return -1;
            float total = 0, run = 0;
            for (int k = 1; k < np; k++) total += hypotf(xy[2 * k] - xy[2 * k - 2], xy[2 * k + 1] - xy[2 * k - 1]);
            for (int k = 1; k < np; k++) {
                float seg = hypotf(xy[2 * k] - xy[2 * k - 2], xy[2 * k + 1] - xy[2 * k - 1]);
                if (run + seg >= total / 2 && seg > 0) {
                    float u = (total / 2 - run) / seg;
                    float x = xy[2 * k - 2] + u * (xy[2 * k] - xy[2 * k - 2]), y = xy[2 * k - 1] + u * (xy[2 * k + 1] - xy[2 * k - 1]);
                    *r = (hxu_rect){ doc_to_view_x(a, x) - HXU_DP(4), doc_to_view_y(a, y) - HXU_DP(4), HXU_DP(8), HXU_DP(8) };
                    return 0;
                }
                run += seg;
            }
            return -1;
        }
        return -1;
    }
    size_t n = strlen(name);
    int link = n > 5 && !strcmp(name + n - 5, ".link");
    if (link) n -= 5;
    if (n >= sizeof id) return -1;
    memcpy(id, name, n); id[n] = 0;
    int i = doc_find(&a->d, id);
    if (i < 0) return -1;
    vrect v = node_view(a, i);
    if (link) *r = (hxu_rect){ v.x + v.w + LINK_OFF - LINK_R, v.y + v.h / 2 - LINK_R, 2 * LINK_R, 2 * LINK_R };
    else *r = (hxu_rect){ v.x, v.y, v.w, v.h };
    return 0;
}
