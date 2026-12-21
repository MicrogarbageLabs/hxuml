/* app.c -- the editor: start-up, drawing through hxui, undo, files and commands. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "app.h"
#include "version.h"
#include "util.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

const char *const KINDS[] = { "", "class", "object", "sequence", "state", "activity", "usecase",
                              "component", "deployment", "architecture", "package", NULL };

/* ---- the painter: diagram units onto a canvas ------------------------------------- */

#define PX(p, v) ((hxu_unit)lroundf((((v) - (p)->ox) * (p)->zoom + (p)->sx) * (1 << HXU_GRAIN)))
#define PY(p, v) ((hxu_unit)lroundf((((v) - (p)->oy) * (p)->zoom + (p)->sy) * (1 << HXU_GRAIN)))
#define PL(p, v) ((hxu_unit)lroundf((v) * (p)->zoom * (1 << HXU_GRAIN)))

static hxu_font *font_for(app *a, int style) {
    if ((style & TS_BOLD) && a->font[1]) return a->font[1];
    if ((style & TS_ITALIC) && a->font[2]) return a->font[2];
    return a->font[0];
}

static float m_measure(void *ctx, const char *s, int bytes, float size, int style) {
    app *a = ctx;
    return HXU_TO_DP(hxu_text_measure(font_for(a, style), HXU_DP(size), s, bytes).width);
}

static float p_measure(void *ctx, const char *s, int bytes, float size, int style) {
    return m_measure(((pctx *)ctx)->a, s, bytes, size, style);
}

static void p_poly(void *ctx, const float *xy, int n, int closed, uint32_t fill, uint32_t line, float width) {
    pctx *p = ctx;
    if (n < 2) return;
    hxu_unit w = PL(p, width);
    if (w < HXU_DP(0.6f)) w = HXU_DP(0.6f);
    if (n == 2 && !closed) {
        if (line >> 24) hxu_line(p->c, PX(p, xy[0]), PY(p, xy[1]), PX(p, xy[2]), PY(p, xy[3]), w, HXU_CAP_BUTT, line);
        return;
    }
    hxu_path *path = p->a->path;
    hxu_path_reset(path);
    hxu_path_move(path, PX(p, xy[0]), PY(p, xy[1]));
    for (int i = 1; i < n; i++) hxu_path_line(path, PX(p, xy[2 * i]), PY(p, xy[2 * i + 1]));
    if (closed) hxu_path_close(path);
    if (closed && (fill >> 24)) hxu_fill_path(p->c, path, HXU_NONZERO, fill);
    if (line >> 24) hxu_stroke_path(p->c, path, w, HXU_CAP_BUTT, HXU_JOIN_ROUND, 0, line);
}

static void p_ellipse(void *ctx, float x, float y, float w, float h, uint32_t fill, uint32_t line, float width) {
    pctx *p = ctx;
    hxu_rect r = { PX(p, x), PY(p, y), PL(p, w), PL(p, h) };
    if (fill >> 24) hxu_fill_ellipse(p->c, r, fill);
    if (line >> 24) {
        hxu_unit lw = PL(p, width), half = lw / 2;
        if (lw < HXU_DP(0.6f)) lw = HXU_DP(0.6f);
        hxu_stroke_ellipse(p->c, (hxu_rect){ r.x - half, r.y - half, r.w + 2 * half, r.h + 2 * half }, lw, line);
    }
}

static void p_rect(void *ctx, float x, float y, float w, float h, float rad, uint32_t fill, uint32_t line, float width) {
    pctx *p = ctx;
    hxu_rect r = { PX(p, x), PY(p, y), PL(p, w), PL(p, h) };
    if (fill >> 24) hxu_fill(p->c, r, PL(p, rad), fill);
    if (line >> 24) {
        hxu_unit lw = PL(p, width), half = lw / 2;
        if (lw < HXU_DP(0.6f)) lw = HXU_DP(0.6f);
        hxu_stroke(p->c, (hxu_rect){ r.x - half, r.y - half, r.w + 2 * half, r.h + 2 * half }, PL(p, rad) + half, lw, line);
    }
}

static void p_text(void *ctx, float x, float baseline, const char *s, int bytes, float size, int style, uint32_t color) {
    pctx *p = ctx;
    if (size * p->zoom < 2.5f || p->notext) return;
    hxu_draw_text(p->c, font_for(p->a, style), PL(p, size), PX(p, x), PY(p, baseline), s, bytes, color);
}

/* a painter for c: the diagram as the view shows it */
static pctx g_pctx;
void painter_for(app *a, painter *p, void *c) {
    g_pctx = (pctx){ a, c, a->ox, a->oy, a->zoom, 0, 0, 0 };
    *p = (painter){ &g_pctx, p_measure, p_poly, p_ellipse, p_rect, p_text };
}

/* a painter at a fixed place and scale, for the palette's pictures */
void painter_at(app *a, painter *p, pctx *ctx, hxu_canvas *c, float ox, float oy, float zoom, float sx, float sy) {
    *ctx = (pctx){ a, c, ox, oy, zoom, sx, sy, 0 };
    *p = (painter){ ctx, p_measure, p_poly, p_ellipse, p_rect, p_text };
}

/* ---- view ------------------------------------------------------------------------------ */

void view_to_doc(app *a, hxu_unit x, hxu_unit y, float *dx, float *dy) {
    *dx = HXU_TO_DP(x) / a->zoom + a->ox;
    *dy = HXU_TO_DP(y) / a->zoom + a->oy;
}
hxu_unit doc_to_view_x(app *a, float x) { return HXU_DP((x - a->ox) * a->zoom); }
hxu_unit doc_to_view_y(app *a, float y) { return HXU_DP((y - a->oy) * a->zoom); }

void app_zoom_at(app *a, float factor, float cx_dp, float cy_dp) {
    float z = a->zoom * factor;
    if (z < 0.1f) z = 0.1f;
    if (z > 6) z = 6;
    float dx = cx_dp / a->zoom + a->ox, dy = cy_dp / a->zoom + a->oy;   /* the point under the pointer stays */
    a->zoom = z;
    a->ox = dx - cx_dp / z;
    a->oy = dy - cy_dp / z;
    hxu_invalidate(a->canvas);
    hxu_invalidate(a->status);
}

void app_fit(app *a) {
    hxu_rect r = hxu_bounds(a->canvas);
    float vw = HXU_TO_DP(r.w), vh = HXU_TO_DP(r.h);
    if (vw < 50 || vh < 50) { vw = 1000; vh = 700; }
    float x0, y0, x1, y1;
    dia_bounds(&a->d, &a->measurer, &x0, &y0, &x1, &y1);
    x0 -= 30; y0 -= 30; x1 += 30; y1 += 30;
    float z = fminf(vw / (x1 - x0), vh / (y1 - y0));
    if (z > 1) z = 1;
    if (z < 0.1f) z = 0.1f;
    a->zoom = z;
    a->ox = (x0 + x1) / 2 - vw / 2 / z;
    a->oy = (y0 + y1) / 2 - vh / 2 / z;
    if (!a->d.nn) { a->ox = 0; a->oy = 0; }
    hxu_invalidate(a->canvas);
    hxu_invalidate(a->status);
}

/* ---- state ------------------------------------------------------------------------------- */

void app_status(app *a, int err, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->status_text, sizeof a->status_text, fmt, ap);
    va_end(ap);
    a->status_err = err;
    if (a->status) hxu_invalidate(a->status);
}

int app_modified(app *a) {
    char *now = sheets_text(a);
    int m = !a->saved || strcmp(now, a->saved);
    free(now);
    return m;
}

void app_title(app *a) {
    char *t = xprintf("%s%s - hxuml", a->file ? path_base(a->file) : "untitled", app_modified(a) ? " *" : "");
    hxu_window_title(a->ui, t);
    free(t);
    if (a->tabbar) hxu_invalidate(a->tabbar);
}

void app_sel_grow(app *a) {
    if (a->sel_cap < a->d.nn + 1) {
        int cap = (a->d.nn + 1) * 2;
        a->sel = xrealloc(a->sel, (size_t)cap);
        memset(a->sel + a->sel_cap, 0, (size_t)(cap - a->sel_cap));
        a->start_xy = xrealloc(a->start_xy, sizeof(float) * 2 * (size_t)cap);
        a->sel_cap = cap;
    }
}

void app_select_none(app *a) {
    app_sel_grow(a);
    memset(a->sel, 0, (size_t)a->sel_cap);
    a->sel_edge = -1;
}

static void stack_push(char ***v, int *n, int *cap, char *s) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 32; *v = xrealloc(*v, sizeof(char *) * (size_t)*cap); }
    (*v)[(*n)++] = s;
}

static void clear_stack(char **v, int *n) { for (int i = 0; i < *n; i++) free(v[i]); *n = 0; }

void app_changed(app *a) {
    dia_update(&a->d, &a->measurer);
    app_sel_grow(a);
    if (a->sel_edge >= a->d.ne) a->sel_edge = -1;
    char *text = doc_write(&a->d, NULL);
    if (a->nundo && !strcmp(a->undo[a->nundo - 1], text)) free(text);
    else {
        if (a->nundo > 400) { free(a->undo[0]); memmove(a->undo, a->undo + 1, sizeof(char *) * (size_t)(a->nundo - 1)); a->nundo--; }
        stack_push(&a->undo, &a->nundo, &a->cundo, text);
        clear_stack(a->redo, &a->nredo);
    }
    hxu_invalidate(a->canvas);
    hxu_invalidate(a->status);
    app_title(a);
}

/* replaces the doc with text (undo, reload); the view stays */
static int load_text(app *a, const char *text, int report) {
    doc nd;
    doc_init(&nd);
    char err[1024];
    int problems = doc_parse(&nd, text, err, sizeof err);
    doc_free(&a->d);
    a->d = nd;
    dia_update(&a->d, &a->measurer);
    app_select_none(a);
    if (problems && report) {
        char *nl = strchr(err, '\n');
        if (nl) *nl = 0;
        app_status(a, 1, "%d problem%s in the file. %s", problems, problems == 1 ? "" : "s", err);
    }
    hxu_invalidate(a->canvas);
    return problems;
}

void app_reset_history(app *a) {
    clear_stack(a->undo, &a->nundo);
    clear_stack(a->redo, &a->nredo);
    stack_push(&a->undo, &a->nundo, &a->cundo, doc_write(&a->d, NULL));
}

/* replaces every sheet with the file's text. keep: stay on the same sheet with the same view (reloading) */
static int load_file_text(app *a, const char *text, int keep) {
    doc *docs;
    int n;
    char err[1024];
    int problems = doc_parse_sheets(text, &docs, &n, err, sizeof err);
    int show = keep ? a->cur_tab : 0;
    float ox = a->ox, oy = a->oy, z = a->zoom;
    sheets_load(a, docs, n, show);
    free(docs);
    free(a->saved);
    a->saved = sheets_text(a);            /* positions found by layout don't count as changes */
    if (keep && a->cur_tab == show) { a->ox = ox; a->oy = oy; a->zoom = z; } else app_fit(a);
    if (problems) {
        char *nl = strchr(err, '\n');
        if (nl) *nl = 0;
        app_status(a, 1, "%d problem%s in the file. %s", problems, problems == 1 ? "" : "s", err);
    }
    app_title(a);
    hxu_invalidate(a->canvas);
    return problems;
}

int app_open_file(app *a, const char *path) {
    char *text = read_file(path, NULL);
    if (!text) { app_status(a, 1, "can't read %s", path); return -1; }
    doc_set(&a->file, path);
    int problems = load_file_text(a, text, 0);
    free(text);
    a->mtime = file_mtime(path);
    if (!problems) {
        if (a->ntabs > 1) app_status(a, 0, "opened %s: %d sheets", path_base(path), a->ntabs);
        else app_status(a, 0, "opened %s: %d nodes, %d edges", path_base(path), a->d.nn, a->d.ne);
    }
    return 0;
}

static int save_to(app *a, const char *path) {
    char *text = sheets_text(a);
    if (write_file(path, text, strlen(text))) { app_status(a, 1, "can't write %s", path); free(text); return -1; }
    free(a->saved);
    a->saved = text;
    if (!a->file || strcmp(a->file, path)) doc_set(&a->file, path);
    a->mtime = file_mtime(path);
    app_title(a);
    app_status(a, 0, "saved %s", path_base(path));
    return 0;
}

/* A command that would throw away unsaved changes asks first: Save (then go on, once saved), Don't Save
   (go on), or Cancel. With nothing unsaved it goes on at once. */
static void (*then_go)(app *a);

static void saved_then(app *a, const char *path);
static void then_chose(app *a, int k) {
    void (*go)(app *) = then_go;
    if (k == 1) { then_go = NULL; if (go) go(a); return; }
    if (k != 0) { then_go = NULL; return; }
    if (!a->file) {                                     /* untitled: where to save it, then go on */
        ask_path(a, 1, "Save the diagram as", "diagram.hxuml", ".hxuml", saved_then);
        return;
    }
    then_go = NULL;
    if (!save_to(a, a->file) && go) go(a);
}

void app_then(app *a, const char *doing, void (*go)(app *a)) {
    if (!app_modified(a)) { go(a); return; }
    then_go = go;
    char *q = xprintf("Save the changes to %s before %s?", a->file ? path_base(a->file) : "this diagram", doing);
    ask_choice(a, q, "If you don't save them, they're lost.", "Save", "Don't Save", "Cancel", then_chose);
    free(q);
}

/* ---- adding --------------------------------------------------------------------------------- */

static int container_at(app *a, float x, float y, int not_inside) {
    int i = dia_node_at(&a->d, x, y);
    while (i >= 0 && (!(SHAPES[a->d.nodes[i].shape].container || doc_has_children(&a->d, i)) ||
                      (not_inside >= 0 && doc_is_inside(&a->d, i, not_inside)) || dia_is_span_frame(&a->d, i)))
        i = a->d.nodes[i].parent;
    /* the hit test passes over frame insides: look again for frames and boundaries that hold the point */
    if (i < 0)
        for (int k = a->d.nn - 1; k >= 0; k--) {
            const node *n = &a->d.nodes[k];
            if ((n->shape == SH_FRAME || n->shape == SH_BOUNDARY) && !dia_is_span_frame(&a->d, k) &&
                (not_inside < 0 || !doc_is_inside(&a->d, k, not_inside)) &&
                x >= n->x && y >= n->y && x < n->x + n->w && y < n->y + n->h) { i = k; break; }
        }
    return i;
}

void app_add_node(app *a, int shape, float x, float y, int edit) {
    int k = doc_add_node(&a->d, NULL, shape);
    node *n = &a->d.nodes[k];
    n->has_pos = 1;
    n->x = x; n->y = y;
    int parent = container_at(a, x, y, -1);
    dia_update(&a->d, &a->measurer);
    n = &a->d.nodes[k];
    n->x = x - n->w / 2;
    n->y = y - n->h / 2;
    if (a->snap) { n->x = roundf(n->x / 10) * 10; n->y = roundf(n->y / 10) * 10; }
    n->parent = parent;
    app_select_none(a);
    app_sel_grow(a);
    a->sel[k] = 1;
    a->cur_shape = shape;
    app_changed(a);
    if (edit) editor_open_node(a, k);
}

/* ---- commands --------------------------------------------------------------------------------- */

void app_new_doc(app *a) {
    sheets_reset(a);
    doc_free(&a->d);
    doc_init(&a->d);
    free(a->file); a->file = NULL;
    app_select_none(a);
    free(a->saved); a->saved = sheets_text(a);
    app_reset_history(a);
    a->ox = 0; a->oy = 0; a->zoom = 1;
    app_title(a);
    app_status(a, 0, "new diagram: drag shapes in from the left, or paste .hxuml text (Ctrl+V)");
    hxu_invalidate(a->canvas);
}

void cmd_new(app *a, intptr_t arg) { (void)arg; app_then(a, "starting a new one", app_new_doc); }

/* Open: the file first, then (if there are unsaved changes) what to do about them */
static char *to_open;
static void open_chosen(app *a) { char *p = to_open; to_open = NULL; if (p) app_open_file(a, p); free(p); }
static void opened(app *a, const char *path) {
    if (!path || !*path) return;
    free(to_open);
    to_open = xstrdup(path);
    app_then(a, "opening another", open_chosen);
}
void cmd_open(app *a, intptr_t arg) {
    (void)arg;
    ask_path(a, 0, "Open a diagram", a->file ? a->file : NULL, ".hxuml", opened);
}

static void saved_as(app *a, const char *path) {
    if (!path || !*path) return;
    char *p = strcmp(path_ext(path), "") ? xstrdup(path) : xprintf("%s.hxuml", path);
    save_to(a, p);
    free(p);
}
/* saved as, while something waits on it (app_then) */
static void saved_then(app *a, const char *path) {
    void (*go)(app *) = then_go;
    then_go = NULL;
    saved_as(a, path);
    if (!app_modified(a) && go) go(a);
}
void cmd_save_as(app *a, intptr_t arg) { (void)arg; ask_path(a, 1, "Save the diagram as", a->file ? a->file : "diagram.hxuml", ".hxuml", saved_as); }
void cmd_save(app *a, intptr_t arg) { if (a->file) save_to(a, a->file); else cmd_save_as(a, arg); }

static char *swap_ext(const char *file, const char *ext) {
    if (!file) return xprintf("diagram%s", ext);
    const char *e = path_ext(file);
    return xprintf("%.*s%s", (int)(e - file), file, ext);
}

static void exported(app *a, const char *path, int png) {
    if (!path || !*path) return;
    char err[512];
    char *p = strcmp(path_ext(path), "") ? xstrdup(path) : xprintf("%s%s", path, png ? ".png" : ".svg");
    int rc = png ? export_png(&a->d, p, a->rf, 2, err, sizeof err) : export_svg(&a->d, p, a->rf, err, sizeof err);
    if (rc) app_status(a, 1, "%s", err); else app_status(a, 0, "exported %s", p);
    free(p);
}
static void exported_svg(app *a, const char *path) { exported(a, path, 0); }
static void exported_png(app *a, const char *path) { exported(a, path, 1); }
void cmd_export(app *a, intptr_t png) {
    const char *ext = png ? ".png" : ".svg";
    char *name;
    if (a->ntabs > 1) {                    /* this sheet: shop-Classes.svg */
        char sheet[128];
        int j = 0;
        for (const char *p = a->d.sheet; *p && j < (int)sizeof sheet - 1; p++)
            sheet[j++] = isalnum((unsigned char)*p) || *p == '-' || *p == '_' || (*p & 0x80) ? *p : '-';
        if (!j) j = snprintf(sheet, sizeof sheet, "%d", a->cur_tab + 1);
        sheet[j] = 0;
        char *stem = swap_ext(a->file, "");
        name = xprintf("%s-%s%s", stem, sheet, ext);
        free(stem);
    } else name = swap_ext(a->file, ext);
    ask_path(a, 1, png ? "Export PNG" : "Export SVG", name, png ? ".png" : ".svg", png ? exported_png : exported_svg);
    free(name);
}

static void reload_now(app *a) {
    if (!a->file) return;
    char *text = read_file(a->file, NULL);
    if (!text) { app_status(a, 1, "can't read %s", a->file); return; }
    int problems = load_file_text(a, text, 1);
    free(text);
    a->mtime = file_mtime(a->file);
    if (!problems) app_status(a, 0, "reloaded %s", path_base(a->file));
}

void cmd_reload(app *a, intptr_t arg) { (void)arg; if (a->file) app_then(a, "reading it again from the file", reload_now); }

static void quit_now(app *a) { hxu_quit(a->ui, 0); }
void cmd_quit(app *a, intptr_t arg) { (void)arg; app_then(a, "quitting", quit_now); }

void cmd_undo(app *a, intptr_t arg) {
    (void)arg;
    if (a->nundo < 2) { app_status(a, 0, "nothing to undo"); return; }
    stack_push(&a->redo, &a->nredo, &a->credo, a->undo[--a->nundo]);
    load_text(a, a->undo[a->nundo - 1], 0);
    app_title(a);
}

void cmd_redo(app *a, intptr_t arg) {
    (void)arg;
    if (!a->nredo) { app_status(a, 0, "nothing to redo"); return; }
    char *t = a->redo[--a->nredo];
    stack_push(&a->undo, &a->nundo, &a->cundo, t);
    load_text(a, t, 0);
    app_title(a);
}

static int any_selected(app *a) { for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) return 1; return 0; }

void cmd_copy(app *a, intptr_t arg) {
    (void)arg;
    if (!any_selected(a)) { app_status(a, 0, "select something to copy"); return; }
    /* what's inside a selected container goes with it */
    char *sel = xcalloc((size_t)a->d.nn + 1, 1);
    for (int i = 0; i < a->d.nn; i++)
        for (int k = 0; k < a->d.nn; k++) if (a->sel[k] && doc_is_inside(&a->d, i, k)) sel[i] = 1;
    char *text = doc_write(&a->d, sel);
    hxu_clipboard_set(a->ui, text, -1);
    free(text);
    free(sel);
    app_status(a, 0, "copied as .hxuml text");
}

void cmd_delete(app *a, intptr_t arg) {
    (void)arg;
    if (a->sel_edge >= 0) { doc_del_edge(&a->d, a->sel_edge); a->sel_edge = -1; app_changed(a); return; }
    int any = 0;
    for (int i = a->d.nn - 1; i >= 0; i--) if (a->sel[i]) { doc_del_node(&a->d, i); memmove(a->sel + i, a->sel + i + 1, (size_t)(a->sel_cap - i - 1)); any = 1; }
    app_select_none(a);
    if (any) app_changed(a);
}

void cmd_cut(app *a, intptr_t arg) { cmd_copy(a, arg); cmd_delete(a, arg); }

/* merge .hxuml text into the diagram; place it at (x, y) if it has no positions */
static int paste_text(app *a, const char *text, float x, float y, float offset) {
    doc in;
    doc_init(&in);
    char err[1024];
    int problems = doc_parse(&in, text, err, sizeof err);
    if (!in.nn) {
        char *nl = strchr(err, '\n');
        if (nl) *nl = 0;
        app_status(a, 1, "nothing to paste: the clipboard has no .hxuml nodes%s%s", problems ? ". " : "", problems ? err : "");
        doc_free(&in);
        return -1;
    }
    if (!a->d.kind[0] && in.kind[0]) doc_set(&a->d.kind, in.kind);
    if (!a->d.title[0] && in.title[0]) doc_set(&a->d.title, in.title);
    int positioned = 1;
    for (int i = 0; i < in.nn; i++) if (!in.nodes[i].has_pos) positioned = 0;
    in.dir = a->d.dir;
    free(in.kind); in.kind = xstrdup(a->d.kind);
    dia_update(&in, &a->measurer);
    float x0, y0, x1, y1;
    dia_bounds(&in, &a->measurer, &x0, &y0, &x1, &y1);
    float dx = positioned ? offset : x - (x0 + x1) / 2, dy = positioned ? offset : y - (y0 + y1) / 2;
    if (!a->d.nn) { dx = positioned ? 0 : 40 - x0; dy = positioned ? 0 : 40 - y0; }
    for (int i = 0; i < in.nn; i++) { in.nodes[i].x += dx; in.nodes[i].y += dy; in.nodes[i].has_pos = 1; }
    for (int e = 0; e < in.ne; e++) {
        if (in.edges[e].has_y) in.edges[e].y += dy;
        for (int k = 0; k < in.edges[e].nvia; k++) { in.edges[e].via[2 * k] += dx; in.edges[e].via[2 * k + 1] += dy; }
    }
    int first = doc_merge(&a->d, &in);
    app_select_none(a);
    app_sel_grow(a);
    for (int i = first; i < a->d.nn; i++) a->sel[i] = 1;
    int nn = in.nn, ne = in.ne;
    doc_free(&in);
    app_changed(a);
    if (problems) {
        char *nl = strchr(err, '\n');
        if (nl) *nl = 0;
        app_status(a, 1, "pasted %d nodes, %d edges; %d problem%s: %s", nn, ne, problems, problems == 1 ? "" : "s", err);
    } else app_status(a, 0, "pasted %d nodes, %d edges", nn, ne);
    return 0;
}

static void view_centre(app *a, float *x, float *y) {
    hxu_rect r = hxu_bounds(a->canvas);
    view_to_doc(a, r.w / 2, r.h / 2, x, y);
}

void cmd_paste(app *a, intptr_t arg) {
    (void)arg;
    size_t bytes;
    char *text = hxu_clipboard_get(a->ui, &bytes);
    if (!text) { app_status(a, 1, "the clipboard has no text"); return; }
    /* text of several sheets (as an AI may write for "a project"): the first goes where a paste goes, the rest become new sheets */
    doc *docs;
    int n;
    doc_parse_sheets(text, &docs, &n, NULL, 0);
    float x, y;
    view_centre(a, &x, &y);
    int fresh = !a->d.nn;
    if (n > 1) {
        char *first = doc_write(&docs[0], NULL);
        if (fresh && docs[0].sheet[0]) doc_set(&a->d.sheet, docs[0].sheet);
        paste_text(a, first, x, y, 24);
        free(first);
        if (fresh) app_fit(a);
        for (int k = 1; k < n; k++) sheet_add(a, docs[k]);
        doc_free(&docs[0]);
        app_status(a, 0, "pasted %d sheets", n);
    } else {
        doc_free(&docs[0]);
        paste_text(a, text, x, y, 24);
        if (fresh) app_fit(a);
    }
    free(docs);
    hxu_free(text);
}

void cmd_duplicate(app *a, intptr_t arg) {
    (void)arg;
    if (!any_selected(a)) return;
    char *sel = xcalloc((size_t)a->d.nn + 1, 1);
    for (int i = 0; i < a->d.nn; i++)
        for (int k = 0; k < a->d.nn; k++) if (a->sel[k] && doc_is_inside(&a->d, i, k)) sel[i] = 1;
    char *text = doc_write(&a->d, sel);
    /* a copy keeps its place in the container it was in */
    int parent = -1;
    for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) { parent = a->d.nodes[i].parent; break; }
    int first = a->d.nn;
    paste_text(a, text, 0, 0, 24);
    if (parent >= 0)
        for (int i = first; i < a->d.nn; i++) if (a->d.nodes[i].parent < 0) a->d.nodes[i].parent = parent;
    app_changed(a);
    free(text);
    free(sel);
}

void cmd_select_all(app *a, intptr_t arg) {
    (void)arg;
    app_sel_grow(a);
    for (int i = 0; i < a->d.nn; i++) a->sel[i] = 1;
    a->sel_edge = -1;
    hxu_invalidate(a->canvas);
}

void cmd_edit_text(app *a, intptr_t arg) {
    (void)arg;
    if (a->sel_edge >= 0) { editor_open_edge(a, a->sel_edge); return; }
    for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) { editor_open_node(a, i); return; }
}

void cmd_insert(app *a, intptr_t shape) {
    float x, y;
    view_centre(a, &x, &y);
    /* not on top of the last one */
    for (int tries = 0; tries < 20 && dia_node_at(&a->d, x, y) >= 0; tries++) { x += 30; y += 30; }
    app_add_node(a, (int)shape, x, y, 1);
}

void cmd_kind(app *a, intptr_t kind) { doc_set(&a->d.kind, KINDS[kind]); app_changed(a); }
void cmd_dir(app *a, intptr_t dir) { a->d.dir = (int)dir; app_changed(a); }
void cmd_relayout(app *a, intptr_t arg) { (void)arg; dia_relayout(&a->d, &a->measurer); app_changed(a); app_fit(a); }

static void titled(app *a, const char *text) { if (text) { doc_set(&a->d.title, text); app_changed(a); } }
void cmd_title(app *a, intptr_t arg) { (void)arg; editor_prompt(a, "Diagram title", a->d.title, titled); }

void cmd_zoom(app *a, intptr_t how) {
    hxu_rect r = hxu_bounds(a->canvas);
    float cx = HXU_TO_DP(r.w) / 2, cy = HXU_TO_DP(r.h) / 2;
    if (how == 1) app_zoom_at(a, 1.25f, cx, cy);
    else if (how == -1) app_zoom_at(a, 0.8f, cx, cy);
    else if (how == 0) app_zoom_at(a, 1 / a->zoom, cx, cy);
    else app_fit(a);
}

void cmd_snap(app *a, intptr_t arg) { (void)arg; a->snap = !a->snap; app_status(a, 0, "snap to grid %s", a->snap ? "on" : "off"); }
void cmd_grid(app *a, intptr_t arg) { (void)arg; a->grid = !a->grid; hxu_invalidate(a->canvas); }

void cmd_arrow(app *a, intptr_t arrow) {
    a->cur_arrow = (int)arrow;
    if (a->sel_edge >= 0) { a->d.edges[a->sel_edge].arrow = (int)arrow; app_changed(a); }
    hxu_invalidate(a->palette);
}

void cmd_ortho(app *a, intptr_t arg) {
    (void)arg;
    if (a->sel_edge < 0) return;
    a->d.edges[a->sel_edge].ortho = !a->d.edges[a->sel_edge].ortho;
    app_changed(a);
}

void cmd_reverse(app *a, intptr_t arg) {
    (void)arg;
    if (a->sel_edge < 0) return;
    edge *e = &a->d.edges[a->sel_edge];
    int t = e->from; e->from = e->to; e->to = t;
    char *s = e->head; e->head = e->tail; e->tail = s;
    for (int lo = 0, hi = e->nvia - 1; lo < hi; lo++, hi--)     /* the bends run from the new start */
        for (int c = 0; c < 2; c++) { float v = e->via[2 * lo + c]; e->via[2 * lo + c] = e->via[2 * hi + c]; e->via[2 * hi + c] = v; }
    app_changed(a);
}

void cmd_straighten(app *a, intptr_t arg) {
    (void)arg;
    if (a->sel_edge < 0 || !a->d.edges[a->sel_edge].nvia) return;
    doc_via_clear(&a->d.edges[a->sel_edge]);
    app_changed(a);
}

void cmd_fill(app *a, intptr_t color) {
    for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) a->d.nodes[i].fill = (uint32_t)color;
    app_changed(a);
}

void cmd_shape(app *a, intptr_t shape) {
    for (int i = 0; i < a->d.nn; i++)
        if (a->sel[i]) {
            node *n = &a->d.nodes[i];
            if (SHAPES[n->shape].unlabelled && !n->label[0] && !SHAPES[shape].unlabelled) doc_set(&n->label, n->id);
            n->shape = (int)shape;
            n->has_size = 0;
        }
    app_changed(a);
}

void cmd_reset_size(app *a, intptr_t arg) {
    (void)arg;
    for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) a->d.nodes[i].has_size = 0;
    app_changed(a);
}

void cmd_guide(app *a, intptr_t arg) {
    (void)arg;
    char *dir = exe_dir();
    const char *tries[4];
    char *t0 = dir ? xprintf("%s/AGENTS.md", dir) : NULL, *t1 = dir ? xprintf("%s/../AGENTS.md", dir) : NULL;
    tries[0] = t0; tries[1] = t1; tries[2] = "AGENTS.md"; tries[3] = NULL;
    char *text = NULL;
    const char *found = NULL;
    for (int i = 0; i < 3 && !text; i++) if (tries[i] && (text = read_file(tries[i], NULL))) found = tries[i];
    if (text) {
        hxu_clipboard_set(a->ui, text, -1);
        app_status(a, 0, "copied the format guide (%s) - paste it into your AI chat, then paste its answer here with Ctrl+V", found);
    } else app_status(a, 1, "AGENTS.md wasn't found next to hxuml");
    free(text); free(t0); free(t1); free(dir);
}

void cmd_about(app *a, intptr_t arg) {
    (void)arg;
    app_status(a, 0, "hxuml " HXUML_VERSION " - UML and architecture diagrams, drawn on the GPU with hxui. CC0.");
}

/* ---- the root: closing, keys, the file watcher -------------------------------------------------- */

static void poll_file(app *a) {
    if (!a->file) return;
    long long m = file_mtime(a->file);
    if (!m || m == a->mtime) return;
    a->mtime = m;
    if (app_modified(a)) { app_status(a, 1, "%s changed on disk; File > Reload discards your changes", path_base(a->file)); return; }
    char *text = read_file(a->file, NULL);
    if (!text) return;
    int problems = load_file_text(a, text, 1);
    free(text);
    if (!problems) app_status(a, 0, "reloaded %s (changed on disk)", path_base(a->file));
}

static int root_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (tutorial_event(a, e)) return 1;
    switch (e->type) {
    case HXU_EV_CLOSE:                                  /* 1 keeps the window open: asked first */
        if (!app_modified(a)) return 0;
        app_then(a, "closing", quit_now);
        return 1;
    case HXU_EV_WAKE: {
        uint64_t now = hxu_time_us(a->ui);
        if (now >= a->next_poll) { poll_file(a); a->next_poll = now + 1000000; }
        hxu_wake_at(a->ui, a->next_poll);
        return 1;
    }
    case HXU_EV_KEY_DOWN:
        if (e->phase == HXU_PHASE_BUBBLE || e->phase == HXU_PHASE_TARGET) return chrome_key(a, e->data);
        return 0;
    }
    return 0;
}

static void layout(app *a) {
    hxu_set_anchor(a->menubar, (hxu_anchor){ 0, 0, 65536, 0 }, 0, 0, 0, MENUBAR_H);
    hxu_set_anchor(a->palette_box, (hxu_anchor){ 0, 0, 0, 65536 }, 0, MENUBAR_H, PALETTE_W, -STATUS_H);
    hxu_set_anchor(a->tabbar, (hxu_anchor){ 0, 0, 65536, 0 }, PALETTE_W, MENUBAR_H, 0, CANVAS_TOP);
    hxu_set_anchor(a->canvas_box, HXU_STRETCH, PALETTE_W, CANVAS_TOP, 0, -STATUS_H);
    hxu_set_anchor(a->status, (hxu_anchor){ 0, 65536, 65536, 65536 }, 0, -STATUS_H, 0, 0);
}

static int shoot_to(app *a, const char *file) {
    int w, h;
    hxu_size_px(a->ui, &w, &h);
    uint32_t *px = xmalloc(sizeof(uint32_t) * (size_t)w * (size_t)h);
    int rc = hxu_screenshot(a->ui, px);
    if (!rc) rc = png_write(file, px, w, h);
    free(px);
    if (rc) fprintf(stderr, "hxuml: can't take the screenshot\n");
    return rc;
}
static int shoot(app *a) { return shoot_to(a, a->shot); }

int app_main(const char *path, const char *shot, const char *replay, const char *play) {
    app *a = xcalloc(1, sizeof *a);
    doc_init(&a->d);
    a->zoom = 1;
    a->snap = 1;
    a->grid = 1;
    a->cur_shape = SH_CLASS;
    a->cur_arrow = AR_NAV;
    a->sel_edge = -1;
    a->drag_node = a->hover_node = -1;
    a->pal_hover = a->pal_down = -1;
    a->bar_hover = a->menu_bar = -1;
    a->shot = shot ? xstrdup(shot) : NULL;
    if (fonts_load(&a->fs)) { fprintf(stderr, "hxuml: no font found (set HXUML_FONT to a .ttf file)\n"); return 2; }
    a->ui = hxu_open(&(hxu_desc){ .title = "hxuml", .width = HXU_DP(1280), .height = HXU_DP(800),
                                  .background = C_BG, .glyph_atlas = 2048 });
    if (!a->ui) { fprintf(stderr, "hxuml: can't open a window (no display, or no OpenGL 2)\n"); return 2; }
    for (int k = 0; k < 3; k++) if (a->fs.ttf[k]) a->font[k] = hxu_font_new(a->ui, a->fs.ttf[k], a->fs.size[k], 0);
    if (!a->font[0]) { fprintf(stderr, "hxuml: %s isn't a font hxui can read\n", a->fs.path[0]); return 2; }
    a->rf = rfonts_new(&a->fs);
    a->measurer = (painter){ .ctx = a, .measure = m_measure };
    a->path = hxu_path_new();
    app_sel_grow(a);

    hxu_surface *root = hxu_root(a->ui);
    hxu_set_user(root, a);
    hxu_set_handler(root, root_on);
    chrome_build(a);
    sheets_build(a);
    canvas_build(a);
    editor_build(a);
    dialog_build(a);
    layout(a);
    hxu_raise(a->scrim);
    tutorial_build(a);                                   /* the caption, over everything */
    for (int i = 0; i < 2; i++) hxu_step(a->ui, 0);      /* laid out, so fitting knows the canvas's size */

    a->saved = sheets_text(a);
    app_reset_history(a);
    if (path) {
        if (file_mtime(path)) app_open_file(a, path);
        else { doc_set(&a->file, path); app_status(a, 0, "%s is new: it's created when you save", path_base(path)); }
    } else app_status(a, 0, "drag shapes in from the left, double-click to type, drag the blue dot to connect. Ctrl+V pastes .hxuml text from an AI.");
    app_title(a);
    hxu_focus(a->canvas);
    a->next_poll = hxu_time_us(a->ui) + 1000000;
    hxu_wake_at(a->ui, a->next_poll);
    if (replay) {
        char *script = read_file(replay, NULL);
        if (!script || hxu_replay(a->ui, script)) fprintf(stderr, "hxuml: %s: can't replay it all\n", replay);
        free(script);
    }
    if (play) {                                          /* a tutorial from a file, as Help > Tutorials plays one */
        char *script = read_file(play, NULL);
        if (!script || tutorial_play(a, script, path_base(play))) fprintf(stderr, "hxuml: %s: can't play it all\n", play);
        free(script);
    }

    int rc = 0;
    if (a->shot) {
        /* HXUML_SHOTS=4.5,10: also screenshots at those seconds, as SHOT-1.png, SHOT-2.png... (for docs and tests) */
        const char *times = getenv("HXUML_SHOTS");
        int taken = 0;
        uint64_t t0 = hxu_time_us(a->ui);
        for (int i = 0; i < 20000 && (i < 6 || hxu_replaying(a->ui)); i++) {
            while (times && *times) {
                double at = strtod(times, NULL);
                if ((double)(hxu_time_us(a->ui) - t0) < at * 1e6) break;
                char *f = xprintf("%.*s-%d.png", (int)(strlen(a->shot) - strlen(path_ext(a->shot))), a->shot, ++taken);
                shoot_to(a, f);
                free(f);
                times = strchr(times, ',');
                if (times) times++;
            }
            hxu_wake_at(a->ui, hxu_time_us(a->ui) + 16000);
            if (!hxu_step(a->ui, 1)) break;
        }
        for (int i = 0; i < 4; i++) hxu_step(a->ui, 0);
        rc = shoot(a) ? 1 : 0;
        if (getenv("HXUML_DUMP")) {                      /* for tests: the diagram and the selection */
            char *t = sheets_text(a);           /* the whole file; selected: on the sheet on show */
            fprintf(stderr, "%s--\nselected:", t);
            for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) fprintf(stderr, " %s", a->d.nodes[i].id);
            fprintf(stderr, "\nedge: %d\neditor: %d\nsheets: %d, showing %d\nstatus: %s\n", a->sel_edge, a->ed_mode, a->ntabs, a->cur_tab + 1, a->status_text);
            free(t);
        }
        if ((replay || play) && hxu_replay_missed(a->ui)) { fprintf(stderr, "hxuml: the replay missed %d surfaces\n", hxu_replay_missed(a->ui)); rc = 1; }
    } else rc = hxu_run(a->ui);

    tutorials_free(a);
    sheets_free(a);
    dialog_free(a);
    hxu_path_free(a->path);
    for (int k = 0; k < 3; k++) if (a->font[k]) hxu_font_free(a->font[k]);
    hxu_close(a->ui);
    rfonts_free(a->rf);
    fonts_free(&a->fs);
    doc_free(&a->d);
    clear_stack(a->undo, &a->nundo); clear_stack(a->redo, &a->nredo);
    free(a->undo); free(a->redo); free(a->sel); free(a->start_xy);
    for (int e = 0; e < a->nvia0; e++) free(a->via0[e]);
    free(a->via0);
    free(a->file); free(a->saved); free(a->mitems); free(a->ed_text); free(a->ed_caption); free(a->shot);
    free(a);
    return rc;
}
