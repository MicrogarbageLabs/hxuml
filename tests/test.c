/* tests/test.c -- the format, the model, layout and export, without a window.
 *
 * hxtests (hxci's harness, include/hxtests.h in ../hxci): each HXTEST is a
 * test hxci can run on its own, in parallel, and cache. The binary also runs
 * by itself, every test in one process: build/tests/run_tests_hxuml [name...].
 * Paths are relative to the repository root, where hxci.toml is: hxci runs
 * tests from there, and so does make test. */
#include "doc.h"
#include "diagram.h"
#include "export.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HXTESTS_IMPLEMENTATION
#define HXTESTS_SUITE "hxuml"
#include "hxtests.h"

static painter M;     /* measuring only: no fonts, so text has no width */

static int parse(doc *d, const char *text, char *err) {
    doc_init(d);
    return doc_parse(d, text, err, 1024);
}

/* ---- the format ---------------------------------------------------------------------------------- */

HXTEST(roundtrip) {
    const char *src =
        "hxuml 1\n"
        "title \"A \\\"quoted\\\" title\"\n"
        "diagram class\n"
        "layout right\n"
        "\n"
        "node A class \"Alpha\" stereo \"entity\" at 10 20 size 150 90 fill #FFEEDD\n"
        "| - x: int\n"
        "|\n"
        "|--\n"
        "| + f()\n"
        "node P package at 0 0 size 400 300\n"
        "node B interface in P line #112233 text #445566\n"
        "node S start\n"
        "\n"
        "edge A ..|> B \"implements\" tail \"1\" head \"*\" route ortho line #FF0000 id e1\n"
        "edge S -> A at 120 else \"[x]\"\n";
    doc d;
    char err[1024];
    HXREQUIRE_EQ_INT(parse(&d, src, err), 0);
    HXREQUIRE_EQ_INT(d.nn, 4);
    HXREQUIRE_EQ_INT(d.ne, 2);
    HXCHECK_EQ_STR(d.title, "A \"quoted\" title");
    HXCHECK_EQ_INT(d.dir, DIR_RIGHT);
    HXCHECK_EQ_STR(d.nodes[0].body, "- x: int\n\n--\n+ f()");
    HXCHECK(d.nodes[0].has_size && d.nodes[0].w == 150);
    HXCHECK_EQ_UINT(d.nodes[0].fill, 0xFFFFEEDDu);
    HXCHECK_EQ_INT(d.nodes[2].parent, 1);
    HXCHECK_EQ_STR(d.nodes[3].label, "");                 /* start shapes have no label unless given */
    HXCHECK(d.edges[0].arrow == AR_REALIZE && d.edges[0].ortho);
    HXCHECK_EQ_STR(d.edges[0].tail, "1");
    HXCHECK_EQ_STR(d.edges[0].head, "*");
    HXCHECK(d.edges[1].has_y && d.edges[1].y == 120);
    HXCHECK_EQ_STR(d.edges[1].divider, "[x]");
    char *w1 = doc_write(&d, NULL);
    doc d2;
    HXCHECK_EQ_INT(parse(&d2, w1, err), 0);
    char *w2 = doc_write(&d2, NULL);
    HXCHECK_EQ_STR(w1, w2);                               /* written, read and written again: the same */
    free(w1); free(w2);
    doc_free(&d); doc_free(&d2);
}

/* shorthand, PlantUML-style arrows, nodes made by edges, a BOM and CRLF line ends */
HXTEST(lenient) {
    doc d;
    char err[1024];
    const char *src = "\xEF\xBB\xBF" "diagram class\r\n"
                      "class Animal\r\n"
                      "Animal <|-- Dog\r\n"
                      "Dog --> Bone \"chews\" head \"*\"\r\n"
                      "node Web \"Web server\"\r\n"
                      "node Db database # a comment\r\n"
                      "// another comment\r\n";
    HXCHECK_EQ_INT(parse(&d, src, err), 0);
    if (err[0]) hxtests_note("%s", err);
    HXREQUIRE_EQ_INT(d.nn, 5);
    int dog = doc_find(&d, "Dog"), animal = doc_find(&d, "Animal"), bone = doc_find(&d, "Bone");
    HXREQUIRE(dog >= 0 && animal >= 0 && bone >= 0);
    HXCHECK(d.edges[0].from == dog && d.edges[0].to == animal && d.edges[0].arrow == AR_INHERIT);
    HXCHECK_EQ_INT(d.nodes[dog].shape, SH_CLASS);         /* made by an edge: the diagram's kind decides */
    HXCHECK_EQ_INT(d.edges[1].arrow, AR_NAV);
    HXCHECK_EQ_STR(d.edges[1].head, "*");
    int web = doc_find(&d, "Web");
    HXREQUIRE(web >= 0);
    HXCHECK_EQ_INT(d.nodes[web].shape, SH_NODE);
    HXCHECK_EQ_STR(d.nodes[web].label, "Web server");
    HXREQUIRE(doc_find(&d, "Db") >= 0);
    HXCHECK_EQ_INT(d.nodes[doc_find(&d, "Db")].shape, SH_DATABASE);
    doc_free(&d);
}

/* a node first made by an edge, then declared, takes the declared shape */
HXTEST(declared_after_edge) {
    doc d;
    char err[1024];
    HXCHECK_EQ_INT(parse(&d, "A -> B\nnode B database \"Store\"\n", err), 0);
    int b = doc_find(&d, "B");
    HXREQUIRE(b >= 0);
    HXCHECK_EQ_INT(d.nodes[b].shape, SH_DATABASE);
    HXCHECK_EQ_STR(d.nodes[b].label, "Store");
    doc_free(&d);
}

/* swapped arrows swap head and tail with them */
HXTEST(swapped_arrows) {
    doc d;
    char err[1024];
    HXCHECK_EQ_INT(parse(&d, "A <-- B head \"h\" tail \"t\"\n", err), 0);
    HXREQUIRE_EQ_INT(d.ne, 1);
    HXCHECK_EQ_INT(d.edges[0].from, doc_find(&d, "B"));
    HXCHECK_EQ_STR(d.edges[0].tail, "h");
    HXCHECK_EQ_STR(d.edges[0].head, "t");
    doc_free(&d);
}

HXTEST(errors) {
    doc d;
    char err[1024];
    int n = parse(&d, "node A class\nwhat is this\nnode B class fill notacolour\nnode C class \"open\n| body\nedge A -> \n", err);
    HXCHECK_EQ_INT(n, 4);
    HXCHECK(strstr(err, "line 2:") != NULL);
    HXCHECK(strstr(err, "line 3:") && strstr(err, "colour"));
    HXCHECK(strstr(err, "line 4:") && strstr(err, "quote"));
    HXCHECK(strstr(err, "line 6:") != NULL);
    HXREQUIRE_EQ_INT(d.nn, 2);                            /* what parsed is kept */
    HXCHECK_EQ_STR(d.nodes[1].body, "body");
    doc_free(&d);
    HXCHECK(parse(&d, "hxuml 2\n", err) == 1 && strstr(err, "version"));
    doc_free(&d);
    HXCHECK_EQ_INT(parse(&d, "node A class in Nowhere\n", err), 1);
    doc_free(&d);
    HXCHECK_EQ_INT(parse(&d, "node A package in B\nnode B package in A\n", err), 1);   /* a loop */
    doc_free(&d);
    HXCHECK_EQ_INT(parse(&d, "node bad!id class\n", err), 1);
    doc_free(&d);
}

/* ---- sheets ------------------------------------------------------------------------------------ */

static void free_sheets(doc *docs, int n) { for (int k = 0; k < n; k++) doc_free(&docs[k]); free(docs); }

HXTEST(sheets) {
    const char *src =
        "hxuml 1\n"
        "title \"Shop\"\n"                       /* before the first sheet line: the first sheet's */
        "sheet \"Classes\"\n"
        "diagram class\n"
        "A -|> B\n"
        "\n"
        "sheet \"Order flow\"\n"
        "diagram state\n"
        "A -> B \"go\"\n";                       /* the same IDs: each sheet has its own */
    doc *docs;
    int n;
    char err[1024];
    HXREQUIRE_EQ_INT(doc_parse_sheets(src, &docs, &n, err, sizeof err), 0);
    HXREQUIRE_EQ_INT(n, 2);
    HXCHECK_EQ_STR(docs[0].sheet, "Classes");
    HXCHECK_EQ_STR(docs[0].title, "Shop");
    HXCHECK_EQ_STR(docs[0].kind, "class");
    HXCHECK_EQ_INT(docs[0].nodes[0].shape, SH_CLASS);
    HXCHECK_EQ_STR(docs[1].sheet, "Order flow");
    HXCHECK_EQ_STR(docs[1].title, "");
    HXCHECK_EQ_INT(docs[1].nodes[0].shape, SH_STATE);
    HXCHECK_EQ_STR(docs[1].edges[0].label, "go");
    HXCHECK_EQ_INT(doc_sheet_lookup(docs, n, "Order flow"), 1);
    HXCHECK_EQ_INT(doc_sheet_lookup(docs, n, "1"), 0);
    HXCHECK_EQ_INT(doc_sheet_lookup(docs, n, "3"), -1);

    /* written and read again, the same */
    const doc *all[2] = { &docs[0], &docs[1] };
    char *once = doc_write_sheets(all, 2);
    doc *again;
    int n2;
    HXREQUIRE_EQ_INT(doc_parse_sheets(once, &again, &n2, err, sizeof err), 0);
    HXREQUIRE_EQ_INT(n2, 2);
    const doc *all2[2] = { &again[0], &again[1] };
    char *twice = doc_write_sheets(all2, 2);
    HXCHECK_EQ_STR(once, twice);
    free(once); free(twice);
    free_sheets(again, n2);

    /* doc_parse reads the first sheet and says there is another */
    doc d;
    doc_init(&d);
    HXCHECK_EQ_INT(doc_parse(&d, src, err, sizeof err), 1);
    HXCHECK(strstr(err, "line 7:") && strstr(err, "second sheet"));
    HXCHECK_EQ_INT(d.nn, 2);
    doc_free(&d);
    free_sheets(docs, n);
}

HXTEST(sheets_edges) {
    doc *docs;
    int n;
    char err[1024];
    /* no sheet line: one sheet, written as before */
    HXREQUIRE_EQ_INT(doc_parse_sheets("A -> B\n", &docs, &n, err, sizeof err), 0);
    HXCHECK_EQ_INT(n, 1);
    HXCHECK_EQ_STR(docs[0].sheet, "");
    char *t = doc_write_sheets((const doc *[]){ &docs[0] }, 1);
    HXCHECK(strstr(t, "sheet") == NULL);
    free(t);
    free_sheets(docs, n);

    /* content before the first sheet line makes an unnamed first sheet, written with its number */
    HXREQUIRE_EQ_INT(doc_parse_sheets("A -> B\nsheet \"Two\"\nC -> D\n", &docs, &n, err, sizeof err), 0);
    HXREQUIRE_EQ_INT(n, 2);
    t = doc_write_sheets((const doc *[]){ &docs[0], &docs[1] }, 2);
    HXCHECK(strstr(t, "sheet \"Sheet 1\"\n") != NULL);
    free(t);
    free_sheets(docs, n);

    /* problems in a later sheet keep the file's line numbers; names must differ */
    HXCHECK_EQ_INT(doc_parse_sheets("sheet \"A\"\nX -> Y\nsheet \"B\"\nnode Q class in Nowhere\nwhat\nsheet \"A\"\nZ -> W\nsheet\n",
                                    &docs, &n, err, sizeof err), 4);
    HXCHECK(strstr(err, "line 5:") != NULL);
    HXCHECK(strstr(err, "Nowhere") != NULL);
    HXCHECK(strstr(err, "line 6:") && strstr(err, "already a sheet"));
    HXCHECK(strstr(err, "line 8:") && strstr(err, "needs a name"));
    HXCHECK_EQ_INT(n, 3);
    free_sheets(docs, n);
}

/* ---- the model ----------------------------------------------------------------------------------- */

HXTEST(model) {
    doc d;
    char err[1024];
    parse(&d, "node P package\nnode A class in P\nnode B class in P\nnode C class\nA -> B\nB -> C\nC -> A\n", err);
    doc_del_node(&d, 0);                                  /* the package: its children move up */
    HXCHECK(d.nn == 3 && d.nodes[0].parent == -1 && d.nodes[1].parent == -1);
    HXCHECK(d.ne == 3 && d.edges[0].from == 0 && d.edges[0].to == 1);
    doc_del_node(&d, 1);                                  /* B, and its two edges */
    HXCHECK(d.nn == 2 && d.ne == 1 && d.edges[0].from == 1 && d.edges[0].to == 0);
    char *id = doc_unique_id(&d, "A");
    HXCHECK_EQ_STR(id, "A2");
    free(id);
    id = doc_unique_id(&d, "Order service");
    HXCHECK_EQ_STR(id, "Order_service");
    free(id);
    doc src;
    parse(&src, "node A class\nnode Z class\nA -> Z\n", err);
    int first = doc_merge(&d, &src);
    HXCHECK_EQ_INT(first, 2);
    HXREQUIRE_EQ_INT(d.nn, 4);
    HXCHECK_EQ_STR(d.nodes[2].id, "A2");
    HXCHECK_EQ_STR(d.nodes[2].label, "A2");
    HXCHECK(d.edges[1].from == 2 && d.edges[1].to == 3);
    doc_free(&src);
    /* writing a selection: only edges inside it, no "in" to a parent left out */
    char sel[4] = { 0, 0, 1, 1 };
    char *w = doc_write(&d, sel);
    HXCHECK(strstr(w, "node A2") && strstr(w, "node Z") && !strstr(w, "node C") && strstr(w, "edge A2 -> Z"));
    free(w);
    doc_free(&d);
}

/* ---- layout and export, on every example -------------------------------------------------------- */

static int overlap(const node *a, const node *b) {
    return a->x < b->x + b->w - 0.5f && b->x < a->x + a->w - 0.5f && a->y < b->y + b->h - 0.5f && b->y < a->y + a->h - 0.5f;
}

/* placed, inside its container, not over a sibling; messages top to bottom */
static void check_layout(const char *name, doc *d) {
    int bad = 0;
    for (int i = 0; i < d->nn; i++) {
        const node *n = &d->nodes[i];
        if (!n->has_pos || !(n->w > 0) || !(n->h > 0) || !isfinite(n->x) || !isfinite(n->y)) {
            hxtests_note("%s: %s has no proper place or size", name, n->id);
            bad++;
        }
        if (n->parent >= 0) {
            const node *p = &d->nodes[n->parent];
            if (n->x < p->x || n->y < p->y || n->x + n->w > p->x + p->w + 0.5f || n->y + n->h > p->y + p->h + 0.5f) {
                hxtests_note("%s: %s isn't inside %s", name, n->id, p->id);
                bad++;
            }
        }
        for (int k = i + 1; k < d->nn; k++) {               /* frames over messages may overlap */
            const node *o = &d->nodes[k];
            if (o->parent != n->parent || dia_is_span_frame(d, i) || dia_is_span_frame(d, k)) continue;
            if (overlap(n, o)) { hxtests_note("%s: %s overlaps %s", name, n->id, o->id); bad++; }
        }
    }
    float last = -1e9f;
    for (int e = 0; e < d->ne; e++) {
        if (!dia_is_message(d, e)) continue;
        if (!(d->edges[e].y > last)) { hxtests_note("%s: message %d is not below the one before", name, e); bad++; }
        last = d->edges[e].y;
    }
    HXCHECK_EQ_INT(bad, 0);
}

static void check_example(const char *name) {
    char *path = xprintf("examples/%s.hxuml", name);
    char *text = read_file(path, NULL);
    if (!text) hxtests_note("can't read %s (tests run from the repository root)", path);
    HXREQUIRE(text != NULL);
    doc d;
    char err[1024];
    int problems = parse(&d, text, err);
    if (problems) hxtests_note("%s: %s", path, err);
    HXCHECK_EQ_INT(problems, 0);
    dia_update(&d, &M);
    check_layout(path, &d);
    /* a second update changes nothing: layout is stable */
    char *w1 = doc_write(&d, NULL);
    dia_update(&d, &M);
    char *w2 = doc_write(&d, NULL);
    HXCHECK_EQ_STR(w1, w2);
    /* and what's written reads back to the same picture */
    doc d2;
    HXCHECK_EQ_INT(parse(&d2, w1, err), 0);
    dia_update(&d2, &M);
    char *w3 = doc_write(&d2, NULL);
    HXCHECK_EQ_STR(w1, w3);
    /* the SVG has every plain label */
    char *svg = svg_string(&d, NULL);
    HXCHECK(strstr(svg, "<svg") && strstr(svg, "</svg>"));
    for (int k = 0; k < d.nn; k++) {
        const char *l = d.nodes[k].label;
        if (l[0] && !strchr(l, '<') && !strchr(l, '&') && !strchr(l, '\n') && !strstr(svg, l)) {
            hxtests_note("%s: no \"%s\" in the SVG", path, l);
            HXCHECK(strstr(svg, l) != NULL);
        }
    }
    /* laying it all out again from scratch also gives a clean picture */
    dia_relayout(&d, &M);
    check_layout(path, &d);
    free(svg); free(w1); free(w2); free(w3); free(text); free(path);
    doc_free(&d); doc_free(&d2);
}

/* One test per example, so they run side by side and fail on their own. They
 * lean on reading and writing, so they wait for roundtrip; .inputs makes a
 * change to the example itself run the test again. */
#define EXAMPLE(n) \
    HXTEST(example_##n, .deps = { "roundtrip" }, .inputs = { "examples/" #n ".hxuml" }) { check_example(#n); }
EXAMPLE(class)
EXAMPLE(sequence)
EXAMPLE(state)
EXAMPLE(activity)
EXAMPLE(usecase)
EXAMPLE(architecture)
EXAMPLE(deployment)

HXTEST(hit_testing) {
    doc d;
    char err[1024];
    parse(&d, "node A class at 0 0 size 100 50\nnode B class at 300 0 size 100 50\nA -> B\nnode F frame at -50 -50 size 600 200\n", err);
    dia_update(&d, &M);
    HXCHECK_EQ_INT(dia_node_at(&d, 50, 25), 0);
    HXCHECK_EQ_INT(dia_node_at(&d, 350, 25), 1);
    HXCHECK_EQ_INT(dia_node_at(&d, 200, 100), -1);        /* inside a frame, away from its edge: the canvas */
    HXCHECK_EQ_INT(dia_node_at(&d, -48, 60), 2);
    HXCHECK_EQ_INT(dia_edge_at(&d, 200, 25, 4), 0);
    HXCHECK_EQ_INT(dia_edge_at(&d, 200, 60, 4), -1);
    doc_free(&d);
}

/* activation bars show in where messages meet the lifelines: at a bar's edge, 5 from the middle,
   or at the lifeline itself */
static float msg_x(const doc *d, int e, int end) {
    float xy[DIA_PATH_MAX];
    dia_edge_path(d, e, xy, DIA_PATH_MAX);
    return end ? xy[2] : xy[0];
}

HXTEST(activation_bars) {
    doc d;
    char err[1024];
    HXREQUIRE_EQ_INT(parse(&d,
        "diagram sequence\n"
        "node A lifeline at 0 0 size 100 40\n"
        "node B lifeline at 200 0 size 100 40\n"
        "node C lifeline at 400 0 size 100 40\n"
        "A => B \"call\"\n"                 /* 0: B's bar starts */
        "B => C \"deeper\"\n"               /* 1: C's starts */
        "C ..> B \"back\"\n"                /* 2: ends C's */
        "B ..> A \"done\"\n"                /* 3: ends B's */
        "C ..> A \"stray\"\n"               /* 4: no bar: from the lifeline */
        "A => B \"again\" id m5\n"          /* 5 */
        "B ..> A \"yes\" id m6\n"           /* 6: ends B's ... */
        "B ..> A \"no\" id m7 else \"[no]\"\n"   /* 7: ... which the else opens again: ends it here */
        "node F frame \"alt [yes]\" span m5 m7\n", err), 0);
    dia_update(&d, &M);
    HXCHECK(fabsf(msg_x(&d, 0, 0) - 50) < 0.1f);    /* A isn't active: its lifeline */
    HXCHECK(fabsf(msg_x(&d, 0, 1) - 245) < 0.1f);   /* B's bar's left edge */
    HXCHECK(fabsf(msg_x(&d, 1, 0) - 255) < 0.1f);   /* leaves from its right edge */
    HXCHECK(fabsf(msg_x(&d, 1, 1) - 445) < 0.1f);
    HXCHECK(fabsf(msg_x(&d, 2, 0) - 445) < 0.1f);   /* the reply leaves C's bar as it ends */
    HXCHECK(fabsf(msg_x(&d, 3, 0) - 245) < 0.1f);
    HXCHECK(fabsf(msg_x(&d, 4, 0) - 450) < 0.1f);   /* no bar */
    HXCHECK(fabsf(msg_x(&d, 7, 0) - 245) < 0.1f);   /* the else branch's reply still has B's bar */
    doc_free(&d);

    /* a self-call stacks a bar half a bar to the right */
    HXREQUIRE_EQ_INT(parse(&d, "diagram sequence\nnode A lifeline at 0 0 size 100 40\nnode B lifeline at 200 0 size 100 40\n"
                               "A => B\nB -> B \"self\"\n", err), 0);
    dia_update(&d, &M);
    float xy[DIA_PATH_MAX];
    HXREQUIRE_EQ_INT(dia_edge_path(&d, 1, xy, DIA_PATH_MAX), 4);
    HXCHECK(fabsf(xy[0] - 255) < 0.1f);              /* out of the bar under it */
    HXCHECK(fabsf(xy[6] - 260) < 0.1f);              /* back into the stacked one */
    doc_free(&d);
}

HXTEST(bend_points) {
    doc d;
    char err[1024];
    HXREQUIRE_EQ_INT(parse(&d,
        "node A rect at 0 0 size 100 40\n"
        "node B rect at 300 200 size 100 40\n"
        "edge A -> B \"x\" via 200 20 200.5 120\n"
        "edge B <- A route ortho via 150 220\n", err), 0);     /* written backwards: so are its bends */
    HXREQUIRE_EQ_INT(d.edges[0].nvia, 2);
    HXCHECK(fabsf(d.edges[0].via[3] - 120) < 0.01f);
    HXCHECK(fabsf(d.edges[0].via[2] - 200.5f) < 0.01f);
    HXCHECK_EQ_INT(d.edges[1].from, 0);
    char *t = doc_write(&d, NULL);
    HXCHECK(strstr(t, "edge A -> B \"x\" via 200 20 200.5 120\n") != NULL);
    HXCHECK(strstr(t, "edge A -> B route ortho via 150 220\n") != NULL);
    free(t);

    /* the route goes through them, from the edges of the nodes */
    dia_update(&d, &M);
    float xy[DIA_PATH_MAX];
    HXREQUIRE_EQ_INT(dia_edge_path(&d, 0, xy, DIA_PATH_MAX), 4);
    HXCHECK(fabsf(xy[0] - 100) < 0.1f && fabsf(xy[1] - 20) < 0.1f);    /* A's right side, level with the first bend */
    HXCHECK(fabsf(xy[2] - 200) < 0.1f && fabsf(xy[3] - 20) < 0.1f);
    HXCHECK(fabsf(xy[5] - 120) < 0.1f);
    HXCHECK(fabsf(xy[7] - 200) < 0.1f);                                 /* B's top */
    /* at right angles: corners are added between the bends */
    int n = dia_edge_path(&d, 1, xy, DIA_PATH_MAX);
    HXREQUIRE_EQ_INT(n, 4);
    for (int k = 1; k < n; k++) HXCHECK(fabsf(xy[2 * k] - xy[2 * k - 2]) < 0.1f || fabsf(xy[2 * k + 1] - xy[2 * k - 1]) < 0.1f);

    /* copied with the nodes; gone when everything is laid out again */
    doc c;
    doc_init(&c);
    doc_merge(&c, &d);
    HXCHECK_EQ_INT(c.edges[0].nvia, 2);
    doc_free(&c);
    dia_relayout(&d, &M);
    HXCHECK_EQ_INT(d.edges[0].nvia, 0);
    doc_free(&d);

    HXCHECK_EQ_INT(parse(&d, "A -> B via 10\n", err), 1);
    HXCHECK(strstr(err, "bend points") != NULL);
    doc_free(&d);
}

HXTEST(png) {
    uint32_t px[6] = { 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0x80FFFFFFu, 0, 0xFF123456u };
    size_t n;
    unsigned char *p = png_encode(px, 3, 2, &n);
    HXREQUIRE(n > 57);
    HXCHECK_EQ_MEM(p, "\x89PNG\r\n\x1a\n", 8);
    HXCHECK_EQ_MEM(p + 12, "IHDR", 4);
    HXCHECK_EQ_MEM(p + n - 8, "IEND", 4);
    free(p);
    /* a big flat image compresses well */
    uint32_t *big = xmalloc(sizeof(uint32_t) * 400 * 300);
    for (int i = 0; i < 400 * 300; i++) big[i] = 0xFFFFFFFFu;
    p = png_encode(big, 400, 300, &n);
    HXCHECK(n < 20000);
    free(p);
    free(big);
}

HXTESTS_MAIN()
