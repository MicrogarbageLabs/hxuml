/* filedlg.c -- choosing a file: the system's dialog where there is one
 * (Windows; zenity or kdialog on Linux), else a prompt in the window.
 * HXUML_NO_NATIVE_DIALOG=1 always uses the prompt. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "app.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>

typedef BOOL (WINAPI *ofn_fn)(LPOPENFILENAMEW);

/* 1 chosen, 0 cancelled, -1 no dialog */
static int native(app *a, int save, const char *title, const char *initial, const char *ext, char **out) {
    static HMODULE lib;
    if (!lib) lib = LoadLibraryA("comdlg32.dll");
    if (!lib) return -1;
    ofn_fn fn = (ofn_fn)(void (*)(void))GetProcAddress(lib, save ? "GetSaveFileNameW" : "GetOpenFileNameW");
    if (!fn) return -1;
    wchar_t file[4096] = { 0 }, wtitle[256] = { 0 }, wext[16] = { 0 }, filter[256];
    MultiByteToWideChar(CP_UTF8, 0, initial, -1, file, 4096);
    MultiByteToWideChar(CP_UTF8, 0, title, -1, wtitle, 256);
    MultiByteToWideChar(CP_UTF8, 0, ext[0] == '.' ? ext + 1 : ext, -1, wext, 16);
    /* "Name (*.ext)\0*.ext\0All files\0*.*\0\0" */
    size_t k = 0;
    const wchar_t *name = !strcmp(ext, ".svg") ? L"SVG pictures" : !strcmp(ext, ".png") ? L"PNG pictures" : L"Diagrams";
    k += (size_t)swprintf(filter + k, 256 - k, L"%ls (*.%ls)", name, wext) + 1;
    k += (size_t)swprintf(filter + k, 256 - k, L"*.%ls", wext) + 1;
    k += (size_t)swprintf(filter + k, 256 - k, L"All files") + 1;
    k += (size_t)swprintf(filter + k, 256 - k, L"*.*") + 1;
    filter[k] = 0;
    for (wchar_t *p = file; *p; p++) if (*p == L'/') *p = L'\\';
    OPENFILENAMEW o;
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = (HWND)hxu_window_handle(a->ui);
    o.lpstrFilter = filter;
    o.lpstrFile = file;
    o.nMaxFile = 4096;
    o.lpstrTitle = wtitle;
    o.lpstrDefExt = wext;
    o.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!fn(&o)) return 0;
    int n = WideCharToMultiByte(CP_UTF8, 0, file, -1, NULL, 0, NULL, NULL);
    *out = xmalloc((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, file, -1, *out, n, NULL, NULL);
    return 1;
}

#else
#include <sys/wait.h>
#include <unistd.h>

/* runs argv, its output in *out; the exit code, or 127 if it couldn't start */
static int run(char *const argv[], char **out) {
    int fd[2];
    if (pipe(fd)) return 127;
    pid_t pid = fork();
    if (pid < 0) { close(fd[0]); close(fd[1]); return 127; }
    if (!pid) {
        dup2(fd[1], 1);
        close(fd[0]); close(fd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fd[1]);
    buf b = { 0 };
    char tmp[4096];
    ssize_t n;
    while ((n = read(fd[0], tmp, sizeof tmp)) > 0) buf_put(&b, tmp, (size_t)n);
    close(fd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0) {}
    *out = buf_take(&b);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

static int native(app *a, int save, const char *title, const char *initial, const char *ext, char **out) {
    (void)a;
    char cwd[4096];
    char *init = initial[0] == '/' || !getcwd(cwd, sizeof cwd) ? xstrdup(initial) : xprintf("%s/%s", cwd, initial);
    char *t = xprintf("--title=%s", title), *f = xprintf("--filename=%s", init);
    char *filt = xprintf("--file-filter=%s (*%s) | *%s", !strcmp(ext, ".hxuml") ? "Diagrams" : ext + 1, ext, ext);
    char *zen[] = { "zenity", "--file-selection", t, f, filt, "--file-filter=All files | *",
                    save ? "--save" : NULL, NULL };
    char *res = NULL;
    int rc = run(zen, &res);
    if (rc == 127) {
        free(res); res = NULL;
        char *kf = xprintf("*%s", ext);
        char *kd[] = { "kdialog", "--title", (char *)title, save ? "--getsavefilename" : "--getopenfilename", init, kf, NULL };
        rc = run(kd, &res);
        free(kf);
    }
    free(t); free(f); free(filt); free(init);
    if (rc == 127) { free(res); return -1; }
    if (rc != 0 || !res || !res[0]) { free(res); return 0; }
    res[strcspn(res, "\r\n")] = 0;
    *out = res;
    return 1;
}
#endif

static void (*pending)(app *a, const char *path);
static void prompted(app *a, const char *text) {
    void (*done)(app *, const char *) = pending;
    pending = NULL;
    if (done && text && text[0]) done(a, text);
}

void ask_path(app *a, int save, const char *title, const char *initial, const char *ext,
              void (*done)(app *a, const char *path)) {
    const char *no = getenv("HXUML_NO_NATIVE_DIALOG");
    if (!no || !*no || *no == '0') {
        char *path = NULL;
        int r = native(a, save, title, initial, ext, &path);
        if (r >= 0) {
            if (r == 1) done(a, path);
            free(path);
            hxu_focus(a->canvas);
            return;
        }
    }
    pending = done;
    editor_prompt(a, title, initial, prompted);
}
