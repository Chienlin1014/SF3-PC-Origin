// SF3-PC-Origin - our own code inside the game's: the converter calls sh2_hook after the instructions listed under
// "hooks" in games/*.json. Only registers are changed, so nothing of it stays in the game's memory or its saves.
#include "saturn/sh2.h"
#include "sf3.h"
#include "tune.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

volatile int g_sf3_wide;

// A wide picture: SGL leaves out what lies outside the original one, polygon by polygon and object by object.
static const char* const g_cull = std::getenv("SF3_CULL");     // for tests: another distance than the picture's, and the most commands a frame had
// The game has room for a number of drawing commands a frame (1500), and what comes when it is full is left out: that is the menus, which
// are drawn last. So the sides may only be filled while the frame has fewer than g_room; it comes down as soon as a finished frame was
// nearly full, and goes back up a little at a time once a good many in a row were not. Between the two it stays, or the sides would flicker.
static const int kRoom = 1350;
static int g_room = kRoom;
static const int kMargin = 56;                      // a shape with all its corners outside is dropped even when it covers a part of the picture
static int g_margin = kMargin;                      // this goes first: most of what it adds is not seen
void wide_room() {                                  // each field: a frame that is done waits for the next one, and its count still stands
    static int most, fields;
    const int had = ld16(0x060FFC74u), all = ld16(0x060FFC88u);
    if (!g_sf3_wide || all < 1000 || all > 2000) { g_room = kRoom; g_margin = kMargin; most = fields = 0; return; }
    if (had > all - 25) { if (g_margin > 8) g_margin -= 16; else g_room = std::max(g_room - 50, 0); most = fields = 0; return; }
    most = std::max(most, had);
    if (++fields < 20) return;
    if (most < all - 125) { if (g_room < kRoom) g_room += 25; else g_margin = std::min(g_margin + 8, kMargin); }
    most = fields = 0;
}
static int wide() {
    if (g_cull) {
        static int most = 0;
        if (ld16(0x060FFC74u) > most) std::fprintf(stderr, "most drawing commands: %d\n", most = ld16(0x060FFC74u));
        return ld16(0x060FFC74u) < 1350 ? std::atoi(g_cull) : 0;
    }
    if (!g_sf3_wide) return 0;
    return ld16(0x060FFC74u) < g_room ? g_sf3_wide + g_margin : 0;
}
bool text_hook(SH2Context& c, uint32_t at);          // text.cpp
void sh2_hook(SH2Context& c, uint32_t at) {
    if (at >> 24 == 0x0B) { blood_hook(c, at); return; }
    if (text_hook(c, at) || tune_hook(c, at)) return;
    int w = wide();
    if (!w) return;
    switch (at) {
    case 0x06015DCEu: case 0x06015E14u: case 0x06015E7Cu:      // the dots a corner may lie outside (the game's own: 10 or 20)
        if ((int32_t)c.r[0] < w) c.r[0] = (uint32_t)w;
        break;
    case 0x0600C996u: case 0x0601716Eu: c.r[0] -= (uint32_t)w; break;     // a sphere around an object: the left edge, the right one
    case 0x0600C9A2u: case 0x0601717Au: c.r[0] += (uint32_t)w; break;
    }
}
