#include "config.h"
#include "tune.h"
#include "ui.h"
#include "sf3.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <algorithm>

Config g_conf;
const char* const kActionId[ACT_COUNT] = {"up", "down", "left", "right", "a", "b", "c", "x", "y", "z", "l", "r", "start",
                                          "speed", "menu", "fullscreen", "screenshot", "quicksave", "quickload"};
const wchar_t* const kActionName[ACT_COUNT] = {L"上", L"下", L"左", L"右", L"A 鍵", L"B 鍵（取消）", L"C 鍵（確定）", L"X 鍵", L"Y 鍵", L"Z 鍵",
                                               L"L 鍵", L"R 鍵", L"START", L"切換倍速", L"開啟選單", L"全螢幕", L"擷取畫面", L"即時存檔", L"即時讀檔"};
static const wchar_t* const kPadName[PAD_COUNT] = {L"十字上", L"十字下", L"十字左", L"十字右", L"選單鍵 ☰", L"檢視鍵 ⧉", L"左搖桿按下", L"右搖桿按下", L"LB", L"RB",
                                                   nullptr, nullptr, L"A", L"B", L"X", L"Y", L"LT", L"RT", L"左搖桿上", L"左搖桿下", L"左搖桿左", L"左搖桿右",
                                                   L"右搖桿上", L"右搖桿下", L"右搖桿左", L"右搖桿右"};
const wchar_t* pad_name(int c) { return c >= 0 && c < PAD_COUNT && kPadName[c] ? T(kPadName[c]) : L"—"; }

std::wstring key_name(int vk) {
    if (!vk) return L"—";
    UINT sc = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC_EX);
    LONG l = (LONG)((sc & 0xFF) << 16);
    if ((sc & 0xFF00) || (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE) l |= 1 << 24;
    wchar_t s[64];
    if (GetKeyNameTextW(l, s, 64) > 0) return s;
    swprintf(s, 64, T(L"鍵 %02X"), vk);
    return s;
}

void Config::default_keys() {
    static const int k[ACT_COUNT][kBinds] = {{VK_UP, 0}, {VK_DOWN, 0}, {VK_LEFT, 0}, {VK_RIGHT, 0}, {'Z', 0}, {'X', VK_BACK}, {'C', VK_SPACE},
                                             {'A', 0}, {'S', 0}, {'D', 0}, {'Q', 0}, {'W', 0}, {VK_RETURN, 0}, {VK_TAB, 0}, {VK_ESCAPE, 0}, {VK_F11, 0}, {VK_F12, 0}, {VK_F1, 0}, {VK_F2, 0}};
    static const int p[ACT_COUNT][kBinds] = {{PAD_UP, PAD_LS_UP}, {PAD_DOWN, PAD_LS_DOWN}, {PAD_LEFT, PAD_LS_LEFT}, {PAD_RIGHT, PAD_LS_RIGHT}, {PAD_X, -1},
                                             {PAD_B, -1}, {PAD_A, -1}, {PAD_LT, -1}, {PAD_Y, -1}, {PAD_RT, -1}, {PAD_LB, -1}, {PAD_RB, -1}, {PAD_START, -1},
                                             {PAD_R3, -1}, {PAD_BACK, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};
    std::memcpy(key, k, sizeof key);
    std::memcpy(pad, p, sizeof pad);
}

std::string exe_dir() {
    char p[MAX_PATH * 4];                       // UTF-8: the manifest sets the code page
    DWORD n = GetModuleFileNameA(nullptr, p, sizeof p);
    std::string s(p, n);
    std::replace(s.begin(), s.end(), '\\', '/');
    return s.substr(0, s.rfind('/') + 1);
}

struct Num { const char* name; int Config::*v; int lo, hi; };
static const Num kNums[] = {{"speed", &Config::speed, 100, 300}, {"enemy_speed", &Config::enemy_speed, 100, 300}, {"volume", &Config::volume, 0, 100}, {"window", &Config::window, 1, 8},
                            {"detail", &Config::detail, 0, 8}, {"wide", &Config::wide, 0, 1}, {"water", &Config::water, 0, 1}, {"smooth", &Config::smooth, 0, 1}, {"lang", &Config::lang, 0, 1}, {"ui", &Config::ui, 0, 1}, {"faces", &Config::faces, 0, 1}, {"bold", &Config::bold, 0, 1}, {"filter", &Config::filter, 0, 1}, {"update_check", &Config::update_check, 0, 1}, {"deadzone", &Config::deadzone, 5, 90}};

void config_load() {
    g_tune.blood = 1;               // it asks before it changes anything
    g_tune.fix = 1;                 // a wrong number of the original's: put right unless the player wants it back
    std::ifstream f(exe_dir() + "settings.ini");
    std::string l;
    bool said[ACT_COUNT] = {};
    while (std::getline(f, l)) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        size_t e = l.find('=');
        if (e == std::string::npos || l[0] == ';') continue;
        std::string k = l.substr(0, e), v = l.substr(e + 1);
        if (k == "disc") g_conf.disc = v;
        for (int i = 0; i < 4; ++i) if (k == "disc" + std::to_string(i + 1)) g_conf.discs[i] = v;
        if (k == "font") g_conf.font = v;
        if (k == "update_skip") g_conf.update_skip = v;
        if (k == "tune") tune_set(v);
        if (k == "fullscreen") g_conf.fullscreen = v == "1";
        if (k == "speed_on") g_conf.speed_on = v == "1";
        for (const Num& n : kNums) if (k == n.name) g_conf.*n.v = std::clamp(std::atoi(v.c_str()), n.lo, n.hi);
        bool pad = k.rfind("pad.", 0) == 0;
        if (!pad && k.rfind("key.", 0) != 0) continue;
        for (int a = 0; a < ACT_COUNT; ++a) {
            if (k.substr(4) != kActionId[a]) continue;
            int x = pad ? -1 : 0, y = x;
            std::sscanf(v.c_str(), "%d,%d", &x, &y);
            int* to = pad ? g_conf.pad[a] : g_conf.key[a];
            if (!pad) said[a] = true;
            int hi = pad ? PAD_COUNT - 1 : 255, lo = pad ? -1 : 0;
            to[0] = x < lo || x > hi ? lo : x;
            to[1] = y < lo || y > hi ? lo : y;
        }
    }
    g_ui = g_conf.ui;
    // settings of an earlier version: an action it did not have leaves its keys to those the player gave them to
    for (int a = 0; a < ACT_COUNT; ++a) if (!said[a]) for (int& k : g_conf.key[a])
        for (int o = 0; o < ACT_COUNT; ++o) if (said[o] && (g_conf.key[o][0] == k || g_conf.key[o][1] == k)) k = 0;
#ifdef SF3_NATIVE
    if (g_sf3_scenario) g_conf.disc = g_conf.discs[g_sf3_scenario - 1];
#endif
}

void config_save() {
    std::string path = exe_dir() + "settings.ini";
    FILE* f = std::fopen((path + ".new").c_str(), "w");
    if (!f) return;
    std::fprintf(f, "; SF3-PC-Origin settings\ndisc=%s\nfont=%s\nfullscreen=%d\nspeed_on=%d\ntune=%s\n", g_conf.disc.c_str(), g_conf.font.c_str(), g_conf.fullscreen, g_conf.speed_on, tune_text().c_str());
    for (int i = 0; i < 4; ++i) if (!g_conf.discs[i].empty()) std::fprintf(f, "disc%d=%s\n", i + 1, g_conf.discs[i].c_str());
    if (!g_conf.update_skip.empty()) std::fprintf(f, "update_skip=%s\n", g_conf.update_skip.c_str());
    for (const Num& n : kNums) std::fprintf(f, "%s=%d\n", n.name, g_conf.*n.v);
    std::fprintf(f, "; keys are Windows virtual-key codes, pads are numbered as in config.h\n");
    for (int a = 0; a < ACT_COUNT; ++a) {
        std::fprintf(f, "key.%s=%d,%d\n", kActionId[a], g_conf.key[a][0], g_conf.key[a][1]);
        std::fprintf(f, "pad.%s=%d,%d\n", kActionId[a], g_conf.pad[a][0], g_conf.pad[a][1]);
    }
    bool ok = !std::ferror(f);
    std::fclose(f);
    if (ok) MoveFileExA((path + ".new").c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

void config_bind(bool pad, int action, int slot, int code) {
    auto& t = pad ? g_conf.pad : g_conf.key;
    int none = pad ? -1 : 0;
    if (code != none)
        for (auto& a : t) for (int& c : a) if (c == code) c = none;
    t[action][slot] = code;
}
