/* png.c -- a PNG writer: RGBA, deflate with fixed Huffman codes and LZ77. */
#include "export.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>

typedef struct { buf out; uint32_t bits; int nbits; } bitw;

static void put_bits(bitw *w, uint32_t v, int n) {          /* LSB first */
    w->bits |= v << w->nbits;
    w->nbits += n;
    while (w->nbits >= 8) { buf_putc(&w->out, (char)(w->bits & 255)); w->bits >>= 8; w->nbits -= 8; }
}

static uint32_t rev(uint32_t v, int n) { uint32_t r = 0; for (int i = 0; i < n; i++) { r = (r << 1) | (v & 1); v >>= 1; } return r; }

static void put_sym(bitw *w, int sym) {                     /* fixed Huffman literal/length symbol */
    if (sym < 144) put_bits(w, rev(0x30u + (uint32_t)sym, 8), 8);
    else if (sym < 256) put_bits(w, rev(0x190u + (uint32_t)sym - 144, 9), 9);
    else if (sym < 280) put_bits(w, rev((uint32_t)sym - 256, 7), 7);
    else put_bits(w, rev(0xC0u + (uint32_t)sym - 280, 8), 8);
}

static const int LBASE[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const int LBITS[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const int DBASE[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const int DBITS[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

static void put_match(bitw *w, int len, int dist) {
    int l = 28;
    while (LBASE[l] > len) l--;
    put_sym(w, 257 + l);
    if (LBITS[l]) put_bits(w, (uint32_t)(len - LBASE[l]), LBITS[l]);
    int dc = 29;
    while (DBASE[dc] > dist) dc--;
    put_bits(w, rev((uint32_t)dc, 5), 5);
    if (DBITS[dc]) put_bits(w, (uint32_t)(dist - DBASE[dc]), DBITS[dc]);
}

#define HBITS 15
static unsigned char *zlib(const unsigned char *src, size_t n, size_t *outn) {
    bitw w = { 0 };
    buf_putc(&w.out, 0x78); buf_putc(&w.out, 0x01);
    put_bits(&w, 1, 1);                                      /* last block */
    put_bits(&w, 1, 2);                                      /* fixed Huffman */
    int *head = xmalloc(sizeof(int) * (1u << HBITS));
    for (size_t i = 0; i < (1u << HBITS); i++) head[i] = -1;
    int *prev = xmalloc(sizeof(int) * 32768);
    size_t i = 0;
#define HASH(p) ((((uint32_t)(p)[0] << 10) ^ ((uint32_t)(p)[1] << 5) ^ (p)[2]) & ((1u << HBITS) - 1))
    while (i < n) {
        int best = 0, bdist = 0;
        if (i + 3 <= n) {
            uint32_t h = HASH(src + i);
            int cand = head[h], tries = 16;
            while (cand >= 0 && i - (size_t)cand <= 32768 && tries--) {
                int len = 0, max = (int)(n - i < 258 ? n - i : 258);
                while (len < max && src[(size_t)cand + (size_t)len] == src[i + (size_t)len]) len++;
                if (len > best) { best = len; bdist = (int)(i - (size_t)cand); if (len == max) break; }
                int pc = prev[cand & 32767];
                if (pc >= cand) break;
                cand = pc;
            }
        }
        size_t adv = best >= 3 ? (size_t)best : 1;
        if (best >= 3) put_match(&w, best, bdist); else put_sym(&w, src[i]);
        for (size_t k = 0; k < adv; k++, i++) {
            if (i + 3 > n) continue;
            uint32_t h = HASH(src + i);
            prev[i & 32767] = head[h];
            head[h] = (int)i;
        }
    }
#undef HASH
    put_sym(&w, 256);
    if (w.nbits) put_bits(&w, 0, 8 - w.nbits);
    uint32_t a = 1, b = 0;
    for (size_t k = 0; k < n; k++) { a = (a + src[k]) % 65521; b = (b + a) % 65521; }
    uint32_t ad = (b << 16) | a;
    for (int k = 3; k >= 0; k--) buf_putc(&w.out, (char)(ad >> (8 * k)));
    free(head); free(prev);
    *outn = w.out.n;
    return (unsigned char *)buf_take(&w.out);
}

static uint32_t crc_table[256];
static void crc_init(void) {
    if (crc_table[1]) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[i] = c;
    }
}
static uint32_t crc(const unsigned char *p, size_t n, uint32_t c) {
    c = ~c;
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}

static void be32(buf *b, uint32_t v) { for (int k = 3; k >= 0; k--) buf_putc(b, (char)(v >> (8 * k))); }

static void chunk(buf *b, const char *type, const unsigned char *data, size_t n) {
    be32(b, (uint32_t)n);
    size_t at = b->n;
    buf_put(b, type, 4);
    if (n) buf_put(b, (const char *)data, n);
    be32(b, crc((const unsigned char *)b->s + at, n + 4, 0));
}

unsigned char *png_encode(const uint32_t *argb, int w, int h, size_t *size) {
    crc_init();
    size_t row = (size_t)w * 4 + 1, n = row * (size_t)h;
    unsigned char *raw = xmalloc(n);
    for (int y = 0; y < h; y++) {
        unsigned char *r = raw + row * (size_t)y;
        r[0] = 0;
        for (int x = 0; x < w; x++) {
            uint32_t c = argb[(size_t)y * (size_t)w + (size_t)x];
            r[1 + 4 * x] = (unsigned char)(c >> 16); r[2 + 4 * x] = (unsigned char)(c >> 8);
            r[3 + 4 * x] = (unsigned char)c; r[4 + 4 * x] = (unsigned char)(c >> 24);
        }
    }
    size_t zn;
    unsigned char *z = zlib(raw, n, &zn);
    free(raw);
    buf b = { 0 };
    buf_put(&b, "\x89PNG\r\n\x1a\n", 8);
    unsigned char ihdr[13];
    ihdr[0] = (unsigned char)(w >> 24); ihdr[1] = (unsigned char)(w >> 16); ihdr[2] = (unsigned char)(w >> 8); ihdr[3] = (unsigned char)w;
    ihdr[4] = (unsigned char)(h >> 24); ihdr[5] = (unsigned char)(h >> 16); ihdr[6] = (unsigned char)(h >> 8); ihdr[7] = (unsigned char)h;
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(&b, "IHDR", ihdr, 13);
    chunk(&b, "IDAT", z, zn);
    chunk(&b, "IEND", NULL, 0);
    free(z);
    *size = b.n;
    return (unsigned char *)buf_take(&b);
}

int png_write(const char *path, const uint32_t *argb, int w, int h) {
    size_t n;
    unsigned char *p = png_encode(argb, w, h, &n);
    int r = write_file(path, p, n);
    free(p);
    return r;
}
