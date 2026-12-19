/* util.h -- memory, growable text buffers and files (UTF-8 paths everywhere). */
#ifndef HXUML_UTIL_H
#define HXUML_UTIL_H

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

void *xmalloc(size_t n);
void *xcalloc(size_t n, size_t size);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
char *xstrndup(const char *s, size_t n);
char *xprintf(const char *fmt, ...);

/* a growable, always NUL-terminated byte buffer */
typedef struct { char *s; size_t n, cap; } buf;
void buf_put(buf *b, const char *s, size_t n);
void buf_puts(buf *b, const char *s);
void buf_putc(buf *b, char c);
void buf_printf(buf *b, const char *fmt, ...);
char *buf_take(buf *b);                   /* the string; the buffer is empty again */
void buf_free(buf *b);

FILE *xfopen(const char *path, const char *mode);           /* UTF-8 path, on Windows too */
char *read_file(const char *path, size_t *n);               /* NUL-terminated, NULL on failure */
int   write_file(const char *path, const void *data, size_t n);   /* 0 ok; written beside and renamed over */
long long file_mtime(const char *path);                     /* 0 if missing */
char *exe_dir(void);                                        /* the running program's folder; free it; NULL if unknown */
const char *path_base(const char *path);                    /* after the last / or \ */
const char *path_ext(const char *path);                     /* ".svg", or "" */
int   strncasecmp_portable(const char *a, const char *b, size_t n);   /* ASCII, case-blind */

#endif
