// SF3-PC-Origin - the player's settings, kept in settings.ini beside the program.
#pragma once
#include <cstdint>
#include <string>

enum Action {
    ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT, ACT_A, ACT_B, ACT_C, ACT_X, ACT_Y, ACT_Z, ACT_L, ACT_R, ACT_START,
    ACT_SPEED, ACT_MENU, ACT_FULLSCREEN, ACT_SHOT, ACT_QSAVE, ACT_QLOAD, ACT_COUNT
};
enum PadCode {      // an Xbox controller's inputs; the first 16 are XInput's button bits
    PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_START, PAD_BACK, PAD_L3, PAD_R3, PAD_LB, PAD_RB, PAD_A = 12, PAD_B, PAD_X, PAD_Y,
    PAD_LT, PAD_RT, PAD_LS_UP, PAD_LS_DOWN, PAD_LS_LEFT, PAD_LS_RIGHT, PAD_RS_UP, PAD_RS_DOWN, PAD_RS_LEFT, PAD_RS_RIGHT, PAD_COUNT
};
const int kBinds = 2;               // inputs an action can have on each device
struct Config {
    std::string disc;
    std::string discs[4];           // of the scenarios, when one program is for all of them (runtime/native)
    int speed = 100;                // percent, 100-300: what the speed button switches to
    bool speed_on = false;
    int enemy_speed = 100;          // percent, 100-300: at least this while an enemy has its turn; 100 off
    int volume = 80;                // percent
    bool fullscreen = false;
    int window = 3;                 // times 240 lines
    int detail = 0;                 // the picture's dots drawn finer, times; 0 as fine as the window
    int wide = 1;                   // 16:9, the scene going on at both sides; 0 the original 4:3
    int water = 1;                  // the water correction
    int smooth = 1;                 // fewer pauses: the CPU quicker than the Saturn's in the game's own scenes
    int faces = 1;                  // scenario 3's redrawn portraits, when they have been made from the Premium Disc
    int lang = 1;                   // the text: 0 the disc's, 1 the translation
    int ui = 0;                     // our own windows: 0 Chinese, 1 Japanese (ui.h): Japanese only once the player has chosen it
    std::string font = "Microsoft JhengHei";      // of the translation; empty: pixel characters like the original's
    int bold = 0;                   // that font a little heavier
    int filter = 1;                 // 0 sharp dots, 1 smooth
    int update_check = 1;           // look for a newer version when the first window opens
    std::string update_skip;        // the version the player does not want to hear about
    int deadzone = 30;              // percent of a stick's way
    int key[ACT_COUNT][kBinds];     // virtual-key codes, 0 none
    int pad[ACT_COUNT][kBinds];     // PadCode, -1 none
    Config() { default_keys(); }
    void default_keys();
};
extern Config g_conf;
extern const char* const kActionId[ACT_COUNT];
extern const wchar_t* const kActionName[ACT_COUNT];
const wchar_t* pad_name(int code);
std::wstring key_name(int vk);
std::string exe_dir();              // with a slash at its end
void config_load();
void config_save();
// One input drives one action on a device: it leaves the action that had it.
void config_bind(bool pad, int action, int slot, int code);
