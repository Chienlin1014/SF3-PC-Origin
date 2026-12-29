// SF3-PC-Origin - the Saturn's VDP2 as a compute shader: every pixel works out its scroll screens, rotation screen,
// sprite dot, windows, priorities and colour calculation from the chip's registers and memory.
// Written from the behaviour of the hardware; works at any whole multiple of the original resolution.
// Compiled twice: with TEXTURE a ground in perspective is drawn smooth (the setting 貼圖), without it dot by dot.
ByteAddressBuffer vram : register(t0);          // as the bus sees it, big-endian
ByteAddressBuffer cram : register(t1);
StructuredBuffer<uint> line_regs : register(t2);// the registers as they were on each line: 72 words of 32 bits a line
Texture2D<uint> fine : register(t4);            // where VDP1 drew a letter's soft edge (vdp1.hlsl)
Texture2D<uint> sprite : register(t3);          // VDP1's framebuffer: a 16-bit dot | its depth under water << 16 | parts of its colour << 24
RWTexture2D<unorm float4> picture : register(u0);
cbuffer Frame : register(b0) {
    int scale;                                  // output pixels to a dot, across and down
    int fb_scale;                               // ... in the sprite framebuffer
    int width, height;                          // the original picture in dots
    int left;                                   // dots shown to the left of it
    int hide;                                   // a bit per layer not drawn, for finding faults
    int water;                                  // the water correction is on
    int side;                                   // dots of the sprite framebuffer before the picture's first
    int finer;                                  // of the ground: 1 smooth, 2 redrawn
    int ground;                                 // the rotation parameters that show one in perspective: 1 A, 2 B
};
#define LINE_WORDS 72
static uint LN;                                 // the line whose registers count

uint R(uint o) { uint v = line_regs[LN * LINE_WORDS + (o >> 2)]; return (o & 2) ? v & 0xFFFF : v >> 16; }
uint swap(uint v) { v = (v & 0x00FF00FF) << 8 | (v >> 8 & 0x00FF00FF); return v << 16 | v >> 16; }
uint V32(uint a) { return swap(vram.Load(a & 0x7FFFC)); }
uint V16(uint a) { uint v = V32(a); return (a & 2) ? v & 0xFFFF : v >> 16; }
uint V8(uint a) { return V32(a) >> (8 * (3 - (a & 3))) & 0xFF; }
int sx(uint v, uint bits) { return (int)(v << (32 - bits)) >> (32 - bits); }

struct Dot { bool on; bool msb; bool spr; bool scc; uint code; uint3 rgb; };   // spr, scc: the pattern's special bits
static const Dot NONE = (Dot)0;

uint3 rgb555(uint v) { return uint3(v & 31, v >> 5 & 31, v >> 10 & 31) << 3; }
uint3 palette(uint i, out bool msb) {
    uint mode = R(0x0E) >> 12 & 3;
    if (mode >= 2) { uint v = swap(cram.Load((i & 0x3FF) << 2)); msb = v >> 31; return uint3(v & 255, v >> 8 & 255, v >> 16 & 255); }
    uint at = (i & 0x3FF) * 2;                  // not a choice of two masks: fxc made that 0x3FF for both
    if (mode == 1) at += (i & 0x400) * 2;
    uint w = swap(cram.Load(at & 0xFFC));
    w = (i & 1) ? w & 0xFFFF : w >> 16;
    msb = w >> 15;
    return rgb555(w);
}

// What a scroll or rotation screen shows and where in it: every screen ends in one fetch(), so the compiler has one
// copy of it to work on.
struct Screen {
    uint format;                                // 0-4: 16, 256, 2048 colours by palette, RGB 5:5:5, RGB 8:8:8
    bool big;                                   // characters of 2x2 cells
    uint pnc, plane, offset;                    // pattern name control, plane size, colour RAM offset
    bool solid;                                 // code 0 is a colour too
    uint across, mapreg, mapofs;                // planes across the map, the map registers, the map offset
    bool bitmap; uint bmsize, nums;             // a bitmap: its size and its palette and special bits
    bool same; uint name;                       // every character is this one (screen over)
    bool show;
    int2 at;
};

Dot fetch(Screen s) {
    static const uint row_log[5] = {2, 3, 4, 4, 5};                         // a cell's row in bytes, as a power of two
    uint2 p = (uint2)s.at;
    uint a, x, pal;
    Dot d = NONE;
    if (s.bitmap) {
        uint w = (s.bmsize & 2) ? 1024 : 512, h = (s.bmsize & 1) ? 512 : 256;
        p &= uint2(w - 1, h - 1);
        uint bytes = s.format == 0 ? w / 2 : s.format == 1 ? w : s.format <= 3 ? w * 2 : w * 4;
        a = s.mapofs * 0x20000 + p.y * bytes; x = p.x; pal = (s.nums & 7) << 4;
        d.spr = s.nums >> 5 & 1; d.scc = s.nums >> 4 & 1;
    } else {
        uint2 size_log = uint2((s.plane & 1) ? 10 : 9, (s.plane & 2) ? 10 : 9), size = 1u << size_log;
        uint2 pl = (p >> size_log) & (s.across - 1);
        uint k = pl.y * s.across + pl.x, maps = R(s.mapreg + (k & ~1u));
        uint num = (s.mapofs << 6 | ((k & 1) ? maps >> 8 & 63 : maps & 63)) & ~s.plane;     // a plane of several pages starts at a multiple of its size
        uint2 q = p & (size - 1);
        num += (q.y >> 9) * ((s.plane & 1) ? 2 : 1) + (q.x >> 9);
        bool one = s.same || (s.pnc >> 15);
        uint name = one ? 2 : 4, sh = s.big ? 4 : 3, row = 512u >> sh;
        uint at = num * row * row * name + ((q.y & 511) >> sh) * row * name + ((q.x & 511) >> sh) * name;
        uint pair = V32(at), n = one ? ((at & 2) ? pair & 0xFFFF : pair >> 16) : pair >> 16, ch;
        if (s.same) n = s.name;
        bool hf, vf;
        if (!one) { vf = n >> 15; hf = n >> 14 & 1; d.spr = n >> 13 & 1; d.scc = n >> 12 & 1; pal = n & 0x7F; ch = pair & 0x7FFF; }
        else {
            uint sup = s.pnc & 31;
            bool wide = s.pnc >> 14 & 1;
            d.spr = s.pnc >> 9 & 1; d.scc = s.pnc >> 8 & 1;
            pal = s.format == 0 ? (s.pnc >> 5 & 7) << 4 | n >> 12 : (n >> 12 & 7) << 4;
            hf = !wide && (n >> 10 & 1); vf = !wide && (n >> 11 & 1);
            uint low = wide ? n & 0xFFF : n & 0x3FF;
            if (!s.big) ch = wide ? (sup & 0x1C) << 10 | low : sup << 10 | low;
            else ch = (wide ? (sup & 0x10) << 10 : (sup & 0x1C) << 10) | low << 2 | (sup & 3);
        }
        uint edge = s.big ? 15 : 7;
        uint2 c = q & edge;
        if (hf) c.x = edge - c.x;
        if (vf) c.y = edge - c.y;
        uint rl = row_log[s.format];
        a = ch * 0x20 + (((c.y >> 3) * 2 + (c.x >> 3)) << (rl + 3)) + ((c.y & 7) << rl);
        x = c.x & 7;
    }
    a += s.format == 0 ? x >> 1 : s.format == 1 ? x : s.format <= 3 ? x * 2 : x * 4;
    uint w = V32(a), v;
    if (s.format == 4) { d.msb = w >> 31; d.on = s.solid || d.msb; d.rgb = uint3(w & 255, w >> 8 & 255, w >> 16 & 255); return d; }
    v = (a & 2) ? w & 0xFFFF : w >> 16;
    if (s.format == 3) { d.msb = v >> 15; d.on = s.solid || d.msb; d.rgb = rgb555(v); return d; }
    if (s.format == 2) { v &= 0x7FF; }
    else { v = (a & 1) ? v & 255 : v >> 8; if (s.format == 0) v = (x & 1) ? v & 15 : v >> 4; }
    d.on = s.solid || v;
    d.code = v & 15;
    d.rgb = palette(s.offset + (s.format == 0 ? pal << 4 : s.format == 1 ? (pal & 0x70) << 4 : 0) + v, d.msb);
    return d;
}

// ---- the four normal scroll screens -------------------------------------------------------------------
uint2 mosaic(uint bit, uint2 p) {
    uint m = R(0x22);
    if (m >> bit & 1) p -= p % (uint2(m >> 8 & 15, m >> 12 & 15) + 1);
    return p;
}
Screen nbg(uint n, float2 at) {                 // at: dots from the top left of the original picture
    Screen s = (Screen)0;
    uint ctl = R(n < 2 ? 0x28 : 0x2A), sh = (n == 1) ? 8 : (n == 3) ? 4 : 0;
    uint c = ctl >> sh;
    // never `value & (condition ? mask : mask)` in here: fxc's optimiser keeps the smaller mask for both
    if (n == 0) s.format = c >> 4 & 7; else if (n == 1) s.format = c >> 4 & 3; else s.format = c >> 1 & 1;
    s.big = (c & 1) != 0;
    s.pnc = R(0x30 + n * 2);
    s.plane = R(0x3A) >> (n * 2) & 3;
    s.offset = (R(0xE4) >> (n * 4) & 7) << 8;
    s.solid = (R(0x20) >> (8 + n) & 1) != 0;
    s.across = 2;
    s.mapreg = 0x40 + n * 4;
    s.mapofs = R(0x3C) >> (n * 4) & 7;
    s.show = true;
    int ln = (int)at.y;
    float2 p = at;
    if (R(0x22) >> n & 1) p = mosaic(n, (uint2)(int2)at);
    if (n >= 2) {
        uint o = 0x90 + (n - 2) * 4;
        int2 q = (int2)floor(p) + int2(R(o) & 0x7FF, R(o + 2) & 0x7FF);
        s.at = q & 0x7FF;
    } else {
    uint o = 0x70 + n * 0x10, sc = R(0x9A) >> (n * 8);
    float2 zoom = float2((R(o + 8) & 7) + (R(o + 10) >> 8) / 256.0, (R(o + 12) & 7) + (R(o + 14) >> 8) / 256.0);
    float2 from = float2((R(o) & 0x7FF) + (R(o + 2) >> 8) / 256.0, (R(o + 4) & 0x7FF) + (R(o + 6) >> 8) / 256.0);
    float y = p.y * zoom.y;
    if (sc & 0x0E) {                            // the line scroll table: x, y, zoom, those that are on, every 1-8 lines
        uint step = 1u << (sc >> 4 & 3), k = ((sc >> 1 & 1) + (sc >> 2 & 1) + (sc >> 3 & 1)) * 4;
        uint a = ((R(0xA0 + n * 4) & 7) << 16 | (R(0xA2 + n * 4) & 0xFFFE)) * 2 + (ln / step) * k;
        if (sc & 2) { uint v = V32(a); from.x += (v >> 16 & 0x7FF) + (v >> 8 & 255) / 256.0; a += 4; }
        if (sc & 4) { uint v = V32(a); y = (v >> 16 & 0x7FF) + (v >> 8 & 255) / 256.0 + (p.y - (ln - ln % step)) * zoom.y; a += 4; }
        if (sc & 8) { uint v = V32(a); zoom.x = (v >> 16 & 7) + (v >> 8 & 255) / 256.0; }
    }
    if (sc & 1) {                               // the vertical cell scroll table, shared by the two screens when both use it
        bool both = (R(0x9A) & 0x101) == 0x101;
        uint col = (uint)max(0, (int)floor(p.x)) >> 3;
        uint a = ((R(0x9C) & 7) << 16 | (R(0x9E) & 0xFFFE)) * 2 + col * (both ? 8 : 4) + (both && n == 1 ? 4 : 0);
        uint v = V32(a);
        y += (v >> 16 & 0x7FF) + (v >> 8 & 255) / 256.0;
    }
    int2 q = (int2)floor(float2(from.x + p.x * zoom.x, from.y + y) + 1.0 / 1024);
    s.bitmap = (c & 2) != 0; s.bmsize = c >> 2 & 3; s.nums = R(0x2C) >> (n * 8);
    s.at = q & 0x7FF;
    }
    return s;
}

// ---- the rotation screen ----------------------------------------------------------------------------------
float fix(uint v, uint bits, float one) { return (float)sx(v, bits) / one; }
struct Coeff { bool clear; float k; uint line_colour; };
Coeff coefficient(uint which, float ka) {
    Coeff c;
    uint ctl = R(0xB4) >> (which * 8), i = (R(0xB6) >> (which * 8) & 7) << 16 | ((uint)(int)floor(ka) & 0xFFFF), v;
    bool in_cram = R(0x0E) >> 15, coord = (ctl >> 2 & 3) == 3;
    if (ctl & 2) {
        v = in_cram ? 0 : V16(i * 2);
        if (in_cram) { uint a = 0x800 | (i * 2 & 0x7FE); v = swap(cram.Load(a & 0xFFC)); v = (a & 2) ? v & 0xFFFF : v >> 16; }
        c.clear = v >> 15; c.line_colour = 0;
        c.k = coord ? fix(v, 15, 4) : fix(v, 15, 1024);
    } else {
        v = in_cram ? swap(cram.Load(0x800 | (i * 4 & 0x7FC))) : V32(i * 4);
        c.clear = v >> 31; c.line_colour = v >> 24 & 0x7F;
        c.k = coord ? fix(v, 24, 256) : fix(v, 24, 65536);
    }
    return c;
}
struct Turn {
    float2 at; bool clear; bool own_line; uint line_colour;
#ifdef TEXTURE
    float2 across, down;                        // how far the next dot of the picture is, on the map
#endif
};
Turn rotate(uint which, float2 p) {
    uint t = (((R(0xBC) & 7) << 16 | (R(0xBE) & 0xFFFE)) * 2 & 0x7FF7F) + which * 0x80;
    float xst = fix(V32(t), 29, 65536), yst = fix(V32(t + 4), 29, 65536), zst = fix(V32(t + 8), 29, 65536);
    float dxst = fix(V32(t + 0x0C), 19, 65536), dyst = fix(V32(t + 0x10), 19, 65536);
    float dx = fix(V32(t + 0x14), 19, 65536), dy = fix(V32(t + 0x18), 19, 65536);
    float3 ma = float3(fix(V32(t + 0x1C), 20, 65536), fix(V32(t + 0x20), 20, 65536), fix(V32(t + 0x24), 20, 65536));
    float3 mb = float3(fix(V32(t + 0x28), 20, 65536), fix(V32(t + 0x2C), 20, 65536), fix(V32(t + 0x30), 20, 65536));
    float3 pp = float3(sx(V16(t + 0x34), 14), sx(V16(t + 0x36), 14), sx(V16(t + 0x38), 14));
    float3 cc = float3(sx(V16(t + 0x3C), 14), sx(V16(t + 0x3E), 14), sx(V16(t + 0x40), 14));
    float2 mm = float2(fix(V32(t + 0x44), 30, 65536), fix(V32(t + 0x48), 30, 65536));
    float2 k = float2(fix(V32(t + 0x4C), 24, 65536), fix(V32(t + 0x50), 24, 65536));
    float3 s = float3(xst + dxst * p.y, yst + dyst * p.y, zst) - pp;
    float2 sp = float2(dot(ma, s), dot(mb, s));
    float2 vp = float2(dot(ma, pp - cc), dot(mb, pp - cc)) + cc.xy + mm;
    float2 d = float2(ma.x * dx + ma.y * dy, mb.x * dx + mb.y * dy);
    Turn o;
    o.clear = false; o.own_line = false; o.line_colour = 0;
    uint ctl = R(0xB4) >> (which * 8);
#ifdef TEXTURE
    float steeper = 0;
#endif
    if (ctl & 1) {
        float ka0 = (float)(V32(t + 0x54) >> 6) / 1024, kv = fix(V32(t + 0x58), 26, 65536), kh = fix(V32(t + 0x5C), 26, 65536);
        float ly = floor(p.y), lx = floor(p.x);
        Coeff c = coefficient(which, ka0 + kv * ly + kh * lx);
#ifdef TEXTURE
        bool next = !c.clear;                   // how far the next line is counts at every size
#else
        bool next = scale > 1 && !c.clear;
#endif
        if (next) {                             // between the original lines the coefficient goes on evenly
            Coeff b = coefficient(which, ka0 + kv * (ly + 1) + kh * lx);
#ifdef TEXTURE
            if (!b.clear) steeper = b.k - c.k;
#endif
            if (!b.clear && abs(b.k - c.k) < abs(c.k) * 0.5) c.k = lerp(c.k, b.k, p.y - ly);
        }
        o.clear = c.clear; o.line_colour = c.line_colour; o.own_line = ctl >> 4 & 1;
        uint mode = ctl >> 2 & 3;
        if (mode == 0) k = c.k.xx; else if (mode == 1) k.x = c.k; else if (mode == 2) k.y = c.k; else vp.x = c.k;
    }
    o.at = k * (sp + d * p.x) + vp;
#ifdef TEXTURE
    o.across = k * d;
    o.down = k * float2(ma.x * dxst + ma.y * dyst, mb.x * dxst + mb.y * dyst) + steeper * (sp + d * p.x);
#endif
    return o;
}
void place(inout Screen s, uint which, int2 q) {   // a dot of the map, and what is past its edges
    uint over = R(0x3A) >> (which ? 14 : 10) & 3;
    int2 area = int2((s.plane & 1) ? 4096 : 2048, (s.plane & 2) ? 4096 : 2048);
    if (s.bitmap) area = int2(512, s.bmsize ? 512 : 256);
    bool outside = any(q < 0) || any(q >= area);
    s.same = !s.bitmap && over == 1 && outside;
    s.show = !(over == 2 && outside) && !(over == 3 && (any(q < 0) || any(q >= 512)));
    s.at = q & (area - 1);
}
Screen rbg(uint which, bool as_nbg0, float2 at) {
    Screen s = (Screen)0;
    uint ctl = as_nbg0 ? R(0x28) : R(0x2A) >> 8;
    s.format = ctl >> 4 & 7; s.big = ctl & 1;
    s.pnc = as_nbg0 ? R(0x30) : R(0x38);
    s.plane = R(0x3A) >> (which ? 12 : 8) & 3;
    s.offset = (as_nbg0 ? R(0xE4) & 7 : R(0xE6) & 7) << 8;
    s.solid = R(0x20) >> (as_nbg0 ? 8 : 12) & 1;
    s.across = 4;
    s.mapreg = which ? 0x60 : 0x50;
    s.mapofs = R(0x3E) >> (which * 4) & 7;
    s.bitmap = (ctl & 2) != 0; s.bmsize = ctl >> 2 & 1; s.nums = as_nbg0 ? R(0x2C) : R(0x2E);
    s.name = R(0xB8 + which * 2);
    place(s, which, (int2)floor(at + 1.0 / 1024));
    return s;
}

#ifdef TEXTURE
#define SHARES
#include "smooth.hlsli"
// The ground at a point of the map between its dots: each dot around is looked up by its place there, so characters,
// pages, flips and what is past the edges come out right. What a dot says of itself goes by the greater part of them.
Dot ground_at(Screen s, uint which, Turn t) {
    float2 across = t.across / scale, down = t.down / scale;
    float wide = length(across), high = length(down), foot = max(wide, high);
    float far = saturate((foot - 0.7) / 0.4);   // many dots to a pixel: their average, so that nothing sparkles
    float2 c = t.at - 0.5;
    int2 base = (int2)floor(c);
    // the average: 16 places all over the pixel, more of them along its longer way
    int nx = wide > high * 2 ? 8 : high > wide * 2 ? 2 : 4, ny = 16 / nx;
    float3 sum = 0, votes = 0;
    float there = 0, most = 0;
    Dot o = NONE;
    [loop] for (int mean = 0; mean < 2; ++mean) {
        float part = mean ? far : 1 - far;
        [branch] if (part > 0) {
            float3 px[16], col = 0;
            float on[16], share[16], much = 0;
            uint said[16];
            int i;
            [loop] for (i = 0; i < 16; ++i) {
                int2 q = base + int2(i & 3, i >> 2) - 1;
                if (mean) q = (int2)floor(t.at + across * (((i % nx) + 0.5) / nx) + down * (((i / nx) + 0.5) / ny));
                place(s, which, q);
                Dot d = NONE;
                [branch] if (s.show && (finer == 2 || mean || ((i + 5) & 10) == 10)) d = fetch(s);     // smooth asks only for the middle four
                px[i] = d.on ? to_eye((float3)d.rgb / 8) : 0;
                on[i] = d.on;
                said[i] = (uint)d.spr | (uint)d.scc << 1 | (uint)d.msb << 2 | d.code << 4;
            }
            bool drawn;
            [branch] if (mean) {
                [unroll] for (i = 0; i < 16; ++i) { share[i] = on[i]; col += px[i]; much += on[i]; }
                drawn = much >= 8;
                col = from_eye(col / max(much, 1));
            } else {
                drawn = between(px, on, c - base, finer == 2, foot, col);
                share = shares;
                [unroll] for (i = 0; i < 16; ++i) much += share[i];
            }
            [branch] if (drawn) {
                [unroll] for (i = 0; i < 16; ++i) {
                    float w = share[i] / much * part;
                    votes += float3(said[i] & 1, said[i] >> 1 & 1, said[i] >> 2 & 1) * w;
                    if (w > most) { most = w; o.code = said[i] >> 4; }
                }
                sum += col * part; there += part;
            }
        }
    }
    o.on = there >= 0.5;
    votes *= 2;
    o.spr = votes.x >= there; o.scc = votes.y >= there; o.msb = votes.z >= there;
    o.rgb = (uint3)clamp(sum / max(there, 1e-4) * 8 + 0.5, 0, 255);
    return o;
}
#endif

// ---- windows ------------------------------------------------------------------------------------------------
bool in_window(uint n, float2 p, int hires) {
    uint o = 0xC0 + n * 8;
    int x0 = R(o) & 0x3FF, x1 = R(o + 4) & 0x3FF, y0 = R(o + 2) & 0x1FF, y1 = R(o + 6) & 0x1FF;
    uint t = R(0xD8 + n * 4);
    if (t >> 15) { uint v = V32(((t & 7) << 16 | (R(0xDA + n * 4) & 0xFFFE)) * 2 + (uint)p.y * 4); x0 = v >> 16 & 0x3FF; x1 = v & 0x3FF; if (x0 > x1) return false; }
    int x = (int)floor(p.x), y = (int)floor(p.y);
    uint box = n ? 0 : line_regs[LN * LINE_WORDS + 2];
    if (box >> 31) return x >= (int)(box >> 16 & 0x7FFF) - 1024 && x <= (int)(box & 0xFFFF) - 1024 && y >= y0 && y <= y1;     // of a box, put where its frame is (boxes.cpp)
    if (!hires) { x0 >>= 1; x1 >>= 1; }
    if (x0 <= 0) x0 = -1000;                    // a window that reaches the picture's edge goes on to the wide one's
    if (x1 >= width - 1) x1 = 2000;
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}
static bool W0, W1, WS;
bool covered(uint c) {                          // a screen's window control: is it cut here?
    bool all = c >> 7 & 1, any_ = false, both = true, used = false;
    if (c & 2) { bool e = W0 != (bool)(c & 1); used = true; any_ = any_ || e; both = both && e; }
    if (c & 8) { bool e = W1 != (bool)(c >> 2 & 1); used = true; any_ = any_ || e; both = both && e; }
    if (c & 32) { bool e = WS != (bool)(c >> 4 & 1); used = true; any_ = any_ || e; both = both && e; }
    return used && (all ? both : any_);
}

// ---- the picture ----------------------------------------------------------------------------------------------
struct Layer { uint rank; uint3 rgb; bool calc; uint ratio; uint bit; bool direct; };    // rank 0: nothing there; bit: its place in the enable registers; direct: RGB, not from the palette

bool special_code(uint n, uint code) { uint c = R(0x26); c = (R(0x24) >> n & 1) ? c >> 8 : c & 255; return c >> (code >> 1 & 7) & 1; }
Layer scroll_layer(uint n, Dot d, uint order) { // n: 0-3 the normal screens, 4 the rotation screen
    Layer l = (Layer)0;
    l.bit = n;
    if (!d.on) return l;
    uint pri = n == 4 ? R(0xFC) & 7 : R(0xF8 + (n >> 1) * 2) >> ((n & 1) * 8) & 7;
    uint pm = R(0xEA) >> (n * 2) & 3, cm = R(0xEE) >> (n * 2) & 3;
    if (pm == 1) pri = (pri & 6) | (uint)d.spr;
    else if (pm == 2) pri = (pri & 6) | (uint)(d.spr && special_code(n, d.code));
    if (!pri) return l;
    l.rank = pri * 8 + order;
    l.rgb = d.rgb;
    l.calc = R(0xEC) >> n & 1;
    if (cm == 1) l.calc = l.calc && d.scc;
    else if (cm == 2) l.calc = l.calc && d.scc && special_code(n, d.code);
    else if (cm == 3) l.calc = l.calc && d.msb;
    l.ratio = n == 4 ? R(0x10C) & 31 : R(0x108 + (n >> 1) * 2) >> ((n & 1) * 8) & 31;
    return l;
}

// A dot of the sprite framebuffer: its type says which bits are priority, colour calculation, shadow and colour.
struct SpriteDot { Layer sp; bool shade_below, shade_self, flag; uint shade_rank; };
SpriteDot sprite_dot(uint sv) {
    uint spctl = R(0xE0), type = spctl & 15;
    Layer sp = (Layer)0;
    sp.bit = 6;
    bool shade_below = false, shade_self = false;
    uint shade_rank = 0;
    bool flag = false;                          // the shadow or window bit
    if ((spctl >> 5 & 1) && (sv >> 15) && type < 8) {                       // an RGB dot
        uint pri = R(0xF0) & 7;
        if (pri) { sp.rank = pri * 8 + 7; sp.rgb = rgb555(sv); sp.direct = true; sp.ratio = R(0x100) & 31; }
        sp.calc = R(0xEC) >> 6 & 1;
        uint cn = spctl >> 8 & 7, cs = spctl >> 12 & 3;
        sp.calc = sp.calc && (cs == 0 ? pri <= cn : cs == 1 ? pri == cn : cs == 2 ? pri >= cn : true);
    } else {
        static const uint pri_at[16] = {14, 13, 14, 13, 13, 12, 12, 12, 7, 7, 6, 0, 7, 7, 6, 0};
        static const uint pri_n[16]  = {2, 3, 1, 2, 2, 3, 3, 3, 1, 1, 2, 0, 1, 1, 2, 0};
        static const uint cc_at[16]  = {11, 11, 11, 11, 10, 11, 10, 9, 0, 6, 0, 6, 0, 6, 0, 6};
        static const uint cc_n[16]   = {3, 2, 3, 2, 3, 1, 2, 3, 0, 1, 0, 2, 0, 1, 0, 2};
        static const uint dc_n[16]   = {11, 11, 11, 11, 10, 11, 10, 9, 7, 6, 6, 6, 8, 8, 8, 8};
        uint dc = sv & ((1u << dc_n[type]) - 1), pi = sv >> pri_at[type] & ((1u << pri_n[type]) - 1), ci = sv >> cc_at[type] & ((1u << cc_n[type]) - 1);
        flag = type >= 2 && type < 8 && (sv >> 15);
        uint pri = R(0xF0 + (pi >> 1) * 2) >> ((pi & 1) * 8) & 7;
        bool window_bit = spctl >> 4 & 1;
        if (dc == (1u << dc_n[type]) - 2) { shade_below = pri != 0; shade_rank = pri * 8 + 7; }     // normal shadow
        else if (dc) {
            bool msb;
            uint3 rgb = palette(((R(0xE6) >> 4 & 7) << 8) + dc, msb);
            if (pri) { sp.rank = pri * 8 + 7; sp.rgb = rgb; sp.ratio = R(0x100 + (ci >> 1) * 2) >> ((ci & 1) * 8) & 31; }
            uint cn = spctl >> 8 & 7, cs = spctl >> 12 & 3;
            sp.calc = (R(0xEC) >> 6 & 1) && (cs == 0 ? pri <= cn : cs == 1 ? pri == cn : cs == 2 ? pri >= cn : msb);
            shade_self = flag && !window_bit;
        } else if (flag && !window_bit) { shade_below = pri != 0 && (R(0xE2) >> 8 & 1); shade_rank = pri * 8 + 7; }
    }
    SpriteDot o;
    o.sp = sp; o.shade_below = shade_below; o.shade_self = shade_self; o.flag = flag; o.shade_rank = shade_rank;
    return o;
}

// The layers of a dot into its colour. line_low: what the rotation adds to the line colour screen, if line_own.
uint3 mix_layers(Layer ls[7], SpriteDot d, uint line_low, bool line_own, uint hires) {
    // the first three from the front
    uint i1 = 6, i2 = 6, i3 = 6, r = 0, i;
    for (i = 0; i < 7; ++i) if (ls[i].rank > r) { r = ls[i].rank; i1 = i; }
    uint top = r; r = 0;
    for (i = 0; i < 7; ++i) if (ls[i].rank > r && ls[i].rank < top) { r = ls[i].rank; i2 = i; }
    uint second = r; r = 0;
    for (i = 0; i < 7; ++i) if (ls[i].rank > r && ls[i].rank < second) { r = ls[i].rank; i3 = i; }
    Layer a = ls[i1], b = ls[i2], c = ls[i3];
    if (a.bit == 5) b = c = a;

    uint3 colour = a.rgb;
    uint ccctl = R(0xEC), wcc = R(0xD6) >> 8;
    bool calc = a.calc && a.bit != 5 && !covered(wcc & 0xFF);
    uint line_bit = a.bit == 6 ? 5 : a.bit;     // the line colour screen's enable bits are the scroll screens', then the sprites'
    bool line_in = a.bit != 5 && (R(0xE8) >> line_bit & 1);
    if (calc) {
        uint3 under = b.rgb;
        uint ratio = (ccctl >> 9 & 1) ? b.ratio : a.ratio;
        // Extended calculation: what is under may itself be a blend with what is under that; with 2048 or 24-bit
        // palettes the palette's port is busy, so only RGB screens can come in that way.
        bool deep = (ccctl >> 10 & 1) && !hires, any_format = (R(0x0E) >> 12 & 3) == 0;
        bool b_in = any_format || b.direct, c_in = b.calc && b.bit != 5 && (any_format || c.direct);
        if (line_in) {
            uint la = ((R(0xA8) & 7) << 16 | R(0xAA)) * 2, li;
            if (R(0xA8) >> 15) la += LN * 2;
            li = V16(la) & 0x7FF;
            if (line_own) li = (li & 0x780) | line_low;
            bool m;
            uint3 lc = palette(li, m);
            if (deep && (ccctl >> 5 & 1) && b_in) under = c_in ? (lc * 2 + b.rgb + c.rgb) >> 2 : (lc + b.rgb) >> 1;
            else under = lc;
            if (ccctl >> 9 & 1) ratio = R(0x10E) & 31;
        } else if (deep && c_in) under = (b.rgb + c.rgb) >> 1;
        if (ccctl >> 8 & 1) colour = min(a.rgb + under, 255);
        else colour = (a.rgb * (31 - ratio) + under * (ratio + 1)) >> 5;
    }
    // colour offset, then shadow, by what is in front
    if (R(0x110) >> a.bit & 1) {
        uint o = (R(0x112) >> a.bit & 1) ? 0x11A : 0x114;
        int3 off = int3(sx(R(o), 9), sx(R(o + 2), 9), sx(R(o + 4), 9));
        colour = (uint3)clamp((int3)colour + off, 0, 255);
    }
    bool takes = a.bit == 6 ? false : R(0xE2) >> a.bit & 1;
    if ((d.shade_below && takes && d.shade_rank > a.rank) || (a.bit == 6 && d.shade_self)) colour >>= 1;
    return colour;
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    float2 at = (float2)id.xy / scale - float2(left, 0);        // dots
    uint lsmd, hreso;
    LN = 0;
    lsmd = R(0) >> 6 & 3; hreso = R(0) & 7;
    int per_line = lsmd == 3 ? 2 : 1, hires = hreso >> 1 & 1;
    LN = (uint)at.y / per_line;
    uint tvmd = R(0);
    bool inside = at.x >= 0 && at.x < width;
    // the back screen
    uint ba = ((R(0xAC) & 7) << 16 | R(0xAE)) * 2;
    if (R(0xAC) >> 15) ba += LN * 2;
    uint3 back = rgb555(V16(ba));
    if (!(tvmd >> 15)) { picture[id.xy] = (tvmd >> 8 & 1) ? float4(back / 255.0, 1) : float4(0, 0, 0, 1); return; }
    uint on = R(0x20) & ~(uint)hide;
    // Normal screen 0 made of characters and standing still is a page as wide as the original picture (the sage's room);
    // what the game keeps beside it is not for showing.
    if (!inside && (R(0x20) & 0x21) == 1 && !(R(0x28) & 2) && !(R(0x70) & 0x7FF)) { picture[id.xy] = float4(0, 0, 0, 1); return; }

    int3 sprite_at = int3((int2)floor((at + float2(side, 0)) * fb_scale + 1.0 / 256), 0);
    uint sv = sprite.Load(sprite_at), part = fine.Load(sprite_at);
    if (at.x < -side || at.x >= width + side) sv = part = 0;
    uint sunk = sv >> 16 & 255, parts = sv >> 24;                       // under water, by our own drawing: 1-255
    sv &= 0xFFFF;
    SpriteDot dot0 = sprite_dot(sv);
    if (dot0.sp.direct) dot0.sp.rgb += uint3(parts & 7, parts >> 3 & 7, (parts >> 6) * 2);     // of a smooth texture
    WS = dot0.flag && (R(0xE0) >> 4 & 1);
    W0 = in_window(0, at, hires); W1 = in_window(1, at, hires);
    bool no_sprites = covered(R(0xD4) >> 8 & 0xFF) || (hide >> 6 & 1);
    if (no_sprites) { dot0.sp.rank = 0; dot0.shade_below = false; }

    // the scroll screens
    Layer ls[7];
    ls[0] = dot0.sp;
    uint line_low = 0; bool line_own = false;
    bool r1 = on >> 5 & 1;
    uint deep0 = (on & 1) ? R(0x28) >> 4 & 7 : 0, deep1 = (on & 2) ? R(0x28) >> 12 & 3 : 0;

    // the rotation: by parameter A, by B, or by either
    Turn turns[2];
    uint rmode = R(0xB0) & 3, which = rmode == 1 ? 1 : 0;
    bool r0 = (on >> 4 & 1) && !covered(R(0xD4) & 0xFF);
    if (rmode == 3) which = covered(R(0xD6) & 0x8F) ? 1 : 0;
    float2 rp = at;
    if (R(0x22) >> 4 & 1) rp.x = mosaic(4, (uint2)max(at, 0)).x;
    [loop] for (uint w = 0; w < 2; ++w) {
        turns[w] = (Turn)0;
        bool need = (r0 && (w == which || rmode == 2)) || (r1 && w == 1);
        [branch] if (need) turns[w] = rotate(w, w == 1 && r1 ? at : rp);
    }
    if (rmode == 2 && turns[0].clear) which = 1;
    line_low = turns[which].line_colour; line_own = r0 && turns[which].own_line;

#ifdef TEXTURE
    // behind a sprite dot that lets nothing through the ground need not be fine
    bool hidden = dot0.sp.rank > (R(0xFC) & 7 | 1) * 8 + 6 && !dot0.sp.calc && !(part & 255) && !(water && sunk);
#endif
    [loop] for (uint k = 0; k < 5; ++k) {       // the four normal screens, then the rotation screen
        Layer l = (Layer)0;
        Screen s = (Screen)0;
        if (k == 4) { if (r0 && !turns[which].clear) s = rbg(which, false, turns[which].at); }
        else {
            bool show = r1 ? k == 0 : on >> k & 1;
            // with deep colours on screens 0 and 1 the others have no room
            if (!r1 && ((k == 1 && deep0 == 4) || (k == 2 && deep0 >= 2) || (k == 3 && (deep0 == 4 || deep1 >= 2)))) show = false;
            show = show && !covered(R(k < 2 ? 0xD0 : 0xD2) >> ((k & 1) * 8) & 0xFF);
            // with no ground and no normal screen 0 the others, standing still, are a page too (scenario 3's title)
            if (!inside && !(R(0x20) & 0x31) && k && !(R(k == 1 ? 0x80 : k == 2 ? 0x90 : 0x94) & 0x7FF)) show = false;
            if (show && r1) { if (!turns[1].clear) s = rbg(1, true, turns[1].at); }
            else if (show) s = nbg(k, at);
        }
#ifdef TEXTURE
        uint turned = k == 4 ? which : 1;       // only a rotation screen is four planes across
        [branch] if (s.across == 4 && (ground >> turned & 1) && !(k == 4 && hidden)) {
            l = scroll_layer(k, ground_at(s, turned, turns[turned]), k == 4 ? 6 : 5 - k); l.direct = s.format >= 3;
        } else
#endif
        [branch] if (s.show) { l = scroll_layer(k, fetch(s), k == 4 ? 6 : 5 - k); l.direct = s.format >= 3; }
        ls[k == 4 ? 1 : 2 + k] = l;
    }
    if (water && sunk && ls[1].rank) ls[0].rgb = (uint3)lerp((float3)ls[0].rgb, (float3)ls[1].rgb, 0.3 + 0.52 * sunk / 255.0);     // the sea is the rotation screen
    ls[6] = (Layer)0;
    ls[6].rank = 1; ls[6].rgb = back; ls[6].bit = 5; ls[6].direct = true; ls[6].ratio = R(0x10E) >> 8 & 31;

    float3 seen = (float3)mix_layers(ls, dot0, line_low, line_own, hires);
    [branch] if (part & 255) {                  // a letter's soft edge: the picture without it shows through
        SpriteDot dot1 = sprite_dot(part >> 16);
        if (no_sprites) { dot1.sp.rank = 0; dot1.shade_below = false; }
        ls[0] = dot1.sp;
        seen = lerp((float3)mix_layers(ls, dot1, line_low, line_own, hires), seen, (part & 255) / 255.0);
    }
    picture[id.xy] = float4(seen / 255.0, 1);
}
