// SF3-PC-Origin - every other controller: what Windows knows as a joystick or gamepad (HID) and XInput does not have.
#pragma once
#include "config.h"
struct PadInput {                           // a controller as it is now, whatever kind it is
    uint64_t bits = 0;                      // buttons and hats, a bit per code
    float stick[4] = {};                    // of a kind that is known: left x y, right x y; up and right are +
    float axis[8] = {};                     // of any other: X Y Z Rx Ry Rz slider dial, -1..1 as the device counts (down is +)
    uint8_t axes = 0;                       // which of them it has
};
struct AxisRest {                           // where the axes of an unknown controller are when nobody touches it
    enum { UNKNOWN = 2 };                   // else -1 0 +1
    int8_t at[8] = {2, 2, 2, 2, 2, 2, 2, 2};
    uint64_t mid[8] = {};                   // since when one thought to rest at an end is in the middle
    void see(const PadInput& p, uint64_t ms, uint64_t now);     // ms: since it was plugged in
};
uint64_t stick_codes(float x, float y, int deadzone, int up);
uint64_t pad_codes(int type, const PadInput& p, const AxisRest& r, int deadzone);
int  pad_type(int vendor, int product);
bool pad_decode(int type, int product, bool usb, const uint8_t* r, int n, PadInput& out);   // a report of a known kind; false: it says nothing about the buttons
uint64_t hat_bits(int way, int up);         // way: 0 up, clockwise to 7, anything else none

struct PadNow { PadConf* conf; uint64_t bits; float stick[4]; bool sticks; };
void pads_open();                           // starts looking, on a thread of its own
void pads_look();                           // something was plugged in or pulled out
// A controller counts as connected once it has said something: many send nothing until the first button.
void pads_now(std::vector<PadNow>& out);    // adds those connected; never waits for a device
bool pads_xinput();                         // false: a test wants XInput's controllers this way too
