/* tutorial.c -- tutorials: scripts that drive the editor while you watch.
 *
 * A tutorial is an hxui replay script (see hxui.h, "the recorder") in
 * tutorials/ beside the program, listed in tutorials/index.txt. It plays in
 * real time with a drawn pointer that glides along curves, types at a
 * readable speed and shows captions. A click or a key stops it and hands
 * the diagram over. Steps name what they point at by path and spot
 * (/side/palette#class, /view/canvas#Customer.link), so a tutorial lands in
 * the right place at any window size. */
#include "app.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>

/* ---- the list --------------------------------------------------------------------------------- */

/* tutorials/index.txt: one per line, "file.rec  Title shown in the Help menu" */
void tutorials_load(app *a) {
    char *dir = exe_dir();
    char *tries[3] = { dir ? xprintf("%s/tutorials", dir) : NULL, dir ? xprintf("%s/../tutorials", dir) : NULL, xstrdup("tutorials") };
    for (int t = 0; t < 3 && !a->ntut; t++) {
        if (!tries[t]) continue;
        char *ix = xprintf("%s/index.txt", tries[t]);
        char *text = read_file(ix, NULL);
        free(ix);
        if (!text) continue;
        for (char *line = strtok(text, "\r\n"); line && a->ntut < MAX_TUT; line = strtok(NULL, "\r\n")) {
            while (*line == ' ' || *line == '\t') line++;
            if (!*line || *line == '#') continue;
            char *sp = line;
            while (*sp && *sp != ' ' && *sp != '\t') sp++;
            char *title = sp;
            while (*title == ' ' || *title == '\t') title++;
            if (!*title) continue;
            *sp = 0;
            a->tut_file[a->ntut] = xprintf("%s/%s", tries[t], line);
            a->tut_title[a->ntut] = xstrdup(title);
            a->ntut++;
        }
        free(text);
    }
    for (int t = 0; t < 3; t++) free(tries[t]);
    free(dir);
}

void tutorials_free(app *a) {
    for (int i = 0; i < a->ntut; i++) { free(a->tut_file[i]); free(a->tut_title[i]); }
    a->ntut = 0;
    free(a->caption_text);
    a->caption_text = NULL;
}

/* ---- playing ---------------------------------------------------------------------------------- */

/* Plays a script as a tutorial: a fresh diagram, the drawn pointer, real time. */
int tutorial_play(app *a, const char *script, const char *title) {
    if (a->ed_mode != ED_OFF) editor_cancel(a);
    menu_close(a);
    app_new_doc(a);
    a->pal_scroll = 0;
    hxu_invalidate(a->palette);
    hxu_focus(a->canvas);
    int bad = hxu_replay_ex(a->ui, script, HXU_REPLAY_TUTORIAL);
    a->in_tutorial = hxu_replaying(a->ui);
    if (bad) app_status(a, 1, "%d lines of the tutorial didn't make sense", bad);
    else app_status(a, 0, "Tutorial: %s. Click or press a key at any time to stop it and take over.", title);
    return bad;
}

static int tut_k;
static void tutorial_start(app *a) {
    intptr_t k = tut_k;
    if (k < 0 || k >= a->ntut) return;
    char *script = read_file(a->tut_file[k], NULL);
    if (!script) { app_status(a, 1, "can't read %s", a->tut_file[k]); return; }
    tutorial_play(a, script, a->tut_title[k]);
    free(script);
}

/* a tutorial starts from an empty diagram */
void cmd_tutorial(app *a, intptr_t k) {
    if (k < 0 || k >= a->ntut) return;
    tut_k = (int)k;
    app_then(a, "starting the tutorial", tutorial_start);
}

/* ---- the caption ------------------------------------------------------------------------------ */

#define CAP_SIZE  HXU_DP(15)
#define CAP_HINT  HXU_DP(11.5f)
#define CAP_PAD   HXU_DP(16)
#define CAP_MAXW  HXU_DP(560)
#define CAP_LINE  HXU_DP(21)

static hxu_unit width_of(app *a, hxu_unit size, const char *s, int n) {
    return hxu_text_measure(a->font[0], size, s, n).width;
}

/* Breaks the caption into lines no wider than CAP_MAXW: (start, length) pairs. */
static int wrap(app *a, const char *t, int *at, int *len, int max) {
    int n = 0, start = 0, i = 0, last_space = -1, total = (int)strlen(t);
    while (i <= total && n < max) {
        if (i == total || t[i] == '\n' || (t[i] == ' ' && width_of(a, CAP_SIZE, t + start, i - start) > CAP_MAXW)) {
            int end = i;
            if (i < total && t[i] == ' ' && last_space > start) end = last_space;   /* break at the space before */
            at[n] = start; len[n] = end - start; n++;
            start = end + 1;
            i = start;
            last_space = -1;
            continue;
        }
        if (t[i] == ' ') last_space = i;
        i++;
    }
    return n;
}

static void caption_draw(hxu_surface *s, hxu_canvas *c) {
    app *a = hxu_user(s);
    if (!a->caption_text || !*a->caption_text) return;
    hxu_rect b = hxu_bounds(s);
    hxu_shadow(c, b, HXU_DP(10), HXU_DP(14), 0x66000000u);
    hxu_fill(c, b, HXU_DP(10), 0xF5262A31u);
    hxu_fill(c, (hxu_rect){ 0, HXU_DP(10), HXU_DP(4), b.h - HXU_DP(20) }, HXU_DP(2), C_ACCENT);
    int at[8], len[8], n = wrap(a, a->caption_text, at, len, 8);
    hxu_unit asc = hxu_text_measure(a->font[0], CAP_SIZE, "Hg", 2).ascent;
    for (int i = 0; i < n; i++)
        hxu_draw_text(c, a->font[0], CAP_SIZE, CAP_PAD, CAP_PAD + asc + CAP_LINE * i, a->caption_text + at[i], len[i], 0xFFF4F5F7u);
    hxu_draw_text(c, a->font[0], CAP_HINT, CAP_PAD, b.h - HXU_DP(12), "Click or press a key to take over", -1, C_FAINT);
}

static void caption_show(app *a, const char *text) {
    free(a->caption_text);
    a->caption_text = xstrdup(text ? text : "");
    if (!*a->caption_text) { hxu_set_flags(a->caption, HXU_HIDDEN, 0); return; }
    int at[8], len[8], n = wrap(a, a->caption_text, at, len, 8);
    hxu_unit w = width_of(a, CAP_HINT, "Click or press a key to take over", -1);
    for (int i = 0; i < n; i++) { hxu_unit lw = width_of(a, CAP_SIZE, a->caption_text + at[i], len[i]); if (lw > w) w = lw; }
    w += 2 * CAP_PAD;
    hxu_unit h = CAP_PAD + CAP_LINE * n + HXU_DP(26);
    /* over the middle of the canvas, above the status bar */
    hxu_unit mid = PALETTE_W / 2, bottom = -STATUS_H - HXU_DP(22);
    hxu_set_anchor(a->caption, HXU_PIN(0.5, 1), mid - w / 2, bottom - h, mid + w / 2, bottom);
    hxu_set_flags(a->caption, 0, HXU_HIDDEN);
    hxu_raise(a->caption);
    hxu_invalidate(a->caption);
}

void tutorial_build(app *a) {
    a->caption = hxu_surface_new(hxu_root(a->ui), &(hxu_surface_desc){ .name = "caption", .anchor = HXU_PIN(0.5, 1),
                                                                         .flags = HXU_PASS | HXU_HIDDEN, .draw = caption_draw, .user = a });
    a->ev_say = hxu_event_id(a->ui, "replay.say");
    a->ev_end = hxu_event_id(a->ui, "replay.end");
    hxu_replay_spots(a->ui, app_spot, a);
    tutorials_load(a);
}

/* replay.say and replay.end, at the root */
int tutorial_event(app *a, hxu_event *e) {
    if (e->type == a->ev_say && a->ev_say) {
        caption_show(a, e->data);
        return 1;
    }
    if (e->type == a->ev_end && a->ev_end) {
        caption_show(a, "");
        if (a->in_tutorial) app_status(a, 0, "Tutorial over: the diagram is yours to change, save or throw away (Ctrl+N).");
        a->in_tutorial = 0;
        return 1;
    }
    return 0;
}

/* ---- spots: what a tutorial step points at ---------------------------------------------------- */

int app_spot(hxu_surface *s, const char *name, hxu_rect *r, void *ctx) {
    app *a = ctx;
    if (s == a->canvas) return canvas_spot(a, name, r);
    if (s == a->tabbar) return sheets_spot(a, name, r);
    if (s == a->dlg_box) return dialog_spot(a, name, r);
    return chrome_spot(a, s, name, r);
}
