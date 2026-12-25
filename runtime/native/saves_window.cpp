// SF3-PC-Origin - the window that brings saves in from SSF and Kronos.  Their files are only read.
#include "saves.h"
#include "config.h"
#include "sf3.h"
#include "tune_menu.h"
#include "saturn.h"
#include "ui.h"
#include <windows.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <algorithm>
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

namespace {
enum { S_PATH = 101, S_SSF, S_KRONOS, S_LIST, S_WHERE, S_DO, S_CLOSE, S_NOTE, S_ALL, S_LABEL, S_WHERE_LABEL };
const wchar_t* const kScenario[4] = {L"", L"第一部", L"第二部", L"第三部"};
const wchar_t* const kLetters[4] = {L"日文原版", L"繁中補丁版", L"陳志東中文版", L"其他版本"};
HWND g_w;
HFONT g_font;
int g_dpi;
std::wstring g_path;
std::vector<Save> g_list, g_here;
std::vector<int> g_state;                    // 0 can be taken, 1 it is there already, 2 damaged

int S(int v) { return MulDiv(v, g_dpi, 96); }
HWND at(int id) { return GetDlgItem(g_w, id); }
void note(const std::wstring& s) { SetWindowTextW(at(S_NOTE), s.c_str()); }
fs::path own_file() { return fs::path(std::u8string((const char8_t*)exe_dir().c_str())) / "saves" / "SF3.bup"; }
fs::path own_cart() { return own_file().parent_path() / "SF3-cart.bup"; }

std::wstring when(uint32_t t) {
    if (!t) return L"—";
    ULARGE_INTEGER u; SYSTEMTIME s{}; FILETIME f;
    s.wYear = 1980; s.wMonth = s.wDay = 1;
    SystemTimeToFileTime(&s, &f);
    u.LowPart = f.dwLowDateTime; u.HighPart = f.dwHighDateTime; u.QuadPart += (ULONGLONG)t * 600000000;
    f.dwLowDateTime = u.LowPart; f.dwHighDateTime = u.HighPart;
    FileTimeToSystemTime(&f, &s);
    wchar_t b[40]; swprintf(b, 40, L"%04d/%02d/%02d %02d:%02d", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute);
    return b;
}
void read_here() {
    g_here.clear();
    std::error_code ec;
    for (auto& p : {own_file(), own_cart()}) if (fs::exists(p, ec)) for (auto& s : saves_read(p)) g_here.push_back(s);
}

void fill() {
    HWND l = at(S_LIST);
    SendMessageW(l, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(l);
    g_state.clear();
    std::error_code ec;
    const fs::path base = g_path;
    for (size_t i = 0; i < g_list.size(); ++i) {
        const Save& s = g_list[i];
        int state = save_whole(s) ? 0 : 2;
        if (!state) { Save x = s; save_usual_names(x); if (std::any_of(g_here.begin(), g_here.end(), [&](auto& h) { return h.data == x.data || h.data == s.data; })) state = 1; }
        g_state.push_back(state);
        const uint32_t t = save_seconds(s);
        wchar_t play[32], level[16], gold[24];
        swprintf(play, 32, L"%u:%02u", t / 3600, t / 60 % 60); swprintf(level, 16, L"%d", save_level(s)); swprintf(gold, 24, L"%u", save_gold(s));
        std::wstring from = s.from.filename().wstring();
        if (fs::is_directory(base, ec)) { from = fs::relative(s.from, base, ec).wstring(); if (size_t k = from.rfind(L"Backup\\"); k != std::wstring::npos) if (size_t j = from.rfind(L'\\', k); j != std::wstring::npos) from = from.substr(j + 1); }
        if (saves_read(s.from).size() > 1) from += L"　" + fs::path(s.name).wstring();
        const std::wstring cell[8] = {T(kScenario[save_scenario(s)]), level, play, gold, when(s.date), T(kLetters[save_letters(s)]), state == 2 ? T(L"損壞") : state ? T(L"已經有了") : T(L"可以匯入"), from};
        LVITEMW v{LVIF_TEXT, (int)i};
        for (int c = 0; c < 8; ++c) { v.iSubItem = c; v.pszText = (LPWSTR)cell[c].c_str(); SendMessageW(l, c ? LVM_SETITEMW : LVM_INSERTITEMW, 0, (LPARAM)&v); }
        ListView_SetCheckState(l, (int)i, !state);
    }
    SendMessageW(l, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(l, nullptr, TRUE);
}
std::vector<int> ticked() { std::vector<int> v; for (int i = 0; i < (int)g_list.size(); ++i) if (ListView_GetCheckState(at(S_LIST), i)) v.push_back(i); return v; }

void read_path() {                           // what the path there now leads to
    std::error_code ec;
    const fs::path p = g_path;
    const bool there = !p.empty() && fs::exists(p, ec);
    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32514)));
    g_list = there ? saves_read(p) : std::vector<Save>{};
    fill();
    if (p.empty()) note(T(L"選擇 SSF 的資料夾，或 Kronos 的記憶體檔（bkram.bin）。"));
    else if (!there) note(T(L"找不到這個位置。"));
    else if (g_list.empty()) note(T(L"這裡沒有《光明力量III》的存檔。"));
    else note(T(L"找到 ") + std::to_wstring(g_list.size()) + T(L" 筆存檔。匯入後會另存新的一筆，不會蓋掉目前的進度，也不會更動原本的檔案。"));
}
void set_path(const std::wstring& s) { g_path = s; SetWindowTextW(at(S_PATH), s.c_str()); KillTimer(g_w, 1); read_path(); }

void choose(bool folder) {
    ComPtr<IFileOpenDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return;
    COMDLG_FILTERSPEC f[2] = {{T(L"記憶體檔與存檔（*.bin;*.ram;*.bkr;*.bup）"), L"*.bin;*.ram;*.bkr;*.bup"}, {T(L"所有檔案"), L"*.*"}};
    if (folder) d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    else d->SetFileTypes(2, f);
    d->SetTitle(folder ? T(L"選擇 SSF 所在的資料夾") : T(L"選擇 Kronos 的記憶體檔（bkram.bin）"));
    fs::path k = _wgetenv(L"LOCALAPPDATA") ? fs::path(_wgetenv(L"LOCALAPPDATA")) / "kronos" : fs::path();
    std::error_code ec;
    ComPtr<IShellItem> at_, it;
    if (!folder && fs::exists(k, ec) && SUCCEEDED(SHCreateItemFromParsingName(k.c_str(), nullptr, IID_PPV_ARGS(&at_)))) d->SetDefaultFolder(at_.Get());
    PWSTR p;
    if (FAILED(d->Show(g_w)) || FAILED(d->GetResult(&it)) || FAILED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) return;
    set_path(p);
    CoTaskMemFree(p);
}
void say(const std::wstring& s, bool good) { note(s); MessageBoxW(g_w, s.c_str(), T(L"匯入存檔"), MB_OK | (good ? MB_ICONINFORMATION : MB_ICONWARNING)); }

void bring_in() {
    std::vector<Save> v;
    int damaged = 0, lost = 0;
    for (int i : ticked()) if (g_state[i] == 2) ++damaged; else v.push_back(g_list[i]);
    if (v.empty()) return say(damaged ? T(L"勾選的存檔已經損壞，無法匯入。") : T(L"請先勾選要匯入的存檔。"), false);
    for (auto& s : v) { if (save_letters(s) == L_UNKNOWN) lost = 1; lost += save_usual_names(s); }
    const bool cart = SendMessageW(at(S_WHERE), CB_GETCURSEL, 0, 0) == 1;
    g_cfg.save = exe_dir() + "saves/SF3.bup";
    if (!tune_backup()) return say(T(L"無法備份目前的存檔，所以沒有匯入。"), false);
    const std::wstring e = saves_to_own(own_file(), cart, v);
    if (!e.empty()) return say(e, false);
    std::wstring s = T(L"已匯入 ") + std::to_wstring(v.size()) + T(L" 筆到") + (cart ? T(L"記憶卡匣") : T(L"主機記憶體")) + L"：\n";
    for (auto& x : v) s += std::wstring(L"\n　") + T(kScenario[save_scenario(x)]) + T(L"　等級 ") + std::to_wstring(save_level(x)) + T(L"　編號 ") + fs::path(x.name.substr(9)).wstring();
    if (lost) s += T(L"\n\n有些角色的名字是另一個版本的字，已改回遊戲原本的名字。");
    if (damaged) s += T(L"\n\n有損壞的存檔沒有匯入。");
    read_here(); fill();
    say(s + T(L"\n\n進遊戲後選「繼續」就能讀取。"), true);
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_COMMAND: {
        const int id = LOWORD(a);
        if (id == S_PATH && HIWORD(a) == EN_CHANGE && g_w) {
            wchar_t t[1024]; GetWindowTextW(at(S_PATH), t, 1024);
            std::wstring s = t;
            if (s.size() > 1 && s.front() == L'"' && s.back() == L'"') s = s.substr(1, s.size() - 2);
            if (s != g_path) { g_path = s; SetTimer(w, 1, 500, nullptr); }
        }
        if (HIWORD(a) != BN_CLICKED) return 0;
        if (id == S_SSF) choose(true);
        else if (id == S_KRONOS) choose(false);
        else if (id == S_DO) { KillTimer(w, 1); bring_in(); }
        else if (id == S_ALL) { const bool on = ticked().size() < g_list.size(); for (int i = 0; i < (int)g_list.size(); ++i) ListView_SetCheckState(at(S_LIST), i, on && g_state[i] != 2); }
        else if (id == S_CLOSE || id == IDCANCEL) SendMessageW(w, WM_CLOSE, 0, 0);
        return 0;
    }
    case WM_TIMER: KillTimer(w, 1); read_path(); return 0;
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)a, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_CLOSE: {
        HWND o = GetWindow(w, GW_OWNER);
        EnableWindow(o, TRUE); SetForegroundWindow(o);
        DestroyWindow(w); g_w = nullptr;
        return 0;
    }
    }
    return DefWindowProcW(w, m, a, b);
}
HWND make(const wchar_t* cls, const wchar_t* s, DWORD style, int id, int x, int y, int w, int h, DWORD ex = 0) {
    HWND c = CreateWindowExW(ex, cls, s, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), g_w, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, FALSE);
    return c;
}
}

HWND saves_window() { return g_w; }
void saves_window_open(HWND owner) {
    if (g_w) { SetForegroundWindow(g_w); return; }
    static bool once;
    if (!once) {
        once = true;
        INITCOMMONCONTROLSEX ic{sizeof ic, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&ic);
        WNDCLASSW c{};
        c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"SF3-PC-OriginSaves"; c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1)); c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        RegisterClassW(&c);
        std::error_code ec;                  // Kronos keeps its memory in one place, so that is where to look first
        if (const wchar_t* l = _wgetenv(L"LOCALAPPDATA")) { fs::path k = fs::path(l) / "kronos" / "bkram.bin"; if (fs::exists(k, ec)) g_path = k.wstring(); }
    }
    g_dpi = (int)GetDpiForWindow(owner);
    if (g_font) DeleteObject(g_font);
    g_font = CreateFontW(-S(14), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, ui_font());
    const int W = 940, H = 520;
    RECT r{0, 0, S(W), S(H)}, o;
    const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&r, st, FALSE, 0, g_dpi);
    GetWindowRect(owner, &o);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
    const int ww = r.right - r.left, wh = r.bottom - r.top;
    const int x = std::clamp((int)(o.left + o.right - ww) / 2, (int)mi.rcWork.left, std::max((int)mi.rcWork.left, (int)mi.rcWork.right - ww)), y = std::clamp((int)(o.top + o.bottom - wh) / 2, (int)mi.rcWork.top, std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - wh));
    g_w = CreateWindowW(L"SF3-PC-OriginSaves", T(L"匯入存檔"), st, x, y, ww, wh, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    make(L"STATIC", T(L"來源"), SS_CENTERIMAGE, S_LABEL, 18, 15, 56, 28);
    make(L"EDIT", g_path.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, S_PATH, 76, 16, W - 76 - 330, 26, WS_EX_CLIENTEDGE);
    make(L"BUTTON", T(L"SSF 資料夾…"), WS_TABSTOP, S_SSF, W - 322, 14, 140, 30);
    make(L"BUTTON", T(L"Kronos 記憶體檔…"), WS_TABSTOP, S_KRONOS, W - 176, 14, 160, 30);
    HWND l = make(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL, S_LIST, 16, 56, W - 32, 330, WS_EX_CLIENTEDGE);
    ListView_SetExtendedListViewStyle(l, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const struct { const wchar_t* s; int w; } col[8] = {{T(L"部"), 84}, {T(L"主角等級"), 72}, {T(L"遊戲時間"), 74}, {T(L"金錢"), 76}, {T(L"存檔日期"), 134}, {T(L"名字版本"), 104}, {T(L"狀態"), 78}, {T(L"檔案"), 262}};
    for (int i = 0; i < 8; ++i) { LVCOLUMNW c{LVCF_TEXT | LVCF_WIDTH | LVCF_FMT}; c.fmt = i >= 1 && i <= 3 ? LVCFMT_RIGHT : LVCFMT_LEFT; c.cx = S(col[i].w); c.pszText = (LPWSTR)col[i].s; SendMessageW(l, LVM_INSERTCOLUMNW, i, (LPARAM)&c); }
    make(L"STATIC", L"", SS_NOPREFIX, S_NOTE, 18, 396, W - 36, 40);
    make(L"BUTTON", T(L"全選"), WS_TABSTOP, S_ALL, 16, 466, 80, 34);
    make(L"STATIC", T(L"存到"), SS_CENTERIMAGE | SS_RIGHT, S_WHERE_LABEL, 330, 466, 130, 34);
    HWND c = make(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST, S_WHERE, 470, 470, 150, 200);
    for (const wchar_t* x : {T(L"主機記憶體"), T(L"記憶卡匣")}) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)x);
    SendMessageW(c, CB_SETCURSEL, 0, 0);
    make(L"BUTTON", T(L"匯入勾選的存檔"), WS_TABSTOP, S_DO, W - 306, 466, 180, 34);
    make(L"BUTTON", T(L"關閉"), WS_TABSTOP, S_CLOSE, W - 116, 466, 100, 34);
    EnableWindow(owner, FALSE);
    read_here(); read_path();
    ShowWindow(g_w, SW_SHOW);
    SetFocus(at(S_LIST));
}
