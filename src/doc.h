/* doc.h -- a diagram: nodes (shapes) and edges (connectors), and the .hxuml
 * text format they are read from and written to. "ROBOTS READ THIS.txt"
 * describes the format; this is the code that defines it. No UI here. */
#ifndef HXUML_DOC_H
#define HXUML_DOC_H

#include <stddef.h>
#include <stdint.h>

enum {
    /* structure */
    SH_CLASS, SH_INTERFACE, SH_ENUM, SH_OBJECT, SH_PACKAGE, SH_NOTE,
    /* use cases */
    SH_ACTOR, SH_USECASE, SH_BOUNDARY,
    /* behaviour: sequence, state, activity */
    SH_LIFELINE, SH_FRAME, SH_STATE, SH_START, SH_END, SH_CHOICE, SH_FORK, SH_ACTION,
    /* architecture, components, deployment */
    SH_COMPONENT, SH_NODE, SH_DATABASE, SH_QUEUE, SH_CLOUD, SH_ARTIFACT,
    /* plain */
    SH_RECT, SH_ELLIPSE, SH_TEXT,
    SH_COUNT
};

typedef struct {
    const char *name;        /* as written in the file */
    const char *title;       /* as shown in the palette */
    const char *family;      /* palette group */
    int         container;   /* draws its label at the top when it holds others */
    int         unlabelled;  /* no label unless one is given (start, end, choice, fork) */
} shape_info;
extern const shape_info SHAPES[SH_COUNT];
int shape_by_name(const char *name);           /* -1 if unknown */

enum {
    AR_ASSOC,    /* --    a plain solid line: association, link, use-case participation */
    AR_NAV,      /* ->    solid, open arrowhead: navigable association, transition, flow, async message */
    AR_SYNC,     /* =>    solid, filled arrowhead: synchronous call */
    AR_BOTH,     /* <->   solid, open arrowheads at both ends */
    AR_DEP,      /* ..>   dashed, open arrowhead: dependency, return message, <<include>>/<<extend>> */
    AR_DASH,     /* ..    dashed, no heads: note anchor */
    AR_INHERIT,  /* -|>   solid, hollow triangle at `to`: generalization (from is the child) */
    AR_REALIZE,  /* ..|>  dashed, hollow triangle at `to`: realization / implements */
    AR_AGGREG,   /* o--   hollow diamond at `from` (the whole) */
    AR_COMPOSE,  /* *--   filled diamond at `from` (the whole) */
    AR_COUNT
};
extern const char *const ARROW_TOKEN[AR_COUNT];
extern const char *const ARROW_TITLE[AR_COUNT];
int arrow_dashed(int arrow);

enum { DIR_DOWN, DIR_RIGHT };

typedef struct {
    char    *id;             /* unique: letters, digits, _ . - */
    int      shape;
    char    *label;          /* shown name ("" for none) */
    char    *stereo;         /* stereotype without the guillemets, "" for none */
    char    *body;           /* lines joined by \n; a line "--" separates compartments */
    float    x, y, w, h;     /* absolute diagram units (1 = 1/96 inch at 100%) */
    int      has_pos, has_size;
    int      parent;         /* index of the container node, -1 for none */
    uint32_t fill, line, text;   /* 0xAARRGGBB; 0 = the shape's default */
    char    *span_a, *span_b;    /* frame over sequence messages: first and last message ids ("" none) */
} node;

typedef struct {
    char    *id;             /* optional, "" if none */
    int      from, to;       /* node indices */
    int      arrow;
    char    *label, *head, *tail;  /* head: near `to` (multiplicity, role), tail: near `from` */
    int      ortho;          /* right-angle route instead of straight */
    float    y;              /* sequence message: its height */
    int      has_y;
    uint32_t line;
    char    *divider;        /* sequence message: an "else" divider above it in its frame, with this guard */
    float   *via;            /* bend points, from `from` to `to`: x0 y0 x1 y1 ... (absolute diagram units) */
    int      nvia;           /* how many points */
} edge;

#define DOC_MAX_VIA 30           /* bend points on one edge */

typedef struct {
    char *sheet;             /* the sheet's name in a file of several ("" for none) */
    char *title;
    char *kind;              /* a hint: class, sequence, state, activity, usecase, component, deployment, architecture, ... */
    int   dir;               /* auto-layout direction */
    node *nodes; int nn, cn;
    edge *edges; int ne, ce;
} doc;

void doc_init(doc *d);
void doc_free(doc *d);       /* frees it; doc_init before using it again */

/* Parse .hxuml text into an empty doc. Lenient: what parses is kept.
 * Returns the number of problems; the first few go to err as
 * "line N: ...\n" lines. */
int  doc_parse(doc *d, const char *text, char *err, size_t errn);
/* Text for the whole doc, or only the nodes with sel[i] set (and the
 * edges between them). Free the result. */
char *doc_write(const doc *d, const char *sel);

/* Files of several sheets. A `sheet "Name"` line starts a sheet; everything
 * after it belongs to that sheet, so each sheet has its own title, kind and
 * node IDs. A file without sheet lines is one sheet. doc_parse reads the
 * first sheet and reports a second; these read and write them all.
 * doc_parse_sheets fills *docs (free each, then the array) and *n (at least
 * 1), and returns the number of problems, with line numbers in the file. */
int   doc_parse_sheets(const char *text, doc **docs, int *n, char *err, size_t errn);
char *doc_write_sheets(const doc *const *docs, int n);
int   doc_sheet_lookup(const doc *docs, int n, const char *name);   /* by name, or by number from 1; -1 */

int   doc_find(const doc *d, const char *id);            /* -1 if none */
char *doc_unique_id(const doc *d, const char *base);     /* base, or base2, base3 ... */
int   doc_add_node(doc *d, const char *id, int shape);   /* id NULL: made from the shape */
void  doc_del_node(doc *d, int i);                       /* and its edges; its children move up */
int   doc_add_edge(doc *d, int from, int to, int arrow);
void  doc_del_edge(doc *d, int i);
void  doc_set(char **slot, const char *s);               /* replace a string field */
int   doc_depth(const doc *d, int i);                    /* 0 for top level */
int   doc_is_inside(const doc *d, int i, int ancestor);  /* i is ancestor or within it */
int   doc_has_children(const doc *d, int i);
void  doc_move(doc *d, int i, float dx, float dy);       /* with everything inside it */
/* Merge src into d (ids renamed when taken); returns the first new node's index. */
int   doc_merge(doc *d, const doc *src);
int   doc_find_edge(const doc *d, const char *id);       /* by its id, -1 if none */
int   doc_via_insert(edge *e, int k, float x, float y);  /* a bend point before point k (0..nvia); its index, -1 if full */
void  doc_via_remove(edge *e, int k);
void  doc_via_clear(edge *e);

/* colours: "#RRGGBB", "#RGB" or a few names; 0 if not one */
uint32_t parse_color(const char *s);
int      valid_id(const char *s);

#endif
