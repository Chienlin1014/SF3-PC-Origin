// SF3-PC-Origin - room for more drawing commands. The game's graphics library (SGL) draws up to 1500 commands a frame, and what comes
// after them - the menus - is left out. How many it may be and where they are made are a few words of the game's data, which it reads
// when it starts. They are changed here before that, so the lists are made in memory no Saturn has, and the game's own stays as it was.
// VDP1's memory has textures right behind the 1506th command: the ones after it go beside it, and the chip reads on there (vdp1.cpp).
#include "saturn/sh2.h"
#include "room.h"
#include "state.h"
#include <cstdlib>

static const uint32_t kCommands = 2000, kSpare = 6, kPoints = 4000;
static const uint32_t kList = 0, kSprites = 0x6000, kPointsAt = 0x2A000, kSlave = 0x3A000;        // in g_room_ram
static_assert(12 * (kCommands + kSpare) <= kSprites - kList && 72 * (kCommands + kSpare) <= kPointsAt - kSprites && 16 * kPoints + 32 <= kSlave - kPointsAt);
static_assert(kCommands + kSpare <= kRoomCommands);
static const char* const g_first = std::getenv("SF3_ROOM_FIRST");      // for tests: sooner, and the picture must be the same
uint32_t g_room_first = g_first ? std::atoi(g_first) : 1506;
uint8_t g_room_ram[kRoomSize];
uint8_t g_room_vdp1[kRoomCommands * 32];
uint32_t g_room_from[kRoomCommands];
bool g_room_on;

// The table of buffers (its second word is the first of the five looked at) and the most points and commands, in each disc's 1ST.BIN
static const struct { uint32_t table, most, was[6]; } kGames[] = {
    {0x0601F9E4, 0x060107B8, {0x060C8000, 0x060CC698, 0x060CCE98, 0x060E7628, 0x060F0C28, 0x060F1828}},
    {0x06021440, 0x06010520, {0x060CC000, 0x060D0698, 0x060D0E98, 0x060EB628, 0x060ED628, 0x060EE228}},
    {0x06021488, 0x06010150, {0x060CC000, 0x060D0698, 0x060D0E98, 0x060EB628, 0x060ED628, 0x060EE228}},
    {0x0602145C, 0x06010150, {0x060CC000, 0x060D0698, 0x060D0E98, 0x060EB628, 0x060ED628, 0x060EE228}},
};

void room_start() {
    g_room_on = false;
    static const char* const off = std::getenv("SF3_ROOM");        // for tests: 0 leaves the game as it is
    if (off && *off == '0') return;
    for (auto& g : kGames) {
        bool same = ld16(g.most + 2) == 1500 && ld32(g.most + 4) == 1506 * 12 && ld32(g.most + 8) == 1506 * 72;
        for (int i = 0; i < 6 && same; ++i) same = ld32(g.table + i * 4) == g.was[i];
        if (!same) continue;
        std::memset(g_room_ram, 0, sizeof g_room_ram);
        st16(g.most + 2, kCommands);
        st32(g.most + 4, 12 * (kCommands + kSpare));
        st32(g.most + 8, 72 * (kCommands + kSpare));
        st32(g.table, kRoomAt + kList);
        st32(g.table + 8, kRoomAt + kSprites);
        st32(g.table + 20, kRoomAt + kSlave);
        if (ld16(g.most) == 2400) {                 // the first game's points are a frame's; the later ones' only a model's
            st16(g.most, kPoints);
            st32(g.table + 12, kRoomAt + kPointsAt);
        }
        return;
    }
}

int room_most() {
    for (auto& g : kGames) {
        uint32_t n = ld16(g.most + 2);
        if ((n == 1500 || n == kCommands) && ld32(g.most + 4) == 12 * (n + 6) && ld32(g.most + 8) == 72 * (n + 6)) return (int)n;
    }
    return 0;
}

// An entry of the list the commands are copied to VDP1 by: true if it was one of those that go beside its memory
bool room_copy(uint32_t entry, uint32_t to, uint32_t from, uint32_t n) {
    uint32_t i = (entry & 0x07FFFFFFu) - (kRoomAt + kList);
    if (i >= 12 * (kCommands + kSpare)) return false;
    i /= 12;
    if (i == 0) g_room_on = false;
    g_room_from[i] = (from & 0x07FFFFFFu) % (36 * (kCommands + kSpare));        // two buffers, taking turns: the same place in both
    if (i < g_room_first || (to & 0x07FFFFFFu) != 0x05C00060u + i * 32 || n > 32) return false;
    for (uint32_t k = 0; k < n; ++k) g_room_vdp1[(i - g_room_first) * 32 + k] = (uint8_t)ld8(from + k);
    g_room_on = true;
    return true;
}

uint32_t room_next(uint32_t a) {
    a += 0x20;
    if (g_room_on && a == room_gap()) return kRoomVdp1;
    return a >= kRoomVdp1 && a < kRoomVdp1 + sizeof g_room_vdp1 ? a : a & 0x7FFFF;
}

void room_state(State& s) { s(g_room_ram), s(g_room_vdp1), s(g_room_on); }
void room_none() { std::memset(g_room_ram, 0, sizeof g_room_ram); g_room_on = false; }     // a state from before there was this
