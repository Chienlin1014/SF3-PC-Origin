// SF3-PC-Origin - the settings screen for the keyboard and the controllers, a page of the menu inside the game.
#pragma once
#include "input.h"
#include <d2d1_1.h>
#include <dwrite.h>
void keys_open(PadConf* guide = nullptr);       // guide: go straight to the guided setup of that kind
bool keys_nav(int nav, const PadConf* by);      // by: the controller it came from, null the keyboard; true: back to the menu
bool keys_key(int vk);                          // a key went down; true: it was meant for the page alone
void keys_mouse(float x, float y, bool clear, bool& leave);    // clear: the right button
bool keys_pads(const std::vector<PadNow>& pads);// every time round; true: the page waits for an input, so nothing else is to be done with them
bool keys_busy();                               // waiting for an input
void keys_draw(ID2D1DeviceContext* d, IDWriteFactory* w, float width, float height, const std::wstring& note);     // note: shown in place of the hints
