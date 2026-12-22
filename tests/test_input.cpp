// The Xbox controller's way to the Saturn's pad, without a controller: every button, trigger and stick direction.
#include "input.h"
#include "host.h"
#include <windows.h>
#include <xinput.h>
#include <cstdio>
static int bad;
static void check(const char* what, uint32_t got, uint32_t want) { if (got != want) { ++bad; std::printf("%s: %04X, expected %04X\n", what, got, want); } }
static uint16_t press(XINPUT_GAMEPAD g) { bool k[256] = {}; return saturn_buttons(actions_of(pad_bits(g, g_conf.deadzone), k)); }
int main() {
    auto btn = [](WORD b) { XINPUT_GAMEPAD g{}; g.wButtons = b; return press(g); };
    auto stick = [](int x, int y) { XINPUT_GAMEPAD g{}; g.sThumbLX = (SHORT)x; g.sThumbLY = (SHORT)y; return press(g); };
    check("A", btn(XINPUT_GAMEPAD_A), B_C); check("B", btn(XINPUT_GAMEPAD_B), B_B); check("X", btn(XINPUT_GAMEPAD_X), B_A);
    check("Y", btn(XINPUT_GAMEPAD_Y), B_Y); check("LB", btn(XINPUT_GAMEPAD_LEFT_SHOULDER), B_L); check("RB", btn(XINPUT_GAMEPAD_RIGHT_SHOULDER), B_R);
    check("menu", btn(XINPUT_GAMEPAD_START), B_START); check("view", btn(XINPUT_GAMEPAD_BACK), 0);
    check("up", btn(XINPUT_GAMEPAD_DPAD_UP), B_UP); check("down", btn(XINPUT_GAMEPAD_DPAD_DOWN), B_DOWN);
    check("left", btn(XINPUT_GAMEPAD_DPAD_LEFT), B_LEFT); check("right", btn(XINPUT_GAMEPAD_DPAD_RIGHT), B_RIGHT);
    XINPUT_GAMEPAD t{}; t.bLeftTrigger = 255; check("LT", press(t), B_X); t.bLeftTrigger = 0; t.bRightTrigger = 200; check("RT", press(t), B_Z);
    check("stick up", stick(0, 32767), B_UP); check("stick down", stick(0, -32768), B_DOWN); check("stick left", stick(-32768, 0), B_LEFT);
    check("stick right", stick(32767, 0), B_RIGHT); check("stick up right", stick(23000, 23000), B_UP | B_RIGHT);
    check("stick a little off", stick(6000, 32000), B_UP); check("stick at rest", stick(5000, -5000), 0);
    check("up and down", btn(XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN), 0);
    config_bind(true, ACT_C, 0, PAD_Y);                             // Y becomes C, and is Y no more
    check("rebound Y", btn(XINPUT_GAMEPAD_Y), B_C); check("A after it", btn(XINPUT_GAMEPAD_A), 0);
    std::printf(bad ? "%d wrong\n" : "controller mapping: all right\n", bad);
    return bad != 0;
}
