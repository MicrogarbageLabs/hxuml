/* main.c -- the command line, and the editor when given no command. */
#include "doc.h"
#include "diagram.h"
#include "export.h"
#include "util.h"

#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "version.h"

#ifndef HXUML_NO_GUI
int app_main(const char *path, const char *shot, const char *replay, const char *play);
#endif

static const char USAGE[] =
    "hxuml " HXUML_VERSION " -- UML and architecture diagrams\n"
    "\n"
    "  hxuml [FILE.hxuml]                  open the editor\n"
    "  hxuml --check FILE                  report problems in a file (exit 1 if any)\n"
    "  hxuml --export OUT FILE [--scale N] [--sheet S]\n"
    "                                      write OUT as .svg or .png (N: pixels per unit, default 2).\n"
    "                                      A file of several sheets writes OUT-Sheet.svg for each,\n"
    "                                      or only sheet S (a name, or a number from 1) as OUT\n"
    "  hxuml --layout FILE [OUT]           place nodes that have no position; write the result\n"
    "  hxuml --relayout FILE [OUT]         forget every position and lay it all out again\n"
    "  hxuml --play TUTORIAL.rec           open the editor and play a tutorial (see tutorials/)\n"
    "  hxuml --version\n"
    "\n"
    "FILE may be - for standard input. Without OUT, --layout writes to standard output.\n"
    "The file format is described in AGENTS.md.\n";

static char *slurp(const char *path) {
    if (strcmp(path, "-")) return read_file(path, NULL);
    buf b = { 0 };
    char tmp[65536];
    size_t n;
    while ((n = fread(tmp, 1, sizeof tmp, stdin)) > 0) buf_put(&b, tmp, n);
    return buf_take(&b);
}

/* every sheet of the file: *docs and *n, as doc_parse_sheets gives them */
static int load(const char *path, doc **docs, int *n) {
    char *text = slurp(path);
    if (!text) { fprintf(stderr, "hxuml: can't read %s\n", path); return -1; }
    char err[2048];
    int problems = doc_parse_sheets(text, docs, n, err, sizeof err);
    free(text);
    if (problems) {
        fprintf(stderr, "%s", err);
        if (problems > 8) fprintf(stderr, "... and %d more\n", problems - 8);
    }
    return problems;
}

static int export_one(const doc *d, const char *out, rfonts *rf, float scale) {
    char err[512];
    const char *ext = path_ext(out);
    int rc;
    if (!strcmp(ext, ".svg") || !strcmp(ext, ".SVG")) rc = export_svg(d, out, rf, err, sizeof err);
    else if (!strcmp(ext, ".png") || !strcmp(ext, ".PNG")) rc = export_png(d, out, rf, scale, err, sizeof err);
    else { snprintf(err, sizeof err, "%s: the name must end in .svg or .png", out); rc = -1; }
    if (rc) fprintf(stderr, "hxuml: %s\n", err);
    return rc ? 1 : 0;
}

/* OUT.svg and sheet "Order flow" -> OUT-Order-flow.svg */
static char *sheet_out(const char *out, const doc *d, int k) {
    const char *ext = path_ext(out);
    char name[128];
    int j = 0;
    if (d->sheet[0])
        for (const char *p = d->sheet; *p && j < (int)sizeof name - 1; p++)
            name[j++] = isalnum((unsigned char)*p) || *p == '-' || *p == '_' || (*p & 0x80) ? *p : '-';
    else j = snprintf(name, sizeof name, "%d", k + 1);
    name[j] = 0;
    return xprintf("%.*s-%s%s", (int)(ext - out), out, name, ext);
}

int main(int argc, char **argv) {
    const char *cmd = argc > 1 ? argv[1] : NULL;
    if (cmd && (!strcmp(cmd, "--help") || !strcmp(cmd, "-h"))) { fputs(USAGE, stdout); return 0; }
    if (cmd && !strcmp(cmd, "--version")) { puts("hxuml " HXUML_VERSION); return 0; }

    if (cmd && (!strcmp(cmd, "--check") || !strcmp(cmd, "--export") || !strcmp(cmd, "--layout") || !strcmp(cmd, "--relayout"))) {
        fontset fs;
        fonts_load(&fs);
        rfonts *rf = rfonts_new(&fs);
        painter m = { .ctx = rf, .measure = rfonts_measure };
        doc *docs = NULL;
        int n = 0, rc = 0;
        if (!strcmp(cmd, "--check")) {
            if (argc < 3) { fputs(USAGE, stderr); return 2; }
            int problems = load(argv[2], &docs, &n);
            if (problems < 0) return 2;
            if (!problems) {
                int nn = 0, ne = 0;
                for (int k = 0; k < n; k++) { nn += docs[k].nn; ne += docs[k].ne; }
                if (n == 1) printf("%s: ok, %d nodes, %d edges\n", argv[2], nn, ne);
                else printf("%s: ok, %d sheets, %d nodes, %d edges\n", argv[2], n, nn, ne);
            }
            rc = problems ? 1 : 0;
        } else if (!strcmp(cmd, "--export")) {
            if (argc < 4) { fputs(USAGE, stderr); return 2; }
            float scale = 2;
            const char *only = NULL;
            for (int i = 4; i + 1 < argc; i++) {
                if (!strcmp(argv[i], "--scale")) scale = (float)atof(argv[i + 1]);
                else if (!strcmp(argv[i], "--sheet")) only = argv[i + 1];
            }
            if (load(argv[3], &docs, &n) < 0) return 2;
            int k = only ? doc_sheet_lookup(docs, n, only) : -1;
            if (only && k < 0) { fprintf(stderr, "hxuml: %s has no sheet \"%s\"\n", argv[3], only); rc = 1; }
            else if (n == 1 || k >= 0) {
                if (k < 0) k = 0;
                dia_update(&docs[k], &m);
                rc = export_one(&docs[k], argv[2], rf, scale);
            } else
                for (k = 0; k < n; k++) {
                    char *out = sheet_out(argv[2], &docs[k], k);
                    dia_update(&docs[k], &m);
                    rc |= export_one(&docs[k], out, rf, scale);
                    if (!rc) printf("%s\n", out);
                    free(out);
                }
        } else {
            if (argc < 3) { fputs(USAGE, stderr); return 2; }
            if (load(argv[2], &docs, &n) < 0) return 2;
            const doc **all = xmalloc(sizeof(doc *) * (size_t)n);
            for (int k = 0; k < n; k++) {
                if (!strcmp(cmd, "--relayout")) dia_relayout(&docs[k], &m); else dia_update(&docs[k], &m);
                all[k] = &docs[k];
            }
            char *text = doc_write_sheets(all, n);
            free(all);
            if (argc > 3) { if (write_file(argv[3], text, strlen(text))) { fprintf(stderr, "hxuml: can't write %s\n", argv[3]); rc = 1; } }
            else fputs(text, stdout);
            free(text);
        }
        for (int k = 0; k < n; k++) doc_free(&docs[k]);
        free(docs);
        rfonts_free(rf);
        fonts_free(&fs);
        return rc;
    }
    if (cmd && cmd[0] == '-' && cmd[1] == '-' && strcmp(cmd, "--shot") && strcmp(cmd, "--replay") &&
        strcmp(cmd, "--play")) {
        fprintf(stderr, "hxuml: unknown option %s\n\n%s", cmd, USAGE);
        return 2;
    }
#ifdef HXUML_NO_GUI
    fputs(USAGE, stderr);
    return 2;
#else
    const char *path = NULL, *shot = NULL, *replay = NULL, *play = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--replay") && i + 1 < argc) replay = argv[++i];
        else if (!strcmp(argv[i], "--play") && i + 1 < argc) play = argv[++i];
        else path = argv[i];
    }
    return app_main(path, shot, replay, play);
#endif
}
