/* chrome.c -- the menu bar and its drop-down menus, right-click menus, the
 * shape palette and the status bar. The menu code follows hxide's. */
#include "app.h"

#include <ctype.h>
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS HXU_DP(13)

hxu_unit text_w(app *a, int style, hxu_unit size, const char *s) {
    hxu_font *f = (style & TS_BOLD) && a->font[1] ? a->font[1] : a->font[0];
    return hxu_text_measure(f, size, s, -1).width;
}

static hxu_unit ascent(app *a, hxu_unit size) { return hxu_text_measure(a->font[0], size, "Hg", 2).ascent; }

/* ---- what commands can do now --------------------------------------------------------------- */

static int has_sel(app *a) { for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) return 1; return a->sel_edge >= 0; }
static int has_nodes_sel(app *a) { for (int i = 0; i < a->d.nn; i++) if (a->sel[i]) return 1; return 0; }

/* ---- the menus ----------------------------------------------------------------------------- */

static const char *const BAR[] = { "File", "Edit", "Insert", "Diagram", "Sheet", "View", "Help" };
#define NBAR 7
static const char BAR_KEYS[] = "feidsvh";

static const char *const KIND_TITLES[] = { "Freeform", "Class", "Object", "Sequence", "State machine", "Activity",
                                           "Use case", "Component", "Deployment", "System architecture", "Package" };

#define MAXI 64
static int add(mitem *m, int n, const char *label, const char *keys, void (*run)(app *, intptr_t), intptr_t arg, int live, int check) {
    if (n >= MAXI) return n;
    m[n] = (mitem){ label, keys, check, live, 0, run, arg };
    return n + 1;
}
static int sep(mitem *m, int n) { if (n < MAXI) m[n] = (mitem){ NULL, NULL, -1, 0, 1, NULL, 0 }; return n + 1; }

static int build_menu(app *a, int which, mitem *m) {
    int n = 0;
    int sel = has_sel(a), nsel = has_nodes_sel(a);
    switch (which) {
    case 0:
        n = add(m, n, "New", "Ctrl+N", cmd_new, 0, 1, -1);
        n = add(m, n, "Open...", "Ctrl+O", cmd_open, 0, 1, -1);
        n = add(m, n, "Reload from Disk", NULL, cmd_reload, 0, a->file != NULL, -1);
        n = sep(m, n);
        n = add(m, n, "Save", "Ctrl+S", cmd_save, 0, 1, -1);
        n = add(m, n, "Save As...", "Ctrl+Shift+S", cmd_save_as, 0, 1, -1);
        n = sep(m, n);
        n = add(m, n, "Export SVG...", "Ctrl+E", cmd_export, 0, a->d.nn > 0, -1);
        n = add(m, n, "Export PNG...", "Ctrl+Shift+E", cmd_export, 1, a->d.nn > 0, -1);
        n = sep(m, n);
        n = add(m, n, "Quit", "Ctrl+Q", cmd_quit, 0, 1, -1);
        break;
    case 1:
        n = add(m, n, "Undo", "Ctrl+Z", cmd_undo, 0, a->nundo > 1, -1);
        n = add(m, n, "Redo", "Ctrl+Y", cmd_redo, 0, a->nredo > 0, -1);
        n = sep(m, n);
        n = add(m, n, "Cut", "Ctrl+X", cmd_cut, 0, nsel, -1);
        n = add(m, n, "Copy as .hxuml Text", "Ctrl+C", cmd_copy, 0, nsel, -1);
        n = add(m, n, "Paste .hxuml Text", "Ctrl+V", cmd_paste, 0, 1, -1);
        n = add(m, n, "Duplicate", "Ctrl+D", cmd_duplicate, 0, nsel, -1);
        n = add(m, n, "Delete", "Delete", cmd_delete, 0, sel, -1);
        n = sep(m, n);
        n = add(m, n, "Select All", "Ctrl+A", cmd_select_all, 0, a->d.nn > 0, -1);
        n = add(m, n, "Edit Text", "F2", cmd_edit_text, 0, sel, -1);
        n = add(m, n, "Reset Size", NULL, cmd_reset_size, 0, nsel, -1);
        break;
    case 2: {
        const char *fam = NULL;
        for (int s = 0; s < SH_COUNT; s++) {
            if (fam && strcmp(fam, SHAPES[s].family)) n = sep(m, n);
            fam = SHAPES[s].family;
            n = add(m, n, SHAPES[s].title, NULL, cmd_insert, s, 1, -1);
        }
        break;
    }
    case 3:
        for (int k = 0; KINDS[k]; k++) n = add(m, n, KIND_TITLES[k], NULL, cmd_kind, k, 1, !strcmp(a->d.kind, KINDS[k]));
        n = sep(m, n);
        n = add(m, n, "Lay Out Downward", NULL, cmd_dir, DIR_DOWN, 1, a->d.dir == DIR_DOWN);
        n = add(m, n, "Lay Out Rightward", NULL, cmd_dir, DIR_RIGHT, 1, a->d.dir == DIR_RIGHT);
        n = add(m, n, "Auto Layout Everything", "Ctrl+L", cmd_relayout, 0, a->d.nn > 0, -1);
        n = sep(m, n);
        n = add(m, n, "Title...", NULL, cmd_title, 0, 1, -1);
        break;
    case 4:
        n = add(m, n, "New Sheet", "Ctrl+T", cmd_new_sheet, 0, 1, -1);
        n = add(m, n, "Rename Sheet...", NULL, cmd_rename_sheet, -1, 1, -1);
        n = add(m, n, "Delete Sheet", NULL, cmd_delete_sheet, -1, a->ntabs > 1, -1);
        n = sep(m, n);
        n = add(m, n, "Next Sheet", "Ctrl+Tab", cmd_next_sheet, 1, a->ntabs > 1, -1);
        n = add(m, n, "Previous Sheet", "Ctrl+Shift+Tab", cmd_next_sheet, -1, a->ntabs > 1, -1);
        n = add(m, n, "Move Sheet Left", "Ctrl+Shift+PgUp", cmd_move_sheet, -1, a->cur_tab > 0, -1);
        n = add(m, n, "Move Sheet Right", "Ctrl+Shift+PgDn", cmd_move_sheet, 1, a->cur_tab < a->ntabs - 1, -1);
        break;
    case 5:
        n = add(m, n, "Zoom In", "Ctrl+=", cmd_zoom, 1, 1, -1);
        n = add(m, n, "Zoom Out", "Ctrl+-", cmd_zoom, -1, 1, -1);
        n = add(m, n, "Actual Size", "Ctrl+0", cmd_zoom, 0, 1, -1);
        n = add(m, n, "Fit the Diagram", "Ctrl+9", cmd_zoom, 2, 1, -1);
        n = sep(m, n);
        n = add(m, n, "Snap to Grid", NULL, cmd_snap, 0, 1, a->snap);
        n = add(m, n, "Show Grid", NULL, cmd_grid, 0, 1, a->grid);
        break;
    case 6:
        for (int k = 0; k < a->ntut; k++) {
            static char lab[MAX_TUT][96];
            snprintf(lab[k], sizeof lab[k], "Tutorial: %s", a->tut_title[k]);
            n = add(m, n, lab[k], NULL, cmd_tutorial, k, 1, -1);
        }
        if (a->ntut) n = sep(m, n);
        n = add(m, n, "Copy Format Guide for AI (AGENTS.md)", NULL, cmd_guide, 0, 1, -1);
        n = add(m, n, "About hxuml", NULL, cmd_about, 0, 1, -1);
        break;
    }
    return n < MAXI ? n : MAXI;
}

static hxu_unit bar_x(app *a, int i) {
    hxu_unit x = HXU_DP(8);
    for (int j = 0; j < i; j++) x += text_w(a, 0, FS, BAR[j]) + HXU_DP(20);
    return x;
}

static int bar_at(app *a, hxu_unit x, hxu_unit y) {
    if (y < 0 || y >= MENUBAR_H) return -1;
    for (int i = 0; i < NBAR; i++) if (x >= bar_x(a, i) - HXU_DP(6) && x < bar_x(a, i + 1) - HXU_DP(6)) return i;
    return -1;
}

static int selectable(app *a, int i) { return i >= 0 && i < a->nmitems && !a->mitems[i].sep && a->mitems[i].live; }
static hxu_unit row_top(app *a, int i) {
    hxu_unit y = HXU_DP(4);
    for (int j = 0; j < i; j++) y += a->mitems[j].sep ? SEP_H : MI_H;
    return y;
}
static int menu_row_at(app *a, hxu_unit y) {
    for (int i = 0; i < a->nmitems; i++) {
        hxu_unit t = row_top(a, i), h = a->mitems[i].sep ? SEP_H : MI_H;
        if (y >= t && y < t + h) return i;
    }
    return -1;
}

void menu_close(app *a) {
    if (!a->menu_open) return;
    a->menu_open = 0;
    a->menu_bar = -1;
    hxu_set_flags(a->scrim, HXU_HIDDEN, 0);
    hxu_focus(a->menu_prev_focus ? a->menu_prev_focus : a->canvas);
    hxu_invalidate(a->menubar);
}

void menu_popup(app *a, hxu_unit x, hxu_unit y, const mitem *items, int n) {
    free(a->mitems);
    a->mitems = xmalloc(sizeof(mitem) * (size_t)(n ? n : 1));
    memcpy(a->mitems, items, sizeof(mitem) * (size_t)n);
    a->nmitems = n;
    a->menu_bar = -1;
    hxu_unit w = HXU_DP(180), kw = 0;
    for (int i = 0; i < n; i++) {
        if (items[i].sep) continue;
        hxu_unit lw = text_w(a, 0, FS, items[i].label);
        if (lw + HXU_DP(60) > w) w = lw + HXU_DP(60);
        if (items[i].keys) { hxu_unit k = text_w(a, 0, HXU_DP(12), items[i].keys); if (k > kw) kw = k; }
    }
    w += kw;
    hxu_unit h = row_top(a, n) + HXU_DP(4);
    hxu_rect root = hxu_bounds(hxu_root(a->ui));
    if (x + w > root.w) x = root.w - w;
    if (y + h > root.h) y = root.h - h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    hxu_set_anchor(a->menu_pop, HXU_PIN(0, 0), x, y, x + w, y + h);
    if (!a->menu_open) a->menu_prev_focus = hxu_focused(a->ui);
    a->menu_open = 1;
    a->menu_sel = -1;
    hxu_set_flags(a->scrim, 0, HXU_HIDDEN);
    hxu_raise(a->scrim);
    hxu_focus(a->menu_pop);
    hxu_invalidate(a->menu_pop);
    hxu_invalidate(a->menubar);
}

static void menu_bar_open(app *a, int i) {
    mitem m[MAXI];
    int n = build_menu(a, i, m);
    menu_popup(a, bar_x(a, i) - HXU_DP(6), MENUBAR_H, m, n);
    a->menu_bar = i;
    hxu_invalidate(a->menubar);
}

static void menu_run(app *a, int i) {
    if (!selectable(a, i)) return;
    mitem m = a->mitems[i];
    menu_close(a);
    if (m.run) m.run(a, m.arg);
    hxu_invalidate(a->canvas);
    hxu_invalidate(a->palette);
}

static void menu_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_shadow(c, (hxu_rect){ 0, HXU_DP(2), b.w, b.h }, HXU_DP(6), HXU_DP(10), 0x66000000u);
    hxu_fill(c, b, HXU_DP(6), 0xFF313337u);
    hxu_stroke(c, b, HXU_DP(6), HXU_DP(1), 0xFF45474Cu);
    hxu_unit asc = ascent(a, FS);
    for (int i = 0; i < a->nmitems; i++) {
        const mitem *m = &a->mitems[i];
        hxu_unit y = row_top(a, i);
        if (m->sep) { hxu_fill(c, (hxu_rect){ HXU_DP(8), y + SEP_H / 2, b.w - HXU_DP(16), HXU_DP(1) }, 0, C_LINE); continue; }
        if (i == a->menu_sel && m->live) hxu_fill(c, (hxu_rect){ HXU_DP(4), y, b.w - HXU_DP(8), MI_H }, HXU_DP(4), C_SEL);
        hxu_unit base = y + (MI_H + asc) / 2 - HXU_DP(1);
        hxu_color col = m->live ? C_TEXT : C_FAINT;
        if (m->check == 1) hxu_fill_ellipse(c, (hxu_rect){ HXU_DP(11), y + MI_H / 2 - HXU_DP(3), HXU_DP(6), HXU_DP(6) }, C_ACCENT);
        hxu_draw_text(c, a->font[0], FS, HXU_DP(26), base, m->label, -1, col);
        if (m->keys) {
            hxu_unit kw = text_w(a, 0, HXU_DP(12), m->keys);
            hxu_draw_text(c, a->font[0], HXU_DP(12), b.w - kw - HXU_DP(14), base, m->keys, -1, C_FAINT);
        }
    }
}

static void menu_step(app *a, int dir) {
    for (int k = 0, i = a->menu_sel; k < a->nmitems; k++) {
        i = (i + dir + a->nmitems) % a->nmitems;
        if (i < 0) i = dir > 0 ? 0 : a->nmitems - 1;
        if (selectable(a, i)) { a->menu_sel = i; break; }
    }
    hxu_invalidate(a->menu_pop);
}

static int menu_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET) return 0;
    switch (e->type) {
    case HXU_EV_POINTER_MOVE: {
        hxu_pointer *p = e->data;
        int i = menu_row_at(a, p->y);
        if (i != a->menu_sel) { a->menu_sel = i; hxu_invalidate(s); }
        return 1;
    }
    case HXU_EV_LEAVE: a->menu_sel = -1; hxu_invalidate(s); return 1;
    case HXU_EV_POINTER_DOWN: return 1;
    case HXU_EV_POINTER_UP: { hxu_pointer *p = e->data; menu_run(a, menu_row_at(a, p->y)); return 1; }
    case HXU_EV_KEY_DOWN: {
        hxu_key *k = e->data;
        switch (k->key) {
        case HXU_KEY_UP: menu_step(a, -1); return 1;
        case HXU_KEY_DOWN: menu_step(a, 1); return 1;
        case HXU_KEY_ENTER: case HXU_KEY_SPACE: menu_run(a, a->menu_sel); return 1;
        case HXU_KEY_ESCAPE: menu_close(a); return 1;
        case HXU_KEY_LEFT: case HXU_KEY_RIGHT:
            if (a->menu_bar >= 0) menu_bar_open(a, (a->menu_bar + (k->key == HXU_KEY_RIGHT ? 1 : NBAR - 1)) % NBAR);
            return 1;
        }
        return 1;
    }
    case HXU_EV_TEXT: return 1;
    }
    return 0;
}

static int scrim_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET) return 0;
    hxu_pointer *p = e->data;
    switch (e->type) {
    case HXU_EV_POINTER_MOVE: {
        int i = a->menu_bar >= 0 ? bar_at(a, p->gx, p->gy) : -1;
        if (i >= 0 && i != a->menu_bar) menu_bar_open(a, i);
        return 1;
    }
    case HXU_EV_POINTER_DOWN: {
        int i = a->menu_bar >= 0 ? bar_at(a, p->gx, p->gy) : -1;
        if (i >= 0 && i != a->menu_bar) menu_bar_open(a, i); else menu_close(a);
        return 1;
    }
    case HXU_EV_WHEEL: case HXU_EV_POINTER_UP: return 1;
    }
    return 0;
}

void context_menu(app *a, hxu_unit gx, hxu_unit gy, int ni, int ei) {
    mitem m[MAXI];
    int n = 0;
    static const struct { const char *name; uint32_t c; } FILLS[] = {
        { "Default Colour", 0 }, { "Red", 0xFFF28B82 }, { "Orange", 0xFFFBBC74 }, { "Yellow", 0xFFFFF2A8 },
        { "Green", 0xFFA8DFA0 }, { "Teal", 0xFF8FD3CF }, { "Blue", 0xFF9CC3F5 }, { "Purple", 0xFFC9A8F0 }, { "Gray", 0xFFC8CDD3 },
    };
    if (ei >= 0) {
        const edge *e = &a->d.edges[ei];
        n = add(m, n, "Edit Label...", "F2", cmd_edit_text, 0, 1, -1);
        n = sep(m, n);
        for (int k = 0; k < AR_COUNT; k++) n = add(m, n, ARROW_TITLE[k], ARROW_TOKEN[k], cmd_arrow, k, 1, e->arrow == k);
        n = sep(m, n);
        n = add(m, n, "Right-Angle Route", NULL, cmd_ortho, 0, 1, e->ortho);
        n = add(m, n, "Reverse Direction", NULL, cmd_reverse, 0, 1, -1);
        n = add(m, n, "Straighten (Remove Bends)", NULL, cmd_straighten, 0, e->nvia > 0, -1);
        n = add(m, n, "Delete", "Delete", cmd_delete, 0, 1, -1);
    } else if (ni >= 0) {
        const node *nd = &a->d.nodes[ni];
        n = add(m, n, "Edit Text...", "F2", cmd_edit_text, 0, 1, -1);
        n = add(m, n, "Duplicate", "Ctrl+D", cmd_duplicate, 0, 1, -1);
        n = add(m, n, "Copy as .hxuml Text", "Ctrl+C", cmd_copy, 0, 1, -1);
        n = add(m, n, "Reset Size", NULL, cmd_reset_size, 0, nd->has_size, -1);
        n = add(m, n, "Delete", "Delete", cmd_delete, 0, 1, -1);
        n = sep(m, n);
        for (size_t k = 0; k < sizeof FILLS / sizeof FILLS[0]; k++) n = add(m, n, FILLS[k].name, NULL, cmd_fill, (intptr_t)FILLS[k].c, 1, nd->fill == FILLS[k].c);
        n = sep(m, n);
        /* change into another shape of the same kind */
        for (int s = 0; s < SH_COUNT; s++)
            if (!strcmp(SHAPES[s].family, SHAPES[nd->shape].family) && s != nd->shape) {
                static char labels[SH_COUNT][48];
                snprintf(labels[s], sizeof labels[s], "Make It a %s", SHAPES[s].title);
                n = add(m, n, labels[s], NULL, cmd_shape, s, 1, -1);
            }
    } else {
        static char ins[64];
        snprintf(ins, sizeof ins, "Insert %s", SHAPES[a->cur_shape].title);
        n = add(m, n, ins, NULL, cmd_insert, a->cur_shape, 1, -1);
        n = add(m, n, "Paste .hxuml Text", "Ctrl+V", cmd_paste, 0, 1, -1);
        n = add(m, n, "Select All", "Ctrl+A", cmd_select_all, 0, a->d.nn > 0, -1);
        n = sep(m, n);
        n = add(m, n, "Auto Layout Everything", "Ctrl+L", cmd_relayout, 0, a->d.nn > 0, -1);
        n = add(m, n, "Fit the Diagram", "Ctrl+9", cmd_zoom, 2, 1, -1);
    }
    menu_popup(a, gx, gy, m, n);
}

/* ---- keys ------------------------------------------------------------------------------------- */

int chrome_key(app *a, const hxu_key *k) {
    uint16_t mods = k->mods & (HXU_MOD_CTRL | HXU_MOD_SHIFT | HXU_MOD_ALT);
    enum { C = HXU_MOD_CTRL, S = HXU_MOD_SHIFT };
    if (mods == HXU_MOD_ALT && k->key < 128) {
        const char *at = k->key ? strchr(BAR_KEYS, (int)k->key) : NULL;
        if (at) { menu_bar_open(a, (int)(at - BAR_KEYS)); return 1; }
    }
    static const struct { uint32_t key; uint16_t mods; void (*run)(app *, intptr_t); intptr_t arg; } KEYS[] = {
        { 'n', C, cmd_new, 0 }, { 't', C, cmd_new_sheet, 0 },
        { HXU_KEY_TAB, C, cmd_next_sheet, 1 }, { HXU_KEY_TAB, C | S, cmd_next_sheet, -1 },
        { HXU_KEY_PAGE_DOWN, C, cmd_next_sheet, 1 }, { HXU_KEY_PAGE_UP, C, cmd_next_sheet, -1 },
        { HXU_KEY_PAGE_DOWN, C | S, cmd_move_sheet, 1 }, { HXU_KEY_PAGE_UP, C | S, cmd_move_sheet, -1 },
        { 'o', C, cmd_open, 0 }, { 's', C, cmd_save, 0 }, { 's', C | S, cmd_save_as, 0 },
        { 'e', C, cmd_export, 0 }, { 'e', C | S, cmd_export, 1 }, { 'q', C, cmd_quit, 0 },
        { 'z', C, cmd_undo, 0 }, { 'y', C, cmd_redo, 0 }, { 'z', C | S, cmd_redo, 0 },
        { 'x', C, cmd_cut, 0 }, { 'c', C, cmd_copy, 0 }, { 'v', C, cmd_paste, 0 }, { 'd', C, cmd_duplicate, 0 },
        { 'a', C, cmd_select_all, 0 }, { 'l', C, cmd_relayout, 0 },
        { '=', C, cmd_zoom, 1 }, { '=', C | S, cmd_zoom, 1 }, { '+', C, cmd_zoom, 1 }, { '-', C, cmd_zoom, -1 },
        { '0', C, cmd_zoom, 0 }, { '9', C, cmd_zoom, 2 },
        { HXU_KEY_DELETE, 0, cmd_delete, 0 }, { HXU_KEY_BACKSPACE, 0, cmd_delete, 0 },
        { HXU_KEY_F1 + 1, 0, cmd_edit_text, 0 }, { HXU_KEY_ENTER, 0, cmd_edit_text, 0 },
    };
    uint32_t key = k->key;
    if (key >= 'A' && key <= 'Z') key += 32;
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++)
        if (KEYS[i].key == key && KEYS[i].mods == mods) {
            KEYS[i].run(a, KEYS[i].arg);
            hxu_invalidate(a->canvas);
            hxu_invalidate(a->palette);
            hxu_invalidate(a->tabbar);
            return 1;
        }
    return 0;
}

/* ---- the menu bar -------------------------------------------------------------------------------- */

static void menubar_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_fill(c, b, 0, C_PANEL);
    hxu_fill(c, (hxu_rect){ 0, b.h - HXU_DP(1), b.w, HXU_DP(1) }, 0, C_LINE);
    hxu_unit asc = ascent(a, FS);
    for (int i = 0; i < NBAR; i++) {
        hxu_unit x = bar_x(a, i), w = text_w(a, 0, FS, BAR[i]);
        if (i == a->menu_bar || (i == a->bar_hover && !a->menu_open))
            hxu_fill(c, (hxu_rect){ x - HXU_DP(6), HXU_DP(3), w + HXU_DP(12), b.h - HXU_DP(6) }, HXU_DP(4), i == a->menu_bar ? C_SEL : C_HOVER);
        hxu_draw_text(c, a->font[0], FS, x, (b.h + asc) / 2 - HXU_DP(1), BAR[i], -1, C_TEXT);
    }
    if (a->d.title[0]) {
        hxu_unit tw = text_w(a, 0, FS, a->d.title);
        hxu_draw_text(c, a->font[0], FS, b.w - tw - HXU_DP(12), (b.h + asc) / 2 - HXU_DP(1), a->d.title, -1, C_FAINT);
    }
}

static int menubar_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET) return 0;
    hxu_pointer *p = e->data;
    switch (e->type) {
    case HXU_EV_POINTER_MOVE: { int i = bar_at(a, p->x, p->y); if (i != a->bar_hover) { a->bar_hover = i; hxu_invalidate(s); } return 1; }
    case HXU_EV_LEAVE: a->bar_hover = -1; hxu_invalidate(s); return 1;
    case HXU_EV_POINTER_DOWN: {
        if (a->ed_mode) editor_commit(a);
        int i = bar_at(a, p->x, p->y);
        if (i >= 0) menu_bar_open(a, i);
        return 1;
    }
    }
    return 0;
}

/* ---- the palette ---------------------------------------------------------------------------------- */

enum { ROW_HEAD, ROW_SHAPE, ROW_ARROW };
typedef struct { int kind, value; const char *text; hxu_unit y, h; } prow;

static doc icons;           /* one node per shape, to draw the palette's pictures */

static int palette_rows(prow *rows) {
    int n = 0;
    hxu_unit y = HXU_DP(6);
    const char *fam = NULL;
    for (int s = 0; s < SH_COUNT; s++) {
        if (!fam || strcmp(fam, SHAPES[s].family)) {
            fam = SHAPES[s].family;
            rows[n++] = (prow){ ROW_HEAD, -1, fam, y, HXU_DP(26) };
            y += HXU_DP(26);
        }
        rows[n++] = (prow){ ROW_SHAPE, s, SHAPES[s].title, y, HXU_DP(30) };
        y += HXU_DP(30);
    }
    rows[n++] = (prow){ ROW_HEAD, -1, "Connectors", y + HXU_DP(6), HXU_DP(26) };
    y += HXU_DP(32);
    for (int k = 0; k < AR_COUNT; k++) { rows[n++] = (prow){ ROW_ARROW, k, ARROW_TITLE[k], y, HXU_DP(28) }; y += HXU_DP(28); }
    rows[n] = (prow){ -1, -1, NULL, y + HXU_DP(10), 0 };
    return n;
}

#define MAXROWS (SH_COUNT + AR_COUNT + 16)

static void build_icons(app *a) {
    doc_init(&icons);
    static const float SZ[SH_COUNT][2] = {
        [SH_CLASS] = { 60, 46 }, [SH_INTERFACE] = { 60, 46 }, [SH_ENUM] = { 60, 46 }, [SH_OBJECT] = { 60, 34 },
        [SH_PACKAGE] = { 60, 44 }, [SH_NOTE] = { 52, 40 }, [SH_ACTOR] = { 30, 52 }, [SH_USECASE] = { 64, 36 },
        [SH_BOUNDARY] = { 60, 44 }, [SH_LIFELINE] = { 56, 26 }, [SH_FRAME] = { 60, 44 }, [SH_STATE] = { 60, 36 },
        [SH_START] = { 22, 22 }, [SH_END] = { 24, 24 }, [SH_CHOICE] = { 34, 34 }, [SH_FORK] = { 60, 8 },
        [SH_ACTION] = { 64, 34 }, [SH_COMPONENT] = { 64, 42 }, [SH_NODE] = { 64, 46 }, [SH_DATABASE] = { 44, 52 },
        [SH_QUEUE] = { 64, 32 }, [SH_CLOUD] = { 66, 42 }, [SH_ARTIFACT] = { 56, 40 }, [SH_RECT] = { 60, 38 },
        [SH_ELLIPSE] = { 62, 38 }, [SH_TEXT] = { 40, 24 },
    };
    for (int s = 0; s < SH_COUNT; s++) {
        int k = doc_add_node(&icons, NULL, s);
        node *n = &icons.nodes[k];
        doc_set(&n->label, s == SH_TEXT ? "Aa" : s == SH_FRAME ? "sd" : "");
        n->w = SZ[s][0]; n->h = SZ[s][1];
        n->has_pos = n->has_size = 1;
    }
    (void)a;
}

static void palette_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_fill(c, b, 0, C_PANEL);
    hxu_fill(c, (hxu_rect){ b.w - HXU_DP(1), 0, HXU_DP(1), b.h }, 0, C_LINE);
    prow rows[MAXROWS];
    int n = palette_rows(rows);
    hxu_unit scroll = HXU_DP(a->pal_scroll);
    hxu_unit asc = ascent(a, HXU_DP(12.5f));
    for (int i = 0; i < n; i++) {
        prow *r = &rows[i];
        hxu_unit y = r->y - scroll;
        if (y + r->h < 0 || y > b.h) continue;
        if (r->kind == ROW_HEAD) {
            hxu_draw_text(c, a->font[1] ? a->font[1] : a->font[0], HXU_DP(11), HXU_DP(12), y + r->h - HXU_DP(7), r->text, -1, C_FAINT);
            continue;
        }
        int on = (r->kind == ROW_ARROW && r->value == a->cur_arrow) || (r->kind == ROW_SHAPE && a->pal_down == i);
        if (on || a->pal_hover == i)
            hxu_fill(c, (hxu_rect){ HXU_DP(6), y + HXU_DP(1), b.w - HXU_DP(12), r->h - HXU_DP(2) }, HXU_DP(5), on ? C_SEL : C_HOVER);
        hxu_unit base = y + (r->h + asc) / 2 - HXU_DP(1);
        if (r->kind == ROW_SHAPE) {
            const node *nd = &icons.nodes[r->value];
            float bw = 34, bh = 22;
            float z = fminf(bw / nd->w, bh / nd->h);
            if (z > 0.6f) z = 0.6f;
            if (r->value == SH_START || r->value == SH_END || r->value == SH_CHOICE) z = fminf(bh / nd->h, 0.75f);
            hxu_fill(c, (hxu_rect){ HXU_DP(10), y + HXU_DP(2), HXU_DP(42), r->h - HXU_DP(4) }, HXU_DP(4), C_CANVAS);
            float sx = 14 + (bw - nd->w * z) / 2, sy = HXU_TO_DP(y) + (HXU_TO_DP(r->h) - nd->h * z) / 2;
            pctx pc;
            painter p;
            painter_at(a, &p, &pc, c, nd->x, nd->y, z, sx, sy);
            pc.notext = r->value != SH_TEXT && r->value != SH_FRAME;
            dia_draw_node(&icons, r->value, &p);
            hxu_draw_text(c, a->font[0], HXU_DP(12.5f), HXU_DP(58), base, r->text, -1, C_TEXT);
        } else {
            pctx pc;
            painter p;
            painter_at(a, &p, &pc, c, 0, 0, 1, 0, 0);
            float yy = HXU_TO_DP(y + r->h / 2);
            dia_arrow_sample(&p, r->value, 14, yy, 48, 0xFFC9CDD3u);
            hxu_draw_text(c, a->font[0], HXU_DP(12.5f), HXU_DP(58), base, r->text, -1, C_TEXT);
        }
    }
}

static int palette_row_at(app *a, hxu_unit y) {
    prow rows[MAXROWS];
    int n = palette_rows(rows);
    y += HXU_DP(a->pal_scroll);
    for (int i = 0; i < n; i++) if (rows[i].kind != ROW_HEAD && y >= rows[i].y && y < rows[i].y + rows[i].h) return i;
    return -1;
}

static prow palette_row(int i) { prow rows[MAXROWS]; palette_rows(rows); return rows[i]; }

static int palette_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET) return 0;
    hxu_pointer *p = e->data;
    switch (e->type) {
    case HXU_EV_POINTER_MOVE: {
        if (a->pal_down >= 0) {
            int over = p->x >= hxu_bounds(s).w;
            if (over || a->drop_over) {
                a->drop_over = over;
                view_to_doc(a, p->gx - PALETTE_W, p->gy - CANVAS_TOP, &a->drop_x, &a->drop_y);
                hxu_set_cursor(a->ui, over ? HXU_CURSOR_MOVE : HXU_CURSOR_ARROW);
                hxu_invalidate(a->canvas);
            }
            return 1;
        }
        int i = palette_row_at(a, p->y);
        if (i != a->pal_hover) {
            a->pal_hover = i;
            hxu_invalidate(s);
            if (i >= 0) {
                prow r = palette_row(i);
                if (r.kind == ROW_SHAPE) app_status(a, 0, "%s (\"%s\" in .hxuml): drag onto the canvas, or click to add one", SHAPES[r.value].title, SHAPES[r.value].name);
                else app_status(a, 0, "%s (\"%s\" in .hxuml): the kind of line made by dragging a node's blue dot", ARROW_TITLE[r.value], ARROW_TOKEN[r.value]);
            }
        }
        return 1;
    }
    case HXU_EV_LEAVE: if (a->pal_down < 0) { a->pal_hover = -1; hxu_invalidate(s); } return 1;
    case HXU_EV_WHEEL: {
        prow rows[MAXROWS];
        int n = palette_rows(rows);
        float max = HXU_TO_DP(rows[n].y - hxu_bounds(s).h);
        a->pal_scroll += (float)p->wheel_y / 120.0f * 40;
        if (a->pal_scroll > max) a->pal_scroll = max;
        if (a->pal_scroll < 0) a->pal_scroll = 0;
        hxu_invalidate(s);
        return 1;
    }
    case HXU_EV_POINTER_DOWN: {
        if (a->ed_mode) editor_commit(a);
        int i = palette_row_at(a, p->y);
        if (i < 0) return 1;
        prow r = palette_row(i);
        if (r.kind == ROW_ARROW) { cmd_arrow(a, r.value); return 1; }
        a->pal_down = i;
        a->drop_over = 0;
        hxu_invalidate(s);
        return 1;
    }
    case HXU_EV_POINTER_UP: {
        if (a->pal_down < 0) return 1;
        prow r = palette_row(a->pal_down);
        int over = p->x >= hxu_bounds(s).w && p->gy > CANVAS_TOP;
        int same = palette_row_at(a, p->y) == a->pal_down && !over;
        a->pal_down = -1;
        a->drop_over = 0;
        hxu_set_cursor(a->ui, HXU_CURSOR_ARROW);
        if (over) {
            float x, y;
            view_to_doc(a, p->gx - PALETTE_W, p->gy - CANVAS_TOP, &x, &y);
            app_add_node(a, r.value, x, y, 1);
        } else if (same) cmd_insert(a, r.value);
        hxu_invalidate(s);
        hxu_invalidate(a->canvas);
        return 1;
    }
    }
    return 0;
}

/* ---- the status bar ------------------------------------------------------------------------------- */

static void status_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_fill(c, b, 0, C_PANEL);
    hxu_fill(c, (hxu_rect){ 0, 0, b.w, HXU_DP(1) }, 0, C_LINE);
    hxu_unit asc = ascent(a, HXU_DP(12));
    hxu_unit base = (b.h + asc) / 2;
    char right[128];
    snprintf(right, sizeof right, "%s%s   %d nodes, %d edges   %d%%", a->d.kind[0] ? a->d.kind : "freeform",
             a->d.dir == DIR_RIGHT ? ", rightward" : "", a->d.nn, a->d.ne, (int)lroundf(a->zoom * 100));
    hxu_unit rw = text_w(a, 0, HXU_DP(12), right);
    hxu_draw_text(c, a->font[0], HXU_DP(12), b.w - rw - HXU_DP(12), base, right, -1, C_DIM);
    hxu_draw_text(c, a->font[0], HXU_DP(12), HXU_DP(10), base, a->status_text, -1, a->status_err ? 0xFFFF8A80u : C_DIM);
}

/* ---- building ---------------------------------------------------------------------------------------- */

void chrome_build(app *a) {
    hxu_surface *root = hxu_root(a->ui);
    build_icons(a);
    a->menubar = hxu_surface_new(root, &(hxu_surface_desc){ .name = "menubar", .draw = menubar_draw, .on = menubar_on, .user = a });
    a->palette_box = hxu_surface_new(root, &(hxu_surface_desc){ .name = "side", .flags = HXU_CLIP, .user = a });
    a->palette = hxu_surface_new(a->palette_box, &(hxu_surface_desc){ .name = "palette", .anchor = HXU_STRETCH,
        .draw = palette_draw, .on = palette_on, .user = a });
    a->status = hxu_surface_new(root, &(hxu_surface_desc){ .name = "status", .draw = status_draw, .user = a });
    a->scrim = hxu_surface_new(root, &(hxu_surface_desc){ .name = "menus", .anchor = HXU_STRETCH, .flags = HXU_HIDDEN, .on = scrim_on, .user = a });
    a->menu_pop = hxu_surface_new(a->scrim, &(hxu_surface_desc){ .name = "menu", .anchor = HXU_PIN(0, 0),
        .flags = HXU_FOCUSABLE, .draw = menu_draw, .on = menu_on, .user = a });
}

/* ---- spots, for tutorials ------------------------------------------------------------------------ */

/* a menu label as a spot name: its letters and digits, lower case ("Export SVG..." is exportsvg),
   since a path in a script can't hold spaces */
static int same_label(const char *label, const char *name) {
    for (;;) {
        while (*label && !isalnum((unsigned char)*label)) label++;
        while (*name && !isalnum((unsigned char)*name)) name++;
        if (!*label || !*name) return !*label && !*name;
        if (tolower((unsigned char)*label++) != tolower((unsigned char)*name++)) return 0;
    }
}

/* palette: a shape's name (class, actor...) or a connector (->, -|>...), scrolled into view;
   menubar: a title (File); the open menu: an item's label (ExportSVG for "Export SVG...") */
int chrome_spot(app *a, hxu_surface *s, const char *name, hxu_rect *r) {
    hxu_rect b = hxu_bounds(s);
    if (s == a->palette) {
        prow rows[MAXROWS];
        int n = palette_rows(rows);
        for (int i = 0; i < n; i++) {
            const prow *w = &rows[i];
            if (!((w->kind == ROW_SHAPE && !strcmp(SHAPES[w->value].name, name)) ||
                  (w->kind == ROW_ARROW && !strcmp(ARROW_TOKEN[w->value], name)))) continue;
            float top = HXU_TO_DP(w->y), bottom = HXU_TO_DP(w->y + w->h), view = HXU_TO_DP(b.h);
            if (top - 8 < a->pal_scroll) a->pal_scroll = top - 8 > 0 ? top - 8 : 0;
            else if (bottom + 8 > a->pal_scroll + view) a->pal_scroll = bottom + 8 - view;
            hxu_invalidate(s);
            *r = (hxu_rect){ HXU_DP(6), w->y - HXU_DP(a->pal_scroll), b.w - HXU_DP(12), w->h };
            return 0;
        }
        return -1;
    }
    if (s == a->menubar) {
        for (int i = 0; i < NBAR; i++)
            if (same_label(BAR[i], name)) { *r = (hxu_rect){ bar_x(a, i) - HXU_DP(6), 0, bar_x(a, i + 1) - bar_x(a, i), MENUBAR_H }; return 0; }
        return -1;
    }
    if (s == a->menu_pop && a->menu_open) {
        for (int i = 0; i < a->nmitems; i++)
            if (!a->mitems[i].sep && a->mitems[i].label && same_label(a->mitems[i].label, name)) {
                *r = (hxu_rect){ 0, row_top(a, i), b.w, MI_H };
                return 0;
            }
    }
    return -1;
}
