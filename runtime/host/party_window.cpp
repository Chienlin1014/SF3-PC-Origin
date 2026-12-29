// SF3-PC-Origin - the party's window. Every change goes straight into the game's memory, which waits meanwhile; the game's own
// routine then adds up what is worn. The saves are copied before the first change, and one button takes everything back.
#include "party_window.h"
#include "tune_menu.h"
#include "sf3.h"
#include "tune.h"
#include "ui.h"
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

namespace {
struct Hold { bool ok = game_hold(); ~Hold() { if (ok) game_release(); } };

struct Number { const wchar_t* name; int at, size, lo, hi, worn; bool sign; };
const Number kNumber[] = {
    {L"等級", AT_LEVEL, 1, 1, 99, 0}, {L"經驗值", AT_EXP, 1, 0, 99, 0}, {L"最大 HP", AT_HP_MAX, 2, 1, 999, 0}, {L"目前 HP", AT_HP, 2, 0, 999, 0},
    {L"最大 MP", AT_MP_MAX, 1, 0, 250, 0}, {L"目前 MP", AT_MP, 1, 0, 250, 0}, {L"攻擊力", AT_ATTACK, 1, 0, 250, AT_W_ATTACK}, {L"防禦力", AT_DEFENSE, 1, 0, 250, AT_W_ATTACK + 1},
    {L"敏捷度", AT_SPEED, 1, 0, 250, AT_W_ATTACK + 2}, {L"移動力", AT_MOVE, 1, 1, 15, AT_W_ATTACK + 3}, {L"運", AT_LUCK, 1, 0, 9, AT_W_LUCK},
    {L"每回合 HP 回復", AT_HP_BACK, 1, 0, 250, AT_W_HP_BACK}, {L"每回合 MP 回復", AT_MP_BACK, 1, 0, 200, AT_W_MP_BACK},
    {L"大地", AT_RESIST, 1, -100, 100, AT_W_RESIST, true}, {L"火炎", AT_RESIST + 1, 1, -100, 100, AT_W_RESIST + 1, true}, {L"冰雪", AT_RESIST + 2, 1, -100, 100, AT_W_RESIST + 2, true},
    {L"雷電", AT_RESIST + 3, 1, -100, 100, AT_W_RESIST + 3, true}, {L"疾風", AT_RESIST + 4, 1, -100, 100, AT_W_RESIST + 4, true}, {L"光明", AT_RESIST + 5, 1, -100, 100, AT_W_RESIST + 5, true},
    {L"黑暗", AT_RESIST + 6, 1, -100, 100, AT_W_RESIST + 6, true}, {L"擊倒敵人", AT_KILLS, 2, 0, 9999, 0}, {L"被擊倒", AT_LOST, 1, 0, 255, 0}};
const int kNumbers = (int)std::size(kNumber), kAbility = 13, kResist = 7;

enum Id { I_WHO = 100, I_ABOUT, I_GOLD, I_ENEMIES, I_TAB, I_NOTE, I_HEAL, I_BACK, I_CLOSE, I_WEAPON_SPELL, I_STRIKE, I_PANEL, I_NO_FRIENDS, I_FIELD_EXP,
          I_NUM = 200, I_WORN = 250, I_ITEM = 300, I_BROKEN = 310, I_SPELL = 320, I_SPELL_LEVEL = 330, I_KIND = 340, I_SKILL = 350, I_POINTS = 360, I_ARTS = 370, I_EFFECTS = 380,
          I_FRIEND = 400, I_FRIEND_NAME = 500, I_STEP = 600, I_SPIN = 1000 };       // I_SPIN + the number it turns
const wchar_t* const kStep[5] = {L"", L"友情關係", L"信賴關係", L"心領神會", L"心心相印"};       // as the game says it

HWND g_w, g_owner, g_panel;
void (*g_closed)();
HFONT g_font;
int g_dpi, g_who = -1, g_tab, g_scroll, g_content;
bool g_filling, g_changed;
std::vector<int> g_party, g_friends;
std::vector<uint8_t> g_before;
std::vector<std::pair<HWND, int>> g_page;                    // the controls of each tab

int S(int v) { return MulDiv(v, g_dpi, 96); }
HWND at(int id) { return GetDlgItem(g_w, id); }
void text(HWND h, const std::wstring& s) {
    wchar_t was[256] = L"";
    GetWindowTextW(h, was, 256);
    if (s != was) SetWindowTextW(h, s.c_str());
}
void text(int id, const std::wstring& s) { text(at(id), s); }
void note(const std::wstring& s) { text(I_NOTE, s); }

// A closed list is not to be turned by the wheel: what someone wears would change unseen.
LRESULT CALLBACK no_wheel(HWND h, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    if (m == WM_MOUSEWHEEL && !SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0)) return 0;
    return DefSubclassProc(h, m, a, b);
}

HWND make(const wchar_t* cls, const wchar_t* s, DWORD style, int id, int x, int y, int w, int h, int tab = -1, DWORD ex = 0, HWND in = nullptr) {
    HWND c = CreateWindowExW(ex, cls, s, WS_CHILD | (tab <= 0 ? WS_VISIBLE : 0) | style, S(x), S(y), S(w), S(h), in ? in : g_w, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, FALSE);
    if (tab >= 0) g_page.push_back({c, tab});
    return c;
}
void label(const wchar_t* s, int x, int y, int w, int tab, int id = 0, DWORD style = 0) { make(L"STATIC", s, SS_NOPREFIX | SS_CENTERIMAGE | style, id, x, y, w, 24, tab); }
void number(int id, int x, int y, int w, int tab, HWND in = nullptr) {      // a field and the two arrows that turn it
    make(L"EDIT", L"", WS_TABSTOP | ES_RIGHT | ES_AUTOHSCROLL, id, x, y, w - 18, 24, tab, WS_EX_CLIENTEDGE, in);
    HWND u = make(UPDOWN_CLASSW, L"", UDS_ARROWKEYS | UDS_NOTHOUSANDS, id + I_SPIN, x + w - 18, y, 18, 24, tab, 0, in);
    SendMessageW(u, UDM_SETBUDDY, (WPARAM)GetDlgItem(in ? in : g_w, id), 0);
    SendMessageW(u, UDM_SETRANGE32, 0, 1000000);
}
HWND list(int id, int x, int y, int w, int tab) {
    HWND c = make(L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, id, x, y, w, 420, tab);
    SetWindowSubclass(c, no_wheel, 1, 0);
    return c;
}
void add(HWND c, const std::wstring& s, int v) { SendMessageW(c, CB_SETITEMDATA, (WPARAM)SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)s.c_str()), v); }
int picked(HWND c) { int i = (int)SendMessageW(c, CB_GETCURSEL, 0, 0); return i < 0 ? -1 : (int)SendMessageW(c, CB_GETITEMDATA, (WPARAM)i, 0); }

std::wstring name_or(int of, int n) { std::wstring s = game_name(of, n); return s.empty() ? T(L"編號 ") + std::to_wstring(n) : s; }
// What a thing gives whoever wears it. In a list: what it adds and teaches; in full, for the one who wears it, also the rest.
std::wstring item_effects(int i, int who) {
    const Item t = item_get(i);
    std::wstring s;
    if (t.kind < 10) return s;
    auto say = [&](const std::wstring& a) { s += (s.empty() ? std::wstring() : std::wstring(L"、")) + a; };
    auto plus = [](int v) { return (v < 0 ? L" " : L" +") + std::to_wstring(v); };
    const bool full = who >= 0;
    int sum[23] = {}, art = 0, row = 0, skill = 0;
    for (int k = 14; k < 22; k += 2) {
        const int what = item_byte(i, k), v = item_byte(i, k + 1);
        if (what == 17) row = v; else if (what == 18) art = v; else if (what < 22) sum[what] += (int8_t)v;
        if (what == 21) sum[22] = 1;                        // its number is 0
    }
    sum[1] += t.attack; sum[2] += (int8_t)item_byte(i, 7);
    if (full) for (int k = 0; k < 4; ++k) if (unit_get(who, AT_SKILL + k * 4) == t.kind) skill = std::clamp(unit_get(who, AT_SKILL + k * 4 + 1), 0, 3);
    const wchar_t* const what[] = {L"", T(L"攻擊"), T(L"防禦"), T(L"敏捷"), T(L"移動"), T(L"運"), L"", T(L"每回合 HP"), T(L"每回合 MP")};
    for (int k = 1; k < 9; ++k) if (sum[k] && *what[k] && (full || k > 1 || !t.weapon)) say(what[k] + plus(sum[k]));
    if (sum[19]) say(T(L"會心") + plus(sum[19]));
    if (sum[20]) say(T(L"反擊") + plus(sum[20]) + (g_sf3_scenario > 1 ? T(L"（原版未生效）") : L""));       // the later scenarios' routine passes it over
    for (int k = 0; k < kResist; ++k) if (const int v = sum[9 + k]) {       // those alike are said together
        std::wstring n;
        for (int j = k; j < kResist; ++j) if (sum[9 + j] == v) { n += (n.empty() ? L"" : L"・") + std::wstring(T(kNumber[kAbility + j].name)); sum[9 + j] = 0; }
        say(n + T(L"抗性") + plus(v));
    }
    if (art) say(T(L"必殺技 ") + name_or(N_ART, art));
    int spell, level;
    if (row && item_spell(row, skill, spell, level)) say(T(L"學會魔法 ") + name_or(N_SPELL, spell) + (full ? T(L" 等級 ") + std::to_wstring(level) : L""));
    if (full) {
        static const int kStrength[4][5] = {{0, 0, 0, 0, 0}, {0, 2, 3, 3, 4}, {0, 4, 5, 6, 8}, {0, 6, 8, 12, 16}};     // X013's, the same on every disc
        if (const int v = kStrength[skill][std::min(item_byte(i, 9), 4)]) say(T(L"魔法威力") + plus(v));
        const wchar_t* const whom[] = {L"", T(L"對斧類"), T(L"對劍類"), T(L"對槍類"), T(L"對飛行"), T(L"對魔獸"), T(L"對邪惡"), T(L"對魔法系"), T(L"對特定強敵")};
        for (int k : {10, 12}) if (const int a = item_byte(i, k), v = item_byte(i, k + 1); a > 0 && a < 9 && v) say(whom[a] + plus(v) + L"%");
        if (const int r = item_byte(i, 5); t.weapon && r > 0x11) say(T(L"射程 ") + std::to_wstring(r & 15) + L"～" + std::to_wstring(r >> 4));
        if (item_byte(i, 3) & 2) say(T(L"使用時 ") + name_or(N_SPELL, item_byte(i, 22)) + T(L" 等級 ") + std::to_wstring(item_byte(i, 23)));
    }
    if (item_cursed(i)) say(g_tune.uncurse ? T(L"詛咒（已設為無效）") : T(L"詛咒"));
    if (sum[22]) say(T(L"抑制武器的詛咒"));
    return s;
}
std::wstring item_text(int i) {
    Item t = item_get(i);
    std::wstring s = name_or(N_ITEM, i), e = item_effects(i, -1);
    if (!e.empty()) e = L"　" + e;
    if (t.weapon) return s + L"（" + game_name(N_WEAPON, t.kind) + T(L"・攻擊 ") + std::to_wstring(t.attack) + L"）" + e;
    return s + (t.kind == 1 ? t.key ? T(L"（重要物品）") : T(L"（道具）") : t.kind ? T(L"（飾品）") : L"") + e;
}
void pick(HWND c, int v, std::wstring (*name)(int)) {        // what the game has but the list does not is put at its end
    int n = (int)SendMessageW(c, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < n; ++i) if ((int)SendMessageW(c, CB_GETITEMDATA, (WPARAM)i, 0) == v) {
        if ((int)SendMessageW(c, CB_GETCURSEL, 0, 0) != i) SendMessageW(c, CB_SETCURSEL, (WPARAM)i, 0);
        return;
    }
    add(c, name(v), v);
    SendMessageW(c, CB_SETCURSEL, (WPARAM)n, 0);
}

// ---- from the game to the window ---------------------------------------------------------------------------------
int field(const Number& f) { int v = unit_get(g_who, f.at, f.size); return f.sign ? (int8_t)v : v; }
void show() {                                               // with the game held
    g_filling = true;
    const wchar_t* const army[4] = {L"", T(L"辛比歐斯軍"), T(L"梅迪恩軍"), T(L"朱里安軍")};
    text(I_ABOUT, std::wstring(army[party_army(g_who) & 3]) + L"　" + game_name(N_CLASS, unit_get(g_who, AT_CLASS)));
    text(I_GOLD, std::to_wstring(party_gold()));
    SendMessageW(at(I_ENEMIES), CB_SETCURSEL, (WPARAM)party_enemies(), 0);
    for (int i = 0; i < kNumbers; ++i) {
        const Number& f = kNumber[i];
        text(I_NUM + i, std::to_wstring(field(f)));
        if (f.worn) { int w = unit_get(g_who, f.worn); text(I_WORN + i, std::to_wstring(f.sign ? (int8_t)w : w)); }
    }
    text(I_STRIKE, T(L"裝備後的會心 ") + std::to_wstring((int8_t)unit_get(g_who, AT_CRITICAL)) + T(L"、反擊 ") + std::to_wstring((int8_t)unit_get(g_who, AT_COUNTER)));
    for (int i = 0; i < 6; ++i) {
        int v = unit_get(g_who, AT_WORN + i * 2, 2);
        pick(at(I_ITEM + i), v & 0x1FF, item_text);
        Button_SetCheck(at(I_BROKEN + i), v & kItemBroken ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(at(I_BROKEN + i), v & 0x1FF);
    }
    for (int i = 0; i < 2; ++i) text(I_EFFECTS + i, item_effects(unit_get(g_who, AT_WORN + i * 2, 2) & 0x1FF, g_who));
    int ws, wl;
    const bool worn = unit_worn_spell(g_who, ws, wl);       // then the fourth place is not the player's to choose
    for (int i = 0; i < 4; ++i) {
        int s = unit_get(g_who, AT_SPELL + i * 2), l = unit_get(g_who, AT_SPELL + i * 2 + 1), n = std::max(spell_levels(s), s ? l : 0);
        pick(at(I_SPELL + i), s, [](int v) { return name_or(N_SPELL, v); });
        HWND c = at(I_SPELL_LEVEL + i);
        if ((int)SendMessageW(c, CB_GETCOUNT, 0, 0) != n) {
            SendMessageW(c, CB_RESETCONTENT, 0, 0);
            for (int k = 1; k <= n; ++k) add(c, T(L"等級 ") + std::to_wstring(k), k);
        }
        SendMessageW(c, CB_SETCURSEL, (WPARAM)(l - 1), 0);
        EnableWindow(c, s != 0 && (i < 3 || !worn));
    }
    EnableWindow(at(I_SPELL + 3), !worn);
    std::wstring hint = T(L"裝備中的武器沒有附帶魔法，第四格可以自己選；換上有附帶魔法的武器時，以武器的為準。");
    if (!worn && !unit_get(g_who, AT_SPELL)) hint = T(L"遊戲的魔法選單從第一格開始，所以前三格都空著時，在第四格選的魔法會放進第一格。");
    if (worn) {
        int by = 0;
        for (int i = 1; i >= 0; --i) for (int k = 14; k < 22; k += 2) if (const int v = unit_get(g_who, AT_WORN + i * 2, 2) & 0x1FF; item_byte(v, k) == 17) by = v;
        hint = T(L"第四格是「") + name_or(N_ITEM, by) + T(L"」附帶的魔法，隨裝備而定，不能更改。");
        if (const int own = unit_get(g_who, AT_OWN_SPELL)) hint += T(L"換下後會恢復自選的「") + name_or(N_SPELL, own) + L"」。";
    }
    if (!unit_get(g_who, AT_MP_MAX) && (unit_get(g_who, AT_SPELL) || unit_get(g_who, AT_SPELL + 6))) hint += T(L"最大 MP 是 0，要先在「能力」頁調高才能施放。");
    text(I_WEAPON_SPELL, hint);
    for (int i = 0; i < 4; ++i) {
        int k = unit_get(g_who, AT_SKILL + i * 4), l = unit_get(g_who, AT_SKILL + i * 4 + 1);
        text(I_KIND + i, k ? game_name(N_WEAPON, k) : L"－");
        SendMessageW(at(I_SKILL + i), CB_SETCURSEL, k ? (WPARAM)std::min(l, 3) : (WPARAM)-1, 0);
        text(I_POINTS + i, k ? std::to_wstring(unit_get(g_who, AT_SKILL + i * 4 + 2, 2)) : L"");
        for (int id : {I_SKILL + i, I_POINTS + i, I_POINTS + i + I_SPIN}) EnableWindow(at(id), k != 0);
        std::wstring s;
        for (int j = 0; j < 3; ++j) if (int a = unit_get(g_who, AT_ART + i * 3 + j)) s += (s.empty() ? L"" : L"、") + name_or(N_ART, a);
        text(I_ARTS + i, s.empty() ? L"" : T(L"必殺技：") + s);
    }
    for (int i = 0; i < (int)g_friends.size(); ++i) {
        int v = friend_get(g_who, g_friends[i]);
        text(GetDlgItem(g_panel, I_FRIEND + i), std::to_wstring(v));
        text(GetDlgItem(g_panel, I_STEP + i), T(kStep[friend_step(v)]));
    }
    g_filling = false;
}

void panel_scroll(int to) {
    RECT r;
    GetClientRect(g_panel, &r);
    to = std::clamp(to, 0, std::max(0, g_content - (int)r.bottom));
    SCROLLINFO s{sizeof s, SIF_PAGE | SIF_POS | SIF_RANGE, 0, std::max(0, g_content - 1), (UINT)r.bottom, to};
    SetScrollInfo(g_panel, SB_VERT, &s, TRUE);
    if (to != g_scroll) ScrollWindowEx(g_panel, 0, g_scroll - to, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
    g_scroll = to;
}
void someone() {                                            // another character: what belongs to them alone
    g_filling = true;
    std::vector<std::pair<int, int>> weapon, other;
    for (int i = 1; i < item_count(); ++i) {
        Item t = item_get(i);
        if (t.kind < 10 || game_name(N_ITEM, i).empty() || !unit_can_wear(g_who, i)) continue;
        (t.weapon ? weapon : other).push_back({t.kind * 1000 + t.attack, i});
    }
    for (int k = 0; k < 2; ++k) {
        HWND c = at(I_ITEM + k);
        SendMessageW(c, CB_RESETCONTENT, 0, 0);
        add(c, T(L"（沒有裝備）"), 0);
        auto& v = k ? other : weapon;
        if (!k) std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (auto& [_, i] : v) add(c, item_text(i), i);
    }
    SendMessageW(g_panel, WM_SETREDRAW, FALSE, 0);
    panel_scroll(0);
    for (HWND c; (c = GetWindow(g_panel, GW_CHILD));) DestroyWindow(c);
    g_friends.clear();
    for (int o : g_party) if (o != g_who && party_army(o) == party_army(g_who)) g_friends.push_back(o);      // only one army's are ever friends
    for (int i = 0; i < (int)g_friends.size(); ++i) {
        int y = 4 + i * 28;
        make(L"STATIC", party_name(g_friends[i]).c_str(), SS_NOPREFIX | SS_CENTERIMAGE | SS_ENDELLIPSIS, I_FRIEND_NAME + i, 6, y, 88, 24, -1, 0, g_panel);
        number(I_FRIEND + i, 96, y, 58, -1, g_panel);
        make(L"STATIC", L"", SS_NOPREFIX | SS_CENTERIMAGE, I_STEP + i, 160, y, 66, 24, -1, 0, g_panel);
    }
    g_content = S(8 + (int)g_friends.size() * 28);
    if (g_friends.empty()) make(L"STATIC", T(L"還沒有其他同伴"), SS_NOPREFIX, I_NO_FRIENDS, 6, 8, 200, 24, -1, 0, g_panel);
    panel_scroll(0);
    SendMessageW(g_panel, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(g_panel, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
    g_filling = false;
    show();
}

// ---- from the window to the game ---------------------------------------------------------------------------------
template <class F> void change(F f) {                       // one change, once the saves have been copied
    if (g_filling) return;
    bool ok = tune_backup();
    Hold h;
    if (!h.ok || !g_w) return;
    if (ok) { f(); if (!g_changed) note(T(L"已更改。存檔後才會寫進存檔；更改前的存檔已備份在 saves\\backup")); g_changed = true; }
    else note(T(L"無法備份存檔，所以沒有更改"));
    show();
}
void set_number(int i, int v) {
    const Number& f = kNumber[i];
    v = std::clamp(v, f.lo, f.at == AT_HP ? unit_get(g_who, AT_HP_MAX, 2) : f.at == AT_MP ? unit_get(g_who, AT_MP_MAX) : f.hi);
    unit_put(g_who, f.at, f.size, v);
    if (f.at == AT_HP_MAX && unit_get(g_who, AT_HP, 2) > v) unit_put(g_who, AT_HP, 2, v);
    if (f.at == AT_MP_MAX && unit_get(g_who, AT_MP) > v) unit_put(g_who, AT_MP, 1, v);
    if (f.worn) unit_work_out(g_who);
}
// What a field holds now, in the game
bool value_of(int id, int& v) {
    if (id >= I_NUM && id < I_NUM + kNumbers) v = field(kNumber[id - I_NUM]);
    else if (id >= I_POINTS && id < I_POINTS + 4) v = unit_get(g_who, AT_SKILL + (id - I_POINTS) * 4 + 2, 2);
    else if (id >= I_FRIEND && id < I_FRIEND + (int)g_friends.size()) v = friend_get(g_who, g_friends[id - I_FRIEND]);
    else if (id == I_GOLD) v = party_gold();
    else return false;
    return true;
}
void put_value(int id, int v) {
    change([&] {
        if (id >= I_NUM && id < I_NUM + kNumbers) set_number(id - I_NUM, v);
        else if (id >= I_POINTS && id < I_POINTS + 4) unit_skill_set(g_who, id - I_POINTS, std::clamp(v, 0, kSkillMost));
        else if (id == I_GOLD) party_gold_set(v);
        else friend_set(g_who, g_friends[id - I_FRIEND], std::clamp(v, 0, kFriendMost));
    });
}
void typed(HWND edit) {                                     // a field is left, or Enter was pressed in it
    if (g_filling || !edit) return;
    int id = GetDlgCtrlID(edit), was;
    { Hold h; if (!h.ok || !value_of(id, was)) return; }
    wchar_t s[32] = L"", *e;
    GetWindowTextW(edit, s, 32);
    long v = std::wcstol(s, &e, 10);
    if (e != s && v != was) put_value(id, (int)std::clamp(v, -1000000L, 1000000L));
    else { g_filling = true; text(edit, std::to_wstring(was)); g_filling = false; }
}
void item_set(int slot, int v) {
    unit_put(g_who, AT_WORN + slot * 2, 2, v);
    if (slot >= 2) {                                        // the game keeps no gaps between the things carried
        int n = 0;
        for (int i = 0; i < 4; ++i) if (int x = unit_get(g_who, AT_CARRY + i * 2, 2)) unit_put(g_who, AT_CARRY + n++ * 2, 2, x);
        while (n < 4) unit_put(g_who, AT_CARRY + n++ * 2, 2, 0);
    } else unit_work_out(g_who);
}
void spell_set(int slot, int s, int l) {
    if (slot == 3 && s && !unit_get(g_who, AT_SPELL)) slot = 0;     // the game's menu begins there
    if (slot == 3) { unit_own_spell(g_who, s, std::clamp(l, 1, std::max(1, spell_levels(s)))); return; }
    unit_put(g_who, AT_SPELL + slot * 2, 1, s);
    unit_put(g_who, AT_SPELL + slot * 2 + 1, 1, s ? std::clamp(l, 1, std::max(1, spell_levels(s))) : 0);
    int n = 0, all[3][2];
    for (int i = 0; i < 3; ++i) if (int x = unit_get(g_who, AT_SPELL + i * 2)) { all[n][0] = x; all[n++][1] = unit_get(g_who, AT_SPELL + i * 2 + 1); }
    for (int i = 0; i < 3; ++i) { unit_put(g_who, AT_SPELL + i * 2, 1, i < n ? all[i][0] : 0); unit_put(g_who, AT_SPELL + i * 2 + 1, 1, i < n ? all[i][1] : 0); }
    if (const int own = unit_get(g_who, AT_OWN_SPELL); own && !n) {     // only the fourth is left: it moves up
        unit_put(g_who, AT_SPELL, 1, own);
        unit_put(g_who, AT_SPELL + 1, 1, unit_get(g_who, AT_OWN_SPELL + 1));
        unit_own_spell(g_who, 0, 0);
    }
}
void command(int id, int code, HWND from) {
    if (code == EN_KILLFOCUS && (id == I_GOLD || (id >= I_NUM && id < I_NUM + kNumbers) || (id >= I_POINTS && id < I_POINTS + 4))) { typed(from); return; }
    if (code == CBN_SELCHANGE) {
        if (g_filling) return;
        int v = picked(from);
        if (id == I_WHO) { Hold h; if (h.ok) { g_who = v; someone(); } }
        else if (id == I_ENEMIES) change([&] { party_enemies_set((int)SendMessageW(from, CB_GETCURSEL, 0, 0)); });
        else if (id >= I_ITEM && id < I_ITEM + 6) change([&] { item_set(id - I_ITEM, v); });
        else if (id >= I_SPELL && id < I_SPELL + 4) {
            bool twice = false;
            { Hold h; if (h.ok) for (int i = 0; i < 4; ++i) twice |= v && i != id - I_SPELL && (i < 3 || IsWindowEnabled(at(I_SPELL + 3))) && unit_get(g_who, AT_SPELL + i * 2) == v; if (h.ok && twice) show(); }
            if (twice) note(T(L"這個魔法已經學會了"));
            else change([&] { spell_set(id - I_SPELL, v, unit_get(g_who, AT_SPELL + (id - I_SPELL) * 2 + 1)); });
        } else if (id >= I_SPELL_LEVEL && id < I_SPELL_LEVEL + 4) change([&] { if (id == I_SPELL_LEVEL + 3) unit_own_spell(g_who, unit_get(g_who, AT_SPELL + 6), v); else unit_put(g_who, AT_SPELL + (id - I_SPELL_LEVEL) * 2 + 1, 1, v); });
        else if (id >= I_SKILL && id < I_SKILL + 4) change([&] { unit_skill_set(g_who, id - I_SKILL, unit_skill_points((int)SendMessageW(from, CB_GETCURSEL, 0, 0))); });
        return;
    }
    if (code != BN_CLICKED) return;
    if (id >= I_BROKEN && id < I_BROKEN + 6) change([&] { int a = AT_WORN + (id - I_BROKEN) * 2, v = unit_get(g_who, a, 2) & ~kItemBroken; unit_put(g_who, a, 2, v | (Button_GetCheck(from) ? kItemBroken : 0)); if (id < I_BROKEN + 2) unit_work_out(g_who); });
    if (id == I_HEAL) change([&] { unit_put(g_who, AT_HP, 2, unit_get(g_who, AT_HP_MAX, 2)); unit_put(g_who, AT_MP, 1, unit_get(g_who, AT_MP_MAX)); });
    if (id == I_FIELD_EXP) {
        int n = field_there() ? -1 : 0;                     // -1: the saves could not be copied, and the note says so
        if (n) change([&] { n = field_exp(); });
        if (n >= 0) note(field_exp_said(n));
    }
    if (id == I_BACK) {
        { Hold h; if (h.ok) { party_restore(g_before); show(); } }
        g_changed = false;
        note(T(L"所有角色、友情值與金錢都已回到開啟這個視窗時的樣子"));
    }
    if (id == IDOK) typed(GetFocus());                      // Enter
    if (id == I_CLOSE || id == IDCANCEL) { SetFocus(at(I_CLOSE)); DestroyWindow(g_w); }
}
LRESULT spin(NMUPDOWN* n) {
    int id = (int)n->hdr.idFrom - I_SPIN, v;
    HWND edit = GetDlgItem(GetParent(n->hdr.hwndFrom), id);
    typed(edit);
    { Hold h; if (!h.ok || !value_of(id, v)) return 1; }
    int by = n->iDelta > 0 ? 1 : -1;                        // the arrow up counts up
    if (id == I_GOLD) by *= 1000;
    if (id >= I_POINTS && id < I_POINTS + 4) by *= 10;
    put_value(id, v + by);
    SendMessageW(edit, EM_SETSEL, 0, -1);
    return 1;
}

LRESULT CALLBACK panel_proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_VSCROLL: {
        SCROLLINFO s{sizeof s, SIF_ALL};
        GetScrollInfo(w, SB_VERT, &s);
        int to = g_scroll, c = LOWORD(a);
        to += c == SB_LINEUP ? -S(28) : c == SB_LINEDOWN ? S(28) : c == SB_PAGEUP ? -(int)s.nPage : c == SB_PAGEDOWN ? (int)s.nPage : 0;
        panel_scroll(c == SB_THUMBTRACK || c == SB_THUMBPOSITION ? s.nTrackPos : to);
        return 0;
    }
    case WM_MOUSEWHEEL: panel_scroll(g_scroll - GET_WHEEL_DELTA_WPARAM(a) * S(28) * 2 / WHEEL_DELTA); return 0;
    case WM_COMMAND:
        if (HIWORD(a) == EN_KILLFOCUS && LOWORD(a) >= I_FRIEND && LOWORD(a) < I_FRIEND + 60) typed((HWND)b);
        if (HIWORD(a) == EN_SETFOCUS) {                     // a field reached with Tab comes into view
            RECT r, c;
            GetWindowRect((HWND)b, &r); MapWindowPoints(nullptr, w, (POINT*)&r, 2); GetClientRect(w, &c);
            if (r.top < 0) panel_scroll(g_scroll + r.top - S(4)); else if (r.bottom > c.bottom) panel_scroll(g_scroll + r.bottom - c.bottom + S(4));
        }
        return 0;
    case WM_NOTIFY: if (((NMHDR*)b)->code == (UINT)UDN_DELTAPOS) return spin((NMUPDOWN*)b); break;
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)a, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }
    return DefWindowProcW(w, m, a, b);
}

void tab_to(int t) {
    g_tab = t;
    // The two pages stand on the same place: one goes and the other comes at once, and then everything is drawn anew.
    const bool seen = IsWindowVisible(g_w);
    if (seen) SendMessageW(g_w, WM_SETREDRAW, FALSE, 0);
    for (int now : {0, 1}) for (auto& [c, on] : g_page) if ((on == t) == (now == 1)) ShowWindow(c, now ? SW_SHOW : SW_HIDE);
    if (!seen) return;                                      // it is being opened: drawing on again would show it too soon
    SendMessageW(g_w, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(g_w, nullptr, nullptr, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
}
void build() {
    label(T(L"角色"), 14, 12, 40, -1);
    list(I_WHO, 54, 12, 170, -1);
    label(L"", 234, 12, 220, -1, I_ABOUT, SS_ENDELLIPSIS);
    label(T(L"持有金錢"), 470, 12, 64, -1);
    number(I_GOLD, 536, 12, 96, -1);
    label(T(L"敵人強度"), 652, 12, 64, -1);
    HWND e = list(I_ENEMIES, 718, 12, 160, -1);
    for (const wchar_t* s : {T(L"標準"), T(L"較強"), T(L"非常強"), T(L"變態")}) SendMessageW(e, CB_ADDSTRING, 0, (LPARAM)s);

    HWND t = make(WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, I_TAB, 12, 48, 612, 26);          // only its two ears: what is on a page stands on the window itself
    for (const wchar_t* s : {T(L"能力"), T(L"裝備、魔法與熟練度")}) { TCITEMW i{TCIF_TEXT}; i.pszText = (LPWSTR)s; SendMessageW(t, TCM_INSERTITEMW, 99, (LPARAM)&i); }
    SendMessageW(t, TCM_SETPADDING, 0, MAKELPARAM(S(14), S(4)));

    auto group = [](const wchar_t* s, int x, int y, int w, int h, int tab) { make(L"BUTTON", s, BS_GROUPBOX, 0, x, y, w, h, tab, WS_EX_TRANSPARENT); };     // a frame does not wipe its inside: the window must
    group(T(L"能力"), 24, 82, 290, 508, 0);
    label(T(L"本身"), 146, 98, 66, 0, 0, SS_CENTER); label(T(L"裝備後"), 236, 98, 60, 0, 0, SS_CENTER);
    group(T(L"屬性抗性"), 326, 82, 286, 294, 0);
    label(T(L"本身"), 438, 98, 66, 0, 0, SS_CENTER); label(T(L"裝備後"), 526, 98, 60, 0, 0, SS_CENTER);
    group(T(L"戰績與其他"), 326, 384, 286, 206, 0);
    for (int i = 0; i < kNumbers; ++i) {
        const Number& f = kNumber[i];
        int k = i < kAbility ? i : i < kAbility + kResist ? i - kAbility : i - kAbility - kResist;
        int x = i < kAbility ? 38 : 340, y = i < kAbility + kResist ? 122 + k * 35 : 410 + k * 35;
        label(T(f.name), x, y, i < kAbility ? 104 : 90, 0);
        number(I_NUM + i, i < kAbility ? 146 : 438, y, 82, 0);
        if (f.worn) label(L"", i < kAbility ? 236 : 526, y, 60, 0, I_WORN + i, SS_CENTER);
    }
    label(L"", 340, 482, 262, 0, I_STRIKE);
    label(T(L"等級只改數字，不會跟著增加能力"), 340, 514, 262, 0);
    make(L"BUTTON", T(L"場上角色經驗值都設為 99"), WS_TABSTOP, I_FIELD_EXP, 340, 550, 258, 28, 0);

    group(T(L"裝備中"), 24, 82, 350, 168, 1);
    group(T(L"持有物"), 24, 252, 350, 134, 1);
    for (int i = 0; i < 6; ++i) {
        const wchar_t* const what[6] = {T(L"武器"), T(L"飾品"), T(L"一"), T(L"二"), T(L"三"), T(L"四")};
        int y = i < 2 ? 102 + i * 82 : 270 + (i - 2) * 28;
        label(what[i], 36, y, 34, 1);
        SendMessageW(list(I_ITEM + i, 72, y, 238, 1), CB_SETDROPPEDWIDTH, (WPARAM)S(640), 0);
        if (i < 2) make(L"STATIC", L"", SS_NOPREFIX, I_EFFECTS + i, 36, y + 28, 334, i ? 34 : 50, 1);
        make(L"BUTTON", T(L"損壞"), WS_TABSTOP | BS_AUTOCHECKBOX, I_BROKEN + i, 318, y, 52, 24, 1);
    }
    group(T(L"魔法"), 384, 82, 228, 304, 1);
    for (int i = 0; i < 4; ++i) { list(I_SPELL + i, 396, 106 + i * 36, 118, 1); list(I_SPELL_LEVEL + i, 522, 106 + i * 36, 80, 1); }
    make(L"STATIC", L"", SS_NOPREFIX, I_WEAPON_SPELL, 396, 252, 206, 128, 1);
    group(T(L"武器熟練度"), 24, 390, 588, 200, 1);
    for (int i = 0; i < 4; ++i) {
        int y = 412 + i * 34;
        label(L"", 36, y, 52, 1, I_KIND + i);
        HWND c = list(I_SKILL + i, 90, y, 82, 1);
        for (int l = 0; l < 4; ++l) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)(T(L"等級 ") + std::to_wstring(l)).c_str());
        label(T(L"經驗"), 184, y, 34, 1);
        number(I_POINTS + i, 220, y, 80, 1);
        label(L"", 312, y, 292, 1, I_ARTS + i, SS_ENDELLIPSIS);
    }
    label(T(L"經驗 70、150、250 分別升到等級 1、2、3，必殺技會一起學會或忘記"), 36, 552, 560, 1);

    label(T(L"與同軍夥伴的友情值"), 640, 50, 240, -1);
    g_panel = make(L"SF3-PC-OriginPanel", L"", WS_VSCROLL | WS_CLIPCHILDREN, I_PANEL, 636, 78, 246, 488, -1, WS_EX_CLIENTEDGE | WS_EX_CONTROLPARENT);
    label(T(L"10 友情　20 信賴　30 心領神會　45 心心相印"), 636, 572, 250, -1, 0, SS_CENTER);

    label(T(L"改的是目前的進度，存檔後才會寫進存檔"), 14, 612, 520, -1, I_NOTE, SS_ENDELLIPSIS);
    make(L"BUTTON", T(L"HP、MP 全滿"), WS_TABSTOP, I_HEAL, 548, 608, 104, 32);
    make(L"BUTTON", T(L"全部還原"), WS_TABSTOP, I_BACK, 660, 608, 104, 32);
    make(L"BUTTON", T(L"關閉"), WS_TABSTOP, I_CLOSE, 772, 608, 110, 32);
}
void fill_lists() {
    for (int i = 0; i < (int)g_party.size(); ++i) add(at(I_WHO), party_name(g_party[i]), g_party[i]);
    std::vector<std::pair<int, int>> all;                   // by what they are, the things to use first
    for (int i = 1; i < item_count(); ++i) if (Item t = item_get(i); t.kind && !game_name(N_ITEM, i).empty()) all.push_back({t.kind == 1 ? t.key ? 900000 : 0 : (t.weapon ? 1 + t.kind : 1 + 0x7A) * 1000 + (t.weapon ? t.attack : 0), i});
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (int k = 2; k < 6; ++k) { add(at(I_ITEM + k), T(L"（空）"), 0); for (auto& [_, i] : all) add(at(I_ITEM + k), item_text(i), i); }
    for (int k = 0; k < 4; ++k) { add(at(I_SPELL + k), T(L"（無）"), 0); for (int s = 1; s < 80; ++s) if (spell_levels(s)) add(at(I_SPELL + k), name_or(N_SPELL, s), s); }
}

LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_COMMAND: command(LOWORD(a), HIWORD(a), (HWND)b); return 0;
    case WM_NOTIFY: {
        NMHDR* n = (NMHDR*)b;
        if (n->code == (UINT)UDN_DELTAPOS) return spin((NMUPDOWN*)b);
        if (n->idFrom == I_TAB && n->code == (UINT)TCN_SELCHANGE) tab_to((int)SendMessageW(n->hwndFrom, TCM_GETCURSEL, 0, 0));
        return 0;
    }
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)a, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_CLOSE: command(I_CLOSE, BN_CLICKED, nullptr); return 0;
    case WM_DESTROY:
        EnableWindow(g_owner, TRUE);
        SetForegroundWindow(g_owner);
        g_w = g_panel = nullptr;
        g_page.clear(); g_friends.clear();
        DeleteObject(g_font);
        g_closed();
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
}  // namespace

HWND party_window() { return g_w; }
bool party_window_message(MSG& m) { return g_w && (m.hwnd == g_w || IsChild(g_w, m.hwnd)) && IsDialogMessageW(g_w, &m); }
void party_window_open(HWND owner, void (*closed)()) {
    static bool once;
    HINSTANCE in = GetModuleHandleW(nullptr);
    if (!once) {
        once = true;
        INITCOMMONCONTROLSEX i{sizeof i, ICC_TAB_CLASSES | ICC_UPDOWN_CLASS | ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&i);
        WNDCLASSEXW c{sizeof c};
        c.hInstance = in;
        c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        c.lpfnWndProc = proc; c.lpszClassName = L"SF3-PC-OriginParty"; RegisterClassExW(&c);
        c.lpfnWndProc = panel_proc; c.lpszClassName = L"SF3-PC-OriginPanel"; RegisterClassExW(&c);
    }
    Hold h;
    g_owner = owner; g_closed = closed;
    if (h.ok) g_party = party();
    if (!h.ok || g_party.empty()) { closed(); return; }
    if (std::find(g_party.begin(), g_party.end(), g_who) == g_party.end()) g_who = g_party[0];
    g_before = party_copy();
    g_changed = false; g_tab = g_scroll = 0;

    MONITORINFO mon{sizeof mon};
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mon);
    int sw = mon.rcWork.right - mon.rcWork.left, sh = mon.rcWork.bottom - mon.rcWork.top;
    g_dpi = (int)GetDpiForWindow(owner);
    RECT r;
    auto size = [&] { r = {0, 0, S(896), S(652)}; AdjustWindowRectExForDpi(&r, WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME, GetDpiForWindow(owner)); };
    for (size(); g_dpi > 72 && (r.right - r.left > sw || r.bottom - r.top > sh); size()) g_dpi -= 4;     // a small screen: everything smaller
    int ww = r.right - r.left, wh = r.bottom - r.top;
    RECT o;
    GetWindowRect(owner, &o);
    int x = std::clamp((int)(o.left + o.right - ww) / 2, (int)mon.rcWork.left, std::max((int)mon.rcWork.left, (int)mon.rcWork.right - ww));
    int y = std::clamp((int)(o.top + o.bottom - wh) / 2, (int)mon.rcWork.top, std::max((int)mon.rcWork.top, (int)mon.rcWork.bottom - wh));
    g_font = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, ui_font());
    g_w = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SF3-PC-OriginParty", T(L"角色資料"), WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, x, y, ww, wh, owner, nullptr, in, nullptr);
    g_filling = true;
    build();
    fill_lists();
    pick(at(I_WHO), g_who, party_name);
    tab_to(0);
    someone();
    EnableWindow(owner, FALSE);
    ShowWindow(g_w, SW_SHOW);
    RedrawWindow(g_w, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    SetFocus(at(I_WHO));
}
