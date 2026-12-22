// SF3-PC-Origin - the game's numbers: the rates and corrections a player can choose, and the party in memory.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct SH2Context;
struct Tune {                   // as the disc has it; the window takes the player's choice from settings.ini
    int exp = 100, gold = 100;  // percent of what an action in battle gives
    int friends = 1;            // times the points two allies get for helping each other
    int keep = 0;               // 1: a failed roll at the highest friendship takes nothing away
    int growth = 0;             // 1: a level gives the most the original could roll
    int fix = 0;                // 1: the wrong numbers in Garosh's and Bernard's growth are put right
};
extern Tune g_tune;
bool tune_set(const std::string& list);         // "exp=200,growth=1"; false: something in it is unknown
std::string tune_text();                        // the same, of all there is
bool tune_hook(SH2Context& c, uint32_t at);

// The party as the game keeps it, which is what it saves. Only while the game does not run.
enum Stat { S_LEVEL, S_EXP, S_HP_MAX, S_HP, S_MP_MAX, S_MP, S_ATTACK, S_DEFENSE, S_SPEED, S_MOVE, S_LUCK, S_COUNT };
std::vector<int> party();                       // who has joined, army by army; empty: no game is going on
int  party_army(int who);                       // 1 to 3
std::wstring party_name(int who);
int  party_get(int who, int stat);              // without what is worn
int  party_worn(int who, int stat);             // with it; -1: nothing worn changes this one
bool party_add(int who, int stat, int d);       // false: it is at its end
int  party_gold();
bool party_gold_add(int d);
int  party_enemies();                           // how strong they are, 0 to 3: the game's own setting
void party_enemies_set(int v);
