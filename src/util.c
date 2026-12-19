/* util.c -- see util.h */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#ifdef __APPLE__
#define _DARWIN_C_SOURCE      /* st_mtimespec, and _NSGetExecutablePath's types, beside POSIX */
#endif
#include "util.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <limits.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#endif

static void oom(void) { fputs("hxuml: out of memory\n", stderr); abort(); }

void *xmalloc(size_t n) { void *p = malloc(n ? n : 1); if (!p) oom(); return p; }
void *xcalloc(size_t n, size_t size) { void *p = calloc(n ? n : 1, size ? size : 1); if (!p) oom(); return p; }
void *xrealloc(void *p, size_t n) { p = realloc(p, n ? n : 1); if (!p) oom(); return p; }
char *xstrdup(const char *s) { return xstrndup(s ? s : "", strlen(s ? s : "")); }
char *xstrndup(const char *s, size_t n) { char *p = xmalloc(n + 1); memcpy(p, s, n); p[n] = 0; return p; }

char *xprintf(const char *fmt, ...) {
    buf b = { 0 };
    va_list ap;
    va_start(ap, fmt);
    char tmp[512];
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    if (n >= 0 && (size_t)n < sizeof tmp) buf_put(&b, tmp, (size_t)n);
    else if (n >= 0) { char *big = xmalloc((size_t)n + 1); vsnprintf(big, (size_t)n + 1, fmt, ap2); buf_put(&b, big, (size_t)n); free(big); }
    va_end(ap2);
    va_end(ap);
    return buf_take(&b);
}

void buf_put(buf *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 64;
        while (cap < b->n + n + 1) cap *= 2;
        b->s = xrealloc(b->s, cap);
        b->cap = cap;
    }
    if (n) memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = 0;
}
void buf_puts(buf *b, const char *s) { buf_put(b, s, strlen(s)); }
void buf_putc(buf *b, char c) { buf_put(b, &c, 1); }

void buf_printf(buf *b, const char *fmt, ...) {
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    char tmp[512];
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    if (n >= 0 && (size_t)n < sizeof tmp) buf_put(b, tmp, (size_t)n);
    else if (n >= 0) { char *big = xmalloc((size_t)n + 1); vsnprintf(big, (size_t)n + 1, fmt, ap2); buf_put(b, big, (size_t)n); free(big); }
    va_end(ap2);
    va_end(ap);
}

char *buf_take(buf *b) {
    char *s = b->s ? b->s : xstrdup("");
    b->s = NULL;
    b->n = b->cap = 0;
    return s;
}
void buf_free(buf *b) { free(b->s); b->s = NULL; b->n = b->cap = 0; }

#ifdef _WIN32
static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = xmalloc(sizeof(wchar_t) * (size_t)(n > 0 ? n : 1));
    if (n <= 0) w[0] = 0; else MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
#endif

FILE *xfopen(const char *path, const char *mode) {
#ifdef _WIN32
    wchar_t *wp = wide(path), *wm = wide(mode);
    FILE *f = _wfopen(wp, wm);
    free(wp); free(wm);
    return f;
#else
    return fopen(path, mode);
#endif
}

char *read_file(const char *path, size_t *n) {
    FILE *f = xfopen(path, "rb");
    if (!f) return NULL;
    buf b = { 0 };
    char tmp[65536];
    size_t got;
    while ((got = fread(tmp, 1, sizeof tmp, f)) > 0) buf_put(&b, tmp, got);
    int bad = ferror(f);
    fclose(f);
    if (bad) { buf_free(&b); return NULL; }
    if (n) *n = b.n;
    return buf_take(&b);
}

int write_file(const char *path, const void *data, size_t n) {
    char *tmp = xprintf("%s.tmp~", path);
    FILE *f = xfopen(tmp, "wb");
    if (!f) { free(tmp); return -1; }
    int bad = fwrite(data, 1, n, f) != n;
    bad |= fclose(f) != 0;
    if (!bad) {
#ifdef _WIN32
        wchar_t *wt = wide(tmp), *wp = wide(path);
        bad = !MoveFileExW(wt, wp, MOVEFILE_REPLACE_EXISTING);
        free(wt); free(wp);
#else
        bad = rename(tmp, path) != 0;
#endif
    }
    if (bad) remove(tmp);
    free(tmp);
    return bad ? -1 : 0;
}

long long file_mtime(const char *path) {
#ifdef _WIN32
    wchar_t *wp = wide(path);
    struct _stat64 st;
    int r = _wstat64(wp, &st);
    free(wp);
    return r ? 0 : (long long)st.st_mtime;
#else
    struct stat st;
    if (stat(path, &st)) return 0;
#ifdef __APPLE__
    return (long long)st.st_mtimespec.tv_sec * 1000000000LL + st.st_mtimespec.tv_nsec;
#else
    return (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
#endif
#endif
}

/* The folder holding the running program, with no trailing separator, so a
 * portable copy can find the files shipped beside it. NULL if unknown. */
char *exe_dir(void) {
#ifdef _WIN32
    wchar_t w[4096];
    DWORD n = GetModuleFileNameW(NULL, w, 4096);
    if (n == 0 || n >= 4096) return NULL;
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (len <= 0) return NULL;
    char *s = xmalloc((size_t)len);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, len, NULL, NULL);
#elif defined(__APPLE__)
    char tmp[4096], real[PATH_MAX];
    uint32_t size = sizeof tmp;
    if (_NSGetExecutablePath(tmp, &size)) return NULL;
    char *s = xstrdup(realpath(tmp, real) ? real : tmp);   /* through symlinks, as /proc/self/exe is */
#else
    char tmp[4096];
    ssize_t n = readlink("/proc/self/exe", tmp, sizeof tmp - 1);
    if (n <= 0) return NULL;
    tmp[n] = 0;
    char *s = xstrdup(tmp);
#endif
    char *slash = (char *)path_base(s);
    if (slash == s) { free(s); return NULL; }
    slash[-1] = 0;
    return s;
}

const char *path_base(const char *path) {
    const char *b = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    return b;
}

const char *path_ext(const char *path) {
    const char *b = path_base(path), *dot = strrchr(b, '.');
    return dot ? dot : "";
}

int strncasecmp_portable(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) return x - y;
    }
    return 0;
}
