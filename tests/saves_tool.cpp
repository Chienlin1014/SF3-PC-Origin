// For saves.py, compiled with runtime/native/saves.cpp and runtime/host/ui.cpp:  saves_tool list PATH | own BUP CART(0/1) FROM...
#include "../runtime/native/saves.h"
#include <cstdio>
#include <cstdlib>
#include <windows.h>
int wmain(int n, wchar_t** a) {
    SetConsoleOutputCP(CP_UTF8);
    auto u8 = [](const std::wstring& w) { char b[2048]; WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, b, 2048, nullptr, nullptr); return std::string(b); };
    auto show = [&](const Save& s) { std::printf("%s|%d|%d|%d|%u|%u|%u|%d|%s\n", s.name.c_str(), save_scenario(s), save_whole(s), save_level(s), save_gold(s), save_seconds(s), s.date, save_letters(s), u8(s.from.wstring()).c_str()); };
    const std::wstring what = a[1];
    if (what == L"list") { for (auto& s : saves_read(a[2])) show(s); return 0; }
    std::vector<Save> v;
    for (int k = 4; k < n; ++k) for (auto& s : saves_read(a[k])) v.push_back(s);
    for (auto& s : v) if (int lost = save_usual_names(s)) std::printf("usual names for %d\n", lost);
    std::wstring e = saves_to_own(a[2], _wtoi(a[3]) != 0, v);
    std::printf("RESULT %s\n", u8(e).c_str());
    for (auto& s : v) show(s);
    return !e.empty();
}
