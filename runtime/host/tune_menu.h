// SF3-PC-Origin - the menu's pages for the game's numbers. The window draws them; this is what they hold.
#pragma once
#include <string>
enum TuneRow { T_EXP, T_GOLD, T_FRIENDS, T_SKILL, T_KEEP, T_GROWTH, T_FIX, T_CURSE, T_BLOOD, T_ENEMIES, T_MONEY, T_UNITS, T_FIELD, T_RESET, T_BACKUPS, T_ROWS };
enum UnitRow { U_WHO, U_FIRST, U_HEAL = U_FIRST + 11, U_BACK, U_ROWS };
struct Choice {                                     // what a row of a page stands at
    int at = -1, n = 0;                             // which one of how many; -1: a number, or nothing to choose
    std::wstring text;
    bool original = false, changed = false;         // as the disc has it; not so, which the numbers' page shows in gold
    const wchar_t* off = nullptr;                   // why it can do nothing now
};
const wchar_t* tune_name(int row);
Choice tune_state(int row);
std::wstring tune_choice(int row, int i);           // what its i-th choice is called
void tune_change(int row, int d, int fast);         // fast: how long the button has been held, 0 to 2
const wchar_t* unit_name(int row);
Choice unit_state(int row);
void unit_change(int row, int d, int fast);
void unit_open();                                   // starts at the first of the party
bool field_there();                                 // a battle is going on, with some of the party on its field
int  field_exp();                                   // gives all of them 99 points, one short of a level; how many they are. The caller holds the game
std::wstring field_exp_said(int n);                 // what to tell the player of it
bool tune_ready();                                  // a game is going on, and it waits for the menu
std::wstring tune_about(int row);                   // what the row does, for the bottom of the page
std::string backup_dir();
bool tune_backup();                                 // copies the saves; false: it could not, and nothing may be changed
extern void osd(const std::wstring& s);             // window.cpp: a short message
// The game's side, while it waits for the menu: the menu may use its memory between these two (window.cpp).
bool game_hold();
void game_release();
