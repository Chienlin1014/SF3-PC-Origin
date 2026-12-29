// SF3-PC-Origin - the blue ground of the game's boxes. It is normal screen 1, cut out by VDP2's window 0, whose table of
// lines the game writes in the vertical blank; the box's frame and text are VDP1's, drawn from then on and on show one
// framebuffer change later. A box that slides had its ground one picture ahead of its frame. So each framebuffer keeps the
// table that was there when its list was drawn, and where that ground fills the list's frames it is the one to show. While
// a box moves its ground is simply where its frame is: at the first step out the game writes the table a picture late.
// A box that opens is another matter: its ground grows by itself, and the frame comes when it is done. That stays.
#include "renderer.h"
#include "saturn.h"
#include <algorithm>
#include <cstring>
uint64_t vdp1_frame_changes();

namespace {
struct Box { int x0, y0, x1, y1; bool moved; }; // inside the frame's four bars; the ground is a dot more all around, without its corners
struct Span { int a = 0, b = -1; bool any() const { return a <= b; } bool operator==(const Span& o) const { return any() ? a == o.a && b == o.b : !o.any(); } };
struct Drawn { bool known = false; uint64_t change = 0; std::vector<Box> boxes; Span ground[256]; } g_drawn[2];
int g_last;                                     // the framebuffer drawn on last
bool g_away[256];                               // the ground on this line belongs to a box beside the picture

Span line_of(const uint8_t* vram, uint32_t r, int y) {       // r: the table's registers (0xD8)
    const uint8_t* p = vram + ((((r >> 16 & 7) << 16 | (r & 0xFFFE)) * 2 + y * 4) & 0x7FFFC);
    int a = (p[0] & 3) << 8 | p[1], b = (p[2] & 3) << 8 | p[3];
    return a > b ? Span{} : Span{a >> 1, b >> 1};
}
Span frames(const Drawn& d, int y, bool& moved) {     // one window has one span a line: boxes side by side share it
    Span s;
    moved = false;
    for (const Box& b : d.boxes) {
        if (y < b.y0 - 1 || y > b.y1 + 1) continue;
        moved |= b.moved;
        int in = y < b.y0 || y > b.y1 ? 0 : 1;
        if (!s.any()) s = {b.x0 - in, b.x1 + in};
        else s = {std::min(s.a, b.x0 - in), std::max(s.b, b.x1 + in)};
    }
    return s;
}
bool fills(const Span& g, const Span& f, int w) {   // the game cuts the ground off at the picture's edges
    auto in = [&](int x) { return std::min(std::max(x, 0), w - 1); };
    return g.any() && f.any() && std::abs(in(g.a) - in(f.a)) < 2 && std::abs(in(g.b) - in(f.b)) < 2;
}
}

void boxes_loaded() { for (Drawn& d : g_drawn) d = Drawn{}; std::fill(g_away, g_away + 256, false); }

void boxes_drawn(const Vdp1Pass& p) {
    Drawn& d = g_drawn[p.fb & 1];
    const std::vector<Box> before = g_drawn[g_last].boxes;
    if (!d.known || g_last != (p.fb & 1) || d.change != vdp1_frame_changes()) d.boxes.clear();      // else a second list on the same picture
    d.known = true; d.change = vdp1_frame_changes(); g_last = p.fb & 1;
    auto bar = [](const Vdp1Shape& s) { return (s.mode >> 16 & 15) == 1 && s.size == (8 | 8 << 16) && s.a[0] == s.d[0] && s.b[0] == s.c[0] && s.a[1] == s.b[1] && s.c[1] == s.d[1]; };
    for (size_t i = 0; i + 4 <= p.shapes.size(); ++i) {     // a frame: the bars above, below, left and right, then the corners
        const Vdp1Shape* s = &p.shapes[i];
        if (!bar(s[0]) || !bar(s[1]) || !bar(s[2]) || !bar(s[3])) continue;
        int x0 = s[0].a[0], x1 = s[0].c[0], y0 = s[2].a[1], y1 = s[2].c[1];
        if (x0 > x1 || y0 > y1 || s[1].a[0] != x0 || s[1].c[0] != x1 || s[3].a[1] != y0 || s[3].c[1] != y1) continue;
        if (s[0].c[1] != y0 || s[1].a[1] != y1 || s[2].c[0] != x0 || s[3].a[0] != x1) continue;
        auto was = [&](bool here) { return std::any_of(before.begin(), before.end(), [&](const Box& b) { return b.y0 == y0 && b.y1 == y1 && b.x1 - b.x0 == x1 - x0 && (b.x0 == x0) == here; }); };
        d.boxes.push_back({x0, y0, x1, y1, was(false) && !was(true)});
    }
    uint32_t r = (uint32_t)g_vdp2_regs[0xD8] << 24 | g_vdp2_regs[0xD9] << 16 | g_vdp2_regs[0xDA] << 8 | g_vdp2_regs[0xDB];
    for (int y = 0; y < 256; ++y) d.ground[y] = r >> 31 ? line_of(g_vdp2_vram, r, y) : Span{};
}

bool boxes_ground(const VideoState& s, int y, int& a, int& b) {
    const uint32_t* regs = &s.regs[(size_t)y * kLineWords];
    if (!(regs[0xD8 / 4] >> 31)) return false;
    Span g = line_of(s.vram.data(), regs[0xD8 / 4], y);
    if (regs[2] >> 31) g = {(int)(regs[2] >> 16 & 0x7FF) - 1024, (int)(regs[2] & 0x7FF) - 1024};
    a = g.a; b = g.b;
    return g.any() && b > -1024;
}

// Where the ground is to be another than the table says, its line's word 2 (the raster's counters, of no use to the
// shader) has 1 << 31 | first dot + 1024 << 16 | last dot + 1024. That can also be beside the picture, where a table cannot.
void boxes_place(VideoState& s) {
    for (int y = 0; y < 256; ++y) s.regs[(size_t)y * kLineWords + 2] = 0;
    if (s.width > 352 || s.height > 240) return;
    const Drawn &now = g_drawn[s.shown & 1], &next = g_drawn[g_last];
    for (int y = 0; y < s.height; ++y) {
        uint32_t* regs = &s.regs[(size_t)y * kLineWords];
        if (!(regs[0xD8 / 4] >> 31)) { g_away[y] = false; continue; }
        const Span live = line_of(s.vram.data(), regs[0xD8 / 4], y);
        bool moved, any;
        const Span f = frames(now, y, moved), n = frames(next, y, any);
        auto beside = [&](const Span& q) { return q.any() && (q.b < 0 || q.a >= s.width); };
        const bool edge = live.any() && (live.b <= 0 || live.a >= s.width - 1);     // all that is left of one beside the picture
        g_away[y] = edge && (g_away[y] || beside(f) || beside(n) || (next.known && !(next.ground[y] == live)));
        Span to = live;
        if (moved || beside(f)) to = f;
        else if (f.a > 0 && f.b < s.width - 1 && live.any() && !(live == now.ground[y]) && live.a <= now.ground[y].a && live.b >= now.ground[y].b) to = live;      // another box opens beside this one
        else if (fills(now.ground[y], f, s.width)) {
            to = now.ground[y];
            if (f.a < 0) to.a = f.a;
            if (f.b >= s.width) to.b = f.b;
        }
        else if (g_away[y]) to = Span{};
        if (to == live) continue;
        if (!to.any()) to = {-1024, -1024};
        auto dot = [](int x) { return (uint32_t)(std::min(std::max(x, -1024), 1023) + 1024); };
        regs[2] = 1u << 31 | dot(to.a) << 16 | dot(to.b);
    }
}
