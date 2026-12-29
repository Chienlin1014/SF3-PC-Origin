// SF3-PC-Origin - attack scenes without their black bars. The game makes these pictures 240 lines high like all others: sky, ground,
// haze and models have everything down to the last line, and are cut to a band only when they are shown (lines 24 to 215 in scenario 1,
// 36 to 203 in scenario 2, 44 to 195 in scenario 3 and on the Premium Disc) - by VDP2's window 1 and by the user's window in VDP1's
// list. Both are opened here, in the renderer's own copy; the game's memory stays as it is. Its graphics library leaves out polygons
// that lie wholly outside the band: hooks.cpp has it keep them.
#include "renderer.h"
#include "saturn/sh2.h"
#include "sf3.h"
#include <cstdlib>
#include <cstring>

static const int kTop = 0, kBottom = 239;

// X014, the program of the attack scenes, is in memory: at this place on every disc, and maps have X016 to X018 there.
static bool fight() { const char* m = sh2_name_at(0x0608A000u); return m && !std::strcmp(m, "X014"); }
static bool band(int top, int bottom) { return top > 8 && top < 80 && top + bottom == 239; }

int sf3_bars() {                                        // by the window of the game's graphics library (hooks.cpp has more of it)
    const int high = ld16(0x060FFF32u);
    return high < 224 && high > 80 && fight() ? (240 - high) / 2 : 0;
}
void bars_mark(Vdp1Pass& p) {
    p.top = p.bottom = 0;
    for (const Vdp1Shape& s : p.shapes) if ((s.mode & 0x400) && s.clip[0] == 0 && s.clip[2] == 319 && band(s.clip[1], s.clip[3])) {
        if (fight()) { p.top = s.clip[1]; p.bottom = s.clip[3]; }
        return;
    }
}
void bars_find(VideoState& s) {
    const uint32_t from = s.regs[0xC8 / 4], to = s.regs[0xCC / 4];
    const int top = from & 0x1FF, bottom = to & 0x1FF;
    s.top = s.bottom = 0;
    if (s.height == 240 && s.width == 320 && from >> 16 == 0 && to >> 16 == 638 && band(top, bottom) && fight()) { s.top = top; s.bottom = bottom; }
}
// The light of the great spells and of some herbs: a small character of 224 x 64 made larger than the original picture, four times,
// mirrored around its middle. It is made to cover the band and ends, not yet dark, some lines below it. It goes on from
// there as its last row is: a shape of that one row, drawn right after it.
static int row_of(const Vdp1Shape& s, int end) { const int y = end ? s.c[1] : s.a[1]; return s.mode >> 29 & 1 ? y >> 1 : y; }      // a picture in between has its corners in half dots
static bool glow(const Vdp1Shape& s) {
    return (s.mode >> 16 & 15) == 1 && !(s.mode & 7) && (s.mode >> 3 & 7) == 4 && s.a[1] == s.b[1] && s.c[1] == s.d[1] && s.a[0] == s.d[0] && s.b[0] == s.c[0]
        && std::abs(s.b[0] - s.a[0]) >= (s.mode >> 29 & 1 ? 600 : 300) && std::abs(row_of(s, 1) - row_of(s, 0)) > 2 * (int)(s.size >> 16) && s.size >> 16 >= 32;
}
void bars_open(Vdp1Pass& p) {
    auto in_band = [&](const Vdp1Shape& s) { return s.clip[1] == p.top && s.clip[3] == p.bottom; };
    for (size_t i = 0; i < p.shapes.size(); ++i) {
        const Vdp1Shape s = p.shapes[i];
        if (!in_band(s) || !glow(s)) continue;
        for (int end = 0; end < 2; ++end) {         // its first row, its last one
            const int y = row_of(s, end), other = row_of(s, !end), unit = s.mode >> 29 & 1 ? 2 : 1, way = y > other ? 1 : -1;
            if (way > 0 ? y < p.bottom || y >= kBottom : y > p.top || y <= kTop) continue;
            bool more = false;                      // the next of the four begins there
            for (const Vdp1Shape& o : p.shapes) more |= glow(o) && (std::abs(row_of(o, 0) - y) < 2 || std::abs(row_of(o, 1) - y) < 2) && (row_of(o, 0) + row_of(o, 1) - 2 * y) * way > 0;
            if (more) continue;
            Vdp1Shape t = s;
            const uint32_t w = s.size & 0xFFFF, h = s.size >> 16, row = end != (int)(s.mode >> 21 & 1) ? h - 1 : 0;
            t.tex += row * w; t.size = w | 1u << 16;
            t.a[1] = t.b[1] = end ? s.c[1] : s.a[1]; t.c[1] = t.d[1] = t.a[1] + way * 80 * unit;
            p.shapes.insert(p.shapes.begin() + ++i, t);
        }
    }
    for (Vdp1Shape& s : p.shapes) if (in_band(s)) { s.clip[1] = kTop; s.clip[3] = kBottom; }
}
const uint32_t* bars_open(const VideoState& s) {        // a copy: a picture may be drawn again with the setting off
    static std::vector<uint32_t> regs;
    regs = s.regs;
    for (int y = 0; y < s.height; ++y) {
        uint32_t &from = regs[(size_t)y * kLineWords + 0xC8 / 4], &to = regs[(size_t)y * kLineWords + 0xCC / 4];
        if ((int)(from & 0x1FF) != s.top || (int)(to & 0x1FF) != s.bottom) continue;
        from = (from & ~0x1FFu) | kTop; to = (to & ~0x1FFu) | kBottom;
    }
    return regs.data();
}
