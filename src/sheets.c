/* sheets.c -- the sheets of the open file, one tab each.
 *
 * A .hxuml file can hold several sheets, each a diagram of its own (see
 * doc.h). The sheet on show lives in the app's own fields (a->d, the undo
 * stacks, the selection, the view), so the rest of the editor never thinks
 * about sheets. Switching puts those away in the old sheet's slot of
 * a->tabs and takes the new sheet's out. The file, what was saved and the
 * file watcher belong to the whole file. */
#include "app.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAB_FS    HXU_DP(12.5f)
#define TAB_PAD   HXU_DP(12)
#define TAB_X     HXU_DP(18)       /* room for the close button */
#define TAB_MAXW  HXU_DP(220)
#define TAB_MINW  HXU_DP(56)
#define PLUS_W    HXU_DP(30)

/* ---- putting a sheet away and taking it out ---------------------------------------------------- */

static void stash(app *a, tabstate *t) {
    *t = (tabstate){ a->d, a->undo, a->nundo, a->cundo, a->redo, a->nredo, a->credo,
                     a->sel, a->sel_cap, a->sel_edge, a->start_xy, a->ox, a->oy, a->zoom, 0 };
    memset(&a->d, 0, sizeof a->d);
    a->undo = a->redo = NULL; a->nundo = a->cundo = a->nredo = a->credo = 0;
    a->sel = NULL; a->sel_cap = 0; a->sel_edge = -1;
    a->start_xy = NULL;
}

/* returns the sheet's "fit me when shown" mark */
static int unstash(app *a, tabstate *t) {
    a->d = t->d;
    a->undo = t->undo; a->nundo = t->nundo; a->cundo = t->cundo;
    a->redo = t->redo; a->nredo = t->nredo; a->credo = t->credo;
    a->sel = t->sel; a->sel_cap = t->sel_cap; a->sel_edge = t->sel_edge; a->start_xy = t->start_xy;
    a->ox = t->ox; a->oy = t->oy; a->zoom = t->zoom;
    int fit = t->fit;
    memset(t, 0, sizeof *t);
    return fit;
}

static void free_state(tabstate *t) {
    doc_free(&t->d);
    for (int i = 0; i < t->nundo; i++) free(t->undo[i]);
    for (int i = 0; i < t->nredo; i++) free(t->redo[i]);
    free(t->undo); free(t->redo); free(t->sel); free(t->start_xy);
    memset(t, 0, sizeof *t);
}

/* a sheet that has not been shown yet: its history starts with it as it is */
static void put_away(tabstate *t, doc d) {
    memset(t, 0, sizeof *t);
    t->d = d;
    t->cundo = 8;
    t->undo = xmalloc(sizeof(char *) * (size_t)t->cundo);
    t->undo[t->nundo++] = doc_write(&t->d, NULL);
    t->sel_edge = -1;
    t->zoom = 1;
    t->fit = 1;
}

/* whatever the pointer or the text box was doing belongs to the sheet that is going */
static void leave_current(app *a) {
    if (a->ed_mode != ED_OFF) editor_commit(a);
    menu_close(a);
    a->mode = MODE_NONE;
    a->drag_node = a->hover_node = -1;
}

static void show_current(app *a, int fit) {
    app_sel_grow(a);
    dia_update(&a->d, &a->measurer);
    if (fit) app_fit(a);
    app_title(a);
    hxu_invalidate(a->canvas);
    hxu_invalidate(a->status);
    hxu_invalidate(a->menubar);
    hxu_invalidate(a->tabbar);
}

static doc *sheet_doc(app *a, int k) { return k == a->cur_tab ? &a->d : &a->tabs[k].d; }

/* ---- the whole file -------------------------------------------------------------------------------- */

char *sheets_text(app *a) {
    const doc **all = xmalloc(sizeof(doc *) * (size_t)a->ntabs);
    for (int k = 0; k < a->ntabs; k++) all[k] = sheet_doc(a, k);
    char *t = doc_write_sheets(all, a->ntabs);
    free(all);
    return t;
}

/* back to one sheet, the one on show (app_new_doc empties it) */
void sheets_reset(app *a) {
    for (int k = 0; k < a->ntabs; k++) if (k != a->cur_tab) free_state(&a->tabs[k]);
    a->tabs[0] = (tabstate){ 0 };
    a->ntabs = 1;
    a->cur_tab = 0;
    a->tab_hover = -1;
    if (a->tabbar) hxu_invalidate(a->tabbar);
}

/* the sheets of a file just read, laid out; sheet `show` goes on show. Takes the docs. */
void sheets_load(app *a, doc *docs, int n, int show) {
    leave_current(a);
    for (int k = 0; k < a->ntabs; k++) if (k != a->cur_tab) free_state(&a->tabs[k]);
    doc_free(&a->d);
    a->tabs = xrealloc(a->tabs, sizeof(tabstate) * (size_t)n);
    memset(a->tabs, 0, sizeof(tabstate) * (size_t)n);
    if (show >= n) show = n - 1;
    for (int k = 0; k < n; k++) {
        dia_update(&docs[k], &a->measurer);           /* positions found by layout don't count as changes */
        if (k == show) a->d = docs[k];
        else put_away(&a->tabs[k], docs[k]);
    }
    a->ntabs = n;
    a->cur_tab = show;
    a->tab_hover = -1;
    app_select_none(a);
    app_reset_history(a);
    show_current(a, 0);
}

/* ---- the sheets ------------------------------------------------------------------------------------ */

static void sheet_name(app *a, int k, char *out, size_t size) {
    const char *s = sheet_doc(a, k)->sheet;
    if (s[0]) snprintf(out, size, "%s", s); else snprintf(out, size, "Sheet %d", k + 1);
}

static int name_taken(app *a, const char *name, int except) {
    char n[256];
    for (int k = 0; k < a->ntabs; k++) { if (k == except) continue; sheet_name(a, k, n, sizeof n); if (!strcmp(n, name)) return 1; }
    return 0;
}

void sheet_switch(app *a, int k) {
    if (k < 0 || k >= a->ntabs || k == a->cur_tab) return;
    leave_current(a);
    stash(a, &a->tabs[a->cur_tab]);
    int fit = unstash(a, &a->tabs[k]);
    a->cur_tab = k;
    show_current(a, fit);
    char name[256];
    sheet_name(a, k, name, sizeof name);
    app_status(a, 0, "sheet %d of %d: %s", k + 1, a->ntabs, name);
}

/* a new sheet after the one on show, holding d (taken), shown */
int sheet_add(app *a, doc d) {
    leave_current(a);
    if (!d.sheet[0] || name_taken(a, d.sheet, -1)) {
        const char *base = d.sheet[0] ? d.sheet : "Sheet";
        char name[256];
        for (int i = d.sheet[0] ? 2 : a->ntabs + 1;; i++) { snprintf(name, sizeof name, "%s %d", base, i); if (!name_taken(a, name, -1)) break; }
        doc_set(&d.sheet, name);
    }
    /* the sheets so far get the names they are shown with, so the new one's number doesn't shift them */
    for (int k = 0; k < a->ntabs; k++) {
        doc *s = sheet_doc(a, k);
        if (!s->sheet[0]) { char n[32]; snprintf(n, sizeof n, "Sheet %d", k + 1); doc_set(&s->sheet, n); }
    }
    a->tabs = xrealloc(a->tabs, sizeof(tabstate) * (size_t)(a->ntabs + 1));
    int at = a->cur_tab + 1;
    memmove(a->tabs + at + 1, a->tabs + at, sizeof(tabstate) * (size_t)(a->ntabs - at));
    a->ntabs++;
    stash(a, &a->tabs[a->cur_tab]);
    a->cur_tab = at;
    a->d = d;
    a->ox = a->oy = 0;
    a->zoom = 1;
    app_select_none(a);
    app_reset_history(a);
    show_current(a, d.nn > 0);
    return at;
}

void cmd_new_sheet(app *a, intptr_t arg) {
    (void)arg;
    doc d;
    doc_init(&d);
    sheet_add(a, d);
    app_status(a, 0, "a new sheet, saved in the same file. Double-click its tab to rename it.");
}

void cmd_next_sheet(app *a, intptr_t dir) {
    if (a->ntabs > 1) sheet_switch(a, (int)((a->cur_tab + dir + a->ntabs) % a->ntabs));
}

/* moves the sheet on show along the strip */
void cmd_move_sheet(app *a, intptr_t dir) {
    int k = a->cur_tab, j = k + (int)dir;
    if (j < 0 || j >= a->ntabs) return;
    tabstate t = a->tabs[k];
    a->tabs[k] = a->tabs[j];
    a->tabs[j] = t;
    a->cur_tab = j;
    app_title(a);
}

/* Deleting the sheet on show. It can't be undone (undo works within a sheet), short of closing without
   saving, so a sheet with something on it is asked about first. */
static void delete_current(app *a) {
    int k = a->cur_tab;
    char name[256];
    sheet_name(a, k, name, sizeof name);
    leave_current(a);
    tabstate gone;
    stash(a, &gone);
    free_state(&gone);
    int next = (int)k < a->ntabs - 1 ? (int)k + 1 : (int)k - 1;
    int fit = unstash(a, &a->tabs[next]);
    memmove(a->tabs + k, a->tabs + k + 1, sizeof(tabstate) * (size_t)(a->ntabs - k - 1));
    a->ntabs--;
    a->cur_tab = next > k ? (int)k : next;
    a->tab_hover = -1;
    show_current(a, fit);
    app_status(a, 0, "deleted the sheet \"%s\"", name);
}

static void delete_chosen(app *a, int answer) { if (answer == 0) delete_current(a); }

void cmd_delete_sheet(app *a, intptr_t k) {
    if (k < 0) k = a->cur_tab;
    if (k >= a->ntabs) return;
    if (a->ntabs == 1) { app_status(a, 1, "a file keeps at least one sheet"); return; }
    if (k != a->cur_tab) sheet_switch(a, (int)k);
    if (!a->d.nn) { delete_current(a); return; }
    char name[256];
    sheet_name(a, (int)k, name, sizeof name);
    char *q = xprintf("Delete the sheet \"%s\" and its %d node%s?", name, a->d.nn, a->d.nn == 1 ? "" : "s");
    ask_choice(a, q, "Undo can't bring a deleted sheet back.", "Delete Sheet", NULL, "Cancel", delete_chosen);
    free(q);
}

static void renamed(app *a, const char *text) {
    if (!text) return;
    while (*text == ' ') text++;
    if (!*text) { app_status(a, 1, "a sheet needs a name"); return; }
    if (strchr(text, '\n')) { app_status(a, 1, "a sheet's name is one line"); return; }
    if (name_taken(a, text, a->cur_tab)) { app_status(a, 1, "there's already a sheet named \"%s\"", text); return; }
    doc_set(&a->d.sheet, text);
    app_changed(a);
}
void cmd_rename_sheet(app *a, intptr_t k) {
    if (k >= 0) sheet_switch(a, (int)k);
    char name[256];
    sheet_name(a, a->cur_tab, name, sizeof name);
    editor_prompt(a, "Sheet name", name, renamed);
}

/* ---- the tab strip ----------------------------------------------------------------------------- */

static hxu_unit text_width(app *a, const char *s, int n) { return hxu_text_measure(a->font[0], TAB_FS, s, n).width; }

/* every tab as wide as its name wants, all shrunk alike when they don't fit */
static void tab_widths(app *a, hxu_unit *w, hxu_unit avail) {
    hxu_unit total = 0;
    char lab[256];
    for (int k = 0; k < a->ntabs; k++) {
        sheet_name(a, k, lab, sizeof lab);
        w[k] = text_width(a, lab, -1) + 2 * TAB_PAD + TAB_X;
        if (w[k] > TAB_MAXW) w[k] = TAB_MAXW;
        total += w[k];
    }
    avail -= PLUS_W;
    if (total > avail && a->ntabs) {
        hxu_unit each = avail / a->ntabs;
        if (each < TAB_MINW) each = TAB_MINW;
        for (int k = 0; k < a->ntabs; k++) if (w[k] > each) w[k] = each;
    }
}

static hxu_unit *widths(app *a) {
    static hxu_unit *w;
    static int cap;
    if (cap < a->ntabs + 1) { cap = a->ntabs + 16; w = xrealloc(w, sizeof *w * (size_t)cap); }
    tab_widths(a, w, hxu_bounds(a->tabbar).w);
    return w;
}

static hxu_unit tab_x(int k, const hxu_unit *w) {
    hxu_unit x = 0;
    for (int j = 0; j < k; j++) x += w[j];
    return x;
}

static hxu_rect close_rect(hxu_unit x, hxu_unit w, hxu_unit h) {
    hxu_unit s = HXU_DP(16);
    return (hxu_rect){ x + w - TAB_PAD / 2 - s, (h - s) / 2, s, s };
}

static hxu_rect plus_rect(hxu_unit x, hxu_unit h) { return (hxu_rect){ x + HXU_DP(4), (h - HXU_DP(22)) / 2, HXU_DP(22), HXU_DP(22) }; }

/* a tab, the + button (ntabs), or -1; *close says the pointer is on a tab's close button */
static int tab_at(app *a, hxu_unit x, hxu_unit y, int *close) {
    hxu_unit *w = widths(a), h = hxu_bounds(a->tabbar).h, left = 0;
    *close = 0;
    if (y < 0 || y >= h) return -1;
    for (int k = 0; k < a->ntabs; k++) {
        if (x >= left && x < left + w[k]) {
            hxu_rect c = close_rect(left, w[k], h);
            *close = a->ntabs > 1 && x >= c.x - HXU_DP(2) && x < c.x + c.w + HXU_DP(2);
            return k;
        }
        left += w[k];
    }
    if (x >= left && x < left + PLUS_W) return a->ntabs;
    return -1;
}

static void tabbar_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_fill(c, b, 0, C_PANEL);
    hxu_fill(c, (hxu_rect){ 0, b.h - HXU_DP(1), b.w, HXU_DP(1) }, 0, C_LINE);
    hxu_unit *w = widths(a);
    hxu_unit asc = hxu_text_measure(a->font[0], TAB_FS, "Hg", 2).ascent;
    hxu_unit x = 0;
    char lab[256];
    for (int k = 0; k < a->ntabs; k++) {
        int on = k == a->cur_tab, hover = k == a->tab_hover;
        if (on) {
            hxu_fill(c, (hxu_rect){ x, 0, w[k], b.h }, 0, C_BG);
            hxu_fill(c, (hxu_rect){ x, 0, w[k], HXU_DP(2) }, 0, C_ACCENT);
        } else if (hover) hxu_fill(c, (hxu_rect){ x, 0, w[k], b.h - HXU_DP(1) }, 0, C_HOVER);
        hxu_fill(c, (hxu_rect){ x + w[k] - HXU_DP(1), HXU_DP(6), HXU_DP(1), b.h - HXU_DP(12) }, 0, C_LINE);
        /* the name, cut short with an ellipsis when the tab is narrow */
        sheet_name(a, k, lab, sizeof lab);
        hxu_unit room = w[k] - 2 * TAB_PAD - TAB_X;
        int len = (int)strlen(lab);
        const char *dots = "";
        if (text_width(a, lab, len) > room) {
            dots = "\xE2\x80\xA6";
            hxu_unit dw = text_width(a, dots, -1);
            while (len > 0 && text_width(a, lab, len) + dw > room) {
                len--;
                while (len > 0 && ((unsigned char)lab[len] & 0xC0) == 0x80) len--;   /* whole characters */
            }
        }
        hxu_unit base = (b.h + asc) / 2 - HXU_DP(1);
        uint32_t col = on ? C_TEXT : C_DIM;
        hxu_draw_text(c, a->font[0], TAB_FS, x + TAB_PAD, base, lab, len, col);
        if (*dots) hxu_draw_text(c, a->font[0], TAB_FS, x + TAB_PAD + text_width(a, lab, len), base, dots, -1, col);
        if ((on || hover) && a->ntabs > 1) {
            hxu_rect cr = close_rect(x, w[k], b.h);
            if (hover && a->tab_hover_close) hxu_fill(c, cr, HXU_DP(3), C_LINE);
            hxu_unit cx = cr.x + cr.w / 2, cy = cr.y + cr.h / 2, arm = HXU_DP(3.5f);
            uint32_t xc = on ? C_DIM : C_FAINT;
            hxu_line(c, cx - arm, cy - arm, cx + arm, cy + arm, HXU_DP(1.4f), HXU_CAP_ROUND, xc);
            hxu_line(c, cx - arm, cy + arm, cx + arm, cy - arm, HXU_DP(1.4f), HXU_CAP_ROUND, xc);
        }
        x += w[k];
    }
    /* + : a new sheet */
    hxu_rect pr = plus_rect(x, b.h);
    if (a->tab_hover == a->ntabs) hxu_fill(c, pr, HXU_DP(4), C_HOVER);
    hxu_unit cx = pr.x + pr.w / 2, cy = pr.y + pr.h / 2, arm = HXU_DP(5);
    hxu_line(c, cx - arm, cy, cx + arm, cy, HXU_DP(1.4f), HXU_CAP_ROUND, C_DIM);
    hxu_line(c, cx, cy - arm, cx, cy + arm, HXU_DP(1.4f), HXU_CAP_ROUND, C_DIM);
}

static void tab_menu(app *a, int k, hxu_unit gx, hxu_unit gy) {
    mitem m[6];
    int n = 0;
    m[n++] = (mitem){ "Rename Sheet...", NULL, -1, 1, 0, cmd_rename_sheet, k };
    m[n++] = (mitem){ "New Sheet", "Ctrl+T", -1, 1, 0, cmd_new_sheet, 0 };
    m[n++] = (mitem){ NULL, NULL, -1, 0, 1, NULL, 0 };
    m[n++] = (mitem){ "Delete Sheet", NULL, -1, a->ntabs > 1, 0, cmd_delete_sheet, k };
    menu_popup(a, gx, gy, m, n);
}

static int tabbar_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET) return 0;
    hxu_pointer *p = e->data;
    static int drag = -1;            /* a tab being dragged along the strip */
    static uint64_t last_click;
    static int last_tab = -2;
    int close;
    switch (e->type) {
    case HXU_EV_POINTER_MOVE: {
        int k = tab_at(a, p->x, p->y < 0 ? 0 : p->y, &close);
        if (drag >= 0 && drag == a->cur_tab && k >= 0 && k < a->ntabs && k != drag) {
            cmd_move_sheet(a, k > drag ? 1 : -1);
            drag = a->cur_tab;
        }
        if (k != a->tab_hover || close != a->tab_hover_close) {
            a->tab_hover = k;
            a->tab_hover_close = close;
            if (k == a->ntabs) app_status(a, 0, "a new sheet in this file (Ctrl+T). Ctrl+Tab goes to the next one.");
        }
        hxu_invalidate(s);
        return 1;
    }
    case HXU_EV_LEAVE: a->tab_hover = -1; hxu_invalidate(s); return 1;
    case HXU_EV_POINTER_DOWN: {
        if (a->ed_mode) editor_commit(a);
        int k = tab_at(a, p->x, p->y, &close);
        uint64_t now = hxu_time_us(a->ui);
        int twice = now - last_click < 400000 && k == last_tab;
        last_click = now;
        last_tab = k;
        if (p->button == HXU_BUTTON_RIGHT) { if (k >= 0 && k < a->ntabs) tab_menu(a, k, p->gx, p->gy); }
        else if (p->button != HXU_BUTTON_LEFT) {}
        else if (k == a->ntabs) cmd_new_sheet(a, 0);
        else if (k >= 0 && close) cmd_delete_sheet(a, k);
        else if (k >= 0 && twice) cmd_rename_sheet(a, k);
        else if (k >= 0) { sheet_switch(a, k); drag = k; }
        else if (twice) cmd_new_sheet(a, 0);       /* a double-click on the empty strip */
        hxu_invalidate(s);
        return 1;
    }
    case HXU_EV_POINTER_UP: drag = -1; return 1;
    case HXU_EV_WHEEL:
        if (p->wheel_y) cmd_next_sheet(a, p->wheel_y > 0 ? 1 : -1);
        return 1;
    }
    return 0;
}

void sheets_build(app *a) {
    a->tabs = xcalloc(1, sizeof(tabstate));
    a->ntabs = 1;
    a->cur_tab = 0;
    a->tab_hover = -1;
    a->tabbar = hxu_surface_new(hxu_root(a->ui), &(hxu_surface_desc){ .name = "sheets", .draw = tabbar_draw, .on = tabbar_on, .user = a });
}

void sheets_free(app *a) {
    for (int k = 0; k < a->ntabs; k++) if (k != a->cur_tab) free_state(&a->tabs[k]);
    free(a->tabs);
    a->tabs = NULL;
    a->ntabs = 0;
}

/* for tutorials: "new" (the + button), "close" (the shown sheet's close button),
   a sheet's number from 1 or its name (letters and digits only: "OrderFlow" for "Order flow") */
static int same_name(const char *label, const char *name) {
    for (;;) {
        while (*label && !isalnum((unsigned char)*label)) label++;
        while (*name && !isalnum((unsigned char)*name)) name++;
        if (!*label || !*name) return !*label && !*name;
        if (tolower((unsigned char)*label++) != tolower((unsigned char)*name++)) return 0;
    }
}

int sheets_spot(app *a, const char *name, hxu_rect *r) {
    hxu_unit *w = widths(a), h = hxu_bounds(a->tabbar).h;
    if (!strcmp(name, "new")) { *r = plus_rect(tab_x(a->ntabs, w), h); return 0; }
    if (!strcmp(name, "close")) { *r = close_rect(tab_x(a->cur_tab, w), w[a->cur_tab], h); return 0; }
    int k = -1;
    char lab[256];
    if (isdigit((unsigned char)*name)) k = atoi(name) - 1;
    else for (int j = 0; j < a->ntabs && k < 0; j++) { sheet_name(a, j, lab, sizeof lab); if (same_name(lab, name)) k = j; }
    if (k < 0 || k >= a->ntabs) return -1;
    *r = (hxu_rect){ tab_x(k, w), 0, w[k], h };
    return 0;
}
