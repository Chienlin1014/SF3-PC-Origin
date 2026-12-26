// SF3-PC-Origin - the Saturn's VDP1 as a compute shader: every pixel goes through the shapes that touch its tile in the
// order the game drew them, since shadows and half-transparency depend on what is there already. Shapes are worked
// out from their corners at the output's resolution, so edges and textures' slopes are as fine as the picture.
// Written from the behaviour of the hardware.
// Compiled twice: with TEXTURE the textures of 3D models are drawn smooth (the setting 貼圖), without it dot by dot.
// Never write `value & (condition ? mask : mask)` in here: fxc's optimiser keeps the smaller mask for both.
struct Shape {
    int2 a, b, c, d;                            // corners in dots: upper left, upper right, lower right, lower left
    uint tex, size;                             // the character's address; its width | height << 16
    uint mode, colour;                          // CMDPMOD | kind << 16 | flips << 20 | goes on to the left, right << 24 | textures 1 smooth, 2 redrawn << 27; CMDCOLR
    uint2 shade;                                // Gouraud colours a | b << 16, c | d << 16
    int4 clip;                                  // the user's window, both ends in it
    int2 sys;                                   // the system clip's far corner
    float4 sink;                                // with mode's bit 23: the corners' depth under water; with bit 26, a letter: its place in `letters`, 1 with a shadow
};
ByteAddressBuffer vram : register(t0);
StructuredBuffer<Shape> shapes : register(t1);
StructuredBuffer<uint> tiles : register(t2);    // a tile's first and last + 1 place in this same buffer, then shape numbers
Texture2D<float> letters : register(t3);        // letters of a font of the computer at the output's resolution
RWTexture2D<uint> fb : register(u0);
RWTexture2D<uint> fine : register(u1);          // where a letter covers a dot in part: how much (1-254) | the dot under it << 16
cbuffer PassInfo : register(b0) { int scale; int left; int tiles_across; int side; }     // left: dots of the framebuffer before dot 0; side: how far a clip at the picture's edge moves out;
#define TILE 8

uint V16(uint a) { uint v = vram.Load(a & 0x7FFFC); uint h = (a & 2) ? v >> 16 : v & 0xFFFF; return (h & 0xFF) << 8 | h >> 8; }
uint V8(uint a) { return vram.Load(a & 0x7FFFC) >> ((a & 3) * 8) & 0xFF; }

uint raw(uint tex, uint format, uint width, uint x, uint y) {
    uint i = y * width + x;
    if (format < 2) { uint v = V8(tex + (i >> 1)); return (i & 1) ? v & 15 : v >> 4; }
    if (format < 5) return V8(tex + i);
    return V16(tex + i * 2);
}

// The colour of a character's dot; false: nothing is drawn there.
bool texel(Shape s, uint x, uint y, out uint col) {
    uint format = s.mode >> 3 & 7, width = s.size & 0xFFFF, height = s.size >> 16;
    if (s.mode >> 20 & 1) x = width - 1 - x;
    if (s.mode >> 21 & 1) y = height - 1 - y;
    uint v = raw(s.tex, format, width, x, y);
    col = v;
    if (!(s.mode >> 6 & 1) && v == 0) return false;
    uint stop = format < 2 ? 15 : format < 5 ? 255 : 0x7FFF;
    if (!(s.mode >> 7 & 1)) {
        if (v == stop) return false;
        if (s.mode >> 22 & 1) {                 // the character has end codes: the second one in a row ends it
            uint n = 0;
            bool back = s.mode >> 20 & 1;
            uint count = back ? width - 1 - x : x;
            [loop] for (uint i = 0; i < count && n < 2; ++i) if (raw(s.tex, format, width, back ? width - 1 - i : i, y) == stop) ++n;
            if (n >= 2) return false;
        }
    }
    if (format == 0) col = (s.colour & 0xFFF0) | v;
    else if (format == 1) col = V16(s.colour * 8 + v * 2);
    else if (format == 2) col = (s.colour & 0xFFC0) | (v & 63);
    else if (format == 3) col = (s.colour & 0xFF80) | (v & 127);
    else if (format == 4) col = (s.colour & 0xFF00) | v;
    return true;
}

float far(float2 v) { v = abs(v); return max(v.x, v.y); }
float cross2(float2 a, float2 b) { return a.x * b.y - a.y * b.x; }

// Where p is across a line from a to b that is one dot thick, along its longer way; u in 0..1 with half a dot over.
bool on_line(float2 p, float2 a, float2 b, out float u) {
    float2 v = b - a, h = p - a;
    float len = far(v);
    u = 0;
    if (len < 0.5) return far(h) <= 0.5;
    bool wide = abs(v.x) >= abs(v.y);
    float along = wide ? h.x / v.x : h.y / v.y;
    float off = wide ? h.y - along * v.y : h.x - along * v.x;
    u = along;
    return abs(off) <= 0.5 && along * len >= -0.5 && along * len < len + 0.5;
}

int3 split(uint v) { return int3(v & 31, v >> 5 & 31, v >> 10 & 31); }
uint join(int3 c) { return (uint)c.x | (uint)c.y << 5 | (uint)c.z << 10; }

#ifdef TEXTURE
// Colours here are 0-31 a channel, with parts; the filters see them as brightness and two differences, which count less
// as they do for the eye. A colour of the framebuffer has the parts above its 16 bits and the depth: 3, 3 and 2 bits.
float3 to_eye(float3 c) { float y = dot(c, float3(0.30, 0.59, 0.11)); return float3(y, (c.r - y) * 0.6, (c.b - y) * 0.5); }
float3 from_eye(float3 e) { float r = e.x + e.y / 0.6, b = e.x + e.z / 0.5; return float3(r, (e.x - 0.30 * r - 0.11 * b) / 0.59, b); }
float3 split_fine(uint v) { return (float3)split(v) + float3(v >> 24 & 7, v >> 27 & 7, (v >> 30) * 2) / 8; }
uint join_fine(float3 c) {
    uint3 n = (uint3)floor(clamp(c, 0, 31) * float3(8, 8, 4) + 0.5 + 1.0 / 256);
    return n.x >> 3 | (n.y >> 3) << 5 | (n.z >> 2) << 10 | (n.x & 7) << 24 | (n.y & 7) << 27 | (n.z & 3) << 30;
}

// The colour of a character between its dots, `at` in dots from its corner; false: nothing is drawn there. A transparent
// dot has no colour but takes its part of the place: the shape's edge is where half of what is around is transparent.
bool texture_at(Shape s, float2 at, float foot, out float3 col) {
    int2 size = int2(s.size & 0xFFFF, s.size >> 16);
    float2 c = at - 0.5;
    int2 base = (int2)floor(c);
    float2 f = c - base;
    bool redraw = s.mode >> 28 & 1;
    float3 px[16];
    float on[16];
    int from = redraw ? 0 : 1, to = redraw ? 4 : 3;
    int x, y, i;
    // a row at a time: its four dots lie in 12 bytes
    int4 tx = clamp(base.x + int4(-1, 0, 1, 2), 0, size.x - 1), sx = (s.mode >> 20 & 1) ? size.x - 1 - tx : tx;
    int left_x = min(sx.x, sx.w);
    [unroll] for (y = 0; y < 4; ++y) {
        uint4 row = 0;
        int ty = clamp(base.y + y - 1, 0, size.y - 1);
        [branch] if (y >= from && y < to) {
            uint a = s.tex + (((s.mode >> 21 & 1) ? size.y - 1 - ty : ty) * size.x + left_x) * 2;
            uint4 n = (uint4)(sx - left_x) + (a >> 1 & 1);
            uint3 w = vram.Load3(a & 0x7FFFC);
            row = (n < 2 ? w.x : n < 4 ? w.y : w.z) >> ((n & 1) * 16);
            row = (row & 0xFF) << 8 | (row >> 8 & 0xFF);
        }
        [unroll] for (x = 0; x < 4; ++x) {
            uint v = row[x];
            px[y * 4 + x] = to_eye((float3)split(v));
            on[y * 4 + x] = (v != 0 || (s.mode >> 6 & 1)) && (v != 0x7FFF || (s.mode >> 7 & 1));
        }
    }
    [branch] if (s.mode >> 22 & 1) {            // end codes: what comes after the second of a row is not drawn
        [loop] for (i = 0; i < 16; ++i) {
            uint v;
            if (on[i] && !texel(s, tx[i & 3], clamp(base.y + (i >> 2) - 1, 0, size.y - 1), v)) on[i] = 0;
        }
    }
    [unroll] for (i = 0; i < 16; ++i) if (!on[i]) px[i] = 0;
    float3 sum = 0;
    float much = 0;
    if (!redraw) {
        [unroll] for (i = 0; i < 4; ++i) {
            int k = 5 + (i & 1) + (i >> 1) * 4;
            float w = ((i & 1) ? f.x : 1 - f.x) * ((i >> 1) ? f.y : 1 - f.y) * on[k];
            sum += px[k] * w; much += w;
        }
        col = from_eye(sum / max(much, 1e-4));
        return much >= 0.5 - 1.0 / 256;
    }
    // Which way the picture runs here: the slopes at the four dots around, squared so that both sides of a thin line agree.
    float3 g = 0;
    [unroll] for (i = 0; i < 4; ++i) {
        int k = 5 + (i & 1) + (i >> 1) * 4;
        #define P(n) float4(px[n], on[n] * 12)
        float4 gx = P(k - 3) - P(k - 5) + 2 * (P(k + 1) - P(k - 1)) + P(k + 5) - P(k + 3);
        float4 gy = P(k + 3) - P(k - 5) + 2 * (P(k + 4) - P(k - 4)) + P(k + 5) - P(k - 3);
        g += float3(dot(gx, gx), dot(gx, gy), dot(gy, gy)) * ((i & 1) ? f.x : 1 - f.x) * ((i >> 1) ? f.y : 1 - f.y);
    }
    float2 turn = float2(g.x - g.z, 2 * g.y);                               // twice the angle of the steepest way
    float len = length(turn), sure = len / (g.x + g.z + 20);
    turn = len > 1e-4 ? turn / len : float2(1, 0);
    // Each dot's share: a narrow bell across the edge, a long one along it. It ends before the 16 dots do.
    float narrow = lerp(1.5, 2.2, sure), wide = lerp(1.5, 0.35, sure);
    float share[16];
    float all = 0;
    [unroll] for (i = 0; i < 16; ++i) {
        float2 d = float2((i & 3) - 1, (i >> 2) - 1) - f, e = saturate(1 - d * d / 4);
        float across = 0.5 * (dot(d, d) + (d.x * d.x - d.y * d.y) * turn.x + 2 * d.x * d.y * turn.y);
        float w = exp(-across * narrow - (dot(d, d) - across) * wide) * e.x * e.x * e.y * e.y;
        all += w;
        share[i] = w * on[i];
        much += share[i]; sum += px[i] * share[i];
    }
    col = 0;
    if (much < (0.5 - 1.0 / 256) * all) return false;
    float3 mean = sum / much;
    // An edge comes out of this as a ramp. It is made steep by asking again only those dots that look like the answer;
    // where all look much the same nothing changes.
    float spread = 0;
    [unroll] for (i = 0; i < 16; ++i) { float3 d = px[i] - mean; spread += dot(d, d) * share[i]; }
    float same = 1 / (1 + spread / much * (0.18 + 2 * saturate(foot)));
    [unroll] for (int n = 0; n < 2; ++n) {
        float3 s2 = 0;
        float m2 = 0;
        [unroll] for (i = 0; i < 16; ++i) { float3 d = px[i] - mean; float w = share[i] * exp(-0.5 * dot(d, d) * same); s2 += px[i] * w; m2 += w; }
        mean = s2 / max(m2, 1e-6);
    }
    col = from_eye(mean);
    return true;
}
#endif

// Draws the shape's dot over `under`, at u, v in its own space; lu, lv: its lengths in dots there.
bool paint(Shape s, uint kind, float u, float v, float lu, float lv, inout uint under) {
    uint col = s.colour;
#ifdef TEXTURE
    bool smooth = false;
    float3 fine_col = 0;
#endif
    if (kind <= 1) {
        uint2 size = uint2(s.size & 0xFFFF, s.size >> 16);
        float2 at = float2((u * lu + 0.5) / (lu + 1), (v * lv + 0.5) / (lv + 1)) * size;
        uint2 t = (uint2)clamp((int2)floor(at + 1.0 / 2048), 0, (int2)size - 1);
#ifdef TEXTURE
        bool drawn = texel(s, t.x, t.y, col);
        smooth = (s.mode >> 27 & 3) && (!drawn || (col & 0x8000));          // else no colour but a number for VDP2: as it is
        if (smooth) { if (!texture_at(s, at, max(size.x / (lu + 1), size.y / (lv + 1)) / scale, fine_col)) return false; }
        else if (!drawn) return false;
#else
        if (!texel(s, t.x, t.y, col)) return false;
#endif
    }
#ifdef TEXTURE
    else if (s.mode >> 27 & 3) { smooth = true; fine_col = (float3)split(col); }        // a plain face of a model, for its shades
    if (smooth && !(s.mode >> 15 & 1)) {
        if (s.mode & 4) {
            float3 top = lerp((float3)split(s.shade.x & 0xFFFF), (float3)split(s.shade.x >> 16), saturate(u));
            float3 low = lerp((float3)split(s.shade.y >> 16), (float3)split(s.shade.y & 0xFFFF), saturate(u));
            fine_col = clamp(fine_col + lerp(top, low, saturate(v)) - 16, 0, 31);
        }
        uint mix = s.mode & 3;
        if (mix == 1) { if (under >> 15 & 1) under = 0x8000 | join_fine(split_fine(under) / 2); return true; }
        if (mix == 2) fine_col /= 2;
        if (mix == 3 && (under >> 15 & 1)) fine_col = (fine_col + split_fine(under)) / 2;
        under = 0x8000 | join_fine(fine_col);
        return true;
    }
#endif
    if (s.mode >> 15 & 1) { under = (under & 0xFF00FFFF) | 0x8000; return true; }
    uint calc = s.mode & 7;
    int3 rgb = split(col);
    if (calc & 4) {
        float3 top = lerp((float3)split(s.shade.x & 0xFFFF), (float3)split(s.shade.x >> 16), saturate(u));
        float3 low = lerp((float3)split(s.shade.y >> 16), (float3)split(s.shade.y & 0xFFFF), saturate(u));
        rgb = clamp(rgb + (int3)floor(lerp(top, low, saturate(v)) + 1.0 / 256) - 16, 0, 31);
    }
    uint how = calc & 3, msb = col & 0x8000;
#ifdef TEXTURE
    if ((how & 1) && (under >> 15 & 1) && under >> 24) {                    // over a smooth dot: with its parts
        under = how == 1 ? 0x8000 | join_fine(split_fine(under) / 2) : msb | join_fine(((float3)rgb + split_fine(under)) / 2);
        return true;
    }
#endif
    if (how == 1) { if (under >> 15 & 1) under = 0x8000 | join(split(under) >> 1); return true; }
    if (how == 2) rgb >>= 1;
    if (how == 3 && (under >> 15 & 1)) rgb = (rgb + split(under)) >> 1;
    under = msb | join(rgb);
    return true;
}

// A letter's or its shadow's dot with a soft edge. What the edge lets through is mixed in with the picture's colours later.
void ink(uint col, float much, inout uint now, inout uint part) {
    uint n = (uint)(much * 255 + 0.5), had = part & 255;
    if (n == 0) return;
    if (n < 255) {
        uint below = now & 0xFFFF;
        if (had != 0 && had < 128) below = part >> 16;
        part = n | below << 16;
    } else part = 0;
    now = col;
}
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    float2 p = ((float2)id.xy + 0.5) / scale - float2(left, 0);     // in dots; dot n is n to n + 1
    int2 dot_at = (int2)floor(p);
    uint tile = (id.y / scale / TILE) * tiles_across + id.x / scale / TILE;
    uint first = tiles[tile * 2], last = tiles[tile * 2 + 1];
    if (first == last) return;
    uint now = fb[id.xy], before = now, part = fine[id.xy], part_before = part;
    p -= 0.5;                                   // corners are at the middle of their dots
    [loop] for (uint i = first; i < last; ++i) {
        Shape s = shapes[tiles[i]];
        uint kind = s.mode >> 16 & 15;          // 0 upright character, 1 character on a quadrangle, 2 plain quadrangle, 3 line, 4 fill
        if (kind == 4) {
            if (dot_at.x >= (s.a.x <= 0 ? -side : s.a.x) && dot_at.x <= (s.c.x >= 319 ? s.c.x + side : s.c.x) && dot_at.y >= s.a.y && dot_at.y <= s.c.y) { now = s.colour; part = 0; }
            continue;
        }
        if (dot_at.x > s.sys.x + side || dot_at.x < -side || dot_at.y > s.sys.y || dot_at.y < 0) continue;
        if (s.mode >> 10 & 1) {
            bool in_it = dot_at.x >= (s.clip.x <= 0 ? -side : s.clip.x) && dot_at.x <= (s.clip.z >= s.sys.x ? s.sys.x + side : s.clip.z) && dot_at.y >= s.clip.y && dot_at.y <= s.clip.w;
            if (in_it == (bool)(s.mode >> 9 & 1)) continue;
        }
        if ((s.mode >> 8 & 1) && ((dot_at.x ^ dot_at.y) & 1)) continue;     // mesh
        float2 a = s.a, h = p - a;
        if (kind == 0) {
            float2 v = float2(s.c - s.a), len = abs(v), q = h * float2(v.x < 0 ? -1 : 1, v.y < 0 ? -1 : 1);
            if (any(q < -0.5) || any(q >= len + 0.5)) continue;
            if (s.mode >> 26 & 1) {
                int2 t = (int2)floor((q + 0.5) * scale + 1.0 / 256), cell = (int2)s.sink.xy, low = t - scale;
                if (s.sink.z > 0 && all(low >= 0)) ink(V16(s.colour * 8 + 6), letters.Load(int3(cell + low, 0)), now, part);
                ink(V16(s.colour * 8 + 2), letters.Load(int3(cell + t, 0)), now, part);
                continue;
            }
            if (paint(s, 0, len.x > 0 ? q.x / len.x : 0, len.y > 0 ? q.y / len.y : 0, len.x, len.y, now)) part = 0;
            continue;
        }
        float u;
        if (kind == 3) {
            if (on_line(p, a, s.b, u)) { if (paint(s, 3, u, 0, far(s.b - s.a), 0, now)) part = 0; }
            continue;
        }
        // The dot at u along the line that joins the two sides, v down them: a + e u + f v + g u v = p
        float2 e = float2(s.b - s.a), f = float2(s.d - s.a), g = float2(s.a - s.b + s.c - s.d);
        float lv = max(far(f), far(s.c - s.b));
        if (abs(cross2(e, f)) + abs(cross2(s.c - s.b, s.c - s.d)) + abs(cross2(e, s.c - s.b)) < 0.5) {    // no area: a line
            float2 to = far(s.c - s.a) >= max(far(e), far(f)) ? s.c : far(e) >= far(f) ? s.b : s.d;
            if (on_line(p, a, to, u)) { if (paint(s, kind, u, u, far(e), lv, now)) part = 0; }
            continue;
        }
        // cross(h - f v, e + g v) = 0, a quadratic in v
        float A = -cross2(f, g), B = cross2(h, g) - cross2(f, e), C = cross2(h, e);
        float disc = B * B - 4 * A * C;
        if (disc < 0) continue;
        float q = -0.5 * (B + (B < 0 ? -1.0 : 1.0) * sqrt(disc));
        float2 roots = float2(abs(A) > 1e-6 ? q / A : -1e9, abs(q) > 1e-9 ? C / q : -1e9);
        if (roots.x < roots.y) roots = roots.yx;                            // the later line of a folded shape is on top
        bool done = false;
        [loop] for (uint k = 0; k < 2 && !done; ++k) {
            float v = k ? roots.y : roots.x;
            if (v * lv < -0.5 || (v - 1) * lv >= 0.5) continue;
            float2 across = e + g * v, r = h - f * v;
            float lu = far(across);
            if (lu < 1e-3) continue;
            u = abs(across.x) >= abs(across.y) ? r.x / across.x : r.y / across.y;
            bool goes_on = (dot_at.x < 0 && (s.mode >> 24 & 1)) || (dot_at.x > s.sys.x && (s.mode >> 25 & 1));    // its edge's colours, beside the original picture
            if (goes_on) u = saturate(u);
            else if (u * lu < -0.5 || (u - 1) * lu >= 0.5) continue;
            done = paint(s, kind, u, v, lu, lv, now);
            if (done) part = 0;
            if (done && (s.mode >> 23 & 1)) {   // above the dot's 16 bits: how deep it is under water
                float deep = lerp(lerp(s.sink.x, s.sink.y, saturate(u)), lerp(s.sink.w, s.sink.z, saturate(u)), saturate(v));
                if (deep > 0) now = (now & 0xFF00FFFF) | (1 + (uint)(min(deep, 1) * 254)) << 16;
            }
        }
    }
    if (now != before) fb[id.xy] = now;
    if (part != part_before) fine[id.xy] = part;
}
