// SF3-PC-Origin - pictures in between. All of the game's logic hangs on its 30 pictures a second, so they stay; when a
// new one, B, comes on show, the field it comes in shows what lies halfway from the one before, A, to it, and the next
// field B itself. Every shape of B is looked for in A: by what it looks like, by the order the game made the shapes in
// (its models one after the other, which the list of copies to VDP1 tells, room.cpp), by where it should have been going
// by what was made next to it and by its own way so away. Its corners go halfway, and VDP2's floor, sky and scrolls with them.
// What is not found moves with what it touches or stands where B has it; where all changes at once there is no picture in between.
#include "between.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

void widen(Vdp1Shape& s, int side);             // renderer.cpp

static const uint32_t kLook = 0x0030FFFF;       // of a shape's mode: what the game said, without its kind and our own marks
static inline int kind_of(const Vdp1Shape& s) { return s.mode >> 16 & 15; }
static inline uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static inline void put32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static inline int32_t sx(uint32_t v, int bits) { return (int32_t)(v << (32 - bits)) >> (32 - bits); }
static inline float dist(float x, float y) { return std::sqrt(x * x + y * y); }
static uint64_t hash(const uint8_t* p, size_t n, uint64_t h) {
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; std::memcpy(&v, p, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    for (; n; --n) h = (h ^ *p++) * 0x100000001B3ull;
    return h;
}

void Between::forget() { now.reset(); last.reset(); fb_[0] = fb_[1] = {}; shown_ = -1; age_ = even_ = 0; }

static inline uint32_t place(int x, int y) { return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u) >> 3; }
static inline bool face(const Known& k) { const int kind = kind_of(k.s); return !k.whole && (kind == 1 || kind == 2) && !(k.s.mode >> 26 & 1); }     // may be one of a model's

// A picture's shapes in the order they were made, and what they look like
std::shared_ptr<Made> Between::make(const Drawn& d, const VideoState& s, const Made* before) {
    auto m = std::make_shared<Made>();
    screens(s, m->v2);
    if (!s.own_sprites || d.list.empty()) return m;
    const Vdp1Pass& p = d.list.back();
    if (!p.vram || p.order.size() != p.shapes.size() || std::any_of(d.list.begin(), d.list.end() - 1, [](auto& q) { return (bool)q.vram; })) return m;
    m->good = true; m->over = !d.whole;
    m->vram = p.vram; m->top = p.top; m->bottom = p.bottom;
    m->under.assign(d.list.begin(), d.list.end() - 1);
    static thread_local std::vector<std::pair<uint32_t, uint64_t>> seen;        // a texture is often used by many shapes
    seen.assign(1024, {~0u, 0});
    m->shapes.resize(p.shapes.size());
    for (size_t i = 0; i < p.shapes.size(); ++i) {
        Known& k = m->shapes[i];
        k.s = p.shapes[i]; k.order = p.order[i]; k.moved = false; k.vx = k.vy = 0;
        const Vdp1Shape& q = k.s;
        const int kind = kind_of(q);
        k.x[0] = q.a[0]; k.y[0] = q.a[1]; k.x[2] = q.c[0]; k.y[2] = q.c[1];
        if (kind == 3) { k.x[1] = k.x[2] = q.b[0]; k.y[1] = k.y[2] = q.b[1]; k.x[3] = q.a[0]; k.y[3] = q.a[1]; }
        else if (kind) { k.x[1] = q.b[0]; k.y[1] = q.b[1]; k.x[3] = q.d[0]; k.y[3] = q.d[1]; }
        else { k.x[1] = q.c[0]; k.y[1] = q.a[1]; k.x[3] = q.a[0]; k.y[3] = q.c[1]; }
        const int x0 = *std::min_element(k.x, k.x + 4), x1 = *std::max_element(k.x, k.x + 4), y0 = *std::min_element(k.y, k.y + 4), y1 = *std::max_element(k.y, k.y + 4);
        k.cx = (k.x[0] + k.x[1] + k.x[2] + k.x[3]) / 4.f; k.cy = (k.y[0] + k.y[1] + k.y[2] + k.y[3]) / 4.f;
        k.size = (float)std::max(x1 - x0, y1 - y0);
        k.upright = kind == 0 || (kind == 1 && k.x[0] == k.x[3] && k.x[1] == k.x[2] && k.y[0] == k.y[1] && k.y[2] == k.y[3]);
        k.whole = x0 <= 0 && y0 <= 0 && x1 >= q.sys[0] && y1 >= std::min(q.sys[1], 223);
        k.key = (uint64_t)(q.mode & kLook) << 8 ^ (uint64_t)kind << 40;
        if (kind < 2) {
            const uint32_t w = q.size & 0xFFFF, h = q.size >> 16, f = q.mode >> 3 & 7, n = std::min(f < 2 ? w * h / 2 : f < 5 ? w * h : w * h * 2, 0x80000 - std::min(q.tex, 0x80000u));
            auto& at = seen[(q.tex / 8 * 31 + q.size) & 1023];
            const uint32_t id = (q.tex / 8 << 15 ^ w / 8 << 8 ^ h) ^ f << 29;
            if (at.first != id) {
                // A texture written anew at its old place (a person's next step, water, a shimmer) keeps the name it had; one
                // that is somewhere else now is known by its content.
                const uint64_t raw = hash(p.vram->data() + q.tex, n, q.size);
                uint64_t name = raw;
                if (before) {
                    const auto here = std::lower_bound(before->textures.begin(), before->textures.end(), id, [](auto& t, uint32_t v) { return t.id < v; });
                    if (here != before->textures.end() && here->id == id && here->raw == raw) name = here->name;
                    else if (auto o = std::find_if(before->textures.begin(), before->textures.end(), [&](auto& t) { return t.raw == raw; }); o != before->textures.end()) name = o->name;
                    else if (here != before->textures.end() && here->id == id) name = here->name;
                }
                at = {id, name};
                m->textures.push_back({id, raw, name});
            }
            k.key ^= at.second ^ (f < 5 ? (uint64_t)q.colour << 44 : 0);
        }
    }
    std::sort(m->textures.begin(), m->textures.end(), [](auto& a, auto& b) { return a.id < b.id; });
    std::stable_sort(m->shapes.begin(), m->shapes.end(), [](const Known& a, const Known& b) { return a.order < b.order; });
    for (int i = 0; i < (int)m->shapes.size(); ++i) m->keys.push_back({m->shapes[i].key, i});
    std::sort(m->keys.begin(), m->keys.end(), [&](auto& p, auto& q) { return p.first != q.first ? p.first < q.first : m->shapes[p.second].cx != m->shapes[q.second].cx ? m->shapes[p.second].cx < m->shapes[q.second].cx : p.second < q.second; });
    m->head.assign(4096, -1); m->next.assign(m->shapes.size() * 4, -1);
    for (int i = 0; i < (int)m->shapes.size(); ++i) if (face(m->shapes[i])) for (int k = 0; k < 4; ++k) { int& h = m->head[place(m->shapes[i].x[k], m->shapes[i].y[k]) & 4095]; m->next[i * 4 + k] = h; h = i * 4 + k; }
    // the order they are drawn in is needed again at the end
    m->draw.resize(p.shapes.size());
    static thread_local std::vector<uint32_t> by;
    by.resize(p.shapes.size());
    for (uint32_t i = 0; i < by.size(); ++i) by[i] = i;
    std::stable_sort(by.begin(), by.end(), [&](uint32_t a, uint32_t b) { return p.order[a] < p.order[b]; });
    for (uint32_t i = 0; i < by.size(); ++i) m->draw[by[i]] = i;
    return m;
}

// ---- VDP2 ---------------------------------------------------------------------------------------------------
static inline uint32_t reg(const std::vector<uint32_t>& r, int o, int line = 0) { const uint32_t v = r[(size_t)line * kLineWords + (o >> 2)]; return o & 2 ? v & 0xFFFF : v >> 16; }
static uint32_t turn_at(const std::vector<uint32_t>& r) { return ((reg(r, 0xBC) & 7) << 16 | (reg(r, 0xBE) & 0xFFFE)) * 2 & 0x7FF7F; }
static uint32_t lines_at(const std::vector<uint32_t>& r, int n) { return ((reg(r, 0xA0 + n * 4) & 7) << 16 | (reg(r, 0xA2 + n * 4) & 0xFFFE)) * 2; }
static bool turns(const std::vector<uint32_t>& r, int w) { const uint32_t on = reg(r, 0x20), mode = reg(r, 0xB0) & 3; return ((on >> 4 & 1) && (mode >= 2 || mode == (uint32_t)w)) || (w && on >> 5 & 1); }
static uint32_t coefficient(const std::vector<uint32_t>& r, const std::vector<uint8_t>& vram, int w, const uint32_t* t, int y, uint32_t* at = nullptr) {      // as in vdp2.hlsl
    const uint32_t ctl = reg(r, 0xB4) >> (w * 8);
    const double ka = (t[21] >> 6) / 1024.0 + sx(t[22], 26) / 65536.0 * y + sx(t[23], 26) / 65536.0 * 160;
    const uint32_t i = (reg(r, 0xB6) >> (w * 8) & 7) << 16 | ((uint32_t)(int64_t)std::floor(ka) & 0xFFFF);
    if (ctl & 2) { const uint8_t* p = &vram[i * 2 & 0x7FFFE]; if (at) *at = i * 2 & 0x7FFFE; return p[0] << 8 | p[1]; }
    if (at) *at = i * 4 & 0x7FFFC;
    return be32(&vram[i * 4 & 0x7FFFC]);
}
static bool across(const uint32_t* t) { return std::abs(sx(t[23], 26)) * 400 >= 65536; }        // its coefficient is not the same all along a line
static float value(const std::vector<uint32_t>& r, int w, uint32_t raw) { return reg(r, 0xB4) >> (w * 8) & 2 ? raw >> 15 ? 0 : sx(raw, 15) / 1024.f : raw >> 31 ? 0 : sx(raw, 24) / 65536.f; }

void Between::screens(const VideoState& s, Screens& v) {
    v.regs = s.regs;
    for (int y = 0; y < 256; ++y) v.boxed[y] = boxes_ground(s, y, v.box[y][0], v.box[y][1]);
    std::memset(v.turn, 0, sizeof v.turn); std::memset(v.coeff, 0, sizeof v.coeff);
    for (int w = 0; w < 2; ++w) {
        if (!turns(s.regs, w)) continue;
        for (int i = 0; i < 24; ++i) v.turn[w][i] = be32(&s.vram[(turn_at(s.regs) + w * 0x80 + i * 4) & 0x7FFFC]);
        if (reg(s.regs, 0xB4) >> (w * 8) & 1 && !(reg(s.regs, 0x0E) >> 15)) for (int y = 0; y < 256; ++y) v.coeff[w][y] = coefficient(s.regs, s.vram, w, v.turn[w], y);
    }
    for (int n = 0; n < 2; ++n) {
        const uint32_t sc = reg(s.regs, 0x9A) >> (n * 8);
        if (!(reg(s.regs, 0x20) >> n & 1) || !(sc & 0x0E)) continue;
        const int k = (sc >> 1 & 1) + (sc >> 2 & 1) + (sc >> 3 & 1), rows = 256 >> (sc >> 4 & 3);
        for (int l = 0; l < rows; ++l) for (int i = 0; i < k; ++i) v.lines[n][l][i] = be32(&s.vram[(lines_at(s.regs, n) + (l * k + i) * 4) & 0x7FFFC]);
    }
}

// Where on the rotation screen a dot of the picture lies, and how much of it a dot is there
static bool spot(const std::vector<uint32_t>& r, const uint32_t* coeff, int w, const uint32_t* t, int x, int y, double at[2], double& step) {
    auto f = [&](int i, int bits) { return sx(t[i], bits) / 65536.0; };
    auto half = [&](int i, int lo) { return (double)sx(lo ? t[i] & 0xFFFF : t[i] >> 16, 14); };
    const double p[3] = {half(13, 0), half(13, 1), half(14, 0)}, c[3] = {half(15, 0), half(15, 1), half(16, 0)};
    const double s[3] = {f(0, 29) + f(3, 19) * y - p[0], f(1, 29) + f(4, 19) * y - p[1], f(2, 29) - p[2]};
    double k[2] = {f(19, 24), f(20, 24)};
    const uint32_t ctl = reg(r, 0xB4) >> (w * 8);
    if (ctl & 1 && !(reg(r, 0x0E) >> 15)) {
        const double q = value(r, w, coeff[y]);
        if (!(ctl >> 3 & 1)) k[0] = q;
        if (!(ctl >> 2 & 1)) k[1] = q;
        if (q == 0) return false;
    }
    double d[2];
    for (int i = 0; i < 2; ++i) {
        const double m[3] = {f(7 + i * 3, 20), f(8 + i * 3, 20), f(9 + i * 3, 20)};
        d[i] = m[0] * f(5, 19) + m[1] * f(6, 19);
        at[i] = k[i] * (m[0] * s[0] + m[1] * s[1] + m[2] * s[2] + d[i] * x) + m[0] * (p[0] - c[0]) + m[1] * (p[1] - c[1]) + m[2] * (p[2] - c[2]) + c[i] + f(17 + i, 30);
    }
    step = std::max(std::fabs(k[0]), std::fabs(k[1])) * std::max(std::hypot(d[0], d[1]), 1e-6);
    return true;
}

static uint32_t mid_scroll(uint32_t a, uint32_t b, bool& moved) {          // 11.8 bits in the upper ones, the short way round
    const int32_t d = (int32_t)(((b & 0x07FFFF00) - (a & 0x07FFFF00)) << 5) >> 5;
    if (!d || std::abs(d) > 128 << 16) return b;                            // a jump is one
    moved = true;
    return ((b - d / 2) & 0x07FFFF00) | (b & 0xF80000FF);
}

static const char* screens_alike(const Screens& a, const Screens& b) {       // null: set up the same way, only moved
    static const struct { int from, to; } same[] = {{0x00, 0x00}, {0x0E, 0x0E}, {0x20, 0x20}, {0x28, 0x2A}, {0x30, 0x3E}, {0x40, 0x6E}, {0x9A, 0x9A}, {0xB0, 0xB0}, {0xB4, 0xB6}, {0xE0, 0xE0}, {0xEC, 0xEC}, {0xF0, 0xFC}};
    for (auto& r : same) for (int o = r.from; o <= r.to; o += 2) if (reg(a.regs, o) != reg(b.regs, o)) return "screens changed";
    return reg(b.regs, 0) >> 15 ? nullptr : "dark";
}

// VDP2 halfway, into `out`, which has B's; null, or why there cannot be one
static const char* screens_halfway(const Screens& a, const Screens& b, VideoState& out, bool& moved) {
    if (const char* no = screens_alike(a, b)) return no;
    for (int w = 0; w < 2; ++w) {
        if (!turns(b.regs, w) || (!std::memcmp(a.turn[w], b.turn[w], sizeof a.turn[w]) && !std::memcmp(a.coeff[w], b.coeff[w], sizeof a.coeff[w]))) continue;
        // The coefficients are mostly a table that stays as it is (1 / n), read from another place: then the place goes halfway.
        // Where the game writes them anew for each picture every line's own does, as what it is one part of: the distance.
        const bool table = reg(b.regs, 0xB4) >> (w * 8) & 1 && !(reg(b.regs, 0x0E) >> 15);
        bool anew = false;
        for (int y = 0; table && y < 224 && !anew; ++y) anew = coefficient(b.regs, out.vram, w, a.turn[w], y) != a.coeff[w][y];
        if (anew && (across(a.turn[w]) || across(b.turn[w]))) return "coefficients changed";
        for (int x : {10, 160, 310}) for (int y : {60, 130, 215}) {
            double p[2], q[2], sp, sq;
            if (spot(b.regs, a.coeff[w], w, a.turn[w], x, y, p, sp) && spot(b.regs, b.coeff[w], w, b.turn[w], x, y, q, sq) && std::hypot(p[0] - q[0], p[1] - q[1]) > 110 * std::max(sp, sq)) return "ground jumped";
        }
        static const uint8_t bits[24] = {29, 29, 29, 19, 19, 19, 19, 20, 20, 20, 20, 20, 20, 0, 0, 0, 0, 30, 30, 24, 24, 32, 26, 26};
        uint8_t* to = &out.vram[(turn_at(b.regs) + w * 0x80) & 0x7FF7F];
        for (int i = 0; i < 24; ++i) {
            const uint32_t p = a.turn[w][i], q = b.turn[w][i];
            if (p == q || !bits[i] || (anew && i > 20)) continue;
            put32(to + i * 4, bits[i] == 32 ? (uint32_t)(((uint64_t)p + q) / 2) : (uint32_t)(((int64_t)sx(p, bits[i]) + sx(q, bits[i])) >> 1));
        }
        if (anew) for (int y = 0; y < 240; ++y) {
            const float p = value(b.regs, w, a.coeff[w][y]), q = value(b.regs, w, b.coeff[w][y]);
            if (p == q || p * q <= 0) continue;                             // the horizon passes here: as it is
            uint32_t at; coefficient(b.regs, out.vram, w, b.turn[w], y, &at);
            const float k = (reg(b.regs, 0xB4) >> (w * 8) >> 2 & 3) == 3 ? (p + q) / 2 : 2 * p * q / (p + q);
            if (reg(b.regs, 0xB4) >> (w * 8) & 2) { const uint32_t v = (uint32_t)std::lround(k * 1024) & 0x7FFF; out.vram[at] = (uint8_t)(v >> 8); out.vram[at + 1] = (uint8_t)v; }
            else put32(&out.vram[at], (b.coeff[w][y] & 0xFF000000) | ((uint32_t)std::lround(k * 65536) & 0xFFFFFF));
        }
        moved = true;
    }
    for (int l = 0; l < 256; ++l) if (a.boxed[l] && b.boxed[l]) {           // a box slides or opens: its ground goes with its frame
        const int x0 = a.box[l][0], x1 = a.box[l][1], y0 = b.box[l][0], y1 = b.box[l][1];
        if ((x0 == y0 && x1 == y1) || std::abs(x0 - y0) > 128 || std::abs(x1 - y1) > 128) continue;
        out.regs[(size_t)l * kLineWords + 2] = 1u << 31 | (uint32_t)(((x0 + y0) >> 1) + 1024) << 16 | (uint32_t)(((x1 + y1) >> 1) + 1024);
        moved = true;
    }
    const uint32_t on = reg(b.regs, 0x20);
    for (int l = 0; l < 256; ++l) {
        const uint32_t *p = &a.regs[(size_t)l * kLineWords], *q = &b.regs[(size_t)l * kLineWords];
        uint32_t* to = &out.regs[(size_t)l * kLineWords];
        if (!std::memcmp(p + 0x70 / 4, q + 0x70 / 4, 0x28)) continue;
        for (int n = 0; n < 2; ++n) if (on >> n & 1) for (int i = 0; i < 4; ++i) { const int o = (0x70 + n * 16) / 4 + i; to[o] = mid_scroll(p[o], q[o], moved); }
        for (int n = 2; n < 4; ++n) if (on >> n & 1) {              // whole dots only
            const int o = 0x90 / 4 + n - 2;
            const int dx = sx(q[o] >> 16, 11) - sx(p[o] >> 16, 11), dy = sx(q[o], 11) - sx(p[o], 11), ex = sx(dx, 11), ey = sx(dy, 11);
            if (std::abs(ex) > 128 || std::abs(ey) > 128 || !(ex | ey)) continue;
            to[o] = (((q[o] >> 16) - ex / 2) & 0x7FF) << 16 | (((q[o] & 0xFFFF) - ey / 2) & 0x7FF); moved = true;
        }
    }
    for (int n = 0; n < 2; ++n) {
        const uint32_t sc = reg(b.regs, 0x9A) >> (n * 8);
        if (!(on >> n & 1) || !(sc & 0x0E)) continue;
        const int k = (sc >> 1 & 1) + (sc >> 2 & 1) + (sc >> 3 & 1), rows = 256 >> (sc >> 4 & 3);
        for (int l = 0; l < rows; ++l) for (int i = 0; i < k; ++i) if (a.lines[n][l][i] != b.lines[n][l][i])
            put32(&out.vram[(lines_at(b.regs, n) + (l * k + i) * 4) & 0x7FFFC], mid_scroll(a.lines[n][l][i], b.lines[n][l][i], moved));
    }
    return nullptr;
}

// The game sets VDP2 a field before the picture that belongs to it comes on show (measured at the end of a turn of the
// camera: the same steps, a field apart). So what is right for a picture is what is there in its first field; in its second
// the ground is ahead of all that stands on it, which nobody sees at 30 pictures a second and everybody at 60. This puts it back.
static bool screens_back(const Screens& b, const VideoState& s, VideoState& out) {
    static thread_local Screens now;
    now.regs = s.regs;
    if (screens_alike(b, now)) return false;
    bool other = false;
    auto put = [&](uint32_t at, uint32_t v) { at &= 0x7FFFC; if (be32(&s.vram[at]) != v) { if (!other) { out.vram = s.vram; other = true; } put32(&out.vram[at], v); } };
    for (int w = 0; w < 2; ++w) if (turns(s.regs, w)) for (int i = 0; i < 24; ++i) put(turn_at(s.regs) + w * 0x80 + i * 4, b.turn[w][i]);
    for (int w = 0; w < 2; ++w) if (turns(s.regs, w) && (reg(s.regs, 0xB4) >> (w * 8) & 3) == 1 && !(reg(s.regs, 0x0E) >> 15) && !across(b.turn[w])) for (int y = 0; y < 240; ++y) {      // two words each
        uint32_t at; if (coefficient(s.regs, s.vram, w, b.turn[w], y, &at) != b.coeff[w][y]) put(at, b.coeff[w][y]);
    }
    for (int n = 0; n < 2; ++n) {
        const uint32_t sc = reg(s.regs, 0x9A) >> (n * 8);
        if (!(reg(s.regs, 0x20) >> n & 1) || !(sc & 0x0E)) continue;
        const int k = (sc >> 1 & 1) + (sc >> 2 & 1) + (sc >> 3 & 1), rows = 256 >> (sc >> 4 & 3);
        for (int l = 0; l < rows; ++l) for (int i = 0; i < k; ++i) put(lines_at(s.regs, n) + (l * k + i) * 4, b.lines[n][l][i]);
    }
    bool scrolled = false;
    for (int l = 0; l < 256 && !scrolled; ++l) scrolled = std::memcmp(&s.regs[(size_t)l * kLineWords + 28], &b.regs[(size_t)l * kLineWords + 28], 0x28) != 0;
    if (!other && !scrolled) return false;
    if (!other) out.vram = s.vram;
    out.cram = s.cram; out.regs = s.regs; out.vdp1.passes.clear(); out.vdp1.plain = true;
    if (scrolled) for (int l = 0; l < 256; ++l) std::memcpy(&out.regs[(size_t)l * kLineWords + 28], &b.regs[(size_t)l * kLineWords + 28], 0x28);
    out.width = s.width; out.height = s.height; out.shown = s.shown; out.top = s.top; out.bottom = s.bottom; out.own_sprites = true; out.field = s.field; out.even = s.even;
    return true;
}

// ---- VDP1 ---------------------------------------------------------------------------------------------------
static uint32_t mid_colour(uint32_t a, uint32_t b) {
    uint32_t o = b & 0x8000;
    for (int i = 0; i < 15; i += 5) o |= ((a >> i & 31) + (b >> i & 31)) / 2 << i;
    return o;
}
struct Corner { int x, y; float dx, dy; int n; bool agree; };              // where shapes meet, and how away that place has come

void Between::plain(const Made& a, const VideoState& s, VideoState& out) {
    out.vram = s.vram; out.cram = s.cram; out.regs = s.regs;
    out.width = s.width; out.height = s.height; out.shown = kOwnFb; out.top = s.top; out.bottom = s.bottom; out.own_sprites = true; out.field = s.field; out.even = s.even;
    out.vdp1.plain = true; out.vdp1.passes.clear();
    if (a.over) { out.vdp1.passes.emplace_back(); out.vdp1.passes.back().fb = kOwnFb; out.vdp1.passes.back().from = s.shown; }      // where nothing is drawn, B itself
    for (const Vdp1Pass& p : a.under) { out.vdp1.passes.push_back(p); out.vdp1.passes.back().fb = kOwnFb; }
    out.vdp1.passes.emplace_back();
    Vdp1Pass& p = out.vdp1.passes.back();
    p.fb = kOwnFb; p.vram = a.vram; p.top = a.top; p.bottom = a.bottom;
    for (uint32_t j : a.draw) p.shapes.push_back(a.shapes[j].s);
}

// How the whole view moved, as a curved surface over the picture: the camera's turn. Shapes that went their own way count little.
struct Field {
    double c[2][6]; bool good = false;
    static void terms(float x, float y, double* t) { const double u = (x - 160) / 160, v = (y - 112) / 112; t[0] = 1; t[1] = u; t[2] = v; t[3] = u * u; t[4] = u * v; t[5] = v * v; }
    void at(float x, float y, float& dx, float& dy) const { double t[6]; terms(x, y, t); double p = 0, q = 0; for (int i = 0; i < 6; ++i) { p += c[0][i] * t[i]; q += c[1][i] * t[i]; } dx = (float)p; dy = (float)q; }
    struct Point { float x, y, dx, dy, w; };
    void fit(std::vector<Point>& p) {
        good = false;
        if (p.size() < 12) return;
        std::vector<float> off(p.size()), some(p.size());
        for (int turn = 0; turn < 6; ++turn) {
            double a[6][8] = {};
            for (auto& o : p) {
                double t[6]; terms(o.x, o.y, t);
                for (int i = 0; i < 6; ++i) { const double w = o.w * t[i]; for (int j = 0; j < 6; ++j) a[i][j] += w * t[j]; a[i][6] += w * o.dx; a[i][7] += w * o.dy; }
            }
            for (int i = 0; i < 6; ++i) a[i][i] += i ? 0.05 : 1e-6;         // where there is little to go by the surface stays flat
            for (int i = 0; i < 6; ++i) {
                int b = i; for (int k = i + 1; k < 6; ++k) if (std::fabs(a[k][i]) > std::fabs(a[b][i])) b = k;
                std::swap(a[i], a[b]);
                if (std::fabs(a[i][i]) < 1e-9) return;
                for (int k = 0; k < 6; ++k) if (k != i) { const double q = a[k][i] / a[i][i]; for (int l = i; l < 8; ++l) a[k][l] -= q * a[i][l]; }
            }
            for (int i = 0; i < 6; ++i) { c[0][i] = a[i][6] / a[i][i]; c[1][i] = a[i][7] / a[i][i]; }
            for (size_t i = 0; i < p.size(); ++i) { float x, y; at(p[i].x, p[i].y, x, y); some[i] = off[i] = dist(p[i].dx - x, p[i].dy - y); }
            std::nth_element(some.begin(), some.begin() + some.size() / 2, some.end());
            const float mid = some[some.size() / 2], room = std::max(1.f, 1.5f * mid);
            for (size_t i = 0; i < p.size(); ++i) p[i].w = 1 / (1 + off[i] * off[i] / (room * room) * (1 + off[i] * off[i] / (room * room)));
            good = mid < 5;
        }
    }
};

bool Between::halfway(const Made& a, Made& b, const VideoState& s, int side, VideoState& out) {
    why = ""; matched = joined = 0; total = (int)b.shapes.size();
    if (!a.good || !b.good) { why = "not whole"; return false; }
    const auto& A = a.shapes;
    auto& B = b.shapes;
    const int n = (int)A.size(), m = (int)B.size();
    static thread_local std::vector<int> to, from;                          // which of A, of B
    static thread_local std::vector<uint8_t> sure;
    static thread_local std::vector<int> only;
    to.assign(m, -1); from.assign(n, -1); sure.assign(m, 0); only.assign(m, -1);
    const auto& keys = a.keys;
    static thread_local std::vector<std::pair<int, int>> alike;             // for each of B, those of A that look the same: from, to in keys
    alike.resize(m);
    for (int p = 0, q = 0, e = 0; p < m; ++p) {
        const uint64_t k = b.keys[p].first;
        if (!p || b.keys[p - 1].first != k) { for (q = e; q < n && keys[q].first < k; ++q) ; for (e = q; e < n && keys[e].first == k; ++e) ; }
        alike[b.keys[p].second] = {q, e};
    }
    auto way = [&](int i, int j, float& x, float& y) { x = B[j].cx - A[i].cx; y = B[j].cy - A[i].cy; };
    Field field;
    auto bent = [&](int i, int j) {                                         // how unlike the ways of its corners are, beside what the camera's turn explains
        const Known &p = A[i], &q = B[j];
        float x[4], y[4], mx = 0, my = 0, worst = 0;
        for (int k = 0; k < 4; ++k) {
            x[k] = (float)(q.x[k] - p.x[k]); y[k] = (float)(q.y[k] - p.y[k]);
            if (field.good && !q.upright) { float u, v; field.at((float)q.x[k], (float)q.y[k], u, v); x[k] -= u; y[k] -= v; }
            mx += x[k] / 4; my += y[k] / 4;
        }
        for (int k = 0; k < 4; ++k) worst = std::max({worst, std::fabs(x[k] - mx), std::fabs(y[k] - my)});
        return worst;
    };
    // First those there is only one of in both pictures: they tell where their neighbours should be looked for.
    {
        const auto& mine = b.keys;
        for (size_t q = 0; q < mine.size(); ++q) {
            if ((q && mine[q - 1].first == mine[q].first) || (q + 1 < mine.size() && mine[q + 1].first == mine[q].first)) continue;
            const int j = mine[q].second, i = keys[std::min(alike[j].first, n - 1)].second;
            if (alike[j].second - alike[j].first != 1) continue;
            float x, y; way(i, j, x, y);
            only[j] = i;
            if (dist(x, y) < 110 && bent(i, j) < 24 + 0.6f * std::max(A[i].size, B[j].size)) to[j] = i;
        }
    }
    float allx = 0, ally = 0;                                               // the way most of them went
    auto most = [&] {
        static thread_local std::vector<float> xs, ys;
        xs.clear(); ys.clear();
        for (int j = 0; j < m; ++j) if (to[j] >= 0 && !B[j].whole) { float x, y; way(to[j], j, x, y); xs.push_back(x); ys.push_back(y); }
        if (xs.size() < 3) return;
        std::nth_element(xs.begin(), xs.begin() + xs.size() / 2, xs.end()); std::nth_element(ys.begin(), ys.begin() + ys.size() / 2, ys.end());
        allx = xs[xs.size() / 2]; ally = ys[ys.size() / 2];
    };
    most();
    auto touch = [&](const Known& p, const Known& q) { for (int k = 0; k < 4; ++k) for (int l = 0; l < 4; ++l) if (p.x[k] == q.x[l] && p.y[k] == q.y[l]) return true; return false; };
    struct Guess { float x, y; int off; bool near_; };
    auto guess = [&](int j) {                                               // by what was made just before and after it
        float x = 0, y = 0, w = 0; int off = 0, best = 99;
        for (int d = -1; d <= 1; d += 2) for (int k = j + d, got = 0, away = 0; k >= 0 && k < m && away < 20 && got < 2; k += d, ++away) {
            if (to[k] < 0 || B[k].whole) continue;
            float vx, vy; way(to[k], k, vx, vy);
            const float gap = std::max(std::fabs(B[k].cx - B[j].cx), std::fabs(B[k].cy - B[j].cy)), g = (touch(B[k], B[j]) ? 6.f : 1.f) / (1 + away) / (1 + gap / 40);
            x += vx * g; y += vy * g; w += g; ++got;
            if (away < best) { best = away; off = k - to[k]; }
        }
        if (w <= 0) return Guess{allx, ally, 0, false};
        return Guess{x / w, y / w, off, best < 4};
    };
    static thread_local std::vector<Field::Point> points;
    auto look = [&](bool all) {
        points.clear();
        for (int j = 0; j < m; ++j) if (to[j] >= 0 && !B[j].whole && !B[j].upright && (all || only[j] == to[j])) { float x, y; way(to[j], j, x, y); points.push_back({B[j].cx, B[j].cy, x, y, 1}); }
        field.fit(points);
    };
    struct Slim { float cx, cy, size, vx, vy; int i; bool moved, whole; };      // what the many that look alike are judged by first, close together
    static thread_local std::vector<Slim> slim;
    slim.clear();
    for (auto& k : keys) { const Known& q = A[k.second]; slim.push_back({q.cx, q.cy, q.size, q.vx, q.vy, k.second, q.moved, q.whole}); }
    // From two that are the same one on: what shares a corner with it in B shares that corner in A too, with the same one of its own.
    // So a wall or a ground of a hundred equal squares is found square by square, however far it has come.
    static thread_local std::vector<int> grown;
    auto take = [&](int i, int j) {
        to[j] = i; from[i] = j; grown.clear(); grown.push_back(j);
        for (size_t at = 0; at < grown.size(); ++at) {
            const int j0 = grown[at], i0 = to[j0];
            if (!face(B[j0])) continue;
            for (int k = 0; k < 4; ++k) {
                const int bx = B[j0].x[k], by = B[j0].y[k], ax = A[i0].x[k], ay = A[i0].y[k];
                for (int c = b.head[place(bx, by) & 4095]; c >= 0; c = b.next[c]) {
                    const int j1 = c >> 2, l = c & 3;
                    if (to[j1] >= 0 || B[j1].x[l] != bx || B[j1].y[l] != by || (only[j1] >= 0 && from[only[j1]] < 0 && !(A[only[j1]].x[l] == ax && A[only[j1]].y[l] == ay))) continue;
                    int best = -1; float least = 1e9f;
                    for (int d = a.head[place(ax, ay) & 4095]; d >= 0; d = a.next[d]) {
                        const int i1 = d >> 2;
                        if ((d & 3) != l || from[i1] >= 0 || A[i1].x[l] != ax || A[i1].y[l] != ay || A[i1].key != B[j1].key) continue;
                        const float e = bent(i1, j1);
                        if (e < least && e < 6 + (field.good ? 0.15f : 0.4f) * std::max(A[i1].size, B[j1].size)) { least = e; best = i1; }
                    }
                    if (best >= 0) { to[j1] = best; from[best] = j1; grown.push_back(j1); }
                }
            }
        }
    };
    auto room_of = [](float x, float y, float size) { return 4 + 0.35f * dist(x, y) + 0.2f * size; };        // how far beside the expected place it may be
    struct Pair { float cost; int i, j; };
    static thread_local std::vector<Pair> pairs;
    for (int round = 0; round < 2; ++round) {
        pairs.clear();
        if (!round) {
            look(false);                                                    // of those there is only one of, the ones that went with the rest first
            for (int j = 0; j < m; ++j) if (to[j] >= 0) { float x, y, u, v; way(to[j], j, x, y); field.at(B[j].cx, B[j].cy, u, v); pairs.push_back({(field.good ? dist(x - u, y - v) : 0) + (B[j].upright ? 1000 : 0), to[j], j}); }
            std::sort(pairs.begin(), pairs.end(), [](const Pair& p, const Pair& q) { return p.cost != q.cost ? p.cost < q.cost : p.j < q.j; });
            std::fill(to.begin(), to.end(), -1);
            for (auto& p : pairs) if (to[p.j] < 0 && from[p.i] < 0 && (!field.good || p.cost >= 1000 || p.cost < room_of(allx, ally, B[p.j].size))) take(p.i, p.j);      // one that parts from them is asked for again below: another of its kind may just have come in sight
            most(); look(true);
            continue;
        }
        for (int j = 0; j < m; ++j) {
            if (to[j] >= 0) continue;
            const auto [l, h] = alike[j];
            if (l == h) continue;
            Guess g = guess(j);
            const Known& q = B[j];
            const bool ground = field.good && h - l > 3 && !q.upright && !q.whole;      // one of many: its neighbours may be mistaken together
            if (ground) field.at(q.cx, q.cy, g.x, g.y);
            const float way0 = 4 + 0.5f * (std::fabs(g.x) + std::fabs(g.y)) + 0.35f * q.size;
            const Slim *first = slim.data() + l, *end = first + (h - l), *p = first, *e = end;
            const bool many = h - l > 24 && !q.whole;                       // of a ground's hundred squares only those that lie where it should have been, or have not moved
            auto from_x = [&](float x) { return std::lower_bound(first, end, x, [](const Slim& s, float v) { return s.cx < v; }); };
            const Slim *still = end, *still_end = end;
            if (many) { p = from_x(q.cx - g.x - 1.5f * way0); e = from_x(q.cx - g.x + 1.5f * way0); still = from_x(q.cx); still_end = from_x(q.cx + 0.1f); if (still >= p && still < e) still = still_end; }
            for (;; ++p) {
                if (p >= e) { if (still >= still_end) break; p = still; e = still_end; still = still_end; }
                if (p->whole || q.whole) { if (p->whole && q.whole) pairs.push_back({0, p->i, j}); continue; }
                const float x = q.cx - p->cx, y = q.cy - p->cy;
                if (std::max(std::fabs(x - g.x), std::fabs(y - g.y)) > 1.5f * way0 && !(p->moved && std::fabs(x - p->vx) + std::fabs(y - p->vy) < 1.5f * way0) && (x != 0 || y != 0)) continue;
                if (from[p->i] >= 0) continue;
                const Known& r = A[p->i];
                if (x == 0 && y == 0 && r.x[0] == q.x[0] && r.y[0] == q.y[0] && (q.upright || !g.near_)) { pairs.push_back({0, p->i, j}); continue; }
                float dev = dist(x - g.x, y - g.y), room = room_of(g.x, g.y, std::min(p->size, q.size));
                if (p->moved) { const float d = dist(x - p->vx, y - p->vy), o = room_of(p->vx, p->vy, std::min(p->size, q.size)); if (d / o < dev / room) { dev = d; room = o; } }
                float cost = dev / room + std::min(0.4f, 0.03f * std::abs(j - p->i - g.off));
                if (cost < 1.5f) cost += bent(p->i, j) / (5 + (field.good ? 0.12f : 0.3f) * std::max(p->size, q.size));
                if (cost < 1.5f) pairs.push_back({cost, p->i, j});
            }
        }
        std::sort(pairs.begin(), pairs.end(), [](const Pair& p, const Pair& q) { return p.cost != q.cost ? p.cost < q.cost : p.j != q.j ? p.j < q.j : p.i < q.i; });
        for (auto& p : pairs) if (to[p.j] < 0 && from[p.i] < 0) take(p.i, p.j);
        most();
    }
    // One that looks different now but takes the same place in the same company: a person's next step, a flame, water.
    for (int j = 0; j < m; ++j) {
        if (to[j] >= 0 || B[j].whole || B[j].s.mode >> 26 & 1) continue;
        const Guess g = guess(j);
        int best = -1; float least = 1;
        for (int i = std::max(0, j - g.off - 12); i < std::min(n, j - g.off + 13); ++i) {
            const Known &p = A[i], &q = B[j];
            if (from[i] >= 0 || p.whole || p.upright != q.upright || (p.s.mode & 0xF003F) != (q.s.mode & 0xF003F) || std::max(p.size, q.size) > 1.5f * std::min(p.size, q.size) + 4) continue;
            float x, y; way(i, j, x, y);
            float dev = dist(x - g.x, y - g.y);
            if (p.moved) dev = std::min(dev, dist(x - p.vx, y - p.vy));
            const float cost = dev / (4 + 0.2f * std::min(p.size, q.size)) + bent(i, j) / (field.good && !q.upright ? 4 + 0.12f * q.size : 6 + 0.3f * q.size) + 0.03f * std::abs(j - i - g.off) + (p.s.size == q.s.size ? 0 : 0.3f);
            if (cost < least) { least = cost; best = i; }
        }
        if (best >= 0) { to[j] = best; from[best] = j; }
    }
    // Where shapes meet they stay together.
    static thread_local std::vector<float> dx, dy;                          // each corner's way, four a shape
    static thread_local std::vector<uint8_t> has;                           // 1: it was found, 2: it goes with what it touches
    dx.assign(m * 4, 0); dy.assign(m * 4, 0); has.assign(m, 0);
    int seen = 0, count = 0;
    for (int j = 0; j < m; ++j) {
        if (!B[j].whole) ++count;
        if (to[j] < 0) continue;
        for (int k = 0; k < 4; ++k) { dx[j * 4 + k] = (float)(B[j].x[k] - A[to[j]].x[k]); dy[j * 4 + k] = (float)(B[j].y[k] - A[to[j]].y[k]); }
        has[j] = 1; ++matched;
        if (!B[j].whole) ++seen;
    }
    static thread_local std::vector<int> cells;                             // corners by their place: an open table into `corners`
    static thread_local std::vector<Corner> corners;
    cells.assign(8192, -1); corners.clear();
    auto corner = [&](int x, int y, bool add) -> Corner* {
        uint32_t h = place(x, y) & 8191;
        while (cells[h] >= 0) { Corner& c = corners[cells[h]]; if (c.x == x && c.y == y) return &c; h = (h + 1) & 8191; }
        if (!add || corners.size() > 8000) return nullptr;
        cells[h] = (int)corners.size(); corners.push_back({x, y, 0, 0, 0, true});
        return &corners.back();
    };
    // the way that most shapes at a corner agree on: a vote, the later one settles whether it holds
    auto vote = [&] {
        std::fill(cells.begin(), cells.end(), -1); corners.clear();
        for (int turn = 0; turn < 2; ++turn) {
            if (turn) for (auto& c : corners) c.n = 0;
            for (int j = 0; j < m; ++j) if (has[j] && face(B[j])) for (int k = 0; k < 4; ++k) {
                Corner* c = corner(B[j].x[k], B[j].y[k], !turn);
                if (!c) continue;
                const bool same = std::fabs(c->dx - dx[j * 4 + k]) < 1.5f && std::fabs(c->dy - dy[j * 4 + k]) < 1.5f;
                if (turn) c->n += same;
                else if (same && c->n) ++c->n;
                else if (!c->n) { c->dx = dx[j * 4 + k]; c->dy = dy[j * 4 + k]; c->n = 1; }
                else --c->n;
            }
        }
    };
    vote();
    for (int turn = 0; turn < 3; ++turn) {                                  // one that parts from its neighbours is a look-alike: the right one is where they say
        int jumped = 0;
        for (int j = 0; j < m; ++j) if (face(B[j]) && has[j] != 2) {
            int other = 0, with = 0; float x = 0, y = 0;
            for (int k = 0; k < 4; ++k) if (Corner* c = corner(B[j].x[k], B[j].y[k], false)) {
                const bool same = has[j] && std::fabs(c->dx - dx[j * 4 + k]) < 1.5f && std::fabs(c->dy - dy[j * 4 + k]) < 1.5f;
                if (same) with += c->n > 1;
                else if (c->n > (has[j] ? 1 : 0)) { ++other; x += c->dx; y += c->dy; }
            }
            if (!other || with >= other) continue;
            int best = -1; float least = 3;
            for (int p = alike[j].first; p < alike[j].second; ++p) {
                const Known& q = A[keys[p].second];
                if (std::fabs(B[j].cx - q.cx - x / other) + std::fabs(B[j].cy - q.cy - y / other) > 12 + 0.3f * q.size) continue;
                float off = 0;
                for (int k = 0; k < 4; ++k) if (Corner* c = corner(B[j].x[k], B[j].y[k], false); c && c->n) off = std::max(off, std::fabs(B[j].x[k] - q.x[k] - c->dx) + std::fabs(B[j].y[k] - q.y[k] - c->dy));
                if (off < least) { least = off; best = keys[p].second; }
            }
            if (best < 0) { if (has[j] && (!with || other > 1)) { has[j] = 0; if (to[j] >= 0 && from[to[j]] == j) from[to[j]] = -1; to[j] = -1; ++jumped; } continue; }
            if (to[j] == best) continue;
            if (from[best] >= 0) { const int o = from[best]; to[o] = -1; has[o] = 0; }
            if (to[j] >= 0) from[to[j]] = -1;
            to[j] = best; from[best] = j; has[j] = 1; ++jumped;
            for (int k = 0; k < 4; ++k) { dx[j * 4 + k] = (float)(B[j].x[k] - A[best].x[k]); dy[j * 4 + k] = (float)(B[j].y[k] - A[best].y[k]); }
        }
        if (!jumped) break;
        vote();
    }
    for (int round = 0; round < 4; ++round) {
        bool more = false;
        for (int j = 0; j < m; ++j) if (!has[j] && face(B[j])) {
            float x = 0, y = 0; int got = 0; bool there[4] = {};
            for (int k = 0; k < 4; ++k) if (Corner* c = corner(B[j].x[k], B[j].y[k], false); c && c->n) { dx[j * 4 + k] = c->dx; dy[j * 4 + k] = c->dy; x += c->dx; y += c->dy; there[k] = true; ++got; }
            if (!got || (B[j].upright && got < 2)) continue;
            for (int k = 0; k < 4; ++k) if (!there[k]) {                    // as the corner next to it that is known
                const int p = (k + 1) & 3, q = (k + 3) & 3;
                if (there[p] || there[q]) { const int o = !there[q] || (there[p] && std::abs(B[j].x[p] - B[j].x[k]) + std::abs(B[j].y[p] - B[j].y[k]) < std::abs(B[j].x[q] - B[j].x[k]) + std::abs(B[j].y[q] - B[j].y[k])) ? p : q; dx[j * 4 + k] = dx[j * 4 + o]; dy[j * 4 + k] = dy[j * 4 + o]; }
                else { dx[j * 4 + k] = x / got; dy[j * 4 + k] = y / got; }
            }
            has[j] = 2; ++joined; more = true;
            for (int k = 0; k < 4; ++k) if (Corner* c = corner(B[j].x[k], B[j].y[k], true); c && !c->n) { c->dx = dx[j * 4 + k]; c->dy = dy[j * 4 + k]; c->n = 1; }
        }
        if (!more) break;
    }
    for (int j = 0; j < m; ++j) if (!has[j] && face(B[j]) && !B[j].upright) {  // touches nothing: with the model it was made in
        float x = 0, y = 0, lx = 0, ly = 0; int got = 0; bool one = true;
        for (int d = -1; d <= 1; d += 2) for (int k = j + d, away = 0; k >= 0 && k < m && away < 3; k += d, ++away) if (has[k] && !B[k].whole && std::max(std::fabs(B[k].cx - B[j].cx), std::fabs(B[k].cy - B[j].cy)) < B[k].size + B[j].size) {
            const float vx = dx[k * 4], vy = dy[k * 4];
            if (got && dist(vx - lx, vy - ly) > 5) one = false;
            lx = vx; ly = vy; x += vx; y += vy; ++got;
            break;
        }
        if (!got || !one) continue;
        for (int k = 0; k < 4; ++k) { dx[j * 4 + k] = x / got; dy[j * 4 + k] = y / got; }
        has[j] = 2; ++joined;
    }
    for (int j = 0; j < m; ++j) {                                           // what they will be known by next time
        Known& q = B[j];
        const int i = to[j] >= 0 ? to[j] : only[j];
        if (i >= 0) { way(i, j, q.vx, q.vy); q.moved = true; }
        else if (has[j]) { q.vx = (dx[j * 4] + dx[j * 4 + 1] + dx[j * 4 + 2] + dx[j * 4 + 3]) / 4; q.vy = (dy[j * 4] + dy[j * 4 + 1] + dy[j * 4 + 2] + dy[j * 4 + 3]) / 4; q.moved = true; }
    }
    if (count > 8 && seen * 2 < count) { why = "another scene"; return false; }
    // The picture
    plain(b, s, out);
    bool moved = false;
    if ((why = screens_halfway(a.v2, b.v2, out, moved))) return false;
    why = "";
    Vdp1Pass& p = out.vdp1.passes.back();
    for (int d = 0; d < m; ++d) {
        const int j = b.draw[d];
        Vdp1Shape& o = p.shapes[d];
        if (!has[j]) continue;
        bool still = true;
        for (int k = 0; k < 4; ++k) still &= dx[j * 4 + k] == 0 && dy[j * 4 + k] == 0;
        if (to[j] >= 0) {
            const Vdp1Shape& q = A[to[j]].s;
            if ((o.mode & 4) && (q.mode & 4)) for (int k = 0; k < 2; ++k) o.shade[k] = mid_colour(q.shade[k] & 0xFFFF, o.shade[k] & 0xFFFF) | mid_colour(q.shade[k] >> 16, o.shade[k] >> 16) << 16;
            if (kind_of(o) >= 2 && (o.colour & q.colour & 0x8000)) o.colour = mid_colour(q.colour, o.colour);
            if (o.mode >> 23 & q.mode >> 23 & 1) for (int k = 0; k < 4; ++k) o.sink[k] = (o.sink[k] + q.sink[k]) / 2;
            moved |= std::memcmp(o.shade, B[j].s.shade, sizeof o.shade) || o.colour != B[j].s.colour || B[j].key != A[to[j]].key;
        }
        if (still) continue;
        moved = true;
        int32_t* v[4] = {o.a, o.b, o.c, o.d};
        const int wx = side && to[j] >= 0 ? side : 0;
        if (wx) {                                                           // what covers the wide picture does so in both of them
            Vdp1Shape q = A[to[j]].s;
            widen(o, side); widen(q, side);
            const int32_t* u[4] = {q.a, q.b, q.c, q.d};
            for (int k = 0; k < 4; ++k) for (int c = 0; c < 2; ++c) v[k][c] = v[k][c] + u[k][c];
            if (has[j] == 1) { o.mode |= 1u << 29; continue; }
            o = B[j].s;
        }
        for (int k = 0; k < 4; ++k) { v[k][0] = (int)std::lround(B[j].x[k] * 2 - dx[j * 4 + k]); v[k][1] = (int)std::lround(B[j].y[k] * 2 - dy[j * 4 + k]); }
        o.mode |= 1u << 29;                                                 // in half dots
    }
    // Those of A that have gone out of the picture on the way to B are still half in it.
    static thread_local std::vector<std::pair<int, Vdp1Shape>> more;        // drawn after which one of B's
    more.clear();
    static thread_local std::vector<int> when;
    when.assign(n, -1);
    { static thread_local std::vector<int> bd; bd.assign(m, 0); for (int d = 0; d < m; ++d) bd[b.draw[d]] = d;
      int after = -1; for (int d = 0; d < n; ++d) { const int i = a.draw[d]; if (from[i] >= 0) after = bd[from[i]]; when[i] = after; } }
    for (int i = 0; i < n; ++i) {
        const Known& q = A[i];
        if (from[i] >= 0 || q.upright || !face(q)) continue;
        float x[4], y[4], sx0 = 0, sy0 = 0; int got = 0; bool there[4] = {};
        for (int k = 0; k < 4; ++k) for (int c = a.head[place(q.x[k], q.y[k]) & 4095]; c >= 0; c = a.next[c]) {
            const int i1 = c >> 2, l = c & 3, j = from[i1];
            if (j < 0 || has[j] != 1 || A[i1].x[l] != q.x[k] || A[i1].y[l] != q.y[k]) continue;
            x[k] = dx[j * 4 + l]; y[k] = dy[j * 4 + l]; sx0 += x[k]; sy0 += y[k]; there[k] = true; ++got;
            break;
        }
        if (!got) continue;
        for (int k = 0; k < 4; ++k) if (!there[k]) { const int o = there[(k + 1) & 3] ? (k + 1) & 3 : (k + 3) & 3; const bool near1 = there[o]; x[k] = near1 ? x[o] : sx0 / got; y[k] = near1 ? y[o] : sy0 / got; }
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int k = 0; k < 4; ++k) { x0 = std::min(x0, q.x[k] + x[k]); x1 = std::max(x1, q.x[k] + x[k]); y0 = std::min(y0, q.y[k] + y[k]); y1 = std::max(y1, q.y[k] + y[k]); }
        if (x1 > 8 - side && x0 < q.s.sys[0] + side - 8 && y1 > (a.bottom ? a.top : 0) + 8 && y0 < (a.bottom ? a.bottom : std::min(q.s.sys[1], 223)) - 8) continue;
        if (kind_of(q.s) == 1) {                                            // and its texture still there
            const uint32_t bytes = (q.s.size & 0xFFFF) * (q.s.size >> 16) * ((q.s.mode >> 3 & 7) < 2 ? 1 : (q.s.mode >> 3 & 7) < 5 ? 2 : 4) / 2;
            if (q.s.tex + bytes > 0x80000 || std::memcmp(a.vram->data() + q.s.tex, b.vram->data() + q.s.tex, bytes)) continue;
        }
        Vdp1Shape o = q.s;
        int32_t* v[4] = {o.a, o.b, o.c, o.d};
        for (int k = 0; k < 4; ++k) { v[k][0] = (int)std::lround(q.x[k] * 2 + x[k]); v[k][1] = (int)std::lround(q.y[k] * 2 + y[k]); }
        o.mode |= 1u << 29;
        more.push_back({when[i], o});
    }
    if (!more.empty()) {
        std::stable_sort(more.begin(), more.end(), [](auto& p, auto& q) { return p.first < q.first; });
        std::vector<Vdp1Shape> all;
        size_t g = 0;
        for (int d = -1; d < m; ++d) { if (d >= 0) all.push_back(p.shapes[d]); for (; g < more.size() && more[g].first == d; ++g) all.push_back(more[g].second); }
        p.shapes = std::move(all);
    }
    if (!moved) { why = "still"; return false; }
    return true;
}

bool Between::step(const VideoState& s, int side, VideoState& out) {
    why = "";
    const auto from = std::chrono::steady_clock::now();
    struct Clock { decltype(from)& t; double& us; ~Clock() { us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count(); } } clock{from, us};
    even_ = s.even && s.field == field_ + 1 ? even_ + 1 : 0;
    if (s.field != field_ + 1) forget();                                    // a state was loaded, or fields were left out
    field_ = s.field;
    bool drawn = false;
    for (const Vdp1Pass& p : s.vdp1.passes) {
        Drawn& f = fb_[p.fb & 1];
        if (f.shown) f = {};                                                // what is drawn on it now is for the next picture
        drawn |= p.fb == s.shown;
        if (p.vram) {
            if (!p.shapes.empty()) {                                        // the game's own way to clear it: a plate over all of it, as in vdp1_list.cpp
                const Vdp1Shape& q = p.shapes[0];
                if (kind_of(q) == 0 && (q.mode & 0x547) == 0x40 && q.a[0] <= 0 && q.a[1] <= 0 && q.c[0] >= 319 && q.c[1] >= 223) { f.list.clear(); f.whole = true; }
            }
            f.list.push_back(p);
        } else {
            Vdp1Pass o; o.fb = p.fb;
            for (const Vdp1Shape& q : p.shapes) {
                if (q.a[0] <= 0 && q.a[1] <= 0 && q.c[0] >= 319 && q.c[1] >= 223) { f.list.clear(); o.shapes.clear(); f.whole = true; }
                o.shapes.push_back(q);
            }
            f.list.push_back(std::move(o));
        }
        if (f.list.size() > 8) { f.list.clear(); f.whole = false; }
    }
    if (s.shown == shown_) {
        ++age_;
        if (drawn || !now) now = make(fb_[shown_], s, now.get());
        return age_ == 2 && even_ >= 2 && now->good && s.own_sprites && screens_back(now->v2, s, out);
    }
    const int had = age_;
    const bool one = shown_ >= 0;
    shown_ = s.shown; age_ = 1;
    fb_[shown_].shown = true;
    last = std::move(now);
    now = make(fb_[shown_], s, last.get());
    if (!one || !last || had < 2) { why = "no room"; return false; }
    if (even_ < 2) { why = "uneven"; return false; }
    return halfway(*last, *now, s, side, out);
}
