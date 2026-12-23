#pragma once
#include <windows.h>
void saves_window_open(HWND owner);         // the owner waits until it is closed
HWND saves_window();                        // null: it is not open
