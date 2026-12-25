// SF3-PC-Origin - a battle of our own inside one of the game's. In scenario 2's temple (X1BTL218) the six of the Blood Rain
// force strike at everyone and take no damage. Here their leader asks, once the battle has begun, whether they are to be
// enemies. "No" leaves everything as the disc has it. "Yes" makes them what they are in scenario 3, with strength made for
// this battle: they can be beaten, cast, leave something rare, and speak when they withdraw.
//
// The talk is a routine of ours the game's own code returns into: its places are addresses where a Saturn has nothing
// (kStep), so a state file made in the middle of it goes on from there. What was chosen is in the battle's flags, which are
// part of the game's memory and so of its saves.
#include "saturn/sh2.h"
#include "saturn.h"
#include "sf3.h"
#include "tune.h"
#include "text.h"
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static const uint32_t kStep = 0x03100000u;
enum { FIRST = 0x80, SIX = 6, KING = FIRST + 2 };                               // their places among the units; the leader's
enum { FLAG_ASKED = 0x2C8, FLAG_FOES = 0x2C9, FLAG_SAID = 0x2CA, FLAG_ANGRY = 0x202 };     // the last one is the scene's: they have already turned on the player
enum { TALK_ASK = 0x7F00, TALK_YES, TALK_NO, TALK_GONE };                       // numbers no message of the disc has
enum { RING = 0xC4 };
const char* const kBloodTalk[2][3 + SIX] = {{
    "看來你們不服氣啊，{11:15}軍。{3}想在這裡與我們血雨部隊為敵嗎？{1E}",
    "有意思……{5}{3}那就讓你們見識一下，{3}血雨部隊真正的實力！{2}",
    "哼，算你們識相。{5}{3}別妨礙我們的任務，{3}否則格殺勿論。{2}",
    "神……竟然捨棄了我嗎……{5}{3}暫時撤退……{2}",
    "可惡……{5}這筆帳，{3}我一定會討回來的！{2}",
    "竟然能把我逼到這種地步……{5}{3}這枚戒指就留給你們，{3}下次絕不留情。{2}",
    "唔……任務失敗……{5}{3}先行撤離戰線。{2}",
    "呵……{5}真是漂亮的一擊。{3}這對羽翼就送給你們，{5}後會有期。{2}",
    "連我都擋不住……{5}{3}你們……{5}很強。{2}"}, {
    "不服そうだな {11:15}軍・・・{3}我らレインブラッドと戦うつもりか?{1E}",
    "面白い・・・{5}{3}ならば見せてやろう{3}レインブラッドの 真の力を!{2}",
    "ふん {5}賢明な判断だ・・・{5}{3}我らの任務の邪魔をするな{3}さもなくば 命はないと思え。{2}",
    "神よ・・・我を見捨てたもうか・・・{5}{3}ここは退くとしよう。{2}",
    "おのれ・・・{5}この借りは{3}必ず返させてもらう!{2}",
    "ここまで追い詰められるとは・・・{5}{3}この指輪は くれてやろう{3}だが 次は容赦せぬぞ。{2}",
    "くっ・・・任務は失敗か・・・{5}{3}戦線を離脱する。{2}",
    "フッ・・・{5}見事な一撃だ{3}この翼は くれてやる{5} また会おう。{2}",
    "この私が 止められぬとは・・・{5}{3}お前たち・・・{5}強いな。{2}"}};
int blood_talk(uint32_t msg) { return msg >= TALK_ASK && msg < TALK_ASK + 3 + SIX ? (int)(msg - TALK_ASK) : -1; }

struct Foe {
    uint8_t mp, level, attack, defense, speed;      // with the weapon in hand
    uint16_t hp, weapon, leaves;
    uint8_t spells[6], arts[4], ways[7];            // a spell and its level; the special attacks; how it goes about them (+50, +54 to +59)
};
static const Foe kFoes[SIX] = {
    {80, 36, 54, 30, 28, 170, 0x37, 0x75, {4, 2, 0x29, 1, 0x0D, 1}, {}, {0x46, 0, 1, 1, 1, 5, 5}},            // the bishop: Shiva's sword
    {70, 36, 55, 31, 27, 170, 0x99, 0x99, {1, 2}, {0x4A, 0x4A, 0xB0, 0xB0}, {0x4A, 0, 1, 0, 1, 0, 1}},        // the queen: the saint's hammer
    {0, 38, 60, 34, 32, 250, 0x75, RING, {}, {0xB5, 0xB6, 0xB6, 2}, {}},                                      // the king: the ring they all wear
    {0, 36, 55, 31, 24, 170, 0x87, 0x87, {}, {0x34, 0x34, 0x36, 0}, {}},                                      // the soldier: the silver spear
    {70, 38, 56, 32, 30, 200, 0x31, 0xD6, {1, 2}, {}, {0, 1, 0, 1, 0, 1, 0}},                                 // the knight: Zero Wing
    {0, 36, 57, 35, 22, 220, 0x91, 0x91, {}, {0x3F, 0x3F, 2, 2}, {}}};                                        // the castle: the titan's axe

// Their look in scenario 3, if converter/blood.py has made it from the player's discs. The figures on the map go behind the
// battle's own file of figures, where the memory is free; the models for the fights are larger than this disc's, so those files are given
// room, whether there is another look or not: the game keeps the disc's directory in its memory, and a state file with it.
static const uint32_t kFigures = 0x00210000u, kShown = 0x06041000u, kModelRoom[SIX] = {88064, 86016, 77824, 96256, 81920, 86016};
static std::vector<uint8_t> g_models[SIX], g_figures;
static uint32_t g_figures_at, g_figure[SIX][3];                                 // number, frames, animations
void blood_load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<uint8_t> d(std::istreambuf_iterator<char>(in), {});
    size_t o = 8;
    auto word = [&] { uint32_t v = 0; if (o + 4 <= d.size()) std::memcpy(&v, &d[o], 4); o += 4; return v; };
    if (d.size() < 8 || std::memcmp(&d[0], "SF3BLOOD", 8)) return;
    std::vector<uint8_t> m[SIX];
    for (int i = 0; i < SIX; ++i) {
        const uint32_t n = word();
        if (n > kModelRoom[i] || o + n > d.size()) return;
        m[i].assign(&d[o], &d[o] + n); o += n;
    }
    g_figures_at = word();
    const uint32_t n = word();
    for (auto& f : g_figure) for (uint32_t& v : f) v = word();
    if (o + n != d.size() || n > 0x18000 || g_figures_at != 0x00252000u) return;
    g_figures.assign(d.begin() + o, d.end());
    for (int i = 0; i < SIX; ++i) g_models[i] = std::move(m[i]);
}

static uint32_t flag_at(int f) { return sf3_at(0x06030FA0u) + (uint32_t)f / 8; }
static bool flag(int f) { return ld8(flag_at(f)) >> (f & 7) & 1; }
static void flag_set(int f, bool on) { uint32_t v = ld8(flag_at(f)), b = 1u << (f & 7); st8(flag_at(f), on ? v | b : v & ~b); }
static uint32_t foe(int i) { return 0x0602B120u + (uint32_t)(FIRST + i) * 0xB0u; }
static bool here() { const char* m = g_sf3_scenario == 2 ? sh2_loaded_name(0x0605E000u) : nullptr; return m && std::string(m) == "X1BTL218"; }
static bool one_of_them(uint32_t who) { return who >= FIRST && who < FIRST + SIX; }
static bool foes() { return g_sf3_scenario == 2 && flag(FLAG_FOES) && here(); }

bool cdrom_give_room(const char* path, uint32_t size, std::vector<uint8_t> other, bool (*when)());      // cdrom.cpp
void blood_disc() {
    if (g_sf3_scenario != 2) return;
    for (int i = 0; i < SIX; ++i) cdrom_give_room(("/X8PC" + std::to_string(872 + i) + ".BIN").c_str(), kModelRoom[i], g_models[i], foes);
}
static void dress() {                               // the figures; again when a battle that was broken off is gone on with
    if (g_figures.empty()) return;
    uint32_t head[SIX] = {};
    for (uint32_t a = kFigures; a < kFigures + 24 * 64 && ld16(a) != 0xFFFF; a += 24)
        for (int i = 0; i < SIX; ++i) if (ld16(a) == g_figure[i][0]) head[i] = a;
    for (uint32_t h : head) if (!h) return;
    if (ld32(head[0] + 16) == g_figure[0][1]) return;                // done
    for (uint32_t a = 0; a < g_figures.size(); a += 4) if (ld32(g_figures_at + a)) return;
    for (uint32_t a = 0; a < g_figures.size(); ++a) st8(g_figures_at + a, g_figures[a]);
    for (int i = 0; i < SIX; ++i) {
        const uint32_t frames = ld32(head[i] + 16), moves = ld32(head[i] + 20);
        st32(head[i] + 16, g_figure[i][1]); st32(head[i] + 20, g_figure[i][2]);
        for (uint32_t a = kShown; a < kShown + 0x1000; a += 4) {                // those that stand on the map now
            if (ld32(a) != moves || ld32(a + 4) != frames) continue;
            for (int m = 0; m < 2; ++m) if (ld32(a - 8) == ld32(moves + 4 * m)) { st32(a - 8, ld32(g_figure[i][2] + 4 * m)); break; }
            st32(a, g_figure[i][2]); st32(a + 4, g_figure[i][1]);
        }
    }
}

static void turn_on_them() {
    for (int i = 0; i < SIX; ++i) {
        const Foe& f = kFoes[i];
        const uint32_t u = foe(i);
        if (ld8(u + 0x78) != 0xACu + (uint32_t)i) continue;
        st16(u + 0x10, f.hp); st16(u + 0x82, f.hp);
        st8(u + 0x12, f.mp); st8(u + 0x84, f.mp);
        st8(u + 0x13, f.level);
        st8(u + 0x14, (uint32_t)(f.attack - item_get(f.weapon).attack)); st8(u + 0x15, f.defense); st8(u + 0x16, f.speed);
        for (int k = 0; k < 6; ++k) st8(u + 0x24 + k, f.spells[k]);
        st16(u + 0x2C, f.weapon); st16(u + 0x2E, RING);
        for (int k = 0; k < 4; ++k) st8(u + 0x38 + k, f.arts[k]);
        st16(u + 0x30, f.leaves); st16(u + 0x4A, f.leaves);        // carried, and left behind
        st8(u + 0x50, f.ways[0]);
        for (int k = 0; k < 6; ++k) st8(u + 0x54 + k, f.ways[1 + k]);
        unit_work_out(FIRST + i);                   // what follows from these, by the game's own routine
    }
    flag_set(FLAG_FOES, true);
    dress();
    flag_set(FLAG_ANGRY, true);                     // its two lines for that moment are not to come any more
}

// The scene's services, and the two of X002 around every talk in a battle
enum : uint32_t { SAY = 0x060700E4u, ASK = 0x060700D8u, ANSWER = 0x060703A8u, TALK_BEGIN = 0x0602A330u, TALK_END = 0x0602A33Cu, TALK_ABOUT = 0x060239C0u + 0x14 };
enum Step { BEGUN = 1, ASKED, ANSWERED, REPLIED, ASK_BACK, GONE_SAY, GONE_END, GONE_BACK };
static const uint32_t kBegun = 0x0605E8CCu, kAfterAction = 0x0605EC64u;           // where the two talks step in, and go on
static bool call(SH2Context& c, uint32_t to, Step then, uint32_t a = 0, uint32_t b = 0) {
    c.r[4] = a; c.r[5] = b; c.pr = kStep + (uint32_t)then * 4; c.pc = to;
    return true;
}
static bool say(SH2Context& c, uint32_t how, int msg, uint32_t who, Step then) { st32(TALK_ABOUT, (uint32_t)msg); return call(c, how, then, who, 0x80); }
static int gone() {                                 // one that has fallen and has not said so
    for (int i = 0; i < SIX; ++i) if ((int16_t)ld16(foe(i) + 0x82) <= 0 && !flag(FLAG_SAID + i)) return i;
    return -1;
}

// The soldier, the knight and the castle have orders to hold the hall upstairs, and nobody can climb to them there. Once those
// before them have fallen, the next one's order becomes the king's last: after the hero. One at a time, as the party is tired.
static void set_off() {
    const uint32_t places = 0x06063466u;            // the battle's list of who stands where, 52 bytes each; four orders from +35 on: whom or where, how, how keenly
    for (int i = 0; i < SIX; ++i) {
        if ((int16_t)ld16(foe(i) + 0x82) <= 0) continue;
        const uint32_t p = places + 52 * (uint32_t)i;
        if (i > KING - FIRST && ld16(p) == 0xACu + (uint32_t)i) { st8(p + 38, 0x01); st8(p + 39, 0xF0); st8(p + 40, 0); }
        return;
    }
}

bool blood_enter(SH2Context& c, uint32_t at) {      // before the instruction at `at`
    switch (at) {
    case 0x0B000001u:                               // someone's turn is about to begin: the first time, that is the battle's beginning
        if (foes()) { dress(); set_off(); }
        if (flag(FLAG_ASKED)) return false;
        flag_set(FLAG_ASKED, true);
        if (!g_tune.blood || !lang_there() || ld8(foe(KING - FIRST) + 0x78) != 0xAEu) return false;
        return call(c, TALK_BEGIN, BEGUN);
    case 0x0B000002u:                               // someone has acted
        return foes() && gone() >= 0 && call(c, TALK_BEGIN, GONE_SAY);
    }
    return false;
}
bool blood_step(SH2Context& c) {                    // the game has come back to one of our places
    if (c.pc < kStep || c.pc >= kStep + 0x100) return false;
    switch ((c.pc - kStep) / 4) {
    case BEGUN: return say(c, ASK, TALK_ASK, KING, ASKED);
    case ASKED: return call(c, ANSWER, ANSWERED, 20, 0);
    case ANSWERED: {
        const bool yes = c.r[0] == 0;
        if (yes) turn_on_them();
        return say(c, SAY, yes ? TALK_YES : TALK_NO, KING, REPLIED);
    }
    case REPLIED: return call(c, TALK_END, ASK_BACK);
    case ASK_BACK: c.pc = kBegun; return true;
    case GONE_SAY: {
        const int i = gone();
        if (i < 0) return call(c, TALK_END, GONE_BACK);
        flag_set(FLAG_SAID + i, true);
        return say(c, SAY, TALK_GONE + i, FIRST + (uint32_t)i, GONE_SAY);
    }
    case GONE_BACK: c.pc = kAfterAction; return true;
    }
    return false;
}

// Only the player's side can hurt them: against anyone else they stay as the disc has them, or an enemy could strike the last
// blow and what they leave would be lost. X013 keeps the one who acts and the first of those it is done to.
static bool players_blow() {
    const uint32_t from = ld32(0x06087E84u), to = ld32(0x06087E98u);
    return from < FIRST || (one_of_them(from) && to < FIRST);       // or what the player's side gives back
}

bool blood_hook(SH2Context& c, uint32_t at) {       // after the instruction at `at`
    uint32_t* r = c.r;
    switch (at) {
    case 0x0B000020u: case 0x0B000021u: case 0x0B000022u: case 0x0B000023u: case 0x0B000024u: case 0x0B000025u:
                                                    // X014 compares a model's number with each of the six, who then take no damage
        if (foes() && players_blow()) r[1] = 0;
        return true;
    // What one leaves, in X013 (r13: who has fallen). Whoever of the player's side strikes the last blow, it is left
    case 0x0B000011u: case 0x0B000012u: case 0x0B000014u:
        if (!one_of_them(r[13]) || !foes()) return true;
        if (at == 0x0B000014u) r[1] = 0;            // 1: the computer plays the one who struck, and the disc gives nothing
        if (at == 0x0B000011u) r[1] = 0;            // what this action has left already: one at most
        if (at == 0x0B000012u) r[4] = 1;            // one in so many
        return true;
    case 0x0B000013u:                               // the chance to strike back: r0 the unit, r1 what it brings to it. The ring says 80,
        if (ld16(r[0] + 0x2E) != RING) return true;  // which the disc's program leaves out; so much would be too good for the player
        if (r[0] - sf3_at(0x06033BE0u) < 60 * 0xB0u) r[1] += 20;                 // one of the party
        else if (foes() && r[0] - foe(0) < SIX * 0xB0u) r[1] += 80;
        return true;
    }
    return false;
}
