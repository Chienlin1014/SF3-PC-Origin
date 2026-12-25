// SF3-PC-Origin - our own code inside the game's: the converter calls sh2_hook after the instructions listed under
// "hooks" in games/*.json. Only registers are changed, so nothing of it stays in the game's memory or its saves.
#include "saturn/sh2.h"
#include "sf3.h"
#include "tune.h"
#include <cstdio>
#include <cstdlib>

volatile int g_sf3_wide;

// A wide picture: SGL leaves out what lies outside the original one, polygon by polygon and object by object.
static const char* const g_cull = std::getenv("SF3_CULL");     // for tests: another distance than the picture's, and the most commands a frame had
static int wide() {
    if (g_cull) {
        static int most = 0;
        if (ld16(0x060FFC74u) > most) std::fprintf(stderr, "most drawing commands: %d\n", most = ld16(0x060FFC74u));
        return ld16(0x060FFC74u) < 1350 ? std::atoi(g_cull) : 0;
    }
    if (!g_sf3_wide) return 0;
    // the game has room for 1506 drawing commands; near the end of it the sides may miss something instead
    // a shape with all its corners outside is dropped even when it covers a part of the picture, hence the 56 more
    return ld16(0x060FFC74u) < 1350 ? g_sf3_wide + 56 : 0;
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
