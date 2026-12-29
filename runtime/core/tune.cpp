// SF3-PC-Origin - the game's numbers. The rates and corrections change registers after instructions of the game's own
// (tune_hook, from sh2_hook), so its programs stay as they are and every choice can be taken back at any time.
//
// X013 works out what an action in battle gives; X031 raises a level in battle and X033 outside of one, with the
// same routine 0x2B83C further on.
#include "saturn/sh2.h"
#include "saturn.h"
#include "sf3.h"
#include "tune.h"
#include "text.h"
#include "ui.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>

Tune g_tune;
static const struct { const char* name; int Tune::*v; int lo, hi; } all[] = {{"exp", &Tune::exp, 100, 1000}, {"gold", &Tune::gold, 100, 300},
    {"friends", &Tune::friends, 1, 3}, {"skill", &Tune::skill, 1, 3}, {"keep", &Tune::keep, 0, 1}, {"growth", &Tune::growth, 0, 1}, {"fix", &Tune::fix, 0, 1}, {"uncurse", &Tune::uncurse, 0, 1}, {"blood", &Tune::blood, 0, 1}};
std::string tune_text() {
    std::string s;
    for (auto& a : all) s += (s.empty() ? "" : ",") + std::string(a.name) + "=" + std::to_string(g_tune.*a.v);
    return s;
}
bool tune_set(const std::string& list) {
    std::istringstream in(list);
    std::string s;
    while (std::getline(in, s, ',')) {
        size_t e = s.find('=');
        auto it = std::find_if(std::begin(all), std::end(all), [&](auto& a) { return e != std::string::npos && s.substr(0, e) == a.name; });
        if (it == std::end(all)) return false;
        g_tune.*it->v = std::clamp(std::atoi(s.c_str() + e + 1), it->lo, it->hi);
    }
    return true;
}

// A growth curve is eight bytes: the start, then the value at levels 1, 5, 10, 15, 20, 30 and 99.
static bool curve(uint32_t at, const char (&bytes)[9]) {
    for (int i = 0; i < 8; ++i) if (ld8(at + i) != (uint8_t)bytes[i]) return false;
    return true;
}
static const char kGaroshHP[] = "\x0A\x3D\x47\x51\x5B\x65\x0C\xA1";      // 12 where the other archers' curves have 20 more than the point before
static const char kHaganeMP[] = "\x00\x13\x16\x1A\x1C\x1E\x1A\x37";        // scenario 1: below the point before; the other two discs have 36 there
static const char kBernardSpeed[] = "\x03\x0F\x13\x17\x1A\x1C\x20\x25";     // starts one above what his promotion gives him ...
static const char kBernardDefense[] = "\x03\x0F\x17\x21\x29\x2F\x33\x3C";   // ... in the curve after this one, which tells it from the others
static bool bernard(uint32_t at) { return curve(at, kBernardSpeed) && curve(at - 8, kBernardDefense); }

// Weapon skill. X013 has just given an action's points, 1 to 5, to the one who acts, or to the one who struck back; the rest of what the
// player chose is added here, before X014 looks whether the next level is reached. A level a time is raised, and 80 points lie between
// two of them, so none is ever passed over. Before a promotion the game stops at 150, after it once 1000 is reached.
static void train(uint32_t acts, int times) {   // where X013 keeps who acts; the points (+12), whom it is done to (+20) and whether that one struck back (+29) follow
    auto ours = [](uint32_t who) { return who < 60 && (g_sf3_scenario > 2 || !ld8(sf3_at(0x06033BE0u) + who * 0xB0 + 0x97)); };      // 1 and 2: only whom the player moves
    uint32_t who = ld32(acts);
    if (!ours(who)) {
        if (g_sf3_scenario == 1 || !ld8(acts + 29) || !ours(who = ld32(acts + 20))) return;      // scenario 1 gives nothing for striking back
    }
    const uint32_t u = sf3_at(0x06033BE0u) + who * 0xB0;
    const int given = (int32_t)ld32(acts + 12), kind = item_get(ld16(u + AT_WORN)).kind, most = ld8(u + AT_CLASS) < 32 ? 150 : 1000;
    for (uint32_t s = u + AT_SKILL; s < u + AT_SKILL + 16; s += 4) {
        if (ld8(s) != kind) continue;
        const int now = ld16(s + 2);
        if (given > 0 && now < most) st16(s + 2, (uint32_t)std::min(now + given * (times - 1), most));
        return;
    }
}

bool tune_hook(SH2Context& c, uint32_t at) {
    const Tune& t = g_tune;
    uint32_t* r = c.r;
    if (at >= 0x06078000u && at < 0x06080000u) at -= 0x2B83Cu;               // X033 as X031
    switch (at) {
    case 0x060807F0u:           // the experience of an action. It is added to a byte that may hold 99, and one level a time is raised
        if (t.exp > 100 && (int32_t)r[1] > 0) r[1] = (uint32_t)std::max((int)r[1], std::min((int)r[1] * t.exp / 100, 99));
        if (t.skill > 1) train(r[8], t.skill);
        return true;
    case 0x060807A4u:           // the gold: the game's own limit for a battle's action
        if (t.gold > 100 && (int32_t)r[1] > 0) r[1] = (uint32_t)std::max((int)r[1], std::min((int)r[1] * t.gold / 100, 0x7FF4));
        return true;
    case 0x06086180u: r[6] *= (uint32_t)t.friends; return true;                         // points for healing or helping
    case 0x06086244u: r[6] = r[8] * (uint32_t)t.friends; return true;                   // ... for having attacked the same enemy
    case 0x06086078u: if (t.keep) r[6] = 0; return true;                                // 10 less after a failed roll
    case 0x0604CFE8u: case 0x0604D12Cu: if (t.growth) r[11] = 127; return true;         // a level's two rolls, 0 to 127 each
    case 0x0604CFEEu: case 0x0604D132u: if (t.growth) r[0] = 127; return true;
    case 0x0604CF08u: case 0x0604CF1Cu: if (t.fix && bernard(r[6])) r[1] = 0x0E; return true;
    case 0x0604CF9Eu: if (t.fix && curve(r[6], kGaroshHP)) r[2] = 0x79; if (t.fix && curve(r[6], kHaganeMP)) r[2] = 0x24; return true;    // the point as the end of levels 20 to 29,
    case 0x0604CFBEu: if (t.fix && curve(r[6], kGaroshHP)) r[1] = 0x79; if (t.fix && curve(r[6], kHaganeMP)) r[1] = 0x24; return true;    // and as the start of those after
    }
    return false;
}

// How strong the enemies are is kept in two flags. The game's own options (X018) write and read 0x11C as 1 and 0x11D as 2, so its names
// go standard, stronger, very strong, perverse; but X012, which sets a battle up and chooses what the enemies do, takes 0x11D as 1 and 0x11C as 2,
// and what the second name gives (attack +50%, defence +25%) is more than the third (attack +25%). This is so on all four discs. X012 asks
// for the two nowhere else, so it is given the other one of them: nothing is written, and what is kept means the same to everybody.
void tune_flag(SH2Context& c) {
    if (!g_tune.fix || (c.r[4] | 1) != 0x11D) return;
    const char* m = sh2_loaded_name(c.pr);
    if (m && !std::strcmp(m, "X012")) c.r[4] ^= 1;
}

// ---- the party ------------------------------------------------------------------------------------------------
// X002 stays in memory all through the game, and what follows it is what a save holds.
static const uint32_t kUnits = sf3_at(0x06033BE0u), kFlags = sf3_at(0x06030FA0u), kGold = sf3_at(0x06030C5Cu), kUnitSize = 0xB0, kEnemies = kFlags + 0x23;
static const int kUnitCount = g_sf3_scenario == 1 ? 21 : g_sf3_scenario == 2 ? 40 : 60;
static const int kGoldMost = 999999;
static uint32_t unit(int who) { return kUnits + (uint32_t)who * kUnitSize; }
int party_army(int who) { return ld8(kFlags + who / 2) >> (who & 1 ? 4 : 0) & 7; }

std::vector<int> party() {
    std::vector<int> v;
    const char* m = sh2_loaded_name(sf3_at(0x0602A084u));
    if (!m || std::strcmp(m, "X002")) return v;
    for (int k = 0; k < 3; ++k)                                              // the scenario's own hero's come first (4: the Premium Disc, all three armies)
        for (int i = 0, army = g_sf3_scenario > 3 ? k + 1 : (g_sf3_scenario + 2 - k) % 3 + 1; i < kUnitCount; ++i)
            if (party_army(i) == army && ld8(unit(i)) && ld16(unit(i) + 16) && ld8(unit(i) + 19)) v.push_back(i);
    return v;
}
// The battle's program says whether there is one (as in turn.cpp). +0x99: stands on the field, which the fallen do not and who stayed
// behind does not; sides 1 to 5 are the enemies', whom one of the heroes may be with for a battle.
std::vector<int> party_field() {
    std::vector<int> v;
    const char* m = sh2_name_at(0x06056000u);
    if (!m || std::strcmp(m, "X007")) return v;
    for (int i : party()) if (const int side = ld8(unit(i) + 0x97); ld8(unit(i) + 0x99) && ld16(unit(i) + AT_HP) && (side < 1 || side > 5)) v.push_back(i);
    return v;
}
std::wstring party_name(int who) {
    std::string s;
    for (int i = 0; i < 15; ++i) { char b = (char)ld8(unit(who) + i); if (!b) break; s += b; }
    return lang_name(s);
}

struct Field { int at, size, worn, lo, hi; };
static const Field kField[S_COUNT] = {{19, 1, 0, 1, 99}, {149, 1, 0, 0, 99}, {16, 2, 0, 1, 999}, {130, 2, 0, 1, 999}, {18, 1, 0, 0, 250}, {132, 1, 0, 0, 250},
                                      {20, 1, 133, 1, 250}, {21, 1, 134, 1, 250}, {22, 1, 135, 1, 250}, {23, 1, 136, 1, 9}, {24, 1, 137, 0, 9}};
static int get(uint32_t a, int size) { return (int)(size == 2 ? ld16(a) : ld8(a)); }
static void put(uint32_t a, int size, int v) { size == 2 ? st16(a, (uint32_t)v) : st8(a, (uint32_t)v); }
int party_get(int who, int stat) { return get(unit(who) + kField[stat].at, kField[stat].size); }
int party_worn(int who, int stat) {
    if (!kField[stat].worn) return -1;
    int v = get(unit(who) + kField[stat].worn, 1);
    return v == party_get(who, stat) ? -1 : v;
}
bool party_add(int who, int stat, int d) {
    const Field& f = kField[stat];
    uint32_t u = unit(who);
    int v = party_get(who, stat), hi = stat == S_HP ? party_get(who, S_HP_MAX) : stat == S_MP ? party_get(who, S_MP_MAX) : f.hi;
    // one already past an end, by the game's own doing, only comes back from there
    int to = std::clamp(v + d, std::min(v, f.lo), std::max(v, hi));
    if (f.worn) {                                                           // the game adds what is worn when it changes, so both numbers move
        int w = get(u + f.worn, 1);
        to = std::clamp(w + to - v, 0, 255) - w + v;
        if (to != v) put(u + f.worn, 1, w + to - v);
    }
    if (to == v) return false;
    put(u + f.at, f.size, to);
    if (stat == S_HP_MAX && party_get(who, S_HP) > to) put(u + kField[S_HP].at, 2, to);
    if (stat == S_MP_MAX && party_get(who, S_MP) > to) put(u + kField[S_MP].at, 1, to);
    return true;
}
int party_gold() { return (int)ld32(kGold); }
bool party_gold_add(int d) {
    int v = party_gold(), to = std::clamp(v + d, 0, std::max(v, kGoldMost));
    if (to == v) return false;
    st32(kGold, (uint32_t)to);
    return true;
}
int party_enemies() { return ld8(kEnemies) >> 4 & 3; }
void party_enemies_set(int v) { st8(kEnemies, (ld8(kEnemies) & ~0x30u) | (uint32_t)(v & 3) << 4); }

// ---- all of one of the party --------------------------------------------------------------------------------------
int  unit_get(int who, int at, int size) { return get(unit(who) + at, size); }
void unit_put(int who, int at, int size, int v) { put(unit(who) + at, size, v); }

// X002 begins with a table of jumps, the same on every disc: its routines and, in them, where its lists are.
enum Service { SV_WORK_OUT = 0x1B0, SV_FRIEND_ADD = 0x15C, SV_SPELL = 0x1D4, SV_ITEM = 0x1EC, SV_CAN_WEAR = 0x1F8 };
static uint32_t service(int of) { return sf3_at(0x0602A084u) - 0x84 + (uint32_t)of; }
static uint32_t list_of(int of) {                                            // the first address the routine loads
    uint32_t at = ld32(service(of) + 8);
    for (uint32_t a = at; a < at + 0x60; a += 2) if (uint32_t w = ld16(a); w >> 12 == 0xD) return ld32((a & ~3u) + 4 + (w & 0xFF) * 4);
    return 0;
}
// The game waits, so one of its routines can be run beside it, on a stack of its own that is put back.
static int run(int of, int a, int b = 0) {
    const uint32_t lo = 0x06003C00u, n = 0x400;
    static uint8_t keep[n];
    sh2_mem_read(lo, keep, n);
    SH2Context c{};
    c.r[4] = (uint32_t)a; c.r[5] = (uint32_t)b; c.r[15] = lo + n - 16;
    c.imask = 15; c.budget = 1 << 30; c.pr = 0xFFFFFFF0u;
    sh2_call(c, service(of));
    sh2_mem_write(lo, keep, n);
    return (int)c.r[0];
}

// The fourth spell is what a weapon teaches: the routine that adds up what is worn empties its place and then fills it, if the weapon
// has one. The player may choose one for whom it stays empty. It is kept in the two last bytes of the name's fifteen, which no name
// reaches (eight are the most), so it is in every save, and is put into the place again whenever that has been emptied. The game's menu
// begins at the first place even if that is empty, and would cast nothing at all: so there has to be one in it.
static void own_spell(int who) {
    const uint32_t u = unit(who);
    const int s = ld8(u + AT_OWN_SPELL), l = ld8(u + AT_OWN_SPELL + 1);
    if (!s || !ld8(u + AT_SPELL) || ld8(u + AT_SPELL + 6) || ld8(u + AT_OWN_SPELL - 1) || !ld8(u) || l < 1 || l > spell_levels(s)) return;
    st8(u + AT_SPELL + 7, (uint32_t)l);
    st8(u + AT_SPELL + 6, (uint32_t)s);
}
void unit_spells_keep() {
    bool any = false;
    for (int i = 0; i < kUnitCount && !any; ++i) any = ld8(unit(i) + AT_OWN_SPELL) && !ld8(unit(i) + AT_SPELL + 6);
    if (any) for (int i : party()) own_spell(i);
}
void unit_work_out(int who) { run(SV_WORK_OUT, who); own_spell(who); }
bool unit_worn_spell(int who, int& spell, int& level) {
    uint8_t keep[kUnitSize];
    sh2_mem_read(unit(who), keep, kUnitSize);
    run(SV_WORK_OUT, who);
    spell = unit_get(who, AT_SPELL + 6); level = unit_get(who, AT_SPELL + 7);
    sh2_mem_write(unit(who), keep, kUnitSize);
    return spell != 0;
}
void unit_own_spell(int who, int spell, int level) {
    unit_put(who, AT_OWN_SPELL, 1, spell);
    unit_put(who, AT_OWN_SPELL + 1, 1, spell ? level : 0);
    unit_work_out(who);
}
bool unit_can_wear(int who, int item) { return run(SV_CAN_WEAR, who, item) == 0; }

// Weapon skill: four of a kind, a level, and two bytes of points. X031 has where the levels begin and, for each character and
// class, 123 bytes with the four kinds and the three arts of each; it is not always in memory, so it is read from the disc.
static const int kSkill[4] = {0, 70, 150, 250};
int unit_skill_level(int points) { int l = 0; while (l < 3 && points >= kSkill[l + 1]) ++l; return l; }
int unit_skill_points(int level) { return kSkill[std::clamp(level, 0, 3)]; }
static const std::vector<uint8_t>& growth_table() {
    static std::vector<uint8_t> t;
    static bool read;
    if (read) return t;
    read = true;
    uint32_t at, size;
    if (!cdrom_find("X031.BIN", &at, &size)) return t;
    std::vector<uint8_t> f, raw(2352);
    for (uint32_t i = 0; i < (size + 2047) / 2048; ++i) { if (!cdrom_read_disc(at + i, raw.data())) return t; f.insert(f.end(), &raw[16], &raw[16] + 2048); }
    static const uint8_t mark[16] = {0, 0, 0, 70, 0, 0, 0, 150, 0, 0, 0, 250, 0, 0, 0x27, 0x0F};
    auto it = std::search(f.begin(), f.end(), std::begin(mark), std::end(mark));
    if (it != f.end()) t.assign(it + 16, f.end());
    return t;
}
void unit_skill_set(int who, int slot, int points) {
    int at = AT_SKILL + slot * 4, kind = unit_get(who, at), was = unit_get(who, at + 1), level = unit_skill_level(points);
    if (!kind) return;
    unit_put(who, at + 1, 1, level);
    unit_put(who, at + 2, 2, points);
    if (level == was) return;
    const std::vector<uint8_t>& t = growth_table();
    for (size_t r = 0; r + 123 <= t.size() && t[r] != 0xFF; r += 123) {
        if (t[r] != who || t[r + 1] != unit_get(who, AT_CLASS)) continue;
        for (int k = 0; k < 4; ++k) if (t[r + 115 + k] == kind)
            for (int l = 0; l < 3; ++l) unit_put(who, AT_ART + k * 3 + l, 1, l < level ? t[r + 78 + k * 3 + l] : 0);
        break;
    }
    unit_work_out(who);                         // the level with the weapon in hand adds to the attack
}

int item_count() { return g_sf3_scenario < 3 ? 256 : 300; }
Item item_get(int item) {
    uint32_t a = list_of(SV_ITEM) + (uint32_t)(item & 0x1FF) * 24;
    int kind = ld8(a + 2);
    return {kind, (int8_t)ld8(a + 6), kind >= 10 && kind < 0x7A, kind == 1 && (ld8(a + 3) & 0x20)};
}
int item_byte(int item, int at) { return ld8(list_of(SV_ITEM) + (uint32_t)(item & 0x1FF) * 24 + at); }
bool item_spell(int row, int skill, int& spell, int& level) {      // the routine that adds up has the list: five bytes each, the spell and its level by the skill's
    const uint32_t from = ld32(service(SV_WORK_OUT) + 8);
    for (uint32_t a = from; a < from + 0x300; a += 2) {
        if (ld16(a) != 0x4108 || ld16(a + 2) != 0x313C || ld16(a + 4) >> 12 != 0xD) continue;       // times 4, and once more
        const uint32_t r = ld32(((a + 4) & ~3u) + 4 + (ld16(a + 4) & 0xFF) * 4) + (uint32_t)row * 5;
        spell = ld8(r); level = ld8(r + 1 + std::clamp(skill, 0, 3));
        return spell && level;
    }
    return false;
}

// Curses. An item's mark (bit 0 of its fourth byte) is asked by whatever puts things on and takes them off, by the shops and the church; and
// the routine that adds up what is worn makes of it bit 0 of a character's +0xA6, for which X013 has every fourth action fail. Bit 7 there is
// from what holds a curse down. Where the player wants no curses the marks are taken off the list, which X002 keeps in memory, and put back
// when the choice is taken back; a quick save has the list in it, so this looks at every field. The enemies who wear such things (the 60
// before the party) stay as they were, or they would be the stronger for it.
static const short kCursed[] = {78, 79, 119, 125, 143, 148, 160, 174, 187, 200, 201, 290, 293};
bool item_cursed(int item) {
    if ((item == 125 && g_sf3_scenario > 1) || ((item == 200 || item > 255) && g_sf3_scenario < 3)) return false;
    return std::find(std::begin(kCursed), std::end(kCursed), item) != std::end(kCursed);
}
static uint32_t curse_worn(uint32_t u) {
    uint32_t v = 0;
    for (int s = 0; s < 2; ++s) if (const int i = ld16(u + AT_WORN + s * 2) & 0x1FF; i) {
        if (item_cursed(i)) v |= 1;
        for (int k = 14; k < 22; k += 2) if (item_byte(i, k) == 21) v |= 0x80;
    }
    return v;
}
void curses_keep() {
    static const uint32_t kState = 0xA6, kFoes = kUnits - 60 * kUnitSize;
    const char* m = sh2_loaded_name(sf3_at(0x0602A084u));
    if (!m || std::strcmp(m, "X002")) return;
    const uint32_t list = list_of(SV_ITEM), want = g_tune.uncurse ? 0 : 1;
    bool turned = false;
    for (int i : kCursed) if (item_cursed(i)) {
        const uint32_t a = list + (uint32_t)i * 24 + 3, v = ld8(a);
        if ((v & 1) != want && (v & ~3u) == 0x10) { st8(a, v ^ 1); turned = true; }
    }
    if (want && !turned) return;                    // as the original has it: nothing to do
    for (uint32_t u = kFoes; u < kUnits + 60 * kUnitSize; u += kUnitSize) {
        if (!ld8(u)) continue;
        const uint32_t v = ld8(u + kState), to = want || u < kUnits ? v | curse_worn(u) : v & ~1u;
        if (to != v) st8(u + kState, to);
    }
}
int spell_levels(int s) {                       // the last ones are summoned, or came with the later scenarios
    if (s < 1 || (s > 21 && s < 38) || s > 71 || (s > 41 && s < 52) || (s > 55 && s < 62) || s == 66 || s == 69) return 0;
    if (g_sf3_scenario < 2 && s > 41) return 0;
    if (g_sf3_scenario < 3 && s > 55) return 0;
    int n = 0;
    for (uint32_t a = list_of(SV_SPELL) + (uint32_t)s * 20 + 4; n < 4 && ld32(a) != 0x00010000u; a += 4) ++n;
    return n;
}

// Friendship: a byte for every two of the party
static uint32_t between(int a, int b) { if (a < b) std::swap(a, b); return list_of(SV_FRIEND_ADD) + (uint32_t)(a * (a - 1) / 2 + b); }
int friend_get(int a, int b) { return (int8_t)ld8(between(a, b)); }
void friend_set(int a, int b, int v) { st8(between(a, b), (uint32_t)v); }
int friend_step(int v) { return v >= 45 ? 4 : v >= 30 ? 3 : v >= 20 ? 2 : v >= 10 ? 1 : 0; }
void party_gold_set(int v) { st32(kGold, (uint32_t)std::clamp(v, 0, kGoldMost)); }

std::vector<uint8_t> party_copy() {
    std::vector<uint8_t> b(kUnitCount * kUnitSize + kUnitCount * (kUnitCount - 1) / 2 + 4);
    sh2_mem_read(kUnits, &b[0], kUnitCount * kUnitSize);
    sh2_mem_read(list_of(SV_FRIEND_ADD), &b[kUnitCount * kUnitSize], kUnitCount * (kUnitCount - 1) / 2);
    sh2_mem_read(kGold, &b[b.size() - 4], 4);
    return b;
}
void party_restore(const std::vector<uint8_t>& b) {
    sh2_mem_write(kUnits, &b[0], kUnitCount * kUnitSize);
    sh2_mem_write(list_of(SV_FRIEND_ADD), &b[kUnitCount * kUnitSize], kUnitCount * (kUnitCount - 1) / 2);
    sh2_mem_write(kGold, &b[b.size() - 4], 4);
}

std::wstring game_name(int of, int n) {         // the number of the message of each list's number 0
    static const uint32_t from[4][5] = {{0x348, 0x314, 0x4D5, 0x19A, 0x6EB}, {0x4FB, 0x4BE, 0x6B9, 0x19F, 0x782}, {0x51C, 0x4D2, 0x71B, 0x19F, 0x81B}, {0x40D, 0x3C0, 0x60C, 0x19F, 0x70C}};
    const uint32_t first = from[g_sf3_scenario - 1][of];
    if (g_ui) {
        static std::map<uint32_t, std::wstring> had;
        if (const auto at = had.find(first + n); at != had.end()) return at->second;
        std::wstring s = disc_message(first + n);
        if (s.find_first_not_of(L'?') == s.npos || s == L"未設定" || s == L"未定義" || s == L"Reserve") s.clear();
        return had[first + n] = s;
    }
    std::wstring s = lang_message(first + (uint32_t)n);
    return s == L"？" || s == L"？？？" || s == L"未設定" || s == L"未定義" || s == L"Reserve" ? L"" : s;
}
