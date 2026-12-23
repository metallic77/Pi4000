/* 2W_Amiga: cycle-exact A500 (68000 + OCS, 512K chip + 512K slow, Kick 1.3).
 * Moira (MIT, moira/) runs the 68000; before every bus access it calls sync(),
 * which steps the chipset core by the same number of colour clocks, so both
 * are on one clock. A chip/slow/custom access waits for a colour clock no DMA
 * has taken. SPDX-License-Identifier: GPL-2.0-only
 *
 *   a500 kick13.rom disk.adf frames outprefix [shot frame ...]
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cassert>
#define A500_SAY(...) fprintf(stderr, __VA_ARGS__)
#ifndef A500_PI                      /* pi/main.cpp includes this file and has its own main */
#include <thread>
#include <atomic>
#endif
#include "a500_core.h"

static uint16_t ext_read(void *, uint32_t reg) { if (reg == 0x00C && getenv("X_JOYDAT")) return strtol(getenv("X_JOYDAT"), 0, 16); if (reg == 0x00C && joy) { int f = aga_frame_count(aga); return f % 400 < 250 ? 0x0003 : f % 400 < 300 ? 0x0300 : 0; } return reg == 0x016 ? 0xFF00 : reg == 0x018 ? 0x3000 : 0; }
static void disk_index(void *, int) { index_pulse(); }

/* one line a frame: 68000 clock and pc, picture, chip RAM - to compare two builds */
#ifdef __AARCH64EB__
#define MIX_LE w = __builtin_bswap64(w)
#else
#define MIX_LE
#endif
static uint64_t mix(uint64_t h, const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; uint64_t w; for (; n >= 8; n -= 8, b += 8) { memcpy(&w, b, 8); MIX_LE; h = (h ^ w) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; } return h; }
#ifndef A500_PI
static void shot(const char *pre, int n) {
    aga_x_render_drain(aga);
    char name[512]; snprintf(name, sizeof name, "%s_%05d.ppm", pre, n);
    FILE *o = fopen(name, "wb"); if (!o) return;
    fprintf(o, "P6\n%d %d\n255\n", AGA_OUT_W, AGA_OUT_H);
    const uint32_t *fb = aga_framebuffer(aga);
    for (int i = 0; i < AGA_OUT_W * AGA_OUT_H; i++) { uint8_t p[3] = { (uint8_t)(fb[i] >> 16), (uint8_t)(fb[i] >> 8), (uint8_t)fb[i] }; fwrite(p, 1, 3, o); }
    fclose(o);
}
static FILE *hashf;
static void hash_frame(int fr) {
    uint64_t c = (uint64_t)cpu->getClock();
    aga_x_render_drain(aga);
    fprintf(hashf, "%d %llu %06x %016llx %016llx\n", fr, (unsigned long long)c, cpu->getPC0(),
            (unsigned long long)mix(1, aga_framebuffer(aga), AGA_OUT_W * AGA_OUT_H * 4), (unsigned long long)mix(1, chip, chip_size));
}
int main(int c, char **v) {
    if (c < 5) return 1;
    FILE *f = fopen(v[1], "rb"); if (!f) { perror(v[1]); return 1; }
    size_t n = fread(rom, 1, sizeof rom, f); fclose(f);
    if (n == 0x40000) memcpy(rom + 0x40000, rom, 0x40000);
    aga_config_t cfg; memset(&cfg, 0, sizeof cfg); cfg.render = 1;
    if (getenv("X_ECS")) aga_x_ecs = 1;
    if (getenv("X_CHIP1M")) { aga_x_ecs = 1; chip_size = 0x100000; }
    if (getenv("X_SPEED")) cpu_clock(atoi(getenv("X_SPEED")));      /* 0-3: 7, 14, 28, 56 MHz */
    if (getenv("X_FAST")) fast_size = (u32)atoi(getenv("X_FAST")) << 20;   /* MB: 1, 2, 4, 8 */
    aga = aga_create(chip, chip_size, &cfg);
    aga_hooks_t h; memset(&h, 0, sizeof h); h.ext_read = ext_read; h.disk_index = disk_index;
    aga_set_hooks(aga, &h); machine_reset();
    std::atomic<bool> stop{false}; std::thread drawer;
    if (!getenv("X_1CORE")) {            /* the lines are drawn on a second core */
        void *mem = calloc(1, aga_x_render_size() + 64); mem = (void *)(((uintptr_t)mem + 63) & ~(uintptr_t)63);
        aga_x_render_start(aga, mem, [] { std::this_thread::yield(); });
        drawer = std::thread([&stop] { while (!stop.load(std::memory_order_relaxed)) if (!aga_x_render_poll(aga)) std::this_thread::yield(); });
    }
    aga_disk_ndrives = 1; if (getenv("X_TURBO")) aga_disk_turbo = atoi(getenv("X_TURBO"));
    static uint8_t adf[901120];
    f = fopen(v[2], "rb"); if (f) { n = fread(adf, 1, sizeof adf, f); fclose(f); aga_disk_insert(aga, 0, adf, sizeof adf, 1); }
    cpu->reset();
    joy = getenv("X_JOY") != 0;
    if (getenv("X_HASH")) hashf = fopen(getenv("X_HASH"), "w");
    FILE *wavf = getenv("X_PCM") ? fopen(getenv("X_PCM"), "wb") : 0;
    int frames = atoi(v[3]), k = 5, last = 0, dumped = 0; bool dbg = getenv("A500_LOG");
    int tf = getenv("X_FRAME") ? atoi(getenv("X_FRAME")) : -1;
    while (aga_frame_count(aga) < frames) {
        cpu_go();
        int fr = aga_frame_count(aga);
        if (fr == tf && !dumped && aga_get_vpos(aga) == 0x60) {   /* mid-picture: the next frame's offsets are not in yet */
            dumped = 1;
            if (getenv("X_DUMP")) { f = fopen(getenv("X_DUMP"), "wb"); fwrite(chip, 1, chip_size, f); fwrite(slow, 1, sizeof slow, f); fclose(f); }
        }
        if (fr != last) {
            if (wavf) { static int16_t b[8192]; int n = aga_audio_pull(aga, b, 4096, 27928); fwrite(b, 4, n, wavf); }   /* s16 stereo, 27928 Hz */
            if (hashf) hash_frame(fr);
            last = fr; trace_on = fr == tf;
#ifdef X_CG
            if (fr == frames - 20) CALLGRIND_START_INSTRUMENTATION;
#endif
            if (dbg && fr % 50 == 0) fprintf(stderr, "f%d pc=%06x sr=%04x dmacon=%04x intena=%04x waits=%llu\n", fr, cpu->getPC0(), cpu->getSR(), aga_peek_dmacon(aga), aga_peek_reg(aga, 0x9A), (unsigned long long)cpu_waits);
            while (k < c && atoi(v[k]) <= fr) { shot(v[4], fr); k++; }
        }
    }
    if (getenv("X_MEM")) {               /* what AmigaOS found: ExecBase's memory list */
        auto rl = [](u32 a) -> u32 { const uint8_t *p = a < chip_size ? chip + a : a >= 0xC00000 && a < 0xC80000 ? slow + (a - 0xC00000) : fast_at && a - fast_at < fast_size ? fast + (a - fast_at) : chip; return (u32)w(p) << 16 | w(p + 2); };
        for (u32 n = rl(rl(4) + 322), k = 0; k < 9 && rl(n); n = rl(n), k++)
            printf("%06x-%06x attr %04x pri %d free %u\n", rl(n + 20), rl(n + 24), rl(n + 12) & 0xFFFF, (int8_t)(rl(n + 8) >> 16), rl(n + 28));
    }
    aga_x_render_drain(aga); stop = true; if (drawer.joinable()) drawer.join();
    if (hashf) fclose(hashf);
    return 0;
}
#endif
