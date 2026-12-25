// Controllers to the Saturn's pad, without a controller: what every kind sends, what its inputs are called and do, the settings
// file, and the guided setup. tests/pads.py builds and runs it:  test_input WHERE-SETTINGS.INI-IS (the program's own folder)
#include "input.h"
#include "pads.cpp"                 // also what only it can see
#include "host.h"
#include "tune.h"
#include "sf3.h"
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
static int bad;
static void check(const char* what, uint64_t got, uint64_t want) { if (got != want) { ++bad; std::printf("%s: %llX, expected %llX\n", what, got, want); } }
static void say(const char* what, const std::wstring& got, const wchar_t* want) { if (got != want) { ++bad; std::printf("%s: %ls, expected %ls\n", what, got.c_str(), want); } }
// what config.cpp and window.cpp have beside it in the program
Tune g_tune;
bool tune_set(const std::string&) { return true; }
std::string tune_text() { return ""; }
#ifdef SF3_NATIVE
int g_sf3_scenario;
#endif

static uint16_t press(XINPUT_GAMEPAD g) { return saturn_buttons(actions_of(g_conf.xbox.bind, pad_bits(g, g_conf.deadzone))); }
static void xbox() {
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
    config_bind(g_conf.xbox.bind, -1, ACT_C, 0, PAD_Y);             // Y becomes C, and is Y no more
    check("rebound Y", btn(XINPUT_GAMEPAD_Y), B_C); check("A after it", btn(XINPUT_GAMEPAD_A), 0);
    g_conf.xbox.defaults();
}

// a report of a known kind, all the way to the Saturn's buttons
static uint32_t sent(int vendor, int product, bool usb, std::initializer_list<int> r) {
    uint8_t b[78] = {};
    int n = 0;
    for (int v : r) b[n++] = (uint8_t)v;
    PadInput in;
    const int type = pad_type(vendor, product);
    if (!pad_decode(type, product, usb, b, sizeof b, in)) return 0xDEAD;
    PadConf* c = config_pad(type, vendor, product, "", 0);
    const uint32_t a = actions_of(c->bind, pad_codes(type, in, AxisRest{}, g_conf.deadzone));
    return saturn_buttons(a) | (a >> ACT_MENU & 1) << 16 | (a >> ACT_SPEED & 1) << 17;
}
static void known() {
    static const int face[4] = {0x20, 0x40, 0x10, 0x80};            // cross circle square triangle
    static const uint16_t to[4] = {B_C, B_B, B_A, B_Y};
    for (int i = 0; i < 4; ++i) {
        check("DS4 face", sent(0x054C, 0x05C4, true, {1, 128, 128, 128, 128, 8 | face[i], 0, 0, 0, 0}), to[i]);
        check("DS4 v2 long report", sent(0x054C, 0x09CC, false, {0x11, 0xC0, 0, 128, 128, 128, 128, 8 | face[i], 0, 0, 0, 0}), to[i]);
        check("DualSense cable", sent(0x054C, 0x0CE6, true, {1, 128, 128, 128, 128, 0, 0, 0, 8 | face[i], 0, 0}), to[i]);
        check("DualSense Bluetooth", sent(0x054C, 0x0CE6, false, {1, 128, 128, 128, 128, 8 | face[i], 0, 0, 0, 0}), to[i]);
        check("Edge, long report", sent(0x054C, 0x0DF2, false, {0x31, 0, 128, 128, 128, 128, 0, 0, 0, 8 | face[i], 0, 0}), to[i]);
    }
    auto four = [](int b, int c, int l2 = 0, int r2 = 0) { return sent(0x054C, 0x0BA0, true, {1, 128, 128, 128, 128, b, c, 0, l2, r2}); };
    check("DS4 at rest", four(8, 0), 0); check("DS4 L1", four(8, 1), B_L); check("DS4 R1", four(8, 2), B_R); check("DS4 L2", four(8, 4, 255), B_X); check("DS4 R2", four(8, 8, 0, 255), B_Z);
    check("DS4 options", four(8, 0x20), B_START); check("DS4 share", four(8, 0x10), 1 << 16); check("DS4 R3", four(8, 0x80), 1 << 17);
    static const uint16_t way[9] = {B_UP, B_UP | B_RIGHT, B_RIGHT, B_RIGHT | B_DOWN, B_DOWN, B_DOWN | B_LEFT, B_LEFT, B_LEFT | B_UP, 0};
    for (int h = 0; h < 9; ++h) { check("DS4 hat", four(h, 0), way[h]); check("Switch hat", sent(0x057E, 0x2009, false, {0x3F, 0, 0, h, 0, 128, 0, 128, 0, 128, 0, 128}), way[h]); }
    check("DS4 stick up", sent(0x054C, 0x05C4, true, {1, 128, 0, 128, 128, 8, 0, 0, 0, 0}), B_UP);
    check("DualSense stick left, trigger", sent(0x054C, 0x0CE6, true, {1, 0, 128, 128, 128, 255, 0, 0, 8, 0, 0}), B_LEFT | B_X);
    check("DS3 cross, left", sent(0x054C, 0x0268, true, {1, 0, 0x80, 0x40, 0, 0, 128, 128, 128, 128}), B_LEFT | B_C);
    { const uint8_t r[10] = {1, 128, 128, 128, 128, 0x28}; PadInput in; check("the short report as long as it is", pad_decode(PT_PS5, 0x0CE6, false, r, 10, in) && in.bits == 1ull << PAD_A, 1); }
    // Nintendo: below is B, on the right is A
    auto pro = [](int a, int b) { return sent(0x057E, 0x2009, false, {0x3F, a, b, 8, 0, 128, 0, 128, 0, 128, 0, 128}); };
    check("Switch B", pro(1, 0), B_C); check("Switch A", pro(2, 0), B_B); check("Switch Y", pro(4, 0), B_A); check("Switch X", pro(8, 0), B_Y);
    check("Switch L R", pro(0x30, 0), B_L | B_R); check("Switch ZL ZR", pro(0xC0, 0), B_X | B_Z); check("Switch + -", pro(0, 3), B_START | 1 << 16);
    auto full = [](int product, int r, int m, int l, int x = 2048, int y = 2048) { return sent(0x057E, product, true, {0x30, 7, 0x91, r, m, l, x & 255, x >> 8 | (y & 15) << 4, y >> 4, 0, 8, 128}); };
    check("Switch full at rest", full(0x2009, 0, 0, 0), 0);
    check("Switch full B", full(0x2009, 4, 0, 0), B_C); check("Switch full A", full(0x2009, 8, 0, 0), B_B); check("Switch full Y X", full(0x2009, 3, 0, 0), B_A | B_Y);
    check("Switch full R ZR L ZL", full(0x2009, 0xC0, 0, 0xC0), B_R | B_Z | B_L | B_X); check("Switch full +", full(0x2009, 0, 2, 0), B_START);
    check("Switch full d-pad", full(0x2009, 0, 0, 2 | 4), B_UP | B_RIGHT); check("Switch full stick up", full(0x2009, 0, 0, 0, 2048, 3500), B_UP);
    check("Joy-Con left has no right half", full(0x2006, 0, 0, 8), B_LEFT); check("Joy-Con right, its other stick", full(0x2007, 4, 0, 0, 0, 0), B_C);
    check("Switch, an answer", sent(0x057E, 0x2009, true, {0x81, 2}), 0xDEAD);
}
static void names() {
    say("cross", pad_name(PT_PS5, PAD_A), L"✕"); say("create", pad_name(PT_PS5, PAD_BACK), L"Create"); say("L2", pad_name(PT_PS4, PAD_LT), L"L2"); say("options", pad_name(PT_PS4, PAD_START), L"OPTIONS");
    say("Nintendo below", pad_name(PT_SWITCH, PAD_A), L"B"); say("Nintendo ZR", pad_name(PT_SWITCH, PAD_RT), L"ZR"); say("plus", pad_name(PT_SWITCH, PAD_START), L"＋"); say("Xbox", pad_name(PT_XBOX, PAD_LT), L"LT");
    say("button 3", pad_name(PT_OTHER, 2), L"按鈕 3"); say("hat", pad_name(PT_OTHER, HID_HAT), L"十字上"); say("axis", pad_name(PT_OTHER, HID_AXIS + 1), L"X 軸 +"); say("none", pad_name(PT_OTHER, -1), L"—");
    say("title", pad_title(*config_pad(PT_PS4, 0x054C, 0x09CC, "Wireless Controller", 14)), L"DualShock 4");
    say("a name full of blanks", pad_title(*config_pad(PT_OTHER, 0x0810, 1, "  Generic   USB  Joystick  ", 12)), L"Generic USB Joystick");
    say("no name", pad_title(*config_pad(PT_OTHER, 0x0811, 1, "", 12)), L"USB 手把");
}
static PadInput state(uint64_t bits, std::initializer_list<float> v) { PadInput p; p.bits = bits; for (float x : v) { p.axis[p.axes ? __popcnt(p.axes) : 0] = x; p.axes = (uint8_t)(p.axes << 1 | 1); } return p; }
static void unknown() {
    PadConf* c = config_pad(PT_OTHER, 0x0079, 0x0011, "USB Gamepad", 10);
    AxisRest r;
    auto go = [&](const PadInput& p, uint64_t ms = 1000) { r.see(p, ms, 5000 + ms); const uint32_t a = actions_of(c->bind, pad_codes(PT_OTHER, p, r, 30)); return (uint64_t)saturn_buttons(a) | (a >> ACT_MENU & 1) << 16; };
    static const uint16_t to[9] = {B_A, B_B, B_C, B_X, B_Y, B_Z, B_L, B_R, B_START};
    for (int i = 0; i < 9; ++i) check("button in order", go(state(1ull << i, {0, 0})), to[i]);
    check("button 10", go(state(1 << 9, {0, 0})), 1 << 16);
    check("hat, left and down", go(state(hat_bits(5, HID_HAT), {0, 0})), B_LEFT | B_DOWN);
    check("axes: up", go(state(0, {0, -1})), B_UP); check("axes: right and down", go(state(0, {1, 1})), B_RIGHT | B_DOWN); check("centre at 127", go(state(0, {-.004f, -.004f})), 0);
    check("dead zone", go(state(0, {.25f, 0})), 0); check("past it", go(state(0, {.35f, 0})), B_RIGHT);
    // only speaks when something changes: the first thing heard is a direction
    r = {}; check("first word is left", go(state(0, {-1, 0}), 3000), B_LEFT); check("let go", go(state(0, {0, 0}), 3100), 0);
    // held while it was plugged in: nothing until it was let go for a moment
    r = {}; check("held at first", go(state(0, {-1, 0}), 10), 0); go(state(0, {0, 0}), 100); go(state(0, {0, 0}), 400); check("then as usual", go(state(0, {-1, 0}), 500), B_LEFT);
    // triggers rest at an end
    r = {};
    auto codes = [&](std::initializer_list<float> v, uint64_t ms) { const PadInput p = state(0, v); r.see(p, ms, 5000 + ms); return pad_codes(PT_OTHER, p, r, 30); };
    check("triggers at rest", codes({0, 0, -1, 1}, 10), 0); check("one a little", codes({0, 0, -.5f, 1}, 50), 0);
    check("one pulled", codes({0, 0, .9f, 1}, 100), 2ull << (HID_AXIS + 4)); check("the other pulled", codes({0, 0, -1, -.9f}, 150), 1ull << (HID_AXIS + 6));
    check("passing the middle", codes({0, 0, 0, 1}, 200), 0); check("and back", codes({0, 0, -1, 1}, 300), 0);
    r = {}; check("X and Y always at an end", codes({-1, -1}, 10), 0); check("still", codes({-1, -1}, 9000), 0);
    PadConf* few = config_pad(PT_OTHER, 1, 2, "", 8);
    check("eight buttons: the last is START", few->bind[ACT_START][0], 7); check("and not R", (uint32_t)few->bind[ACT_R][0], (uint32_t)-1);
    // the menu, whatever is set
    check("menu ok", pad_nav(*c, 1 << 2), 1 << N_OK); check("menu back", pad_nav(*c, 1 << 1), 1 << N_BACK); check("menu axes", pad_nav(*c, 1ull << (HID_AXIS + 2)), 1 << N_UP);
    PadConf x = *c;
    for (auto& a : x.bind) a[0] = a[1] = -1;
    uint32_t all = 0;
    for (int i = 0; i < HID_COUNT; ++i) all |= pad_nav(x, 1ull << i);
    check("menu with nothing set", all & 63, 63);
    check("PlayStation menu", pad_nav(*config_pad(PT_PS4, 0x054C, 0x05C4, "", 0), 1ull << PAD_A | 1ull << PAD_LB), 1 << N_OK | 1 << N_PREV);
}
static void guide() {
    PadConf c;
    c.type = PT_OTHER; c.buttons = 10; c.defaults();
    const PadConf before = c;
    Guide g;
    uint64_t t = 1000;
    const uint64_t rest = 1ull << 50;                               // an axis nobody holds, resting at an end
    auto tap = [&](int code, int ms = 60) { g.feed(rest, t += 20); g.feed(rest | 1ull << code, t += 20); return g.feed(rest, t += ms); };
    g.start(c.bind, -1);
    check("held at the start", g.feed(rest | 4, t), Guide::NOTHING); check("let go", g.feed(rest, t += 50), Guide::NOTHING); check("still the first", g.step, ACT_UP);
    check("up", tap(HID_AXIS + 2), Guide::NEXT); check("up is set", c.bind[ACT_UP][0], HID_AXIS + 2); check("and left its old place", (uint32_t)c.bind[ACT_UP][1], (uint32_t)-1);
    check("skip", tap(3, 1200), Guide::SKIPPED); check("down as before", c.bind[ACT_DOWN][0], HID_HAT + 1); check("at left", g.step, ACT_LEFT);
    check("back", tap(3, 2300), Guide::WENT_BACK); check("at down", g.step, ACT_DOWN);
    tap(HID_AXIS + 3); tap(HID_AXIS); tap(HID_AXIS + 1); check("at A", g.step, ACT_A);
    tap(8); check("A", c.bind[ACT_A][0], 8); check("START lost it", (uint32_t)c.bind[ACT_START][0], (uint32_t)-1);
    g.back(); check("back gives it back", c.bind[ACT_START][0], 8); check("and A its own", c.bind[ACT_A][0], 0);
    g.feed(rest, t += 20); g.feed(rest | 1ull << 45, t += 20); g.feed(rest | 1ull << 45 | 1 << 6, t += 20); check("a trigger that is both", g.feed(rest, t += 20), Guide::NEXT); check("is the button", c.bind[ACT_A][0], 6);
    check("cancel", tap(1, 3100), Guide::CANCELLED); check("off", g.on(), 0); check("all as before", std::memcmp(c.bind, before.bind, sizeof c.bind), 0);
    g.start(c.bind, -1);
    Guide::Said s = Guide::NOTHING;
    for (int i = 0; i < Guide::kSteps; ++i) s = g.skip();
    check("done", s, Guide::DONE); check("skipping changes nothing", std::memcmp(c.bind, before.bind, sizeof c.bind), 0);
}
static std::string file() { std::ifstream f(exe_dir() + "settings.ini"); std::stringstream s; s << f.rdbuf(); return s.str(); }
static void settings() {
    g_conf = Config();
    { std::ofstream f(exe_dir() + "settings.ini"); f << "; SF3-PC-Origin settings\nspeed=150\ndeadzone=40\nkey.c=67,32\npad.c=15,-1\npad.y=12,-1\npad.up=0,18\n"; }      // as 1.8.1 left it
    config_load();
    check("old file: C on Y", g_conf.xbox.bind[ACT_C][0], PAD_Y); check("old file: Y on A", g_conf.xbox.bind[ACT_Y][0], PAD_A); check("old file: the rest", g_conf.xbox.bind[ACT_B][0], PAD_B); check("old dead zone", g_conf.deadzone, 40);
    check("no other kinds", g_conf.pads.size(), 0);
    PadConf* a = config_pad(PT_OTHER, 0x0079, 0x0011, "USB;x=1 Gamepad", 10); a->keep = true;
    config_pad(PT_PS5, 0x054C, 0x0CE6, "", 14);                     // left as it is: not written
    PadConf* b = config_pad(PT_SWITCH, 0x057E, 0x2009, "", 14); b->keep = true;
    config_bind(a->bind, -1, ACT_QSAVE, 1, HID_AXIS + 5); config_bind(b->bind, -1, ACT_C, 0, PAD_B);
    config_save();
    const std::string s = file();
    check("pad lines as ever", s.find("pad.c=15,-1\npad") != std::string::npos || s.find("pad.c=15,-1\nkey") != std::string::npos, 1);
    check("two kinds written", s.find("controller=0079:0011;") != std::string::npos && s.find("controller=057E:2009;") != std::string::npos && s.find("0CE6") == std::string::npos, 1);
    g_conf = Config();
    config_load();
    check("two kinds read", g_conf.pads.size(), 2);
    a = config_pad(PT_OTHER, 0x0079, 0x0011, "USB;x=1  Gamepad ", 10); b = config_pad(PT_SWITCH, 0x057E, 0x2009, "", 0);
    check("the same ones", g_conf.pads.size(), 2); check("quick save", a->bind[ACT_QSAVE][1], HID_AXIS + 5); check("Switch C on A", b->bind[ACT_C][0], PAD_B); check("and B lost it", (uint32_t)b->bind[ACT_B][0], (uint32_t)-1); check("Xbox kept", g_conf.xbox.bind[ACT_C][0], PAD_Y);
    { std::ofstream f(exe_dir() + "settings.ini"); f << "controller=\ncontroller=zz;type=99\ncontroller=0001:0002;type=7;buttons=4;up=99,-7;c=3;name=\n"; }
    g_conf = Config();
    config_load();
    check("damaged lines", g_conf.pads.size(), 1); check("numbers out of range", (uint32_t)g_conf.pads[0]->bind[ACT_UP][0], (uint32_t)-1); check("half a value", g_conf.pads[0]->bind[ACT_C][0], 2);
}
// Windows' own parser of reports, on what this computer has: a mouse has buttons, X and Y as a gamepad does. Nothing is asked of
// the device; the report is made up here.
static void parser() {
    GUID hid;
    HidD_GetHidGuid(&hid);
    ULONG n = 0;
    CM_Get_Device_Interface_List_SizeW(&n, &hid, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
    std::vector<wchar_t> all(n + 1);
    CM_Get_Device_Interface_ListW(&hid, nullptr, all.data(), n, CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
    int tried = 0, devices = 0;
    for (const wchar_t* p = all.data(); *p; p += wcslen(p) + 1, ++devices) {
        HANDLE h = CreateFileW(p, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        Dev d;
        HIDP_CAPS c{};
        if (h == INVALID_HANDLE_VALUE) continue;
        const bool ok = HidD_GetPreparsedData(h, &d.pre) && HidP_GetCaps(d.pre, &c) == HIDP_STATUS_SUCCESS;
        CloseHandle(h);
        if (!ok || c.UsagePage != 1 || c.Usage != 2) continue;
        describe(d);
        int x = -1;
        for (size_t i = 0; i < d.values.size(); ++i) if (d.slot[i] == 0) x = (int)i;
        if (x < 0 || d.buttons < 3) continue;
        std::vector<uint8_t> r(d.length);
        r[0] = d.values[x].ReportID;
        USAGE u[2] = {1, 3};
        ULONG k = 2;
        const LONG lo = d.values[x].LogicalMin, hi = d.values[x].LogicalMax;
        if (HidP_SetUsages(HidP_Input, 9, 0, u, &k, d.pre, (PCHAR)r.data(), d.length) != HIDP_STATUS_SUCCESS || HidP_SetUsageValue(HidP_Input, 1, 0, 0x30, (ULONG)lo, d.pre, (PCHAR)r.data(), d.length) != HIDP_STATUS_SUCCESS
            || HidP_SetUsageValue(HidP_Input, 1, 0, 0x31, (ULONG)hi, d.pre, (PCHAR)r.data(), d.length) != HIDP_STATUS_SUCCESS) continue;
        PadInput in;
        ++tried;
        check("parsed", parse(d, r.data(), d.length, in), 1); check("parsed: buttons 1 and 3", in.bits, 5); check("parsed: X least", in.axis[0] == -1.f, 1); check("parsed: Y most", in.axis[1] == 1.f, 1);
        check("parsed: has X and Y", in.axes & 3, 3);
        bool later = false; check("a mouse is no controller", look_at(p, later) == nullptr, 1);
    }
    std::printf("%d HID devices, reports parsed as %d of them\n", devices, tried);
}
int main() {
    parser(); xbox(); known(); names(); unknown(); guide(); settings();
    std::printf(bad ? "%d wrong\n" : "controller mapping: all right\n", bad);
    return bad != 0;
}
