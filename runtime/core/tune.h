// SF3-PC-Origin - the game's numbers: the rates and corrections a player can choose, and the party in memory.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct SH2Context;
struct Tune {                   // as the disc has it; the window takes the player's choice from settings.ini
    int exp = 100, gold = 100;  // percent of what an action in battle gives
    int friends = 1;            // times the points two allies get for helping each other
    int skill = 1;              // times the points an action in battle gives to the skill with the weapon
    int keep = 0;               // 1: a failed roll at the highest friendship takes nothing away
    int growth = 0;             // 1: a level gives the most the original could roll
    int uncurse = 0;            // 1: cursed weapons and accessories do the party no harm
    int blood = 0;              // 1: scenario 2's temple battle asks whether the Blood Rain force are enemies (blood.cpp)
    int fix = 0;                // 1: the wrong numbers in Garosh's and Bernard's growth are put right, and the order of the enemies' strengths
};
extern Tune g_tune;
bool tune_set(const std::string& list);         // "exp=200,growth=1"; false: something in it is unknown
std::string tune_text();                        // the same, of all there is
bool tune_hook(SH2Context& c, uint32_t at);
void tune_flag(SH2Context& c);                  // a program asks whether the flag in r4 is set
bool blood_enter(SH2Context& c, uint32_t at);   // blood.cpp: before the instruction, as sh2_enter
bool blood_hook(SH2Context& c, uint32_t at);    // after it, as sh2_hook
bool blood_step(SH2Context& c);                 // true: c.pc was one of our own places, and is not now
std::vector<uint8_t> first_program();           // voice.cpp: 1ST.BIN of the disc
struct LoaderPlaces { uint32_t entry, begin, back, out, stop; };        // loader.cpp: the game's routine that reads its files on; where it has the next one begun, returns from that, and has nothing to do; its word for "read nothing more"
LoaderPlaces loader_places();
bool loader_waits(SH2Context& c, const LoaderPlaces& p);        // at entry and begin: not now
uint32_t voice_clears();                        // voice.cpp: where the game clears the table of what runs each field
bool voice_end(SH2Context& c);                  // there: a voice still speaking is stopped first
bool voice_step(SH2Context& c);                 // as blood_step
void blood_load(const std::string& path);       // what converter/blood.py made
int  blood_talk(uint32_t msg);                  // which of our lines a message's number stands for, or -1
extern const char* const kBloodTalk[2][9];      // in Chinese and in Japanese

// The party as the game keeps it, which is what it saves. Only while the game does not run.
enum Stat { S_LEVEL, S_EXP, S_HP_MAX, S_HP, S_MP_MAX, S_MP, S_ATTACK, S_DEFENSE, S_SPEED, S_MOVE, S_LUCK, S_COUNT };
std::vector<int> party();                       // who has joined, army by army; empty: no game is going on
std::vector<int> party_field();                 // those of them who stand on the field of a battle; empty also outside of one
int  party_army(int who);                       // 1 to 3
std::wstring party_name(int who);
int  party_get(int who, int stat);              // without what is worn
int  party_worn(int who, int stat);             // with it; -1: nothing worn changes this one
bool party_add(int who, int stat, int d);       // false: it is at its end
int  party_gold();
bool party_gold_add(int d);
int  party_enemies();                           // how strong they are, 0 to 3: the game's own setting
void party_enemies_set(int v);

// All of one of the party, for the window that edits it (host/party_window.cpp). Places are bytes of the 176 a character has.
enum UnitAt { AT_GENDER = 15, AT_HP_MAX = 16, AT_MP_MAX = 18, AT_LEVEL = 19, AT_ATTACK = 20, AT_DEFENSE, AT_SPEED, AT_MOVE, AT_LUCK, AT_HP_BACK = 26, AT_MP_BACK, AT_RESIST = 28,
              AT_OWN_SPELL = 13, AT_SPELL = 36, AT_WORN = 44, AT_CARRY = 48, AT_ART = 56, AT_SKILL = 98, AT_CLASS = 120, AT_LOST = 121, AT_KILLS = 122, AT_HP = 130, AT_MP = 132,
              AT_W_ATTACK = 133, AT_W_LUCK = 137, AT_W_HP_BACK = 139, AT_W_MP_BACK, AT_W_RESIST = 141, AT_EXP = 149, AT_CRITICAL = 170, AT_COUNTER = 171 };
const int kItemBroken = 0x4000, kSkillMost = 9999;
int  unit_get(int who, int at, int size = 1);
void unit_put(int who, int at, int size, int v);
void unit_work_out(int who);                    // what is worn, added by the game's own routine
bool unit_worn_spell(int who, int& spell, int& level);  // the fourth spell, which what is worn gives; false: it gives none
void unit_own_spell(int who, int spell, int level);     // one of the player's choice for that place (0: none), there while nothing worn gives one
void unit_spells_keep();                        // each field: the game's routine empties the place whenever it adds up what is worn
void curses_keep();                             // each field: the marks of the cursed things, by the player's choice
bool item_cursed(int item);                     // as the disc has it, whatever the choice
bool unit_can_wear(int who, int item);          // by the game's own rule: the kinds of weapon, the class, the rank
int  unit_skill_level(int points);              // 0 to 3
int  unit_skill_points(int level);              // where it begins
void unit_skill_set(int who, int slot, int points);     // with the arts its level teaches
struct Item { int kind, attack; bool weapon, key; };    // kind 0: none of the game's
int  item_count();
Item item_get(int item);
int  item_byte(int item, int at);               // of its 24: 3 marks (1 cursed, 2 can be used), 5 range, 6 attack, 7 defence, 9 strength of spells, 10 and 12 against whom,
                                                // 14 to 21 what else it gives, 22 the spell it is used for
bool item_spell(int row, int skill, int& spell, int& level);    // what is learned with it, by the level of the skill with it
int  spell_levels(int spell);                   // 0: not for the party
int  friend_get(int a, int b);
void friend_set(int a, int b, int v);
const int kFriendMost = 45;                     // the highest of its four steps begins here
int  friend_step(int v);                        // 0 to 4
void party_gold_set(int v);
std::vector<uint8_t> party_copy();              // everybody, their friendship and the gold, to put back
void party_restore(const std::vector<uint8_t>& b);
enum NameOf { N_ITEM, N_SPELL, N_ART, N_CLASS, N_WEAPON };
std::wstring game_name(int of, int n);          // in the language of our windows; empty: it has none
