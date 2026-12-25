// SF3-PC-Origin - whose turn it is in a battle, read from the game's own memory. Nothing is kept here, so a quick save that
// is loaded, or a battle that is left, needs no word to us.
//
// The battle's program (X007) goes through a list in X002's record of the battle: the units in the order they act, both
// sides mixed by their speed, and which place of it is due. The place moves on as soon as a turn is over. Each unit says
// whose side it is on. All of this is the same on the four discs, but for where X002 and the units are.
#include "saturn/sh2.h"
#include "saturn.h"
#include "sf3.h"
#include <cstring>

enum { ORDER = 0x2A, LEADER = 0x100, NOBODY = 60, OTHERS = 0x80, LAST = 0xBB };     // in the record: the place due, then the list; who leads the party
enum { HP = 0x82, SIDE = 0x97, ARMY = 0x98 };       // of a unit; ARMY 0: it has no part in this battle
static uint32_t unit(int n) {                       // 0 to 59 the party's table, 0x80 to 0xBB the battle's, as the game's own routine has it
    return sf3_at(0x06033BE0u) + (uint32_t)n * 0xB0u - (n >= OTHERS ? 0x8140u : 0);
}
static int hp(int n) { return (int16_t)ld16(unit(n) + HP); }
static int side(int n) { return ld8(unit(n) + SIDE); }
static uint32_t record() {
    const uint32_t r = ld32(sf3_at(0x0602A084u) - 0x30u);
    return SH2_IS_WRAM_H(r) && !(r & 3) ? r : 0;
}
static bool is(uint32_t at, const char* name) { const char* m = sh2_name_at(at); return m && !std::strcmp(m, name); }

// The record says nothing of whether the turns go on: before the first one and after the last (the opening, "... has lost the
// battle", what follows a victory) it stands as it was left. The stack does: X007 goes round and round in one routine, and
// whatever a turn is made of was called from in there. So look for the outermost return address into that routine. Where it
// is: the end of the round, "the next place, and back to the top", is the same few instructions on every disc.
static bool turns_go_on() {
    static const uint16_t next[] = {0x722A, 0x6121, 0x7101, 0xA000, 0x2211};       // add #42,r2; mov.w @r2,r1; add #1,r1; bra top; mov.w r1,@r2
    static uint32_t found = 0x06054500u;
    auto here = [](uint32_t a) { for (int i = 0; i < 5; ++i) if ((ld16(a + i * 2) & (i == 3 ? 0xF000 : 0xFFFF)) != next[i]) return false; return true; };
    if (!here(found)) {
        uint32_t a = 0x06054500u;
        while (a < 0x0605E000u && !here(a)) a += 2;
        if (a >= 0x0605E000u) return false;
        found = a;
    }
    const uint32_t end = found + 6, top = end + 4 + (uint32_t)((int32_t)(ld16(end) << 20) >> 19), sp = g_master.r[15];
    if (!SH2_IS_WRAM_H(sp) || (sp & 3)) return false;
    bool on = false;                                // behind the round, in the same routine, is what comes after the battle
    for (uint32_t a = sp; a < sp + 0x1000 && SH2_IS_WRAM_H(a); a += 4) if (const uint32_t v = ld32(a); v >= top && v < end + 0x200) on = v < end;
    return on;
}

int sf3_turn() {
    if (!is(0x06056000u, "X007")) return -1;
    const uint32_t r = record();
    if (!r || !turns_go_on()) return -1;
    const uint32_t i = ld16(r + ORDER);
    if (i >= 60) return -1;
    const int n = (int16_t)ld16(r + ORDER + 2 + i * 2);
    return (n >= 0 && n < NOBODY) || (n >= OTHERS && n <= LAST) ? n : -1;
}

// Sides 1 to 5 are those whose names the game writes in red: the enemies, and in some battles a third army or one of the
// heroes turned against the others. 0, 7 and 8 are the player's and who fights for them, 6 and 9 bystanders and things.
static bool foe(int n) { const int s = side(n); return s >= 1 && s <= 5; }

// The game ends a battle as lost when at the end of a turn its leader has no HP, and in scenario 3 and the Premium Disc also when
// Synbios, Julian, Medion or Gracia has none (X007 asks for units 0, 7, 20 and 31 by number, wherever they are; in scenarios 1 and 2
// it asks for the leader alone). Those who are away keep their HP there, but should one have none it is not he who falls here.
static bool fallen(int hero) { return hero < NOBODY && ld8(unit(hero) + ARMY) && hp(hero) <= 0; }

bool sf3_enemy_turn() {
    const int n = sf3_turn();
    if (n < 0 || !foe(n)) return false;
    // Whenever people talk in a battle X022 takes the place of X012, which moves the units (the fights use that memory too)
    if (is(0x06070000u, "X022")) return false;
    // It is as good as over: a hero has fallen, or no enemy of those that count is left
    if (fallen(ld8(record() + LEADER))) return false;
    if (g_sf3_scenario >= 3) for (int h : {0, 7, 20, 31}) if (fallen(h)) return false;
    for (int e = OTHERS; e <= LAST; ++e) if (const int s = side(e); hp(e) > 0 && s && s != 3 && s < 6) return true;
    return false;
}
