/* tests/test.c -- the format, the model, layout and export, without a window. */
#include "doc.h"
#include "diagram.h"
#include "export.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failed;
#define CHECK(c) do { checks++; if (!(c)) { failed++; fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static painter M;     /* measuring only */

static int parse(doc *d, const char *text, char *err) {
    doc_init(d);
    return doc_parse(d, text, err, 1024);
}

static void test_roundtrip(void) {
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
    CHECK(parse(&d, src, err) == 0);
    CHECK(d.nn == 4 && d.ne == 2);
    CHECK(!strcmp(d.title, "A \"quoted\" title"));
    CHECK(d.dir == DIR_RIGHT);
    CHECK(!strcmp(d.nodes[0].body, "- x: int\n\n--\n+ f()"));
    CHECK(d.nodes[0].has_size && d.nodes[0].w == 150);
    CHECK(d.nodes[0].fill == 0xFFFFEEDDu);
    CHECK(d.nodes[2].parent == 1);
    CHECK(!strcmp(d.nodes[3].label, ""));               /* start shapes have no label unless given */
    CHECK(d.edges[0].arrow == AR_REALIZE && d.edges[0].ortho);
    CHECK(!strcmp(d.edges[0].tail, "1") && !strcmp(d.edges[0].head, "*"));
    CHECK(d.edges[1].has_y && d.edges[1].y == 120 && !strcmp(d.edges[1].divider, "[x]"));
    char *w1 = doc_write(&d, NULL);
    doc d2;
    CHECK(parse(&d2, w1, err) == 0);
    char *w2 = doc_write(&d2, NULL);
    CHECK(!strcmp(w1, w2));
    if (strcmp(w1, w2)) fprintf(stderr, "--- first\n%s--- second\n%s", w1, w2);
    free(w1); free(w2);
    doc_free(&d); doc_free(&d2);
}

static void test_lenient(void) {
    doc d;
    char err[1024];
    /* shorthand, PlantUML-style arrows, nodes made by edges, a BOM and CRLF line ends */
    const char *src = "\xEF\xBB\xBF" "diagram class\r\n"
                      "class Animal\r\n"
                      "Animal <|-- Dog\r\n"
                      "Dog --> Bone \"chews\" head \"*\"\r\n"
                      "node Web \"Web server\"\r\n"
                      "node Db database # a comment\r\n"
                      "// another comment\r\n";
    CHECK(parse(&d, src, err) == 0);
    if (strlen(err)) fprintf(stderr, "%s", err);
    CHECK(d.nn == 5);
    int dog = doc_find(&d, "Dog"), animal = doc_find(&d, "Animal"), bone = doc_find(&d, "Bone");
    CHECK(dog >= 0 && animal >= 0 && bone >= 0);
    CHECK(d.edges[0].from == dog && d.edges[0].to == animal && d.edges[0].arrow == AR_INHERIT);
    CHECK(d.nodes[dog].shape == SH_CLASS);                 /* made by an edge: the diagram's kind decides */
    CHECK(d.edges[1].arrow == AR_NAV && !strcmp(d.edges[1].head, "*"));
    int web = doc_find(&d, "Web");
    CHECK(web >= 0 && d.nodes[web].shape == SH_NODE && !strcmp(d.nodes[web].label, "Web server"));
    CHECK(doc_find(&d, "Db") >= 0 && d.nodes[doc_find(&d, "Db")].shape == SH_DATABASE);
    doc_free(&d);

    /* a node first made by an edge, then declared, takes the declared shape */
    CHECK(parse(&d, "A -> B\nnode B database \"Store\"\n", err) == 0);
    CHECK(d.nodes[doc_find(&d, "B")].shape == SH_DATABASE);
    CHECK(!strcmp(d.nodes[doc_find(&d, "B")].label, "Store"));
    doc_free(&d);

    /* swapped arrows swap head and tail with them */
    CHECK(parse(&d, "A <-- B head \"h\" tail \"t\"\n", err) == 0);
    CHECK(d.edges[0].from == doc_find(&d, "B") && !strcmp(d.edges[0].tail, "h") && !strcmp(d.edges[0].head, "t"));
    doc_free(&d);
}

static void test_errors(void) {
    doc d;
    char err[1024];
    int n = parse(&d, "node A class\nwhat is this\nnode B class fill notacolour\nnode C class \"open\n| body\nedge A -> \n", err);
    CHECK(n == 4);
    CHECK(strstr(err, "line 2:") != NULL);
    CHECK(strstr(err, "line 3:") && strstr(err, "colour"));
    CHECK(strstr(err, "line 4:") && strstr(err, "quote"));
    CHECK(strstr(err, "line 6:") != NULL);
    CHECK(d.nn == 2);                                     /* what parsed is kept */
    CHECK(!strcmp(d.nodes[1].body, "body"));
    doc_free(&d);
    CHECK(parse(&d, "hxuml 2\n", err) == 1 && strstr(err, "version"));
    doc_free(&d);
    CHECK(parse(&d, "node A class in Nowhere\n", err) == 1);
    doc_free(&d);
    CHECK(parse(&d, "node A package in B\nnode B package in A\n", err) == 1);   /* a loop */
    doc_free(&d);
    CHECK(parse(&d, "node bad!id class\n", err) == 1);
    doc_free(&d);
}

static void test_model(void) {
    doc d;
    char err[1024];
    parse(&d, "node P package\nnode A class in P\nnode B class in P\nnode C class\nA -> B\nB -> C\nC -> A\n", err);
    doc_del_node(&d, 0);                                  /* the package: its children move up */
    CHECK(d.nn == 3 && d.nodes[0].parent == -1 && d.nodes[1].parent == -1);
    CHECK(d.ne == 3 && d.edges[0].from == 0 && d.edges[0].to == 1);
    doc_del_node(&d, 1);                                  /* B, and its two edges */
    CHECK(d.nn == 2 && d.ne == 1 && d.edges[0].from == 1 && d.edges[0].to == 0);
    char *id = doc_unique_id(&d, "A");
    CHECK(!strcmp(id, "A2"));
    free(id);
    id = doc_unique_id(&d, "Order service");
    CHECK(!strcmp(id, "Order_service"));
    free(id);
    doc src;
    parse(&src, "node A class\nnode Z class\nA -> Z\n", err);
    int first = doc_merge(&d, &src);
    CHECK(first == 2 && d.nn == 4 && !strcmp(d.nodes[2].id, "A2") && !strcmp(d.nodes[2].label, "A2"));
    CHECK(d.edges[1].from == 2 && d.edges[1].to == 3);
    doc_free(&src);
    /* writing a selection: only edges inside it, no "in" to a parent left out */
    char sel[4] = { 0, 0, 1, 1 };
    char *w = doc_write(&d, sel);
    CHECK(strstr(w, "node A2") && strstr(w, "node Z") && !strstr(w, "node C") && strstr(w, "edge A2 -> Z"));
    free(w);
    doc_free(&d);
}

static int overlap(const node *a, const node *b) {
    return a->x < b->x + b->w - 0.5f && b->x < a->x + a->w - 0.5f && a->y < b->y + b->h - 0.5f && b->y < a->y + a->h - 0.5f;
}

static void check_layout(const char *name, doc *d) {
    int bad = 0;
    for (int i = 0; i < d->nn; i++) {
        const node *n = &d->nodes[i];
        if (!n->has_pos || !(n->w > 0) || !(n->h > 0) || !isfinite(n->x) || !isfinite(n->y)) bad++;
        /* inside its container */
        if (n->parent >= 0) {
            const node *p = &d->nodes[n->parent];
            if (n->x < p->x || n->y < p->y || n->x + n->w > p->x + p->w + 0.5f || n->y + n->h > p->y + p->h + 0.5f) {
                fprintf(stderr, "%s: %s isn't inside %s\n", name, n->id, p->id);
                bad++;
            }
        }
        /* siblings don't overlap (frames over messages may) */
        for (int k = i + 1; k < d->nn; k++) {
            const node *o = &d->nodes[k];
            if (o->parent != n->parent || dia_is_span_frame(d, i) || dia_is_span_frame(d, k)) continue;
            if (overlap(n, o)) { fprintf(stderr, "%s: %s overlaps %s\n", name, n->id, o->id); bad++; }
        }
    }
    float last = -1e9f;
    for (int e = 0; e < d->ne; e++) {
        if (!dia_is_message(d, e)) continue;
        if (!(d->edges[e].y > last)) { fprintf(stderr, "%s: message %d is not below the one before\n", name, e); bad++; }
        last = d->edges[e].y;
    }
    CHECK(bad == 0);
}

static void test_examples(void) {
    static const char *const EX[] = { "class", "sequence", "state", "activity", "usecase", "architecture", "deployment" };
    for (size_t i = 0; i < sizeof EX / sizeof EX[0]; i++) {
        char *path = xprintf("examples/%s.hxuml", EX[i]);
        char *text = read_file(path, NULL);
        CHECK(text != NULL);
        if (!text) { free(path); continue; }
        doc d;
        char err[1024];
        int problems = parse(&d, text, err);
        CHECK(problems == 0);
        if (problems) fprintf(stderr, "%s: %s", path, err);
        dia_update(&d, &M);
        check_layout(path, &d);
        /* a second update changes nothing: layout is stable */
        char *w1 = doc_write(&d, NULL);
        dia_update(&d, &M);
        char *w2 = doc_write(&d, NULL);
        CHECK(!strcmp(w1, w2));
        /* and what's written reads back to the same picture */
        doc d2;
        CHECK(parse(&d2, w1, err) == 0);
        dia_update(&d2, &M);
        char *w3 = doc_write(&d2, NULL);
        CHECK(!strcmp(w1, w3));
        if (strcmp(w1, w3)) fprintf(stderr, "  in %s\n", path);
        char *svg = svg_string(&d, NULL);
        CHECK(strstr(svg, "<svg") && strstr(svg, "</svg>"));
        for (int k = 0; k < d.nn; k++)
            if (d.nodes[k].label[0] && !strchr(d.nodes[k].label, '<') && !strchr(d.nodes[k].label, '&') && !strchr(d.nodes[k].label, '\n'))
                if (!strstr(svg, d.nodes[k].label)) { fprintf(stderr, "%s: no \"%s\" in the SVG\n", path, d.nodes[k].label); CHECK(0); }
        /* relayout from scratch also gives a clean picture */
        dia_relayout(&d, &M);
        check_layout(path, &d);
        free(svg); free(w1); free(w2); free(w3); free(text); free(path);
        doc_free(&d); doc_free(&d2);
    }
}

static void test_hit(void) {
    doc d;
    char err[1024];
    parse(&d, "node A class at 0 0 size 100 50\nnode B class at 300 0 size 100 50\nA -> B\nnode F frame at -50 -50 size 600 200\n", err);
    dia_update(&d, &M);
    CHECK(dia_node_at(&d, 50, 25) == 0);
    CHECK(dia_node_at(&d, 350, 25) == 1);
    CHECK(dia_node_at(&d, 200, 100) == -1);               /* inside a frame, away from its edge: the canvas */
    CHECK(dia_node_at(&d, -48, 60) == 2);
    CHECK(dia_edge_at(&d, 200, 25, 4) == 0);
    CHECK(dia_edge_at(&d, 200, 60, 4) == -1);
    doc_free(&d);
}

static void test_png(void) {
    uint32_t px[6] = { 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0x80FFFFFFu, 0, 0xFF123456u };
    size_t n;
    unsigned char *p = png_encode(px, 3, 2, &n);
    CHECK(n > 57 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8) && !memcmp(p + 12, "IHDR", 4) && !memcmp(p + n - 8, "IEND", 4));
    free(p);
    /* a big flat image compresses well */
    uint32_t *big = xmalloc(sizeof(uint32_t) * 400 * 300);
    for (int i = 0; i < 400 * 300; i++) big[i] = 0xFFFFFFFFu;
    p = png_encode(big, 400, 300, &n);
    CHECK(n < 20000);
    free(p);
    free(big);
}

int main(void) {
    M = (painter){ 0 };
    test_roundtrip();
    test_lenient();
    test_errors();
    test_model();
    test_examples();
    test_hit();
    test_png();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
