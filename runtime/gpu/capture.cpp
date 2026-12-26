// SF3-PC-Origin - what the video chips hold, taken for the renderer: the registers line by line as the raster passes
// (a game may change them on the way down the picture), the memories when it starts. A game loads new patterns while
// a picture that no longer needs the old ones is still being shown, and turns the screen off at the next VBlank; its
// loading comes earlier here than on a Saturn, so what it writes on the way down is kept for the next picture.
#include "renderer.h"
#include "saturn.h"
#include "sf3.h"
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
    vdp1_stream_take(s.vdp1);
    s.shown = vdp1_shown();
    s.own_sprites = !g_sf3_soft_sprites && vdp1_stream_whole(s.shown) && s.vdp1.plain && s.width <= 352 && !g_double && !(vdp1_reg_read(0, 2) & 7);
    s.sprite_w = s.width > 352 ? 1024 : 512;
    s.sprite_h = g_double ? 512 : 256;
    if (s.own_sprites) return;
    s.sprite.resize((size_t)s.sprite_w * s.sprite_h);
    for (int y = 0; y < s.sprite_h; ++y) for (int x = 0; x < s.sprite_w; ++x) s.sprite[(size_t)y * s.sprite_w + x] = vdp1_dot(x, y, g_double);
}

// Pictures of a run without a window, beside the ones of the software renderer.
bool g_sf3_gpu_shots;
int g_sf3_gpu_scale = 1, g_sf3_gpu_hide, g_sf3_texture;      // --texture: 0-2, of 3D models
std::string g_sf3_font;                         // --font: of the translation, without a window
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
    static VideoState s;
    video_state_take(s);
    // where the registers of the picture's lines are not those of its end
    for (int o = 0; o < kLineWords * 4; o += 2) {
        auto at = [&](int l) { uint32_t v = s.regs[(size_t)l * kLineWords + o / 4]; return (o & 2) ? v & 0xFFFF : v >> 16; };
        uint32_t end = g_vdp2_regs[o] << 8 | g_vdp2_regs[o + 1];
        int n = 0, h = s.height > 240 ? s.height / 2 : s.height;
        for (int l = 0; l < h; ++l) n += at(l) != end;
        if (n && o != 4 && o != 10) sat_trace("line registers: %03X is %04X on line 0, %04X on line %d, %04X at the end (%d lines differ)", o, at(0), at(h / 2), h / 2, end, n);
    }
    Frame f;
    r.water = !g_sf3_no_water;
    r.font = g_sf3_font;
    r.texture = g_sf3_texture;
    if (r.draw(s, g_sf3_gpu_scale, g_sf3_wide * s.width / 320, g_sf3_wide * s.width / 320, g_sf3_gpu_hide) && r.read(f)) write_png(path, f);
}
