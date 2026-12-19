/* main.c -- the command line, and the editor when given no command. */
#include "doc.h"
#include "diagram.h"
#include "export.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HXUML_VERSION "0.1.0"

#ifndef HXUML_NO_GUI
int app_main(const char *path, const char *shot, const char *replay, const char *play);
#endif

static const char USAGE[] =
    "hxuml " HXUML_VERSION " -- UML and architecture diagrams\n"
    "\n"
    "  hxuml [FILE.hxuml]                  open the editor\n"
    "  hxuml --check FILE                  report problems in a file (exit 1 if any)\n"
    "  hxuml --export OUT FILE [--scale N] write OUT as .svg or .png (N: pixels per unit, default 2)\n"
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

static int load(const char *path, doc *d, int quiet) {
    char *text = slurp(path);
    if (!text) { fprintf(stderr, "hxuml: can't read %s\n", path); return -1; }
    char err[2048];
    doc_init(d);
    int problems = doc_parse(d, text, err, sizeof err);
    free(text);
    if (problems && !quiet) {
        fprintf(stderr, "%s", err);
        if (problems > 8) fprintf(stderr, "... and %d more\n", problems - 8);
    }
    return problems;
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
        doc d;
        int rc = 0;
        if (!strcmp(cmd, "--check")) {
            if (argc < 3) { fputs(USAGE, stderr); return 2; }
            int problems = load(argv[2], &d, 0);
            if (problems < 0) return 2;
            if (!problems) printf("%s: ok, %d nodes, %d edges\n", argv[2], d.nn, d.ne);
            rc = problems ? 1 : 0;
        } else if (!strcmp(cmd, "--export")) {
            if (argc < 4) { fputs(USAGE, stderr); return 2; }
            float scale = 2;
            for (int i = 4; i + 1 < argc; i++) if (!strcmp(argv[i], "--scale")) scale = (float)atof(argv[i + 1]);
            if (load(argv[3], &d, 0) < 0) return 2;
            dia_update(&d, &m);
            char err[512];
            const char *ext = path_ext(argv[2]);
            if (!strcmp(ext, ".svg") || !strcmp(ext, ".SVG")) rc = export_svg(&d, argv[2], rf, err, sizeof err);
            else if (!strcmp(ext, ".png") || !strcmp(ext, ".PNG")) rc = export_png(&d, argv[2], rf, scale, err, sizeof err);
            else { snprintf(err, sizeof err, "%s: the name must end in .svg or .png", argv[2]); rc = -1; }
            if (rc) { fprintf(stderr, "hxuml: %s\n", err); rc = 1; }
        } else {
            if (argc < 3) { fputs(USAGE, stderr); return 2; }
            if (load(argv[2], &d, 0) < 0) return 2;
            if (!strcmp(cmd, "--relayout")) dia_relayout(&d, &m); else dia_update(&d, &m);
            char *text = doc_write(&d, NULL);
            if (argc > 3) { if (write_file(argv[3], text, strlen(text))) { fprintf(stderr, "hxuml: can't write %s\n", argv[3]); rc = 1; } }
            else fputs(text, stdout);
            free(text);
        }
        doc_free(&d);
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
