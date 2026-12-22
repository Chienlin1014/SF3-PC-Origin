// SF3-PC-Origin - the game's numbers. The rates and corrections change registers after instructions of the game's own
// (tune_hook, from sh2_hook), so its programs stay as they are and every choice can be taken back at any time.
//
// X013 works out what an action in battle gives; X031 raises a level in battle and X033 outside of one, with the
// same routine 0x2B83C further on.
#include "saturn/sh2.h"
#include "sf3.h"
#include "tune.h"
#include "text.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>

Tune g_tune;
static const struct { const char* name; int Tune::*v; int lo, hi; } all[] = {{"exp", &Tune::exp, 100, 300}, {"gold", &Tune::gold, 100, 300},
    {"friends", &Tune::friends, 1, 3}, {"keep", &Tune::keep, 0, 1}, {"growth", &Tune::growth, 0, 1}, {"fix", &Tune::fix, 0, 1}};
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

bool tune_hook(SH2Context& c, uint32_t at) {
    const Tune& t = g_tune;
    uint32_t* r = c.r;
    if (at >= 0x06078000u && at < 0x06080000u) at -= 0x2B83Cu;               // X033 as X031
    switch (at) {
    case 0x060807F0u:           // the experience of an action. It is added to a byte that may hold 99, and one level a time is raised
        if (t.exp > 100 && (int32_t)r[1] > 0) r[1] = (uint32_t)std::max((int)r[1], std::min((int)r[1] * t.exp / 100, 99));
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
