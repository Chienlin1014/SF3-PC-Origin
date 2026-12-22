// SF3-PC-Origin - the player's build: the game's converted programs come from a file the converter wrote as machine code
// (converter/native.py), so this program itself holds nothing of the game and is the same for all three scenarios.
#include "saturn/sh2.h"
#include "sf3.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#pragma warning(disable : 4073)
#pragma init_seg(lib)                               // before the other files' globals, which look at the scenario

const SH2Module* const* g_sh2_modules;
int g_sh2_nmodules, g_sf3_scenario;
const char *g_sf3_product = "", *g_sf3_version = "", *g_sf3_title = "", *g_sf3_game = "";
static const uint32_t kNoMemory[1][2] = {{0, 0}};
const uint32_t (*g_sf3_memory)[2] = kNoMemory;
void sh2_hook(SH2Context&, uint32_t);
bool sh2_enter(SH2Context&, uint32_t);

// What the code calls; native.py knows the places.
static uint32_t io_read(uint32_t a, int n) { uint32_t v = sh2_io_read(a, n); return n == 1 ? v & 0xFF : n == 2 ? v & 0xFFFF : v; }
static void io_write(uint32_t a, uint32_t v, int n) { sh2_io_write(a, n == 1 ? v & 0xFF : n == 2 ? v & 0xFFFF : v, n); }
static void div1(SH2Context& c, int n, int m) { sh2_div1(c, n, m); }
static void macw(SH2Context& c, int n, int m) { sh2_mac_w(c, n, m); }
static void macl(SH2Context& c, int n, int m) { sh2_mac_l(c, n, m); }
static uint32_t getsr(SH2Context& c) { return sh2_get_sr(c); }
static void setsr(SH2Context& c, uint32_t v) { sh2_set_sr(c, v); }
static const void* g_env[] = {g_wram_h, g_wram_l, (void*)io_read, (void*)io_write, (void*)sh2_poll, (void*)sh2_sleep, (void*)sh2_trapa, (void*)sh2_hook,
                              (void*)sh2_enter, (void*)div1, (void*)macw, (void*)macl, (void*)getsr, (void*)setsr};
static_assert(offsetof(SH2Context, t) == 64 && offsetof(SH2Context, pr) == 100 && offsetof(SH2Context, budget) == 108);

// enter(c, code, env): saves the registers the code keeps things in and goes there; the code ends with the way back.
static const uint8_t kEnter[] = {0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x83, 0xEC, 0x20,        // push rbx rsi rdi r12 r13; sub rsp, 20h
                                 0x48, 0x8B, 0xD9, 0x4D, 0x8B, 0xE0,                                      // mov rbx, rcx; mov r12, r8
                                 0x49, 0x8B, 0x34, 0x24, 0x49, 0x8B, 0x7C, 0x24, 0x08, 0xFF, 0xE2};       // mov rsi, [r12]; mov rdi, [r12+8]; jmp rdx
static void (*g_enter)(SH2Context&, SH2Func, const void* const*);
void sh2_native(SH2Context& c, SH2Func f) { g_enter(c, f, g_env); }

namespace {
struct Reader {
    const uint8_t *p, *e;
    bool ok = true;
    const uint8_t* take(size_t n) { static const uint8_t none[64] = {}; if ((size_t)(e - p) < n) { ok = false; return n <= 64 ? none : nullptr; } p += n; return p - n; }
    uint32_t u32() { uint32_t v; std::memcpy(&v, take(4), 4); return v; }
    const char* str(uint32_t n) { auto s = new std::string; if (const uint8_t* q = take(n)) s->assign((const char*)q, n); return s->c_str(); }
    const char* str() { return str(u32()); }
};
struct Mod { uint32_t at, len; std::vector<SH2FuncEntry> f; std::vector<SH2Range> r; std::vector<SH2Sig> s; std::vector<SH2Range> deep; };

bool load(const std::string& path) {
    std::vector<uint8_t> b;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        std::fseek(f, 0, SEEK_END); b.resize((size_t)std::ftell(f)); std::rewind(f);
        b.resize(std::fread(b.data(), 1, b.size(), f)); std::fclose(f);
    }
    if (b.size() < 20 || std::memcmp(b.data(), "SF3NAT01", 8)) return false;
    Reader r{b.data() + 8, b.data() + b.size()};
    uint32_t crc = r.u32();
    if (crc != sh2_crc32(r.p, (size_t)(r.e - r.p))) return false;
    uint32_t nhead = r.u32(), ncode = r.u32();
    if ((size_t)(r.e - r.p) != (size_t)nhead + ncode) return false;
    const uint8_t* code = r.p + nhead;
    g_sf3_scenario = (int)r.u32();
    g_sf3_product = r.str(); g_sf3_version = r.str(); g_sf3_title = r.str(); g_sf3_game = r.str();
    uint32_t n = r.u32();
    auto mem = new std::vector<uint32_t>;
    for (uint32_t i = 0; i < n * 2 && r.ok; ++i) mem->push_back(r.u32());
    mem->push_back(0); mem->push_back(0);
    g_sf3_memory = (const uint32_t(*)[2])mem->data();

    // the code, with 4 KB before it for the way in and the notes on the stack that throwing past it needs
    const uint32_t kHead = 0x1000;
    uint8_t* at = (uint8_t*)VirtualAlloc(nullptr, kHead + (size_t)ncode, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!at) return false;
    std::memcpy(at, kEnter, sizeof kEnter);
    std::memcpy(at + kHead, code, ncode);
    // version 1, no prologue: the stack is as the way in left it. Last pushed first; 0x32 = sub rsp, 20h
    static const uint8_t body[] = {1, 0, 6, 0, 0, 0x32, 0, 0xD0, 0, 0xC0, 0, 0x70, 0, 0x60, 0, 0x30, 0, 0, 0, 0};
    static const uint8_t deep[] = {1, 4, 1, 0, 4, 0x42, 0, 0};                                              // sub rsp, 28h
    std::memcpy(at + 0x100, body, sizeof body);
    std::memcpy(at + 0x140, deep, sizeof deep);
    auto fs = new std::vector<RUNTIME_FUNCTION>;
    auto mods = new std::vector<Mod>;
    auto list = new std::vector<SH2Module>;
    uint32_t nm = r.u32();
    if (nm > 4096) return false;
    mods->resize(nm); list->resize(nm);
    for (uint32_t i = 0; i < nm; ++i) {
        Mod& m = (*mods)[i];
        SH2Module& o = (*list)[i];
        m.at = r.u32(); m.len = r.u32();
        uint32_t nn = r.u32();
        o = {}; o.base = r.u32(); o.size = r.u32(); o.crc = r.u32();
        uint32_t nf = r.u32(), nr = r.u32(), ns = r.u32(), nd = r.u32();
        o.name = r.str(nn);
        if (!r.ok || (size_t)m.at + m.len > ncode || (uint64_t)(nf + (uint64_t)nr + ns + nd) * 8 > (size_t)(r.e - r.p)) return false;
        for (uint32_t k = 0; k < nf; ++k) {
            uint32_t a = r.u32(), c = r.u32();
            if (a - o.base >= o.size || c >= m.len) return false;
            m.f.push_back({a, (SH2Func)(at + kHead + m.at + c)});
        }
        for (uint32_t k = 0; k < nr; ++k) { uint32_t a = r.u32(), c = r.u32(); if ((uint64_t)a + c > o.size) return false; m.r.push_back({a, c}); }
        for (uint32_t k = 0; k < ns; ++k) { uint32_t a = r.u32(), c = r.u32(); if (a + 2ull > o.size) return false; m.s.push_back({a, (uint16_t)c}); }
        uint32_t from = 0, base = kHead + m.at;
        for (uint32_t k = 0; k < nd; ++k) {
            uint32_t a = r.u32(), c = r.u32();
            if (a > from) fs->push_back({base + from, base + a, {0x100}});
            fs->push_back({base + a, base + c, {0x140}});
            from = c;
        }
        fs->push_back({base + from, base + m.len, {0x100}});
        o.funcs = m.f.data(); o.nfuncs = nf; o.callable_entry = true;
        o.ranges = m.r.data(); o.nranges = nr; o.sigs = m.s.data(); o.nsigs = ns;
    }
    DWORD old;
    if (!r.ok || !VirtualProtect(at, kHead + (size_t)ncode, PAGE_EXECUTE_READ, &old)) return false;
    FlushInstructionCache(GetCurrentProcess(), at, kHead + (size_t)ncode);
    if (!RtlAddFunctionTable(fs->data(), (DWORD)fs->size(), (DWORD64)at)) return false;
    auto ptrs = new std::vector<const SH2Module*>;
    for (auto& o : *list) ptrs->push_back(&o);
    g_sh2_modules = ptrs->data();
    g_enter = (decltype(g_enter))(void*)at;
    g_sh2_nmodules = (int)nm;
    return true;
}
}

// Which game: --game FILE on the command line (the launcher starts this program again with it), before anything else runs.
static const bool g_loaded = [] {
    for (int i = 1; i + 1 < __argc; ++i)
        if (!std::strcmp(__argv[i], "--game")) {
            if (load(__argv[i + 1])) return true;
            std::fprintf(stderr, "sf3: %s cannot be used; convert the disc again\n", __argv[i + 1]);
            return false;
        }
    return false;
}();
