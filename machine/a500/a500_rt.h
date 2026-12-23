/* 2W_Amiga: what Moira needs where there is no C++ library (test kernel and
 * Pi4000). Moira raises 68000 address errors as C++ exceptions; without an
 * unwinder a throw jumps back to a500_run, which does what Moira::execute's
 * own catch does. What an instruction would have put right on the way (an
 * address register it had already moved) is not: only the stack frame is right.
 * Compile with -fno-access-control. SPDX-License-Identifier: GPL-2.0-only */
#include <typeinfo>
static void *rt_jmp[5]; static volatile int rt_armed, rt_why, rt_busy; static void *rt_exc; static const std::type_info *rt_type;
static __attribute__((noinline, noreturn)) void rt_leave(int why) {
    if (!rt_armed) A500_FATAL(why);
    rt_why = why; __builtin_longjmp(rt_jmp, 1);
}
extern "C" {
void *__cxa_allocate_exception(size_t n) {
    static uint8_t x[4][512] __attribute__((aligned(16))); static unsigned k;
    if (n > sizeof x[0]) A500_FATAL(2);
    return x[k++ & 3];
}
void __cxa_free_exception(void *) {}
void __cxa_throw(void *e, void *t, void (*)(void *)) { rt_exc = e; rt_type = (const std::type_info *)t; rt_leave(1); }
void *__cxa_begin_catch(void *) { rt_leave(2); } void __cxa_end_catch() {} void __cxa_rethrow() { rt_leave(2); }
void *__cxa_get_exception_ptr(void *) { rt_leave(2); }
/* only "is it exactly this class": all Moira asks */
void *__dynamic_cast(const void *p, const void *, const void *dst, long) { return (*(const void *const *const *)p)[-1] == dst ? (void *)p : nullptr; }
void _Unwind_Resume(void *) { rt_leave(2); } void __gxx_personality_v0() { rt_leave(2); }
void *_ZTVN10__cxxabiv117__class_type_infoE[4], *_ZTVN10__cxxabiv120__si_class_type_infoE[4];
void a500_nolib() { rt_leave(3); }      /* a library function none of the 68000's code uses (nolib) */
}
/* the 68000 until the clock is there; false: it has stopped for good */
static __attribute__((noinline)) bool a500_run(uint64_t goal) {
    if (__builtin_setjmp(rt_jmp)) {
        *X.wait = 0; cpu_clock(speed);          /* (thrown out of cpu_go as well) */
        if (rt_why != 1) { A500_SAY("[A500] stop %d, pc=%06x\n", rt_why, cpu->getPC0()); cpu->flags |= State::HALTED; }
        else if (rt_type == &typeid(AddressError) && !rt_busy) {
            static AddressError ae{StackFrame{}}; ae.stackFrame = ((AddressError *)rt_exc)->stackFrame;
            rt_exc = nullptr;
            rt_busy = 1;                /* thrown again meanwhile (an odd stack or vector): it halts */
            cpu->processException(ae);
            rt_busy = 0;
            cpu->advancePC0();
        } else { rt_busy = 0; cpu->halt(); }
    }
    rt_armed = 1;
    while (now < goal) cpu_go();
    rt_armed = 0;
    return !(cpu->flags & State::HALTED);
}
