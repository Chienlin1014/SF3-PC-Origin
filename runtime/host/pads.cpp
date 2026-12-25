#include "pads.h"
#include <windows.h>
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

// ---- what the reports say ------------------------------------------------------------------------------------
uint64_t stick_codes(float x, float y, int deadzone, int up) {
    uint64_t b = 0;
    const double r = std::sqrt((double)x * x + (double)y * y);
    if (r < deadzone / 100.0) return 0;
    // eight directions of the same width: a direction counts within 67.5 degrees of it
    if (y > r * 0.3827) b |= 1ull << up;
    if (y < -r * 0.3827) b |= 1ull << (up + 1);
    if (x < -r * 0.3827) b |= 1ull << (up + 2);
    if (x > r * 0.3827) b |= 1ull << (up + 3);
    return b;
}
uint64_t hat_bits(int way, int up) {
    static const uint8_t b[8] = {1, 1 | 8, 8, 8 | 2, 2, 2 | 4, 4, 4 | 1};       // up down left right
    return way >= 0 && way < 8 ? (uint64_t)b[way] << up : 0;
}

void AxisRest::see(const PadInput& p, uint64_t ms, uint64_t now) {
    for (int i = 0; i < 8; ++i) {
        if (!(p.axes >> i & 1)) continue;
        const float v = p.axis[i];
        // Many pads send something only when it changes, so the first thing heard from X and Y may well be a direction pressed
        if (at[i] == UNKNOWN) at[i] = std::fabs(v) < .75f || (i < 2 && ms > 500) ? 0 : v < 0 ? -1 : 1;
        // A direction was held while it was plugged in: let go it stays in the middle. A trigger on its way passes there.
        if (!at[i] || std::fabs(v) > .1f) mid[i] = 0;
        else if (!mid[i]) mid[i] = now;
        else if (now - mid[i] > (i < 2 ? 150u : 2000u)) at[i] = 0;
    }
}
uint64_t pad_codes(int type, const PadInput& p, const AxisRest& r, int deadzone) {
    uint64_t b = p.bits;
    if (type != PT_OTHER) return b | stick_codes(p.stick[0], p.stick[1], deadzone, PAD_LS_UP) | stick_codes(p.stick[2], p.stick[3], deadzone, PAD_RS_UP);
    const bool xy = (p.axes & 3) == 3 && !r.at[0] && !r.at[1];
    if (xy) {
        const uint64_t s = stick_codes(p.axis[0], -p.axis[1], deadzone, 0);
        b |= (s >> 2 & 3) << HID_AXIS | (s & 3) << (HID_AXIS + 2);              // X- X+, Y- (up) Y+
    }
    const float far_ = std::max(.5f, deadzone / 100.f);
    for (int i = xy ? 2 : 0; i < 8; ++i) {
        if (!(p.axes >> i & 1)) continue;
        const float v = p.axis[i];
        if (r.at[i] <= 0 && v > (r.at[i] ? .2f : far_)) b |= 2ull << (HID_AXIS + 2 * i);
        if ((r.at[i] == 0 || r.at[i] == 1) && v < (r.at[i] ? -.2f : -far_)) b |= 1ull << (HID_AXIS + 2 * i);
    }
    return b;
}

int pad_type(int v, int p) {
    if (v == 0x054C) return p == 0x05C4 || p == 0x09CC || p == 0x0BA0 ? PT_PS4 : p == 0x0CE6 ? PT_PS5 : p == 0x0DF2 ? PT_EDGE : p == 0x0268 ? PT_PS3 : PT_OTHER;
    if (v == 0x057E) return p == 0x2009 ? PT_SWITCH : p == 0x2006 || p == 0x2007 ? PT_JOYCON : PT_OTHER;
    return PT_OTHER;
}

static void sticks8(const uint8_t* r, PadInput& o) {
    auto f = [](int v) { return std::clamp((v - 128) / 127.f, -1.f, 1.f); };
    o.stick[0] = f(r[0]); o.stick[1] = -f(r[1]); o.stick[2] = f(r[2]); o.stick[3] = -f(r[3]);
}
// Sony's three bytes: the hat and the four shapes; shoulders, the two small ones, the sticks; PS and the touch pad
static void sony(const uint8_t* b, int l2, int r2, PadInput& o) {
    static const int8_t code[16] = {PAD_X, PAD_A, PAD_B, PAD_Y, PAD_LB, PAD_RB, PAD_LT, PAD_RT, PAD_BACK, PAD_START, PAD_L3, PAD_R3, PAD_HOME, PAD_TOUCH, -1, -1};
    const uint32_t v = b[0] >> 4 | b[1] << 4 | (b[2] & 3) << 12;
    o.bits = hat_bits(b[0] & 15, PAD_UP);
    for (int i = 0; i < 14; ++i) if (v >> i & 1 && i != 6 && i != 7) o.bits |= 1ull << code[i];
    if (l2 > 60) o.bits |= 1ull << PAD_LT;                  // as far as an Xbox controller's
    if (r2 > 60) o.bits |= 1ull << PAD_RT;
}
static float stick12(int v) { return std::clamp((v - 2048) / 1400.f, -1.f, 1.f); }

bool pad_decode(int type, int product, bool usb, const uint8_t* r, int n, PadInput& o) {
    if (n < 10) return false;
    if (type == PT_PS4 || type == PT_PS5 || type == PT_EDGE) {
        const bool five = type != PT_PS4;
        const uint8_t* d = r + 1;
        bool full = five && usb;                            // the DualSense's own order; by Bluetooth it begins with the older one
        if (r[0] == 0x11 && !five) d = r + 3;               // another program has asked for the long reports
        else if (r[0] == 0x31 && five) { d = r + 2; full = true; }
        else if (r[0] != 1) return false;
        if (d - r + (full ? 10 : 9) > n) return false;
        sticks8(d, o);
        if (full) sony(d + 7, d[4], d[5], o); else sony(d + 4, d[7], d[8], o);
        return true;
    }
    if (type == PT_PS3) {
        if (r[0] != 1) return false;
        static const int8_t code[17] = {PAD_BACK, PAD_L3, PAD_R3, PAD_START, PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT, PAD_LT, PAD_RT, PAD_LB, PAD_RB, PAD_Y, PAD_B, PAD_A, PAD_X, PAD_HOME};
        const uint32_t v = r[2] | r[3] << 8 | (r[4] & 1) << 16;
        o.bits = 0;
        for (int i = 0; i < 17; ++i) if (v >> i & 1) o.bits |= 1ull << code[i];
        sticks8(r + 6, o);
        return true;
    }
    const bool left = product != 0x2007, right = product != 0x2006;       // which halves this device is
    if (r[0] == 0x3F && type == PT_SWITCH && n >= 12) {     // the simple report, which it sends by Bluetooth when nobody asked for another
        static const int8_t code[14] = {PAD_A, PAD_B, PAD_X, PAD_Y, PAD_LB, PAD_RB, PAD_LT, PAD_RT, PAD_BACK, PAD_START, PAD_L3, PAD_R3, PAD_HOME, PAD_TOUCH};
        const uint32_t v = r[1] | r[2] << 8;
        o.bits = hat_bits(r[3], PAD_UP);
        for (int i = 0; i < 14; ++i) if (v >> i & 1) o.bits |= 1ull << code[i];
        for (int i = 0; i < 4; ++i) o.stick[i] = std::clamp(((r[4 + 2 * i] | r[5 + 2 * i] << 8) - 32768) / 32767.f, -1.f, 1.f) * (i & 1 ? -1 : 1);
        return true;
    }
    if ((r[0] == 0x30 || r[0] == 0x21) && n >= 12) {
        static const int8_t code[24] = {PAD_X, PAD_Y, PAD_A, PAD_B, -1, -1, PAD_RB, PAD_RT, PAD_BACK, PAD_START, PAD_R3, PAD_L3, PAD_HOME, PAD_TOUCH, -1, -1,
                                        PAD_DOWN, PAD_UP, PAD_RIGHT, PAD_LEFT, -1, -1, PAD_LB, PAD_LT};
        const uint32_t v = r[3] | r[4] << 8 | r[5] << 16;
        o.bits = 0;
        for (int i = 0; i < 24; ++i) if (v >> i & 1 && code[i] >= 0) o.bits |= 1ull << code[i];
        for (int s = 0; s < 2; ++s) {
            const uint8_t* d = r + 6 + 3 * s;
            const bool has = s ? right : left;              // half a Joy-Con pair has one stick
            o.stick[2 * s] = has ? stick12(d[0] | (d[1] & 15) << 8) : 0;
            o.stick[2 * s + 1] = has ? stick12(d[1] >> 4 | d[2] << 4) : 0;
        }
        return true;
    }
    return false;
}

// ---- the devices -----------------------------------------------------------------------------------------------
struct Part { int id = -1; PadInput in; AxisRest rest; };   // some adapters send two pads as two reports of one device
struct Dev {
    std::wstring path;
    int vendor = 0, product = 0, type = 0, length = 0, buttons = 0;
    bool usb = true, sticks = false;
    PHIDP_PREPARSED_DATA pre = nullptr;
    std::vector<HIDP_VALUE_CAPS> values;
    int8_t slot[64] = {};                                   // the axis a value is, 8 and 9 hats, -1 nothing of use
    uint64_t opened = 0;
    std::atomic<bool> gone{false};
    std::mutex lock;                                        // of what follows
    PadConf* conf = nullptr;                                // once it has said something: keyboards and other things that call themselves a joystick never do
    Part part[4];
    ~Dev() { if (pre) HidD_FreePreparsedData(pre); }
};
static std::mutex g_list_lock;                              // held only to copy the list
static std::vector<std::shared_ptr<Dev>> g_devs;
static HANDLE g_look;
bool pads_xinput() { static const bool on = !std::getenv("SF3_TEST_ALL_HID"); return on; }      // test only (tests/pads.py)

static Part* part_of(Dev& d, int id) { for (Part& p : d.part) if (p.id == id || p.id < 0) { p.id = id; return &p; } return nullptr; }
static void heard(Dev& d, PadConf* conf, int id, const PadInput& in) {
    std::lock_guard<std::mutex> l(d.lock);
    const uint64_t t = GetTickCount64();
    d.conf = conf;
    if (Part* p = part_of(d, id)) { p->in = in; p->rest.see(in, t - d.opened, t); }
}

static void describe(Dev& d) {                              // which of its values are axes and hats
    HIDP_CAPS c;
    if (HidP_GetCaps(d.pre, &c) != HIDP_STATUS_SUCCESS) return;
    d.length = c.InputReportByteLength;
    USHORT n = c.NumberInputButtonCaps;
    std::vector<HIDP_BUTTON_CAPS> b(n);
    if (n && HidP_GetButtonCaps(HidP_Input, b.data(), &n, d.pre) == HIDP_STATUS_SUCCESS)
        for (auto& k : b) if (k.UsagePage == HID_USAGE_PAGE_BUTTON) d.buttons = std::max(d.buttons, std::min(32, (int)(k.IsRange ? k.Range.UsageMax : k.NotRange.Usage)));
    n = c.NumberInputValueCaps;
    d.values.resize(n);
    if (n && HidP_GetValueCaps(HidP_Input, d.values.data(), &n, d.pre) != HIDP_STATUS_SUCCESS) n = 0;
    d.values.resize(std::min<int>(n, 64));
    std::map<int, int> used;                                // per report
    for (size_t i = 0; i < d.values.size(); ++i) {
        auto& v = d.values[i];
        const int u = v.IsRange ? v.Range.UsageMin : v.NotRange.Usage;
        int& have = used[v.ReportID], s = -1;
        if (v.UsagePage == 1 && u >= 0x30 && u <= 0x35) s = u - 0x30;
        else if ((v.UsagePage == 1 && u >= 0x36 && u <= 0x38) || (v.UsagePage == 2 && (u == 0xC4 || u == 0xC5 || u == 0xBB))) s = have >> 6 & 1 ? 7 : 6;
        else if (v.UsagePage == 1 && u == 0x39) s = have >> 8 & 1 ? 9 : 8;
        if (s >= 0 && have >> s & 1) s = -1;
        if (s >= 0) have |= 1 << s;
        d.slot[i] = (int8_t)s;
    }
}
static bool parse(Dev& d, uint8_t* r, int n, PadInput& o) {     // any other controller, by what it says about itself
    bool any = false;
    USAGE u[64];
    ULONG k = 64;
    if (HidP_GetUsages(HidP_Input, HID_USAGE_PAGE_BUTTON, 0, u, &k, d.pre, (PCHAR)r, n) == HIDP_STATUS_SUCCESS) {
        any = true;
        for (ULONG i = 0; i < k; ++i) if (u[i] >= 1 && u[i] <= 32) o.bits |= 1ull << (u[i] - 1);
    }
    k = 64;
    if (HidP_GetUsages(HidP_Input, 1, 0, u, &k, d.pre, (PCHAR)r, n) == HIDP_STATUS_SUCCESS)
        for (ULONG i = 0; i < k; ++i) if (u[i] >= 0x90 && u[i] <= 0x93) { static const int to[4] = {0, 1, 3, 2}; o.bits |= 1ull << (HID_HAT + to[u[i] - 0x90]); any = true; }    // a d-pad as four buttons
    for (size_t i = 0; i < d.values.size(); ++i) {
        const auto& v = d.values[i];
        const int s = d.slot[i];
        ULONG raw;
        if (s < 0 || HidP_GetUsageValue(HidP_Input, v.UsagePage, 0, v.IsRange ? v.Range.UsageMin : v.NotRange.Usage, &raw, d.pre, (PCHAR)r, n) != HIDP_STATUS_SUCCESS) continue;
        any = true;
        int64_t lo = v.LogicalMin, hi = v.LogicalMax, x = raw;
        const int bits = std::clamp<int>(v.BitSize, 1, 32);
        if (hi <= lo) { lo = 0; hi = (1ll << bits) - 1; }       // a largest value written as if it were negative
        else if (lo < 0 && x >> (bits - 1) & 1) x -= 1ll << bits;
        if (s >= 8) { if (x >= lo && x <= hi) o.bits |= hat_bits((int)(x - lo) * (hi - lo == 3 ? 2 : 1), HID_HAT + 4 * (s - 8)); continue; }
        o.axes |= 1 << s;
        o.axis[s] = std::clamp((float)((double)(x - lo) / (double)(hi - lo) * 2 - 1), -1.f, 1.f);
    }
    return any;
}

static bool write(HANDLE h, HANDLE ev, int length, std::initializer_list<uint8_t> what) {
    std::vector<uint8_t> b(std::max<size_t>(length, what.size()));
    std::copy(what.begin(), what.end(), b.begin());
    OVERLAPPED o{};
    o.hEvent = ev;
    DWORD n;
    if (!WriteFile(h, b.data(), (DWORD)b.size(), nullptr, &o) && GetLastError() != ERROR_IO_PENDING) return false;
    if (WaitForSingleObject(ev, 200) != WAIT_OBJECT_0) CancelIoEx(h, &o);
    return GetOverlappedResult(h, &o, &n, TRUE);
}

static void reader(std::shared_ptr<Dev> d) {                // one thread for each, which sleeps until the pad has something to say
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE;
    HANDLE h = CreateFileW(d->path.c_str(), GENERIC_READ | GENERIC_WRITE, share, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    const bool can_write = h != INVALID_HANDLE_VALUE;
    if (!can_write) h = CreateFileW(d->path.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) { d->gone = true; return; }      // another program has it for itself; tried again later
    wchar_t name[128] = L"";
    if (d->type == PT_OTHER && !HidD_GetProductString(h, name, sizeof name - 2)) name[0] = 0;
    char u[400] = "";
    WideCharToMultiByte(CP_UTF8, 0, name, -1, u, sizeof u - 1, nullptr, nullptr);
    PadConf* conf = config_pad(d->type, d->vendor, d->product, u, d->buttons);
    d->opened = GetTickCount64();
    std::fprintf(stderr, "controller: %04X:%04X %s, %d buttons\n", d->vendor, d->product, conf->name.c_str(), d->buttons);
    // A Switch controller tells nothing by cable, and a Joy-Con little, until it is asked. If it is talking already, to another program, it is left alone.
    const bool nintendo = d->type == PT_SWITCH || d->type == PT_JOYCON, ask = can_write && (d->type == PT_JOYCON || (nintendo && d->usb));
    int asked = 0;
    bool talks = false;
    HIDP_CAPS caps{};
    HidP_GetCaps(d->pre, &caps);
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr), wev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::vector<uint8_t> r(std::max(d->length, 64));
    while (!d->gone) {
        OVERLAPPED o{};
        o.hEvent = ev;
        DWORD n = 0;
        ResetEvent(ev);
        if (!ReadFile(h, r.data(), (DWORD)d->length, nullptr, &o) && GetLastError() != ERROR_IO_PENDING) break;
        while (WaitForSingleObject(ev, ask && !talks && asked < 5 ? 300 : 5000) == WAIT_TIMEOUT && !d->gone) {
            if (!ask || talks || asked >= 5) continue;
            ++asked;
            const int len = caps.OutputReportByteLength;
            if (d->usb) for (uint8_t c : {2, 3, 2, 4}) write(h, wev, len, {0x80, c});      // hello, the faster line, hello again, stay with the cable
            write(h, wev, len, {1, (uint8_t)asked, 0, 1, 0x40, 0x40, 0, 1, 0x40, 0x40, 3, 0x30});     // the full report, please
        }
        if (d->gone) CancelIoEx(h, &o);
        if (!GetOverlappedResult(h, &o, &n, TRUE)) break;
        if (!n) continue;
        PadInput in;
        if (d->type == PT_OTHER) { if (parse(*d, r.data(), (int)n, in)) heard(*d, conf, r[0], in); continue; }
        if (d->type == PT_JOYCON && r[0] == 0x3F && ask && asked < 5) {                     // its short report is made for one held sideways
            ++asked;
            write(h, wev, caps.OutputReportByteLength, {1, (uint8_t)asked, 0, 1, 0x40, 0x40, 0, 1, 0x40, 0x40, 3, 0x30});
            continue;
        }
        if (pad_decode(d->type, d->product, d->usb, r.data(), (int)n, in)) { talks = true; heard(*d, conf, 0, in); }
    }
    d->gone = true;
    CloseHandle(ev); CloseHandle(wev); CloseHandle(h);
}

static std::shared_ptr<Dev> look_at(const std::wstring& path, bool& later) {     // is it a controller? Nothing is asked of the device itself here
    HANDLE h = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { later = true; return nullptr; }    // it has only just come, or is not for us: looked at again the next time
    auto d = std::make_shared<Dev>();
    HIDD_ATTRIBUTES a{sizeof a};
    HIDP_CAPS c{};
    const bool ok = HidD_GetAttributes(h, &a) && HidD_GetPreparsedData(h, &d->pre) && HidP_GetCaps(d->pre, &c) == HIDP_STATUS_SUCCESS;
    CloseHandle(h);
    if (!ok || c.UsagePage != 1 || (c.Usage != 4 && c.Usage != 5 && c.Usage != 8) || !c.InputReportByteLength) return nullptr;
    d->path = path; d->vendor = a.VendorID; d->product = a.ProductID;
    d->type = pad_type(a.VendorID, a.ProductID);
    std::wstring p = path;
    for (wchar_t& w : p) w = towlower(w);
    d->usb = p.find(L"{00001124") == std::wstring::npos && p.find(L"{00001812") == std::wstring::npos;      // Bluetooth's two services for it
    describe(*d);
    if (d->type == PT_OTHER && !d->buttons) return nullptr;
    d->sticks = d->type != PT_OTHER;
    for (size_t i = 0; i < d->values.size(); ++i) if (d->slot[i] == 0) d->sticks = true;
    return d;
}

static void finder() {
    std::set<std::wstring> not_pads;
    for (;;) {
        GUID hid;
        HidD_GetHidGuid(&hid);
        ULONG n = 0;
        std::vector<wchar_t> all;
        for (int i = 0; i < 4; ++i) {                       // it may grow in between
            if (CM_Get_Device_Interface_List_SizeW(&n, &hid, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS) break;
            all.assign(n + 1, 0);
            if (CM_Get_Device_Interface_ListW(&hid, nullptr, all.data(), n, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) == CR_SUCCESS) break;
            all.assign(1, 0);
        }
        std::set<std::wstring> there;
        for (const wchar_t* p = all.data(); !all.empty() && *p; p += wcslen(p) + 1) there.insert(p);
        std::set<std::wstring> have;
        {
            std::lock_guard<std::mutex> l(g_list_lock);
            for (auto& d : g_devs) if (d->path[0] != L'*' && !there.count(d->path)) d->gone = true;
            std::erase_if(g_devs, [](auto& d) { return d->gone.load(); });
            for (auto& d : g_devs) have.insert(d->path);
        }
        std::erase_if(not_pads, [&](auto& p) { return !there.count(p); });
        for (const std::wstring& p : there) {
            if (have.count(p) || not_pads.count(p)) continue;
            std::wstring low = p;
            for (wchar_t& c : low) c = towlower(c);
            // Windows marks the devices XInput has: those come from there (input.cpp)
            bool later = false;
            std::shared_ptr<Dev> d = pads_xinput() && low.find(L"ig_") != std::wstring::npos ? nullptr : look_at(p, later);
            if (!d) { if (!later) not_pads.insert(p); continue; }
            { std::lock_guard<std::mutex> l(g_list_lock); g_devs.push_back(d); }
            std::thread(reader, d).detach();
        }
        WaitForSingleObject(g_look, 10000);                 // for a message, and now and then without one
        Sleep(200);                                         // a device arrives in several steps
        ResetEvent(g_look);
    }
}

// A controller that is not there, for tests/pads.py only: SF3_TEST_PADS names a text file, each line added to it is done as it comes.
//   plug N VVVV:PPPP BUTTONS usb|bt NAME      report N HEX...  (as a known kind sends it)
//   state N BUTTONS(hex) HAT X Y Z Rx Ry Rz slider dial        (any other; - for an axis it has not)      unplug N
static void pretender(std::string file) {
    std::map<int, std::shared_ptr<Dev>> mine;
    std::map<int, PadConf*> conf;
    std::streamoff at = 0;
    for (;; Sleep(4)) {
        std::ifstream f(file, std::ios::binary);
        f.seekg(at);
        std::string l;
        while (std::getline(f, l) && !f.eof()) {
            at = f.tellg();
            std::istringstream s(l);
            std::string what;
            int n = 0;
            s >> what >> n;
            if (what == "plug") {
                auto d = std::make_shared<Dev>();
                std::string id, how, name;
                s >> id >> d->buttons >> how >> std::ws;
                std::getline(s, name);
                std::sscanf(id.c_str(), "%x:%x", &d->vendor, &d->product);
                d->path = L"*"; d->usb = how == "usb"; d->type = pad_type(d->vendor, d->product); d->opened = GetTickCount64();
                d->sticks = d->type != PT_OTHER;
                conf[n] = config_pad(d->type, d->vendor, d->product, name, d->buttons);
                mine[n] = d;
                std::lock_guard<std::mutex> g(g_list_lock);
                g_devs.push_back(d);
            } else if (what == "unplug" && mine[n]) {
                std::lock_guard<std::mutex> g(g_list_lock);
                mine[n]->gone = true;
                std::erase(g_devs, mine[n]);
            } else if (what == "report" && mine[n]) {
                std::vector<uint8_t> b;
                for (std::string x; s >> x;) b.push_back((uint8_t)std::strtol(x.c_str(), nullptr, 16));
                PadInput in;
                b.resize(std::max<size_t>(b.size(), 64));
                if (pad_decode(mine[n]->type, mine[n]->product, mine[n]->usb, b.data(), (int)b.size(), in)) heard(*mine[n], conf[n], 0, in);
            } else if (what == "state" && mine[n]) {
                PadInput in;
                std::string b, x;
                int hat = 8;
                s >> b >> hat;
                in.bits = std::strtoul(b.c_str(), nullptr, 16) | hat_bits(hat, HID_HAT);
                for (int i = 0; i < 8 && s >> x; ++i) if (x != "-") { in.axes |= 1 << i; in.axis[i] = (float)std::atof(x.c_str()); }
                if (in.axes & 1) mine[n]->sticks = true;
                heard(*mine[n], conf[n], 0, in);
            }
        }
    }
}

void pads_open() {
    if (g_look) return;
    g_look = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (const char* f = std::getenv("SF3_TEST_PADS")) { std::thread(pretender, std::string(f)).detach(); return; }
    std::thread(finder).detach();
}
void pads_look() { if (g_look) SetEvent(g_look); }
void pads_now(std::vector<PadNow>& out) {
    std::lock_guard<std::mutex> g(g_list_lock);
    for (auto& d : g_devs) {
        if (d->gone) continue;
        std::lock_guard<std::mutex> l(d->lock);
        if (!d->conf) continue;
        PadNow p{d->conf, 0, {}, d->sticks};
        for (Part& k : d->part) {
            if (k.id < 0) continue;
            p.bits |= pad_codes(d->type, k.in, k.rest, g_conf.deadzone);
            if (d->type != PT_OTHER) std::copy(k.in.stick, k.in.stick + 4, p.stick);
            else if (!k.rest.at[0] && !k.rest.at[1] && !p.stick[0] && !p.stick[1]) { p.stick[0] = k.in.axis[0]; p.stick[1] = -k.in.axis[1]; }
        }
        out.push_back(p);
    }
}
