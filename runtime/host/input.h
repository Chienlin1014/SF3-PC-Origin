// SF3-PC-Origin - keyboard and Xbox controllers (XInput) to actions.
#pragma once
#include "config.h"
struct _XINPUT_GAMEPAD;
uint32_t pad_bits(const _XINPUT_GAMEPAD& g, int deadzone);  // a bit per PadCode
uint32_t input_pads();                      // of every controller connected, now
int      input_pad_count();
void     input_key(int vk, bool down);      // from the window
void     input_clear();                     // the window lost the keyboard
uint32_t actions_of(uint32_t pads, const bool* keys);
uint32_t input_actions(bool hits = false);  // a bit per Action, now; hits: also the keys pressed and let go since input_taken
void     input_taken();
uint16_t saturn_buttons(uint32_t actions);  // host.h's B_ bits
