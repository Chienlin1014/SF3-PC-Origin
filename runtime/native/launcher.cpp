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
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;
#pragma comment(lib, "comctl32")

struct Title { const char *id, *product; const wchar_t *name, *sub; };
static const Title kTitles[4] = {{"sc1jp", "GS-9175", L"第一部　王都的巨神", L"辛比歐斯篇"}, {"sc2jp", "GS-9188", L"第二部　被盯上的神子", L"梅迪恩篇"},
                                 {"sc3jp", "GS-9203", L"第三部　冰壁的邪神宮", L"朱里安篇"}, {"scpjp", "6106979", L"特典光碟　Premium Disc", L"特別戰鬥・鑑賞・影片・第三部重繪頭像"}};
static HWND g_wnd, g_go[4], g_make[4], g_bar, g_stop, g_saves, g_update, g_other, g_all;
static HFONT g_big, g_font, g_small, g_button;
static int g_dpi = 96;
static std::atomic<int> g_done;                     // percent, -1 nothing going on
static std::atomic<bool> g_cancel;
static std::wstring g_text = L"";                   // through say() and said() only: the worker writes it, the window reads it
static std::mutex g_text_lock;
static HANDLE g_job;
enum { GO = 100, MAKE = 200, STOP = 300, SAVES = 301, UPDATE = 302, UPDATE_GO = 303, LANGUAGE = 304, ALL = 305, ALL_FILES = 306, ALL_DRIVES = 307, FILE_ = 400, DRIVE = 500,
       WM_DONE = WM_APP + 1, WM_LOOKED = WM_APP + 2, WM_ASK = WM_APP + 3, ASK_LATER = -1 };
static int px(int v) { return MulDiv(v, g_dpi, 96); }

static std::wstring wide(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
static std::string narrow(const std::wstring& w) { std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr); return s; }
static bool there(const std::string& p) { return GetFileAttributesW(wide(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
static void say(const std::wstring& s) { std::lock_guard<std::mutex> l(g_text_lock); g_text = s; }
static std::wstring said() { std::lock_guard<std::mutex> l(g_text_lock); return g_text; }
static std::string made(int i) { return exe_dir() + "games/" + kTitles[i].id + ".sf3"; }

// ---- the disc -----------------------------------------------------------------------------------------------------
struct Result { bool ok; std::wstring text, note, box; bool flaw = false; int which = -1; };      // note: what else make() has to say, flaw: and it is nothing good; box: in a message, whatever ok is
struct Run { bool on, logged; int which; double at, to; std::wstring head; };                       // several discs in one go: which one it is at, and its part of the bar
static Run g_run;                                                                                   // the worker's own
static std::atomic<bool> g_run_on;                                                                  // the same for the window's thread
static void percent(int p) { g_done = g_run.on ? std::max((int)g_done, (int)(g_run.at + (g_run.to - g_run.at) * p / 100 + .001)) : p; }
static int title_of(const std::string& product) { for (int i = 0; i < 4; ++i) if (product == kTitles[i].product) return i; return -1; }
static std::string product_of(const std::vector<uint8_t>& ip) { if (std::memcmp(ip.data(), "SEGA SEGASATURN ", 16)) return ""; std::string s((const char*)&ip[0x20], 10); return s.substr(0, s.find_last_not_of(' ') + 1); }

static std::string bin_of_cue(const std::string& cue) {
    FILE* f = _wfopen(wide(cue).c_str(), L"rb");
    if (!f) return "";
    std::string t; char b[4096]; size_t n;
    while ((n = std::fread(b, 1, sizeof b, f)) > 0 && t.size() < 65536) t.append(b, n);
    std::fclose(f);
    size_t a = t.find('"'), e = t.find('"', a + 1);
    if (e == std::string::npos) return "";
    std::string bin = cue.substr(0, cue.find_last_of("/\\") + 1) + t.substr(a + 1, e - a - 1);
    if (!there(bin)) for (const char* x : {".img", ".BIN", ".bin"}) if (there(cue.substr(0, cue.rfind('.')) + x)) bin = cue.substr(0, cue.rfind('.')) + x;
    return bin;
}
static std::string text_of_cue(const std::string& cue) {                 // the first sectors of the image: which disc it is
    const std::string bin = bin_of_cue(cue);
    FILE* f = bin.empty() ? nullptr : _wfopen(wide(bin).c_str(), L"rb");
    if (!f) return "";
    std::vector<uint8_t> ip(256 + 16);
    std::fread(ip.data(), 1, ip.size(), f); std::fclose(f);
    if (std::memcmp(ip.data(), "SEGA", 4)) ip.erase(ip.begin(), ip.begin() + 16);
    return product_of(ip);
}

// For tests SF3_TEST_DRIVES=A|B stands for drives called 0, 1...: a cue, or a folder with one in it (without: an empty drive). Only its data track is read.
static std::vector<std::string> split(const char* s) { std::vector<std::string> v(1); for (; *s; ++s) if (*s == '|') v.emplace_back(); else v.back() += *s; return v; }
static std::vector<wchar_t> drives() {
    std::vector<wchar_t> v;
    if (const char* s = std::getenv("SF3_TEST_DRIVES")) { for (size_t i = 0; i < split(s).size(); ++i) v.push_back((wchar_t)(L'0' + i)); return v; }
    for (wchar_t c = L'A'; c <= L'Z'; ++c) if (GetDriveTypeW((std::wstring(1, c) + L":\\").c_str()) == DRIVE_CDROM) v.push_back(c);
    return v;
}
static std::string test_drive(wchar_t letter) {
    std::string p = split(std::getenv("SF3_TEST_DRIVES"))[letter - L'0'];
    if (GetFileAttributesW(wide(p).c_str()) & FILE_ATTRIBUTE_DIRECTORY) {
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW(wide(p + "/*.cue").c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) return "";
        FindClose(h);
        p += "/" + narrow(f.cFileName);
    }
    return bin_of_cue(p);
}

// A real disc: the data track as it is, 2048 bytes a sector, the music raw, and a CUE that says where each track begins.
// look: only which disc it is; which stays -2 when nothing could be read at all (no disc, or not turning yet).
static Result read_drive(wchar_t letter, std::string& cue, int& which, bool look = false) {
    which = -2;
    const bool test = letter < L'A';
    const std::wstring dev = test ? wide(test_drive(letter)) : std::wstring(L"\\\\.\\") + letter + L":";
    HANDLE h = CreateFileW(dev.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {false, T(L"無法開啟光碟機")};
    struct Close { HANDLE h; ~Close() { CloseHandle(h); } } close{h};
    DWORD n;
    CDROM_TOC toc{};
    if (test) { toc.FirstTrack = toc.LastTrack = 1; toc.TrackData[0].Control = 4; }
    else if (!DeviceIoControl(h, IOCTL_CDROM_READ_TOC, nullptr, 0, &toc, sizeof toc, &n, nullptr)) return {false, T(L"光碟機裡沒有可以讀取的光碟")};
    DeviceIoControl(h, FSCTL_ALLOW_EXTENDED_DASD_IO, nullptr, 0, nullptr, 0, &n, nullptr);
    auto lba = [&](int i) { const UCHAR* a = toc.TrackData[i].Address; return (uint32_t)((a[1] * 60 + a[2]) * 75 + a[3]) - 150; };
    const int tracks = toc.LastTrack - toc.FirstTrack + 1;
    uint32_t end = lba(tracks);
    GET_LENGTH_INFORMATION length{};                                       // an image that Windows shows as a drive: its table of contents is rounded
    if (tracks == 1 && DeviceIoControl(h, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &length, sizeof length, &n, nullptr)) end = (uint32_t)(length.Length.QuadPart / 2048);
    auto data = [&](uint32_t at, uint32_t count, uint8_t* to) {
        LARGE_INTEGER p; p.QuadPart = (LONGLONG)at * (test ? 2352 : 2048);
        if (test) {
            std::vector<uint8_t> raw(count * 2352);
            if (!SetFilePointerEx(h, p, nullptr, FILE_BEGIN) || !ReadFile(h, raw.data(), count * 2352, &n, nullptr) || n != count * 2352) return false;
            for (uint32_t k = 0; k < count; ++k) std::memcpy(to + k * 2048, &raw[k * 2352 + 16], 2048);
            return true;
        }
        return (bool)(SetFilePointerEx(h, p, nullptr, FILE_BEGIN) && ReadFile(h, to, count * 2048, &n, nullptr) && n == count * 2048);
    };
    std::vector<uint8_t> b(2352 * 32);
    if (test && data(16, 1, b.data())) std::memcpy(&end, &b[80], 4);          // as long as its file system says
    const uint32_t audio = tracks > 1 ? lba(1) : end;
    if ((toc.TrackData[0].Control & 4) == 0 || !data(0, 16, b.data())) return {false, T(L"這不是遊戲光碟，或光碟無法讀取")};
    const std::string product = product_of(b);
    which = title_of(product);
    if (which < 0) return {false, T(L"這張光碟不是《光明力量III》日文版：") + wide(product)};
    if (look) return {true, L""};
    CreateDirectoryA((exe_dir() + "discs").c_str(), nullptr);
    const std::string base = exe_dir() + "discs/" + kTitles[which].id;
    ULARGE_INTEGER room;
    if (GetDiskFreeSpaceExA(exe_dir().c_str(), &room, nullptr, nullptr) && room.QuadPart < (uint64_t)end * 2352 + (200u << 20)) return {false, T(L"硬碟空間不足，讀取光碟約需要 800 MB")};
    // Among several discs an image that is there already stays until the new one is complete: whoever cancels goes on playing from it.
    const std::string part = g_run.on ? ".new" : "", names[2] = {base + "-data.bin", base + "-music.bin"};
    FILE *fd = std::fopen((names[0] + part).c_str(), "wb"), *fa = tracks > 1 ? std::fopen((names[1] + part).c_str(), "wb") : nullptr;
    struct Files {
        FILE *a, *b; std::string drop[2];
        bool close() { bool ok = true; for (FILE** f : {&a, &b}) if (*f) { ok &= !std::fclose(*f); *f = nullptr; } return ok; }
        ~Files() { close(); for (auto& d : drop) if (!d.empty()) DeleteFileW(wide(d).c_str()); }
    } files{fd, fa, {g_run.on ? names[0] + part : "", g_run.on && fa ? names[1] + part : ""}};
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
        percent((int)((uint64_t)at * 60 / end));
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
        percent((int)((uint64_t)at * 60 / end));
    }
    if (g_run.on) {
        if (!files.close()) return {false, T(L"寫入檔案失敗，請確認硬碟空間")};
        for (int i = 0; i < (tracks > 1 ? 2 : 1); ++i) if (!MoveFileExW(wide(names[i] + part).c_str(), wide(names[i]).c_str(), MOVEFILE_REPLACE_EXISTING)) return {false, T(L"無法在程式資料夾裡建立檔案")};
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
    auto wait = [&] {                                       // among several discs giving up does not wait until it says something again
        while (g_run.on && !g_cancel && PeekNamedPipe(r, nullptr, 0, nullptr, &n, nullptr) && !n) Sleep(20);
        if (g_run.on && g_cancel) TerminateJobObject(g_job, 1);
        return true;
    };
    while (wait() && ReadFile(r, buf, sizeof buf, &n, nullptr) && n) {
        all.append(buf, n);
        for (DWORD i = 0; i < n; ++i) {
            if (buf[i] != '\n') { line += buf[i]; continue; }
            int p;
            if (std::sscanf(line.c_str(), "PROGRESS %d", &p) == 1) percent(from + p * (100 - from) / 100);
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
    if (g_run.on && g_cancel) return {false, L""};
    if (FILE* f = std::fopen((dir + "logs/convert.txt").c_str(), g_run.on && g_run.logged ? "ab" : "wb")) {          // several discs: every failure of them
        if (g_run.on) { std::fprintf(f, "==== %s ====\r\n", narrow(T(kTitles[g_run.which].name)).c_str()); g_run.logged = true; }
        std::fwrite(all.data(), 1, all.size(), f); std::fclose(f);
    }
    while (!error.empty() && (error.back() == '\r' || error.back() == ' ')) error.pop_back();
    return {false, g_cancel ? L"" : !error.empty() ? wide(error) : T(L"轉換失敗，詳細紀錄在 logs\\convert.txt")};
}

static Result make(std::string cue, wchar_t drive) {
    int which = -1, from = 0;
    bool flaw = false;
    std::wstring note;
    if (drive) {
        say(g_run.head + T(L"正在讀取光碟，約需要 5 到 15 分鐘…"));
        Result r = read_drive(drive, cue, which);
        if (!r.ok) return r;
        note = r.text; from = 60; flaw = !note.empty();
    } else {
        std::string p = text_of_cue(cue);
        which = title_of(p);
        if (which < 0) return {false, p.empty() ? T(L"無法讀取這個映像檔") : T(L"這不是《光明力量III》日文版的光碟：") + wide(p)};
    }
    if (g_run.on) g_run.which = which;
    say(g_run.head + T(L"正在轉換　") + T(kTitles[which].name) + L" …");
    const std::string dir = exe_dir();
    CreateDirectoryA((dir + "games").c_str(), nullptr);
    auto q = [](const std::string& s) { return " \"" + s + "\""; };
    Result r = run_python(q(dir + "converter/convert.py") + q(dir + "games/" + kTitles[which].id + ".json") + q(cue) + q(made(which)), from);
    r.which = which;
    if (!r.ok) return r;
    g_conf.discs[which] = cue;
    config_save();
    // Scenario 3 and the Premium Disc, whichever comes second: the redrawn portraits, which is a moment's work.
    if (which >= 2 && there(made(5 - which)) && !g_conf.discs[5 - which].empty() && there(g_conf.discs[5 - which])) {
        const bool ok = run_python(q(dir + "converter/faces.py") + q(g_conf.discs[2]) + q(g_conf.discs[3]) + q(dir + "games/sc3jp.faces"), 99).ok;
        if (g_cancel) return {false, L""};
        flaw |= !ok;
        note += (note.empty() ? L"" : L"；") + std::wstring(ok ? T(L"第三部已可在「畫面」選單切換重繪頭像") : T(L"第三部的重繪頭像沒有做成"));
    }
    // Scenario 2 and one of those two, the Premium Disc first: the Blood Rain force as they look there, for the challenge in the temple.
    const int look = there(g_conf.discs[3]) ? 3 : 2;
    if (which >= 1 && there(made(1)) && !g_conf.discs[1].empty() && there(g_conf.discs[1]) && !g_conf.discs[look].empty() && there(g_conf.discs[look])) {
        const bool ok = run_python(q(dir + "converter/blood.py") + q(g_conf.discs[1]) + q(g_conf.discs[look]) + q(dir + "games/sc2jp.blood"), 99).ok;
        if (g_cancel) return {false, L""};
        flaw |= !ok;
        if (!ok) note += (note.empty() ? L"" : L"；") + std::wstring(T(L"第二部血雨部隊挑戰的造型沒有做成，會用原來的造型"));
    }
    r.note = note; r.flaw = flaw;
    r.text = T(kTitles[which].name) + std::wstring(T(L"　轉換完成，可以開始遊戲了")) + (note.empty() ? L"" : L"（" + note + L"）");
    return r;
}

// ---- several discs, one after another -------------------------------------------------------------------------------
static int ask(const std::wstring& text, UINT buttons) {               // by the window's thread; 0 or IDCANCEL when the window went away or the player gave up
    LRESULT a = IDCANCEL;
    while (!g_cancel && (a = SendMessageW(g_wnd, WM_ASK, buttons, (LPARAM)text.c_str())) == ASK_LATER) Sleep(50);
    return g_cancel ? IDCANCEL : (int)a;
}
static std::wstring count(const wchar_t* text, int a, int b = 0) { wchar_t s[200]; swprintf(s, 200, T(text), a, b); return s; }

static Result make_all(const std::vector<std::string>& cues, bool in_drives) {
    g_run = {true}; g_run_on = true;
    struct End { ~End() { g_run = {}; g_run_on = false; } } end;
    struct Disc { bool found, done, planned; std::string cue; wchar_t drive; std::wstring bad, note; } t[4]{};
    std::vector<std::wstring> odd;                                      // what was chosen and is not converted, and why
    bool missing_only = false, flaw = false, seen = false, offered = false;
    auto name = [](int i) { return std::wstring(T(kTitles[i].name)); };
    auto wanted = [&](int i) { return t[i].found && !t[i].done && !(missing_only && there(made(i))); };
    for (int round = 0;; ++round) {
        for (auto& x : t) x.found = x.planned = false;
        if (in_drives) {
            say(T(L"正在查看光碟機裡的光碟…"));
            // A disc just put in needs its time until it can be read: look again for a while if there is a drive that says nothing.
            for (int second = 0; !g_cancel; ++second) {
                bool silent = false, any = false;
                for (wchar_t c : drives()) {
                    std::string cue; int which;
                    if (g_cancel) break;
                    read_drive(c, cue, which, true);
                    silent |= which == -2 && c >= L'A';
                    if (which >= 0 && !t[which].found) { t[which].found = true; t[which].drive = c; }
                }
                for (int i = 0; i < 4; ++i) any |= wanted(i);
                if (any || !silent || second >= 10) break;
                Sleep(1000);
            }
        } else for (auto& c : cues) {
            const std::string p = text_of_cue(c);
            const int i = title_of(p);
            const std::wstring file = wide(c.substr(c.find_last_of("/\\") + 1)) + L"：";
            if (i < 0) odd.push_back(file + (p.empty() ? T(L"無法讀取這個映像檔") : T(L"這不是《光明力量III》日文版的光碟：") + wide(p)));
            else if (t[i].found) odd.push_back(file + T(L"和另一個檔案是同一片光碟，只使用第一個"));
            else { t[i].found = true; t[i].cue = c; }
        }
        std::wstring already;
        for (int i = 0; i < 4; ++i) if (t[i].found && there(made(i))) already += name(i) + L"\n";
        if (!round && !already.empty()) {
            const int a = ask(std::wstring(T(L"這些光碟已經轉換過了：")) + L"\n\n" + already + L"\n" + T(L"要連同這些再轉換一次嗎？\n\n是：全部重新轉換\n否：只轉換還沒有轉換的\n取消：不轉換"), MB_YESNOCANCEL | MB_ICONQUESTION);
            if (a != IDYES && a != IDNO) return {false, L""};
            missing_only = a == IDNO;
        }
        int left = 0;                                                   // those of this look into the drives: whoever owns one disc is not told of four
        bool found = false;
        for (int i = 0; i < 4; ++i) { found |= t[i].found; if (t[i].planned = wanted(i)) ++left; }
        seen |= found;
        if (in_drives && !round && !found && !g_cancel) return {false, T(L"光碟機裡沒有找到《光明力量III》日文版的光碟")};
        const bool none = !left;
        const int total = left;
        int nth = 0;
        g_done = 0; g_run.to = 0;                                       // the next disc starts the bar again
        for (int i = 0; i < 4 && !g_cancel; ++i) {
            if (!t[i].planned) continue;
            const int rest = left--;
            ++nth;
            g_run.which = i; g_run.at = g_run.to; g_run.to = g_run.at + (100 - g_run.at) / rest;
            g_run.head = total > 1 ? L"（" + std::to_wstring(nth) + L"／" + std::to_wstring(total) + L"）" : L"";
            Result r = make(t[i].cue, t[i].drive);
            for (const std::string& f : {made(i), exe_dir() + "games/sc3jp.faces", exe_dir() + "games/sc2jp.blood"}) DeleteFileW(wide(f + ".new").c_str());       // what a cancelled one was writing
            if (!r.ok && g_cancel) break;
            const int w = r.which < 0 ? i : r.which;                    // another disc may lie in the drive by now
            t[i].planned = false;
            if (r.ok) { t[w].done = true; t[w].bad.clear(); t[w].note = r.note; flaw |= r.flaw; }
            else t[w].bad = r.text;
            percent(100);
        }
        if (!in_drives || g_cancel) break;
        std::wstring missing;
        for (int i = 0; i < 4; ++i) if (!t[i].done && !there(made(i))) missing += name(i) + (t[i].bad.empty() ? L"" : L"（" + t[i].bad + L"）") + L"\n";
        if (missing.empty()) break;
        say(T(L"等待下一片光碟…"));
        offered = true;
        const std::wstring first = !none ? L"" : std::wstring(round ? T(L"光碟機裡沒有新的光碟。") : T(L"光碟機裡的光碟都已經轉換好了。")) + L"\n\n";
        if (ask(first + T(L"還沒有轉換的：") + L"\n\n" + missing + L"\n" + T(L"放入下一片後按「確定」繼續，不轉換了就按「取消」。"), MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) break;
    }
    int done = 0, failed = 0;
    std::wstring lines, notes;
    for (int i = 0; i < 4; ++i) {
        const auto& x = t[i];
        done += x.done; failed += !x.bad.empty();
        if (x.done && !x.note.empty() && notes.find(x.note) == notes.npos) notes += (notes.empty() ? L"" : L"；") + x.note;
        if (x.done) lines += name(i) + L"：" + T(L"轉換完成") + (x.note.empty() ? L"" : L"（" + x.note + L"）") + L"\n";
        else if (!x.bad.empty()) lines += name(i) + L"：" + x.bad + L"\n";
        else if (x.planned) lines += name(i) + L"：" + T(L"已取消") + L"\n";
    }
    for (auto& o : odd) lines += o + L"\n";
    Result r{true, L""};
    r.text = g_cancel ? (done ? count(L"已取消，已經轉換好 %d 片", done) : T(L"已取消"))
           : failed ? count(L"轉換完成 %d 片，失敗 %d 片", done, failed)
           : done ? count(L"%d 片轉換完成，可以開始遊戲了", done)
           : !seen ? T(L"沒有可以轉換的光碟") : T(L"找到的光碟都已經轉換好了，可以開始遊戲了");
    if (failed || (!g_cancel && (flaw || !odd.empty()))) r.box = r.text + L"\n\n" + lines;
    else if (!g_cancel && !done && !offered) r.box = r.text;
    if (!g_cancel && !failed && !notes.empty()) r.text += L"（" + notes + L"）";
    return r;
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
    ShowWindow(g_bar, busy ? SW_SHOW : SW_HIDE); ShowWindow(g_stop, busy ? SW_SHOW : SW_HIDE); ShowWindow(g_saves, busy ? SW_HIDE : SW_SHOW); ShowWindow(g_update, busy ? SW_HIDE : SW_SHOW); ShowWindow(g_all, busy ? SW_HIDE : SW_SHOW);
    EnableWindow(g_other, !busy);
    SetWindowTextW(g_update, update_worth_saying() ? (T(L"有新版 v") + wide(g_release.version) + L"…").c_str() : T(L"檢查更新…"));
    InvalidateRect(g_wnd, nullptr, TRUE);
}
static void speak() {                               // everything in the language that is on
    auto font = [](HFONT& f, int size, int weight) { if (f) DeleteObject(f); f = CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, ui_font()); };
    font(g_big, 24, 700); font(g_font, 17, 700); font(g_small, 13, 400); font(g_button, 14, 400);
    for (int i = 0; i < 4; ++i) SetWindowTextW(g_go[i], T(L"開始遊戲"));
    SetWindowTextW(g_stop, T(L"取消")); SetWindowTextW(g_saves, T(L"匯入存檔…")); SetWindowTextW(g_all, T(L"全部轉換…"));
    SetWindowTextW(g_other, g_ui ? L"中文" : L"日本語");
    EnumChildWindows(g_wnd, [](HWND h, LPARAM) -> BOOL { SendMessageW(h, WM_SETFONT, (WPARAM)g_button, TRUE); return TRUE; }, 0);
    refresh();
}
static void work(std::function<Result()> f) {
    g_done = 0; g_cancel = false; say(T(L"準備中…"));
    SendMessageW(g_bar, PBM_SETPOS, 0, 0);
    refresh();
    SetTimer(g_wnd, 1, 100, nullptr);
    std::thread([=] { auto* r = new Result(f()); PostMessageW(g_wnd, WM_DONE, 0, (LPARAM)r); }).detach();
}
static void begin(std::string cue, wchar_t drive) { work([=] { return make(cue, drive); }); }
static void begin_all(std::vector<std::string> cues, bool in_drives) { if (g_done < 0) work([=] { return make_all(cues, in_drives); }); }
static bool g_updated;                              // the new version has started: this one ends
static Result update() {
    UpdateWork w;
    w.say = [](int percent, const wchar_t* text) { g_done = percent; if (text) say(text); };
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
static void pick_all() {
    ComPtr<IFileOpenDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return;
    COMDLG_FILTERSPEC s{T(L"光碟映像（*.cue）"), L"*.cue"};
    d->SetFileTypes(1, &s);
    d->SetTitle(T(L"選擇你自己的光碟映像（可以一次選取多個）"));
    FILEOPENDIALOGOPTIONS o = 0;
    d->GetOptions(&o); d->SetOptions(o | FOS_ALLOWMULTISELECT);
    ComPtr<IShellItemArray> all;
    DWORD n = 0;
    if (FAILED(d->Show(g_wnd)) || FAILED(d->GetResults(&all)) || FAILED(all->GetCount(&n))) return;
    std::vector<std::string> cues;
    for (DWORD i = 0; i < n; ++i) {
        ComPtr<IShellItem> it;
        PWSTR p;
        if (SUCCEEDED(all->GetItemAt(i, &it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { cues.push_back(narrow(p)); CoTaskMemFree(p); }
    }
    if (!cues.empty()) begin_all(cues, false);
}
static void source_menu(int i) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, FILE_ + i, T(L"選擇映像檔（.cue）…"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    const std::vector<wchar_t> found = drives();
    for (wchar_t c : found) AppendMenuW(m, MF_STRING, DRIVE + c, (T(L"讀取光碟機 ") + std::wstring(1, c) + T(L": 裡的光碟")).c_str());
    if (found.empty()) AppendMenuW(m, MF_STRING | MF_GRAYED, 1, T(L"（這台電腦沒有光碟機）"));
    RECT r;
    GetWindowRect(g_make[i], &r);
    TrackPopupMenu(m, TPM_RIGHTALIGN, r.right, r.bottom, 0, g_wnd, nullptr);
    DestroyMenu(m);
}
static void all_menu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ALL_FILES, T(L"選擇多個映像檔（.cue）…"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    if (drives().empty()) AppendMenuW(m, MF_STRING | MF_GRAYED, 1, T(L"（這台電腦沒有光碟機）"));
    else AppendMenuW(m, MF_STRING, ALL_DRIVES, T(L"讀取所有光碟機裡的遊戲光碟"));
    RECT r;
    GetWindowRect(g_all, &r);
    TrackPopupMenu(m, TPM_LEFTALIGN, r.left, r.bottom, 0, g_wnd, nullptr);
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

static const int kW = 660, kRow = 78, kTop = 92, kFoot = kTop + 4 * kRow + 42, kH = kFoot + 60;      // kFoot: the row of buttons, what there is to say above it
static void paint(HDC d) {
    RECT all;
    GetClientRect(g_wnd, &all);
    auto fill = [&](RECT r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); FillRect(d, &r, b); DeleteObject(b); };
    auto text = [&](int x, int y, int w, const std::wstring& s, HFONT f, COLORREF c, int h = 60) {
        RECT r{px(x), px(y), px(x + w), px(y + h)};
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
    text(20, kTop + 4 * kRow, kW - 40, said(), g_small, RGB(60, 66, 90), 38);
}
static bool g_leaving;                              // the question whether to cancel and leave is open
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
        if (last != said()) { last = said(); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    }
    case WM_DONE: {
        Result* r = (Result*)b;
        KillTimer(w, 1);
        g_done = -1;
        if (g_updated) { delete r; DestroyWindow(w); return 0; }
        say(r->ok || !r->text.empty() ? r->text : T(L"已取消"));
        refresh();
        if (!r->box.empty()) MessageBoxW(w, r->box.c_str(), L"SF3-PC-Origin", MB_OK | MB_ICONINFORMATION);
        else if (!r->ok && !r->text.empty()) MessageBoxW(w, r->text.c_str(), L"SF3-PC-Origin", MB_OK | MB_ICONINFORMATION);
        delete r;
        return 0;
    }
    case WM_ASK:                                    // the worker has a question (ask), and waits; not on top of the one below, which has to be answered first
        if (g_leaving) return ASK_LATER;
        return g_cancel ? IDCANCEL : MessageBoxW(w, (const wchar_t*)b, L"SF3-PC-Origin", (UINT)a);
    case WM_LOOKED:
        if (g_done >= 0) return 0;
        if (update_worth_saying() && said().empty()) say(T(L"有新版可以更新，按下面的按鈕看更新內容"));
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
            say(L"");
            speak();
            if (g_update_state == UPDATE_NEW) update_look(w, WM_LOOKED);              // what is new, in this language
        }
        else if (id == STOP) { g_cancel = true; say(T(L"正在取消…")); }
        else if (id == ALL) all_menu();
        else if (id == ALL_FILES) pick_all();
        else if (id == ALL_DRIVES) begin_all({}, true);
        else if (id >= FILE_ && id < FILE_ + 4) pick(id - FILE_);
        else if (id > DRIVE && id < DRIVE + 128) begin("", (wchar_t)(id - DRIVE));
        return 0;
    }
    case WM_CLOSE:
        if (g_update_swapping) { MessageBeep(MB_ICONINFORMATION); return 0; }       // a moment more
        if (g_done >= 0) {
            g_leaving = true;
            const int a = MessageBoxW(w, T(L"還在進行中，要取消並離開嗎？"), L"SF3-PC-Origin", MB_YESNO | MB_ICONQUESTION);
            g_leaving = false;
            if (a != IDYES) return 0;
        }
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
    say(update_begin());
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
    g_bar = CreateWindowW(PROGRESS_CLASSW, nullptr, WS_CHILD, px(20), px(kFoot + 6), px(kW - 160), px(22), g_wnd, nullptr, c.hInstance, nullptr);
    g_stop = button(STOP, kW - 126, kFoot, 108);
    g_saves = button(SAVES, kW - 176, kFoot, 160);
    g_update = button(UPDATE, kW - 334, kFoot, 150);
    g_all = button(ALL, 20, kFoot, 160);
    g_other = button(LANGUAGE, kW - 176, 13, 84, 28);
    speak();
    ShowWindow(g_wnd, SW_SHOW);
    update_started();
    if (g_conf.update_check) update_look(g_wnd, WM_LOOKED);
    if (const char* s = std::getenv("SF3_LAUNCHER_CUE")) begin(s, 0);        // for tests
    if (const char* s = std::getenv("SF3_LAUNCHER_ALL")) begin_all(split(s), false);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) if (!(saves_window() && IsDialogMessageW(saves_window(), &m)) && !(update_window() && IsDialogMessageW(update_window(), &m)) && !IsDialogMessageW(g_wnd, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    for (int i = 0; i < 20 && g_run_on; ++i) Sleep(50);                     // closed among several discs: a moment for the worker to take away the half of an image
    return 0;
}
