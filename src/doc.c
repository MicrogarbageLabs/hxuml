/* doc.c -- the diagram model and the .hxuml text format. */
#include "doc.h"
#include "util.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const shape_info SHAPES[SH_COUNT] = {
    [SH_CLASS]     = { "class",     "Class",          "Structure",    0, 0 },
    [SH_INTERFACE] = { "interface", "Interface",      "Structure",    0, 0 },
    [SH_ENUM]      = { "enum",      "Enumeration",    "Structure",    0, 0 },
    [SH_OBJECT]    = { "object",    "Object",         "Structure",    0, 0 },
    [SH_PACKAGE]   = { "package",   "Package",        "Structure",    1, 0 },
    [SH_NOTE]      = { "note",      "Note",           "Structure",    0, 0 },
    [SH_ACTOR]     = { "actor",     "Actor",          "Use case",     0, 0 },
    [SH_USECASE]   = { "usecase",   "Use case",       "Use case",     0, 0 },
    [SH_BOUNDARY]  = { "boundary",  "System boundary","Use case",     1, 0 },
    [SH_LIFELINE]  = { "lifeline",  "Lifeline",       "Behaviour",    0, 0 },
    [SH_FRAME]     = { "frame",     "Frame / fragment","Behaviour",   1, 0 },
    [SH_STATE]     = { "state",     "State",          "Behaviour",    1, 0 },
    [SH_START]     = { "start",     "Initial",        "Behaviour",    0, 1 },
    [SH_END]       = { "end",       "Final",          "Behaviour",    0, 1 },
    [SH_CHOICE]    = { "choice",    "Decision",       "Behaviour",    0, 1 },
    [SH_FORK]      = { "fork",      "Fork / join",    "Behaviour",    0, 1 },
    [SH_ACTION]    = { "action",    "Action",         "Behaviour",    0, 0 },
    [SH_COMPONENT] = { "component", "Component",      "Architecture", 1, 0 },
    [SH_NODE]      = { "node",      "Node / server",  "Architecture", 1, 0 },
    [SH_DATABASE]  = { "database",  "Database",       "Architecture", 0, 0 },
    [SH_QUEUE]     = { "queue",     "Queue",          "Architecture", 0, 0 },
    [SH_CLOUD]     = { "cloud",     "Cloud",          "Architecture", 1, 0 },
    [SH_ARTIFACT]  = { "artifact",  "Artifact",       "Architecture", 0, 0 },
    [SH_RECT]      = { "rect",      "Box",            "Plain",        1, 0 },
    [SH_ELLIPSE]   = { "ellipse",   "Ellipse",        "Plain",        0, 0 },
    [SH_TEXT]      = { "text",      "Text",           "Plain",        0, 0 },
};

const char *const ARROW_TOKEN[AR_COUNT] = {
    [AR_ASSOC] = "--", [AR_NAV] = "->", [AR_SYNC] = "=>", [AR_BOTH] = "<->", [AR_DEP] = "..>",
    [AR_DASH] = "..", [AR_INHERIT] = "-|>", [AR_REALIZE] = "..|>", [AR_AGGREG] = "o--", [AR_COMPOSE] = "*--",
};
const char *const ARROW_TITLE[AR_COUNT] = {
    [AR_ASSOC] = "Association", [AR_NAV] = "Directed / flow", [AR_SYNC] = "Synchronous call",
    [AR_BOTH] = "Two-way", [AR_DEP] = "Dependency, return", [AR_DASH] = "Dashed link",
    [AR_INHERIT] = "Generalization", [AR_REALIZE] = "Realization", [AR_AGGREG] = "Aggregation",
    [AR_COMPOSE] = "Composition",
};

int arrow_dashed(int a) { return a == AR_DEP || a == AR_DASH || a == AR_REALIZE; }

int shape_by_name(const char *name) {
    for (int i = 0; i < SH_COUNT; i++) if (!strcmp(SHAPES[i].name, name)) return i;
    return -1;
}

/* the arrows the parser takes: canonical ones, and common spellings from other tools */
static const struct { const char *tok; int arrow, swap; } ARROWS_IN[] = {
    { "--", AR_ASSOC, 0 }, { "->", AR_NAV, 0 }, { "-->", AR_NAV, 0 }, { "=>", AR_SYNC, 0 },
    { "<->", AR_BOTH, 0 }, { "<-->", AR_BOTH, 0 }, { "..>", AR_DEP, 0 }, { "...>", AR_DEP, 0 }, { "..", AR_DASH, 0 },
    { "-|>", AR_INHERIT, 0 }, { "--|>", AR_INHERIT, 0 }, { "..|>", AR_REALIZE, 0 },
    { "o--", AR_AGGREG, 0 }, { "o-", AR_AGGREG, 0 }, { "*--", AR_COMPOSE, 0 }, { "*-", AR_COMPOSE, 0 },
    { "<-", AR_NAV, 1 }, { "<--", AR_NAV, 1 }, { "<=", AR_SYNC, 1 }, { "<..", AR_DEP, 1 },
    { "<|-", AR_INHERIT, 1 }, { "<|--", AR_INHERIT, 1 }, { "<|..", AR_REALIZE, 1 },
    { "--o", AR_AGGREG, 1 }, { "-o", AR_AGGREG, 1 }, { "--*", AR_COMPOSE, 1 }, { "-*", AR_COMPOSE, 1 },
};

static int arrow_in(const char *t, int *swap) {
    for (size_t i = 0; i < sizeof ARROWS_IN / sizeof ARROWS_IN[0]; i++)
        if (!strcmp(ARROWS_IN[i].tok, t)) { *swap = ARROWS_IN[i].swap; return ARROWS_IN[i].arrow; }
    return -1;
}

/* ---- colours ---------------------------------------------------------------- */

static const struct { const char *name; uint32_t argb; } NAMED[] = {
    { "red", 0xFFF28B82 }, { "orange", 0xFFFBBC74 }, { "yellow", 0xFFFFF2A8 }, { "green", 0xFFA8DFA0 },
    { "teal", 0xFF8FD3CF }, { "blue", 0xFF9CC3F5 }, { "purple", 0xFFC9A8F0 }, { "pink", 0xFFF5A8C9 },
    { "gray", 0xFFC8CDD3 }, { "grey", 0xFFC8CDD3 }, { "white", 0xFFFFFFFF }, { "black", 0xFF1E2328 },
    { "brown", 0xFFC49A6C },
};

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = tolower(c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

uint32_t parse_color(const char *s) {
    if (s[0] == '#') {
        size_t n = strlen(s + 1);
        uint32_t v = 0;
        for (size_t i = 0; i < n; i++) { int h = hexval((unsigned char)s[1 + i]); if (h < 0) return 0; v = v * 16 + (uint32_t)h; }
        if (n == 6) return 0xFF000000u | v;
        if (n == 3) return 0xFF000000u | ((v >> 8 & 15) * 0x110000u) | ((v >> 4 & 15) * 0x1100u) | ((v & 15) * 0x11u);
        if (n == 8) return v;   /* #AARRGGBB */
        return 0;
    }
    for (size_t i = 0; i < sizeof NAMED / sizeof NAMED[0]; i++)
        if (!strcmp(NAMED[i].name, s)) return NAMED[i].argb;
    return 0;
}

int valid_id(const char *s) {
    if (!*s) return 0;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (!(isalnum(c) || c == '_' || c == '.' || c == '-' || c >= 0x80)) return 0;
    }
    return 1;
}

/* ---- the model ---------------------------------------------------------------- */

void doc_init(doc *d) { memset(d, 0, sizeof *d); d->sheet = xstrdup(""); d->title = xstrdup(""); d->kind = xstrdup(""); }

static void node_free(node *n) { free(n->id); free(n->label); free(n->stereo); free(n->body); free(n->span_a); free(n->span_b); }
static void edge_free(edge *e) { free(e->id); free(e->label); free(e->head); free(e->tail); free(e->divider); free(e->via); }

int doc_via_insert(edge *e, int k, float x, float y) {
    if (e->nvia >= DOC_MAX_VIA) return -1;
    if (k < 0) k = 0;
    if (k > e->nvia) k = e->nvia;
    e->via = xrealloc(e->via, sizeof(float) * 2 * (size_t)(e->nvia + 1));
    memmove(e->via + 2 * k + 2, e->via + 2 * k, sizeof(float) * 2 * (size_t)(e->nvia - k));
    e->via[2 * k] = x; e->via[2 * k + 1] = y;
    e->nvia++;
    return k;
}

void doc_via_remove(edge *e, int k) {
    if (k < 0 || k >= e->nvia) return;
    memmove(e->via + 2 * k, e->via + 2 * k + 2, sizeof(float) * 2 * (size_t)(e->nvia - k - 1));
    if (!--e->nvia) { free(e->via); e->via = NULL; }
}

void doc_via_clear(edge *e) { free(e->via); e->via = NULL; e->nvia = 0; }

void doc_free(doc *d) {
    for (int i = 0; i < d->nn; i++) node_free(&d->nodes[i]);
    for (int i = 0; i < d->ne; i++) edge_free(&d->edges[i]);
    free(d->nodes); free(d->edges); free(d->sheet); free(d->title); free(d->kind);
    memset(d, 0, sizeof *d);
}

void doc_set(char **slot, const char *s) { char *n = xstrdup(s); free(*slot); *slot = n; }

int doc_find(const doc *d, const char *id) {
    for (int i = 0; i < d->nn; i++) if (!strcmp(d->nodes[i].id, id)) return i;
    return -1;
}

char *doc_unique_id(const doc *d, const char *base) {
    if (valid_id(base) && doc_find(d, base) < 0) return xstrdup(base);
    char clean[64];
    size_t n = 0;
    for (const char *p = base; *p && n < sizeof clean - 1; p++) {
        unsigned char c = (unsigned char)*p;
        clean[n++] = isalnum(c) || c == '_' || c == '.' || c == '-' || c >= 0x80 ? (char)c : '_';
    }
    clean[n] = 0;
    if (!n) strcpy(clean, "n");
    /* drop a number already on the end, so Class2 copied makes Class3, not Class22 */
    size_t stem = n;
    while (stem > 1 && isdigit((unsigned char)clean[stem - 1])) stem--;
    if (doc_find(d, clean) < 0) return xstrdup(clean);
    for (int k = 2;; k++) {
        char *id = xprintf("%.*s%d", (int)stem, clean, k);
        if (doc_find(d, id) < 0) return id;
        free(id);
    }
}

int doc_add_node(doc *d, const char *id, int shape) {
    if (d->nn == d->cn) { d->cn = d->cn ? d->cn * 2 : 16; d->nodes = xrealloc(d->nodes, sizeof(node) * (size_t)d->cn); }
    node *n = &d->nodes[d->nn];
    memset(n, 0, sizeof *n);
    char base[64];
    if (!id) {
        snprintf(base, sizeof base, "%c%s", toupper((unsigned char)SHAPES[shape].name[0]), SHAPES[shape].name + 1);
        id = base;
    }
    n->id = doc_unique_id(d, id);
    n->shape = shape;
    n->label = xstrdup(SHAPES[shape].unlabelled ? "" : n->id);
    n->stereo = xstrdup("");
    n->body = xstrdup("");
    n->span_a = xstrdup(""); n->span_b = xstrdup("");
    n->parent = -1;
    return d->nn++;
}

int doc_add_edge(doc *d, int from, int to, int arrow) {
    if (d->ne == d->ce) { d->ce = d->ce ? d->ce * 2 : 16; d->edges = xrealloc(d->edges, sizeof(edge) * (size_t)d->ce); }
    edge *e = &d->edges[d->ne];
    memset(e, 0, sizeof *e);
    e->id = xstrdup(""); e->label = xstrdup(""); e->head = xstrdup(""); e->tail = xstrdup(""); e->divider = xstrdup("");
    e->from = from; e->to = to; e->arrow = arrow;
    return d->ne++;
}

void doc_del_edge(doc *d, int i) {
    edge_free(&d->edges[i]);
    memmove(&d->edges[i], &d->edges[i + 1], sizeof(edge) * (size_t)(d->ne - i - 1));
    d->ne--;
}

void doc_del_node(doc *d, int i) {
    for (int k = d->ne - 1; k >= 0; k--)
        if (d->edges[k].from == i || d->edges[k].to == i) doc_del_edge(d, k);
    for (int k = 0; k < d->ne; k++) {
        if (d->edges[k].from > i) d->edges[k].from--;
        if (d->edges[k].to > i) d->edges[k].to--;
    }
    int up = d->nodes[i].parent;
    for (int k = 0; k < d->nn; k++) if (d->nodes[k].parent == i) d->nodes[k].parent = up;
    node_free(&d->nodes[i]);
    memmove(&d->nodes[i], &d->nodes[i + 1], sizeof(node) * (size_t)(d->nn - i - 1));
    d->nn--;
    for (int k = 0; k < d->nn; k++) if (d->nodes[k].parent > i) d->nodes[k].parent--;
}

int doc_find_edge(const doc *d, const char *id) {
    if (!id[0]) return -1;
    for (int i = 0; i < d->ne; i++) if (!strcmp(d->edges[i].id, id)) return i;
    return -1;
}

int doc_depth(const doc *d, int i) {
    int depth = 0;
    for (int p = d->nodes[i].parent; p >= 0 && depth < d->nn; p = d->nodes[p].parent) depth++;
    return depth;
}

int doc_is_inside(const doc *d, int i, int ancestor) {
    for (int k = 0; i >= 0 && k <= d->nn; i = d->nodes[i].parent, k++) if (i == ancestor) return 1;
    return 0;
}

int doc_has_children(const doc *d, int i) {
    for (int k = 0; k < d->nn; k++) if (d->nodes[k].parent == i) return 1;
    return 0;
}

void doc_move(doc *d, int i, float dx, float dy) {
    for (int k = 0; k < d->nn; k++)
        if (doc_is_inside(d, k, i)) { d->nodes[k].x += dx; d->nodes[k].y += dy; }
}

int doc_merge(doc *d, const doc *src) {
    int base = d->nn;
    for (int i = 0; i < src->nn; i++) {
        const node *s = &src->nodes[i];
        int k = doc_add_node(d, s->id, s->shape);
        node *n = &d->nodes[k];
        doc_set(&n->label, s->label);
        doc_set(&n->stereo, s->stereo);
        doc_set(&n->body, s->body);
        n->x = s->x; n->y = s->y; n->w = s->w; n->h = s->h;
        n->has_pos = s->has_pos; n->has_size = s->has_size;
        n->parent = s->parent >= 0 ? s->parent + base : -1;
        n->fill = s->fill; n->line = s->line; n->text = s->text;
        doc_set(&n->span_a, s->span_a); doc_set(&n->span_b, s->span_b);
        /* a label that was just the old id follows the new one */
        if (!strcmp(s->label, s->id) && strcmp(n->id, s->id)) doc_set(&n->label, n->id);
    }
    for (int i = 0; i < src->ne; i++) {
        const edge *s = &src->edges[i];
        int k = doc_add_edge(d, s->from + base, s->to + base, s->arrow);
        edge *e = &d->edges[k];
        doc_set(&e->label, s->label); doc_set(&e->head, s->head); doc_set(&e->tail, s->tail);
        e->ortho = s->ortho; e->y = s->y; e->has_y = s->has_y; e->line = s->line;
        doc_set(&e->divider, s->divider);
        for (int v = 0; v < s->nvia; v++) doc_via_insert(e, v, s->via[2 * v], s->via[2 * v + 1]);
        if (s->id[0] && doc_find_edge(d, s->id) < 0) doc_set(&e->id, s->id);
    }
    return base;
}

/* ---- reading -------------------------------------------------------------------- */

typedef struct { char *s; int quoted; } tok;
typedef struct { tok *v; int n, cap; } toks;

static void toks_free(toks *t) { for (int i = 0; i < t->n; i++) free(t->v[i].s); free(t->v); t->v = NULL; t->n = t->cap = 0; }
static void toks_add(toks *t, char *s, int quoted) {
    if (t->n == t->cap) { t->cap = t->cap ? t->cap * 2 : 16; t->v = xrealloc(t->v, sizeof(tok) * (size_t)t->cap); }
    t->v[t->n++] = (tok){ s, quoted };
}

/* Splits one line into words and "quoted strings". A word starting "#"
 * followed by a space (or alone), or "//", ends the line. Returns -1 for
 * an unterminated quote. */
static int tokenize(const char *p, const char *end, toks *t) {
    while (p < end) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) p++;
        if (p >= end) break;
        if (*p == '"') {
            buf b = { 0 };
            p++;
            while (p < end && *p != '"') {
                if (*p == '\\' && p + 1 < end) {
                    p++;
                    buf_putc(&b, *p == 'n' ? '\n' : *p == 't' ? '\t' : *p);
                } else buf_putc(&b, *p);
                p++;
            }
            if (p >= end) { buf_free(&b); return -1; }
            p++;
            toks_add(t, buf_take(&b), 1);
            continue;
        }
        if ((*p == '#' && (p + 1 >= end || p[1] == ' ' || p[1] == '\t')) || (*p == '/' && p + 1 < end && p[1] == '/')) break;
        const char *s = p;
        while (p < end && *p != ' ' && *p != '\t' && *p != '\r') p++;
        toks_add(t, xstrndup(s, (size_t)(p - s)), 0);
    }
    return 0;
}

typedef struct {
    doc   *d;
    char  *err;
    size_t errn, errlen;
    int    problems, line;
    char **parent_ids;       /* per node, while reading */
    char  *made;             /* per node: made by an edge, not yet declared */
    char  *bodied;           /* per node: has had a | line */
    int    cap;
} reader;

static void problem(reader *r, const char *fmt, const char *arg) {
    r->problems++;
    if (!r->err || r->problems > 8) return;
    char msg[300];
    snprintf(msg, sizeof msg, fmt, arg ? arg : "");
    int n = snprintf(r->err + r->errlen, r->errn - r->errlen, "line %d: %s\n", r->line, msg);
    if (n > 0 && r->errlen + (size_t)n < r->errn) r->errlen += (size_t)n;
}

static void reader_grow(reader *r) {
    if (r->d->nn >= r->cap) {
        int cap = r->cap ? r->cap * 2 : 32;
        while (cap < r->d->nn + 1) cap *= 2;
        r->parent_ids = xrealloc(r->parent_ids, sizeof(char *) * (size_t)cap);
        r->made = xrealloc(r->made, (size_t)cap);
        r->bodied = xrealloc(r->bodied, (size_t)cap);
        for (int i = r->cap; i < cap; i++) { r->parent_ids[i] = NULL; r->made[i] = 0; r->bodied[i] = 0; }
        r->cap = cap;
    }
}

static int default_shape(const doc *d) {
    static const struct { const char *kind; int shape; } K[] = {
        { "sequence", SH_LIFELINE }, { "class", SH_CLASS }, { "object", SH_OBJECT }, { "state", SH_STATE },
        { "activity", SH_ACTION }, { "usecase", SH_USECASE }, { "component", SH_COMPONENT },
        { "architecture", SH_COMPONENT }, { "deployment", SH_NODE }, { "package", SH_PACKAGE },
    };
    for (size_t i = 0; i < sizeof K / sizeof K[0]; i++) if (!strcmp(K[i].kind, d->kind)) return K[i].shape;
    return SH_RECT;
}

static int num(reader *r, toks *t, int i, float *out) {
    if (i >= t->n) { problem(r, "a number is missing", NULL); return 0; }
    char *end;
    float v = strtof(t->v[i].s, &end);
    if (*end || end == t->v[i].s || !isfinite(v)) { problem(r, "'%s' isn't a number", t->v[i].s); return 0; }
    *out = v;
    return 1;
}

static const char *str_arg(reader *r, toks *t, int i, const char *key) {
    if (i >= t->n) { problem(r, "'%s' needs a value after it", key); return NULL; }
    return t->v[i].s;
}

static uint32_t color_arg(reader *r, toks *t, int i, const char *key) {
    const char *s = str_arg(r, t, i, key);
    if (!s) return 0;
    uint32_t c = parse_color(s);
    if (!c) problem(r, "'%s' isn't a colour (use #RRGGBB or a name like blue)", s);
    return c;
}

static int node_ref(reader *r, const char *id) {
    int k = doc_find(r->d, id);
    if (k >= 0) return k;
    if (!valid_id(id)) { problem(r, "'%s' isn't a valid id (letters, digits, _ . -)", id); return -1; }
    k = doc_add_node(r->d, id, default_shape(r->d));
    reader_grow(r);
    r->made[k] = 1;
    return k;
}

static void read_node(reader *r, toks *t, const char *id, int shape, int at) {
    if (!valid_id(id)) { problem(r, "'%s' isn't a valid id (letters, digits, _ . -)", id); return; }
    int k = doc_find(r->d, id);
    if (k >= 0 && !r->made[k]) { problem(r, "node '%s' is declared twice; the later one wins", id); }
    if (k < 0) { k = doc_add_node(r->d, id, shape); reader_grow(r); }
    node *n = &r->d->nodes[k];
    if (r->made[k]) {
        r->made[k] = 0;
        n->shape = shape;
        doc_set(&n->label, SHAPES[shape].unlabelled ? "" : n->id);
    }
    n->shape = shape;
    if (at < t->n && t->v[at].quoted) doc_set(&n->label, t->v[at++].s);
    for (int i = at; i < t->n; i++) {
        const char *key = t->v[i].s;
        if (t->v[i].quoted) { problem(r, "unexpected text \"%s\" (the label goes right after the shape)", key); continue; }
        if (!strcmp(key, "at")) {
            if (num(r, t, i + 1, &n->x) && num(r, t, i + 2, &n->y)) n->has_pos = 1;
            i += 2;
        } else if (!strcmp(key, "size")) {
            if (num(r, t, i + 1, &n->w) && num(r, t, i + 2, &n->h)) n->has_size = n->w > 0 && n->h > 0;
            i += 2;
        } else if (!strcmp(key, "in")) {
            const char *p = str_arg(r, t, ++i, key);
            reader_grow(r);
            if (p) { free(r->parent_ids[k]); r->parent_ids[k] = xstrdup(p); }
        } else if (!strcmp(key, "label")) {
            const char *s = str_arg(r, t, ++i, key);
            if (s) doc_set(&n->label, s);
        } else if (!strcmp(key, "stereo")) {
            const char *s = str_arg(r, t, ++i, key);
            if (s) doc_set(&n->stereo, s);
        } else if (!strcmp(key, "span")) {
            const char *a = str_arg(r, t, i + 1, key), *b = a ? str_arg(r, t, i + 2, key) : NULL;
            if (a && b) { doc_set(&n->span_a, a); doc_set(&n->span_b, b); }
            i += 2;
        } else if (!strcmp(key, "fill")) n->fill = color_arg(r, t, ++i, key);
        else if (!strcmp(key, "line")) n->line = color_arg(r, t, ++i, key);
        else if (!strcmp(key, "text")) n->text = color_arg(r, t, ++i, key);
        else problem(r, "unknown node setting '%s' (at, size, in, label, stereo, span, fill, line, text)", key);
    }
}

static int is_number(const char *s) {
    char *end;
    float v = strtof(s, &end);
    return end != s && !*end && isfinite(v);
}

static void read_edge(reader *r, toks *t, int at) {
    if (at + 3 > t->n) { problem(r, "an edge is: edge FROM ARROW TO", NULL); return; }
    int swap = 0, arrow = arrow_in(t->v[at + 1].s, &swap);
    if (arrow < 0) { problem(r, "'%s' isn't an arrow (--, ->, =>, <->, ..>, .., -|>, ..|>, o--, *--)", t->v[at + 1].s); return; }
    int a = node_ref(r, t->v[at].s), b = node_ref(r, t->v[at + 2].s);
    if (a < 0 || b < 0) return;
    if (swap) { int x = a; a = b; b = x; }
    int k = doc_add_edge(r->d, a, b, arrow);
    edge *e = &r->d->edges[k];
    int i = at + 3;
    if (i < t->n && t->v[i].quoted) doc_set(&e->label, t->v[i++].s);
    for (; i < t->n; i++) {
        const char *key = t->v[i].s;
        if (t->v[i].quoted) { problem(r, "unexpected text \"%s\" (the label goes right after the second node)", key); continue; }
        if (!strcmp(key, "label")) { const char *s = str_arg(r, t, ++i, key); if (s) doc_set(&e->label, s); }
        else if (!strcmp(key, "head") || !strcmp(key, "tail")) {
            const char *s = str_arg(r, t, ++i, key);
            /* the words follow the arrow; when the arrow was written backwards, so were they */
            int head = !strcmp(key, "head") ^ swap;
            if (s) doc_set(head ? &e->head : &e->tail, s);
        }
        else if (!strcmp(key, "id")) { const char *s = str_arg(r, t, ++i, key); if (s) doc_set(&e->id, s); }
        else if (!strcmp(key, "else")) { const char *s = str_arg(r, t, ++i, key); if (s) doc_set(&e->divider, s); }
        else if (!strcmp(key, "route")) {
            const char *s = str_arg(r, t, ++i, key);
            if (s && !strcmp(s, "ortho")) e->ortho = 1;
            else if (s && !strcmp(s, "straight")) e->ortho = 0;
            else if (s) problem(r, "route is ortho or straight, not '%s'", s);
        }
        else if (!strcmp(key, "at")) { if (num(r, t, i + 1, &e->y)) e->has_y = 1; i++; }
        else if (!strcmp(key, "line")) e->line = color_arg(r, t, ++i, key);
        else if (!strcmp(key, "via")) {
            /* pairs of numbers, as many as follow */
            int got = 0;
            while (i + 2 < t->n && !t->v[i + 1].quoted && !t->v[i + 2].quoted && is_number(t->v[i + 1].s) && is_number(t->v[i + 2].s)) {
                if (doc_via_insert(e, e->nvia, strtof(t->v[i + 1].s, NULL), strtof(t->v[i + 2].s, NULL)) < 0) problem(r, "an edge has at most 30 bend points", NULL);
                i += 2;
                got = 1;
            }
            if (i + 1 < t->n && !t->v[i + 1].quoted && is_number(t->v[i + 1].s)) {
                problem(r, "bend points come in pairs: via X Y X Y ...", NULL);
                i++;
            } else if (!got) problem(r, "via is followed by bend points: via X Y X Y ...", NULL);
        }
        else problem(r, "unknown edge setting '%s' (label, head, tail, route, via, at, else, line, id)", key);
    }
    if (swap)          /* written backwards: so were its bend points */
        for (int lo = 0, hi = e->nvia - 1; lo < hi; lo++, hi--) {
            float x = e->via[2 * lo], y = e->via[2 * lo + 1];
            e->via[2 * lo] = e->via[2 * hi]; e->via[2 * lo + 1] = e->via[2 * hi + 1];
            e->via[2 * hi] = x; e->via[2 * hi + 1] = y;
        }
}


static void read_body(reader *r, const char *p, const char *end) {
    if (!r->d->nn) { problem(r, "a '|' line must follow a node", NULL); return; }
    int k = r->d->nn - 1;
    node *n = &r->d->nodes[k];
    p++;                                          /* the '|' */
    if (p < end && *p == ' ') p++;
    while (end > p && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) end--;
    buf b = { 0 };
    buf_puts(&b, n->body);
    reader_grow(r);
    if (r->bodied[k]) buf_putc(&b, '\n');
    r->bodied[k] = 1;
    buf_put(&b, p, (size_t)(end - p));
    free(n->body);
    n->body = buf_take(&b);
}

/* the end of a sheet: containers named by `in` are looked up, now that every node is known */
static void finish_sheet(reader *r) {
    doc *d = r->d;
    int line = r->line;
    r->line = 0;
    for (int i = 0; i < d->nn; i++) {
        if (i < r->cap && r->parent_ids[i]) {
            int pk = doc_find(d, r->parent_ids[i]);
            if (pk < 0) problem(r, "'in %s': there's no such node", r->parent_ids[i]);
            else if (doc_is_inside(d, pk, i)) problem(r, "'in %s' would put a node inside itself", r->parent_ids[i]);
            else d->nodes[i].parent = pk;
        }
    }
    for (int i = 0; i < r->cap; i++) free(r->parent_ids[i]);
    free(r->parent_ids); free(r->made); free(r->bodied);
    r->parent_ids = NULL; r->made = r->bodied = NULL; r->cap = 0;
    r->line = line;
}

/* max_sheets 1: doc_parse, which stops at a second sheet */
static int parse(const char *text, doc **docs, int *nd, int max_sheets, char *err, size_t errn) {
    reader r = { .err = err, .errn = errn };
    if (err && errn) err[0] = 0;
    int n = 1;
    r.d = &(*docs)[0];
    reader_grow(&r);
    const char *p = text;
    /* a UTF-8 byte order mark, as Notepad writes */
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p) {
        const char *end = strchr(p, '\n');
        if (!end) end = p + strlen(p);
        r.line++;
        const char *s = p;
        while (s < end && (*s == ' ' || *s == '\t' || *s == '\r')) s++;
        if (s == end || *s == '#' || (s[0] == '/' && s + 1 < end && s[1] == '/')) { p = *end ? end + 1 : end; continue; }
        if (*s == '|') { read_body(&r, s, end); p = *end ? end + 1 : end; continue; }
        toks t = { 0 };
        doc *d = r.d;
        if (tokenize(s, end, &t) < 0) problem(&r, "a quote isn't closed", NULL);
        else if (t.n) {
            const char *w = t.v[0].s;
            int sh, swap;
            if (t.v[0].quoted) problem(&r, "a line can't start with text in quotes", NULL);
            else if (!strcmp(w, "hxuml")) {
                if (t.n > 1 && atoi(t.v[1].s) > 1) problem(&r, "this file is hxuml version %s; this program reads version 1", t.v[1].s);
            } else if (!strcmp(w, "sheet")) {
                /* names the sheet being read if nothing has been drawn on it yet; else starts the next */
                if (t.n < 2) problem(&r, "a sheet needs a name: sheet \"Name\"", NULL);
                else if (!d->sheet[0] && !d->nn && !d->ne) doc_set(&d->sheet, t.v[1].s);
                else if (n >= max_sheets) {
                    problem(&r, "a second sheet (\"%s\"): only the first is read here", t.v[1].s);
                    toks_free(&t);
                    break;
                } else {
                    finish_sheet(&r);
                    *docs = xrealloc(*docs, sizeof(doc) * (size_t)(n + 1));
                    doc_init(&(*docs)[n]);
                    r.d = &(*docs)[n++];
                    reader_grow(&r);
                    doc_set(&r.d->sheet, t.v[1].s);
                    for (int k = 0; k < n - 1; k++)
                        if (!strcmp((*docs)[k].sheet, t.v[1].s)) { problem(&r, "there's already a sheet named \"%s\"", t.v[1].s); break; }
                }
            }
            else if (!strcmp(w, "title")) { if (t.n > 1) doc_set(&d->title, t.v[1].s); }
            else if (!strcmp(w, "diagram")) { if (t.n > 1) doc_set(&d->kind, t.v[1].s); }
            else if (!strcmp(w, "layout")) {
                if (t.n > 1 && !strcmp(t.v[1].s, "right")) d->dir = DIR_RIGHT;
                else if (t.n > 1 && !strcmp(t.v[1].s, "down")) d->dir = DIR_DOWN;
                else problem(&r, "layout is down or right", NULL);
            } else if (!strcmp(w, "node") && t.n >= 3 && !t.v[2].quoted && (sh = shape_by_name(t.v[2].s)) >= 0) {
                read_node(&r, &t, t.v[1].s, sh, 3);
            } else if (!strcmp(w, "node") && t.n >= 3 && !t.v[2].quoted && shape_by_name(t.v[2].s) < 0 &&
                       strcmp(t.v[2].s, "at") && strcmp(t.v[2].s, "size") && strcmp(t.v[2].s, "in") &&
                       strcmp(t.v[2].s, "fill") && strcmp(t.v[2].s, "line") && strcmp(t.v[2].s, "stereo")) {
                problem(&r, "unknown shape '%s'", t.v[2].s);
            } else if (!strcmp(w, "node") && t.n >= 2) {
                read_node(&r, &t, t.v[1].s, SH_NODE, 2);          /* node X ...: a deployment node */
            } else if (!strcmp(w, "edge")) {
                read_edge(&r, &t, 1);
            } else if ((sh = shape_by_name(w)) >= 0 && t.n >= 2) {
                read_node(&r, &t, t.v[1].s, sh, 2);               /* class Order ... */
            } else if (t.n >= 3 && arrow_in(t.v[1].s, &swap) >= 0) {
                read_edge(&r, &t, 0);                             /* A -> B ... */
            } else problem(&r, "don't know what '%s' starts (node, edge, title, diagram, layout, sheet, or |)", w);
        }
        toks_free(&t);
        p = *end ? end + 1 : end;
    }
    finish_sheet(&r);
    *nd = n;
    return r.problems;
}

int doc_parse(doc *d, const char *text, char *err, size_t errn) {
    int n;
    return parse(text, &d, &n, 1, err, errn);
}

int doc_parse_sheets(const char *text, doc **docs, int *n, char *err, size_t errn) {
    *docs = xmalloc(sizeof(doc));
    doc_init(&(*docs)[0]);
    return parse(text, docs, n, 1 << 30, err, errn);
}

int doc_sheet_lookup(const doc *docs, int n, const char *name) {
    for (int k = 0; k < n; k++) if (!strcmp(docs[k].sheet, name)) return k;
    char *e;
    long k = strtol(name, &e, 10);
    if (*name && !*e && k >= 1 && k <= n) return (int)k - 1;
    return -1;
}

/* ---- writing -------------------------------------------------------------------- */

static void put_str(buf *b, const char *s) {
    buf_putc(b, '"');
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') { buf_putc(b, '\\'); buf_putc(b, *s); }
        else if (*s == '\n') buf_puts(b, "\\n");
        else if (*s == '\t') buf_puts(b, "\\t");
        else buf_putc(b, *s);
    }
    buf_putc(b, '"');
}

static void put_color(buf *b, const char *key, uint32_t c) {
    if (!c) return;
    if ((c >> 24) == 0xFF) buf_printf(b, " %s #%06X", key, (unsigned)(c & 0xFFFFFF));
    else buf_printf(b, " %s #%08X", key, (unsigned)c);
}

static void put_num(buf *b, float v) {
    float r = roundf(v);
    if (fabsf(v - r) < 0.05f) buf_printf(b, " %d", (int)r);
    else buf_printf(b, " %.1f", (double)v);
}

static void write_doc(buf *b, const doc *d, const char *sel);

char *doc_write(const doc *d, const char *sel) {
    buf b = { 0 };
    buf_puts(&b, "hxuml 1\n");
    if (d->sheet[0] && !sel) { buf_puts(&b, "sheet "); put_str(&b, d->sheet); buf_putc(&b, '\n'); }
    write_doc(&b, d, sel);
    return buf_take(&b);
}

/* one sheet is written as doc_write writes it; several each start with a sheet line,
   and one without a name is given its number */
char *doc_write_sheets(const doc *const *docs, int n) {
    if (n == 1) return doc_write(docs[0], NULL);
    buf b = { 0 };
    buf_puts(&b, "hxuml 1\n");
    for (int k = 0; k < n; k++) {
        buf_puts(&b, k ? "\n\nsheet " : "\nsheet ");
        if (docs[k]->sheet[0]) put_str(&b, docs[k]->sheet);
        else buf_printf(&b, "\"Sheet %d\"", k + 1);
        buf_putc(&b, '\n');
        write_doc(&b, docs[k], NULL);
    }
    return buf_take(&b);
}

static void write_doc(buf *bp, const doc *d, const char *sel) {
    buf b = *bp;
    if (d->title[0]) { buf_puts(&b, "title "); put_str(&b, d->title); buf_putc(&b, '\n'); }
    if (d->kind[0]) buf_printf(&b, "diagram %s\n", d->kind);
    if (d->dir == DIR_RIGHT) buf_puts(&b, "layout right\n");
    buf_putc(&b, '\n');
    for (int i = 0; i < d->nn; i++) {
        if (sel && !sel[i]) continue;
        const node *n = &d->nodes[i];
        buf_printf(&b, "node %s %s", n->id, SHAPES[n->shape].name);
        const char *def = SHAPES[n->shape].unlabelled ? "" : n->id;
        if (strcmp(n->label, def)) { buf_putc(&b, ' '); put_str(&b, n->label); }
        if (n->stereo[0]) { buf_puts(&b, " stereo "); put_str(&b, n->stereo); }
        if (n->has_pos) { buf_puts(&b, " at"); put_num(&b, n->x); put_num(&b, n->y); }
        if (n->has_size) { buf_puts(&b, " size"); put_num(&b, n->w); put_num(&b, n->h); }
        if (n->parent >= 0 && (!sel || sel[n->parent])) buf_printf(&b, " in %s", d->nodes[n->parent].id);
        if (n->span_a[0]) buf_printf(&b, " span %s %s", n->span_a, n->span_b);
        put_color(&b, "fill", n->fill);
        put_color(&b, "line", n->line);
        put_color(&b, "text", n->text);
        buf_putc(&b, '\n');
        if (n->body[0] || strchr(n->body, '\n')) {
            const char *p = n->body;
            for (;;) {
                const char *e = strchr(p, '\n');
                size_t len = e ? (size_t)(e - p) : strlen(p);
                if (len == 2 && p[0] == '-' && p[1] == '-') buf_puts(&b, "|--\n");
                else { buf_puts(&b, len ? "| " : "|"); buf_put(&b, p, len); buf_putc(&b, '\n'); }
                if (!e) break;
                p = e + 1;
            }
        }
    }
    int any = 0;
    for (int i = 0; i < d->ne; i++) {
        const edge *e = &d->edges[i];
        if (sel && (!sel[e->from] || !sel[e->to])) continue;
        if (!any++) buf_putc(&b, '\n');
        buf_printf(&b, "edge %s %s %s", d->nodes[e->from].id, ARROW_TOKEN[e->arrow], d->nodes[e->to].id);
        if (e->label[0]) { buf_putc(&b, ' '); put_str(&b, e->label); }
        if (e->tail[0]) { buf_puts(&b, " tail "); put_str(&b, e->tail); }
        if (e->head[0]) { buf_puts(&b, " head "); put_str(&b, e->head); }
        if (e->ortho) buf_puts(&b, " route ortho");
        if (e->nvia) { buf_puts(&b, " via"); for (int k = 0; k < e->nvia; k++) { put_num(&b, e->via[2 * k]); put_num(&b, e->via[2 * k + 1]); } }
        if (e->has_y) { buf_puts(&b, " at"); put_num(&b, e->y); }
        if (e->divider[0]) { buf_puts(&b, " else "); put_str(&b, e->divider); }
        put_color(&b, "line", e->line);
        if (e->id[0]) buf_printf(&b, " id %s", e->id);
        buf_putc(&b, '\n');
    }
    *bp = b;
}
