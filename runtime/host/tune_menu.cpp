#include "tune_menu.h"
#include "config.h"
#include "saturn.h"
#include "sf3.h"
#include "tune.h"
#include "ui.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
namespace fs = std::filesystem;

struct Hold { bool ok = game_hold(); ~Hold() { if (ok) game_release(); } };

// ---- the saves, before a number is changed ---------------------------------------------------------------------
// saves/backup/DATE-TIME/ holds the files as they were. A copy is made only when the last one is not the same.
std::string backup_dir() { return (fs::path(g_cfg.save).parent_path() / "backup").generic_string(); }
static std::vector<char> whole(const fs::path& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static bool backup() {                              // false: it could not be made, and nothing may be changed
    std::error_code ec;
    fs::path save = g_cfg.save, dir = backup_dir(), last;
    std::vector<fs::path> files;
    for (const fs::path& p : {save, save.parent_path() / (save.stem().string() + "-cart" + save.extension().string())})
        if (fs::exists(p, ec)) files.push_back(p);
    if (files.empty()) return true;                 // nothing has been saved yet
    if (fs::exists(dir, ec)) for (auto& e : fs::directory_iterator(dir, ec)) if (e.is_directory(ec) && e.path().filename() > last.filename()) last = e.path();
    if (!last.empty() && std::all_of(files.begin(), files.end(), [&](auto& p) { return whole(p) == whole(last / p.filename()); })) return true;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char n[64];
    std::snprintf(n, sizeof n, "%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    fs::path to = dir / n;
    fs::create_directories(to, ec);
    for (auto& p : files) {
        fs::copy_file(p, to / p.filename(), fs::copy_options::overwrite_existing, ec);
        if (ec || whole(p) != whole(to / p.filename())) { osd(T(L"無法備份存檔，所以沒有更改")); return false; }
    }
    osd(T(L"已備份存檔到 saves\\backup"));
    return true;
}

bool tune_backup() { return backup(); }

// ---- the page ----------------------------------------------------------------------------------------------------
static const wchar_t* const kName[T_ROWS] = {L"戰鬥獲得的經驗值", L"戰鬥獲得的金錢", L"同伴好感度增加", L"武器熟練度增加", L"摯友判定失敗時", L"升級時的能力成長", L"原版資料錯誤", L"詛咒的武器與飾品", L"隱藏挑戰：血雨部隊",
                                             L"敵人的強度", L"持有金錢", L"角色能力…", L"倍率與成長恢復原版", L"開啟存檔備份資料夾", L"返回"};
const wchar_t* tune_name(int r) { return T(kName[r]); }
static const wchar_t* const kNoGame = L"（進入遊戲後才能調整）";
bool tune_ready() { Hold h; return h.ok && !party().empty(); }
static std::wstring rate(int p) { wchar_t s[32]; if (p == 100) return T(L"1×（原版）"); swprintf(s, 32, p % 100 ? L"%d.%d×" : L"%d×", p / 100, p % 100 / 10); return s; }
std::wstring tune_value(int r) {
    switch (r) {
    case T_EXP: return rate(g_tune.exp);
    case T_GOLD: return rate(g_tune.gold);
    case T_FRIENDS: return rate(g_tune.friends * 100);
    case T_SKILL: return rate(g_tune.skill * 100);
    case T_KEEP: return g_tune.keep ? T(L"不扣好感度") : T(L"扣 10 點（原版）");
    case T_GROWTH: return g_tune.growth ? T(L"每次都是最大值") : T(L"隨機（原版）");
    case T_FIX: return g_tune.fix ? T(L"修正") : T(L"不修正（原版）");
    case T_CURSE: return g_tune.uncurse ? T(L"詛咒無效") : T(L"有詛咒（原版）");
    case T_BLOOD: return g_sf3_scenario != 2 ? T(L"（只在第二部）") : g_tune.blood ? T(L"開") : T(L"關（原版）");
    case T_ENEMIES: case T_MONEY: {
        Hold h;
        if (!h.ok || party().empty()) return T(kNoGame);
        const wchar_t* const kEnemy[4] = {T(L"標準"), T(L"較強"), T(L"非常強"), T(L"變態")};     // as the game's own options have it
        return r == T_ENEMIES ? kEnemy[party_enemies()] : std::to_wstring(party_gold());
    }
    case T_UNITS: return tune_ready() ? L"" : T(kNoGame);
    }
    return L"";
}
std::wstring tune_foot(int r) {
    switch (r) {
    case T_EXP: return T(L"每次行動最多 99 點，一次最多升一級");
    case T_FRIENDS: return T(L"回復、輔助同伴，或接連攻擊同一個敵人時");
    case T_SKILL: return T(L"上限和原版一樣：轉職前 150 點，轉職後約 1000 點");
    case T_GROWTH: return T(L"最大值是原版擲骰能得到的最好結果");
    case T_FIX: return T(L"加洛修與巴納德的成長、敵人「較強」反而比「非常強」更強");
    case T_CURSE: return T(L"無效時不會無法行動，也能隨時換下；敵人仍受詛咒");
    case T_BLOOD: return T(L"神殿戰開場會問要不要與血雨部隊為敵，選「否」就和原版一樣");
    case T_ENEMIES: {                               // the original has the second and the third the wrong way round (tune_flag)
        const wchar_t* const what[4] = {T(L"原本的敵人"), T(L"攻擊 +25%"), T(L"攻擊 +50%、防禦 +25%"), T(L"攻擊 +50%、防禦 +50%")};
        Hold h;
        const int v = h.ok ? party_enemies() : 0;
        return h.ok && !party().empty() ? std::wstring(what[g_tune.fix || v % 3 == 0 ? v : 3 - v]) + T(L"（下一場戰鬥開始有效）") : T(L"下一場戰鬥開始有效");
    }
    case T_MONEY: case T_UNITS: return T(L"改的是目前進度，存檔後才會寫進存檔");
    case T_BACKUPS: return T(L"還原：結束遊戲後，把備份的檔案複製回 saves");
    }
    return T(L"更改之前會自動備份存檔到 saves\\backup");
}
static int step(int v, std::initializer_list<int> all, int d) {
    auto it = std::find(all.begin(), all.end(), v);
    int n = (int)all.size(), i = it == all.end() ? 0 : (int)(it - all.begin());
    return *(all.begin() + (i + n + d) % n);
}
void tune_change(int r, int d, int fast) {
    if (r == T_BACKUPS) {
        std::error_code ec;
        fs::create_directories(backup_dir(), ec);
        ShellExecuteA(nullptr, "open", backup_dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (r > T_MONEY && r != T_RESET) return;
    if ((r == T_ENEMIES || r == T_MONEY) && !tune_ready()) { osd(T(L"進入遊戲後才能調整")); return; }
    if (r == T_BLOOD && g_sf3_scenario != 2) return;
    if (!backup()) return;
    switch (r) {
    case T_EXP: g_tune.exp = step(g_tune.exp, {100, 150, 200, 300, 500, 1000}, d); break;
    case T_GOLD: g_tune.gold = step(g_tune.gold, {100, 150, 200, 300}, d); break;
    case T_FRIENDS: g_tune.friends = step(g_tune.friends, {1, 2, 3}, d); break;
    case T_SKILL: g_tune.skill = step(g_tune.skill, {1, 2, 3}, d); break;
    case T_KEEP: g_tune.keep ^= 1; break;
    case T_GROWTH: g_tune.growth ^= 1; break;
    case T_FIX: g_tune.fix ^= 1; break;
    case T_CURSE: g_tune.uncurse ^= 1; break;
    case T_BLOOD: g_tune.blood ^= 1; break;
    case T_ENEMIES: { Hold h; if (h.ok) party_enemies_set(party_enemies() + 4 + d); break; }
    case T_MONEY: { Hold h; static const int by[3] = {100, 1000, 10000}; if (h.ok) party_gold_add(d * by[fast]); break; }
    case T_RESET: { const int blood = g_tune.blood; g_tune = Tune{}; g_tune.fix = 1; g_tune.blood = blood; } osd(T(L"倍率與成長已恢復原版")); break;
    }
}

int field_exp() {
    const std::vector<int> v = party_field();
    for (int i : v) unit_put(i, AT_EXP, 1, 99);
    return (int)v.size();
}
std::wstring field_exp_said(int n) { return n ? T(L"場上角色的經驗值已設為 99，人數：") + std::to_wstring(n) : std::wstring(T(L"現在不在戰鬥中，場上沒有角色")); }
bool field_there() { Hold h; return h.ok && !party_field().empty(); }

// ---- one of the party -----------------------------------------------------------------------------------------------
static int g_who = -1;
static const wchar_t* const kUnit[U_ROWS] = {L"角色", L"等級（只改數字，能力不變）", L"經驗值", L"最大 HP", L"目前 HP", L"最大 MP", L"目前 MP", L"攻擊力", L"防禦力", L"敏捷度", L"移動力", L"運",
                                             L"HP、MP 全部回復", L"場上角色經驗值都設為 99", L"返回"};
const wchar_t* unit_name(int r) { return T(kUnit[r]); }
void unit_open() { Hold h; if (!h.ok) return; auto p = party(); if (std::find(p.begin(), p.end(), g_who) == p.end() && !p.empty()) g_who = p[0]; }
std::wstring unit_value(int r) {
    Hold h;
    if (!h.ok || r >= U_HEAL) return L"";
    if (r == U_WHO) {
        const wchar_t* const army[4] = {L"", T(L"辛比歐斯軍"), T(L"梅迪恩軍"), T(L"朱里安軍")};
        return party_name(g_who) + L"　" + army[party_army(g_who) & 3];
    }
    int s = r - U_FIRST, w = party_worn(g_who, s);
    std::wstring v = std::to_wstring(party_get(g_who, s));
    return w < 0 ? v : v + T(L"（裝備後 ") + std::to_wstring(w) + L"）";
}
void unit_change(int r, int d, int fast) {
    if (r == U_WHO) {
        Hold h;
        if (!h.ok) return;
        auto p = party();
        int n = (int)p.size(), i = (int)(std::find(p.begin(), p.end(), g_who) - p.begin());
        if (n) g_who = p[(i % n + n + d) % n];
        return;
    }
    if (r == U_FIELD) { if (!field_there()) osd(field_exp_said(0)); else if (backup()) { Hold h; if (h.ok) osd(field_exp_said(field_exp())); } return; }
    if (r > U_HEAL || !tune_ready() || !backup()) return;
    Hold h;
    if (!h.ok) return;
    if (r == U_HEAL) { party_add(g_who, S_HP, 999); party_add(g_who, S_MP, 999); return; }
    party_add(g_who, r - U_FIRST, d * (fast ? 5 : 1));
}
