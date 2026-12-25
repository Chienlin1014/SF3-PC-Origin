// SF3-PC-Origin - the first window of the player's build: the three scenarios and the Premium Disc, each made ready once from the player's own
// disc (a .cue image, or the real one in a drive, which is read into an image first), then started from here.
#include "sf3.h"
#include "config.h"
#include "saves_window.h"
#include "update.h"
#include "version.h"
#include "ui.h"
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <winioctl.h>
#include <ntddcdrm.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;
#pragma comment(lib, "comctl32")

struct Title { const char *id, *product; const wchar_t *name, *sub; };
static const Title kTitles[4] = {{"sc1jp", "GS-9175", L"第一部　王都的巨神", L"辛比歐斯篇"}, {"sc2jp", "GS-9188", L"第二部　被盯上的神子", L"梅迪恩篇"},
                                 {"sc3jp", "GS-9203", L"第三部　冰壁的邪神宮", L"朱里安篇"}, {"scpjp", "6106979", L"特典光碟　Premium Disc", L"特別戰鬥・鑑賞・影片・第三部重繪頭像"}};
static HWND g_wnd, g_go[4], g_make[4], g_bar, g_stop, g_saves, g_update, g_other;
static HFONT g_big, g_font, g_small, g_button;
static int g_dpi = 96;
static std::atomic<int> g_done;                     // percent, -1 nothing going on
static std::atomic<bool> g_cancel;
static std::wstring g_text = L"";
static HANDLE g_job;
enum { GO = 100, MAKE = 200, STOP = 300, SAVES = 301, UPDATE = 302, UPDATE_GO = 303, LANGUAGE = 304, FILE_ = 400, DRIVE = 500, WM_DONE = WM_APP + 1, WM_LOOKED = WM_APP + 2 };
static int px(int v) { return MulDiv(v, g_dpi, 96); }

static std::wstring wide(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
static std::string narrow(const std::wstring& w) { std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr); return s; }
static bool there(const std::string& p) { return GetFileAttributesW(wide(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::string made(int i) { return exe_dir() + "games/" + kTitles[i].id + ".sf3"; }

// ---- the disc -----------------------------------------------------------------------------------------------------
struct Result { bool ok; std::wstring text; };
static std::string product_of(const std::vector<uint8_t>& ip) { if (std::memcmp(ip.data(), "SEGA SEGASATURN ", 16)) return ""; std::string s((const char*)&ip[0x20], 10); return s.substr(0, s.find_last_not_of(' ') + 1); }

// A real disc: the data track as it is, 2048 bytes a sector, the music raw, and a CUE that says where each track begins.
static Result read_drive(wchar_t letter, std::string& cue, int& which) {
    const std::wstring dev = std::wstring(L"\\\\.\\") + letter + L":";
    HANDLE h = CreateFileW(dev.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {false, T(L"無法開啟光碟機")};
    struct Close { HANDLE h; ~Close() { CloseHandle(h); } } close{h};
    DWORD n;
    CDROM_TOC toc{};
    if (!DeviceIoControl(h, IOCTL_CDROM_READ_TOC, nullptr, 0, &toc, sizeof toc, &n, nullptr)) return {false, T(L"光碟機裡沒有可以讀取的光碟")};
    DeviceIoControl(h, FSCTL_ALLOW_EXTENDED_DASD_IO, nullptr, 0, nullptr, 0, &n, nullptr);
    auto lba = [&](int i) { const UCHAR* a = toc.TrackData[i].Address; return (uint32_t)((a[1] * 60 + a[2]) * 75 + a[3]) - 150; };
    const int tracks = toc.LastTrack - toc.FirstTrack + 1;
    uint32_t end = lba(tracks);
    GET_LENGTH_INFORMATION length{};                                       // an image that Windows shows as a drive: its table of contents is rounded
    if (tracks == 1 && DeviceIoControl(h, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &length, sizeof length, &n, nullptr)) end = (uint32_t)(length.Length.QuadPart / 2048);
    const uint32_t audio = tracks > 1 ? lba(1) : end;
    auto data = [&](uint32_t at, uint32_t count, uint8_t* to) {
        LARGE_INTEGER p; p.QuadPart = (LONGLONG)at * 2048;
        return SetFilePointerEx(h, p, nullptr, FILE_BEGIN) && ReadFile(h, to, count * 2048, &n, nullptr) && n == count * 2048;
    };
    std::vector<uint8_t> b(2352 * 32);
    if ((toc.TrackData[0].Control & 4) == 0 || !data(0, 16, b.data())) return {false, T(L"這不是遊戲光碟，或光碟無法讀取")};
    const std::string product = product_of(b);
    which = -1;
    for (int i = 0; i < 4; ++i) if (product == kTitles[i].product) which = i;
    if (which < 0) return {false, T(L"這張光碟不是《光明力量III》日文版：") + wide(product)};
    CreateDirectoryA((exe_dir() + "discs").c_str(), nullptr);
    const std::string base = exe_dir() + "discs/" + kTitles[which].id;
    ULARGE_INTEGER room;
    if (GetDiskFreeSpaceExA(exe_dir().c_str(), &room, nullptr, nullptr) && room.QuadPart < (uint64_t)end * 2352 + (200u << 20)) return {false, T(L"硬碟空間不足，讀取光碟約需要 800 MB")};
    FILE *fd = std::fopen((base + "-data.bin").c_str(), "wb"), *fa = tracks > 1 ? std::fopen((base + "-music.bin").c_str(), "wb") : nullptr;
    struct Files { FILE *a, *b; ~Files() { if (a) std::fclose(a); if (b) std::fclose(b); } } files{fd, fa};
    if (!fd || (tracks > 1 && !fa)) return {false, T(L"無法在程式資料夾裡建立檔案")};
    uint32_t bad = 0;
    for (uint32_t at = 0; at < audio;) {
        if (g_cancel) return {false, L""};
        uint32_t c = std::min(16u, audio - at);
        if (!data(at, c, b.data()))
            for (uint32_t k = 0; k < c; ++k) {
                bool ok = false;
                for (int t = 0; t < 4 && !ok; ++t) ok = data(at + k, 1, &b[k * 2048]);
                if (ok) continue;
                std::memset(&b[k * 2048], 0, 2048);
                if (at + k + 152 < audio) return {false, T(L"光碟有無法讀取的地方，請清潔光碟後再試")};     // the gap before the music holds nothing
            }
        if (std::fwrite(b.data(), 2048, c, fd) != c) return {false, T(L"寫入檔案失敗，請確認硬碟空間")};
        at += c;
        g_done = (int)((uint64_t)at * 60 / end);
    }
    for (uint32_t at = audio; at < end && fa;) {
        if (g_cancel) return {false, L""};
        uint32_t c = std::min(16u, end - at);
        RAW_READ_INFO r{};
        auto music = [&](uint32_t from, uint32_t count, uint8_t* to) {
            r.DiskOffset.QuadPart = (LONGLONG)from * 2048; r.SectorCount = count; r.TrackMode = CDDA;
            return DeviceIoControl(h, IOCTL_CDROM_RAW_READ, &r, sizeof r, to, count * 2352, &n, nullptr) && n == count * 2352;
        };
        if (!music(at, c, b.data()))
            for (uint32_t k = 0; k < c; ++k) {
                bool ok = false;
                for (int t = 0; t < 4 && !ok; ++t) ok = music(at + k, 1, &b[k * 2352]);
                if (!ok) { std::memset(&b[k * 2352], 0, 2352); ++bad; }                         // a moment of silence
            }
        if (std::fwrite(b.data(), 2352, c, fa) != c) return {false, T(L"寫入檔案失敗，請確認硬碟空間")};
        at += c;
        g_done = (int)((uint64_t)at * 60 / end);
    }
    FILE* f = std::fopen((base + ".cue").c_str(), "w");
    if (!f) return {false, T(L"無法在程式資料夾裡建立檔案")};
    std::fprintf(f, "FILE \"%s-data.bin\" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n", kTitles[which].id);
    if (fa) std::fprintf(f, "FILE \"%s-music.bin\" BINARY\n", kTitles[which].id);
    for (int i = 1; i < tracks; ++i) { uint32_t o = lba(i) - audio; std::fprintf(f, "  TRACK %02d AUDIO\n    INDEX 01 %02u:%02u:%02u\n", i + 1, o / 4500, o / 75 % 60, o % 75); }
    std::fclose(f);
    cue = base + ".cue";
    return {true, bad > 75 ? T(L"音樂有部分讀不到，會是無聲的") : L""};
}

// ---- the converter: its own copy of Python runs converter/*.py ------------------------------------------------------
static Result run_python(const std::string& args, int from) {
    const std::string dir = exe_dir();
    std::string py = dir + "converter/python/python.exe";
    if (!there(py)) return {false, T(L"找不到 converter 資料夾裡的轉換程式，請重新解壓縮完整的檔案")};
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE r, w;
    CreatePipe(&r, &w, &sa, 0);
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = w;
    PROCESS_INFORMATION pi{};
    SetEnvironmentVariableW(L"SF3_UI", g_ui ? L"ja" : nullptr);                 // what it says when it fails (converter/say.py)
    std::wstring cmd = wide("\"" + py + "\" -X utf8 -B " + args);
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, wide(dir).c_str(), &si, &pi);
    CloseHandle(w);
    if (!ok) { CloseHandle(r); return {false, T(L"無法啟動轉換程式")}; }
    g_job = CreateJobObjectW(nullptr, nullptr);             // so its helpers end with it
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    AssignProcessToJobObject(g_job, pi.hProcess);
    ResumeThread(pi.hThread);
    std::string line, all, error;
    char buf[512];
    DWORD n;
    while (ReadFile(r, buf, sizeof buf, &n, nullptr) && n) {
        all.append(buf, n);
        for (DWORD i = 0; i < n; ++i) {
            if (buf[i] != '\n') { line += buf[i]; continue; }
            int p;
            if (std::sscanf(line.c_str(), "PROGRESS %d", &p) == 1) g_done = from + p * (100 - from) / 100;
            if (line.rfind("ERROR ", 0) == 0) error = line.substr(6);
            line.clear();
        }
        if (g_cancel) TerminateJobObject(g_job, 1);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(r); CloseHandle(g_job);
    if (!code) return {true, L""};
    CreateDirectoryA((dir + "logs").c_str(), nullptr);
    if (FILE* f = std::fopen((dir + "logs/convert.txt").c_str(), "wb")) { std::fwrite(all.data(), 1, all.size(), f); std::fclose(f); }
    while (!error.empty() && (error.back() == '\r' || error.back() == ' ')) error.pop_back();
    return {false, g_cancel ? L"" : !error.empty() ? wide(error) : T(L"轉換失敗，詳細紀錄在 logs\\convert.txt")};
}

static std::string text_of_cue(const std::string& cue) {                 // the first sectors of the image: which disc it is
    std::string out;
    FILE* f = _wfopen(wide(cue).c_str(), L"rb");
    if (!f) return out;
    std::string t; char b[4096]; size_t n;
    while ((n = std::fread(b, 1, sizeof b, f)) > 0 && t.size() < 65536) t.append(b, n);
    std::fclose(f);
    size_t a = t.find('"'), e = t.find('"', a + 1);
    if (e == std::string::npos) return out;
    std::string bin = cue.substr(0, cue.find_last_of("/\\") + 1) + t.substr(a + 1, e - a - 1);
    f = _wfopen(wide(bin).c_str(), L"rb");
    if (!f) for (const char* x : {".bin", ".BIN", ".img"}) if (!f) f = _wfopen(wide(cue.substr(0, cue.rfind('.')) + x).c_str(), L"rb");
    if (!f) return out;
    std::vector<uint8_t> ip(256 + 16);
    std::fread(ip.data(), 1, ip.size(), f); std::fclose(f);
    if (std::memcmp(ip.data(), "SEGA", 4)) ip.erase(ip.begin(), ip.begin() + 16);
    return product_of(ip);
}

static Result make(std::string cue, wchar_t drive) {
    int which = -1, from = 0;
    std::wstring note;
    if (drive) {
        g_text = T(L"正在讀取光碟，約需要 5 到 15 分鐘…");
        Result r = read_drive(drive, cue, which);
        if (!r.ok) return r;
        note = r.text; from = 60;
    } else {
        std::string p = text_of_cue(cue);
        for (int i = 0; i < 4; ++i) if (p == kTitles[i].product) which = i;
        if (which < 0) return {false, p.empty() ? T(L"無法讀取這個映像檔") : T(L"這不是《光明力量III》日文版的光碟：") + wide(p)};
    }
    g_text = std::wstring(T(L"正在轉換　")) + T(kTitles[which].name) + L" …";
    const std::string dir = exe_dir();
    CreateDirectoryA((dir + "games").c_str(), nullptr);
    auto q = [](const std::string& s) { return " \"" + s + "\""; };
    Result r = run_python(q(dir + "converter/convert.py") + q(dir + "games/" + kTitles[which].id + ".json") + q(cue) + q(made(which)), from);
    if (!r.ok) return r;
    g_conf.discs[which] = cue;
    config_save();
    // Scenario 3 and the Premium Disc, whichever comes second: the redrawn portraits, which is a moment's work.
    if (which >= 2 && there(made(5 - which)) && !g_conf.discs[5 - which].empty() && there(g_conf.discs[5 - which])) {
        const bool ok = run_python(q(dir + "converter/faces.py") + q(g_conf.discs[2]) + q(g_conf.discs[3]) + q(dir + "games/sc3jp.faces"), 99).ok;
        if (g_cancel) return {false, L""};
        note += (note.empty() ? L"" : L"；") + std::wstring(ok ? T(L"第三部已可在「畫面」選單切換重繪頭像") : T(L"第三部的重繪頭像沒有做成"));
    }
    // Scenario 2 and one of those two, the Premium Disc first: the Blood Rain force as they look there, for the challenge in the temple.
    const int look = there(g_conf.discs[3]) ? 3 : 2;
    if (which >= 1 && there(made(1)) && !g_conf.discs[1].empty() && there(g_conf.discs[1]) && !g_conf.discs[look].empty() && there(g_conf.discs[look])) {
        const bool ok = run_python(q(dir + "converter/blood.py") + q(g_conf.discs[1]) + q(g_conf.discs[look]) + q(dir + "games/sc2jp.blood"), 99).ok;
        if (g_cancel) return {false, L""};
        if (!ok) note += (note.empty() ? L"" : L"；") + std::wstring(T(L"第二部血雨部隊挑戰的造型沒有做成，會用原來的造型"));
    }
    return {true, T(kTitles[which].name) + std::wstring(T(L"　轉換完成，可以開始遊戲了")) + (note.empty() ? L"" : L"（" + note + L"）")};
}

// ---- the window ---------------------------------------------------------------------------------------------------
static void refresh() {
    const bool busy = g_done >= 0;
    for (int i = 0; i < 4; ++i) {
        const bool ok = there(made(i));
        EnableWindow(g_go[i], ok && !busy);
        EnableWindow(g_make[i], !busy);
        SetWindowTextW(g_make[i], ok ? T(L"重新轉換…") : T(L"從光碟轉換…"));
    }
    ShowWindow(g_bar, busy ? SW_SHOW : SW_HIDE); ShowWindow(g_stop, busy ? SW_SHOW : SW_HIDE); ShowWindow(g_saves, busy ? SW_HIDE : SW_SHOW); ShowWindow(g_update, busy ? SW_HIDE : SW_SHOW);
    EnableWindow(g_other, !busy);
    SetWindowTextW(g_update, update_worth_saying() ? (T(L"有新版 v") + wide(g_release.version) + L"…").c_str() : T(L"檢查更新…"));
    InvalidateRect(g_wnd, nullptr, TRUE);
}
static void speak() {                               // everything in the language that is on
    auto font = [](HFONT& f, int size, int weight) { if (f) DeleteObject(f); f = CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, ui_font()); };
    font(g_big, 24, 700); font(g_font, 17, 700); font(g_small, 13, 400); font(g_button, 14, 400);
    for (int i = 0; i < 4; ++i) SetWindowTextW(g_go[i], T(L"開始遊戲"));
    SetWindowTextW(g_stop, T(L"取消")); SetWindowTextW(g_saves, T(L"匯入存檔…"));
    SetWindowTextW(g_other, g_ui ? L"中文" : L"日本語");
    EnumChildWindows(g_wnd, [](HWND h, LPARAM) -> BOOL { SendMessageW(h, WM_SETFONT, (WPARAM)g_button, TRUE); return TRUE; }, 0);
    refresh();
}
static void work(std::function<Result()> f) {
    g_done = 0; g_cancel = false; g_text = T(L"準備中…");
    refresh();
    SetTimer(g_wnd, 1, 100, nullptr);
    std::thread([=] { auto* r = new Result(f()); PostMessageW(g_wnd, WM_DONE, 0, (LPARAM)r); }).detach();
}
static void begin(std::string cue, wchar_t drive) { work([=] { return make(cue, drive); }); }
static bool g_updated;                              // the new version has started: this one ends
static Result update() {
    UpdateWork w;
    w.say = [](int percent, const wchar_t* text) { g_done = percent; if (text) g_text = text; };
    w.cancelled = [] { return (bool)g_cancel; };
    w.python = [](const std::string& args, std::wstring& error) { Result r = run_python(args, 80); error = r.text; return r.ok; };
    std::wstring error;
    g_updated = update_do(w, error);
    return {g_updated, error};
}
static void pick(int i) {
    ComPtr<IFileOpenDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return;
    COMDLG_FILTERSPEC s{T(L"光碟映像（*.cue）"), L"*.cue"};
    d->SetFileTypes(1, &s);
    d->SetTitle((T(L"選擇你自己的光碟映像：") + std::wstring(T(kTitles[i].name))).c_str());
    ComPtr<IShellItem> it;
    PWSTR p;
    if (FAILED(d->Show(g_wnd)) || FAILED(d->GetResult(&it)) || FAILED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) return;
    begin(narrow(p), 0);
    CoTaskMemFree(p);
}
static void source_menu(int i) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, FILE_ + i, T(L"選擇映像檔（.cue）…"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    int found = 0;
    for (wchar_t c = L'A'; c <= L'Z'; ++c) {
        std::wstring root = std::wstring(1, c) + L":\\";
        if (GetDriveTypeW(root.c_str()) != DRIVE_CDROM) continue;
        ++found;
        AppendMenuW(m, MF_STRING, DRIVE + c, (T(L"讀取光碟機 ") + std::wstring(1, c) + T(L": 裡的光碟")).c_str());
    }
    if (!found) AppendMenuW(m, MF_STRING | MF_GRAYED, 1, T(L"（這台電腦沒有光碟機）"));
    RECT r;
    GetWindowRect(g_make[i], &r);
    TrackPopupMenu(m, TPM_RIGHTALIGN, r.right, r.bottom, 0, g_wnd, nullptr);
    DestroyMenu(m);
}
bool sf3_start(const std::string& args) {                    // this program again
    wchar_t me[2048];
    GetModuleFileNameW(nullptr, me, 2048);
    std::wstring c = L"\"" + std::wstring(me) + L"\" " + wide(args);
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(me, c.data(), nullptr, nullptr, FALSE, 0, nullptr, wide(exe_dir()).c_str(), &si, &pi)) return false;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}

static const int kW = 660, kRow = 78, kTop = 92, kH = kTop + 4 * kRow + 84;
static void paint(HDC d) {
    RECT all;
    GetClientRect(g_wnd, &all);
    auto fill = [&](RECT r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); FillRect(d, &r, b); DeleteObject(b); };
    auto text = [&](int x, int y, int w, const std::wstring& s, HFONT f, COLORREF c) {
        RECT r{px(x), px(y), px(x + w), px(y + 60)};
        SelectObject(d, f); SetTextColor(d, c);
        DrawTextW(d, s.c_str(), -1, &r, DT_NOPREFIX | DT_WORDBREAK | DT_END_ELLIPSIS);
    };
    SetBkMode(d, TRANSPARENT);
    fill(all, RGB(245, 246, 250));
    fill({0, 0, all.right, px(72)}, RGB(24, 38, 92));
    text(24, 12, 600, T(L"SF3-PC-Origin　光明力量III"), g_big, RGB(255, 255, 255));
    text(kW - 80, 20, 70, L"v" + wide(SF3_VERSION), g_small, RGB(196, 206, 240));
    text(24, 46, 600, T(L"非官方的 PC 轉換程式。每一片只要用你自己的光碟或映像檔轉換一次，之後直接開始遊戲"), g_small, RGB(196, 206, 240));
    for (int i = 0; i < 4; ++i) {
        const int y = kTop + i * kRow;
        fill({px(16), px(y), px(kW - 16), px(y + kRow - 10)}, RGB(255, 255, 255));
        const bool ok = there(made(i));
        fill({px(16), px(y), px(20), px(y + kRow - 10)}, ok ? RGB(46, 125, 80) : RGB(170, 176, 196));
        text(34, y + 10, 330, T(kTitles[i].name), g_font, RGB(20, 24, 40));
        text(34, y + 38, 330, std::wstring(T(kTitles[i].sub)) + (ok ? T(L"　已可使用") : T(L"　尚未轉換")), g_small, ok ? RGB(46, 125, 80) : RGB(110, 116, 136));
    }
    text(20, kTop + 4 * kRow + (g_done >= 0 ? 0 : 6), g_done >= 0 ? kW - 40 : kW - 370, g_text, g_small, RGB(60, 66, 90));
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT p;
        HDC d = BeginPaint(w, &p);
        RECT r; GetClientRect(w, &r);
        HDC o = CreateCompatibleDC(d); HBITMAP bm = CreateCompatibleBitmap(d, r.right, r.bottom); SelectObject(o, bm);
        paint(o);
        BitBlt(d, 0, 0, r.right, r.bottom, o, 0, 0, SRCCOPY);
        DeleteDC(o); DeleteObject(bm);
        EndPaint(w, &p);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: {
        SendMessageW(g_bar, PBM_SETPOS, std::max(0, (int)g_done), 0);
        static std::wstring last;
        if (last != g_text) { last = g_text; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    }
    case WM_DONE: {
        Result* r = (Result*)b;
        KillTimer(w, 1);
        g_done = -1;
        if (g_updated) { delete r; DestroyWindow(w); return 0; }
        g_text = r->ok || !r->text.empty() ? r->text : T(L"已取消");
        refresh();
        if (!r->ok && !r->text.empty()) MessageBoxW(w, r->text.c_str(), L"SF3-PC-Origin", MB_OK | MB_ICONINFORMATION);
        delete r;
        return 0;
    }
    case WM_LOOKED:
        if (g_done >= 0) return 0;
        if (update_worth_saying() && g_text.empty()) g_text = T(L"有新版可以更新，按右邊的按鈕看更新內容");
        update_window_fill();
        refresh();
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(a);
        if (id >= GO && id < GO + 4) {
            const std::string disc = g_conf.discs[id - GO];
            if (disc.empty() || !there(disc)) { MessageBoxW(w, T(L"找不到轉換時使用的映像檔，請按「重新轉換」再選一次。"), L"SF3-PC-Origin", MB_OK | MB_ICONINFORMATION); return 0; }
            if (sf3_start("--game \"" + made(id - GO) + "\"")) DestroyWindow(w);
        } else if (id >= MAKE && id < MAKE + 4) source_menu(id - MAKE);
        else if (id == SAVES) saves_window_open(w);
        else if (id == UPDATE) { if (g_update_state == UPDATE_NONE) update_look(w, WM_LOOKED); update_window_open(w, UPDATE_GO, WM_LOOKED); }
        else if (id == UPDATE_GO) { if (g_done < 0 && g_update_state == UPDATE_NEW) work(update); }
        else if (id == LANGUAGE) {                  // the game follows; its own menu can set the two apart
            g_ui = g_conf.ui = !g_ui; g_conf.lang = !g_ui;
            config_save();
            g_text.clear();
            speak();
            if (g_update_state == UPDATE_NEW) update_look(w, WM_LOOKED);              // what is new, in this language
        }
        else if (id == STOP) { g_cancel = true; g_text = T(L"正在取消…"); }
        else if (id >= FILE_ && id < FILE_ + 4) pick(id - FILE_);
        else if (id > DRIVE && id < DRIVE + 128) begin("", (wchar_t)(id - DRIVE));
        return 0;
    }
    case WM_CLOSE:
        if (g_update_swapping) { MessageBeep(MB_ICONINFORMATION); return 0; }       // a moment more
        if (g_done >= 0 && MessageBoxW(w, T(L"還在進行中，要取消並離開嗎？"), L"SF3-PC-Origin", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
        if (g_update_swapping) return 0;            // it went on while the question stood there
        g_cancel = true;
        DestroyWindow(w);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, a, b);
}

int sf3_launcher() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    config_load();
    g_done = -1;
    g_text = update_begin();
    INITCOMMONCONTROLSEX ic{sizeof ic, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    WNDCLASSW c{};
    c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"SF3-PC-OriginLauncher"; c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
    RegisterClassW(&c);
    g_dpi = (int)GetDpiForSystem();
    RECT r{0, 0, px(kW), px(kH)};
    const DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&r, st, FALSE, 0, g_dpi);
    const int ww = r.right - r.left, wh = r.bottom - r.top;
    g_wnd = CreateWindowW(L"SF3-PC-OriginLauncher", L"SF3-PC-Origin", st, (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, nullptr, nullptr, c.hInstance, nullptr);
    auto button = [&](int id, int x, int y, int w, int h = 34) {
        return CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, px(x), px(y), px(w), px(h), g_wnd, (HMENU)(INT_PTR)id, c.hInstance, nullptr);
    };
    for (int i = 0; i < 4; ++i) {
        const int y = kTop + i * kRow + 17;
        g_go[i] = button(GO + i, kW - 270, y, 108);
        g_make[i] = button(MAKE + i, kW - 154, y, 124);
    }
    g_bar = CreateWindowW(PROGRESS_CLASSW, nullptr, WS_CHILD, px(20), px(kTop + 4 * kRow + 30), px(kW - 160), px(22), g_wnd, nullptr, c.hInstance, nullptr);
    g_stop = button(STOP, kW - 126, kTop + 4 * kRow + 24, 108);
    g_saves = button(SAVES, kW - 176, kTop + 4 * kRow + 24, 160);
    g_update = button(UPDATE, kW - 334, kTop + 4 * kRow + 24, 150);
    g_other = button(LANGUAGE, kW - 176, 13, 84, 28);
    speak();
    ShowWindow(g_wnd, SW_SHOW);
    update_started();
    if (g_conf.update_check) update_look(g_wnd, WM_LOOKED);
    if (const char* s = std::getenv("SF3_LAUNCHER_CUE")) begin(s, 0);        // for tests
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) if (!(saves_window() && IsDialogMessageW(saves_window(), &m)) && !(update_window() && IsDialogMessageW(update_window(), &m)) && !IsDialogMessageW(g_wnd, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
