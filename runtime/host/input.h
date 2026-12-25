// SF3-PC-Origin - keyboard, Xbox controllers (XInput) and all others (pads.h) to actions.
#pragma once
#include "pads.h"
struct _XINPUT_GAMEPAD;
uint32_t pad_bits(const _XINPUT_GAMEPAD& g, int deadzone);  // a bit per PadCode
std::vector<PadNow> input_pads();           // every controller connected, as it is now
void     input_look();                      // the devices of the computer have changed
void     input_key(int vk, bool down);      // from the window
void     input_clear();                     // the window lost the keyboard
uint32_t actions_of(const int (&bind)[ACT_COUNT][kBinds], uint64_t bits);
uint32_t actions_of_keys(const bool* keys);
uint32_t input_actions(const std::vector<PadNow>& pads, bool hits = false);  // a bit per Action, now; hits: also the keys pressed and let go since input_taken
void     input_taken();
uint16_t saturn_buttons(uint32_t actions);  // host.h's B_ bits

// The menu's own keys on a controller, so that no setting locks anyone out: by their places on the kinds we know;
// on another its directions and what is C, B, A, L and R in the game.
enum Nav { N_UP, N_DOWN, N_LEFT, N_RIGHT, N_OK, N_BACK, N_CLEAR, N_PREV, N_NEXT, N_COUNT };
uint32_t pad_nav(const PadConf& c, uint64_t bits);          // a bit per Nav
int      nav_code(const PadConf& c, int nav);               // the input that does it, to be shown

// One input pressed and let go. What was held already when it began does not count until it has been let go, so neither
// does an axis that rests at an end.
struct Catch {
    uint64_t held = ~0ull;
    int code = -1;                          // what is being pressed
    uint64_t since = 0;
    int feed(uint64_t bits, uint64_t now);  // the input that was let go just now, else -1
    void start() { held = ~0ull; code = -1; }
};
// Asks for one button after another. Held for a second an input means something else, so a pad can do it all by itself.
struct Guide {
    enum { SKIP_MS = 1000, BACK_MS = 2000, CANCEL_MS = 3000 };
    enum Said { NOTHING, NEXT, SKIPPED, WENT_BACK, CANCELLED, DONE };
    static const int kSteps = ACT_MENU + 1;                 // the pad's thirteen, the speed, the menu
    int step = -1;                          // the action asked for; -1: not on
    int (*bind)[ACT_COUNT][kBinds] = nullptr;
    int none = -1;
    int was[kSteps + 1][ACT_COUNT][kBinds]; // as it was before each step
    Catch in;
    bool on() const { return step >= 0; }
    void start(int (&b)[ACT_COUNT][kBinds], int nothing);
    Said take(int code);                    // this one for the step
    Said skip();
    Said back();
    Said cancel();
    Said feed(uint64_t bits, uint64_t now);
};
