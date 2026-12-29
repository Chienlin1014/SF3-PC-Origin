// SF3-PC-Origin - what the video chips hold, taken for the renderer: the registers line by line as the raster passes
// (a game may change them on the way down the picture), the memories when it starts. A game loads new patterns while
// a picture that no longer needs the old ones is still being shown, and turns the screen off at the next VBlank; its
// loading comes earlier here than on a Saturn, so what it writes on the way down is kept for the next picture.
#include "between.h"
#include "saturn.h"
#include "sf3.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
int vdp1_shown();
bool g_sf3_no_water;                            // --no-water-fix
bool g_sf3_soft_sprites;                        // --gpu-soft-sprites: VDP1 as the emulation draws it

bool g_sf3_late_memory;                         // --gpu-late-memory: the memories at the picture's end, as the emulation draws

static uint32_t g_lines[256][kLineWords];
static std::vector<uint8_t> g_vram, g_cram;     // at the picture's start
static bool g_double;                           // both fields of a double-density picture at once

void sf3_video_line(int line) {
    if (line < 0 || line >= 256) return;
    if (line == 0) {
        g_vram.assign(g_vdp2_vram, g_vdp2_vram + sizeof g_vdp2_vram);
        g_cram.assign(g_vdp2_cram, g_vdp2_cram + sizeof g_vdp2_cram);
    }
    uint32_t* to = g_lines[line];
    for (int i = 0; i < kLineWords; ++i) to[i] = (uint32_t)g_vdp2_regs[i * 4] << 24 | g_vdp2_regs[i * 4 + 1] << 16 | g_vdp2_regs[i * 4 + 2] << 8 | g_vdp2_regs[i * 4 + 3];
}

void sf3_video_loaded() { for (int i = 0; i < 256; ++i) sf3_video_line(i); }

void video_state_take(VideoState& s) {
    static const int across[8] = {320, 352, 640, 704, 320, 352, 640, 704};
    uint32_t tvmd = g_lines[0][0] >> 16;
    g_double = (tvmd >> 6 & 3) == 3;
    s.width = across[tvmd & 7];
    s.height = ((tvmd >> 4 & 3) == 1 ? 240 : 224) * (g_double ? 2 : 1);
    if (g_sf3_late_memory || g_vram.empty()) {
        s.vram.assign(g_vdp2_vram, g_vdp2_vram + sizeof g_vdp2_vram);
        s.cram.assign(g_vdp2_cram, g_vdp2_cram + sizeof g_vdp2_cram);
    } else { s.vram = g_vram; s.cram = g_cram; }
    s.regs.assign(&g_lines[0][0], &g_lines[0][0] + 256 * kLineWords);
    bars_find(s);
    vdp1_stream_take(s.vdp1);
    s.shown = vdp1_shown();
    s.field = sat_vblanks(); s.even = sf3_speed() == 100;
    boxes_place(s);
    s.own_sprites = !g_sf3_soft_sprites && vdp1_stream_whole(s.shown) && s.vdp1.plain && s.width <= 352 && !g_double && !(vdp1_reg_read(0, 2) & 7);
    s.sprite_w = s.width > 352 ? 1024 : 512;
    s.sprite_h = g_double ? 512 : 256;
    if (s.own_sprites) return;
    s.sprite.resize((size_t)s.sprite_w * s.sprite_h);
    for (int y = 0; y < s.sprite_h; ++y) for (int x = 0; x < s.sprite_w; ++x) s.sprite[(size_t)y * s.sprite_w + x] = vdp1_dot(x, y, g_double);
}

// Pictures of a run without a window, beside the ones of the software renderer. With --sixty 1 this is asked for every
// field, path or not, and a field shows what it would in the window. SF3_SIXTY_TEST=DIRECTORY (tests/sixty.py): halfway
// between a picture and the one after the next, against the one there really is.
bool g_sf3_gpu_shots;
int g_sf3_gpu_scale = 1, g_sf3_gpu_hide, g_sf3_texture;      // --texture: 0-2, of 3D models and the ground
bool g_sf3_sixty;                               // --sixty
std::string g_sf3_font;                         // --font: of the translation, without a window
// Dots of a picture in between whose colour is found nowhere near in the two beside it: holes, cracks, what is torn
static Frame strange(const Frame& a, const Frame& b, const Frame& m, int& n) {
    const int r = 12, w = m.w, h = m.h;
    Frame o; o.w = w; o.h = h; o.px.assign(m.px.size(), 0);
    std::vector<uint8_t> bad(m.px.size(), 0);
    for (int k = 0; k < 24; k += 8) {
        std::vector<uint8_t> lo(w * h), hi(w * h), l2(w * h), h2(w * h);
        for (int i = 0; i < w * h; ++i) { const uint8_t p = a.px[i] >> k, q = b.px[i] >> k; lo[i] = std::min(p, q); hi[i] = std::max(p, q); }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { uint8_t l = 255, u = 0; for (int i = std::max(0, x - r); i <= std::min(w - 1, x + r); ++i) { l = std::min(l, lo[y * w + i]); u = std::max(u, hi[y * w + i]); } l2[y * w + x] = l; h2[y * w + x] = u; }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { uint8_t l = 255, u = 0; for (int i = std::max(0, y - r); i <= std::min(h - 1, y + r); ++i) { l = std::min(l, l2[i * w + x]); u = std::max(u, h2[i * w + x]); } const int v = m.px[y * w + x] >> k & 255; if (v < l - 12 || v > u + 12) bad[y * w + x] = 1; }
    }
    n = 0;
    for (int i = 0; i < w * h; ++i) { n += bad[i]; o.px[i] = bad[i] ? 0xFF0000 : m.px[i] >> 2 & 0x3F3F3F; }
    return o;
}

static void sixty_test(Renderer& r, const VideoState& s, Between& seq, VideoState* half, const char* dir) {
    struct One { std::shared_ptr<Made> made; VideoState s; Frame f; };
    static One had[3];                          // the picture two before, the one before, this
    static std::shared_ptr<Made> was;
    static FILE* log = std::fopen((std::string(dir) + "/sixty.txt").c_str(), "w");
    static Between own;
    if (seq.now == was || !seq.now || !log) return;
    was = seq.now;
    had[0] = std::move(had[1]); had[1] = std::move(had[2]); had[2] = {};
    One& c = had[2];
    c.made = std::make_shared<Made>(*seq.now);
    c.s = s; c.s.vdp1.passes.clear();
    const int side = std::min(g_sf3_wide * s.width / 320, kSide);
    VideoState t;
    auto shot = [&](VideoState& v, Frame& f) { if (!r.draw(v, g_sf3_gpu_scale, side, side, g_sf3_gpu_hide) || !r.read(f)) f.px.clear(); };
    if (c.made->good) { Between::plain(*c.made, s, t); shot(t, c.f); }
    if (!had[0].made || !had[1].made) return;
    auto apart = [](const Frame& a, const Frame& b) { double e = 0; for (size_t i = 0; i < a.px.size(); ++i) for (int k = 0; k < 24; k += 8) e += std::abs((int)(a.px[i] >> k & 255) - (int)(b.px[i] >> k & 255)); return e / (a.px.size() * 3 + 1); };
    Frame m;
    auto from = std::chrono::steady_clock::now();
    const bool there = own.halfway(*had[0].made, *c.made, s, side, t);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count();
    if (there) shot(t, m);
    const bool whole = !had[0].f.px.empty() && had[0].f.px.size() == had[1].f.px.size() && had[1].f.px.size() == c.f.px.size();
    Frame real, odd; int torn = -1;
    if (half && whole) { shot(*half, real); odd = strange(had[1].f, c.f, real, torn); }
    std::fprintf(log, "%llu|%s|%.3f|%.3f|%d|%d|%d|%.0f|%.0f|%.3f|%d\n", (unsigned long long)s.field, there ? "" : own.why, whole && there ? apart(m, had[1].f) : -1, whole ? apart(had[0].f, had[1].f) : -1, own.matched, own.joined, own.total, us, seq.us, whole ? apart(had[1].f, c.f) : -1, torn);
    std::fflush(log);
    const char* keep = std::getenv("SF3_SIXTY_KEEP");
    if (keep && ("," + std::string(keep) + ",").find("," + std::to_string(s.field) + ",") != std::string::npos) {
        const std::string n = std::string(dir) + "/" + std::to_string(s.field);
        write_png(n + "-a.png", had[0].f); write_png(n + "-b.png", had[1].f); write_png(n + "-c.png", c.f);
        if (there) write_png(n + "-m.png", m);
        if (torn >= 0) { write_png(n + "-h.png", real); write_png(n + "-o.png", odd); }
    }
}

void sf3_gpu_shot(const char* path) {
    using Microsoft::WRL::ComPtr;
    static ComPtr<ID3D11Device> dev;
    static ComPtr<ID3D11DeviceContext> ctx;
    static Renderer r;
    if (!dev) {
        const D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0;
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &want, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx)) || !r.open(dev.Get(), ctx.Get()))
            sat_fatal("no Direct3D 11 device for the renderer");
    }
    r.water = !g_sf3_no_water;
    r.fill = g_sf3_fill;
    r.font = g_sf3_font;
    r.texture = g_sf3_texture;
    static VideoState s, half;
    static Between between;
    video_state_take(s);
    const int side = g_sf3_wide * s.width / 320;
    const bool ours = g_sf3_sixty && between.step(s, std::min(side, kSide), half);
    if (const char* test = std::getenv("SF3_SIXTY_TEST")) { if (r.keep(s, g_sf3_gpu_scale, side)) sixty_test(r, s, between, ours ? &half : nullptr, test); return; }
    if ((!path || ours) && !r.keep(s, g_sf3_gpu_scale, side)) return;
    if (!path) return;
    // where the registers of the picture's lines are not those of its end
    for (int o = 0; o < kLineWords * 4; o += 2) {
        auto at = [&](int l) { uint32_t v = s.regs[(size_t)l * kLineWords + o / 4]; return (o & 2) ? v & 0xFFFF : v >> 16; };
        uint32_t end = g_vdp2_regs[o] << 8 | g_vdp2_regs[o + 1];
        int n = 0, h = s.height > 240 ? s.height / 2 : s.height;
        for (int l = 0; l < h; ++l) n += at(l) != end;
        if (n && o != 4 && (o < 8 || o > 10)) sat_trace("line registers: %03X is %04X on line 0, %04X on line %d, %04X at the end (%d lines differ)", o, at(0), at(h / 2), h / 2, end, n);
    }
    Frame f;
    if (std::getenv("SF3_GPU_TIME")) {          // how long VDP2's part of this picture takes: the best of 20 tries, other programs use the GPU too
        const int w = g_sf3_wide * s.width / 320;
        Frame b;
        auto spent = [&](int n) {
            auto from = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i) r.draw(s, g_sf3_gpu_scale, w, w, g_sf3_gpu_hide);
            r.read(b);
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        };
        spent(1);                               // VDP1's lists are drawn by this one and gone after
        double few = 1e9, many = 1e9;
        for (int i = 0; i < 20; ++i) { few = std::min(few, spent(1)); many = std::min(many, spent(9)); }
        std::fprintf(stderr, "gpu time: %.3f ms\n", (many - few) / 8);
    }
    if (r.draw(ours ? half : s, g_sf3_gpu_scale, side, side, g_sf3_gpu_hide) && r.read(f)) write_png(path, f);
}
