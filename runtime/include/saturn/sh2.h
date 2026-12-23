// SF3-PC-Origin - the SH-2 as the converted code, the fallback interpreter and the hardware layer see it.
//
// Based on include/saturn/sh2.h of saturn-recomp (https://github.com/callumjenkins/saturn-recomp), MIT licence,
// Copyright (c) 2026 Samuele Voltan, Copyright (c) 2026 Callum Jenkins; see third_party/saturn-recomp/LICENSE.
// Most of the interface, the memory access and the longer instructions are from there; changed for this project.
//
// Converted code never keeps a guest call on the host's stack.  A converted function runs from c.pc until
// control leaves it (a call, a return, a computed jump), stores the next address in c.pc and returns to
// sh2_run (core.cpp), which goes on from there: in converted code if some was made for that address and its
// bytes are really in memory, in the interpreter otherwise.  Returns that skip a caller, tail calls and
// code loaded over other code therefore need no special cases.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

#define SH2_UNLIKELY(x) __builtin_expect(!!(x), 0)

struct SH2Context {
    uint32_t r[16];
    uint32_t t, s, q, m, imask;         // SR, a field each
    uint32_t gbr, vbr, mach, macl, pr;
    uint32_t pc;                        // the next instruction whenever sh2_run or sh2_poll has control
    int32_t  budget;                    // cycles left before sh2_poll
    int      cpu;                       // 0 master, 1 slave
};
typedef void (*SH2Func)(SH2Context&);

// Every address converted code can be entered at, sorted.  Several may share one function.
struct SH2FuncEntry { uint32_t addr; SH2Func fn; };
struct SH2Range { uint32_t off, len; };           // bytes of code in the image: what must match
struct SH2Sig { uint32_t off; uint16_t v; };      // a few of its instructions: the quick check
struct SH2Module {
    const char* name;
    uint32_t base, size, crc;           // crc32 of the code ranges (data may change once loaded)
    const SH2FuncEntry* funcs;
    uint32_t nfuncs;
    uint8_t* ran;
    const uint16_t* sizes;
    bool callable_entry;
    const SH2Range* ranges;
    uint32_t nranges;
    const SH2Sig* sigs;
    uint32_t nsigs;
};
extern const SH2Module* const* g_sh2_modules;     // the converted programs: generated C++, or read from a file (runtime/native)
extern int g_sh2_nmodules;
#ifdef SF3_NATIVE
void sh2_native(SH2Context& c, SH2Func f);
#define SH2_ENTER(c, f) sh2_native(c, f)
#else
#define SH2_ENTER(c, f) (f)(c)
#endif

// ---- core.cpp ---------------------------------------------------------------------------------
extern uint8_t g_wram_l[];              // 0x00200000, 1 MiB
extern uint8_t g_wram_h[];              // 0x06000000, 1 MiB
void     sh2_run(SH2Context& c);                        // from c.pc until it is one of the runtime's return marks
void     sh2_call(SH2Context& c, uint32_t addr);        // the same from addr
void     sh2_set_boot(uint32_t entry);                  // the first program: a jump there is a restart
const SH2Module* sh2_identify(uint32_t base);
const SH2Module* sh2_module(const char* name);
uint32_t sh2_crc32(const uint8_t* p, size_t n, uint32_t crc = 0);
bool sh2_mem_write(uint32_t addr, const void* src, size_t n);
bool sh2_mem_read(uint32_t addr, void* dst, size_t n);
extern bool g_sh2_interp_only;                          // run everything in the interpreter (for comparing)
void sh2_report(const char* path);                      // what ran in the interpreter: the converter's next seeds
bool sh2_lookup(uint32_t addr);                         // converted code can be entered there now

// ---- the machine's services --------------------------------------------------------------------
void     sh2_poll(SH2Context& c);                       // the budget is spent: time, devices, interrupts
void     sh2_sleep(SH2Context& c, uint32_t pc);
void     sh2_trapa(SH2Context& c, uint32_t imm, uint32_t pc);
void     sh2_call_unknown(SH2Context& c, uint32_t addr);   // outside RAM: the BIOS
void     sh2_program_start(SH2Context& c, uint32_t addr);
uint32_t sh2_io_read(uint32_t a, int size);
void     sh2_io_write(uint32_t a, uint32_t v, int size);
uint32_t sh2_mmio_read(uint32_t a, int size);
void     sh2_mmio_write(uint32_t a, uint32_t v, int size);

#define SH2_COST(n) (c.budget -= (n))
#define SH2_POLL_AT(a) do { if (SH2_UNLIKELY(c.budget < 0)) { c.pc = (a); sh2_poll(c); } } while (0)

// ---- memory -----------------------------------------------------------------------------------
#define SH2_IS_WRAM_H(a) (((a) & 0xDFF00000u) == 0x06000000u)
#define SH2_IS_WRAM_L(a) (((a) & 0xDFF00000u) == 0x00200000u)
static inline uint32_t sx8(uint32_t v)  { return (uint32_t)(int32_t)(int8_t)v; }
static inline uint32_t sx16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }

extern uint32_t g_sh2_watch_lo, g_sh2_watch_len;
void sh2_watch_store(uint32_t a, uint32_t v, int size);
#ifdef SF3_WATCH
#define SH2_WATCH(a, v, n) do { if (((a) & 0xDFFFFFFFu) - g_sh2_watch_lo < g_sh2_watch_len) sh2_watch_store(a, v, n); } while (0)
#else
#define SH2_WATCH(a, v, n) ((void)0)
#endif

static inline uint32_t ld8(uint32_t a) {
    if (SH2_IS_WRAM_H(a)) return g_wram_h[a & 0xFFFFFu];
    if (SH2_IS_WRAM_L(a)) return g_wram_l[a & 0xFFFFFu];
    return sh2_io_read(a, 1) & 0xFFu;
}
static inline uint32_t ld16(uint32_t a) {
    uint16_t v;
    if (SH2_IS_WRAM_H(a)) std::memcpy(&v, g_wram_h + (a & 0xFFFFFu), 2);
    else if (SH2_IS_WRAM_L(a)) std::memcpy(&v, g_wram_l + (a & 0xFFFFFu), 2);
    else return sh2_io_read(a, 2) & 0xFFFFu;
    return __builtin_bswap16(v);
}
static inline uint32_t ld32(uint32_t a) {
    uint32_t v;
    if (SH2_IS_WRAM_H(a)) std::memcpy(&v, g_wram_h + (a & 0xFFFFFu), 4);
    else if (SH2_IS_WRAM_L(a)) std::memcpy(&v, g_wram_l + (a & 0xFFFFFu), 4);
    else return sh2_io_read(a, 4);
    return __builtin_bswap32(v);
}
static inline void st8(uint32_t a, uint32_t v) {
    SH2_WATCH(a, v, 1);
    if (SH2_IS_WRAM_H(a)) g_wram_h[a & 0xFFFFFu] = (uint8_t)v;
    else if (SH2_IS_WRAM_L(a)) g_wram_l[a & 0xFFFFFu] = (uint8_t)v;
    else sh2_io_write(a, v & 0xFFu, 1);
}
static inline void st16(uint32_t a, uint32_t v) {
    SH2_WATCH(a, v, 2);
    uint16_t w = __builtin_bswap16((uint16_t)v);
    if (SH2_IS_WRAM_H(a)) std::memcpy(g_wram_h + (a & 0xFFFFFu), &w, 2);
    else if (SH2_IS_WRAM_L(a)) std::memcpy(g_wram_l + (a & 0xFFFFFu), &w, 2);
    else sh2_io_write(a, v & 0xFFFFu, 2);
}
static inline void st32(uint32_t a, uint32_t v) {
    SH2_WATCH(a, v, 4);
    uint32_t w = __builtin_bswap32(v);
    if (SH2_IS_WRAM_H(a)) std::memcpy(g_wram_h + (a & 0xFFFFFu), &w, 4);
    else if (SH2_IS_WRAM_L(a)) std::memcpy(g_wram_l + (a & 0xFFFFFu), &w, 4);
    else sh2_io_write(a, v, 4);
}

// ---- the status register and the longer instructions ---------------------------------------------
static inline uint32_t sh2_get_sr(const SH2Context& c) { return c.m << 9 | c.q << 8 | c.imask << 4 | c.s << 1 | c.t; }
static inline void sh2_set_sr(SH2Context& c, uint32_t v) {
    c.m = v >> 9 & 1; c.q = v >> 8 & 1; c.imask = v >> 4 & 15; c.s = v >> 1 & 1; c.t = v & 1;
}
// One step of a non-restoring division: shift T in, then add or subtract by the signs so far.
static inline void sh2_div1(SH2Context& c, int n, int m) {
    uint32_t rn = c.r[n], out = rn >> 31;
    rn = rn << 1 | c.t;
    uint32_t rm = m == n ? rn : c.r[m], res, carry;
    if (c.q == c.m) { res = rn - rm; carry = rn < rm; }
    else            { res = rn + rm; carry = res < rn; }
    c.r[n] = res;
    c.q = out ^ carry ^ c.m;
    c.t = c.q == c.m;
}
static inline void sh2_mac_w(SH2Context& c, int n, int m) {
    int32_t a = (int16_t)ld16(c.r[n]); c.r[n] += 2;
    int32_t b = (int16_t)ld16(c.r[m]); c.r[m] += 2;
    int64_t p = (int64_t)a * b;
    if (c.s) {
        int64_t v = (int64_t)(int32_t)c.macl + p;
        if (v > INT32_MAX) { v = INT32_MAX; c.mach |= 1; }
        else if (v < INT32_MIN) { v = INT32_MIN; c.mach |= 1; }
        c.macl = (uint32_t)v;
    } else {
        uint64_t v = ((uint64_t)c.mach << 32 | c.macl) + (uint64_t)p;
        c.mach = (uint32_t)(v >> 32); c.macl = (uint32_t)v;
    }
}
static inline void sh2_mac_l(SH2Context& c, int n, int m) {
    int64_t a = (int32_t)ld32(c.r[n]); c.r[n] += 4;
    int64_t b = (int32_t)ld32(c.r[m]); c.r[m] += 4;
    int64_t p = a * b, acc = (int64_t)((uint64_t)c.mach << 32 | c.macl);
    int64_t v = (int64_t)((uint64_t)acc + (uint64_t)p);
    if (c.s) {
        const int64_t hi = ((int64_t)1 << 47) - 1, lo = -((int64_t)1 << 47);
        bool over = ((acc ^ v) & (p ^ v)) < 0;          // the 64-bit sum itself overflowed
        if (over) v = p < 0 ? lo : hi;
        else v = v > hi ? hi : v < lo ? lo : v;
    }
    c.mach = (uint32_t)((uint64_t)v >> 32); c.macl = (uint32_t)v;
}
