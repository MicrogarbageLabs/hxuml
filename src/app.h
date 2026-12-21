/* app.h -- the editor window, drawn with hxui. */
#ifndef HXUML_APP_H
#define HXUML_APP_H

#include "hxui.h"
#include "doc.h"
#include "diagram.h"
#include "export.h"

/* chrome colours (dark, as in hxide) */
#define C_BG      0xFF1E1F22u
#define C_PANEL   0xFF2B2D30u
#define C_LINE    0xFF3C3F44u
#define C_TEXT    0xFFDFE1E5u
#define C_DIM     0xFFA7AAB0u
#define C_FAINT   0xFF6F737Au
#define C_SEL     0xFF2E436Eu
#define C_HOVER   0xFF3A3D42u
#define C_ACCENT  0xFF3D8BFFu
#define C_CANVAS  0xFFF6F7F9u
#define C_GRID    0xFFD3D8DEu
#define C_PICK    0xFF2F7BF5u        /* selection on the canvas */
#define C_GUIDE   0xFFE0407Bu        /* a guide: what a dragged node or bend lines up with */

#define MENUBAR_H HXU_DP(28)
#define STATUS_H  HXU_DP(24)
#define PALETTE_W HXU_DP(186)
#define TABS_H    HXU_DP(30)
#define CANVAS_TOP (MENUBAR_H + TABS_H)    /* the canvas's top, in root units */
#define MI_H      HXU_DP(26)
#define SEP_H     HXU_DP(9)

typedef struct app app;

/* a sheet of the open file. The one on show lives in the app's own fields (d, undo, sel...);
   the others are put away here (sheets.c) */
typedef struct {
    doc           d;
    char        **undo; int nundo, cundo;
    char        **redo; int nredo, credo;
    char         *sel; int sel_cap, sel_edge;
    float        *start_xy;
    float         ox, oy, zoom;
    int           fit;            /* not shown yet: fit the view to it when it is */
} tabstate;

typedef struct {
    const char *label, *keys;
    int  check;               /* -1 none, 0 off, 1 on */
    int  live;
    int  sep;
    void (*run)(app *a, intptr_t arg);
    intptr_t arg;
} mitem;

enum { MODE_NONE, MODE_MOVE, MODE_RUBBER, MODE_PAN, MODE_RESIZE, MODE_CONNECT, MODE_MSG, MODE_DROP, MODE_BEND };
enum { ED_OFF, ED_NODE, ED_EDGE, ED_PROMPT };

struct app {
    hxu          *ui;
    hxu_font     *font[3];        /* regular, bold, italic */
    fontset       fs;
    rfonts       *rf;
    painter       measurer;       /* measuring with the screen's fonts */
    hxu_path     *path;

    doc           d;
    char         *file;           /* NULL: untitled */
    char         *saved;          /* the text as last saved or loaded */
    long long     mtime;
    char        **undo; int nundo, cundo;
    char        **redo; int nredo, credo;
    char         *sel;            /* per node */
    int           sel_cap;
    int           sel_edge;       /* -1 */

    float         ox, oy, zoom;   /* the view: the diagram point at the canvas's top left */
    int           snap, grid;
    int           cur_shape, cur_arrow;

    hxu_surface  *menubar, *palette, *canvas_box, *canvas, *palette_box, *status, *scrim, *menu_pop, *editor;   /* canvas_box clips the canvas */
    int           bar_hover, menu_bar, menu_open, menu_sel, nmitems;
    mitem        *mitems;
    hxu_surface  *menu_prev_focus;

    /* the canvas's pointer */
    int           mode;
    float         down_x, down_y, last_x, last_y;   /* diagram units */
    float         gx0, gy0;                         /* where a pan started, in dp */
    float         pan_ox, pan_oy;
    int           drag_node, hover_node, moved;
    float        *start_xy;                         /* per node, at the start of a move */
    float       **via0; int nvia0;                  /* per edge, its bend points at the start of a move */
    int           bend_k, bend_new;                 /* the bend point being dragged; made by this drag */
    float         guide[8][4]; int nguide;          /* while dragging: lines showing what the dragged thing lines up with */
    uint64_t      last_click_us;
    float         last_click_x, last_click_y;
    int           space_down;
    int           shift_down;      /* Shift, as its own key events say: locks a drag to an axis */

    /* the palette */
    float         pal_scroll;
    int           pal_hover, pal_down;
    float         drop_x, drop_y; int drop_over;

    /* the text editor over the canvas */
    int           ed_mode, ed_index;
    char         *ed_text;
    int           ed_caret, ed_anchor;   /* selection: anchor to caret, -1 for none */
    char         *ed_caption;
    void        (*ed_done)(app *a, const char *text);
    hxu_unit      ed_w, ed_h;

    /* tutorials (tutorial.c) */
#define MAX_TUT 16
    int           ntut, in_tutorial;
    char         *tut_file[MAX_TUT], *tut_title[MAX_TUT];
    hxu_surface  *caption;
    char         *caption_text;
    hxu_evt       ev_say, ev_end;

    /* the file's sheets (sheets.c): tabs[cur_tab] is empty, that sheet is in the fields above */
    tabstate     *tabs;
    int           ntabs, cur_tab, tab_hover, tab_hover_close;
    hxu_surface  *tabbar;
    hxu_surface  *dlg_scrim, *dlg_box, *dlg_clip, *dlg_field;   /* a box over the window that asks (filedlg.c) */

    char          status_text[512];
    int           status_err;
    char         *shot;
    uint64_t      next_poll;
};

/* app.c */
void  app_changed(app *a);                 /* after any edit: lay out, remember for undo, redraw */
void  app_status(app *a, int err, const char *fmt, ...);
void  app_title(app *a);
int   app_modified(app *a);
void  app_then(app *a, const char *doing, void (*go)(app *a));   /* go, once unsaved changes are saved or let go */
void  app_new_doc(app *a);                /* an empty, untitled diagram, without asking */
int   app_open_file(app *a, const char *path);   /* every sheet; 0 if read */
void  app_reset_history(app *a);
void  app_select_none(app *a);
void  app_sel_grow(app *a);
void  view_to_doc(app *a, hxu_unit x, hxu_unit y, float *dx, float *dy);   /* canvas units -> diagram */
hxu_unit doc_to_view_x(app *a, float x);
hxu_unit doc_to_view_y(app *a, float y);
void  app_add_node(app *a, int shape, float x, float y, int edit);         /* centred on x, y */
void  painter_for(app *a, painter *p, void *canvas);                      /* the diagram as the view shows it */
typedef struct { app *a; hxu_canvas *c; float ox, oy, zoom, sx, sy; int notext; } pctx;
/* diagram point (ox, oy) at (sx, sy) dp on c, scaled by zoom */
void  painter_at(app *a, painter *p, pctx *ctx, hxu_canvas *c, float ox, float oy, float zoom, float sx, float sy);
void  app_fit(app *a);
void  app_zoom_at(app *a, float factor, float cx_dp, float cy_dp);

/* commands (app.c), for menus and keys */
void  cmd_new(app *a, intptr_t arg);
void  cmd_open(app *a, intptr_t arg);
void  cmd_save(app *a, intptr_t arg);
void  cmd_save_as(app *a, intptr_t arg);
void  cmd_export(app *a, intptr_t png);
void  cmd_reload(app *a, intptr_t arg);
void  cmd_quit(app *a, intptr_t arg);
void  cmd_undo(app *a, intptr_t arg);
void  cmd_redo(app *a, intptr_t arg);
void  cmd_cut(app *a, intptr_t arg);
void  cmd_copy(app *a, intptr_t arg);
void  cmd_paste(app *a, intptr_t arg);
void  cmd_duplicate(app *a, intptr_t arg);
void  cmd_delete(app *a, intptr_t arg);
void  cmd_select_all(app *a, intptr_t arg);
void  cmd_edit_text(app *a, intptr_t arg);
void  cmd_insert(app *a, intptr_t shape);
void  cmd_kind(app *a, intptr_t kind);
void  cmd_dir(app *a, intptr_t dir);
void  cmd_relayout(app *a, intptr_t arg);
void  cmd_title(app *a, intptr_t arg);
void  cmd_zoom(app *a, intptr_t how);
void  cmd_snap(app *a, intptr_t arg);
void  cmd_grid(app *a, intptr_t arg);
void  cmd_arrow(app *a, intptr_t arrow);
void  cmd_ortho(app *a, intptr_t arg);
void  cmd_reverse(app *a, intptr_t arg);
void  cmd_straighten(app *a, intptr_t arg);
void  cmd_fill(app *a, intptr_t color);
void  cmd_shape(app *a, intptr_t shape);
void  cmd_reset_size(app *a, intptr_t arg);
void  cmd_guide(app *a, intptr_t arg);
void  cmd_about(app *a, intptr_t arg);
extern const char *const KINDS[];          /* diagram kinds, NULL-terminated */

/* chrome.c: menu bar, popup menus, palette, status bar */
void  chrome_build(app *a);
int   chrome_key(app *a, const hxu_key *k);  /* shortcuts; 1 if used */
void  menu_popup(app *a, hxu_unit gx, hxu_unit gy, const mitem *items, int n);
void  menu_close(app *a);
void  context_menu(app *a, hxu_unit gx, hxu_unit gy, int ni, int ei);   /* node or edge index, -1 */
hxu_unit text_w(app *a, int style, hxu_unit size, const char *s);

int   chrome_spot(app *a, hxu_surface *s, const char *name, hxu_rect *r);   /* palette rows, menu titles and items */

/* canvas.c */
void  canvas_build(app *a);
int   canvas_spot(app *a, const char *name, hxu_rect *r);   /* ID, ID.link, FROM>TO; 0 if found */

/* tutorial.c */
void  tutorial_build(app *a);
void  tutorials_free(app *a);
int   tutorial_event(app *a, hxu_event *e);   /* replay.say, replay.end */
int   tutorial_play(app *a, const char *script, const char *title);
void  cmd_tutorial(app *a, intptr_t k);
int   app_spot(hxu_surface *s, const char *name, hxu_rect *r, void *ctx);

/* sheets.c */
void  sheets_build(app *a);
void  sheets_free(app *a);
char *sheets_text(app *a);                /* the whole file */
void  sheets_reset(app *a);               /* only the sheet on show is left */
void  sheets_load(app *a, doc *docs, int n, int show);   /* takes docs[k], not the array */
int   sheet_add(app *a, doc d);           /* after the one on show, and shown; takes d */
void  sheet_switch(app *a, int k);
int   sheets_spot(app *a, const char *name, hxu_rect *r);
void  cmd_new_sheet(app *a, intptr_t arg);
void  cmd_delete_sheet(app *a, intptr_t k);   /* -1: the one on show */
void  cmd_rename_sheet(app *a, intptr_t k);
void  cmd_next_sheet(app *a, intptr_t dir);
void  cmd_move_sheet(app *a, intptr_t dir);

/* editor.c: the text box over the canvas */
void  editor_build(app *a);
void  editor_open_node(app *a, int i);
void  editor_open_edge(app *a, int e);
void  editor_prompt(app *a, const char *caption, const char *initial, void (*done)(app *a, const char *text));
void  editor_commit(app *a);
void  editor_cancel(app *a);

/* filedlg.c: boxes over the window that ask. A file: done gets the path chosen (not called if cancelled).
   A choice: chose gets the answer's index; the last answer (Cancel) is also what Esc gives */
void  ask_path(app *a, int save, const char *title, const char *initial, const char *ext,
               void (*done)(app *a, const char *path));
void  ask_choice(app *a, const char *question, const char *detail, const char *main_label, const char *other,
                 const char *cancel_label, void (*chose)(app *a, int k));
int   dialog_open(app *a);
int   dialog_spot(app *a, const char *name, hxu_rect *r);
void  dialog_build(app *a);
void  dialog_free(app *a);

#endif
