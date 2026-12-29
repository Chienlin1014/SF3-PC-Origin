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
#include <mutex>

Config g_conf;
const char* const kActionId[ACT_COUNT] = {"up", "down", "left", "right", "a", "b", "c", "x", "y", "z", "l", "r", "start",
                                          "speed", "menu", "fullscreen", "screenshot", "quicksave", "quickload"};
const wchar_t* const kActionName[ACT_COUNT] = {L"上", L"下", L"左", L"右", L"A 鍵", L"B 鍵（取消）", L"C 鍵（確定）", L"X 鍵", L"Y 鍵", L"Z 鍵",
                                               L"L 鍵", L"R 鍵", L"START", L"切換倍速", L"開啟選單", L"全螢幕", L"擷取畫面", L"即時存檔", L"即時讀檔"};
static const wchar_t* const kPadName[PAD_COUNT] = {L"十字上", L"十字下", L"十字左", L"十字右", L"選單鍵 ☰", L"檢視鍵 ⧉", L"左搖桿按下", L"右搖桿按下", L"LB", L"RB",
                                                   L"Xbox 鍵", nullptr, L"A", L"B", L"X", L"Y", L"LT", L"RT", L"左搖桿上", L"左搖桿下", L"左搖桿左", L"左搖桿右",
                                                   L"右搖桿上", L"右搖桿下", L"右搖桿左", L"右搖桿右"};
std::wstring pad_name(int type, int c) {
    if (c < 0 || c >= (type == PT_OTHER ? (int)HID_COUNT : (int)PAD_COUNT)) return L"—";
    if (type == PT_OTHER) {
        wchar_t s[32];
        static const wchar_t* const axis[8] = {L"X", L"Y", L"Z", L"Rx", L"Ry", L"Rz", L"S1", L"S2"};
        if (c < HID_HAT) swprintf(s, 32, T(L"按鈕 %d"), c + 1);
        else if (c < HID_AXIS) return T(kPadName[(c - HID_HAT) % 4]) + std::wstring(c >= HID_HAT + 4 ? L" 2" : L"");
        else swprintf(s, 32, T(L"%ls 軸 %ls"), axis[(c - HID_AXIS) / 2], c & 1 ? L"+" : L"−");
        return s;
    }
    const bool sony = type >= PT_PS3 && type <= PT_EDGE, nin = type == PT_SWITCH || type == PT_JOYCON;
    static const wchar_t* const ps[10] = {L"L3", L"R3", L"L1", L"R1", L"PS", nullptr, L"✕", L"○", L"□", L"△"};
    static const wchar_t* const sw[10] = {nullptr, nullptr, L"L", L"R", L"HOME", nullptr, L"B", L"A", L"Y", L"X"};
    if (sony && c == PAD_START) return type == PT_PS3 ? L"START" : type == PT_PS4 ? L"OPTIONS" : L"Options";
    if (sony && c == PAD_BACK) return type == PT_PS3 ? L"SELECT" : type == PT_PS4 ? L"SHARE" : L"Create";
    if (nin && (c == PAD_START || c == PAD_BACK)) return c == PAD_START ? L"＋" : L"−";
    if (c == PAD_LT && (sony || nin)) return sony ? L"L2" : L"ZL";
    if (c == PAD_RT && (sony || nin)) return sony ? L"R2" : L"ZR";
    if (c == PAD_TOUCH) return sony ? T(L"觸控板") : nin ? T(L"擷取鍵") : L"—";
    if ((sony || nin) && c >= PAD_L3 && c <= PAD_Y) if (const wchar_t* n = (sony ? ps : sw)[c - PAD_L3]) return n;
    return kPadName[c] ? T(kPadName[c]) : L"—";
}
std::wstring pad_title(const PadConf& c) {
    static const wchar_t* const known[] = {L"Xbox 手把", L"DualShock 3", L"DualShock 4", L"DualSense", L"DualSense Edge", L"Switch Pro 手把", L"Joy-Con"};
    if (c.type != PT_OTHER) return T(known[c.type]);
    wchar_t w[128] = L"";
    MultiByteToWideChar(CP_UTF8, 0, c.name.c_str(), -1, w, 128);
    return w[0] ? w : T(L"USB 手把");
}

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
    std::memcpy(key, k, sizeof key);
}
void PadConf::defaults() {
    static const int p[ACT_COUNT][kBinds] = {{PAD_UP, PAD_LS_UP}, {PAD_DOWN, PAD_LS_DOWN}, {PAD_LEFT, PAD_LS_LEFT}, {PAD_RIGHT, PAD_LS_RIGHT}, {PAD_X, -1},
                                             {PAD_B, -1}, {PAD_A, -1}, {PAD_LT, -1}, {PAD_Y, -1}, {PAD_RT, -1}, {PAD_LB, -1}, {PAD_RB, -1}, {PAD_START, -1},
                                             {PAD_R3, -1}, {PAD_BACK, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};
    std::memcpy(bind, p, sizeof bind);
    if (type != PT_OTHER) return;
    // Of one we do not know: hat or X/Y axes, then the buttons in the order most Saturn-shaped pads count them
    for (auto& a : bind) a[0] = a[1] = -1;
    for (int d = 0; d < 4; ++d) { static const int axis[4] = {2, 3, 0, 1}; bind[ACT_UP + d][0] = HID_HAT + d; bind[ACT_UP + d][1] = HID_AXIS + axis[d]; }
    for (int i = 0; i < 9 && i < buttons; ++i) bind[ACT_A + i][0] = i;
    if (buttons > 4 && buttons < 9) { for (int i = 0; i < 9; ++i) if (bind[ACT_A + i][0] == buttons - 1) bind[ACT_A + i][0] = -1; bind[ACT_START][0] = buttons - 1; }  // fewer: START is the last
    if (buttons >= 10) bind[ACT_MENU][0] = 9;
    if (buttons >= 11) bind[ACT_SPEED][0] = 10;
}

static std::mutex g_pads_lock;                  // a new kind arrives on the thread that found it
static std::string pad_said(const std::string& s) {     // cheap ones pad their names with blanks
    std::string o;
    for (unsigned char c : s) { if (c <= ' ') { if (!o.empty() && o.back() != ' ') o += ' '; } else o += (char)c; }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}
PadConf* config_pad(int type, int vendor, int product, const std::string& said, int buttons) {
    std::lock_guard<std::mutex> l(g_pads_lock);
    if (type == PT_PS4) product = 0x05C4;       // one kind, whichever model or dongle
    if (type == PT_JOYCON) product = 0x2006;    // the two halves are set up as one
    const std::string name = type == PT_OTHER ? pad_said(said) : "";
    for (auto& p : g_conf.pads) if (p->vendor == vendor && p->product == product && p->name == name) return p.get();
    auto p = std::make_unique<PadConf>();
    p->type = type; p->vendor = vendor; p->product = product; p->name = name; p->buttons = buttons;
    p->defaults();
    g_conf.pads.push_back(std::move(p));
    return g_conf.pads.back().get();
}
void config_pads_default() { std::lock_guard<std::mutex> l(g_pads_lock); for (auto& p : g_conf.pads) p->defaults(); }
// controller=VVVV:PPPP;type=7;buttons=10;up=32,42;...;name=what it calls itself      (an earlier program passes over the line)
static void pad_line(const std::string& v) {
    int vendor, product, type = PT_OTHER, buttons = 0, x, y;
    if (std::sscanf(v.c_str(), "%x:%x;type=%d;buttons=%d", &vendor, &product, &type, &buttons) != 4 || type <= PT_XBOX || type > PT_OTHER) return;
    const size_t n = v.find(";name=");
    PadConf* p = config_pad(type, vendor, product, n == std::string::npos ? "" : v.substr(n + 6), buttons);
    p->keep = true;
    const std::string body = v.substr(0, n) + ";";
    const int hi = type == PT_OTHER ? HID_COUNT : PAD_COUNT;
    for (int a = 0; a < ACT_COUNT; ++a) {
        const size_t at = body.find(std::string(";") + kActionId[a] + "=");
        if (at == std::string::npos || std::sscanf(body.c_str() + at + 2 + std::strlen(kActionId[a]), "%d,%d", &x, &y) != 2) continue;
        p->bind[a][0] = x < 0 || x >= hi ? -1 : x;
        p->bind[a][1] = y < 0 || y >= hi ? -1 : y;
    }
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
                            {"detail", &Config::detail, 0, 8}, {"wide", &Config::wide, 0, 1}, {"water", &Config::water, 0, 1}, {"fill", &Config::fill, 0, 1}, {"smooth", &Config::smooth, 0, 1}, {"lang", &Config::lang, 0, 1}, {"ui", &Config::ui, 0, 1}, {"faces", &Config::faces, 0, 1}, {"bold", &Config::bold, 0, 1}, {"filter", &Config::filter, 0, 1}, {"texture", &Config::texture, 0, 2}, {"sixty", &Config::sixty, 0, 1}, {"update_check", &Config::update_check, 0, 1}, {"deadzone", &Config::deadzone, 5, 90}};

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
        if (k == "controller") pad_line(v);
        if (k == "fullscreen") g_conf.fullscreen = v == "1";
        if (k == "speed_on") g_conf.speed_on = v == "1";
        for (const Num& n : kNums) if (k == n.name) g_conf.*n.v = std::clamp(std::atoi(v.c_str()), n.lo, n.hi);
        bool pad = k.rfind("pad.", 0) == 0;
        if (!pad && k.rfind("key.", 0) != 0) continue;
        for (int a = 0; a < ACT_COUNT; ++a) {
            if (k.substr(4) != kActionId[a]) continue;
            int x = pad ? -1 : 0, y = x;
            std::sscanf(v.c_str(), "%d,%d", &x, &y);
            int* to = pad ? g_conf.xbox.bind[a] : g_conf.key[a];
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
        std::fprintf(f, "pad.%s=%d,%d\n", kActionId[a], g_conf.xbox.bind[a][0], g_conf.xbox.bind[a][1]);
    }
    {
        std::lock_guard<std::mutex> l(g_pads_lock);
        for (auto& p : g_conf.pads) {
            if (!p->keep) continue;
            std::fprintf(f, "controller=%04X:%04X;type=%d;buttons=%d", p->vendor, p->product, p->type, p->buttons);
            for (int a = 0; a < ACT_COUNT; ++a) std::fprintf(f, ";%s=%d,%d", kActionId[a], p->bind[a][0], p->bind[a][1]);
            std::fprintf(f, ";name=%s\n", p->name.c_str());
        }
    }
    bool ok = !std::ferror(f);
    std::fclose(f);
    if (ok) MoveFileExA((path + ".new").c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

void config_bind(int (&t)[ACT_COUNT][kBinds], int none, int action, int slot, int code) {
    if (code != none)
        for (auto& a : t) for (int& c : a) if (c == code) c = none;
    t[action][slot] = code;
}
