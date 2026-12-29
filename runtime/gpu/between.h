// SF3-PC-Origin - pictures in between: the game makes 30 a second, and here one of our own is made between two of them.
#pragma once
#include "renderer.h"

struct Known {                                  // a shape of the picture before, and what there is to know it again by
    Vdp1Shape s;
    uint32_t order;                             // where the game made it: its models one after the other, their faces in their order
    uint64_t key;                               // what it looks like: its texture's content, its size and how it is drawn
    int x[4], y[4];                             // its corners, those of an upright one too
    float cx, cy, size;
    bool upright, whole;                        // whole: over all of the picture
    float vx, vy; bool moved;                   // how far it had come since the picture before that
};
struct Screens {                                // of VDP2, what may stand halfway
    std::vector<uint32_t> regs;
    uint32_t turn[2][24];                       // the rotation's parameters
    uint32_t coeff[2][256];                     // its coefficient on each line
    uint32_t lines[2][256][3];                  // the line scroll tables
    int box[256][2]; bool boxed[256];           // the ground of the game's boxes on each line (boxes.cpp)
};
struct Made {                                   // a picture of the game's
    bool good = false;                          // drawn whole, by one list
    bool over = false;                          // over what was there before: the game does not clear it
    std::vector<Known> shapes;                  // in the order they were made
    std::vector<std::pair<uint64_t, int>> keys; // them by what they look like, then from left to right
    struct Texture { uint32_t id; uint64_t raw, name; };                         // its place and size; its content; what it goes by from picture to picture
    std::vector<Texture> textures;              // by id
    std::vector<int> head, next;                // which corners lie at a place: chains of shape * 4 + corner, by the place's hash
    std::vector<uint32_t> draw;                 // which of them is drawn when
    std::vector<Vdp1Pass> under;                // the fills before the list
    std::shared_ptr<std::vector<uint8_t>> vram;
    int top = 0, bottom = 0;                    // of the list: an attack scene's band (bars.cpp)
    Screens v2;
};

class Between {
public:
    // Looks at a field before it is drawn (its passes are still in it). True: `out` is what this field is to show instead,
    // with the drawing in out.vdp1, for the framebuffer that is ours (kOwnFb).
    bool step(const VideoState& s, int side, VideoState& out);
    void forget();
    bool halfway(const Made& a, Made& b, const VideoState& s, int side, VideoState& out);      // b's shapes learn how they moved
    static void plain(const Made& a, const VideoState& s, VideoState& out);     // the picture itself, by the same way
    const char* why = "";                       // there is none, for the log
    double us = 0;                              // what the last new picture took
    int matched = 0, joined = 0, total = 0;
    std::shared_ptr<Made> now, last;            // on show; before it
private:
    struct Drawn { std::vector<Vdp1Pass> list; bool whole = false, shown = false; };
    std::shared_ptr<Made> make(const Drawn& d, const VideoState& s, const Made* before);
    void screens(const VideoState& s, Screens& v);
    Drawn fb_[2];
    int shown_ = -1, age_ = 0, even_ = 0;       // how many fields it has been on show; how many came one by one
    uint64_t field_ = 0;
};
const int kOwnFb = 2;
