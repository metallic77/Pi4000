/* bm_whd.c — Pi4000: F12 WHDLOAD. Starts a WHDLoad game from its .lha, no
 * Workbench: the menu notes the game and restarts the Pi, and the start gives
 * the Amiga two folder drives instead of its own: DH0 with nothing but WHDLoad
 * and a start script, DH1 with the game. The archive is unpacked once and
 * stays (saved games are in there); a changed archive is unpacked again.
 *
 * SPDX-License-Identifier: MIT
 */
#include "bm_whd.h"
#include "bm_lha.h"
#include "bm_fat.h"
#include <stddef.h>
#include <string.h>
#ifdef BM_FAT_HOST_TEST
#include <stdio.h>
#include <stdlib.h>
#define kprintf printf
#define w_alloc(n) calloc(1, n)
#define w_free(p) free(p)
#else
#include <support.h>
#include <tlsf.h>
extern void *tlsf;
#define w_alloc(n) ({ void *_p = tlsf_malloc(tlsf, (n)); if (_p) memset(_p, 0, (n)); _p; })
#define w_free(p) tlsf_free(tlsf, (p))
#endif

/* bm_cfg.c: the ROMs of amiga/rom (Amiga Forever's decoded) */
extern int bm_cfg_rom_n(void);
extern void bm_cfg_rom_ver(int i, int *ver, int *rev);
extern uint8_t *bm_cfg_rom_image(int i, uint32_t *size);
extern void bm_cfg_rom_free(uint8_t *p);

int bm_whd_active;
static char game[160], uae[256];

static char lc(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int ieqn(const char *a, const char *b, int n)
{
    for (int i = 0; i < n; i++) { if (lc(a[i]) != lc(b[i])) return 0; if (!a[i]) return 1; }
    return 1;
}
static int ends(const char *s, const char *e)
{
    int l = (int)strlen(s), k = (int)strlen(e);
    return l >= k && ieqn(s + l - k, e, k + 1);
}
static void cat(char *d, int max, const char *s)
{
    int k = (int)strlen(d);
    while (*s && k < max - 1) d[k++] = *s++;
    d[k] = 0;
}
static void set(char *d, int max, const char *a, const char *b, const char *c) { d[0] = 0; cat(d, max, a); cat(d, max, b); cat(d, max, c); }
static void catn(char *d, int max, uint32_t v)
{
    char b[12]; int i = 11;
    b[i] = 0;
    do b[--i] = (char)('0' + v % 10); while (v /= 10);
    cat(d, max, b + i);
}

/* a folder with the ones above it */
static int mkdirs(const char *path)
{
    char p[256], up[256];
    bm_file_t f;
    if (!bm_fat_find(path, &f)) return f.is_dir ? 0 : -1;
    for (int i = 0;; i++) {
        if (path[i] && path[i] != '/') { if (i < 254) p[i] = path[i]; else return -1; continue; }
        p[i] = 0;
        if (bm_fat_find(p, &f)) {
            int k = i;
            while (k > 0 && p[k - 1] != '/') k--;
            memcpy(up, p, (size_t)i + 1);
            up[k ? k - 1 : 0] = 0;
            int r = bm_fat_create(up, p + k, 1, &f);
            if (r) return r;
        } else if (!f.is_dir) return -1;
        if (!path[i]) return 0;
        p[i] = '/';
    }
}
static int make(const char *path, bm_file_t *f)          /* a new file, or the old one emptied */
{
    char up[256];
    if (!bm_fat_find(path, f)) return f->is_dir ? -1 : f->size ? bm_fat_truncate(f, 0) : 0;
    int k = (int)strlen(path);
    if (k > 254) return -1;
    memcpy(up, path, (size_t)k + 1);
    while (k > 0 && up[k - 1] != '/') k--;
    if (k) up[k - 1] = 0; else up[0] = 0;
    return bm_fat_create(up, path + k, 0, f);
}
static int put(const char *path, const void *d, uint32_t n)
{
    bm_file_t f;
    int r = make(path, &f);
    return r ? r : bm_fat_write_at(&f, 0, d, n);
}
static int load(const char *path, char *b, int max)      /* a text, 0 at its end */
{
    bm_file_t f;
    if (bm_fat_find(path, &f) || f.is_dir) return -1;
    int n = bm_fat_read(&f, b, (uint32_t)max - 1);
    if (n < 0) return -1;
    b[n] = 0;
    return n;
}

int bm_whd_request(const char *lha)
{
    bm_file_t f;
    char t[200];
    bm_fat_invalidate();
    if (bm_fat_find(WHD_BOOT "/C/WHDLoad", &f) || f.is_dir) return -6;
    set(t, sizeof t, lha, "\n", "");
    return put(WHD_REQ, t, (uint32_t)strlen(t)) ? -1 : 0;
}

int bm_whd_take(void)
{
    char t[200];
    int n = load(WHD_REQ, t, sizeof t);
    if (n < 0) return 0;
    bm_fat_delete(WHD_REQ);                  /* once: the next start is the usual one */
    const char *p = t;
    if (!*p || *p == '\n') return 0;
    int k = 0;
    for (; *p && *p != '\n' && k < (int)sizeof game - 1; p++) game[k++] = *p;
    game[k] = 0;
    bm_whd_active = 1;
    kprintf("[WHD] start %s\n", game);
    return 1;
}

/* ---- the icon's tool types ------------------------------------------------ */

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* Only options WHDLoad knows: one unknown word and it starts nothing. An icon
   also holds pictures, notes and options switched off with () or ; */
static int known(const char *s, int n)
{
    static const char *const k[] = {
        "slave", "preload", "data", "savedir", "custom", "custom1", "custom2", "custom3", "custom4", "custom5",
        "buttonwait", "ntsc", "pal", "dblntsc", "dblpal", "novbrmove", "nocache", "cache", "dcache", "branchcache",
        "storebuffer", "superscalar", "chipnocache", "nommu", "mmu", "noresint", "noautovec", "notraphandler",
        "nofilter", "nowritecache", "nomemreverse", "quitkey", "expchip", "nodma", NULL };
    for (int i = 0; k[i]; i++) if ((int)strlen(k[i]) == n && ieqn(s, k[i], n)) return i + 1;
    return 0;
}
/* they are a count (n + 1) * 4, then each with its length and a 0 at the end */
int bm_whd_icon_args(const uint8_t *d, uint32_t n, char *out, int max)
{
    for (uint32_t i = 0; i + 12 < n; i++) {
        uint32_t c = be32(d + i);
        if (c < 8 || c > 8000 || c % 4) continue;
        uint32_t p = i + 4, k = 0;
        int slave = 0;
        for (; k < c / 4 - 1; k++) {
            if (p + 4 > n) break;
            uint32_t l = be32(d + p);
            if (!l || l > 1000 || l > n - p - 4 || d[p + 3 + l]) break;
            if (l > 6 && ieqn((const char *)d + p + 4, "slave=", 6)) slave = 1;
            p += 4 + l;
        }
        if (k < c / 4 - 1 || !slave) continue;
        out[0] = 0;
        p = i + 4;
        uint64_t had = 0;                         /* the same option twice is one too many as well */
        for (k = 0; k < c / 4 - 1; k++) {
            uint32_t l = be32(d + p);
            const char *s = (const char *)d + p + 4;
            p += 4 + l;
            int w = 0;
            while (s[w] && s[w] != '=') w++;
            int o = known(s, w);
            if (!o || had >> o & 1 || strlen(s) > 120 || (int)strlen(out) + 130 > max) continue;
            had |= 1ull << o;
            if (out[0]) cat(out, max, " ");
            if (!s[w]) { cat(out, max, s); continue; }
            char key[24];
            memcpy(key, s, (size_t)w); key[w] = 0;
            cat(out, max, key); cat(out, max, "=\"");
            for (const char *q = s + w + 1; *q; q++) {
                char e[3] = { *q, 0, 0 };
                if (*q == '"' || *q == '*') { e[0] = '*'; e[1] = *q; }
                cat(out, max, e);
            }
            cat(out, max, "\"");
        }
        return 1;
    }
    return 0;
}

/* ---- unpacking ------------------------------------------------------------ */

#define CAND 48
struct work {
    bm_file_t in, out;
    uint32_t at;
    int err;
    int nslave, nicon;
    char slave[CAND][160], icon[CAND][160];     /* paths in the game's folder */
};
static int rd(void *c, uint64_t off, void *b, uint32_t n)
{
    struct work *w = c;
    if (off >= w->in.size) return 0;
    return bm_fat_read_at(&w->in, off, b, n);
}
static int wr(void *c, const uint8_t *d, uint32_t n)
{
    struct work *w = c;
    int r = bm_fat_write_at(&w->out, w->at, d, n);
    w->at += n;
    return r;
}
/* names the card cannot hold; ".." never leaves the folder */
static void clean(char *p)
{
    for (char *q = p, *s = p;; q++) {
        if (*q && *q != '/') { if ((unsigned char)*q < 0x20 || strchr("\"*:<>?|", *q)) *q = '_'; continue; }
        if (q - s <= 2 && *s == '.') for (char *r = s; r < q; r++) *r = '_';
        if (!*q) return;
        s = q + 1;
    }
}

static int unpack(struct work *w, const char *root)
{
    bm_lha_t *a = w_alloc(sizeof *a);
    if (!a) return -4;
    a->read = rd; a->ctx = w;
    int r, files = 0, bad = 0;
    char last[256] = "";
    while ((r = bm_lha_next(a)) == 1) {
        char p[256];
        if (!a->name[0]) continue;
        clean(a->name);
        if (strlen(root) + strlen(a->name) > 250) { bad++; continue; }
        set(p, sizeof p, root, "/", a->name);
        if (a->is_dir) { if (mkdirs(p)) bad++; continue; }
        char up[256];
        int k = (int)strlen(p);
        memcpy(up, p, (size_t)k + 1);
        while (k > 0 && up[k - 1] != '/') k--;
        up[k - 1] = 0;
        if (strcmp(up, last)) { if (mkdirs(up)) { r = -5; break; } memcpy(last, up, sizeof last); }
        w->at = 0;
        r = make(p, &w->out);
        if (!r) r = bm_lha_unpack(a, wr, w);
        if (r) {
            kprintf("[WHD] %s (%s): %d\n", a->name, a->method, r);
            if (r == -2 || r == -3) { bad++; bm_fat_delete(p); continue; }
            break;                                /* the card: full, or an error */
        }
        files++;
        if (strlen(a->name) < 160) {
            if (ends(a->name, ".slave") && w->nslave < CAND) cat(w->slave[w->nslave++], 160, a->name);
            if (ends(a->name, ".info") && w->nicon < CAND) cat(w->icon[w->nicon++], 160, a->name);
        }
    }
    w_free(a);
    kprintf("[WHD] %d files unpacked, %d not, %d\n", files, bad, r);
    return r < 0 ? r : files ? bad ? 1 : 0 : -3;
}

static void dir_of(const char *p, char *d, int max)
{
    int k = (int)strlen(p);
    while (k > 0 && p[k - 1] != '/') k--;
    if (k > max) k = max;
    memcpy(d, p, (size_t)k);
    d[k ? k - 1 : 0] = 0;
}
/* what to start: "folder\narguments\n". The icon that names a slave which is
   there; without one, the first slave */
static int choose(struct work *w, const char *root, char *out, int max)
{
    char d[160], p[256], args[600];
    for (int i = 0; i < w->nicon; i++) {
        bm_file_t f;
        set(p, sizeof p, root, "/", w->icon[i]);
        if (bm_fat_find(p, &f) || f.size > 400000u) continue;
        uint8_t *b = w_alloc((uint32_t)f.size + 1u);
        if (!b) continue;
        int ok = bm_fat_read(&f, b, (uint32_t)f.size) == (int)f.size && bm_whd_icon_args(b, (uint32_t)f.size, args, sizeof args);
        w_free(b);
        if (!ok) continue;
        dir_of(w->icon[i], d, sizeof d - 1);
        int there = 0;
        const char *s = args;
        while (*s && !ieqn(s, "slave=\"", 7)) s++;
        if (*s) {
            char q[200], want[128];
            int k = 0;
            for (s += 7; *s && *s != '"' && k < 126; s++) want[k++] = *s;
            want[k] = 0;
            set(q, sizeof q, d, d[0] ? "/" : "", want);
            for (int j = 0; j < w->nslave; j++) if (ieqn(q, w->slave[j], 200)) there = 1;
        }
        if (!there) continue;
        set(out, max, d, "\n", args); cat(out, max, "\n");
        return 0;
    }
    if (!w->nslave) return -1;
    dir_of(w->slave[0], d, sizeof d - 1);
    const char *n = w->slave[0] + (d[0] ? strlen(d) + 1 : 0);
    set(out, max, d, "\nSLAVE=\"", n); cat(out, max, "\" PRELOAD\n");
    return 0;
}

/* ---- the Kickstarts games ask for ------------------------------------------ */

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = ~0u;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1;
    }
    return ~c;
}
static const struct { uint32_t crc; uint16_t ver, rev; const char *name; } kicks[] = {
    { 0xA6CE1636u, 33, 180, "kick33180.A500" },  { 0xC4F0F55Fu, 34, 5, "kick34005.A500" },
    { 0xC3BDB240u, 37, 175, "kick37175.A500" },  { 0x6C9B07D2u, 39, 106, "kick39106.A1200" },
    { 0xFC24AE0Du, 40, 63, "kick40063.A600" },   { 0x1483A091u, 40, 68, "kick40068.A1200" },
    { 0xD6BAE334u, 40, 68, "kick40068.A4000" },
};
#define NKICK (int)(sizeof kicks / sizeof kicks[0])
static void kickstarts(void)
{
    char p[96];
    bm_file_t f;
    if (mkdirs(WHD_BOOT "/Devs/Kickstarts")) return;
    for (int i = 0; i < bm_cfg_rom_n(); i++) {
        int v, r, miss = 0;
        bm_cfg_rom_ver(i, &v, &r);
        for (int k = 0; k < NKICK; k++)
            if (kicks[k].ver == v && kicks[k].rev == r) {
                set(p, sizeof p, WHD_BOOT "/Devs/Kickstarts/", kicks[k].name, "");
                if (bm_fat_find(p, &f) || f.size < 262144u) miss = 1;
            }
        if (!miss) continue;
        uint32_t n = 0;
        uint8_t *b = bm_cfg_rom_image(i, &n);
        if (!b) continue;
        const uint8_t *q = b;
        if (n == 524288u && !memcmp(b, b + 262144u, 262144u)) { q = b + 262144u; n = 262144u; }   /* 1.x twice in 512 KB */
        uint32_t c = crc32(q, n);
        for (int k = 0; k < NKICK; k++)
            if (kicks[k].crc == c) {
                set(p, sizeof p, WHD_BOOT "/Devs/Kickstarts/", kicks[k].name, "");
                int e = 0;
                if (bm_fat_find(p, &f) || f.size != n) { e = put(p, q, n); if (e) bm_fat_delete(p); }
                kprintf("[WHD] %s from amiga/rom: %d\n", kicks[k].name, e);
            }
        bm_cfg_rom_free(b);
    }
}

/* ---- the start ------------------------------------------------------------- */

/* what the start script shows when there is no game to start */
static void script(const char *dir, const char *args, const char *fail)
{
    char t[1400];
    set(t, sizeof t, "FailAt 21\n", "", "");
    if (fail) { cat(t, sizeof t, "Echo \"WHDLOAD: "); cat(t, sizeof t, fail); cat(t, sizeof t, "\"\nAsk \"Press Return\"\n"); }
    else {
        cat(t, sizeof t, "CD \"DH1:"); cat(t, sizeof t, dir);
        cat(t, sizeof t, "\"\nC:WHDLoad "); cat(t, sizeof t, args);
        cat(t, sizeof t, "\nIf WARN\n  Ask \"Press Return\"\nEndIf\n");
    }
    cat(t, sizeof t, "Echo >DH0:" WHD_QUIT " \"\"\n");
    if (mkdirs(WHD_BOOT "/S") || put(WHD_BOOT "/S/Startup-Sequence", t, (uint32_t)strlen(t)))
        kprintf("[WHD] the start script could not be written\n");
}

const char *bm_whd_prepare(void)
{
    char stem[164], root[160], mark[160], head[64], t[1000];
    int b = 0;
    for (int i = 0; game[i]; i++) if (game[i] == '/') b = i + 1;
    set(stem, sizeof stem - 4, game + b, "", "");
    if (ends(stem, ".lha") || ends(stem, ".lzh")) stem[strlen(stem) - 4] = 0;
    while (stem[0] && (stem[strlen(stem) - 1] == '.' || stem[strlen(stem) - 1] == ' ')) stem[strlen(stem) - 1] = 0;
    if (strlen(stem) > 70) {                      /* a drive's path has 95 characters; the number keeps two long names apart */
        uint32_t c = crc32((const uint8_t *)stem, (uint32_t)strlen(stem)) % 100000u;
        stem[60] = 0;
        cat(stem, sizeof stem, "~"); catn(stem, sizeof stem, c);
    }
    set(root, sizeof root, WHD_GAMES "/", stem, "");
    set(mark, sizeof mark, root, ".txt", "");
    set(uae, sizeof uae, "filesystem2=rw,DH0:WHDBoot:" WHD_BOOT ",10\nfilesystem2=rw,DH1:WHDGame:", root, ",-128\n");
    bm_fat_delete(WHD_BOOT "/" WHD_QUIT);
    kickstarts();

    struct work *w = w_alloc(sizeof *w);
    const char *fail = "no memory";
    char *dir = t, *args = NULL;
    if (w) {
        if (bm_fat_find(game, &w->in) || w->in.is_dir) fail = "the archive is not on the card";
        else {
            head[0] = 0;                          /* the archive this was unpacked from */
            catn(head, sizeof head, (uint32_t)w->in.size); cat(head, sizeof head, " ");
            catn(head, sizeof head, w->in.mtime); cat(head, sizeof head, "\n");
            int k = (int)strlen(head);
            if (load(mark, t, sizeof t) > k && !memcmp(t, head, (size_t)k)) dir = t + k;
            else {
                bm_fat_delete(mark);
                int r = mkdirs(root);
                if (!r) r = unpack(w, root);
                memcpy(t, head, (size_t)k + 1);
                if (r == -221) fail = "the card is full", dir = NULL;
                else if (r < 0) fail = "the archive could not be unpacked", dir = NULL;
                else if (choose(w, root, t + k, (int)sizeof t - k)) fail = "no WHDLoad game in the archive", dir = NULL;
                else { dir = t + k; if (!r) put(mark, t, (uint32_t)strlen(t)); }
            }
            if (dir) {
                char *e = strchr(dir, '\n');
                if (e) { *e = 0; args = e + 1; e = strchr(args, '\n'); if (e) *e = 0; }
                if (args && *args) fail = NULL;
            }
        }
        w_free(w);
    }
    if (fail) kprintf("[WHD] %s\n", fail);
    else kprintf("[WHD] in \"%s\": WHDLoad %s\n", dir, args);
    mkdirs(root);
    script(dir, args, fail);
    return uae;
}
