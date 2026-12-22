#include "saturn/sh2.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
[[noreturn]] static void die(const char* s, uint32_t v) { std::printf("%s %08X\n", s, v); std::exit(2); }
static int g_polls;
uint32_t lang_io_read(uint32_t a, int) { die("lang", a); }
#ifdef SF3_NATIVE
void sh2_hook(SH2Context&, uint32_t) {}
bool sh2_enter(SH2Context&, uint32_t) { return false; }
#else
static const uint32_t memory[][2] = {{0, 0}};
const uint32_t (*g_sf3_memory)[2] = memory;
#endif
void sf3_state_point(SH2Context&) {}
void sh2_poll(SH2Context& c) { ++g_polls; c.budget = 40; }
void sh2_sleep(SH2Context&, uint32_t p) { die("sleep", p); }
void sh2_trapa(SH2Context&, uint32_t, uint32_t p) { die("trapa", p); }
void sh2_call_unknown(SH2Context&, uint32_t a) { die("call", a); }
void sh2_program_start(SH2Context&, uint32_t a) { die("start", a); }
uint32_t sh2_mmio_read(uint32_t a, int) { die("read", a); }
void sh2_mmio_write(uint32_t a, uint32_t, int) { die("write", a); }
int main(int, char** v) {
    if (!g_sh2_nmodules) die("no program", 0);
    FILE* f = std::fopen(v[1], "rb"); uint32_t h[3]; std::fread(h, 4, 3, f);
    std::vector<uint8_t> code(h[0]), ram(h[2]), want(h[2]), got(h[2]); std::fread(code.data(), 1, h[0], f);
    int bad[2] = {}, polls[2] = {}; uint64_t cycles[2] = {};
    for (uint32_t i = 0; i < h[1]; ++i) {
        uint32_t in[24], out[23];
        std::fread(in, 4, 24, f); std::fread(ram.data(), 1, h[2], f); std::fread(out, 4, 23, f); std::fread(want.data(), 1, h[2], f);
        for (int way = 0; way < 2; ++way) {
            g_sh2_interp_only = way == 1; g_polls = 0;
            sh2_mem_write(0x06010000, code.data(), code.size()); sh2_mem_write(0x06080000, ram.data(), ram.size());
            SH2Context c{}; for (int k = 0; k < 16; ++k) c.r[k] = in[1 + k];
            c.t = in[17]; c.s = in[18]; c.q = in[19]; c.m = in[20]; c.mach = in[21]; c.macl = in[22]; c.gbr = in[23];
            c.pr = 0xFFFFFFF0u; c.budget = 40;
            sh2_call(c, in[0]);
            uint32_t r[23]; for (int k = 0; k < 16; ++k) r[k] = c.r[k];
            r[16] = c.t; r[17] = c.s; r[18] = c.q; r[19] = c.m; r[20] = c.mach; r[21] = c.macl; r[22] = c.gbr;
            sh2_mem_read(0x06080000, got.data(), got.size());
            if (std::memcmp(r, out, sizeof r) || got != want) {
                if (!bad[way]++) { std::printf("%s: function %08X differs\n", way ? "interpreter" : "converted", in[0]);
                    for (int k = 0; k < 23; ++k) if (r[k] != out[k]) std::printf("  reg %d: %08X, expected %08X\n", k, r[k], out[k]); }
            }
            polls[way] += g_polls; cycles[way] += 40 - c.budget + 40ull * g_polls;
        }
    }
    std::printf("%u cases: converted %d wrong, interpreter %d wrong; polls %d / %d, cycles %llu / %llu\n", h[1], bad[0], bad[1],
                polls[0], polls[1], (unsigned long long)cycles[0], (unsigned long long)cycles[1]);
    sh2_report((std::string(v[1]) + ".missed.txt").c_str());
    return bad[0] || bad[1] || polls[0] != polls[1] || cycles[0] != cycles[1];
}
