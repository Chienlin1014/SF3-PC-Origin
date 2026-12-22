// SF3-PC-Origin - the water correction. The Saturn puts VDP1's shapes in front of the sea or behind it, never through
// it, so a ship shows its bottom as if it were in the air. The shapes that belong under the water are known by their
// characters; each of their corners gets its depth, and the renderer lets the sea cover them by it.
#include "vdp1.h"
#include <algorithm>
#include <cmath>
#include <map>

static uint32_t crc(const uint8_t* p, size_t n) {
    static uint32_t t[256];
    if (!t[1]) for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; }
    uint32_t c = ~0u;
    while (n--) c = t[(c ^ *p++) & 0xFF] ^ c >> 8;
    return ~c;
}
// The ring of the hull from the water line (corners A and B) down, and what else reaches into the water
static const struct { uint32_t crc; uint16_t w, h; bool ring; } kSunk[] = {
    {0x64C0132A, 32, 16, true},                                                             // Scenario 3's paddle steamer: the hull
    {0x4AA58EB9, 32, 32, false}, {0x7CA3763F, 32, 32, false}, {0x74B0E33B, 16, 24, false},  // its paddle wheels
    {0x31A17B25, 32, 32, false}, {0x91616242, 16, 16, false}, {0x0BE2F4A7, 32, 8, false},   // the boards at its sides
};

void water_mark(Vdp1Pass& p) {
    std::map<uint32_t, int> known;                      // by address and size: which of the list, -1 none
    std::vector<int> what(p.shapes.size(), -1);
    bool ring = false;
    for (size_t i = 0; i < p.shapes.size(); ++i) {
        const Vdp1Shape& s = p.shapes[i];
        if ((s.mode >> 16 & 15) != 1 || (s.mode >> 3 & 7) != 5) continue;
        uint32_t w = s.size & 0xFFFF, h = s.size >> 16, n = w * h * 2;
        if (std::none_of(std::begin(kSunk), std::end(kSunk), [&](auto& k) { return k.w == w && k.h == h; }) || s.tex + n > 0x80000) continue;
        auto [at, fresh] = known.try_emplace(s.tex << 8 ^ h, -1);
        if (fresh) {
            uint32_t c = crc(p.vram->data() + s.tex, n);
            for (int k = 0; k < (int)std::size(kSunk); ++k) if (kSunk[k].crc == c) at->second = k;
        }
        what[i] = at->second;
        ring |= what[i] >= 0 && kSunk[what[i]].ring;
    }
    if (!ring) return;
    // how far under the hull's water line, seen on the screen, in heights of the ring there
    auto depth = [&](const int32_t* v) {
        float best = 1e9f, low = -1e9f, out = 0;
        for (size_t i = 0; i < p.shapes.size(); ++i) {
            if (what[i] < 0 || !kSunk[what[i]].ring) continue;
            const Vdp1Shape& s = p.shapes[i];
            const int32_t *l = s.a, *r = s.b, *lb = s.d, *rb = s.c;
            if (l[0] > r[0]) { std::swap(l, r); std::swap(lb, rb); }
            if (l[0] == r[0]) continue;
            float away = (float)std::max({l[0] - v[0], v[0] - r[0], 0});
            float y = l[1] + (float)(r[1] - l[1]) * (v[0] - l[0]) / (r[0] - l[0]), high = std::max(2.f, (lb[1] - l[1] + rb[1] - r[1]) / 2.f);
            if (away < best || (away == best && y > low)) { best = away; low = y; out = (v[1] - y) / high; }
        }
        return out;
    };
    for (size_t i = 0; i < p.shapes.size(); ++i) {
        if (what[i] < 0) continue;
        Vdp1Shape& s = p.shapes[i];
        s.mode |= 1u << 23;
        if (kSunk[what[i]].ring) { s.sink[2] = s.sink[3] = 1; continue; }
        const int32_t* v[4] = {s.a, s.b, s.c, s.d};
        for (int k = 0; k < 4; ++k) s.sink[k] = depth(v[k]) - 0.4f;      // they stand out from the hull, nearer to the eye
    }
}
