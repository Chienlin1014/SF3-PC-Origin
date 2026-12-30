// SF3-PC-Origin - the dispatcher, the converted programs in memory, and the fallback interpreter.
//
// Parts are from src/core/core.cpp of saturn-recomp (https://github.com/callumjenkins/saturn-recomp), MIT licence,
// Copyright (c) 2026 Samuele Voltan, Copyright (c) 2026 Callum Jenkins; see third_party/saturn-recomp/LICENSE:
// the memory helpers, the checksum and looking up a module.
#include "saturn/sh2.h"
#include "room.h"
#include "saturn.h"
#include "sf3.h"
#include "text.h"
#include "tune.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <vector>

alignas(64) uint8_t g_wram_l[0x100000 + 8];
alignas(64) uint8_t g_wram_h[0x100000 + 8];
uint32_t g_sh2_watch_lo, g_sh2_watch_len;
void (*g_sh2_watch_report)(uint32_t a, uint32_t v, int size, const void* host);
void sh2_watch_store(uint32_t a, uint32_t v, int size) { if (g_sh2_watch_report) g_sh2_watch_report(a, v, size, __builtin_return_address(0)); }
bool g_sh2_interp_only;

static uint8_t* host(uint32_t a) {
    if (SH2_IS_WRAM_H(a)) return g_wram_h + (a & 0xFFFFFu);
    if (SH2_IS_WRAM_L(a)) return g_wram_l + (a & 0xFFFFFu);
    return nullptr;
}

// Outside the two RAMs at their usual addresses. The top three bits choose how the cache takes part and the
// bus has 27 address lines: 0 and 1 (cache-through, which games use for hardware) are the same place, 2 only
// purges the cache; the CPU's own areas (3, 6, 7) go on as they are. WRAM-H repeats up to 0x07FFFFFF.
uint32_t sh2_io_read(uint32_t a, int size) {
    uint32_t area = a >> 29;
    if (area == 2) return 0;
    if (area > 2) return sh2_mmio_read(a, size);
    a &= 0x07FFFFFFu;
    if (a - kRoomAt < kRoomSize) return size == 1 ? g_room_ram[a - kRoomAt] : mem_rd(g_room_ram, a - kRoomAt, size);
    if (a - kLangGlyphs < kLangEnd - kLangGlyphs) return lang_io_read(a, size);
    if (a < 0x06000000u) return sh2_mmio_read(a, size);
    a = 0x06000000u | (a & 0xFFFFFu);
    return size == 1 ? ld8(a) : size == 2 ? ld16(a) : ld32(a);
}
void sh2_io_write(uint32_t a, uint32_t v, int size) {
    uint32_t area = a >> 29;
    if (area == 2) return;
    if (area > 2) { sh2_mmio_write(a, v, size); return; }
    a &= 0x07FFFFFFu;
    if (a - kRoomAt < kRoomSize) { mem_wr(g_room_ram, a - kRoomAt, v, size); return; }
    if (a < 0x06000000u) { sh2_mmio_write(a, v, size); return; }
    a = 0x06000000u | (a & 0xFFFFFu);
    size == 1 ? st8(a, v) : size == 2 ? st16(a, v) : st32(a, v);
}
// Where code runs: a mirror of WRAM-H is WRAM-H, everything else stays.
static uint32_t fold(uint32_t a) {
    return a >> 29 <= 1 && (a & 0x07FFFFFFu) >= 0x06000000u ? 0x06000000u | (a & 0xFFFFFu) : a;
}
bool sh2_mem_write(uint32_t addr, const void* src, size_t n) {
    for (size_t i = 0; i < n; ++i) { uint8_t* p = host(addr + (uint32_t)i); if (!p) return false; *p = ((const uint8_t*)src)[i]; }
    return true;
}
bool sh2_mem_read(uint32_t addr, void* dst, size_t n) {
    for (size_t i = 0; i < n; ++i) { uint8_t* p = host(addr + (uint32_t)i); if (!p) return false; ((uint8_t*)dst)[i] = *p; }
    return true;
}
uint32_t sh2_crc32(const uint8_t* p, size_t n, uint32_t crc) {
    static const std::vector<uint32_t> table = [] {
        std::vector<uint32_t> t(256);
        for (uint32_t i = 0; i < 256; ++i) { uint32_t v = i; for (int k = 0; k < 8; ++k) v = v & 1 ? 0xEDB88320u ^ v >> 1 : v >> 1; t[i] = v; }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 0xFF] ^ crc >> 8;
    return ~crc;
}

// ---- the programs in memory -----------------------------------------------------------------------
// The programs come from the disc, a file each, and every sector the game takes from the drive passes sh2_arrived.  So it is
// on record which program was brought where, and what it was brought over is looked for anew.
// Pages of 256 bytes over both RAMs: the converted program last found there.  A program is trusted only
// while a sample of its instructions is still in memory; the sample tells every program apart that loads
// at the same place (the converter chooses it so).  Finding one compares all its code.
static const uint32_t kPages = 0x2000;
static inline uint32_t page_of(uint32_t a) { return (a >> 8 & 0xFFF) | (SH2_IS_WRAM_L(a) ? 0x1000u : 0u); }
struct Loaded { const SH2Module* m; std::unique_ptr<uint16_t[]> at; std::vector<SH2Sig> more; bool known = false; uint32_t fad = 0, got = 0; bool here = false; };   // got, here: see sh2_arrived(); more: see learn(); at[(addr - base) / 2]: 1 + index in funcs
static std::vector<Loaded> g_mods;
static std::vector<uint16_t> g_can[kPages];      // the programs that may be loaded over a page
static Loaded* g_page[kPages];
static uint32_t g_miss[kPages * 8], g_miss_n[kPages * 8];   // by 32 bytes: what was there when no program was found
static uint32_t g_boot;
static uint32_t g_arrivals;
static std::map<uint32_t, uint16_t> g_at_fad;    // the programs' files: where each begins on the disc -> index in g_mods

static void setup() {
    if (!g_mods.empty() || !g_sh2_nmodules) return;
    g_mods.resize(g_sh2_nmodules);
    for (int i = 0; i < g_sh2_nmodules; ++i) {
        const SH2Module* m = g_sh2_modules[i];
        g_mods[i].m = m;
        g_mods[i].at.reset(new uint16_t[m->size / 2 + 1]());
        for (uint32_t k = 0; k < m->nfuncs; ++k) g_mods[i].at[(m->funcs[k].addr - m->base) / 2] = (uint16_t)(k + 1);
        for (uint32_t a = m->base & ~0xFFu; a < m->base + m->size; a += 0x100) g_can[page_of(a)].push_back((uint16_t)i);
    }
}
static inline bool sampled(const SH2Module* m) {
    const uint8_t* p = host(m->base);
    for (uint32_t i = 0; i < m->nsigs; ++i) {
        const uint8_t* q = p + m->sigs[i].off;
        if ((q[0] << 8 | q[1]) != m->sigs[i].v) return false;
    }
    return true;
}
static bool matches(const SH2Module* m) {
    const uint8_t* p = host(m->base);
    if (!p || !host(m->base + m->size - 1) || !sampled(m)) return false;
    uint32_t crc = 0;
    for (uint32_t i = 0; i < m->nranges; ++i) crc = sh2_crc32(p + m->ranges[i].off, m->ranges[i].len, crc);
    return crc == m->crc;
}
// A shorter program loaded over the beginning of a longer one leaves the rest of it standing, and with it perhaps every
// place the longer one's sample looks at. While a program is surely there, find out what else tells it from those that may
// come over it: their samples that lie in its code and differ. Where they have none, a few places of what they cover.
static void learn(Loaded& l) {
    const SH2Module* m = l.m;
    const uint8_t* p = host(m->base);
    auto word = [&](uint32_t o) { return (uint16_t)(p[o] << 8 | p[o + 1]); };
    auto code = [&](uint32_t o) {
        for (uint32_t i = 0; i < m->nranges; ++i) if (o >= m->ranges[i].off && o + 2 <= m->ranges[i].off + m->ranges[i].len) return true;
        return false;
    };
    uint32_t top = 0;
    for (uint32_t i = 0; i < m->nsigs; ++i) top = std::max(top, (uint32_t)m->sigs[i].off);
    std::vector<std::vector<uint32_t>> need;
    std::vector<uint32_t> take;
    for (const Loaded& other : g_mods) {
        const SH2Module* q = other.m;
        if (q == m || q->base >= m->base + m->size || m->base >= q->base + q->size) continue;
        if (q->base == m->base && top + 2 <= q->size) continue;             // the sample itself lies in what it covers
        std::vector<uint32_t> c;
        for (uint32_t i = 0; i < q->nsigs; ++i) {
            uint32_t o = q->base + q->sigs[i].off - m->base;
            if (o < m->size && code(o) && word(o) != q->sigs[i].v) c.push_back(o);
        }
        if (!c.empty()) { need.push_back(std::move(c)); continue; }
        uint32_t from = q->base > m->base ? q->base - m->base : 0, to = std::min(q->base + q->size - m->base, m->size), n = 0;
        auto each = [&](auto&& f) {
            for (uint32_t i = 0; i < m->nranges; ++i)
                for (uint32_t o = m->ranges[i].off; o < m->ranges[i].off + m->ranges[i].len; o += 2) if (o >= from && o + 2 <= to) f(o);
        };
        each([&](uint32_t) { ++n; });
        uint32_t k = 0, j = 0;
        each([&](uint32_t o) { if (j < 8 && k++ == j * (n - 1) / 7) { take.push_back(o); ++j; } });
    }
    auto met = [&](const std::vector<uint32_t>& c, uint32_t o) { return std::find(c.begin(), c.end(), o) != c.end(); };
    for (uint32_t o : take) need.erase(std::remove_if(need.begin(), need.end(), [&](auto& c) { return met(c, o); }), need.end());
    while (!need.empty()) {                         // the place that tells the most of them apart, until none is left
        std::map<uint32_t, int> n;
        for (auto& c : need) for (uint32_t o : c) ++n[o];
        uint32_t best = std::max_element(n.begin(), n.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
        take.push_back(best);
        need.erase(std::remove_if(need.begin(), need.end(), [&](auto& c) { return met(c, best); }), need.end());
    }
    std::sort(take.begin(), take.end());
    take.erase(std::unique(take.begin(), take.end()), take.end());
    for (uint32_t o : take) l.more.push_back({o, word(o)});
    l.known = true;
}
static inline bool still(const Loaded& l) {
    if (!sampled(l.m)) return false;
    const uint8_t* p = host(l.m->base);
    for (const SH2Sig& s : l.more) if ((p[s.off] << 8 | p[s.off + 1]) != s.v) return false;
    return true;
}
void cdrom_files(const std::function<void(const std::string& name, uint32_t fad, uint32_t size)>& each);
static void find_files() {
    setup();
    std::map<std::string, uint16_t> name;
    for (size_t i = 0; i < g_mods.size(); ++i) name[g_mods[i].m->name + std::string(".BIN")] = (uint16_t)i;
    cdrom_files([&](const std::string& n, uint32_t fad, uint32_t size) {
        auto it = name.find(n);
        if (it != name.end() && size >= g_mods[it->second].m->size) { g_mods[it->second].fad = fad; g_at_fad[fad] = it->second; }
    });
}
static void unknown_again(uint32_t from, uint32_t to) {
    for (uint32_t x = from & ~0xFFu; x < to; x += 0x100) {
        const uint32_t pg = page_of(x);
        g_page[pg] = nullptr;
        for (int i = 0; i < 8; ++i) g_miss[pg * 8 + i] = 0;
    }
}
// Part of a program's file has been taken from the drive: is it where that program belongs?  Then every program it lies over
// is there no longer, whatever a sample of it says, and when the whole of the file has come, this one is.
void sh2_arrived(uint32_t fad, const uint8_t* data, uint32_t bytes) {
    static bool files;
    if (!files) { files = true; find_files(); }
    auto it = g_at_fad.upper_bound(fad);
    if (it == g_at_fad.begin()) return;
    Loaded& l = g_mods[(--it)->second];
    const SH2Module* m = l.m;
    const uint32_t off = (fad - l.fad) * 2048;
    if (off >= m->size) return;
    bytes = std::min(bytes, m->size - off);
    if (std::memcmp(host(m->base) + off, data, bytes)) return;          // read for something else, or not there yet
    const uint32_t from = m->base + off, to = from + bytes;
    for (Loaded& o : g_mods) {
        if (o.m->base >= to || from >= o.m->base + o.m->size) continue;
        if (&o != &l) { o.here = false; o.got = 0; }
        unknown_again(o.m->base, o.m->base + o.m->size);
    }
    ++g_arrivals;
    if (!off) { l.got = 0; l.here = false; }
    if (off == l.got) l.got += bytes;
    if (l.got >= m->size) l.here = true;
}
static Loaded* find_loaded(uint32_t a) {
    uint32_t pg = page_of(a);
    if (g_can[pg].empty()) return nullptr;
    uint32_t mark = sh2_crc32(host(a & ~31u), 32) | 1, ln = pg * 8 + (a >> 5 & 7);
    if (g_miss[ln] == mark && ++g_miss_n[ln] & 0xFFF) return nullptr;   // looked already, nothing changed here
    const SH2Module* like = nullptr;                                    // its sample is there, but not all its code
    for (int by_record = 1; by_record >= 0; --by_record) for (uint16_t i : g_can[pg]) {       // the one on record first
        const SH2Module* m = g_mods[i].m;
        if (a - m->base >= m->size || g_mods[i].here != (by_record != 0)) continue;
        if (!matches(m)) { if (!like && sampled(m)) like = m; continue; }
        if (!g_mods[i].known) learn(g_mods[i]);
        for (uint32_t x = m->base & ~0xFFu; x < m->base + m->size; x += 0x100) g_page[page_of(x)] = &g_mods[i];
        g_miss[ln] = 0;
        if (!g_mods[i].here) for (uint16_t k : g_can[pg])               // never seen; should it be, the log has it
            if (g_mods[k].here && a - g_mods[k].m->base < g_mods[k].m->size) {
                std::fprintf(stderr, "sf3: %s was loaded last, but %s is what is at %08X\n", g_mods[k].m->name, m->name, a);
                g_mods[k].here = false;
            }
        return &g_mods[i];
    }
    g_miss[ln] = mark;
    static std::vector<const SH2Module*> told;
    if (like && std::find(told.begin(), told.end(), like) == told.end()) {
        told.push_back(like);
        std::fprintf(stderr, "sf3: %s at %08X is not as on the disc, so it is interpreted\n", like->name, like->base);
    }
    return nullptr;
}
// The memory was replaced as a whole (a quick save was loaded): nothing found before holds
void sh2_forget() {
    std::fill(std::begin(g_page), std::end(g_page), nullptr);
    std::fill(std::begin(g_miss), std::end(g_miss), 0u);
    for (Loaded& l : g_mods) { l.here = false; l.got = 0; }
    ++g_arrivals;
}
extern const uint32_t (*g_sf3_memory)[2];
uint32_t sf3_at(uint32_t place) {
    for (int i = 0; g_sf3_memory[i][0]; ++i) if (g_sf3_memory[i][0] == place) return g_sf3_memory[i][1];
    return place;
}
const SH2Module* sh2_module(const char* name) {
    for (int i = 0; i < g_sh2_nmodules; ++i) if (!std::strcmp(g_sh2_modules[i]->name, name)) return g_sh2_modules[i];
    return nullptr;
}
const SH2Module* sh2_identify(uint32_t base) {
    for (int i = 0; i < g_sh2_nmodules; ++i) if (g_sh2_modules[i]->base == base && matches(g_sh2_modules[i])) return g_sh2_modules[i];
    return nullptr;
}
void sh2_set_boot(uint32_t entry) { g_boot = entry; }

// The game lists copies to the display chip to be made at the next vertical blank, and meanwhile unpacks the next picture into
// the memory such a copy is to come from, trusting that this takes longer. It does not when the CPU is hurried, and then the
// colours of one picture were lost under the next. So while copies wait the game runs at its own pace (sf3_cpu).
// The routine that lists them is the same on every disc; it says where their number is kept, and where they come from and go to.
static uint32_t g_copies, g_copies_from;
static bool copies_known() {
    uint32_t& count = g_copies;
    if (!count) {
        static const uint16_t code[] = {0x0002, 0xC9F0, 0x6703, 0x4709, 0x4709, 0x0002, 0xCBF0, 0x400E, 0xD30F, 0x6232, 0xE113, 0x3217, 0x8D0C, 0x6023, 0x4008};
        for (uint32_t a = 0x06004000; a < 0x06024000 && !count; a += 2) {
            uint32_t i = 0;
            while (i < std::size(code) && ld16(a + i * 2) == code[i]) ++i;
            if (i < std::size(code)) continue;
            const uint32_t pool = ((a + 0x10 + 4) & ~3u) + (code[8] & 0xFFu) * 4, at = ld32(pool);
            if (SH2_IS_WRAM_H(at) && !(at & 3)) { count = at; g_copies_from = ld32(pool + 4); }
        }
    }
    return count != 0;
}
bool sf3_copies_wait() { return !copies_known() || ld32(g_copies) != 0; }      // not known: the safe side

// The same happens at any pace while a fight is loaded: the colours of the ground are listed, and the trees that stand on it
// are unpacked over them. On the Saturn those had to come from the disc first. Here they are read already, so when it was not
// yet time for the copy the ground had the trees' dots for colours: black with white spots. So the game reads no file on
// (loader.cpp) while a copy waits whose source is in the low work RAM, where files are read to and unpacked.
bool sf3_disc_waits() {
    static uint64_t since, last;
    if (!copies_known()) return false;
    const uint32_t n = ld32(g_copies);
    bool due = false;
    for (uint32_t i = 0; i < n && i < 20 && !due; ++i) due = SH2_IS_WRAM_L(ld32(g_copies_from + i * 4));
    const uint64_t now = sat_vblanks();
    if (!due) { last = 0; return false; }
    if (!last || now < last || now > last + 1) since = now;             // the first question in a row
    last = now;
    return now - since < 3;                                             // they are always made at the next blank; never wait for good
}

// A button held down counts again after 20 fields and then every 6. When the game goes faster than the Saturn those are over
// sooner, and an ordinary tap would count twice. So then only as many fields are taken off that wait as the Saturn would have
// had by now: the game's own count of it gets the others back. Called once a field. The routine that counts is the same on every disc.
void sf3_repeat_waits(int speed) {
    static uint32_t found, count;
    static int was, over;
    static const uint16_t code[] = {0xE214, 0xD113, 0xA011, 0x2121, 0xD113, 0x6111, 0x611D, 0x3210, 0x8F09, 0xE2FF};
    auto here = [](uint32_t a) { uint32_t i = 0; while (i < std::size(code) && ld16(a + i * 2) == code[i]) ++i; return i == std::size(code); };
    if (speed <= 100) { was = over = 0; return; }
    if (!found || !here(found)) {
        found = 0;
        for (uint32_t a = 0x06010000; a < 0x06014000 && !found; a += 2) if (here(a)) found = a;
        if (!found) return;
        count = ld32(((found + 2 + 4) & ~3u) + (code[1] & 0xFFu) * 4);
    }
    if (!SH2_IS_WRAM_H(count) || (count & 1)) return;
    int now = (int16_t)ld16(count);
    if (was > 0 && now == was - 1) {
        if ((over += 100) >= speed) over -= speed;                      // this one counts
        else st16(count, (uint16_t)(now = was));
    }
    was = now;
}

// ---- the interpreter ---------------------------------------------------------------------------------
// Its instructions are generated from the converter's own table (isa.py), so both agree on every one, and it
// spends the budget and polls at the same places: a run is the same run either way.
#include "interp_table.inc"
static std::map<uint32_t, uint64_t> g_interp_at;     // where converted code was missing: address -> times
static uint64_t g_interp_n;

// The places the main CPU was sent to last, for the report when it went astray
static uint32_t g_trail[64][2], g_trail_n;

static inline void plain(SH2Context& c, uint32_t w, uint32_t pc) {
    switch (kOpOf[w]) {
#include "interp_ops.inc"
    default:
        std::fprintf(stderr, "sf3: instruction %04X at %08X cannot run here (pr %08X, cpu %d)\n", w, pc, c.pr, c.cpu);
        for (int i = 0; i < 16; ++i) std::fprintf(stderr, "sf3: r%d %08X%s", i, c.r[i], i % 8 == 7 ? "\n" : "  ");
        for (uint32_t i = g_trail_n < 64 ? 0 : g_trail_n - 64; i < g_trail_n; ++i) {
            const uint32_t at = g_trail[i & 63][0];
            Loaded* l = g_page[page_of(at)];
            std::fprintf(stderr, "sf3: went to %08X (%s) from before %08X\n", at, l && at - l->m->base < l->m->size ? l->m->name : "-", g_trail[i & 63][1]);
        }
        std::fflush(stderr);
        std::abort();
    }
}

// From c.pc to the next branch that is taken.
static void interp_block(SH2Context& c) {
    uint32_t pc = c.pc;
    for (;;) {
        uint32_t w = ld16(pc), tgt = 0;
        uint8_t k = kBranchOf[w];
        SH2_COST(kCostOf[w]);
        ++g_interp_n;
        if (!k) {
            plain(c, w, pc);
            pc += 2;
            if (kIsSr[w]) SH2_POLL_AT(pc);
            continue;
        }
        uint32_t n = w >> 8 & 15;
        bool slot = true, far = true;       // far: always a safe point; otherwise only when going back
        switch (k) {
        case B_BT: case B_BF:
            if (c.t != (uint32_t)(k == B_BT)) { pc += 2; continue; }
            tgt = pc + 4 + sx8(w) * 2; slot = far = false; break;
        case B_BTS: case B_BFS: {
            bool take = c.t == (uint32_t)(k == B_BTS);
            tgt = take ? pc + 4 + sx8(w) * 2 : pc + 4;
            if (!take) { uint32_t s = ld16(pc + 2); SH2_COST(kCostOf[s]); plain(c, s, pc + 2); pc += 4; continue; }
            far = false; break;
        }
        case B_BRA:  tgt = pc + 4 + (uint32_t)((int32_t)(w << 20) >> 19); far = false; break;
        case B_BSR:  tgt = pc + 4 + (uint32_t)((int32_t)(w << 20) >> 19); c.pr = pc + 4; break;
        case B_BRAF: tgt = pc + 4 + c.r[n]; break;
        case B_BSRF: tgt = pc + 4 + c.r[n]; c.pr = pc + 4; break;
        case B_JMP:  tgt = c.r[n]; break;
        case B_JSR:  tgt = c.r[n]; c.pr = pc + 4; break;
        case B_RTS:  tgt = c.pr; break;
        case B_RTE:  tgt = ld32(c.r[15]); sh2_set_sr(c, ld32(c.r[15] + 4)); c.r[15] += 8; break;
        case B_SLEEP: c.pc = pc + 2; sh2_sleep(c, pc); pc += 2; continue;
        case B_TRAPA: c.pc = pc + 2; sh2_trapa(c, w & 0xFF, pc); return;
        }
        if (slot) { uint32_t s = ld16(pc + 2); SH2_COST(kCostOf[s]); plain(c, s, pc + 2); }
        c.pc = tgt;
        if ((far || tgt <= pc) && SH2_UNLIKELY(c.budget < 0)) sh2_poll(c);
        return;
    }
}

// The second CPU waits for work in a loop that reads its timer. That loop is interpreted, so while it waits the
// place it is at is known, and the whole machine can be put in a file (state.cpp).
static std::vector<uint32_t> g_wait;
static uint32_t g_slave_at;
static bool g_slave_plain;
void sh2_slave_waits() { if (!g_slave_plain && g_slave_at) g_wait.push_back(g_slave_at); }
bool sh2_slave_known() { return g_slave_plain; }
bool g_sh2_state_due;
void sf3_state_point(SH2Context& c);

// SF3_CALLS=FILE: every place the dispatcher went to on the main CPU with the return address, and how often, for finding a
// part of the game's program.
static const char* const g_calls_to = std::getenv("SF3_CALLS");
static std::map<std::pair<uint32_t, uint32_t>, uint32_t> g_calls;

static const uint32_t g_ask = sf3_at(0x0602A084u) + 0x0C;           // X002's service that says whether a flag is set

// ---- the dispatcher -----------------------------------------------------------------------------------
void sh2_run(SH2Context& c) {
    setup();
    static const LoaderPlaces reads = loader_places();
    static const uint32_t clears = voice_clears(), title = g_sf3_scenario < 3 ? 0x060FD000u : 0x060F6000u;    // X001, which shows the title
    Loaded* last = nullptr;
    uint32_t as_of = g_arrivals;
    for (bool first = true;; first = false) {
        uint32_t pc = c.pc;
        if (SH2_UNLIKELY(pc >= 0xFFFFFF00u)) return;            // a return mark of the runtime's
        if (SH2_UNLIKELY(!SH2_IS_WRAM_H(pc) && !SH2_IS_WRAM_L(pc))) {
            if (c.cpu == 0 && (blood_step(c) || voice_step(c))) continue;   // a place of ours, which the game returns into
            uint32_t f = fold(pc);
            if (f != pc) { c.pc = f; continue; }
            sh2_call_unknown(c, pc);
            continue;
        }
        if (SH2_UNLIKELY(pc == g_boot) && !first && c.cpu == 0) sh2_program_start(c, pc);
        if (SH2_UNLIKELY(pc == title) && c.cpu == 0 && c.imask < 15 && smpc_reset_waits()) { sh2_sleep(c, pc); continue; }
        if (c.cpu == 0) { g_trail[g_trail_n & 63][0] = pc; g_trail[g_trail_n++ & 63][1] = c.pr; if (SH2_UNLIKELY(g_sh2_state_due)) sf3_state_point(c); if (SH2_UNLIKELY(g_calls_to != nullptr)) ++g_calls[{pc, c.pr}]; if (SH2_UNLIKELY(pc == g_ask)) tune_flag(c); if (SH2_UNLIKELY(pc == clears) && voice_end(c)) continue; if (SH2_UNLIKELY(pc == reads.entry || pc == reads.begin) && pc && loader_waits(c, reads)) continue; }
        else {
            g_slave_at = pc;
            g_slave_plain = g_sh2_interp_only || std::find(g_wait.begin(), g_wait.end(), pc) != g_wait.end();
            if (g_slave_plain) { interp_block(c); continue; }
        }
        if (!g_sh2_interp_only && !(pc & 0x20000001u)) {
            Loaded* l = g_page[page_of(pc)];
            if (as_of != g_arrivals) { as_of = g_arrivals; last = nullptr; }
            if (l && l != last && (pc - l->m->base >= l->m->size || !still(*l))) l = nullptr;
            if (l && pc - l->m->base >= l->m->size) l = nullptr;
            if (!l) l = find_loaded(pc);
            if (l) {
                last = l;
                if (uint16_t k = l->at[(pc - l->m->base) / 2]) { SH2_ENTER(c, l->m->funcs[k - 1].fn); continue; }
            }
            if (c.cpu == 0 || g_wait.empty()) ++g_interp_at[pc];
        }
        g_slave_plain |= c.cpu == 1;
        interp_block(c);
    }
}
void sh2_call(SH2Context& c, uint32_t addr) { c.pc = addr; sh2_run(c); }
bool sh2_lookup(uint32_t a) {
    if (g_mods.empty() || (!SH2_IS_WRAM_H(a) && !SH2_IS_WRAM_L(a))) return false;
    Loaded* l = g_page[page_of(a)];
    return l && a - l->m->base < l->m->size && l->at[(a - l->m->base) / 2];
}
const char* sh2_loaded_name(uint32_t a) {
    setup();
    Loaded* l = g_page[page_of(a)];
    return l && a - l->m->base < l->m->size && still(*l) ? l->m->name : nullptr;
}
// Also where nothing has run yet since the memory was replaced: all of the program's code is compared then.
const char* sh2_name_at(uint32_t a) {
    if (const char* n = sh2_loaded_name(a)) return n;
    for (uint16_t i : g_can[page_of(a)]) if (const SH2Module* m = g_mods[i].m; a - m->base < m->size && matches(m)) return m->name;
    return nullptr;
}
void sh2_report(const char* path) {
    if (g_calls_to) if (FILE* f = std::fopen(g_calls_to, "w")) { for (auto& [k, n] : g_calls) std::fprintf(f, "%08X %08X %u\n", k.first, k.second, n); std::fclose(f); }
    if (FILE* f = std::fopen(path, "w")) {
        std::fprintf(f, "# interpreted instructions: %llu\n", (unsigned long long)g_interp_n);
        for (auto& [a, n] : g_interp_at) {
            Loaded* l = g_page[page_of(a)];
            std::fprintf(f, "%08X %llu %s\n", a, (unsigned long long)n, l && a - l->m->base < l->m->size ? l->m->name : "-");
        }
        std::fclose(f);
    }
}
