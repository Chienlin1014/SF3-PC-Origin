// SF3-PC-Origin - a voice that is still speaking when its scene ends.
// X039 plays the voices from the disc. Meanwhile it holds a lock, on which everything else that wants to be read waits, and
// what it does each field, giving the lock back at the end among it, is in the game's table of such routines. A scene that is
// over clears that table, whether a voice has come to its end or not. On a Saturn it had; but a voice keeps its pace while
// the game goes faster and its files come at once, and then nobody gave the lock back: the picture stayed black for good.
// So a voice is stopped, by the game's own routine for it, before the table is cleared. Both programs are the same on every
// disc in what is looked at here, but for the places, which are looked up.
#include "saturn/sh2.h"
#include "sf3.h"
#include "text.h"
#include "tune.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

bool cdrom_find(const char* path, uint32_t* fad, uint32_t* size);

static const uint32_t kVoice = 0x060C0100u, kBack = 0x03100100u;               // X039, which begins with a table of jumps; a place of ours to return to (blood.cpp has those before it)

std::vector<uint8_t> first_program() {                                          // 1ST.BIN, which stays at 06004000 all the time; empty: cannot be read
    uint32_t at, size;
    std::vector<uint8_t> f, raw(2352);
    if (!cdrom_find("1ST.BIN", &at, &size)) return f;
    for (uint32_t i = 0; i < (size + 2047) / 2048; ++i) { if (!cdrom_read_disc(at + i, raw.data())) return {}; f.insert(f.end(), &raw[16], &raw[16] + 2048); }
    return f;
}

uint32_t voice_clears() {                                                       // the routine that clears the table; 0: not found
    static const uint8_t code[] = {0xE7, 0x00, 0xE4, 0x13, 0xE6, 0x00, 0xE5, 0xFF, 0x62, 0x33, 0x72, 0x06, 0x61, 0x33, 0x71, 0x04};     // 12 bytes into it
    const std::vector<uint8_t> f = first_program();
    auto it = std::search(f.begin(), f.end(), std::begin(code), std::end(code));
    return it == f.end() || it - f.begin() < 12 ? 0 : 0x06004000u + (uint32_t)(it - f.begin()) - 12;
}

static uint32_t stop() {                                                        // X039's routine that ends a voice, while one speaks
    const char* m = sh2_name_at(kVoice);
    if (!m || std::strcmp(m, "X039")) return 0;
    const uint32_t to = ld32(kVoice + 0x14);
    if (!SH2_IS_WRAM_H(to) || (to & 1)) return 0;
    for (uint32_t a = to; a < to + 0x20; a += 2)                                // the first address it loads is the lock's
        if (uint32_t w = ld16(a); w >> 12 == 0xD) { const uint32_t lock = ld32((a & ~3u) + 4 + (w & 0xFF) * 4); return SH2_IS_WRAM_H(lock) && ld8(lock) ? to : 0; }
    return 0;
}

// The table is about to be cleared (c.pc). Where that returns to waits on the game's stack, so a state file holds it too.
static bool g_done;                                                             // just stopped: what comes next is the clearing itself
bool voice_end(SH2Context& c) {
    if (g_done) { g_done = false; return false; }
    const uint32_t to = stop();
    if (!to) return false;
    std::fprintf(stderr, "sf3: a scene ended while a voice was speaking; the voice is stopped\n");
    c.r[15] -= 8;
    st32(c.r[15], c.pr); st32(c.r[15] + 4, c.pc);
    c.pr = kBack; c.pc = to;
    return true;
}
bool voice_step(SH2Context& c) {
    if (c.pc != kBack) return false;
    c.pr = ld32(c.r[15]); c.pc = ld32(c.r[15] + 4);
    c.r[15] += 8;
    return g_done = true;
}
