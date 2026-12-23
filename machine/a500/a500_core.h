/* 2W_Amiga: the cycle-exact A500 itself - 68000 (Moira), OCS chipset (the core
 * with A500_EXACT), 8520s, keyboard, memory. Included by a500.cpp (PC),
 * pi/main.cpp (test kernel, through a500.cpp) and a500_kernel.cpp (Pi4000).
 * SPDX-License-Identifier: GPL-2.0-only */
#include "Moira.h"
extern "C" {
#include "aga/chipset.h"
void aga_x_run(aga_t *a, int n); void aga_x_settle(aga_t *a);
size_t aga_x_render_size(void); void aga_x_render_start(aga_t *a, void *mem, void (*idle)(void)); void aga_x_render_drain(aga_t *a); int aga_x_render_poll(aga_t *a);
void aga_x_write(aga_t *a, uint32_t reg, uint16_t v); uint16_t aga_x_read(aga_t *a, uint32_t reg);
typedef struct { int *hpos, *vpos, *ipl, *maxhpos, *ev, *fetch_done; uint64_t *busy; uint8_t *wait; } aga_x_view_t; void aga_x_view(aga_t *a, aga_x_view_t *v);
extern int aga_disk_turbo, aga_disk_ndrives, aga_x_ecs;
}
#ifdef X_CG
#include <valgrind/callgrind.h>
#endif
using namespace moira;

#ifdef A500_KERNEL
static uint8_t *chip, *slow, *fast; static const uint8_t *rom;
#else
static uint8_t chip[0x100000], slow[0x80000], fast[0x800000], rom[0x80000];
#endif
static u32 chip_size = 0x80000;         /* 512 KB, or 1 MB (ECS Agnus) */
/* Fast RAM: a Zorro II board of 1, 2, 4 or 8 MB (0: none). The Kickstart finds it
   at $E80000 and gives it its place, fast_at; until then it is not there. No
   other chip uses this memory, so the 68000 never waits for it and gets it at
   its own full speed, as on an accelerator card. */
static u32 fast_size, fast_at; static uint8_t fast_lo; static bool fast_done;
static aga_t *aga;
static aga_x_view_t X;
static Moira *cpu;
static int ovl = 1, trace_on;
static uint64_t cpu_waits;
/* F12 WHDLOAD (Pi only): the driver of the folder drives as a ROM at $F00000
   and, at $F40000, the memory it shares with the kernel (machine/arm/bm_hd.h).
   Not there in any other start. Not on the 7 MHz bus: like the ROM. */
static const uint8_t *hd_rom; static u32 hd_rom_n, hd_page_n; static volatile uint8_t *hd_page;

/* ---- keyboard --------------------------------------------------------------
   A code goes out bit by bit (about 0.5 ms), then the keyboard waits until the
   68000 has pulled the data line low for a while (CIA-A CRA bit 6 on and off);
   no answer in 143 ms: it goes on (a real one would send it again). */
struct Cia;
static uint64_t now;                    /* colour clocks since the start */
static Cia *kbd_cia;
static struct { uint8_t q[64]; volatile unsigned rd, wr; uint8_t sdr; bool sending, waiting; uint64_t at; } kbd;
static void kbd_ack(uint8_t old, uint8_t cra) {
    if (kbd.waiting && (old & 0x40) && !(cra & 0x40)) { kbd.waiting = false; kbd.at = now + 710; }
}

/* ---- 8520 ---------------------------------------------------------------- */
struct Cia {
    uint8_t pra = 0xFF, prb = 0xFF, ddra = 0, ddrb = 0, cra = 0, crb = 0, icr = 0, imr = 0, sdr = 0;
    uint16_t ta = 0xFFFF, tb = 0xFFFF, la = 0xFFFF, lb = 0xFFFF;
    uint32_t tod = 0, alarm = 0, todl = 0; bool latched = false, stopped = true;
    uint16_t line; /* INTREQ bit */
    void raise(int b) { icr |= b; if (icr & imr & 0x1F) { icr |= 0x80; } }
    void tick() {                       /* one E clock */
        bool ua = false;
        if ((cra & 0x21) == 0x01) { if (ta-- == 0) { ua = true; ta = la; if (cra & 8) cra &= ~1; raise(1); } }
        if (crb & 1) {
            int m = (crb >> 5) & 3;
            if (m == 0 || (m == 2 && ua)) if (tb-- == 0) { tb = lb; if (crb & 8) crb &= ~1; raise(2); }
        }
    }
    /* n E clocks at once */
    void ticks(unsigned n) {
        while (n) {
            unsigned k = n;
            if ((cra & 0x21) == 0x01 && k > ta) k = ta;
            if ((crb & 0x61) == 0x01 && k > tb) k = tb;
            if (k == 0) { tick(); n--; continue; }
            if ((cra & 0x21) == 0x01) ta -= k;
            if ((crb & 0x61) == 0x01) tb -= k;
            n -= k;
        }
    }
    unsigned next() const {             /* E clocks until a timer runs out */
        unsigned k = 1u << 20;
        if ((cra & 0x21) == 0x01) k = ta + 1u;
        if ((crb & 0x61) == 0x01 && tb + 1u < k) k = tb + 1u;
        return k;
    }
    void todtick() { if (stopped) return; tod = (tod + 1) & 0xFFFFFF; if (tod == alarm) raise(4); }
    uint8_t rd(int r) {
        switch (r) {
        case 4: return ta; case 5: return ta >> 8; case 6: return tb; case 7: return tb >> 8;
        case 8: { uint32_t v = latched ? todl : tod; latched = false; return v; }
        case 9: return (latched ? todl : tod) >> 8;
        case 10: if (!latched) { latched = true; todl = tod; } return todl >> 16;
        case 12: return sdr;
        case 13: { uint8_t v = icr; icr = 0; return v; }
        case 14: return cra; case 15: return crb;
        } return 0xFF;
    }
    void wr(int r, uint8_t v) {
        switch (r) {
        case 0: pra = v; break; case 1: prb = v; break; case 2: ddra = v; break; case 3: ddrb = v; break;
        case 4: la = (la & 0xFF00) | v; break;
        case 5: la = (la & 0xFF) | v << 8; if (!(cra & 1)) { ta = la; if (cra & 8) cra |= 1; } break;
        case 6: lb = (lb & 0xFF00) | v; break;
        case 7: lb = (lb & 0xFF) | v << 8; if (!(crb & 1)) { tb = lb; if (crb & 8) crb |= 1; } break;
        case 8: case 9: case 10: {
            int sh = (r - 8) * 8; uint32_t &t = (crb & 0x80) ? alarm : tod;
            t = (t & ~(0xFFu << sh)) | (uint32_t)v << sh;
            if (!(crb & 0x80)) stopped = r != 8;
            break; }
        case 12: sdr = v; if (cra & 0x40) raise(8); break;
        case 13: if (v & 0x80) imr |= v & 0x1F; else imr &= ~(v & 0x1F); raise(0); break;
        case 14: if (v & 0x10) ta = la; if (this == kbd_cia) kbd_ack(cra, v); cra = v & ~0x10; break;
        case 15: if (v & 0x10) tb = lb; crb = v & ~0x10; break;
        }
    }
} ciaa, ciab;
/* E is every fifth colour clock (now). The timers are brought up to
   date when something looks at them or one is about to run out (cia_due). */
static uint64_t edone, cia_due; static bool cia_dirty = true;

static void cia_irq() {
    if (ciaa.icr & 0x80) aga_custom_wput(aga, 0x09C, 0x8008);
    if (ciab.icr & 0x80) aga_custom_wput(aga, 0x09C, 0xA000);
}
#ifdef A500_KERNEL
static uint8_t buttons();               /* CIA-A PRA bits 6 and 7 as the ports give them (low = pressed) */
#else
/* X_JOY: fire now and then and the stick to the right, by the frame number, so games start and move */
static int joy;
static bool fire() { int f = aga_frame_count(aga); return f > 900 && f % 100 < 8; }
static uint8_t buttons() { return joy && fire() ? 0x40 : 0xC0; }
#endif
static uint8_t cia_a_pra() {
    uint8_t v = (ciaa.pra & ciaa.ddra) | (0xFF & ~ciaa.ddra), b = v;
    if (aga_disk_cia_pra(aga, &b)) v = (v & ~0x3C) | (b & 0x3C);
    v &= (uint8_t)(buttons() | 0x3F | ciaa.ddra);
    return v;
}

/* ---- the one clock --------------------------------------------------------- */
static void cia_settle() { unsigned n = (unsigned)(now / 5 - edone); if (n) { ciaa.ticks(n); ciab.ticks(n); edone += n; } }
static void cia_resched() {
    cia_dirty = false;
    if ((ciaa.icr | ciab.icr) & 0x80) { cia_due = (now / 5 + 1) * 5; return; }   /* asserted: every E clock */
    unsigned a = ciaa.next(), b = ciab.next();
    cia_due = (edone + (a < b ? a : b)) * 5;
}
static void run_slow(int n) {
    if (*X.hpos + n < *X.maxhpos && now + (unsigned)n < cia_due) { aga_x_run(aga, n); now += (unsigned)n; return; }
    while (n > 0) {
        int m = n, line = *X.maxhpos - *X.hpos, v = *X.vpos;
        if (m > line) m = line;
        if ((uint64_t)m > cia_due - now) m = (int)(cia_due - now);
        aga_x_run(aga, m); now += (unsigned)m; n -= m;
        if (now == cia_due || cia_dirty) {
            cia_settle();
            if (now % 5 == 0 && ((ciaa.icr | ciab.icr) & 0x80)) cia_irq();
            cia_dirty = true;
        }
        if (m == line) {                /* a new line */
            ciab.todtick(); if (*X.vpos < v) ciaa.todtick();
            if ((ciaa.icr | ciab.icr) & 0x80) { cia_settle(); cia_dirty = true; }
        }
        if (cia_dirty) cia_resched();
    }
}
static inline void run(int n) {
    int h = *X.hpos + n;
    if (h <= *X.ev && now + (unsigned)n < cia_due) { *X.hpos = h; now += (unsigned)n; return; }
    run_slow(n);
}
static inline bool taken() { unsigned h = (unsigned)*X.hpos; return (X.busy[h >> 6] >> (h & 63)) & 1; }
/* The 68000's clock: 7.09 MHz << speed. Two of its clocks at 7 MHz are one
   colour clock; faster, 4, 8 or 16 are. The chipset keeps its own pace. Chip
   and slow RAM, the custom chips and the CIAs are behind the 7 MHz bus as
   before: such an access starts with a colour clock and the next one is two
   later at the earliest (bus_fast). The ROM and the 68000's inner work are at
   its full speed. */
static int speed, half, csh = 1, cmask = 1;
static uint64_t bus_last;
static void cpu_clock(int s) { speed = s; csh = 1 + s; cmask = (2 << s) - 1; half = 0; }
void Moira::sync(int c) { clock += c; half += c; int n = half >> csh; half &= cmask; if (n) run(n); { int l = *X.ipl; if (l != getIPL()) setIPL((u8)l); } }

/* wait until the colour clock just run was free, and take it */
static void bus_fast() {                /* a clock of its own first */
    int n = half ? 2 : 1;
    half = 0;
    if (now + (unsigned)n < bus_last + 2) n = (int)(bus_last + 2 - now);
    run(n);
}
static inline void bus() {
    if (speed) bus_fast();
    if (!taken()) { bus_last = now; return; }
    int n = 0;
    do { *X.wait = (uint8_t)++n; run(1); } while (taken());
    *X.wait = 0; bus_last = now;
    cpu_waits += (unsigned)n;
    cpu->setClock(cpu->getClock() + ((i64)n << csh));
}
static inline void cia_wait() {         /* until E: the access ends with the E cycle */
    if (half && speed) { half = 0; run(1); }
    int n = 3;
    while ((now + (unsigned)n) % 5 != 3) n++;
    run(n); cia_settle(); cia_dirty = true; cia_due = now + 1;      /* what follows may change the timers */
    cpu->setClock(cpu->getClock() + ((i64)n << csh));
}
enum { CHIP, SLOW, CUST, CIA, ROM, NONE, FAST, CONF, DRV };
static inline int kind(u32 a) {
    switch (a >> 19) {
    case 0: case 1: case 2: case 3: return (ovl && a < 0x80000) ? ROM : CHIP;
    case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15:
    case 16: case 17: case 18: case 19: return fast_at && a - fast_at < fast_size ? FAST : NONE;
    case 0x17: return CIA;
    case 0x18: return SLOW;
    case 0x19: case 0x1A: case 0x1B: return CUST;
    case 0x1D: return fast_size && !fast_done ? CONF : NONE;
    case 0x1E: return hd_rom ? DRV : NONE;
    case 0x1F: return ROM;
    } return NONE;
}
static inline u16 w(const uint8_t *p) { return (u16)(p[0] << 8 | p[1]); }
#ifdef A500_KERNEL
static void hd_new(), hd_say(uint8_t c);
/* the first 64 bytes say who may touch the rest: in order with the other core */
static u16 hd_rd(u32 a) {
    a &= 0x7FFFE;
    if (a < 0x40000) return a < hd_rom_n ? w(hd_rom + a) : 0;
    a -= 0x40000; if (a >= hd_page_n) return 0;
    u16 v = (u16)(hd_page[a] << 8 | hd_page[a + 1]);
    if (a < 64) __asm__ volatile("dmb ish" ::: "memory");
    return v;
}
static void hd_wr(u32 a, uint8_t v) {
    a &= 0x7FFFF;
    if (a == 0x3FFFE) { hd_say(v); return; }
    if (a < 0x40000 || (a -= 0x40000) >= hd_page_n) return;
    if (a < 64) __asm__ volatile("dmb ish" ::: "memory");
    hd_page[a] = v;
}
#else
static void hd_new() {}
static u16 hd_rd(u32) { return 0; }
static void hd_wr(u32, uint8_t) {}
#endif
static uint8_t cia_rd(u32 a) {
    int r = (a >> 8) & 15; uint8_t v = 0xFF;
    if (!(a & 0x1000)) v = r == 0 ? cia_a_pra() : r == 1 ? 0xFF : r == 2 ? ciaa.ddra : r == 3 ? ciaa.ddrb : ciaa.rd(r);
    else if (!(a & 0x2000)) v = r == 0 ? 0xFF : r == 1 ? ciab.prb : r == 2 ? ciab.ddra : r == 3 ? ciab.ddrb : ciab.rd(r);
    return v;
}
static void cia_wr(u32 a, uint8_t v) {
    int r = (a >> 8) & 15;
    if (!(a & 0x1000)) { ciaa.wr(r, v); if (r == 0 || r == 2) ovl = (ciaa.ddra & 1) ? (ciaa.pra & 1) : 1; }
    if (!(a & 0x2000)) { ciab.wr(r, v); if (r == 1) aga_disk_cia_prb(aga, v); }
    cia_irq();
}
/* the board before it has its place: 16 bytes, a nibble in each word's top, all
   but the first inverted. Its size, "memory for the system", 2011 (the number
   for boards nobody sells) and 1. */
static u16 conf_rd(u32 a) {
    static const uint8_t b[16] = { 0, 1, 0x80, 0, 2011 >> 8, 2011 & 0xFF };
    unsigned r = (a & 0xFFFF) >> 1, i = r >> 1;
    if (r >= 0x20) return r == 0x20 || r == 0x21 ? 0 : 0xFFFF;      /* $40: no interrupt */
    uint8_t v = i ? (uint8_t)~b[i] : (uint8_t)(0xE0 | (fast_size >> 20 == 1 ? 5 : fast_size >> 20 == 2 ? 6 : fast_size >> 20 == 4 ? 7 : 0));
    return (u16)((r & 1 ? v & 15 : v >> 4) << 12 | 0x0FFF);
}
static void conf_wr(u32 a, uint8_t v) {
    switch (a & 0xFFFE) {
    case 0x4A: fast_lo = v >> 4; break;
    case 0x48: fast_at = (u32)((v & 0xF0) | fast_lo) << 16; fast_done = true; break;
    case 0x4C: fast_done = true; break;                             /* "shut up": not wanted */
    }
}
static void conf_reset() { fast_at = 0; fast_lo = 0; fast_done = false; }
static u16 rd16(u32 a) {
    switch (kind(a)) {
    case CHIP: bus(); return w(chip + (a & (chip_size - 2)));
    case SLOW: bus(); return w(slow + (a & 0x7FFFE));
    case CUST: bus(); return aga_x_read(aga, a & 0x1FE);
    case CIA:  cia_wait(); return (u16)(((a & 0x2000) ? 0xFF : cia_rd(a | 0x1000)) << 8 | ((a & 0x1000) ? 0xFF : cia_rd(a | 0x2000)));
    case ROM:  return w(rom + (a & 0x7FFFE));
    case FAST: return w(fast + (a - fast_at));
    case CONF: bus(); return conf_rd(a);
    case DRV:  return hd_rd(a);
    } return 0;
}
#ifdef X_TRACE
static void tr(u32 a, u16 v) { if (trace_on) fprintf(stderr, "W %03x %04x v=%03x h=%02x pc=%06x a6=%06x\n", a & 0x1FE, v, aga_get_vpos(aga), aga_get_hpos(aga) - 1, cpu->getPC0(), cpu->getA(6)); }
#else
#define tr(a, v) ((void)0)
#endif
static void wr16(u32 a, u16 v) {
    switch (kind(a)) {
    case CHIP: bus(); if (!*X.fetch_done) aga_x_settle(aga); a &= chip_size - 2; chip[a] = v >> 8; chip[a + 1] = (uint8_t)v; break;
    case SLOW: bus(); a &= 0x7FFFE; slow[a] = v >> 8; slow[a + 1] = (uint8_t)v; break;
    case CUST: bus(); tr(a, v); aga_x_write(aga, a & 0x1FE, v); break;
    case CIA:  cia_wait(); cia_wr(a, (uint8_t)v); break;
    case FAST: a -= fast_at; fast[a] = v >> 8; fast[a + 1] = (uint8_t)v; break;
    case CONF: bus(); conf_wr(a, (uint8_t)(v >> 8)); break;
    case DRV:  hd_wr(a, (uint8_t)(v >> 8)); hd_wr(a + 1, (uint8_t)v); break;
    }
}
u8 Moira::read8(u32 a) const {
    if (kind(a) == CIA) { cia_wait(); bool odd = a & 1; if (odd == !(a & 0x1000) || (!odd && !(a & 0x2000))) return cia_rd(a); return 0xFF; }
    u16 v = rd16(a & ~1u); return (a & 1) ? (u8)v : (u8)(v >> 8);
}
u16 Moira::read16(u32 a) const { return rd16(a); }
u32 Moira::read32(u32 a) const { u32 h = rd16(a); return h << 16 | rd16(a + 2); }
void Moira::write8(u32 a, u8 v) const {
    switch (kind(a)) {
    case CHIP: bus(); if (!*X.fetch_done) aga_x_settle(aga); chip[a & (chip_size - 1)] = v; break;
    case SLOW: bus(); slow[a & 0x7FFFF] = v; break;
    case CUST: bus(); tr(a, v); aga_x_write(aga, a & 0x1FE, (u16)(v << 8 | v)); break;
    case CIA:  cia_wait(); cia_wr(a, v); break;
    case FAST: fast[a - fast_at] = v; break;
    case CONF: bus(); if (!(a & 1)) conf_wr(a, v); break;
    case DRV:  hd_wr(a, v); break;
    }
}
void Moira::write16(u32 a, u16 v) const { wr16(a, v); }
void Moira::write32(u32 a, u32 v) const { wr16(a, (u16)(v >> 16)); wr16(a + 2, (u16)v); }
u16 Moira::read16OnReset(u32 a) const { return w(rom + (a & 0x7FFFE)); }
u16 Moira::read16Dasm(u32 a) const { return 0; }
u8 Moira::dsack(u32) const { return 0; }
bool Moira::ciin(u32) const { return false; }
bool Moira::acceptsTasWrite(u32) const { return true; }
bool Moira::handleIllegal(u16, u32 &) { return false; }
bool Moira::handleTrap(u8, u32 &) { return false; }
IrqMode Moira::readIrqVector(u8, u8 *) const { return IrqMode::AUTO; }
void Moira::didResetCPU() {} void Moira::didEnableMMU() {} void Moira::didDisableMMU() {}
void Moira::didHaltCPU() { A500_SAY("68000 HALTED pc=%06x\n", getPC0()); }
void Moira::willExecute(const char *, Instr, Mode, Size, u16) {}
void Moira::willAccessBus(u32, Size, bool) {}
/* the RESET instruction: the line goes to the CIAs (so the ROM is at 0 again), the custom chips and the board */
static void reset_line() {
    conf_reset(); hd_new();
    ciaa = Cia(); ciab = Cia(); kbd_cia = &ciaa; ciaa.line = 8; ciab.line = 0x2000; ovl = 1;
    edone = now / 5; cia_dirty = true; cia_due = now + 1;
    kbd.sending = kbd.waiting = false; kbd.at = now;
    aga_disk_cia_prb(aga, 0xFF);
    static const uint16_t off[][2] = { { 0x09A, 0x7FFF }, { 0x09C, 0x7FFF }, { 0x096, 0x7FFF }, { 0x09E, 0x7FFF }, { 0x100, 0 } };
    for (auto &o : off) aga_x_write(aga, o[0], o[1]);
}
void Moira::didExecute(const char *, Instr i, Mode, Size, u16) { if (i == Instr::RESET) reset_line(); }
void Moira::willExecute(M68kException, u16) {} void Moira::didExecute(M68kException, u16) {}
void Moira::willInterrupt(u8) {} void Moira::didJumpToVector(int, u32) {} void Moira::didChangePC(u32) {}
void Moira::willExecute(CpuSpaceType, u8) {} void Moira::didExecute(CpuSpaceType, u8) {}
void Moira::didChangeCACR(u32) {} void Moira::didChangeCAAR(u32) {} void Moira::didReachSoftstop(u32) {}

void Moira::didReachCatchpoint(u8) {} void Moira::didReachWatchpoint(u32) {} void Moira::didReachSoftwareTrap(u32) {}
void Moira::didReachBreakpoint(u32) {} void Moira::didLogInstruction(const Registers &) {}

/* CIA-B's FLAG line: the drive's index hole */
static void index_pulse() { ciab.raise(0x10); cia_dirty = true; }

/* now and then: the next key code. raw: the Amiga's code, bit 7 = released */
static void kbd_run() {
    if (kbd.sending) {
        if (now < kbd.at) return;
        cia_settle();
        ciaa.sdr = kbd.sdr; ciaa.raise(8); cia_dirty = true; cia_due = now;
        kbd.sending = false; kbd.waiting = true; kbd.at = now + 507000;
        return;
    }
    if (kbd.waiting) { if (now < kbd.at) return; kbd.waiting = false; }
    if (now < kbd.at || kbd.rd == kbd.wr) return;
    uint8_t raw = kbd.q[kbd.rd % sizeof kbd.q]; kbd.rd = kbd.rd + 1;
    kbd.sdr = (uint8_t)~(raw << 1 | raw >> 7);
    kbd.sending = true; kbd.at = now + 1700;
}
static void kbd_key(uint8_t raw) { if (kbd.wr - kbd.rd < sizeof kbd.q) { kbd.q[kbd.wr % sizeof kbd.q] = raw; kbd.wr = kbd.wr + 1; } }

/* the next instruction. In STOP a fast 68000 would only count its clocks one
   by one, so there it does it at 7 MHz. */
static inline void cpu_go() {
    if (speed && (cpu->flags & State::STOPPED)) {
        half >>= speed; csh = 1; cmask = 1;
        cpu->execute();
        half <<= speed; csh = 1 + speed; cmask = (2 << speed) - 1;
    } else cpu->execute();
}

/* the start: after aga_create, the hooks and the framebuffers. Again: a cold
   start of the same machine (no line may be on its way to the second core). */
static void machine_reset() {
    aga_reset(aga); aga_x_view(aga, &X); aga_set_ecs_forced(aga, 1);
    ciaa = Cia(); ciab = Cia(); kbd_cia = &ciaa; ciaa.line = 8; ciab.line = 0x2000; ovl = 1; half = 0; bus_last = 0;
    now = edone = cia_due = 0; cia_dirty = true; conf_reset();
    kbd.sending = kbd.waiting = false; kbd.at = 0; kbd.rd = kbd.wr;
    if (!cpu) cpu = new Moira;
    /* a WHDLOAD start: the 68010 people put in for the same reason - WHDLoad
       sees its quit key only on a CPU whose vectors can move (VBR) */
    cpu->setModel(hd_rom ? CPUModel::M68010 : CPUModel::M68000);
}
