// SF3-PC-Origin - VDP1's command list read into shapes: where they are, what they show, how they mix with what is there.
#include "vdp1.h"
#include "saturn.h"
#include "text.h"
#include "room.h"
#include <algorithm>
#include <cstring>
#include <mutex>

static std::mutex g_mu;
static Vdp1Stream g_stream;
static bool g_whole[2] = {true, true};
static struct { int sys[2] = {319, 223}, user[4] = {0, 0, 319, 223}, local[2] = {0, 0}; } g_state;     // lives on from list to list

static void push(Vdp1Pass&& p, bool plain) {
    std::lock_guard<std::mutex> l(g_mu);
    g_stream.plain = plain;
    g_stream.passes.push_back(std::move(p));
    if (g_stream.passes.size() > 256) g_stream.passes.pop_front();      // nobody is looking
}

void vdp1_stream_take(Vdp1Stream& s) {
    std::lock_guard<std::mutex> l(g_mu);
    for (auto& p : g_stream.passes) s.passes.push_back(std::move(p));
    g_stream.passes.clear();
    s.plain = g_stream.plain;
}

void sf3_vdp1_fill(int fb, int x0, int y0, int x1, int y1, uint16_t v) {
    if (x1 < x0 || y1 < y0) return;
    std::lock_guard<std::mutex> l(g_mu);
    if (x0 <= 0 && y0 <= 0 && x1 >= 319 && y1 >= 223) g_whole[fb] = true;
    if (x0 <= 0 && y0 <= 0 && x1 >= 319 && y1 >= 223)      // nothing drawn on it before matters any more
        g_stream.passes.erase(std::remove_if(g_stream.passes.begin(), g_stream.passes.end(), [&](const Vdp1Pass& p) { return p.fb == fb; }), g_stream.passes.end());
    if (g_stream.passes.empty() || g_stream.passes.back().fb != fb || g_stream.passes.back().vram) { g_stream.passes.emplace_back(); g_stream.passes.back().fb = fb; }
    Vdp1Shape s{};
    s.a[0] = x0; s.a[1] = y0; s.c[0] = x1; s.c[1] = y1;
    s.mode = 4 << 16; s.colour = v;
    g_stream.passes.back().shapes.push_back(s);
}

bool vdp1_stream_whole(int fb) { std::lock_guard<std::mutex> l(g_mu); return g_whole[fb & 1]; }

// What is on the framebuffers of a state came from lists that are gone. One of a single colour is cleared here too; the
// other is shown as the chip's emulation has it until the game clears it or draws over all of it, a field or two later.
void sf3_vdp1_loaded(const uint16_t* fb0, const uint16_t* fb1, const int now[8]) {
    std::copy(now, now + 2, g_state.sys); std::copy(now + 2, now + 6, g_state.user); std::copy(now + 6, now + 8, g_state.local);
    { std::lock_guard<std::mutex> l(g_mu); g_stream.passes.clear(); }
    boxes_loaded();
    for (int i = 0; i < 2; ++i) {
        const uint16_t* p = i ? fb1 : fb0;
        bool one = true;
        for (int y = 0; y < 256 && one; ++y) for (int x = 0; x < 352 && one; ++x) one = p[y * 512 + x] == p[0];
        sf3_vdp1_fill(i, 0, 0, 511, 255, one ? p[0] : 0);
        std::lock_guard<std::mutex> l(g_mu);
        g_whole[i] = one;
    }
}

void sf3_vdp1_draw(int fb, const uint16_t* regs, const uint8_t* vram) {
    Vdp1Pass p;
    p.fb = fb;
    p.vram = std::make_shared<std::vector<uint8_t>>(vram, vram + 0x80000);
    const uint8_t* m = p.vram->data();
    auto w = [&](uint32_t a) { a &= 0x7FFFE; return (uint16_t)(m[a] << 8 | m[a + 1]); };
    auto k = [&](uint32_t a) { return a < kRoomVdp1 ? w(a) : (uint16_t)(g_room_vdp1[a - kRoomVdp1] << 8 | g_room_vdp1[a - kRoomVdp1 + 1]); };      // a command's
    auto coord = [&](uint32_t a) { return (int32_t)((uint32_t)k(a) << 19) >> 19; };
    uint32_t at = 0, back = ~0u;
    for (int n = 0; n < 16384; ++n) {
        uint16_t ctrl = k(at);
        if (ctrl & 0x8000) break;
        uint32_t link = (uint32_t)k(at + 2) << 3, next = room_next(at);
        int jump = ctrl >> 12 & 7;
        if (!(jump & 4)) {
            int op = ctrl & 15;
            uint32_t slot = (at < kRoomVdp1 ? at - 0x60 : at - kRoomVdp1 + g_room_first * 32) / 32, from = slot < kRoomCommands ? g_room_from[slot] : ~0u;
            int x[4], y[4];
            for (int i = 0; i < 4; ++i) { x[i] = coord(at + 0x0C + i * 4); y[i] = coord(at + 0x0E + i * 4); }
            if (op == 8 || op == 11) { g_state.user[0] = k(at + 0x0C) & 0x3FF; g_state.user[1] = k(at + 0x0E) & 0x1FF; g_state.user[2] = k(at + 0x14) & 0x3FF; g_state.user[3] = k(at + 0x16) & 0x1FF; }
            else if (op == 9) { g_state.sys[0] = k(at + 0x14) & 0x3FF; g_state.sys[1] = k(at + 0x16) & 0x1FF; }
            else if (op == 10) { g_state.local[0] = x[0]; g_state.local[1] = y[0]; }
            else if (op < 8) {
                Vdp1Shape s{};
                uint16_t mode = k(at + 4), size = k(at + 10);
                uint32_t width = (size >> 8 & 0x3F) * 8, height = size & 0xFF;
                int kind = op == 0 || op == 1 ? 0 : op <= 3 ? 1 : op == 4 ? 2 : 3;
                s.tex = (uint32_t)k(at + 8) << 3;
                s.size = width | height << 16;
                s.colour = k(at + 6);
                s.mode = mode | (uint32_t)kind << 16 | (ctrl >> 4 & 3u) << 20;
                if (mode & 4) {
                    uint32_t g = (uint32_t)k(at + 0x1C) << 3;
                    s.shade[0] = w(g) | (uint32_t)w(g + 2) << 16; s.shade[1] = w(g + 4) | (uint32_t)w(g + 6) << 16;
                }
                if (op == 2 && !(ctrl >> 4 & 3) && (mode & 0x803F) == 8 && width == 16 && height <= 16 && x[1] == x[0] + 15 && x[2] == x[1] && x[3] == x[0]
                    && y[1] == y[0] && y[2] == y[0] + (int)height - 1 && y[3] == y[2]) {      // perhaps a character of the translation
                    const TextGlyph& t = g_text_at[s.tex / 8];
                    if (t.ch && s.tex + 128 <= 0x80000 && text_sum(m + s.tex) == t.sum) { s.mode |= 1u << 26; s.sink[0] = t.ch; s.sink[1] = t.look; s.sink[2] = t.width; }
                }
                std::copy(g_state.user, g_state.user + 4, s.clip);
                std::copy(g_state.sys, g_state.sys + 2, s.sys);
                bool any = true;
                if (op == 0) { x[2] = x[0] + (int)width - 1; y[2] = y[0] + (int)height - 1; }
                else if (op == 1) {
                    int zp = ctrl >> 8 & 15, ew = x[1], eh = y[1];     // the size is where corner B would be
                    if (zp & 3) { int h = zp & 3; x[0] -= h == 2 ? ew / 2 : h == 3 ? ew : 0; x[2] = x[0] + ew; }
                    if (zp >> 2) { int v = zp >> 2; y[0] -= v == 2 ? eh / 2 : v == 3 ? eh : 0; y[2] = y[0] + eh; }
                }
                if (op < 2) { x[1] = x[2]; y[1] = y[0]; x[3] = x[0]; y[3] = y[2]; }
                if (op < 4) {
                    any = width && height;
                    if (any && !(mode & 0x80)) {           // end codes are rare: the shader looks for them only where there are two in a row
                        int f = mode >> 3 & 7;
                        for (uint32_t r = 0; r < height && !(s.mode >> 22 & 1); ++r) {
                            int seen = 0;
                            for (uint32_t c = 0; c < width; ++c) {
                                uint32_t i = r * width + c;
                                bool e = f < 2 ? ((m[(s.tex + (i >> 1)) & 0x7FFFF] >> (i & 1 ? 0 : 4)) & 15) == 15 : f < 5 ? m[(s.tex + i) & 0x7FFFF] == 255 : w(s.tex + i * 2) == 0x7FFF;
                                if (e && ++seen == 2) { s.mode |= 1u << 22; break; }
                            }
                        }
                    }
                }
                if (kind == 2 && (mode & 4) && (s.colour & 0x8000)) s.mode |= 1u << 27;
                if (kind == 1 && (mode & 0x38) == 0x28) {         // a face of a 3D model: shaded, or not an upright rectangle as people, portraits and pictures are
                    bool upright = x[0] == x[3] && x[1] == x[2] && y[0] == y[1] && y[2] == y[3];
                    if ((mode & 0x1004) || !upright) s.mode |= 1u << 27;
                }
                int32_t* to[4] = {s.a, s.b, s.c, s.d};
                for (int i = 0; i < 4; ++i) { to[i][0] = x[i] + g_state.local[0]; to[i][1] = y[i] + g_state.local[1]; }
                if (any && (op == 5 || op == 7)) {         // a polyline: its four sides
                    Vdp1Shape l = s;
                    uint32_t g[4] = {s.shade[0] & 0xFFFF, s.shade[0] >> 16, s.shade[1] & 0xFFFF, s.shade[1] >> 16};
                    for (int i = 0; i < 4; ++i) {
                        int j = (i + 1) & 3;
                        std::copy(to[i], to[i] + 2, l.a); std::copy(to[j], to[j] + 2, l.b);
                        l.shade[0] = g[i] | g[j] << 16; l.shade[1] = g[j] | g[i] << 16;
                        p.shapes.push_back(l); p.order.push_back(from);
                    }
                } else if (any) { p.shapes.push_back(s); p.order.push_back(from); }
            }
        }
        switch (jump & 3) {
        case 1: next = link; break;
        case 2: if (back == ~0u) back = at + 0x20; next = link; break;
        case 3: if (back != ~0u) { next = back & 0x7FFFF; back = ~0u; } break;
        }
        at = next;
    }
    water_mark(p);
    boxes_drawn(p);
    bars_mark(p);
    if (!p.shapes.empty()) {                    // the game clears the picture so: a plate over all of it comes first
        const Vdp1Shape& s = p.shapes[0];
        bool plate = (s.mode >> 16 & 15) == 0 && (s.mode & 0x547) == 0x40;       // its 0 drawn too, not mixed, no mesh, not clipped
        if (plate && s.a[0] <= 0 && s.a[1] <= 0 && s.c[0] >= 319 && s.c[1] >= 223) { std::lock_guard<std::mutex> l(g_mu); g_whole[fb] = true; }
    }
    push(std::move(p), (regs[0] & 7) == 0 && !(regs[1] & 8));
}
