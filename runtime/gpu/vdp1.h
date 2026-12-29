// SF3-PC-Origin - what the game draws with VDP1, as passes for the renderer.
#pragma once
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

struct Vdp1Shape {                              // as in vdp1.hlsl
    int32_t a[2], b[2], c[2], d[2];
    uint32_t tex, size, mode, colour, shade[2];
    int32_t clip[4], sys[2];
    float sink[4];                              // with mode's bit 23: the corners' depth under water, 1 all but gone
};
struct Vdp1Pass {                               // one framebuffer drawn on: fills, or a command list with its characters
    int fb = 0, from = -1;                      // from: starts as a copy of that one
    std::vector<Vdp1Shape> shapes;
    int top = 0, bottom = 0;                    // an attack scene's: the lines between its black bars; 0, 0: none
    std::vector<uint32_t> order;                // of a list's shapes: where the game made them (between.cpp)
    std::shared_ptr<std::vector<uint8_t>> vram;
};
struct Vdp1Stream { std::deque<Vdp1Pass> passes; bool plain = true; };     // plain: nothing in it the renderer cannot do

void water_mark(Vdp1Pass& p);                    // water.cpp
void boxes_drawn(const Vdp1Pass& p);             // boxes.cpp: a list is being drawn; VDP2 is as it was made for
void boxes_loaded();                             // ... a state: what its framebuffers were drawn with is not known
void bars_mark(Vdp1Pass& p);                     // bars.cpp

// From the chip's emulation, as it happens
void sf3_vdp1_draw(int fb, const uint16_t* regs, const uint8_t* vram);
void sf3_vdp1_fill(int fb, int x0, int y0, int x1, int y1, uint16_t v);     // both ends in it
void sf3_vdp1_loaded(const uint16_t* fb0, const uint16_t* fb1, const int now[8]);     // a state: both framebuffers and the lists' settings
bool vdp1_stream_whole(int fb);                 // all that is on a framebuffer has come as passes
void vdp1_stream_take(Vdp1Stream& s);           // what came since the last time, added at the end
