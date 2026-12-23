// SF3-PC-Origin - the window with everything about the party: what they can do, wear, carry and cast, their skill and friendships.
#pragma once
#include <windows.h>
void party_window_open(HWND owner, void (*closed)());   // the game waits (menu_set) until it calls closed
bool party_window_message(MSG& m);                      // true: it was for this window
HWND party_window();                                    // null: not open
