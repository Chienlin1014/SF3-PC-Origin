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
static const wchar_t* const kName[T_ROWS] = {L"經驗值", L"金錢", L"同伴好感度", L"武器熟練度", L"摯友失敗不扣好感度", L"成長取最大值", L"修正原版資料錯誤", L"詛咒無效", L"挑戰血雨部隊",
                                             L"敵人的強度", L"持有金錢", L"角色能力", L"場上全員經驗值設為 99", L"恢復原版數值", L"開啟備份資料夾"};
const wchar_t* tune_name(int r) { return T(kName[r]); }
bool tune_ready() { Hold h; return h.ok && !party().empty(); }
static const int kExp[] = {100, 150, 200, 300, 500, 1000}, kGold[] = {100, 150, 200, 300};
static std::wstring rate(int p) { wchar_t s[32]; swprintf(s, 32, p % 100 ? L"%d.%d×" : L"%d×", p / 100, p % 100 / 10); return s; }
std::wstring tune_choice(int r, int i) {
    static const wchar_t* const enemy[4] = {L"標準", L"較強", L"非常強", L"變態"};       // as the game's own options have it
    return r == T_EXP ? rate(kExp[i]) : r == T_GOLD ? rate(kGold[i]) : r == T_ENEMIES ? T(enemy[i]) : rate(100 * (i + 1));
}
Choice tune_state(int r) {
    Choice c;
    auto rates = [&](const auto& all, int v) { c.n = (int)std::size(all); c.at = (int)(std::find(std::begin(all), std::end(all), v) - std::begin(all)); if (c.at == c.n) c.at = -1; c.text = rate(v); c.original = v == 100; };
    auto flag = [&](int v) { c.n = 2; c.at = v; c.original = !v; };
    switch (r) {
    case T_EXP: rates(kExp, g_tune.exp); break;
    case T_GOLD: rates(kGold, g_tune.gold); break;
    case T_FRIENDS: c.n = 3; c.at = g_tune.friends - 1; c.original = !c.at; break;
    case T_SKILL: c.n = 3; c.at = g_tune.skill - 1; c.original = !c.at; break;
    case T_KEEP: flag(g_tune.keep); break;
    case T_GROWTH: flag(g_tune.growth); break;
    case T_FIX: flag(g_tune.fix); break;
    case T_CURSE: flag(g_tune.uncurse); break;
    case T_BLOOD: flag(g_tune.blood); if (g_sf3_scenario != 2) c.off = T(L"只在第二部"); break;
    case T_ENEMIES: case T_MONEY: {
        Hold h;
        if (!h.ok || party().empty()) { c.off = T(L"進入遊戲後"); break; }
        if (r == T_MONEY) { c.text = std::to_wstring(party_gold()); break; }
        c.n = 4; c.at = party_enemies(); c.original = !c.at;
        break;
    }
    case T_UNITS: if (!tune_ready()) c.off = T(L"進入遊戲後"); break;
    case T_FIELD: if (!field_there()) c.off = T(L"只在戰鬥中"); break;
    }
    c.changed = c.n && !c.original && !c.off;
    return c;
}
std::wstring tune_about(int r) {
    switch (r) {
    case T_EXP: return T(L"戰鬥獲得的經驗值乘上這個倍率。每次行動最多 99 點，一次最多升一級");
    case T_GOLD: return T(L"戰鬥獲得的金錢乘上這個倍率");
    case T_FRIENDS: return T(L"回復、輔助同伴，或接連攻擊同一個敵人時，好感度增加得更快");
    case T_SKILL: return T(L"戰鬥時熟練度增加得更快。上限和原版一樣：轉職前 150 點，轉職後約 1000 點");
    case T_KEEP: return T(L"摯友判定失敗時，原版會扣 10 點好感度；開啟後不會扣");
    case T_GROWTH: return T(L"升級時的能力成長不再隨機，每次都是原版擲骰能得到的最好結果");
    case T_FIX: return T(L"修正加洛修與巴納德的成長，以及敵人「較強」反而比「非常強」更強的錯誤");
    case T_CURSE: return T(L"詛咒的武器與飾品不會讓人無法行動，也能隨時換下；敵人仍受詛咒");
    case T_BLOOD: return T(L"神殿戰開場會問要不要與血雨部隊為敵，選「否」就和原版一樣");
    case T_ENEMIES: {                               // the original has the second and the third the wrong way round (tune_flag)
        const wchar_t* const what[4] = {T(L"原本的敵人"), T(L"攻擊 +25%"), T(L"攻擊 +50%、防禦 +25%"), T(L"攻擊 +50%、防禦 +50%")};
        Hold h;
        const int v = h.ok ? party_enemies() : 0;
        return h.ok && !party().empty() ? std::wstring(what[g_tune.fix || v % 3 == 0 ? v : 3 - v]) + T(L"（下一場戰鬥開始有效）") : T(L"下一場戰鬥開始有效");
    }
    case T_MONEY: return T(L"每次加減 100，按住不放會越來越快。改的是目前進度，存檔後才會寫進存檔");
    case T_UNITS: return T(L"查看與更改每位角色的能力。改的是目前進度，存檔後才會寫進存檔");
    case T_FIELD: return T(L"讓場上的我方角色都只差 1 點就升級");
    case T_RESET: return T(L"倍率與上面的規則都恢復原版；「修正原版資料錯誤」會開啟，血雨部隊維持現在的設定");
    }
    return T(L"更改數值之前會自動備份存檔。要還原：結束遊戲後，把備份的檔案複製回 saves");
}
template <class All> static int step(int v, const All& all, int d) {
    int n = (int)std::size(all), i = (int)(std::find(std::begin(all), std::end(all), v) - std::begin(all));
    return all[((i == n ? 0 : i) + n + d) % n];
}
void tune_change(int r, int d, int fast) {
    if (r == T_BACKUPS) {
        std::error_code ec;
        fs::create_directories(backup_dir(), ec);
        ShellExecuteA(nullptr, "open", backup_dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (r == T_FIELD) { if (!field_there()) osd(field_exp_said(0)); else if (backup()) { Hold h; if (h.ok) osd(field_exp_said(field_exp())); } return; }
    if (r > T_MONEY && r != T_RESET) return;
    if ((r == T_ENEMIES || r == T_MONEY) && !tune_ready()) { osd(T(L"進入遊戲後才能調整")); return; }
    if (r == T_BLOOD && g_sf3_scenario != 2) return;
    if (!backup()) return;
    switch (r) {
    case T_EXP: g_tune.exp = step(g_tune.exp, kExp, d); break;
    case T_GOLD: g_tune.gold = step(g_tune.gold, kGold, d); break;
    case T_FRIENDS: g_tune.friends = (g_tune.friends + 2 + d) % 3 + 1; break;
    case T_SKILL: g_tune.skill = (g_tune.skill + 2 + d) % 3 + 1; break;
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
static const wchar_t* const kUnit[U_ROWS] = {L"角色", L"等級", L"經驗值", L"最大 HP", L"目前 HP", L"最大 MP", L"目前 MP", L"攻擊力", L"防禦力", L"敏捷度", L"移動力", L"運",
                                             L"HP、MP 全部回復", L"返回"};
const wchar_t* unit_name(int r) { return T(kUnit[r]); }
void unit_open() { Hold h; if (!h.ok) return; auto p = party(); if (std::find(p.begin(), p.end(), g_who) == p.end() && !p.empty()) g_who = p[0]; }
Choice unit_state(int r) {
    Choice c;
    Hold h;
    if (r == U_BACK) return c;
    if (!h.ok || party().empty()) { c.off = T(L"進入遊戲後"); return c; }
    if (r == U_HEAL) return c;
    if (r == U_WHO) {
        const wchar_t* const army[4] = {L"", T(L"辛比歐斯軍"), T(L"梅迪恩軍"), T(L"朱里安軍")};
        c.text = party_name(g_who) + L"　" + army[party_army(g_who) & 3];
        return c;
    }
    int s = r - U_FIRST, w = party_worn(g_who, s);
    c.text = std::to_wstring(party_get(g_who, s));
    if (w >= 0) c.text += T(L"（裝備後 ") + std::to_wstring(w) + L"）";
    return c;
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
    if (r > U_HEAL || !tune_ready() || !backup()) return;
    Hold h;
    if (!h.ok) return;
    if (r == U_HEAL) { party_add(g_who, S_HP, 999); party_add(g_who, S_MP, 999); return; }
    party_add(g_who, r - U_FIRST, d * (fast ? 5 : 1));
}
