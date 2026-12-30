// SF3-PC-Origin - the game's own reading of its files waits while colours are still to be copied.
// The game lists the colours of a picture to be copied at the next vertical blank and goes on to the next file, which is read or
// unpacked over them (sf3_disc_waits, core.cpp). On a Saturn that file was not there yet. The drive used to say so here too, but
// a file whose last sectors it had already told of was then given up: the drive was at the next one by now, so the game's library
// thought that nothing more would come, never asked again, and the scene stood still for good (Prince Arrogant's lightning, in the last
// battle of scenario 1). So the drive always tells the truth, and it is the routine that reads the files on, once a field, that is
// left out: as a whole, or, when it has just unpacked one file, before it begins the next one.
// With nobody taking the sectors the drive's buffer filled up, and then the game sets a word and reads nothing more. A state saved
// after that has it set, so it is cleared once when a state comes: the library then asks again, and the scene goes on.
#include "saturn/sh2.h"
#include "sf3.h"
#include "tune.h"
#include <algorithm>
#include <cstdio>
#include <iterator>

LoaderPlaces loader_places() {                                                  // the same code on every disc, at other places
    static const uint8_t head[] = {0x2F, 0x86, 0x2F, 0x96, 0x2F, 0xA6, 0x2F, 0xB6, 0x2F, 0xC6, 0x2F, 0xD6, 0x2F, 0xE6, 0x4F, 0x22, 0xD2};
    static const uint8_t tail[] = {0xE1, 0x00, 0x22, 0x12, 0x7F, 0x18, 0x4F, 0x26};     // "no longer busy", 2 bytes into where it ends without having done anything
    static const uint8_t test[] = {0x40, 0x11, 0x89, 0x03, 0x78, 0x01};         // begun? if not, once more
    const std::vector<uint8_t> f = first_program();
    const uint32_t base = 0x06004000u;
    for (auto h = f.begin(); (h = std::search(h, f.end(), std::begin(head), std::end(head))) != f.end(); ++h) {
        if (f.end() - h < 0x340) break;
        const auto end = h + 0x300, t = std::search(h, end, std::begin(tail), std::end(tail)), b = std::search(h, end, std::begin(test), std::end(test));
        if (t == end || b == end || b > t || b - h < 0x40) continue;
        for (auto l = b - 2; l > b - 0x30; l -= 2)                              // the routine that begins a file is in r11
            if (*l == 0xDB) {
                const uint32_t at = (((uint32_t)(l - f.begin()) + 4) & ~3u) + l[1] * 4u;
                const uint32_t begin = (uint32_t)f[at] << 24 | f[at + 1] << 16 | f[at + 2] << 8 | f[at + 3], o = base + (uint32_t)(h - f.begin());
                uint32_t stop = 0;                                              // it is looked at 0x2E bytes into the routine, through r8
                if (h[0x2E] == 0xD8) { const uint32_t p = ((o + 0x2E + 4 - base) & ~3u) + h[0x2F] * 4u; stop = (uint32_t)f[p] << 24 | f[p + 1] << 16 | f[p + 2] << 8 | f[p + 3]; }
                if (!SH2_IS_WRAM_H(stop) || (stop & 3)) stop = 0;
                if (SH2_IS_WRAM_H(begin)) return {o, begin, base + (uint32_t)(b - f.begin()), base + (uint32_t)(t - f.begin()) - 2, stop};
            }
    }
    std::fprintf(stderr, "sf3: the routine that reads the files is not found\n");
    return {};
}

static bool g_came;
void sf3_loader_came() { g_came = true; }
bool loader_waits(SH2Context& c, const LoaderPlaces& p) {
    const bool entry = c.pc == p.entry;
    if (entry && g_came) {
        g_came = false;
        if (p.stop && ld32(p.stop)) { std::fprintf(stderr, "sf3: the files stood still in this state; they are read on\n"); st32(p.stop, 0); }
    }
    if ((!entry && c.pr != p.back) || !sf3_disc_waits()) return false;
    c.pc = entry ? c.pr : p.out;
    return true;
}
