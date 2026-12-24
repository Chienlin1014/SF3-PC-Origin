// SF3-PC-Origin - looks for a newer release on GitHub and puts it in place of this one when the player says so.
#pragma once
#include <windows.h>
#include <atomic>
#include <functional>
#include <string>
struct Release { std::string version, url, sha256; uint64_t size = 0; std::wstring notes; bool reconvert = false, quicksaves = false; };
enum { UPDATE_NONE, UPDATE_LOOKING, UPDATE_NEWEST, UPDATE_NEW, UPDATE_FAILED };
extern std::atomic<int> g_update_state;
extern Release g_release;                       // the newest, when the state is UPDATE_NEW
bool update_worth_saying();                     // a new one that the player has not asked to be left alone about
void update_look(HWND tell, UINT message);      // in the background; the window hears when it is done
struct UpdateWork {
    std::function<void(int percent, const wchar_t* text)> say;
    std::function<bool()> cancelled;
    std::function<bool(const std::string& args, std::wstring& error)> python;
};
// Downloads it, checks it, puts it in place and starts it. True: the new one runs, this one may go. Otherwise all is as it was.
bool update_do(const UpdateWork& work, std::wstring& error);
extern std::atomic<bool> g_update_swapping;     // the files are being changed: not to be closed now
std::wstring update_begin();                    // at the program's start: finishes or takes back what was cut short, and says so
void update_started();                          // the window is up: the old program, which waits for it, may go
void update_window_open(HWND owner, UINT go, UINT heard);      // the command for `now, please`, and the message update_look sends
void update_window_fill();
HWND update_window();
void update_page();                             // the release page in the browser
