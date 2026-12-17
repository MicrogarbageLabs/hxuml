/* editor.c -- the text box over the canvas: a node's text, an edge's label,
 * or a one-line prompt (a file name, the title). */
#include "app.h"
#include "util.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define ED_FS  HXU_DP(14)
#define ED_LH  HXU_DP(20)
#define ED_PAD HXU_DP(10)

static int line_start(const char *s, int i) { while (i > 0 && s[i - 1] != '\n') i--; return i; }
static int line_end(const char *s, int i) { while (s[i] && s[i] != '\n') i++; return i; }
static int next_char(const char *s, int i) { if (!s[i]) return i; i++; while ((s[i] & 0xC0) == 0x80) i++; return i; }
static int prev_char(const char *s, int i) { if (i <= 0) return 0; i--; while (i > 0 && (s[i] & 0xC0) == 0x80) i--; return i; }

static int sel_range(app *a, int *s0, int *s1) {
    if (a->ed_anchor < 0 || a->ed_anchor == a->ed_caret) return 0;
    *s0 = a->ed_anchor < a->ed_caret ? a->ed_anchor : a->ed_caret;
    *s1 = a->ed_anchor < a->ed_caret ? a->ed_caret : a->ed_anchor;
    return 1;
}

static void replace(app *a, int s0, int s1, const char *ins, size_t n) {
    buf b = { 0 };
    buf_put(&b, a->ed_text, (size_t)s0);
    buf_put(&b, ins, n);
    buf_puts(&b, a->ed_text + s1);
    free(a->ed_text);
    a->ed_text = buf_take(&b);
    a->ed_caret = s0 + (int)n;
    a->ed_anchor = -1;
}

static void insert(app *a, const char *s, size_t n) {
    int s0, s1;
    if (!sel_range(a, &s0, &s1)) s0 = s1 = a->ed_caret;
    replace(a, s0, s1, s, n);
}

/* ---- placing and drawing ------------------------------------------------------------------- */

static void place(app *a) {
    hxu_unit w = 0;
    int lines = 1;
    const char *p = a->ed_text;
    for (;;) {
        const char *e = strchr(p, '\n');
        int n = e ? (int)(e - p) : (int)strlen(p);
        hxu_unit lw = hxu_text_measure(a->font[0], ED_FS, p, n).width;
        if (lw > w) w = lw;
        if (!e) break;
        lines++;
        p = e + 1;
    }
    hxu_unit cap = a->ed_mode == ED_PROMPT ? ED_LH + HXU_DP(4) : 0;
    w += 2 * ED_PAD + HXU_DP(20);
    hxu_unit h = (hxu_unit)lines * ED_LH + 2 * ED_PAD + cap;
    hxu_rect cv = hxu_layout_rect(a->canvas_box);
    hxu_unit x, y;
    if (a->ed_mode == ED_PROMPT) {
        if (w < HXU_DP(560)) w = HXU_DP(560);
        x = cv.x + (cv.w - w) / 2;
        y = cv.y + cv.h / 3;
    } else {
        float dx, dy, minw;
        if (a->ed_mode == ED_NODE && a->ed_index < a->d.nn) {
            const node *n = &a->d.nodes[a->ed_index];
            dx = n->x; dy = n->y; minw = n->w * a->zoom;
        } else {
            dia_edge_label_at(&a->d, a->ed_index, &dx, &dy);
            minw = 0;
            dy -= 12;
        }
        if (w < HXU_DP(minw)) w = HXU_DP(minw);
        if (w < HXU_DP(240)) w = HXU_DP(240);
        x = cv.x + doc_to_view_x(a, dx);
        y = cv.y + doc_to_view_y(a, dy);
        if (a->ed_mode == ED_EDGE) x -= w / 2;
    }
    if (x + w > cv.x + cv.w - HXU_DP(8)) x = cv.x + cv.w - HXU_DP(8) - w;
    if (y + h > cv.y + cv.h - HXU_DP(8)) y = cv.y + cv.h - HXU_DP(8) - h;
    if (x < cv.x + HXU_DP(8)) x = cv.x + HXU_DP(8);
    if (y < cv.y + HXU_DP(8)) y = cv.y + HXU_DP(8);
    a->ed_w = w; a->ed_h = h;
    hxu_set_anchor(a->editor, HXU_PIN(0, 0), x, y, x + w, y + h);
    hxu_invalidate(a->editor);
}

static hxu_unit text_top(app *a) { return ED_PAD + (a->ed_mode == ED_PROMPT ? ED_LH + HXU_DP(4) : 0); }

static void editor_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_shadow(c, (hxu_rect){ 0, HXU_DP(3), b.w, b.h }, HXU_DP(6), HXU_DP(14), 0x55000000u);
    hxu_fill(c, b, HXU_DP(6), 0xFFFFFFFFu);
    hxu_stroke(c, b, HXU_DP(6), HXU_DP(2), C_PICK);
    hxu_unit asc = hxu_text_measure(a->font[0], ED_FS, "Hg", 2).ascent;
    if (a->ed_mode == ED_PROMPT && a->ed_caption)
        hxu_draw_text(c, a->font[1] ? a->font[1] : a->font[0], HXU_DP(13), ED_PAD, ED_PAD + asc, a->ed_caption, -1, 0xFF56606Bu);
    int s0 = 0, s1 = 0, has = sel_range(a, &s0, &s1);
    hxu_unit y = text_top(a);
    int i = 0;
    const char *t = a->ed_text;
    for (;;) {
        int e = line_end(t, i);
        if (has && s1 > i && s0 <= e) {
            int a0 = s0 > i ? s0 : i, a1 = s1 < e ? s1 : e;
            hxu_unit x0 = hxu_text_measure(a->font[0], ED_FS, t + i, a0 - i).width;
            hxu_unit x1 = hxu_text_measure(a->font[0], ED_FS, t + i, a1 - i).width;
            if (s1 > e) x1 += HXU_DP(5);
            hxu_fill(c, (hxu_rect){ ED_PAD + x0, y, x1 - x0, ED_LH }, 0, 0xFFC8DCFFu);
        }
        /* in a node, the first line is the name: bold, and "--" lines are rules */
        int first = a->ed_mode == ED_NODE && i == 0;
        hxu_font *f = first && a->font[1] ? a->font[1] : a->font[0];
        if (a->ed_mode == ED_NODE && e - i == 2 && t[i] == '-' && t[i + 1] == '-')
            hxu_fill(c, (hxu_rect){ ED_PAD + HXU_DP(24), y + ED_LH / 2, b.w - 2 * ED_PAD - HXU_DP(24), HXU_DP(1) }, 0, 0xFFB8C0CAu);
        hxu_draw_text(c, f, ED_FS, ED_PAD, y + (ED_LH + asc) / 2 - HXU_DP(2), t + i, e - i, 0xFF1C2530u);
        if (a->ed_caret >= i && a->ed_caret <= e) {
            hxu_unit cx = ED_PAD + hxu_text_measure(f, ED_FS, t + i, a->ed_caret - i).width;
            hxu_fill(c, (hxu_rect){ cx, y + HXU_DP(2), HXU_DP(1.5f), ED_LH - HXU_DP(4) }, 0, C_PICK);
        }
        if (!t[e]) break;
        i = e + 1;
        y += ED_LH;
    }
}

static int index_at(app *a, hxu_unit x, hxu_unit y) {
    int line = (int)((y - text_top(a)) / ED_LH);
    if (line < 0) line = 0;
    const char *t = a->ed_text;
    int i = 0;
    for (int k = 0; k < line && t[line_end(t, i)]; k++) i = line_end(t, i) + 1;
    int e = line_end(t, i);
    hxu_font *f = a->ed_mode == ED_NODE && i == 0 && a->font[1] ? a->font[1] : a->font[0];
    return i + hxu_text_index(f, ED_FS, t + i, e - i, x - ED_PAD);
}

/* ---- keys ---------------------------------------------------------------------------------------- */

static void vertical(app *a, int dir) {
    const char *t = a->ed_text;
    int ls = line_start(t, a->ed_caret);
    hxu_unit x = hxu_text_measure(a->font[0], ED_FS, t + ls, a->ed_caret - ls).width;
    int target;
    if (dir < 0) { if (!ls) { a->ed_caret = 0; return; } target = line_start(t, ls - 1); }
    else { int le = line_end(t, a->ed_caret); if (!t[le]) { a->ed_caret = le; return; } target = le + 1; }
    int te = line_end(t, target);
    a->ed_caret = target + hxu_text_index(a->font[0], ED_FS, t + target, te - target, x);
}

static int editor_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET || !a->ed_mode) return 0;
    switch (e->type) {
    case HXU_EV_POINTER_DOWN: {
        hxu_pointer *p = e->data;
        int i = index_at(a, p->x, p->y);
        if (p->mods & HXU_MOD_SHIFT) { if (a->ed_anchor < 0) a->ed_anchor = a->ed_caret; }
        else a->ed_anchor = i;
        a->ed_caret = i;
        hxu_invalidate(s);
        return 1;
    }
    case HXU_EV_POINTER_MOVE: {
        hxu_pointer *p = e->data;
        if (p->buttons & 1) { a->ed_caret = index_at(a, p->x, p->y); hxu_invalidate(s); }
        hxu_set_cursor(a->ui, HXU_CURSOR_TEXT);
        return 1;
    }
    case HXU_EV_LEAVE: hxu_set_cursor(a->ui, HXU_CURSOR_ARROW); return 1;
    case HXU_EV_POINTER_UP: case HXU_EV_WHEEL: return 1;
    case HXU_EV_TEXT: {
        hxu_text *t = e->data;
        if ((unsigned char)t->utf8[0] < 32 || t->utf8[0] == 127) return 1;
        insert(a, t->utf8, strlen(t->utf8));
        place(a);
        return 1;
    }
    case HXU_EV_KEY_DOWN: {
        hxu_key *k = e->data;
        int ctrl = k->mods & HXU_MOD_CTRL, shift = k->mods & HXU_MOD_SHIFT;
        const char *t = a->ed_text;
        int len = (int)strlen(t), s0, s1;
        int moving = 0, old = a->ed_caret;
        switch (k->key) {
        case HXU_KEY_ESCAPE: editor_cancel(a); return 1;
        case HXU_KEY_ENTER:
            if (ctrl || a->ed_mode == ED_PROMPT || (a->ed_mode == ED_EDGE && !shift)) { editor_commit(a); return 1; }
            insert(a, "\n", 1);
            break;
        case HXU_KEY_BACKSPACE:
            if (sel_range(a, &s0, &s1)) replace(a, s0, s1, "", 0);
            else if (a->ed_caret > 0) replace(a, prev_char(t, a->ed_caret), a->ed_caret, "", 0);
            break;
        case HXU_KEY_DELETE:
            if (sel_range(a, &s0, &s1)) replace(a, s0, s1, "", 0);
            else if (a->ed_caret < len) replace(a, a->ed_caret, next_char(t, a->ed_caret), "", 0);
            break;
        case HXU_KEY_LEFT: moving = 1; a->ed_caret = prev_char(t, a->ed_caret); break;
        case HXU_KEY_RIGHT: moving = 1; a->ed_caret = next_char(t, a->ed_caret); break;
        case HXU_KEY_HOME: moving = 1; a->ed_caret = ctrl ? 0 : line_start(t, a->ed_caret); break;
        case HXU_KEY_END: moving = 1; a->ed_caret = ctrl ? len : line_end(t, a->ed_caret); break;
        case HXU_KEY_UP: moving = 1; vertical(a, -1); break;
        case HXU_KEY_DOWN: moving = 1; vertical(a, 1); break;
        default:
            if (!ctrl) return 1;               /* characters come as text */
            switch (k->key) {
            case 'a': a->ed_anchor = 0; a->ed_caret = len; break;
            case 'c': case 'x':
                if (sel_range(a, &s0, &s1)) {
                    hxu_clipboard_set(a->ui, t + s0, s1 - s0);
                    if (k->key == 'x') replace(a, s0, s1, "", 0);
                }
                break;
            case 'v': {
                size_t n;
                char *clip = hxu_clipboard_get(a->ui, &n);
                if (clip) {
                    /* one-line boxes take one line */
                    if (a->ed_mode == ED_PROMPT) for (size_t i = 0; i < n; i++) if (clip[i] == '\n' || clip[i] == '\r') { n = i; break; }
                    buf b = { 0 };
                    for (size_t i = 0; i < n; i++) if (clip[i] != '\r') buf_putc(&b, clip[i]);
                    insert(a, b.s ? b.s : "", b.n);
                    buf_free(&b);
                    hxu_free(clip);
                }
                break;
            }
            default: return 1;
            }
        }
        if (moving) {
            if (shift) { if (a->ed_anchor < 0) a->ed_anchor = old; }
            else a->ed_anchor = -1;
        }
        place(a);
        return 1;
    }
    case HXU_EV_KEY_UP: return 1;
    case HXU_EV_BLUR: return 0;
    }
    return 0;
}

/* ---- opening and closing --------------------------------------------------------------------------- */

static void open_with(app *a, int mode, int index, char *text, int caret, int anchor) {
    free(a->ed_text);
    a->ed_text = text;
    a->ed_mode = mode;
    a->ed_index = index;
    a->ed_caret = caret;
    a->ed_anchor = anchor;
    hxu_set_flags(a->editor, 0, HXU_HIDDEN);
    hxu_raise(a->editor);
    hxu_raise(a->scrim);
    place(a);
    hxu_focus(a->editor);
}

void editor_open_node(app *a, int i) {
    if (a->ed_mode) editor_commit(a);
    if (i < 0 || i >= a->d.nn) return;
    const node *n = &a->d.nodes[i];
    buf b = { 0 };
    if (n->stereo[0]) buf_printf(&b, "<<%s>>\n", n->stereo);
    int name_at = (int)b.n;
    buf_puts(&b, n->label);
    int name_end = (int)b.n;
    if (n->body[0] || strchr(n->body, '\n')) { buf_putc(&b, '\n'); buf_puts(&b, n->body); }
    char *text = buf_take(&b);
    /* a new node's made-up name is selected, so typing replaces it */
    int fresh = !strncmp(n->label, n->id, strlen(n->id)) && !n->body[0];
    open_with(a, ED_NODE, i, text, name_end, fresh ? name_at : -1);
    app_status(a, 0, "First line: the name. Then details; a line \"--\" starts a new compartment. Ctrl+Enter or click outside to finish, Esc cancels.");
}

void editor_open_edge(app *a, int ei) {
    if (a->ed_mode) editor_commit(a);
    if (ei < 0 || ei >= a->d.ne) return;
    const edge *e = &a->d.edges[ei];
    buf b = { 0 };
    buf_puts(&b, e->label);
    int end = (int)b.n;
    if (e->tail[0]) buf_printf(&b, "\nfrom: %s", e->tail);
    if (e->head[0]) buf_printf(&b, "\nto: %s", e->head);
    if (e->divider[0]) buf_printf(&b, "\nelse: %s", e->divider);
    open_with(a, ED_EDGE, ei, buf_take(&b), end, e->label[0] ? 0 : -1);
    app_status(a, 0, "The label. Add lines \"from: 1\" and \"to: 0..*\" for multiplicities (Shift+Enter for a new line). Enter to finish.");
}

void editor_prompt(app *a, const char *caption, const char *initial, void (*done)(app *a, const char *text)) {
    if (a->ed_mode) editor_commit(a);
    doc_set(&a->ed_caption, caption);
    a->ed_done = done;
    char *t = xstrdup(initial ? initial : "");
    int len = (int)strlen(t);
    open_with(a, ED_PROMPT, -1, t, len, 0);
}

static void close_editor(app *a) {
    a->ed_mode = ED_OFF;
    hxu_set_flags(a->editor, HXU_HIDDEN, 0);
    hxu_focus(a->canvas);
    hxu_invalidate(a->canvas);
}

static char *trimmed(const char *s, size_t n) {
    while (n && isspace((unsigned char)*s)) { s++; n--; }
    while (n && isspace((unsigned char)s[n - 1])) n--;
    return xstrndup(s, n);
}

void editor_commit(app *a) {
    int mode = a->ed_mode;
    if (!mode) return;
    char *text = a->ed_text;
    a->ed_text = NULL;
    close_editor(a);
    if (mode == ED_PROMPT) {
        void (*done)(app *, const char *) = a->ed_done;
        a->ed_done = NULL;
        if (done) done(a, text);
        free(text);
        return;
    }
    if (mode == ED_NODE && a->ed_index < a->d.nn) {
        node *n = &a->d.nodes[a->ed_index];
        char *p = text;
        /* a first line <<like this>> is the stereotype */
        size_t l0 = strcspn(p, "\n");
        char *t0 = trimmed(p, l0);
        size_t tl = strlen(t0);
        if (tl > 4 && !strncmp(t0, "<<", 2) && !strcmp(t0 + tl - 2, ">>")) {
            char *st = xstrndup(t0 + 2, tl - 4);
            doc_set(&n->stereo, st);
            free(st);
            p += l0 + (p[l0] == '\n');
        } else if (n->stereo[0]) doc_set(&n->stereo, "");
        free(t0);
        size_t l1 = strcspn(p, "\n");
        char *name = trimmed(p, l1);
        doc_set(&n->label, name);
        free(name);
        p += l1;
        if (*p == '\n') p++;
        /* trailing empty lines go */
        size_t bl = strlen(p);
        while (bl && (p[bl - 1] == '\n' || p[bl - 1] == ' ')) bl--;
        char *body = xstrndup(p, bl);
        doc_set(&n->body, body);
        free(body);
        n->has_size = n->has_size && doc_has_children(&a->d, a->ed_index);
        /* a made-up id ("Class3") follows the name, so the file reads well */
        char base[64];
        snprintf(base, sizeof base, "%c%s", toupper((unsigned char)SHAPES[n->shape].name[0]), SHAPES[n->shape].name + 1);
        size_t bl2 = strlen(base);
        int made_up = !strncmp(n->id, base, bl2);
        for (const char *q = n->id + bl2; made_up && *q; q++) if (!isdigit((unsigned char)*q)) made_up = 0;
        if (made_up && n->label[0]) {
            char *old = n->id;
            n->id = xstrdup("");
            char *id = doc_unique_id(&a->d, n->label);
            free(n->id);
            n->id = id;
            free(old);
        }
    } else if (mode == ED_EDGE && a->ed_index < a->d.ne) {
        edge *e = &a->d.edges[a->ed_index];
        buf label = { 0 };
        doc_set(&e->tail, ""); doc_set(&e->head, ""); doc_set(&e->divider, "");
        const char *p = text;
        for (;;) {
            size_t n = strcspn(p, "\n");
            char *ln = trimmed(p, n);
            if (!strncasecmp_portable(ln, "from:", 5)) { char *v = trimmed(ln + 5, strlen(ln + 5)); doc_set(&e->tail, v); free(v); }
            else if (!strncasecmp_portable(ln, "to:", 3)) { char *v = trimmed(ln + 3, strlen(ln + 3)); doc_set(&e->head, v); free(v); }
            else if (!strncasecmp_portable(ln, "else:", 5)) { char *v = trimmed(ln + 5, strlen(ln + 5)); doc_set(&e->divider, v); free(v); }
            else if (ln[0]) { if (label.n) buf_putc(&label, '\n'); buf_puts(&label, ln); }
            free(ln);
            if (!p[n]) break;
            p += n + 1;
        }
        char *l = buf_take(&label);
        doc_set(&e->label, l);
        free(l);
    }
    free(text);
    app_changed(a);
    app_status(a, 0, "");
}

void editor_cancel(app *a) {
    int mode = a->ed_mode;
    if (!mode) return;
    close_editor(a);
    free(a->ed_text);
    a->ed_text = NULL;
    if (mode == ED_PROMPT) {
        void (*done)(app *, const char *) = a->ed_done;
        a->ed_done = NULL;
        if (done) done(a, NULL);
    }
    app_status(a, 0, "");
}

void editor_build(app *a) {
    a->editor = hxu_surface_new(hxu_root(a->ui), &(hxu_surface_desc){ .name = "editor", .anchor = HXU_PIN(0, 0),
        .flags = HXU_HIDDEN | HXU_FOCUSABLE, .draw = editor_draw, .on = editor_on, .user = a });
    a->ed_text = xstrdup("");
    a->ed_anchor = -1;
}
