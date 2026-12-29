// SF3-PC-Origin - room for more drawing commands than the game's own 1500 (room.cpp)
#pragma once
#include <cstdint>
const uint32_t kRoomAt = 0x02400000u, kRoomSize = 0x50000u;       // where the game sees it: a cartridge's place, and there is none
const uint32_t kRoomCommands = 2048;                              // the commands beside VDP1's memory
extern uint32_t g_room_first;                                     // from which on: 1506
inline uint32_t room_gap() { return 0x60 + g_room_first * 32; }   // where the first of them would be in it
const uint32_t kRoomVdp1 = 0x80000u;                              // and where a drawing finds them: right behind VDP1's memory
extern uint8_t g_room_ram[], g_room_vdp1[];
extern uint32_t g_room_from[];                                     // where in its buffer the game had made each command of the list
extern bool g_room_on;                                            // the frame has some
int room_most();                                                  // the commands a frame of this game may have, 0: not known
void room_start();                                                // the game's program is in memory and about to start
bool room_copy(uint32_t entry, uint32_t to, uint32_t from, uint32_t n);
uint32_t room_next(uint32_t a);                                   // the command after the one at a, when it does not jump
struct State;
void room_state(State& s);
void room_none();
