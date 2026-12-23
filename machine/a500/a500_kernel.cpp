/* 2W_Amiga: the cycle-exact A500 inside the Pi4000 kernel (A500_MODE). The
 * chipset loop on core 3 (aga_glue.c) calls a500_step where it would run the
 * chipset alone; core 0 draws the lines instead of running the JIT.
 * Called with the glue's chipset lock held, unless it says otherwise.
 * SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
extern "C" {
void kprintf(const char *fmt, ...);

uint8_t aga_virtual_ciaa_buttons(void);
int frf_vcia_keyboard_pop(uint8_t *raw);
void a500_nap_on(void), a500_nap(void);         /* aga_glue.c: sleep until the next timer event or sev */
}
#define A500_KERNEL
#define A500_SAY kprintf
[[noreturn]] static void a500_fatal(int why);
#define A500_FATAL(n) a500_fatal(n)
#include "a500_core.h"
#include "a500_rt.h"
#include "a500_hd_rom.h"
[[noreturn]] static void a500_fatal(int why) { kprintf("[A500] fatal %d\n", why); for (;;) __asm__ volatile("wfe"); }

static uint8_t buttons() { return aga_virtual_ciaa_buttons() & 0xC0; }

static uint8_t *xmem;                           /* the queue of lines between core 3 and core 0 */
static volatile uint32_t drawing, parked = 1;   /* core 3: core 0 may draw; core 0: it does not */
static volatile uint32_t want_start;
static bool started;
static uint64_t goal;

/* bm_hd.c: a clean page for a start of the Amiga, NULL when there are no drives */
extern "C" volatile uint8_t *bm_hd_a500_page(uint32_t *size);
static void hd_new() {
    hd_page = bm_hd_a500_page(&hd_page_n);
    hd_rom = hd_page ? hd_rom_image : nullptr; hd_rom_n = sizeof hd_rom_image;
}
static void hd_say(uint8_t c) {
    static char l[100]; static unsigned n;
    if (c != '\n') l[n++] = (char)c;
    if (c == '\n' || n == sizeof l - 1) { l[n] = 0; n = 0; kprintf("%s\n", l); }
}
static const uint8_t *volatile want_rom;        /* another Kickstart for the next start */

static volatile int want_speed;                 /* the menu's: 0-3 = 7, 14, 28, 56 MHz */

/* core 3 waits for core 0, which may be asleep: wake it */
static void idle() { __asm__ volatile("sev; yield"); }
static uint8_t *aligned(size_t n) { uint8_t *p = (uint8_t *)calloc(1, n + 64); return p ? (uint8_t *)(((uintptr_t)p + 63) & ~(uintptr_t)63) : nullptr; }

extern "C" {
/* the fast RAM's size in MB, from A500.uae (bm_cfg.c). Its memory is what the
   A4000's Zorro III board has (128 MB); that board is not there in this mode. */
int a500_fast_mb;
extern uintptr_t frf_z3ram_phys;
extern void *tlsf; void tlsf_add_memory(void *t, void *memory, uintptr_t size);
static void fast_init() {
    /* its second 16 MB for the kernel itself: this kernel is bigger than the
       A4000's, and what was left of its own 32 MB was not enough */
    if (frf_z3ram_phys) {
        void *more = (void *)(0xffffff9000000000ull + frf_z3ram_phys + (16u << 20));
        memset(more, 0, 16u << 20);
        tlsf_add_memory(tlsf, more, 16u << 20);
    }
    int mb = a500_fast_mb;
    if (mb != 1 && mb != 2 && mb != 4 && mb != 8) return;
    if (!frf_z3ram_phys) { kprintf("[A500] no memory for %d MB fast RAM\n", mb); return; }
    fast = (uint8_t *)(0xffffff9000000000ull + frf_z3ram_phys);
    fast_size = (u32)mb << 20;
    memset(fast, 0, fast_size);
}
/* core 0, after aga_create, the hooks and the framebuffers; no lock yet */
int a500_init(aga_t *a, uint8_t *chip_ram, uint32_t chip_bytes) {
    aga = a; chip = chip_ram; chip_size = chip_bytes >= 0x100000 ? 0x100000 : 0x80000;
    slow = aligned(0x80000); xmem = aligned(aga_x_render_size());
    if (!slow || !xmem || chip_bytes < 0x80000) { kprintf("[A500] no memory\n"); return -1; }
    fast_init();
    machine_reset();
    return 0;
}
/* any core; core 3 takes it before its next step */
void a500_speed_set(int s) { __atomic_store_n(&want_speed, s < 0 ? 0 : s > 3 ? 3 : s, __ATOMIC_RELEASE); }
/* core 0: the Kickstart is there (512 KB at image), the 68000 may start.
   From now on this core draws. */
void a500_core0(const uint8_t *image) {
    rom = image;
    hd_new(); hd_new();                         /* both pages are mapped here, not on core 3 */
    kprintf("[A500] %s at %d MHz and %s (cycle exact): Kickstart %d.%d, %d KB chip + 512 KB slow + %d MB fast RAM\n",
            hd_rom ? "68010" : "68000", 7 << want_speed, aga_x_ecs ? "ECS" : "OCS", w(rom + 12), w(rom + 14), (int)(chip_size >> 10), (int)(fast_size >> 20));
    __atomic_store_n(&want_start, 1u, __ATOMIC_RELEASE);
    /* drawing takes about a quarter of the time: asleep in between, not
       spinning (a Zero 2 W got past 80 C and was slowed down) */
    a500_nap_on();
    for (;;) {
        if (!__atomic_load_n(&drawing, __ATOMIC_ACQUIRE)) {
            __atomic_store_n(&parked, 1u, __ATOMIC_RELEASE);
            while (!__atomic_load_n(&drawing, __ATOMIC_ACQUIRE)) a500_nap();
            __atomic_store_n(&parked, 0u, __ATOMIC_RELEASE);
        }
        if (!aga_x_render_poll(aga)) a500_nap();
    }
}
/* core 3: every line given to core 0 is in the picture */
void a500_drain(void) { if (started) aga_x_render_drain(aga); }
/* core 3, before anything resets the chipset */
void a500_stop(void) {
    if (!started) return;
    aga_x_render_drain(aga);
    __atomic_store_n(&drawing, 0u, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&parked, __ATOMIC_ACQUIRE)) idle();
    started = false;
}
/* any core: the Kickstart (512 KB) from the next reset on */
void a500_rom_set(const uint8_t *image) { __atomic_store_n(&want_rom, image, __ATOMIC_RELEASE); }
int a500_wants_start(void) { return __atomic_load_n(&want_start, __ATOMIC_ACQUIRE) != 0; }
/* core 3, after a500_stop: from the reset vectors. RAM and floppies stay. */
void a500_start(void) {
    __atomic_store_n(&want_start, 0u, __ATOMIC_RELEASE);
    if (!rom) return;
    if (const uint8_t *r = __atomic_exchange_n(&want_rom, nullptr, __ATOMIC_ACQ_REL)) rom = r;
    hd_new();
    machine_reset();
    memset(xmem, 0, aga_x_render_size());
    aga_x_render_start(aga, xmem, idle);
    __atomic_store_n(&drawing, 1u, __ATOMIC_RELEASE);
    while (__atomic_load_n(&parked, __ATOMIC_ACQUIRE)) idle();
    cpu->reset();
    goal = now; started = true;
}
/* core 3: cck colour clocks. paused: the 68000 stands still, chipset and CIAs go on */
void a500_step(int cck, int paused) {
    uint8_t raw;
    int s = __atomic_load_n(&want_speed, __ATOMIC_ACQUIRE);
    if (s != speed) cpu_clock(s);
    while (kbd.wr - kbd.rd < sizeof kbd.q && frf_vcia_keyboard_pop(&raw)) kbd_key(raw);
    if (!started || paused) { run(cck); goal = now; return; }
    kbd_run();
    goal += (unsigned)cck;
    a500_run(goal);
}
void a500_disk_index(void) { index_pulse(); }
int a500_led(void) { return !(cia_a_pra() & 2); }               /* power LED bright = the audio filter is on */
void a500_state(uint32_t *pc, uint32_t *sr) { *pc = cpu->getPC0(); *sr = cpu->getSR(); }
}
