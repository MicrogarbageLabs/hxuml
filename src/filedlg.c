/* filedlg.c -- boxes over the window that ask for something. hxuml draws them itself, so they look and
 * work the same everywhere (the system's own file dialog stalls the window on Windows, menu and all).
 *
 *   a file    a path to type, and the folder it's in listed below, narrowed to what starts with what's
 *             typed after the last slash. Up and Down pick, Tab completes, Enter opens a folder or does
 *             the job, Backspace past a slash goes up. A click picks, a double-click opens. The places
 *             along the bottom jump to Home, Documents, the Desktop, and on Windows each drive. Saving
 *             over a file that's there asks first.
 *   a choice  a question with up to three answers, the first the main one (Save, Don't Save, Cancel)
 *
 * One is open at a time over the dimmed window; Esc, or a click outside it, cancels.
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "app.h"
#include "util.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define SEP '\\'
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#define SEP '/'
#endif

#define DLG_W    HXU_DP(640)
#define PAD      HXU_DP(12)
#define TITLE_H  HXU_DP(34)
#define FIELD_H  HXU_DP(30)
#define MSG_H    HXU_DP(24)
#define ROW_H    HXU_DP(24)
#define BTNS_H   HXU_DP(46)
#define MAX_SHOW 12
#define FS       HXU_DP(13)
#define C_BOX    0xFF2F3135u
#define C_ERR    0xFFF0717Bu
#define C_OK     0xFF8FD18Fu

enum { DLG_NONE, DLG_FILE, DLG_CHOICE };

typedef struct { char *name; int dir, hidden; } entry;
typedef struct { hxu_rect r; const char *label; char *to; int kind; } spot;   /* kind: 0 button, 1 place */

static struct {
    int     kind, save;
    char    title[300], msg[600], ext[16];
    int     msg_bad;
    void  (*done)(app *a, const char *path);
    void  (*chose)(app *a, int k);
    const char *labels[3];
    int     nlabels;
    hxu_surface *prev_focus;
    /* the field */
    char   *t;
    int     caret, anchor;              /* the selection runs from anchor to caret; -1 none */
    hxu_unit fx;                        /* the field scrolled sideways by this much */
    /* the list: the folder's entries, those that match, the one picked */
    char   *dir;                        /* ends in a separator */
    entry  *ents;
    int     nents, *shown, nshown, sel, top, hover;
    uint64_t last_click;
    int     last_row;
    char   *replace;                    /* saving: the file that's there, asked about once */
    int     btn_hover;                  /* 1 + its index in spots() */
    spot    sp[40];
    int     nsp;
} D = { .hover = -1, .anchor = -1 };

static char *last_dir;                  /* where the last file was chosen */

/* ---- paths ---------------------------------------------------------------------------------- */

static int is_sep(char c) { return c == '/' || c == '\\'; }

static const char *last_sep(const char *s) {
    const char *r = NULL;
    for (; *s; s++) if (is_sep(*s)) r = s;
    return r;
}

static int absolute(const char *p) {
#ifdef _WIN32
    return (isalpha((unsigned char)p[0]) && p[1] == ':') || is_sep(p[0]);
#else
    return p[0] == '/';
#endif
}

#ifdef _WIN32
static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = xmalloc(sizeof(wchar_t) * (size_t)(n > 0 ? n : 1));
    if (n <= 0) w[0] = 0; else MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
static char *narrow(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = xmalloc((size_t)(n > 0 ? n : 1));
    if (n <= 0) s[0] = 0; else WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}
#endif

/* 1 a folder, 2 a file, 0 nothing there */
static int what_is(const char *path) {
#ifdef _WIN32
    wchar_t *w = wide(path);
    DWORD at = GetFileAttributesW(w);
    free(w);
    if (at == INVALID_FILE_ATTRIBUTES) return 0;
    return at & FILE_ATTRIBUTE_DIRECTORY ? 1 : 2;
#else
    struct stat st;
    if (stat(path, &st)) return 0;
    return S_ISDIR(st.st_mode) ? 1 : 2;
#endif
}

static char *home_dir(void) {
#ifdef _WIN32
    const char *h = getenv("USERPROFILE");
#else
    const char *h = getenv("HOME");
#endif
    return xprintf("%s%c", h && *h ? h : "", SEP);
}

static char *cwd_dir(void) {
#ifdef _WIN32
    wchar_t w[4096];
    if (!_wgetcwd(w, 4096)) return NULL;
    char *s = narrow(w), *r = xprintf("%s%s", s, is_sep(s[strlen(s) - 1]) ? "" : "\\");
    free(s);
    return r;
#else
    char b[4096];
    if (!getcwd(b, sizeof b)) return NULL;
    return xprintf("%s%s", b, strcmp(b, "/") ? "/" : "");
#endif
}

/* a folder that's there, written in full without . or .. and ending in a separator; NULL if it isn't there */
static char *tidy(const char *dir) {
#ifdef _WIN32
    wchar_t *w = wide(dir), out[4096];
    DWORD n = GetFullPathNameW(w, 4096, out, NULL);
    free(w);
    if (!n || n >= 4096) return NULL;
    char *s = narrow(out);
    if (what_is(s) != 1) { free(s); return NULL; }
    char *r = xprintf("%s%s", s, is_sep(s[strlen(s) - 1]) ? "" : "\\");
    free(s);
    return r;
#else
    char *real = realpath(dir, NULL);
    if (!real) return NULL;
    char *r = xprintf("%s%s", real, strcmp(real, "/") ? "/" : "");
    free(real);
    return r;
#endif
}

/* ~ is home */
static char *expand(const char *t) {
    if (t[0] == '~' && (!t[1] || is_sep(t[1]))) {
        char *h = home_dir();
        char *r = xprintf("%.*s%s", (int)strlen(h) - 1, h, t + 1);
        free(h);
        return r;
    }
    return xstrdup(t);
}

static char *parent_of(const char *dir) {               /* "/a/b/" -> "/a/" */
    size_t n = strlen(dir);
    while (n > 1 && is_sep(dir[n - 1])) n--;
    while (n > 0 && !is_sep(dir[n - 1])) n--;
    return n ? xstrndup(dir, n) : xstrdup(dir);
}

static int ends_with_ci(const char *s, const char *e) {
    size_t n = strlen(s), k = strlen(e);
    return n >= k && !strncasecmp_portable(s + n - k, e, k);
}

/* ---- the folder ------------------------------------------------------------------------------ */

static int by_name(const void *x, const void *y) {
    const entry *p = x, *q = y;
    if (!strcmp(p->name, "..")) return -1;
    if (!strcmp(q->name, "..")) return 1;
    if (p->dir != q->dir) return q->dir - p->dir;      /* folders first */
    int c = strncasecmp_portable(p->name, q->name, (size_t)-1);
    return c ? c : strcmp(p->name, q->name);
}

static void add_entry(int *cap, const char *name, int dir, int hidden) {
    if (D.nents == *cap) { *cap *= 2; D.ents = xrealloc(D.ents, sizeof *D.ents * (size_t)*cap); }
    D.ents[D.nents++] = (entry){ xstrdup(name), dir, hidden };
}

static void free_ents(void) {
    for (int i = 0; i < D.nents; i++) free(D.ents[i].name);
    free(D.ents); D.ents = NULL; D.nents = 0;
    free(D.shown); D.shown = NULL; D.nshown = 0;
}

static void read_dir(const char *dir) {
    free_ents();
    free(D.dir);
    D.dir = xstrdup(dir);
    int cap = 64;
    D.ents = xmalloc(sizeof *D.ents * (size_t)cap);
    char *up = parent_of(dir);
    if (strcmp(up, dir)) add_entry(&cap, "..", 1, 0);
    free(up);
#ifdef _WIN32
    char *pat = xprintf("%s*", dir);
    wchar_t *w = wide(pat);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(w, &fd);
    free(w); free(pat);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            char *name = narrow(fd.cFileName);
            add_entry(&cap, name, !!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY),
                      name[0] == '.' || (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)));
            free(name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char *full = xprintf("%s%s", dir, e->d_name);
            add_entry(&cap, e->d_name, what_is(full) == 1, e->d_name[0] == '.');   /* a link to a folder is a folder */
            free(full);
        }
        closedir(d);
    }
#endif
    qsort(D.ents, (size_t)D.nents, sizeof *D.ents, by_name);
    D.shown = xmalloc(sizeof *D.shown * (size_t)(D.nents + 1));
}

/* the field's folder (up to the last separator, or the one listed) and what's typed after it */
static void split_field(char **dir, char **rest) {
    char *x = expand(D.t);
    const char *s = last_sep(x);
    if (!s) { *dir = xstrdup(D.dir ? D.dir : ""); *rest = x; return; }
    if (absolute(x)) *dir = xstrndup(x, (size_t)(s - x + 1));
    else *dir = xprintf("%s%.*s", D.dir ? D.dir : "", (int)(s - x + 1), x);
    *rest = xstrdup(s + 1);
    free(x);
}

/* the whole path the field names */
static char *field_path(void) {
    char *x = expand(D.t);
    if (!*x || absolute(x)) return x;
    char *r = xprintf("%s%s", D.dir ? D.dir : "", x);
    free(x);
    return r;
}

static hxu_unit list_top(void) { return TITLE_H + FIELD_H + (D.msg[0] ? MSG_H : HXU_DP(8)); }
static int shown_rows(void) { return D.nshown < MAX_SHOW ? D.nshown : MAX_SHOW; }

static void place(app *a);

static void say(app *a, int bad, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void say(app *a, int bad, const char *fmt, ...) {
    va_list v;
    va_start(v, fmt);
    vsnprintf(D.msg, sizeof D.msg, fmt, v);
    va_end(v);
    D.msg_bad = bad;
    place(a);
}

static void filter(app *a) {
    char *dir, *rest;
    split_field(&dir, &rest);
    if (!D.dir || strcmp(dir, D.dir)) read_dir(dir);
    D.nshown = 0;
    size_t rn = strlen(rest);
    for (int i = 0; i < D.nents; i++) {
        const entry *e = &D.ents[i];
        if (!strcmp(e->name, "..")) { if (!rn) D.shown[D.nshown++] = i; continue; }
        if (e->hidden && rest[0] != '.') continue;        /* hidden ones when you type a dot */
        if (!e->dir && !ends_with_ci(e->name, D.ext)) continue;
        if (!strncasecmp_portable(e->name, rest, rn)) D.shown[D.nshown++] = i;
    }
    D.top = 0;
    /* opening: the first match is picked as you type; saving: only what you pick */
    D.sel = !D.save && rn && D.nshown ? 0 : -1;
    free(D.replace); D.replace = NULL;
    if (*dir && what_is(dir) != 1) say(a, 1, "There's no folder %s", dir);
    else { D.msg[0] = 0; place(a); }
    free(dir);
    free(rest);
}

/* ---- the field ------------------------------------------------------------------------------- */

static int next_char(const char *s, int i) { if (!s[i]) return i; i++; while ((s[i] & 0xC0) == 0x80) i++; return i; }
static int prev_char(const char *s, int i) { if (i <= 0) return 0; i--; while (i > 0 && (s[i] & 0xC0) == 0x80) i--; return i; }

static int sel_range(int *s0, int *s1) {
    if (D.anchor < 0 || D.anchor == D.caret) return 0;
    *s0 = D.anchor < D.caret ? D.anchor : D.caret;
    *s1 = D.anchor < D.caret ? D.caret : D.anchor;
    return 1;
}

static void replace_text(int s0, int s1, const char *ins, size_t n) {
    size_t len = strlen(D.t);
    char *t = xmalloc(len - (size_t)(s1 - s0) + n + 1);
    memcpy(t, D.t, (size_t)s0);
    memcpy(t + s0, ins, n);
    memcpy(t + s0 + n, D.t + s1, len - (size_t)s1 + 1);
    free(D.t);
    D.t = t;
    D.caret = s0 + (int)n;
    D.anchor = -1;
}

static void insert(const char *s, size_t n) {
    int s0, s1;
    if (!sel_range(&s0, &s1)) s0 = s1 = D.caret;
    replace_text(s0, s1, s, n);
}

/* the field holds text; sel_from: select from there to the end (-1 none) */
static void set_text(app *a, const char *text, int sel_from) {
    free(D.t);
    D.t = xstrdup(text ? text : "");
    D.caret = (int)strlen(D.t);
    D.anchor = sel_from;
    D.fx = 0;
    if (D.kind == DLG_FILE) filter(a);
    place(a);
}

static hxu_unit field_x(app *a, int i) { return hxu_text_measure(a->font[0], FS, D.t, i).width; }

static int field_index(app *a, hxu_unit x) {
    x += D.fx - HXU_DP(8);
    int best = 0;
    for (int i = 0;; i = next_char(D.t, i)) {
        if (field_x(a, i) <= x + HXU_DP(3)) best = i;
        if (!D.t[i]) break;
    }
    return best;
}

/* ---- the box --------------------------------------------------------------------------------- */

static hxu_unit box_w(app *a) {
    hxu_rect r = hxu_bounds(hxu_root(a->ui));
    return r.w - HXU_DP(32) < DLG_W ? r.w - HXU_DP(32) : DLG_W;
}

static hxu_unit box_h(void) {
    if (D.kind == DLG_CHOICE) return TITLE_H + (D.msg[0] ? MSG_H : 0) + BTNS_H;
    return list_top() + (shown_rows() ? shown_rows() : 1) * ROW_H + HXU_DP(6) + BTNS_H;
}

static void place(app *a) {
    hxu_unit w = box_w(a), top = MENUBAR_H + HXU_DP(28);
    hxu_set_anchor(a->dlg_box, (hxu_anchor){ 32768, 0, 32768, 0 }, -w / 2, top, w - w / 2, top + box_h());
    if (D.kind == DLG_FILE) hxu_set_anchor(a->dlg_clip, (hxu_anchor){ 0, 0, 65536, 0 }, PAD, TITLE_H, -PAD, TITLE_H + FIELD_H);
    else hxu_set_anchor(a->dlg_clip, HXU_PIN(0, 0), 0, 0, 0, 0);
    hxu_invalidate(a->dlg_field);
    /* the caret in view */
    hxu_unit room = w - 2 * PAD - HXU_DP(16), cx = D.t ? field_x(a, D.caret) : 0;
    if (cx - D.fx > room) D.fx = cx - room;
    if (cx < D.fx) D.fx = cx;
    hxu_invalidate(a->dlg_box);
}

static const char *main_label(void) {
    if (D.kind == DLG_CHOICE) return D.labels[0];
    if (D.replace) return "Replace";
    return D.save ? "Save" : "Open";
}

static void free_spots(void) {
    for (int i = 0; i < D.nsp; i++) { free(D.sp[i].to); if (D.sp[i].kind == 1) free((char *)D.sp[i].label); }
    D.nsp = 0;
}

static void add_place(hxu_unit *x, hxu_unit right, hxu_unit y, hxu_unit h, app *a, char *label, char *to) {
    hxu_unit w = text_w(a, 0, HXU_DP(12), label) + HXU_DP(18);
    if (*x + w > right || D.nsp >= 40) { free(label); free(to); return; }
    D.sp[D.nsp++] = (spot){ { *x, y, w, h }, label, to, 1 };
    *x += w + HXU_DP(6);
}

/* the buttons, right to left from the main one, then (choosing a file) the places, left to right */
static int spots(app *a, hxu_rect b) {
    free_spots();
    hxu_unit y = b.h - BTNS_H + HXU_DP(8), h = BTNS_H - HXU_DP(16), x = b.w - PAD;
    const char *labels[3] = { main_label(), "Cancel", NULL };
    int nl = 2;
    if (D.kind == DLG_CHOICE) { nl = D.nlabels; for (int i = 1; i < nl; i++) labels[i] = D.labels[i]; }
    for (int i = 0; i < nl; i++) {
        hxu_unit w = text_w(a, 0, FS, labels[i]) + HXU_DP(28);
        x -= w;
        D.sp[D.nsp++] = (spot){ { x, y, w, h }, labels[i], NULL, 0 };
        x -= HXU_DP(8);
    }
    if (D.kind != DLG_FILE) return D.nsp;
    hxu_unit right = x, px = PAD;
    char *home = home_dir();
    add_place(&px, right, y, h, a, xstrdup("Home"), xstrdup(home));
    const char *sub[] = { "Documents", "Desktop" };
    for (int i = 0; i < 2; i++) {
        char *p = xprintf("%s%s%c", home, sub[i], SEP);
        if (what_is(p) == 1) add_place(&px, right, y, h, a, xstrdup(sub[i]), p); else free(p);
    }
#ifdef _WIN32
    DWORD drives = GetLogicalDrives();
    for (int d = 0; d < 26; d++)
        if (drives & (1u << d)) add_place(&px, right, y, h, a, xprintf("%c:", 'A' + d), xprintf("%c:\\", 'A' + d));
#else
    add_place(&px, right, y, h, a, xstrdup("/"), xstrdup("/"));
#endif
    free(home);
    return D.nsp;
}

static void box_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect b = hxu_bounds(s);
    hxu_unit asc = hxu_text_measure(a->font[0], FS, "Hg", 2).ascent;
    hxu_fill(c, b, HXU_DP(8), C_BOX);
    hxu_stroke(c, b, HXU_DP(8), HXU_DP(1), 0xFF4A4D52u);
    hxu_draw_text(c, D.kind == DLG_CHOICE && a->font[1] ? a->font[1] : a->font[0], FS, PAD, HXU_DP(24), D.title, -1, C_TEXT);
    if (D.msg[0]) {
        hxu_unit y = D.kind == DLG_CHOICE ? TITLE_H + HXU_DP(9) : TITLE_H + FIELD_H + HXU_DP(17);
        hxu_draw_text(c, a->font[0], HXU_DP(12), PAD + HXU_DP(2), y, D.msg, -1, D.kind == DLG_CHOICE ? C_DIM : D.msg_bad ? C_ERR : C_OK);
    }
    if (D.kind == DLG_FILE) {
        hxu_unit y0 = list_top();
        int rows = shown_rows();
        if (!rows) hxu_draw_text(c, a->font[0], FS, PAD + HXU_DP(8), y0 + (ROW_H + asc) / 2, "nothing here matches", -1, C_FAINT);
        for (int r = 0; r < rows && D.top + r < D.nshown; r++) {
            int i = D.top + r;
            const entry *e = &D.ents[D.shown[i]];
            hxu_unit y = y0 + r * ROW_H;
            if (i == D.sel) hxu_fill(c, (hxu_rect){ HXU_DP(6), y, b.w - HXU_DP(12), ROW_H }, HXU_DP(4), C_SEL);
            else if (i == D.hover) hxu_fill(c, (hxu_rect){ HXU_DP(6), y, b.w - HXU_DP(12), ROW_H }, HXU_DP(4), C_HOVER);
            /* a folder: a tab and a body; a file: a page */
            hxu_unit ix = PAD + HXU_DP(4), iy = y + HXU_DP(6);
            if (e->dir) {
                hxu_fill(c, (hxu_rect){ ix, iy, HXU_DP(7), HXU_DP(4) }, HXU_DP(1), 0xFFDDB45Au);
                hxu_fill(c, (hxu_rect){ ix, iy + HXU_DP(2), HXU_DP(15), HXU_DP(10) }, HXU_DP(2), 0xFFDDB45Au);
            } else hxu_stroke(c, (hxu_rect){ ix + HXU_DP(2), iy, HXU_DP(11), HXU_DP(13) }, HXU_DP(1.5f), HXU_DP(1.3f), C_DIM);
            hxu_draw_text(c, a->font[0], FS, PAD + HXU_DP(28), y + (ROW_H + asc) / 2 - HXU_DP(1), e->name, -1, e->hidden ? C_DIM : C_TEXT);
        }
        if (D.nshown > MAX_SHOW) {                         /* where the rows shown are in the list */
            hxu_unit lh = MAX_SHOW * ROW_H, th = lh * MAX_SHOW / D.nshown, ty = lh * D.top / D.nshown;
            hxu_fill(c, (hxu_rect){ b.w - HXU_DP(9), y0 + ty, HXU_DP(4), th }, HXU_DP(2), 0xFF55595Fu);
        }
    }
    int n = spots(a, b);
    for (int i = 0; i < n; i++) {
        const spot *p = &D.sp[i];
        int main = p->kind == 0 && i == 0, hov = D.btn_hover == i + 1;
        int red = main && (D.replace || (D.kind == DLG_CHOICE && D.labels[0] && strstr(D.labels[0], "Delete")));
        hxu_color fill = main ? (red ? (hov ? 0xFFD0434Fu : 0xFFB33A45u) : (hov ? 0xFF5A9BFFu : C_ACCENT)) : hov ? 0xFF484C52u : 0xFF3A3D42u;
        hxu_fill(c, p->r, HXU_DP(5), fill);
        hxu_unit fs = p->kind ? HXU_DP(12) : FS;
        hxu_unit w = text_w(a, 0, fs, p->label), pa = hxu_text_measure(a->font[0], fs, "Hg", 2).ascent;
        hxu_draw_text(c, a->font[0], fs, p->r.x + (p->r.w - w) / 2, p->r.y + (p->r.h + pa) / 2 - HXU_DP(1), p->label, -1, main ? 0xFFFFFFFFu : C_TEXT);
    }
}

/* ---- doing it ---------------------------------------------------------------------------------- */

static void dlg_close(app *a) {
    if (D.kind == DLG_NONE) return;
    D.kind = DLG_NONE;
    hxu_set_flags(a->dlg_scrim, HXU_HIDDEN, 0);
    free_ents();
    free(D.dir); D.dir = NULL;
    free(D.replace); D.replace = NULL;
    free_spots();
    hxu_focus(D.prev_focus ? D.prev_focus : a->canvas);
}

static void finish(app *a, const char *path) {
    char *p = xstrdup(path);
    void (*done)(app *, const char *) = D.done;
    const char *s = last_sep(p);
    if (s) { free(last_dir); last_dir = xstrndup(p, (size_t)(s - p + 1)); }
    dlg_close(a);
    if (done) done(a, p);
    free(p);
}

static void cancel(app *a) {
    if (D.kind == DLG_CHOICE) {
        void (*chose)(app *, int) = D.chose;
        int k = D.nlabels - 1;                             /* the last answer is the one that does nothing */
        dlg_close(a);
        if (chose) chose(a, k);
        return;
    }
    dlg_close(a);
}

/* saving to path: over a file that's there only when asked twice */
static void save_to_path(app *a, char *path) {
    if (!*path_ext(path) && D.ext[0]) { char *p = xprintf("%s%s", path, D.ext); free(path); path = p; }
    int w = what_is(path);
    char *dir = parent_of(path);
    if (w == 1) { char *d = xprintf("%s%c", path, SEP); set_text(a, d, -1); free(d); }
    else if (is_sep(path[strlen(path) - 1])) say(a, 1, "Type the file's name after the folder");
    else if (what_is(dir) != 1) say(a, 1, "There's no folder %s", dir);
    else if (w == 2 && (!D.replace || strcmp(D.replace, path))) {
        free(D.replace);
        D.replace = xstrdup(path);
        say(a, 1, "%s is already there. Replace it?", path_base(path));
    } else finish(a, path);
    free(dir);
    free(path);
}

static void choose(app *a, int row) {                   /* Enter or a double-click on a row */
    if (row < 0 || row >= D.nshown) return;
    const entry *e = &D.ents[D.shown[row]];
    if (!strcmp(e->name, "..")) { char *up = parent_of(D.dir); set_text(a, up, -1); free(up); return; }
    char *full = xprintf("%s%s", D.dir, e->name);
    if (e->dir) { char *d = xprintf("%s%c", full, SEP); set_text(a, d, -1); free(d); }
    else if (!D.save) finish(a, full);
    else { save_to_path(a, full); full = NULL; }
    free(full);
}

static void enter(app *a) {
    if (D.kind == DLG_CHOICE) {
        void (*chose)(app *, int) = D.chose;
        dlg_close(a);
        if (chose) chose(a, 0);
        return;
    }
    if (D.sel >= 0) { choose(a, D.sel); return; }
    char *path = field_path();
    if (!*path) { free(path); return; }
    if (D.save) { save_to_path(a, path); return; }
    int w = what_is(path);
    if (w == 1) { if (!is_sep(path[strlen(path) - 1])) { char *d = xprintf("%s%c", path, SEP); set_text(a, d, -1); free(d); } }
    else if (w == 2) finish(a, path);
    else say(a, 1, "There's no file %s", path);
    free(path);
}

static void complete(app *a) {                          /* Tab: what's picked, or the one that matches */
    int row = D.sel >= 0 ? D.sel : D.nshown == 1 ? 0 : -1;
    if (row < 0) return;
    const entry *e = &D.ents[D.shown[row]];
    if (!strcmp(e->name, "..")) return;
    char *full = e->dir ? xprintf("%s%s%c", D.dir, e->name, SEP) : xprintf("%s%s", D.dir, e->name);
    set_text(a, full, -1);
    free(full);
}

static void keep_sel_visible(void) {
    if (D.sel < 0) return;
    if (D.sel < D.top) D.top = D.sel;
    if (D.sel >= D.top + MAX_SHOW) D.top = D.sel - MAX_SHOW + 1;
}

static void edited(app *a) { if (D.kind == DLG_FILE) filter(a); else place(a); }

static int key(app *a, const hxu_key *k) {
    int ctrl = k->mods & HXU_MOD_CTRL, shift = k->mods & HXU_MOD_SHIFT;
    if (k->key == HXU_KEY_ESCAPE) { cancel(a); return 1; }
    if (k->key == HXU_KEY_ENTER) { enter(a); return 1; }
    if (D.kind == DLG_CHOICE) return 1;
    int len = (int)strlen(D.t), s0, s1, old = D.caret, moving = 0;
    switch (k->key) {
    case HXU_KEY_UP: case HXU_KEY_DOWN: {
        int n = D.nshown;
        if (!n) return 1;
        if (D.sel < 0) D.sel = k->key == HXU_KEY_DOWN ? 0 : n - 1;
        else D.sel = (D.sel + (k->key == HXU_KEY_DOWN ? 1 : n - 1)) % n;
        free(D.replace); D.replace = NULL;
        keep_sel_visible();
        D.msg[0] = 0;
        place(a);
        return 1;
    }
    case HXU_KEY_TAB: complete(a); return 1;
    case HXU_KEY_BACKSPACE:
        if (sel_range(&s0, &s1)) replace_text(s0, s1, "", 0);
        else if (ctrl) { int i = D.caret; while (i > 0 && is_sep(D.t[i - 1])) i--; while (i > 0 && !is_sep(D.t[i - 1])) i--; replace_text(i, D.caret, "", 0); }
        else if (D.caret > 0) replace_text(prev_char(D.t, D.caret), D.caret, "", 0);
        edited(a);
        return 1;
    case HXU_KEY_DELETE:
        if (sel_range(&s0, &s1)) replace_text(s0, s1, "", 0);
        else if (D.caret < len) replace_text(D.caret, next_char(D.t, D.caret), "", 0);
        edited(a);
        return 1;
    case HXU_KEY_LEFT: moving = 1; D.caret = prev_char(D.t, D.caret); break;
    case HXU_KEY_RIGHT: moving = 1; D.caret = next_char(D.t, D.caret); break;
    case HXU_KEY_HOME: moving = 1; D.caret = 0; break;
    case HXU_KEY_END: moving = 1; D.caret = len; break;
    default:
        if (!ctrl) return 1;                               /* characters come as text */
        if (k->key == 'a') { D.anchor = 0; D.caret = len; }
        else if ((k->key == 'c' || k->key == 'x') && sel_range(&s0, &s1)) {
            hxu_clipboard_set(a->ui, D.t + s0, (size_t)(s1 - s0));
            if (k->key == 'x') { replace_text(s0, s1, "", 0); edited(a); return 1; }
        } else if (k->key == 'v') {
            size_t n;
            char *clip = hxu_clipboard_get(a->ui, &n);
            if (clip) {
                for (size_t i = 0; i < n; i++) if (clip[i] == '\n' || clip[i] == '\r') { n = i; break; }
                insert(clip, n);
                hxu_free(clip);
                edited(a);
                return 1;
            }
        }
        place(a);
        return 1;
    }
    if (moving) { if (shift) { if (D.anchor < 0) D.anchor = old; } else D.anchor = -1; }
    place(a);
    return 1;
}

static int row_at(hxu_unit y) {
    hxu_unit y0 = list_top();
    if (D.kind != DLG_FILE || y < y0) return -1;
    int r = (y - y0) / ROW_H;
    return r < shown_rows() && D.top + r < D.nshown ? D.top + r : -1;
}

static int spot_at(hxu_unit x, hxu_unit y) {
    for (int i = 0; i < D.nsp; i++) {
        hxu_rect r = D.sp[i].r;
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i + 1;
    }
    return 0;
}

/* the path being typed: a surface of its own, in a box that clips it */
static void field_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    hxu_rect f = hxu_bounds(s);
    if (D.kind != DLG_FILE || !D.t) return;
    hxu_unit asc = hxu_text_measure(a->font[0], FS, "Hg", 2).ascent;
    hxu_fill(c, f, HXU_DP(4), 0xFF1E1F22u);
    hxu_stroke(c, f, HXU_DP(4), HXU_DP(1), C_ACCENT);
    hxu_unit tx = HXU_DP(8) - D.fx, base = (FIELD_H + asc) / 2 - HXU_DP(1);
    int s0, s1;
    if (sel_range(&s0, &s1))
        hxu_fill(c, (hxu_rect){ tx + field_x(a, s0), HXU_DP(5), field_x(a, s1) - field_x(a, s0), FIELD_H - HXU_DP(10) }, 0, C_SEL);
    hxu_draw_text(c, a->font[0], FS, tx, base, D.t, -1, C_TEXT);
    hxu_fill(c, (hxu_rect){ tx + field_x(a, D.caret), HXU_DP(6), HXU_DP(1.5f), FIELD_H - HXU_DP(12) }, 0, C_TEXT);
}

static int field_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET || D.kind != DLG_FILE) return 0;
    hxu_pointer *p = e->data;
    switch (e->type) {
    case HXU_EV_POINTER_DOWN: {
        hxu_focus(a->dlg_box);
        int i = field_index(a, p->x);
        if (p->mods & HXU_MOD_SHIFT) { if (D.anchor < 0) D.anchor = D.caret; } else D.anchor = i;
        D.caret = i;
        place(a);
        return 1;
    }
    case HXU_EV_POINTER_MOVE:
        hxu_set_cursor(a->ui, HXU_CURSOR_TEXT);
        if (p->buttons & 1) { D.caret = field_index(a, p->x); place(a); }
        return 1;
    case HXU_EV_LEAVE: hxu_set_cursor(a->ui, HXU_CURSOR_ARROW); return 1;
    case HXU_EV_POINTER_UP: case HXU_EV_WHEEL: return 1;
    }
    return 0;
}

static int box_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (D.kind == DLG_NONE) return 0;
    if (e->type == HXU_EV_KEY_DOWN) return key(a, e->data);
    if (e->type == HXU_EV_KEY_UP) return 1;
    if (e->type == HXU_EV_TEXT) {
        hxu_text *t = e->data;
        if (D.kind != DLG_FILE || (unsigned char)t->utf8[0] < 32 || t->utf8[0] == 127) return 1;
        insert(t->utf8, strlen(t->utf8));
        edited(a);
        return 1;
    }
    if (e->phase != HXU_PHASE_TARGET) return 0;
    if (e->type != HXU_EV_POINTER_MOVE && e->type != HXU_EV_POINTER_DOWN && e->type != HXU_EV_POINTER_UP &&
        e->type != HXU_EV_WHEEL && e->type != HXU_EV_LEAVE) return 0;
    hxu_pointer *p = e->data;
    hxu_rect b = hxu_bounds(s);
    spots(a, b);
    int on = e->type == HXU_EV_LEAVE ? 0 : spot_at(p->x, p->y);
    switch (e->type) {
    case HXU_EV_POINTER_MOVE: {
        int h = row_at(p->y);
        if (h != D.hover || on != D.btn_hover) { D.hover = h; D.btn_hover = on; hxu_invalidate(s); }
        hxu_set_cursor(a->ui, HXU_CURSOR_ARROW);
        return 1;
    }
    case HXU_EV_LEAVE: D.hover = -1; D.btn_hover = 0; hxu_set_cursor(a->ui, HXU_CURSOR_ARROW); hxu_invalidate(s); return 1;
    case HXU_EV_WHEEL:
        if (D.kind != DLG_FILE) return 1;
        D.top += p->wheel_y > 0 ? 3 : -3;
        if (D.top > D.nshown - MAX_SHOW) D.top = D.nshown - MAX_SHOW;
        if (D.top < 0) D.top = 0;
        D.hover = row_at(p->y);
        hxu_invalidate(s);
        return 1;
    case HXU_EV_POINTER_DOWN: {
        hxu_focus(s);
        if (on) {
            const spot *sp = &D.sp[on - 1];
            if (sp->kind == 1) { char *to = xstrdup(sp->to); set_text(a, to, -1); free(to); return 1; }
            if (D.kind == DLG_CHOICE) {
                void (*chose)(app *, int) = D.chose;
                dlg_close(a);
                if (chose) chose(a, on - 1);
                return 1;
            }
            if (on == 1) enter(a); else dlg_close(a);
            return 1;
        }
        if (D.kind != DLG_FILE) return 1;
        int r = row_at(p->y);
        if (r < 0) return 1;
        uint64_t now = hxu_time_us(a->ui);
        int twice = now - D.last_click < 400000 && r == D.last_row;
        D.last_click = now;
        D.last_row = r;
        D.sel = r;
        const entry *en = &D.ents[D.shown[r]];
        if (twice || en->dir) choose(a, r);              /* a folder: in at once */
        else if (D.save) { char *full = xprintf("%s%s", D.dir, en->name); set_text(a, full, -1); free(full); }   /* its name, to save over */
        else { free(D.replace); D.replace = NULL; D.msg[0] = 0; place(a); }
        return 1;
    }
    }
    return 1;
}

static int scrim_on(hxu_surface *s, hxu_event *e) {
    app *a = hxu_user(s);
    if (e->phase != HXU_PHASE_TARGET) return 0;
    if (e->type == HXU_EV_POINTER_DOWN) { cancel(a); return 1; }
    return e->type == HXU_EV_POINTER_UP || e->type == HXU_EV_WHEEL || e->type == HXU_EV_POINTER_MOVE;
}

static void scrim_draw(hxu_surface *s, hxu_canvas *c) { hxu_fill(c, hxu_bounds(s), 0, 0x60000000u); }

static void show(app *a, int kind, const char *title) {
    menu_close(a);
    if (a->ed_mode) editor_commit(a);
    if (D.kind == DLG_NONE) D.prev_focus = hxu_focused(a->ui);
    free_ents();
    free(D.dir); D.dir = NULL;
    free(D.replace); D.replace = NULL;
    D.kind = kind;
    snprintf(D.title, sizeof D.title, "%s", title);
    D.msg[0] = 0;
    D.sel = -1; D.top = 0; D.hover = -1; D.btn_hover = 0; D.last_click = 0;
    hxu_set_flags(a->dlg_scrim, 0, HXU_HIDDEN);
    hxu_raise(a->dlg_scrim);
    hxu_focus(a->dlg_box);
}

/* ---- what they're for ---------------------------------------------------------------------------- */

void ask_path(app *a, int save, const char *title, const char *initial, const char *ext,
              void (*done)(app *a, const char *path)) {
    D.save = save;
    D.done = done;
    snprintf(D.ext, sizeof D.ext, "%s", ext ? ext : "");
    show(a, DLG_FILE, title);
    /* where to start: the folder initial names, else the last one chosen, else here (unless "here" is just
       where the program is, as when it's started from a menu: then Documents) */
    char *start = NULL;
    if (initial && absolute(initial)) start = xstrdup(initial);
    else if (initial && last_sep(initial)) {            /* a path from here, as given on the command line */
        char *c = cwd_dir();
        start = xprintf("%s%s", c ? c : "", initial);
        free(c);
    } else {
        char *base = last_dir ? xstrdup(last_dir) : cwd_dir(), *exe = exe_dir();
        if (!base || !strcmp(base, "/") || (exe && !strncmp(base, exe, strlen(exe)) && strlen(base) <= strlen(exe) + 1)) {
            free(base);
            char *h = home_dir(), *docs = xprintf("%sDocuments%c", h, SEP);
            base = what_is(docs) == 1 ? docs : (free(docs), xstrdup(h));
            free(h);
        }
        free(exe);
        start = xprintf("%s%s", base, initial ? initial : "");
        free(base);
    }
    const char *sl = last_sep(start);                     /* the folder written plainly: no . or .. */
    if (sl) {
        char *dir = xstrndup(start, (size_t)(sl - start + 1)), *full = tidy(dir);
        if (full) { char *n = xprintf("%s%s", full, sl + 1); free(start); start = n; free(full); }
        free(dir);
    }
    if (!save) {                                          /* opening: list the folder, the field ready to type in */
        const char *s = last_sep(start);
        if (s) start[s - start + 1] = 0;
        set_text(a, start, -1);
    } else {                                              /* saving: the name picked, so typing replaces it */
        const char *s = last_sep(start);
        set_text(a, start, s ? (int)(s - start + 1) : 0);
    }
    free(start);
}

void ask_choice(app *a, const char *question, const char *detail, const char *main_label, const char *other,
                const char *cancel_label, void (*chose)(app *a, int k)) {
    D.chose = chose;
    D.nlabels = 0;
    D.labels[D.nlabels++] = main_label;
    if (other) D.labels[D.nlabels++] = other;
    D.labels[D.nlabels++] = cancel_label ? cancel_label : "Cancel";
    show(a, DLG_CHOICE, question);
    snprintf(D.msg, sizeof D.msg, "%s", detail ? detail : "");
    free(D.t); D.t = xstrdup("");
    D.caret = 0; D.anchor = -1;
    place(a);
}

int dialog_open(app *a) { (void)a; return D.kind != DLG_NONE; }

/* spots, for tests and tutorials: field; a button's label (Save, Cancel, DontSave...); a place (Home, C:);
   an entry in the list by name, scrolled into view */
static int same_label(const char *label, const char *name) {
    for (;;) {
        while (*label && !isalnum((unsigned char)*label)) label++;
        while (*name && !isalnum((unsigned char)*name)) name++;
        if (!*label || !*name) return !*label && !*name;
        if (tolower((unsigned char)*label++) != tolower((unsigned char)*name++)) return 0;
    }
}

int dialog_spot(app *a, const char *name, hxu_rect *r) {
    if (D.kind == DLG_NONE) return -1;
    hxu_rect b = hxu_bounds(a->dlg_box);
    int n = spots(a, b);
    for (int i = 0; i < n; i++) if (same_label(D.sp[i].label, name)) { *r = D.sp[i].r; return 0; }
    for (int i = 0; D.kind == DLG_FILE && i < D.nshown; i++)
        if (!strcmp(D.ents[D.shown[i]].name, name)) {
            if (i < D.top) D.top = i;
            if (i >= D.top + MAX_SHOW) D.top = i - MAX_SHOW + 1;
            hxu_invalidate(a->dlg_box);
            *r = (hxu_rect){ HXU_DP(6), list_top() + (i - D.top) * ROW_H, b.w - HXU_DP(12), ROW_H };
            return 0;
        }
    return -1;
}

void dialog_build(app *a) {
    a->dlg_scrim = hxu_surface_new(hxu_root(a->ui), &(hxu_surface_desc){ .name = "dialog", .anchor = HXU_STRETCH,
        .flags = HXU_HIDDEN, .draw = scrim_draw, .on = scrim_on, .user = a });
    a->dlg_box = hxu_surface_new(a->dlg_scrim, &(hxu_surface_desc){ .name = "box", .anchor = HXU_PIN(0, 0),
        .flags = HXU_FOCUSABLE, .draw = box_draw, .on = box_on, .user = a });
    a->dlg_clip = hxu_surface_new(a->dlg_box, &(hxu_surface_desc){ .name = "clip", .anchor = HXU_PIN(0, 0), .flags = HXU_CLIP, .user = a });
    a->dlg_field = hxu_surface_new(a->dlg_clip, &(hxu_surface_desc){ .name = "field", .anchor = HXU_STRETCH,
        .draw = field_draw, .on = field_on, .user = a });
}

void dialog_free(app *a) {
    (void)a;
    free_ents();
    free(D.dir); D.dir = NULL;
    free(D.t); D.t = NULL;
    free(D.replace); D.replace = NULL;
    free_spots();
    free(last_dir); last_dir = NULL;
}
