// SF3-PC-Origin - our own code inside the game's: the converter calls sh2_hook after the instructions listed under
// "hooks" in games/*.json. Only registers are changed, so nothing of it stays in the game's memory or its saves.
#include "saturn/sh2.h"
#include "sf3.h"
#include "room.h"
#include "tune.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

volatile int g_sf3_wide;
volatile bool g_sf3_fill;                           // attack scenes without their black bars (runtime/gpu/bars.cpp)
static int g_tall;                                  // the dots of one of the bars, while such a scene is shown without them

// A wide picture: SGL leaves out what lies outside the original one, polygon by polygon and object by object.
static const char* const g_cull = std::getenv("SF3_CULL");     // for tests: another distance than the picture's, and the most commands a frame had
// The game has room for a number of drawing commands a frame (1500, or what room.cpp makes of it), and what comes when it is full is left
// out: that is the menus, which are drawn last. So the sides may only be filled while the frame has fewer than g_room; it comes down as
// soon as a finished frame was nearly full, and goes back up a little at a time once a good many in a row were not. Between the two it
// stays, or the sides would flicker. The later games raise the frame's limit by one for each face they count and then do not draw.
static int g_most = 1500, g_room = 1350;
static const int kMargin = 56;                      // a shape with all its corners outside is dropped even when it covers a part of the picture
static int g_margin = kMargin;                      // this goes first: most of what it adds is not seen
static int used() { return (int)ld16(0x060FFC74u) - std::max((int)ld16(0x060FFC88u) - g_most, 0); }
void wide_room() {                                  // each field: a frame that is done waits for the next one, and its count still stands
    static int most, fields;
    g_tall = g_sf3_fill ? sf3_bars() : 0;
    const int all = room_most();
    if ((!g_sf3_wide && !g_tall) || !all || all != g_most) { if (all) g_most = all; g_room = g_most - 150; g_margin = kMargin; most = fields = 0; return; }
    const int had = used();
    if (had > all - 25) { if (g_margin > 8) g_margin -= 16; else g_room = std::max(g_room - 50, 0); most = fields = 0; return; }
    most = std::max(most, had);
    if (++fields < 20) return;
    if (most < all - 125) { if (g_room < all - 150) g_room += 25; else g_margin = std::min(g_margin + 8, kMargin); }
    most = fields = 0;
}
static int wide() {
    if (g_cull) {
        static int most = 0;
        if (used() > most) std::fprintf(stderr, "most drawing commands: %d\n", most = used());
        return used() < g_most - 150 ? std::atoi(g_cull) : 0;
    }
    if (!g_sf3_wide) return 0;
    return used() < g_room ? g_sf3_wide + g_margin : 0;
}
// Up and down the same goes for the band of an attack scene. SGL's window is the band (r13: its height and the margin below it), and
// above it there is no margin at all. The test of a corner's height comes after its hook, "out if y >= r13" without a sign,
// so the answer is given with r13; the height is in MACH there. An object's sphere is made larger by the bar.
static void taller(SH2Context& c, uint32_t at) {
    static struct { int more, low; } g_of[2];           // for each CPU: of the model it is at
    auto& g = g_of[c.cpu & 1];
    switch (at) {
    case 0x06015DCEu: g.more = g_tall && used() < g_room ? g_tall + g_margin : 0; g.low = (int)c.r[13] + g.more; break;
    case 0x06015E14u: case 0x06015E7Cu:
        if (g.more) { const int y = (int32_t)c.mach + (int16_t)ld16(c.gbr + 150); c.r[13] = y >= -g.more && y < g.low ? ~0u : 0; }
        break;
    case 0x0600C9A2u: case 0x0601717Au: if (g_tall && used() < g_room) c.mach += (uint32_t)g_tall; break;
    }
}
bool text_hook(SH2Context& c, uint32_t at);          // text.cpp
void sh2_hook(SH2Context& c, uint32_t at) {
    if (at >> 24 == 0x0B) { blood_hook(c, at); return; }
    if (text_hook(c, at) || tune_hook(c, at)) return;
    if (g_sf3_fill) taller(c, at);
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
