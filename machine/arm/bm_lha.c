/* bm_lha.c — Pi4000: reads .lha archives, for WHDLoad games (bm_whd.c).
 * Header levels 0 to 2 (3 is not in use), methods -lh0-, -lh4- to -lh7- and
 * directories. Written from the format's description.
 * SPDX-License-Identifier: MIT
 */
#include "bm_lha.h"
#include <stddef.h>
#include <string.h>
#ifdef BM_FAT_HOST_TEST
#include <stdlib.h>
#define lha_alloc(n) malloc(n)
#define lha_free(p) free(p)
#else
#include <tlsf.h>
extern void *tlsf;
#define lha_alloc(n) tlsf_malloc(tlsf, (n))
#define lha_free(p) tlsf_free(tlsf, (p))
#endif

static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

/* one more part of the path; '\\' and 0xFF are separators, what follows a 0 is
   the Amiga's file comment */
static void add_name(char *d, int max, const uint8_t *s, uint32_t n)
{
    int k = (int)strlen(d);
    for (uint32_t i = 0; i < n && s[i] && k < max - 1; i++) {
        char c = s[i] == '\\' || s[i] == 0xFF ? '/' : (char)s[i];
        if (c == '/' && (!k || d[k - 1] == '/')) continue;
        d[k++] = c;
    }
    d[k] = 0;
}

int bm_lha_next(bm_lha_t *a)
{
    uint8_t h[512], dir[256], file[256];
    uint32_t dn = 0, fn = 0;
    int n = a->read(a->ctx, a->next, h, sizeof h);
    if (n < 0) return -1;
    if (n == 0 || h[0] == 0) return 0;
    if (n < 22 || h[2] != '-' || h[3] != 'l' || h[6] != '-') return a->next && n < 22 ? 0 : -3;
    int lv = h[20];
    memcpy(a->method, h + 2, 5); a->method[5] = 0;
    a->packed = le32(h + 7);
    a->size = le32(h + 11);
    a->crc = 0;
    a->name[0] = 0;
    uint64_t ext;                 /* the first extension header, its size in es */
    uint32_t es = 0;
    if (lv <= 1) {
        uint32_t hs = h[0] + 2u, l = h[21];
        if (hs > (uint32_t)n || 24u + l > hs) return -3;
        uint8_t sum = 0;
        for (uint32_t i = 2; i < hs; i++) sum = (uint8_t)(sum + h[i]);
        if (sum != h[1]) return -3;
        memcpy(file, h + 22, l); fn = l;
        a->crc = (uint16_t)le16(h + 22 + l);
        ext = a->next + hs;
        if (lv == 1) es = le16(h + hs - 2);
    } else if (lv == 2) {
        a->crc = (uint16_t)le16(h + 21);
        es = le16(h + 24);
        ext = a->next + 26;
    } else return -2;
    a->data = ext;
    for (int guard = 0; es && guard < 64; guard++) {
        uint8_t x[260];
        if (es < 3) return -3;
        uint32_t want = es < sizeof x ? es : (uint32_t)sizeof x;
        if (a->read(a->ctx, ext, x, want) != (int)want) return -1;
        uint32_t body = want == es ? es - 3 : want - 1;
        if (x[0] == 1) { fn = body < 255 ? body : 255; memcpy(file, x + 1, fn); }
        if (x[0] == 2) { dn = body < 255 ? body : 255; memcpy(dir, x + 1, dn); }
        ext += es;
        if (lv == 1) { if (a->packed < es) return -3; a->packed -= es; }
        if (want != es) {
            uint8_t t[2];
            if (a->read(a->ctx, ext - 2, t, 2) != 2) return -1;
            es = le16(t);
        } else es = le16(x + es - 2);
    }
    if (lv == 1) a->data = ext;
    if (lv == 2) a->data = a->next + le16(h);
    if (dn) {
        add_name(a->name, sizeof a->name, dir, dn);
        if (fn) add_name(a->name, sizeof a->name, (const uint8_t *)"/", 1);
    }
    if (fn) add_name(a->name, sizeof a->name, file, fn);
    a->is_dir = !memcmp(a->method, "-lhd-", 5);
    int k = (int)strlen(a->name);
    if (k && a->name[k - 1] == '/') { a->name[k - 1] = 0; if (!a->size) a->is_dir = 1; }
    a->next = a->data + a->packed;
    return 1;
}

/* ---- the packed bits ------------------------------------------------------ */

#define NC 510
#define FAST 10
typedef struct {
    uint16_t count[17], first[17], base[17];
    uint16_t sym[NC];
    uint16_t fast[1 << FAST];           /* length << 12 | symbol, 0 = longer */
    int single;                         /* one symbol of no bits, else -1 */
} huff;

#define IN 32768u
#define OUT 65536u
struct st {
    bm_lha_t *a;
    uint64_t pos; uint32_t left;        /* packed bytes not read yet */
    uint32_t ip, in_n;
    uint64_t bits; int nbits; int over;
    huff c, p;
    uint8_t in[IN], win[OUT];
    uint8_t len[NC];
};

static void fill(struct st *s)
{
    while (s->nbits <= 48) {
        if (s->ip == s->in_n) {
            uint32_t n = s->left < IN ? s->left : IN;
            int r = n ? s->a->read(s->a->ctx, s->pos, s->in, n) : 0;
            if (r != (int)n) { s->left = 0; r = 0; s->over = 1000; }
            s->pos += (uint32_t)r; s->left -= s->left ? (uint32_t)r : 0;
            s->in_n = (uint32_t)r; s->ip = 0;
            if (!r) { s->over++; s->nbits += 8; continue; }     /* zeros behind the end */
        }
        s->bits |= (uint64_t)s->in[s->ip++] << (56 - s->nbits);
        s->nbits += 8;
    }
}
static uint32_t peek(struct st *s, int n) { return (uint32_t)(s->bits >> (64 - n)); }
static void drop(struct st *s, int n) { s->bits <<= n; s->nbits -= n; }
static uint32_t get(struct st *s, int n)
{
    if (!n) return 0;
    if (s->nbits < n) fill(s);
    uint32_t v = peek(s, n);
    drop(s, n);
    return v;
}

static int build(huff *h, const uint8_t *len, int n)
{
    memset(h->count, 0, sizeof h->count);
    memset(h->fast, 0, sizeof h->fast);
    h->single = -1;
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    uint32_t code = 0, k = 0;
    for (int l = 1; l <= 16; l++) {
        code <<= 1;
        h->first[l] = (uint16_t)code; h->base[l] = (uint16_t)k;
        code += h->count[l]; k += h->count[l];
        if (code > 1u << l) return -1;
    }
    uint16_t at[17];
    memcpy(at, h->base, sizeof at);
    for (int i = 0; i < n; i++) if (len[i]) {
        int l = len[i];
        uint32_t c = h->first[l] + (uint32_t)(at[l] - h->base[l]);
        h->sym[at[l]++] = (uint16_t)i;
        if (l <= FAST)
            for (uint32_t j = c << (FAST - l), e = (c + 1) << (FAST - l); j < e; j++) h->fast[j] = (uint16_t)(l << 12 | i);
    }
    return 0;
}
static int sym(struct st *s, const huff *h)
{
    if (h->single >= 0) return h->single;
    if (s->nbits < 16) fill(s);
    uint32_t f = h->fast[peek(s, FAST)];
    if (f) { drop(s, (int)(f >> 12)); return (int)(f & 0xFFF); }
    for (int l = FAST + 1; l <= 16; l++) {
        uint32_t c = peek(s, l) - h->first[l];
        if (peek(s, l) >= h->first[l] && c < h->count[l]) { drop(s, l); return h->sym[h->base[l] + c]; }
    }
    return -1;
}

/* the lengths of the length codes (special = 3) and of the distances (-1) */
static int read_pt(struct st *s, int nn, int nbit, int special)
{
    int n = (int)get(s, nbit), i = 0;
    if (!n) { memset(s->p.count, 0, sizeof s->p.count); s->p.single = (int)get(s, nbit); return 0; }
    if (n > nn) return -1;
    memset(s->len, 0, 32);
    while (i < n) {
        int v = (int)get(s, 3);
        if (v == 7) while (get(s, 1)) if (++v > 16) return -1;
        s->len[i++] = (uint8_t)v;
        if (i == special) { int z = (int)get(s, 2); while (z-- && i < nn) s->len[i++] = 0; }
    }
    return build(&s->p, s->len, nn);
}
static int read_c(struct st *s)
{
    int n = (int)get(s, 9), i = 0;
    if (!n) { s->c.single = (int)get(s, 9); return 0; }
    if (n > NC) return -1;
    memset(s->len, 0, NC);
    while (i < n) {
        int v = sym(s, &s->p);
        if (v < 0) return -1;
        if (v > 2) s->len[i++] = (uint8_t)(v - 2);
        else {
            int z = v == 0 ? 1 : v == 1 ? (int)get(s, 4) + 3 : (int)get(s, 9) + 20;
            i += z;
        }
    }
    return i > NC ? -1 : build(&s->c, s->len, NC);
}

static uint16_t crc16(uint16_t c, const uint8_t *p, uint32_t n)
{
    static uint16_t t[256];
    if (!t[1]) for (uint32_t i = 0; i < 256; i++) {
        uint32_t v = i;
        for (int k = 0; k < 8; k++) v = v & 1 ? v >> 1 ^ 0xA001u : v >> 1;
        t[i] = (uint16_t)v;
    }
    while (n--) c = (uint16_t)(c >> 8 ^ t[(c ^ *p++) & 0xFF]);
    return c;
}

int bm_lha_unpack(bm_lha_t *a, int (*out)(void *, const uint8_t *, uint32_t), void *octx)
{
    int m = a->method[3], rc = 0;
    if (a->is_dir) return 0;
    if (memcmp(a->method, "-lh", 3) || (m != '0' && (m < '4' || m > '7'))) return -2;
    struct st *s = lha_alloc(sizeof *s);
    if (!s) return -4;
    memset(s, 0, offsetof(struct st, in));
    s->a = a; s->pos = a->data; s->left = a->packed;
    uint16_t crc = 0;
    uint32_t done = 0;
    if (m == '0') {
        while (done < a->size && !rc) {
            uint32_t n = a->size - done < OUT ? a->size - done : OUT;
            if (a->read(a->ctx, s->pos + done, s->win, n) != (int)n) { rc = -1; break; }
            crc = crc16(crc, s->win, n);
            rc = out(octx, s->win, n);
            done += n;
        }
    } else {
        int np = m == '7' ? 17 : m == '6' ? 16 : 14, pbit = m >= '6' ? 5 : 4;
        uint32_t block = 0, w = 0;
        memset(s->win, ' ', OUT);
        while (done < a->size && !rc) {
            if (!block) {
                block = get(s, 16);
                if (!block || read_pt(s, 19, 5, 3) || read_c(s) || read_pt(s, np, pbit, -1)) { rc = -3; break; }
            }
            block--;
            int c = sym(s, &s->c);
            if (c < 0 || s->over > 16) { rc = s->over >= 1000 ? -1 : -3; break; }
            if (c < 256) { s->win[w++] = (uint8_t)c; done++; }
            else {
                uint32_t len = (uint32_t)c - 253u;
                int d = sym(s, &s->p);
                if (d < 0) { rc = -3; break; }
                uint32_t dist = d ? (1u << (d - 1)) + get(s, d - 1) : 0;
                if (len > a->size - done) len = a->size - done;
                done += len;
                for (uint32_t from = w - dist - 1u; len--; from++) {
                    s->win[w++] = s->win[from & (OUT - 1)];
                    if (w == OUT) { crc = crc16(crc, s->win, OUT); rc = out(octx, s->win, OUT); w = 0; if (rc) break; }
                }
                continue;
            }
            if (w == OUT) { crc = crc16(crc, s->win, OUT); rc = out(octx, s->win, OUT); w = 0; }
        }
        if (!rc && w) { crc = crc16(crc, s->win, w); rc = out(octx, s->win, w); }
    }
    if (!rc && crc != a->crc) rc = -3;
    lha_free(s);
    return rc;
}
