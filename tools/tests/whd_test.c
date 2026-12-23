/* host test of F12 WHDLOAD (bm_whd.c, bm_lha.c)
 *   whd_test start IMG LHA [ROM]   puts LHA on the card image, asks for it as the menu does and starts it
 *   whd_test list LHA              every file's checksum
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../machine/arm/bm_fat.h"
#include "../../machine/arm/bm_lha.h"
#include "../../machine/arm/bm_whd.h"
extern FILE *sd_img;
static uint8_t *rom; static long romn;
static uint8_t *slurp(const char *p, long *n) { FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); } fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f); uint8_t *b = malloc((size_t)*n + 1); if (fread(b, 1, (size_t)*n, f) != (size_t)*n) exit(2); fclose(f); return b; }
int bm_cfg_rom_n(void) { return rom ? 1 : 0; }
void bm_cfg_rom_ver(int i, int *v, int *r) { (void)i; *v = rom[12] << 8 | rom[13]; *r = rom[14] << 8 | rom[15]; }
uint8_t *bm_cfg_rom_image(int i, uint32_t *n) { (void)i; uint8_t *b = malloc((size_t)romn); memcpy(b, rom, (size_t)romn); *n = (uint32_t)romn; return b; }
void bm_cfg_rom_free(uint8_t *p) { free(p); }
static uint8_t *A; static long An;
static int rd(void *c, uint64_t o, void *b, uint32_t n) { (void)c; if (o >= (uint64_t)An) return 0; if (n > An - (long)o) n = (uint32_t)(An - (long)o); memcpy(b, A + o, n); return (int)n; }
static int wr(void *c, const uint8_t *d, uint32_t n) { (void)d; *(uint32_t *)c += n; return 0; }
static void must(int ok, const char *w) { if (!ok) { printf("FAIL %s\n", w); exit(1); } }
static void add(const char *dir, const char *name, const void *d, uint32_t n)
{ bm_file_t f; char p[256]; snprintf(p, sizeof p, "%s/%s", dir, name); if (bm_fat_find(p, &f)) must(!bm_fat_create(dir, name, 0, &f), p); must(!bm_fat_write_at(&f, 0, d, n), p); }
int main(int c, char **v)
{
    if (c > 2 && !strcmp(v[1], "list")) {
        int bad = 0;
        for (int i = 2; i < c; i++) {
            A = slurp(v[i], &An);
            bm_lha_t a = { .read = rd };
            int r, n = 0;
            while ((r = bm_lha_next(&a)) == 1) { uint32_t s = 0; int e = bm_lha_unpack(&a, wr, &s); n++; if (e || (!a.is_dir && s != a.size)) { printf("BAD %s: %s %s %d\n", v[i], a.name, a.method, e); bad++; } }
            if (r || !n) { printf("BAD %s: end %d after %d\n", v[i], r, n); bad++; }
            free(A);
        }
        printf("%d archives, %d bad\n", c - 2, bad);
        return bad != 0;
    }
    must(c > 3, "arguments");
    if (c > 4) rom = slurp(v[4], &romn);
    sd_img = fopen(v[2], "r+b"); must(!!sd_img && !bm_fat_mount(1), "mount");
    bm_file_t f; long n; uint8_t *b = slurp(v[3], &n);
    const char *nm = strrchr(v[3], '/'); nm = nm ? nm + 1 : v[3];
    char p[300];
    if (bm_fat_find("amiga", &f)) { bm_fat_create("", "amiga", 1, &f); bm_fat_create("amiga", "whdload", 1, &f); bm_fat_create("amiga", "sys", 1, &f); }
    add("amiga/whdload", nm, b, (uint32_t)n);
    snprintf(p, sizeof p, "amiga/whdload/%s", nm);
    if (bm_fat_find(WHD_BOOT, &f)) { must(bm_whd_request(p) == -6, "no WHDLoad is told"); bm_fat_create("amiga/sys", "whdload", 1, &f); bm_fat_create(WHD_BOOT, "C", 1, &f); add(WHD_BOOT "/C", "WHDLoad", "x", 1); }
    must(!bm_whd_take(), "nothing asked for");
    must(!bm_whd_request(p) && bm_whd_take() == 1, "request");
    must(bm_fat_find(WHD_REQ, &f) != 0, "only once");
    printf("%s", bm_whd_prepare());
    static char t[2000]; must(!bm_fat_find(WHD_BOOT "/S/Startup-Sequence", &f), "script");
    t[bm_fat_read(&f, t, 1999)] = 0; printf("%s", t);
    return strstr(t, "C:WHDLoad SLAVE") || strstr(t, "C:WHDLoad Slave") || strstr(t, "C:WHDLoad slave") ? 0 : strstr(t, "C:WHDLoad ") ? 0 : 1;
}
