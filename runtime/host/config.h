// SF3-PC-Origin - the player's settings, kept in settings.ini beside the program.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

enum Action {
    ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT, ACT_A, ACT_B, ACT_C, ACT_X, ACT_Y, ACT_Z, ACT_L, ACT_R, ACT_START,
    ACT_SPEED, ACT_MENU, ACT_FULLSCREEN, ACT_SHOT, ACT_QSAVE, ACT_QLOAD, ACT_COUNT
};
enum PadCode {      // an Xbox controller's inputs, and by their places those of the other kinds we know; the first 16 are XInput's button bits
    PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_START, PAD_BACK, PAD_L3, PAD_R3, PAD_LB, PAD_RB, PAD_HOME, PAD_TOUCH, PAD_A, PAD_B, PAD_X, PAD_Y,
    PAD_LT, PAD_RT, PAD_LS_UP, PAD_LS_DOWN, PAD_LS_LEFT, PAD_LS_RIGHT, PAD_RS_UP, PAD_RS_DOWN, PAD_RS_LEFT, PAD_RS_RIGHT, PAD_COUNT
};
enum HidCode { HID_HAT = 32, HID_AXIS = 40, HID_COUNT = 56 };     // of a kind we do not know: button 1 is 0; two hats, up down left right; eight axes, - and +
enum PadType { PT_XBOX, PT_PS3, PT_PS4, PT_PS5, PT_EDGE, PT_SWITCH, PT_JOYCON, PT_OTHER };
const int kBinds = 2;               // inputs an action can have on each device
struct PadConf {                    // a kind of controller and what its inputs do
    int type = PT_XBOX, vendor = 0, product = 0, buttons = 0;
    std::string name;               // UTF-8, as the device calls itself; for the kinds we know, our name
    int bind[ACT_COUNT][kBinds];    // PadCode or HidCode, -1 none
    bool keep = false;              // to be written to settings.ini: the player changed it, or has been told about it
    PadConf() { defaults(); }
    void defaults();
};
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
    int fill = 0;                   // attack scenes over the whole height, without the original's black bars
    int smooth = 1;                 // fewer pauses: the CPU quicker than the Saturn's in the game's own scenes
    int faces = 1;                  // scenario 3's redrawn portraits, when they have been made from the Premium Disc
    int lang = 1;                   // the text: 0 the disc's, 1 the translation
    int ui = 0;                     // our own windows: 0 Chinese, 1 Japanese (ui.h): Japanese only once the player has chosen it
    std::string font = "Microsoft JhengHei";      // of the translation; empty: pixel characters like the original's
    int bold = 0;                   // that font a little heavier
    int sixty = 0;                  // a picture of our own between two of the game's: 60 a second for its 30
    int texture = 0;                // of 3D models and the ground: 0 dot by dot as the original, 1 smooth, 2 redrawn finer
    int filter = 1;                 // 0 sharp dots, 1 smooth
    int update_check = 1;           // look for a newer version when the first window opens
    std::string update_skip;        // the version the player does not want to hear about
    int deadzone = 30;              // percent of a stick's way
    int key[ACT_COUNT][kBinds];     // virtual-key codes, 0 none
    PadConf xbox;
    std::vector<std::unique_ptr<PadConf>> pads;     // the other kinds ever set up or connected; config_pad adds, nothing is taken out
    Config() { default_keys(); }
    void default_keys();
};
extern Config g_conf;
extern const char* const kActionId[ACT_COUNT];
extern const wchar_t* const kActionName[ACT_COUNT];
std::wstring pad_name(int type, int code);              // as it is printed on that kind
std::wstring pad_title(const PadConf& c);               // what the kind is called
PadConf* config_pad(int type, int vendor, int product, const std::string& name, int buttons);     // the settings of that kind, made when new
std::wstring key_name(int vk);
std::string exe_dir();              // with a slash at its end
void config_load();
void config_save();
void config_pads_default();        // of every kind but Xbox
// One input drives one action on a device: it leaves the action that had it.
void config_bind(int (&bind)[ACT_COUNT][kBinds], int none, int action, int slot, int code);
