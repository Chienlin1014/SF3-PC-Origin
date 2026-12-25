// SF3-PC-Origin - the menu's pages for the game's numbers. The window draws them; this is what they hold.
#pragma once
#include <string>
enum TuneRow { T_EXP, T_GOLD, T_FRIENDS, T_SKILL, T_KEEP, T_GROWTH, T_FIX, T_BLOOD, T_ENEMIES, T_MONEY, T_UNITS, T_RESET, T_BACKUPS, T_BACK, T_ROWS };
enum UnitRow { U_WHO, U_FIRST, U_HEAL = U_FIRST + 11, U_BACK, U_ROWS };
const wchar_t* tune_name(int row);
std::wstring tune_value(int row);
void tune_change(int row, int d, int fast);         // fast: how long the button has been held, 0 to 2
const wchar_t* unit_name(int row);
std::wstring unit_value(int row);
void unit_change(int row, int d, int fast);
void unit_open();                                   // starts at the first of the party
bool tune_ready();                                  // a game is going on, and it waits for the menu
std::wstring tune_foot(int row);                    // what the row does, for the bottom line
std::string backup_dir();
bool tune_backup();                                 // copies the saves; false: it could not, and nothing may be changed
extern void osd(const std::wstring& s);             // window.cpp: a short message
// The game's side, while it waits for the menu: the menu may use its memory between these two (window.cpp).
bool game_hold();
void game_release();
