#include "menu.h"
#include "config.h"
#include "keys_page.h"
#include "pen.h"
#include "sf3.h"
#include "text.h"
#include "tune.h"
#include "tune_menu.h"
#include "ui.h"
#include <cstdio>
#include <cstdlib>
#include <iterator>

// ---- the rows ------------------------------------------------------------------------------------------------------
enum Row { M_BACK, M_QSAVE, M_QLOAD, M_FULL, M_KEYS, M_QUIT, M_WINDOW, M_WIDE, M_DETAIL, M_TEXTURE, M_SIXTY, M_FILTER, M_WATER, M_FILL,
           M_SPEED_ON, M_SPEED, M_ENEMY, M_SMOOTH, M_VOLUME, M_LANG, M_FONT, M_BOLD, M_UI, M_ROWS, TUNE = 100, UNIT = 200 };      // TUNE + TuneRow, UNIT + UnitRow
enum Kind { SWITCH, PICK, STEP, SLIDE, DO };
namespace { struct Card { const wchar_t* title; int col; std::vector<int> rows; }; }
static const std::vector<Card>& cards(int tab) {
    static const std::vector<Card> all[] = {
        {{L"", 0, {M_BACK, M_QSAVE, M_QLOAD, M_FULL, M_KEYS, M_QUIT}}},
        {{L"顯示", 0, {M_FULL, M_WINDOW, M_WIDE}}, {L"修正", 0, {M_WATER, M_FILL}}, {L"繪圖", 1, {M_DETAIL, M_TEXTURE, M_SIXTY, M_FILTER}}},
        {{L"速度", 0, {M_SPEED_ON, M_SPEED, M_ENEMY, M_SMOOTH}}, {L"聲音", 1, {M_VOLUME}}},
        {{L"遊戲文字", 0, {M_LANG, M_FONT, M_BOLD}}, {L"選單與視窗", 1, {M_UI}}},
        {{L"戰鬥獲得", 0, {TUNE + T_EXP, TUNE + T_GOLD, TUNE + T_FRIENDS, TUNE + T_SKILL}}, {L"進度", 0, {TUNE + T_MONEY, TUNE + T_UNITS, TUNE + T_FIELD}},
         {L"規則", 1, {TUNE + T_ENEMIES, TUNE + T_KEEP, TUNE + T_GROWTH, TUNE + T_CURSE, TUNE + T_FIX, TUNE + T_BLOOD}}, {L"其他", 1, {TUNE + T_RESET, TUNE + T_BACKUPS}}},
        {},
        {{L"角色", 0, {UNIT + U_WHO, UNIT + U_FIRST + S_LEVEL, UNIT + U_FIRST + S_EXP}},
         {L"能力", 0, {UNIT + U_FIRST + S_ATTACK, UNIT + U_FIRST + S_DEFENSE, UNIT + U_FIRST + S_SPEED, UNIT + U_FIRST + S_MOVE, UNIT + U_FIRST + S_LUCK}},
         {L"HP 與 MP", 1, {UNIT + U_FIRST + S_HP_MAX, UNIT + U_FIRST + S_HP, UNIT + U_FIRST + S_MP_MAX, UNIT + U_FIRST + S_MP, UNIT + U_HEAL}}, {L"", 1, {UNIT + U_BACK}}}};
    return all[tab];
}
static Kind kind(int id) {
    switch (id) {
    case M_BACK: case M_QSAVE: case M_QLOAD: case M_KEYS: case M_QUIT: case TUNE + T_UNITS: case TUNE + T_FIELD: case TUNE + T_RESET: case TUNE + T_BACKUPS: case UNIT + U_HEAL: case UNIT + U_BACK: return DO;
    case M_FULL: case M_WATER: case M_FILL: case M_SPEED_ON: case M_SMOOTH: case M_BOLD:
    case TUNE + T_KEEP: case TUNE + T_GROWTH: case TUNE + T_FIX: case TUNE + T_CURSE: case TUNE + T_BLOOD: return SWITCH;
    case M_WIDE: case M_TEXTURE: case M_SIXTY: case M_FILTER: case M_ENEMY: case M_LANG: case M_UI: case TUNE + T_GOLD: case TUNE + T_FRIENDS: case TUNE + T_SKILL: case TUNE + T_ENEMIES: return PICK;
    case M_VOLUME: return SLIDE;
    }
    return STEP;
}
static std::wstring name(int id) {
    static const wchar_t* const n[M_ROWS] = {L"繼續遊戲", L"即時存檔", L"即時讀檔", L"全螢幕", L"按鍵設定", L"結束遊戲", L"視窗大小", L"畫面比例", L"內部解析度", L"貼圖", L"畫面更新", L"畫面濾鏡", L"水面修正", L"攻擊畫面填滿",
                                             L"倍速", L"倍速數值", L"敵方回合加速", L"減少停頓", L"音量", L"語言", L"中文字型", L"字型加粗", L"語言"};
    return id >= UNIT ? unit_name(id - UNIT) : id >= TUNE ? tune_name(id - TUNE) : id == M_UI ? T(L"選單語言") : T(n[id]);
}
static std::wstring brief(int v) { std::wstring s = times(v); s.pop_back(); while (s.back() == L'0') s.pop_back(); if (s.back() == L'.') s.pop_back(); return s + L"×"; }     // 1.5× for 1.50×
static std::wstring choice(int id, int i) {
    if (id >= TUNE) return tune_choice(id - TUNE, i);
    switch (id) {
    case M_WIDE: return i ? L"16:9" : L"4:3";
    case M_TEXTURE: return i == 2 ? T(L"智慧放大") : i ? T(L"平滑") : T(L"逐點");
    case M_SIXTY: return i ? T(L"每秒 60 張") : T(L"每秒 30 張");
    case M_FILTER: return i ? T(L"柔化") : T(L"清晰點陣");
    case M_ENEMY: return i ? brief(kEnemySpeeds[i]) : T(L"關");
    case M_LANG: return i ? T(L"中文") : T(L"日文");
    case M_UI: return i ? L"日本語" : L"中文";              // each in its own words, for whoever cannot read the other
    }
    return L"";
}
static Choice state(int id) {
    if (id >= UNIT) return unit_state(id - UNIT);
    if (id >= TUNE) return tune_state(id - TUNE);
    Choice c;
    auto at = [&](int v, int n, bool zero = true) { c.at = v; c.n = n; c.original = zero && !v; };      // zero: the first is the original's
    switch (id) {
    case M_QLOAD: c.text = quick_time(false); if (c.text.empty()) c.off = T(L"還沒有即時存檔"); break;
    case M_FULL: at(g_conf.fullscreen, 2, false); break;
    case M_WINDOW: c.text = std::to_wstring(window_w(g_conf.window)) + L" × " + std::to_wstring(240 * g_conf.window); break;
    case M_WIDE: at(g_conf.wide, 2); break;
    case M_DETAIL: c.text = g_conf.detail ? std::to_wstring(g_conf.detail) + L"×" : T(L"自動"); c.original = g_conf.detail == 1; break;
    case M_TEXTURE: at(g_conf.texture, 3); break;
    case M_SIXTY: at(g_conf.sixty, 2); break;
    case M_FILTER: at(g_conf.filter, 2, false); break;
    case M_WATER: at(g_conf.water, 2); break;
    case M_FILL: at(g_conf.fill, 2); break;
    case M_SPEED_ON: at(g_conf.speed_on, 2); break;
    case M_SPEED: c.text = brief(g_conf.speed); break;
    case M_ENEMY: at(-1, (int)std::size(kEnemySpeeds)); for (int i = 0; i < c.n; ++i) if (g_conf.enemy_speed >= kEnemySpeeds[i]) c.at = i; c.original = !c.at; break;
    case M_SMOOTH: at(g_conf.smooth, 2); break;
    case M_VOLUME: c.text = std::to_wstring(g_conf.volume) + L"%"; break;
    case M_LANG: at(g_conf.lang, 2); if (!lang_there()) c.off = T(L"找不到翻譯檔"); break;
    case M_FONT: c.text = font_name(g_conf.font); break;
    case M_BOLD: at(g_conf.bold, 2, false); break;
    case M_UI: at(g_ui, 2, false); break;
    }
    return c;
}
static std::wstring about(int id) {                 // in plain words what it does and what it costs
    if (id >= UNIT) return id == UNIT + U_BACK ? T(L"回到「數值與難度」") : id == UNIT + U_FIRST + S_LEVEL ? T(L"只改等級的數字，能力不變。存檔後才會寫進存檔") : T(L"改的是目前進度，存檔後才會寫進存檔");
    if (id >= TUNE) return tune_about(id - TUNE);
    switch (id) {
    case M_BACK: return T(L"從剛才停下的地方繼續");
    case M_QSAVE: return T(L"存下現在這一刻，戰鬥、對話、動畫中都可以；前一份會另外保留");
    case M_QLOAD: return T(L"立刻回到即時存檔的那一刻，現在的進度會消失");
    case M_FULL: return T(L"畫面佔滿整個螢幕，或放在視窗裡");
    case M_KEYS: return T(L"設定鍵盤與每一種手把的按鍵，以及搖桿推多少才動");
    case M_QUIT: return T(L"關閉程式。還沒存檔的進度會消失");
    case M_WINDOW: return T(L"視窗裡畫面的大小；全螢幕時沒有作用");
    case M_WIDE: return T(L"16:9 在左右兩側補上遊戲真正的場景；4:3 和原版一樣");
    case M_DETAIL: return T(L"畫面畫得多細。自動會配合視窗大小；倍數越高越清楚，顯示卡負擔也越重");
    case M_TEXTURE: return T(L"立體模型與地面的貼圖。逐點和原版一樣，平滑是柔和的漸層，智慧放大會重畫成乾淨的線條");
    case M_SIXTY: return T(L"60 張：遊戲本身不變，兩張之間補畫一張，動作更順，電腦的負擔也較重");
    case M_FILTER: return T(L"畫面放大到視窗時，柔化看起來平順，清晰點陣保留一格一格的點");
    case M_WATER: return T(L"讓船底沉入水中，水面不再畫錯位置");
    case M_FILL: return T(L"去除攻擊畫面上下的黑邊，讓場景佔滿整個高度");
    case M_SPEED_ON: return T(L"加快移動、對話與戰場，音樂維持原速。遊戲中也可以用按鍵切換");
    case M_SPEED: return T(L"開啟倍速時有多快，最高 3 倍");
    case M_ENEMY: return T(L"只在輪到敵人時加速，包含攻擊畫面與我方的反擊");
    case M_SMOOTH: return T(L"縮短轉場與換人時的等待，電腦的負擔會增加一些");
    case M_VOLUME: return T(L"遊戲的音樂與音效；0% 是靜音");
    case M_LANG: return T(L"遊戲裡的文字，從下一句話開始切換。人名與存檔兩種語言通用");
    case M_FONT: return T(L"遊戲中文文字的字型。電腦裡的其他字型，可以從視窗上方的「語言」選單挑選");
    case M_BOLD: return T(L"讓遊戲中文文字的筆畫粗一點");
    case M_UI: return T(L"選單、視窗與訊息的語言，和遊戲文字分開設定");
    }
    return L"";
}
static bool can(int id, int d) {                    // the arrow to that side does something
    const Choice c = state(id);
    if (c.off) return false;
    if (c.n && c.at >= 0) return c.at + d >= 0 && c.at + d < c.n;
    switch (id) {
    case M_WINDOW: return d < 0 ? g_conf.window > 1 : g_conf.window < 8;
    case M_DETAIL: return d < 0 ? g_conf.detail > 0 : g_conf.detail < 8;
    case M_SPEED: return d < 0 ? g_conf.speed > 100 : g_conf.speed < 300;
    case M_VOLUME: return d < 0 ? g_conf.volume > 0 : g_conf.volume < 100;
    }
    return true;
}
static void step(int id, int d, int fast) {
    if (id >= UNIT) { unit_change(id - UNIT, d, fast); return; }
    if (id >= TUNE) { tune_change(id - TUNE, d, fast); return; }
    switch (id) {
    case M_WINDOW: g_conf.window = std::clamp(g_conf.window + d, 1, 8); window_size(); break;
    case M_DETAIL: g_conf.detail = std::clamp(g_conf.detail + d, 0, 8); break;
    case M_SPEED: {                                 // one in between, out of settings.ini, moves to the next in the direction pressed
        const int n = (int)std::size(kSpeeds);
        int i = d > 0 ? 0 : n - 1;
        while (d > 0 ? i < n - 1 && kSpeeds[i] <= g_conf.speed : i > 0 && kSpeeds[i] >= g_conf.speed) i += d;
        g_conf.speed = kSpeeds[i];
        break;
    }
    case M_VOLUME: g_conf.volume = std::clamp(g_conf.volume + d * 5, 0, 100); break;
    case M_FONT: font_step(d); break;
    }
}
static void put(int id, int to) {                   // the to-th choice
    if (id >= TUNE) { for (int i = 0; i < 8 && state(id).at != to; ++i) tune_change(id - TUNE, to > state(id).at ? 1 : -1, 0); return; }
    if (state(id).at == to) return;
    switch (id) {
    case M_FULL: set_fullscreen(to); break;
    case M_WIDE: wide_toggle(); break;
    case M_TEXTURE: g_conf.texture = to; break;
    case M_SIXTY: g_conf.sixty = to; break;
    case M_FILTER: g_conf.filter = to; break;
    case M_WATER: g_conf.water = to; break;
    case M_FILL: g_conf.fill = to; break;
    case M_SPEED_ON: speed_toggle(); break;
    case M_ENEMY: g_conf.enemy_speed = kEnemySpeeds[to]; break;
    case M_SMOOTH: g_conf.smooth = to; break;
    case M_LANG: lang_set(to); break;
    case M_BOLD: g_conf.bold = to; break;
    case M_UI: ui_set(to); break;
    }
    note_end();                                     // the control shows it; the message is for the menu bar and the keys
}

// ---- where one is ----------------------------------------------------------------------------------------------------
namespace {
struct Place { int id; float x, y, w, h; bool first; };      // as drawn last; first: of its card, whose title is above it
enum Part { P_ROW, P_PICK, P_LESS, P_MORE, P_SLIDE, P_TAB, P_BACK };
struct Hit { D2D1_RECT_F r; int id, part, i; };
}
static int g_page, g_before, g_sel;                 // g_before: the tab the key page was entered from
static int g_kept[TAB_UNIT + 1];                    // the row each tab was left on, while the menu is open
static std::vector<Place> g_items;
static std::vector<Hit> g_hits;
static D2D1_RECT_F g_view;                          // the part of the page that scrolls
static float g_scroll, g_scroll_max, g_unit = 1;    // in units of the page; pixels to one of them
static bool g_follow, g_dirty;                      // the selected row is to be brought into view
static const PadConf* g_by;
static float g_mx, g_my;                            // where the mouse was when it last meant something
static struct { int id = -1, part = 0, times = 0; ULONGLONG next = 0; } g_held;     // the mouse button is down on it
static ULONGLONG g_since;                           // a page comes in
static int g_from;                                  // ... from that side; 0: the whole menu
static const int kFade = 120;

static int first_of(int tab) { const auto& c = cards(tab); return c.empty() ? -1 : c[0].rows[0]; }
static void go(int tab, int sel = -1) {
    if (tab != g_page) { g_since = GetTickCount64(); g_from = tab == TAB_UNIT || (g_page != TAB_UNIT && tab > g_page) ? 1 : -1; }
    g_kept[g_page] = g_sel;
    if (tab == TAB_KEYS) g_before = g_page == TAB_KEYS ? g_before : g_page == TAB_UNIT ? (int)TAB_TUNE : g_page;
    g_page = tab; g_sel = sel >= 0 ? sel : tab == TAB_UNIT || g_kept[tab] < 0 ? first_of(tab) : g_kept[tab];
    g_scroll = 0; g_follow = g_dirty = true; g_held.id = -1; g_items.clear(); g_hits.clear();
}
void menu_begin(int x, int y) {
    std::fill(std::begin(g_kept), std::end(g_kept), -1);
    g_page = g_before = TAB_GAME; g_sel = M_BACK;
    g_scroll = 0; g_follow = g_dirty = true; g_held.id = -1; g_items.clear(); g_hits.clear();
    g_since = GetTickCount64(); g_from = 0; g_by = nullptr;
    g_mx = (float)x; g_my = (float)y;
}
void menu_show(int tab, PadConf* guide) { go(tab); if (tab == TAB_KEYS) keys_open(guide); }
bool menu_on_keys() { return g_page == TAB_KEYS; }
bool menu_redraw() {
    if (g_held.id >= 0 && g_held.part != P_SLIDE && GetTickCount64() >= g_held.next) {       // an arrow held with the mouse goes on as a key does
        ++g_held.times; g_held.next = GetTickCount64() + 60;
        const int d = g_held.part == P_LESS ? -1 : 1;
        if (can(g_held.id, d)) step(g_held.id, d, g_held.times > 40 ? 2 : g_held.times > 12 ? 1 : 0);
        g_dirty = true;
    }
    const bool was = g_dirty;
    g_dirty = false;
    return was || g_page == TAB_KEYS || GetTickCount64() - g_since < kFade + 60;
}

static void press(int id) {                         // OK, or a click on the whole of it
    const Choice c = state(id);
    if (id == M_QLOAD ? c.off != nullptr : c.off && id != TUNE + T_MONEY && id != TUNE + T_ENEMIES) { osd(id == M_QLOAD ? T(L"還沒有即時存檔") : id == TUNE + T_UNITS || id >= UNIT ? T(L"進入遊戲後才能調整") : id == TUNE + T_FIELD ? field_exp_said(0) : c.off); return; }
    switch (id) {
    case M_BACK: menu_set(false); return;
    case M_QSAVE: case M_QLOAD: sf3_quick(id == M_QSAVE ? QUICK_SAVE : QUICK_LOAD); menu_set(false); return;
    case M_KEYS: menu_show(TAB_KEYS); return;
    case M_QUIT: window_quit(); return;
    case TUNE + T_UNITS: if (!g_by) party_open(false); else { unit_open(); go(TAB_UNIT); } return;       // the party's window has no use for a controller
    case UNIT + U_BACK: go(TAB_TUNE); return;
    }
    if (kind(id) == DO) step(id, 1, 0);
    else if (c.n && c.at >= 0) put(id, (c.at + 1) % c.n);
    else step(id, 1, 0);
}
static void move(int d) {                           // through the cards, one column after the other
    std::vector<int> all;
    for (auto& c : cards(g_page)) all.insert(all.end(), c.rows.begin(), c.rows.end());
    const int n = (int)all.size(), i = (int)(std::find(all.begin(), all.end(), g_sel) - all.begin());
    g_sel = all[(i % n + d + n) % n];
}
static void across(int d) {                         // to the other column, the row beside this one
    const Place* at = nullptr;
    const Place* to = nullptr;
    for (auto& i : g_items) if (i.id == g_sel) at = &i;
    if (!at) return;
    for (auto& i : g_items) if ((d > 0 ? i.x > at->x + 1 : i.x < at->x - 1) && i.w < at->w + 1 && (!to || std::fabs(i.y - at->y) < std::fabs(to->y - at->y))) to = &i;
    if (to) g_sel = to->id;
}
void menu_nav(int n, const PadConf* by, int repeats) {
    g_by = by; g_dirty = true;
    if (g_page == TAB_KEYS) { if (keys_nav(n, by)) go(g_before); return; }
    g_follow = true;
    const int d = n == N_LEFT ? -1 : 1, fast = repeats > 40 ? 2 : repeats > 12 ? 1 : 0;
    switch (n) {
    case N_UP: move(-1); break;
    case N_DOWN: move(1); break;
    case N_LEFT: case N_RIGHT: {
        const Kind k = kind(g_sel);
        if (g_page == TAB_GAME || k == DO) { across(d); break; }
        const Choice c = state(g_sel);
        if (c.off) { press(g_sel); break; }
        if (k == SWITCH) put(g_sel, !c.at);
        else if (c.n && c.at >= 0) { if (can(g_sel, d)) put(g_sel, c.at + d); }
        else step(g_sel, d, fast);
        break;
    }
    case N_OK: press(g_sel); break;
    case N_BACK: if (g_page == TAB_UNIT) go(TAB_TUNE); else menu_set(false); break;
    case N_PREV: case N_NEXT: {                     // not round the end: the key page is only entered on purpose
        const int to = (g_page == TAB_UNIT ? (int)TAB_TUNE : g_page) + (n == N_NEXT ? 1 : -1);
        if (to >= 0) menu_show(to);
        break;
    }
    }
}
bool menu_key(int vk, bool again) {
    static int repeats;
    if (g_page == TAB_KEYS) {
        if (keys_busy() && again) return true;
        if (keys_key(vk)) { g_dirty = true; return true; }
    }
    repeats = again ? repeats + 1 : 0;
    switch (vk) {
    case VK_UP: menu_nav(N_UP, nullptr, repeats); break;
    case VK_DOWN: menu_nav(N_DOWN, nullptr, repeats); break;
    case VK_LEFT: menu_nav(N_LEFT, nullptr, repeats); break;
    case VK_RIGHT: menu_nav(N_RIGHT, nullptr, repeats); break;
    case VK_RETURN: if (!again) menu_nav(N_OK, nullptr); break;
    case VK_ESCAPE: if (!again) menu_nav(N_BACK, nullptr); return true;      // not also the action that opens the menu
    case VK_DELETE: menu_nav(N_CLEAR, nullptr); break;
    case 'Q': case 'E': if (!again) menu_nav(vk == 'Q' ? N_PREV : N_NEXT, nullptr); break;
    }
    return false;
}

static void slide_to(float x) {
    for (const Hit& h : g_hits) if (h.part == P_SLIDE && h.id == g_held.id) g_conf.volume = std::clamp((int)std::lround((x - h.r.left) / (h.r.right - h.r.left) * 20) * 5, 0, 100);
}
void menu_mouse(UINT m, float x, float y, int wheel) {
    if (g_page == TAB_KEYS) {
        bool leave = false;
        if (m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN) { keys_mouse(x, y, m == WM_RBUTTONDOWN, leave); g_dirty = true; }
        if (leave) go(g_before);
        return;
    }
    if (m == WM_LBUTTONUP) { g_held.id = -1; return; }
    if (m == WM_MOUSEWHEEL) { const float to = std::clamp(g_scroll - wheel / 120.f * 42, 0.f, g_scroll_max); if (to != g_scroll) { g_scroll = to; g_dirty = true; } return; }
    if (m == WM_MOUSEMOVE) {
        if (g_held.id >= 0 && g_held.part == P_SLIDE) { slide_to(x); g_dirty = true; return; }
        if (std::fabs(x - g_mx) + std::fabs(y - g_my) < 3) return;         // it rests: Windows sends this also when only the window has changed
        g_mx = x; g_my = y;
        for (const Hit& h : g_hits) if (h.part == P_ROW && x >= h.r.left && x < h.r.right && y >= h.r.top && y < h.r.bottom && h.id != g_sel) { g_sel = h.id; g_dirty = true; }
        return;
    }
    if (m != WM_LBUTTONDOWN) return;
    g_dirty = true;
    g_mx = x; g_my = y;
    for (int n = (int)g_hits.size() - 1; n >= 0; --n) {
        const Hit h = g_hits[n];
        if (x < h.r.left || x >= h.r.right || y < h.r.top || y >= h.r.bottom) continue;
        g_by = nullptr;
        if (h.part == P_TAB) { if (h.i != g_page) menu_show(h.i); return; }
        if (h.part == P_BACK) { menu_nav(N_BACK, nullptr); return; }
        g_sel = h.id;
        const Kind k = kind(h.id);
        if (h.part == P_PICK) put(h.id, h.i);
        else if (h.part == P_SLIDE) { g_held.id = h.id; g_held.part = P_SLIDE; slide_to(x); }
        else if (h.part == P_LESS || h.part == P_MORE) {
            const int d = h.part == P_LESS ? -1 : 1;
            if (can(h.id, d)) step(h.id, d, 0);
            g_held.id = h.id; g_held.part = h.part; g_held.times = 0; g_held.next = GetTickCount64() + 400;
        } else if (k == DO || k == SWITCH) press(h.id);        // of the others only the control itself changes something
        return;
    }
}

// ---- the short message --------------------------------------------------------------------------------------------------
static std::wstring g_osd;
static ULONGLONG g_osd_until;
void osd(const std::wstring& s) { g_osd = s; g_osd_until = GetTickCount64() + 1500; g_dirty = true; }
bool note_on() { return GetTickCount64() < g_osd_until; }
void note_longer(int ms) { g_osd_until += ms; }
void note_end() { g_osd_until = 0; }
void note_draw(ID2D1DeviceContext* d, IDWriteFactory* w, float width, float height) {
    const ULONGLONG now = GetTickCount64();
    if (now >= g_osd_until) return;
    Pen p(d, w, std::max(height / 360, 1.1f), 0, 0);
    p.fade = std::min(1.f, (g_osd_until - now) / 200.f);
    const float size = 9.5f, room = width / p.k - 40;
    float n = p.wide(g_osd, size), high = 20;
    if (n > room) {                                 // a long one in a small window
        float r;
        DWRITE_TEXT_METRICS m{};
        if (auto l = p.layout(g_osd, size, false, r, room)) l->GetMetrics(&m);
        n = room; high = m.height / p.k + 8;
    }
    p.box(8, 8, n + 24, high, 6, kPanel, .92f);
    p.frame(8, 8, n + 24, high, 6, 0x3A5A7E, .8f);
    p.box(13, 13, 2, high - 10, 1, kGold);
    if (high > 20) p.lines(g_osd, 21, 8 + high / 2, room, size, kInk); else p.text(g_osd, 21, 18, n + 1, size, kInk);
}

// ---- drawing ---------------------------------------------------------------------------------------------------------------
static void icon(Pen& p, int id, float x, float y, float s, uint32_t c) {      // about 2 s wide, round x, y
    const float t = s * .2f;
    auto tri = [&](float cx, float cy, float dx, float dy, float a) { auto g = p.path({{cx + dx * a, cy + dy * a}, {cx - dx * a * .5f - dy * a, cy - dy * a * .5f + dx * a}, {cx - dx * a * .5f + dy * a, cy - dy * a * .5f - dx * a}}, false); p.shape(g.Get(), c, c, t * .6f); };
    switch (id) {
    case M_BACK: tri(x, y, 1, 0, s * .8f); break;
    case M_QSAVE: case M_QLOAD: {                   // into the tray, out of it
        const float d = id == M_QSAVE ? 1.f : -1.f, m = y - s * .25f;
        p.stroke(x - s, y + s * .35f, x - s, y + s, c, t); p.stroke(x - s, y + s, x + s, y + s, c, t); p.stroke(x + s, y + s, x + s, y + s * .35f, c, t);
        p.stroke(x, m - d * s * .75f, x, m + d * s * .6f, c, t);
        p.stroke(x, m + d * s * .7f, x - s * .5f, m + d * s * .2f, c, t); p.stroke(x, m + d * s * .7f, x + s * .5f, m + d * s * .2f, c, t);
        break;
    }
    case M_FULL:
        for (int i = 0; i < 4; ++i) { const float a = i & 1 ? 1.f : -1.f, b = i & 2 ? .8f : -.8f, X = x + a * s, Y = y + b * s; p.stroke(X, Y, X - a * s * .55f, Y, c, t); p.stroke(X, Y, X, Y - b * s * .6f, c, t); }
        break;
    case M_KEYS:
        p.frame(x - s * 1.15f, y - s * .7f, s * 2.3f, s * 1.4f, s * .55f, c, t);
        p.stroke(x - s * .85f, y, x - s * .25f, y, c, t); p.stroke(x - s * .55f, y - s * .3f, x - s * .55f, y + s * .3f, c, t);
        p.disc(x + s * .35f, y + s * .18f, s * .16f, c); p.disc(x + s * .75f, y - s * .18f, s * .16f, c);
        break;
    case M_QUIT:
        for (int i = 0; i < 20; ++i) { auto at = [&](int n) { const float a = (.18f + n * (2 - .36f) / 20) * 3.14159f; return D2D1_POINT_2F{x + std::sin(a) * s * .85f, y + s * .1f - std::cos(a) * s * .85f}; }; const auto a = at(i), b = at(i + 1); p.stroke(a.x, a.y, b.x, b.y, c, t); }
        p.stroke(x, y - s, x, y - s * .05f, c, t);
        break;
    }
}
static void arrow(Pen& p, float x, float y, float d, float s, uint32_t c) { auto g = p.path({{x + d * s, y}, {x - d * s * .7f, y - s}, {x - d * s * .7f, y + s}}, false); p.shape(g.Get(), c, 0, 0); }
static void chevron(Pen& p, float x, float y, float s, uint32_t c) { p.stroke(x - s * .5f, y - s, x + s * .5f, y, c, 1.1f); p.stroke(x + s * .5f, y, x - s * .5f, y + s, c, 1.1f); }
static void toggle(Pen& p, float x, float cy, bool on, bool gold, float a) {   // 24 x 12
    p.box(x, cy - 6, 24, 12, 6, on ? gold ? 0xC79B3B : 0x3F82D6 : 0x0E1D2F, a);
    p.frame(x, cy - 6, 24, 12, 6, on ? gold ? kGold : 0x7DB0EC : 0x4A6685, .7f, a);
    p.disc(on ? x + 18 : x + 6, cy, 4, on ? 0xFFFFFF : 0x8CA3BA, a);
}

void menu_draw(ID2D1DeviceContext* d, IDWriteFactory* write, float width, float height, const std::wstring& status) {
    static const char* const test = std::getenv("SF3_TEST_MENU");      // tests/menu.py reads there what stands where
    static std::string log;
    const float in = std::min(1.f, (GetTickCount64() - g_since) / (float)kFade), ease = 1 - (1 - in) * (1 - in);
    if (test) { log.clear(); g_pen_log = &log; }
    const float whole = g_from ? 1 : ease;          // the menu itself comes in only once
    {
        Pen b(d, write, 1, 0, 0);
        b.fade = whole;
        b.box(0, 0, width, height, 0, 0, .55f);
    }
    auto done = [&] {
        g_pen_log = nullptr;
        if (!test || in < 1) return;
        char s[300];
        for (const Hit& h : g_hits) { std::snprintf(s, sizeof s, "hit\t%.1f\t%.1f\t%.1f\t%.1f\t%d\t%d\t%d\n", h.r.left, h.r.top, h.r.right, h.r.bottom, h.id, h.part, h.i); log += s; }
        std::snprintf(s, sizeof s, "view\t%.1f\t%.1f\t%.1f\t%.1f\t%.2f\nmenu\t%d\t%d\t%.0f\t%.0f\n", g_view.left, g_view.top, g_view.right, g_view.bottom, g_scroll_max * g_unit, g_page, g_sel, width, height); log += s;
        static std::string last;
        if (log == last) return;
        const std::string to = test, part = to + ".part";
        if (FILE* f = std::fopen(part.c_str(), "wb")) { std::fwrite(log.data(), 1, log.size(), f); std::fclose(f); if (MoveFileExA(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) last = log; }
    };
    if (g_page == TAB_KEYS) { keys_draw(d, write, width, height, note_on() ? g_osd : L""); done(); return; }

    // As the key page; but in a small window less of it rather than letters nobody can read
    const float k = std::max(std::min(height / 360, width / 480), 1.05f), W = std::min(width / k, 640.f), H = std::min(height / k, 360.f);
    const bool tight = H < 300;
    const float edge = tight ? 2.f : 4.f, L = tight ? 10.f : 14.f, R = W - L, tiny = 10 / k;       // tiny: no text smaller than ten dots
    g_unit = k;
    Pen p(d, write, k, (width - W * k) / 2, (height - H * k) / 2 + (1 - whole) * 6 * k);
    p.fade = whole;
    g_hits.clear(); g_items.clear();
    auto hit = [&](float x, float y, float w, float h, int id, int part, int i = 0) { g_hits.push_back({p.r(x, y, w, h), id, part, i}); };
    p.box(edge, edge, W - 2 * edge, H - 2 * edge, 9, kPanel, .97f);
    p.frame(edge, edge, W - 2 * edge, H - 2 * edge, 9, 0x3A5A7E, 1);

    // the title and the tabs: with less room first narrower, then without the title
    const PadConf* hc = g_by && [&] { for (auto& q : input_pads()) if (q.conf == g_by) return true; return false; }() ? g_by : nullptr;
    static const wchar_t* const kTab[TABS] = {L"遊戲", L"畫面", L"速度與聲音", L"語言與字型", L"數值與難度", L"按鍵"};
    const int page = g_page == TAB_UNIT ? (int)TAB_TUNE : g_page;
    const float hy = tight ? 15.f : 21.f, th = tight ? 16.f : 20.f;
    const std::wstring title = T(L"設定");
    const float tw = p.wide(title, 15.5f, true) + 14;
    struct Fit { bool title; float size, pad; } fit{};
    float all = 0;
    for (Fit f : {Fit{true, 10.5f, 11}, Fit{true, 10, 7}, Fit{true, 9.5f, 5}, Fit{false, 9.5f, 6}, Fit{false, 9.5f, 3.5f}, Fit{false, 9, 2.5f}}) {
        fit = f; all = f.title ? tw : 0;
        fit.size = std::max(f.size, tiny);
        for (auto t : kTab) all += p.wide(T(t), fit.size, true) + 2 * f.pad + 4;
        if (all + 44 <= R - L) break;
    }
    const float squeeze = std::min(1.f, (R - L - 44) / all);
    float x = L;
    if (fit.title) { p.text(title, L, hy, tw, 15.5f, kGold, 0, true); x += tw; }
    auto side = [&](int nav, const wchar_t* key, bool live) {
        const int code = hc ? nav_code(*hc, nav) : -1;
        p.box(x, hy - 7, 18, 14, 3, 0x24405F, live ? 1 : .4f); p.frame(x, hy - 7, 18, 14, 3, 0x3D5D80, .6f, live ? 1 : .4f);
        if (code >= 0) glyph(p, hc, code, std::max(8.f, tiny), x + 9, hy, 15, live ? kDim : 0x4F6781, true); else p.text(key, x, hy, 18, std::max(8.f, tiny), live ? kDim : 0x4F6781, 1);
    };
    side(N_PREV, L"Q", page > 0); x += 22;
    for (int i = 0; i < TABS; ++i) {
        const bool on = i == page;
        const float w = (p.wide(T(kTab[i]), fit.size, true) + 2 * fit.pad) * squeeze;
        p.box(x, hy - th / 2, w, th, 5, on ? kSel : kBox);
        p.frame(x, hy - th / 2, w, th, 5, on ? kGold : kLine, on ? 1.1f : .7f);
        p.text(T(kTab[i]), x + 1, hy, w - 2, fit.size, on ? 0xFFFFFF : kDim, 1, on);
        hit(x, hy - th / 2, w, th, -1, P_TAB, i);
        x += w + 4;
    }
    side(N_NEXT, L"E", true);

    // below the page: what the row does, and the keys
    const float strip = tight ? 26.f : 30.f, sy = H - (tight ? 7 : 28) - strip, top = tight ? 27.f : 39.f, bottom = sy - (tight ? 4 : 7);
    const std::wstring note = note_on() ? g_osd : L"";
    p.box(L, sy, R - L, strip, 6, kBox, .75f);
    p.box(L + 6, sy + 6, 2, strip - 12, 1, kGold, .8f);
    if (tight && !note.empty()) p.lines(note, L + 14, sy + strip / 2, R - L - 22, std::max(9.f, tiny), kGold);
    else { const float ds = std::max(tight ? 9.f : 10.f, tiny); p.lines(about(g_sel), L + 14, sy + strip / 2, R - L - 22, ds, kInk); }
    if (!tight) {
        const float y = H - 16;
        const Kind kd = kind(g_sel);
        x = L + 2;
        if (!note.empty()) p.text(note, x, y, R - x, 10, kGold, 0, true);
        else {
            if (kd != DO && g_page != TAB_GAME) x = hint(p, x, y, nullptr, 0, L"◀  ▶", T(L"調整"));
            if (kd == DO || kd == SWITCH) x = hint(p, x, y, hc, hc ? nav_code(*hc, N_OK) : 0, hc ? nullptr : L"Enter", kd == DO ? T(L"確定") : T(L"切換"));
            const float from = x;
            x = hint(p, x, y, hc, hc ? nav_code(*hc, N_BACK) : 0, hc ? nullptr : L"Esc", g_page == TAB_UNIT ? T(L"返回") : T(L"回到遊戲"));
            hit(from - 2, y - 8, x - from - 6, 16, -1, P_BACK);
            const std::wstring lr = hc ? pad_name(hc->type, nav_code(*hc, N_PREV)) + L"  " + pad_name(hc->type, nav_code(*hc, N_NEXT)) : L"Q  E";
            hint(p, x, y, nullptr, 0, lr.c_str(), T(L"切換分頁"));
        }
    }

    // the page itself, which comes in from the side it lies on
    const float shift = g_from ? (1 - ease) * 10 * g_from : 0, A = bottom - top;
    Pen q(d, write, k, p.ox + shift * k, p.oy);
    q.fade = whole * (g_from ? ease : 1);
    if (g_page == TAB_GAME) {
        const float f = std::clamp(A / 254, .5f, 1.f), gap = std::max(4.f, 9 * f), cw = std::min(R - L, 456.f), X = (W - cw) / 2, h1 = 50 * f, h2 = 46 * f, h3 = std::max(19.f, 28 * f), foot = std::max(tiny, 8.5f) + 4;
        const float used = h1 + 2 * h2 + h3 + 5 * gap + foot, half = (cw - gap) / 2;
        float Y = top + std::max(0.f, (A - used) / 2);
        auto button = [&](int id, float bx, float by, float w, float h) {
            const bool sel = id == g_sel, quit = id == M_QUIT, first = id == M_BACK;
            const Choice c = state(id);
            const uint32_t ink = c.off ? 0x5F7892 : sel ? 0xFFFFFF : quit ? 0xE0A19C : kInk;
            q.box(bx, by, w, h, 7, quit ? sel ? 0x7A302E : 0x3A2430 : sel ? kSel : first ? 0x234A73 : 0x1C3754);
            q.frame(bx, by, w, h, 7, sel ? kGold : quit ? 0x6E3B40 : first ? 0x4A78A8 : 0x34557A, sel ? 1.5f : .8f);
            const float cy = by + h / 2, s = std::min(8.f, h * .24f), size = std::max(first ? 14 * std::max(f, .8f) : quit ? 10.5f : 12 * std::max(f, .85f), tiny);
            const std::wstring n = name(id);
            if (quit) { const float all = 2 * s + 9 + q.wide(n, size); icon(q, id, bx + (w - all) / 2 + s, cy, s * .85f, ink); q.text(n, bx + (w - all) / 2 + 2 * s + 9, cy, w, size, ink); }
            else {
                const float ix = bx + (tight ? 17 : 26), tx = ix + (tight ? 15 : 22), end = bx + w - 12;
                icon(q, id, ix, cy, first ? s * 1.15f : s, c.off ? ink : sel ? kGold : first ? kGold : 0x9CC3EC);
                if (id == M_QLOAD) {                // when it was made, below its name
                    const std::wstring when = c.off ? T(L"沒有") : c.text;
                    const float s2 = std::max(8.5f, tiny);
                    if (h > 30) { q.text(n, tx, cy - 7.5f, end - tx, size, ink, 0, sel); q.text(when, tx, cy + 9, end - tx, s2, c.off ? ink : sel ? 0xDCE8F4 : kDim); }
                    else { const float a = q.text(n, tx, cy, end - tx, size, ink, 0, sel); if (!c.off) q.text(when.substr(0, when.rfind(L':')), tx + a + 5, cy, end - tx - a - 5, s2, kDim, 2); }
                } else q.text(n, tx, cy, end - tx - (id == M_FULL ? 28 : 0), size, ink, 0, sel || first);
                if (id == M_FULL) toggle(q, end - 24, cy, c.at == 1, false, 1);
                if (id == M_KEYS) chevron(q, end - 4, cy, 3.6f, sel ? kGold : kDim);
            }
            g_items.push_back({id, bx, by, w, h, false});
            hit(bx, by, w, h, id, P_ROW);
        };
        button(M_BACK, X, Y, cw, h1); Y += h1 + gap;
        button(M_QSAVE, X, Y, half, h2); button(M_FULL, X + half + gap, Y, half, h2); Y += h2 + gap;
        button(M_QLOAD, X, Y, half, h2); button(M_KEYS, X + half + gap, Y, half, h2); Y += h2 + gap * 2;
        button(M_QUIT, X + cw / 4, Y, cw / 2, h3); Y += h3 + gap;
        q.text(status, X, Y + foot / 2, cw, std::max(tiny, 8.5f), 0x7F97AF, 1);
        g_scroll = g_scroll_max = 0;
        g_view = p.r(L, top, R - L, A);
        g_follow = false;
        done();
        return;
    }

    const auto& cs = cards(g_page);
    const float cg = tight ? 5.f : 8.f, head = tight ? 18.f : 21.f, tail = 5, gutter = 10;
    int cols = 1;
    auto high = [&](float rh) { float h[2] = {-cg, -cg}; for (auto& c : cs) h[cols > 1 ? c.col : 0] += cg + (*c.title ? head : tail) + rh * c.rows.size() + tail; return std::max(h[0], h[1]); };
    float rh = tight ? 19.f : 27.f;                 // the rows closer where there are many
    if (W > 590 && high(26) > A) cols = 2;          // few rows stand better in one column, as wide as the first tab's buttons
    while (rh > (tight ? 19.f : 21.f) && high(rh) > A) rh -= .5f;
    const float total = high(rh), cw = cols > 1 ? (R - L - gutter) / 2 : std::min(R - L, 456.f), left = cols > 1 ? L : (W - cw) / 2;
    g_scroll_max = std::max(0.f, total - A);
    // every row's place, then the view on them
    struct Box { const Card* c; float x, y, h; };
    std::vector<Box> boxes;
    float cy[2] = {top, top};
    for (auto& c : cs) {
        const int n = cols > 1 ? c.col : 0;
        const float bx = left + n * (cw + gutter), hh = *c.title ? head : tail;
        boxes.push_back({&c, bx, cy[n], hh + rh * c.rows.size() + tail});
        for (size_t i = 0; i < c.rows.size(); ++i) g_items.push_back({c.rows[i], bx, cy[n] + hh + rh * i, cw, rh, !i});
        cy[n] += boxes.back().h + cg;
    }
    if (cols > 1) for (size_t i = 0; i < boxes.size(); ++i) if (i + 1 == boxes.size() || boxes[i + 1].x > boxes[i].x) if (*boxes[i].c->title) boxes[i].h = top + total - boxes[i].y;      // both columns end alike
    if (g_follow) for (auto& i : g_items) if (i.id == g_sel) {
        const float up = i.y - top - (i.first ? head : 0), down = i.y + i.h + tail - bottom;
        g_scroll = std::max(std::min(g_scroll, up), down);
    }
    g_follow = false;
    g_scroll = std::clamp(g_scroll, 0.f, g_scroll_max);
    g_view = p.r(L, top, R - L, A);
    const D2D1_RECT_F clip = p.r(L - 4, top - 1, R - L + 8, A + 2);
    d->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    q.oy -= g_scroll * k;
    auto part = [&](float X, float Y, float w, float h, int id, int what, int i = 0) {     // only what can be seen can be clicked
        D2D1_RECT_F r = q.r(X, Y, w, h);
        r.top = std::max(r.top, clip.top); r.bottom = std::min(r.bottom, clip.bottom);
        if (r.bottom - r.top > 2) g_hits.push_back({r, id, what, i});
    };
    for (auto& b : boxes) {
        q.box(b.x, b.y, cw, b.h, 6, kBox, .75f);
        if (*b.c->title && b.y + head - g_scroll > top && b.y - g_scroll < bottom) q.text(T(b.c->title), b.x + 10, b.y + head / 2 + 1, cw - 20, std::max(10.f, tiny), kGold, 0, true);
    }
    const float ctrl = cols > 1 ? 132.f : std::min(150.f, cw * .48f), small_text = std::max(9.2f, tiny);
    for (const Place& i : g_items) {
        if (i.y + rh - g_scroll < top || i.y - g_scroll > bottom) continue;
        const bool sel = i.id == g_sel;
        const Kind kd = kind(i.id);
        const Choice c = state(i.id);
        const float X = i.x + 10, E = i.x + i.w - 10, y = i.y + rh / 2, ch = std::min(rh - 5, 17.f);
        if (sel) { q.box(i.x + 4, i.y + .8f, i.w - 8, rh - 1.6f, 5, 0x1F4467); q.frame(i.x + 4, i.y + .8f, i.w - 8, rh - 1.6f, 5, kGold, 1.2f); }
        part(i.x + 4, i.y, i.w - 8, rh, i.id, P_ROW);
        const uint32_t ink = c.off ? 0x5F7892 : sel ? 0xFFFFFF : kInk;
        float wide = i.id == UNIT + U_WHO ? std::max(ctrl, 170.f) : ctrl, need = 0;
        if (kd == PICK) { for (int n = 0; n < c.n; ++n) need += q.wide(choice(i.id, n), small_text, true); wide = std::clamp(need + 9 * c.n, ctrl, std::max(ctrl, (E - X) * .62f)); }     // longer words, more room
        const float cx = E - wide;
        float taken = kd == SWITCH ? 24.f : kd == DO ? 10.f : wide;
        if (c.off) taken = q.text(c.off, X, y, E - X, small_text, ink, 2);
        float room = E - X - taken - 8;
        const std::wstring tag = c.original && !c.off ? T(L"原版") : L"";
        const float ts = std::max(6.8f, tiny * .95f), tagw = tag.empty() ? 0 : q.wide(tag, ts) + 7;
        const float lw = q.text(name(i.id), X, y, room - (tagw ? tagw + 6 : 0), 10.5f, ink);
        if (tagw) { q.frame(X + lw + 6, y - ts * .75f, tagw, ts * 1.5f, 3, 0x46617F, .6f); q.text(tag, X + lw + 6, y, tagw, ts, 0x7F97AF, 1); }
        if (c.off) continue;
        const uint32_t strong = c.changed ? kGold : 0xFFFFFF;
        if (kd == SWITCH) toggle(q, E - 24, y, c.at == 1, c.changed, 1);
        else if (kd == DO) chevron(q, E - 5, y, 3.2f, sel ? kGold : kDim);
        else if (kd == PICK) {                      // each as wide as its words, and what is left shared out
            q.box(cx, y - ch / 2, wide, ch, 4, 0x0E1D2F); q.frame(cx, y - ch / 2, wide, ch, 4, 0x34506F, .6f);
            const float pad = std::max(2.f, (wide - need) / c.n);
            float sx = cx;
            for (int n = 0; n < c.n; ++n) {
                const std::wstring s = choice(i.id, n);
                const float w = need + pad * c.n > wide + .1f ? wide / c.n : q.wide(s, small_text, true) + pad;
                if (n == c.at) { q.box(sx + 1.2f, y - ch / 2 + 1.2f, w - 2.4f, ch - 2.4f, 3, c.changed ? 0x5A4A22 : 0x35699E); q.frame(sx + 1.2f, y - ch / 2 + 1.2f, w - 2.4f, ch - 2.4f, 3, c.changed ? 0xA98A45 : 0x6EA3D8, .6f); }
                q.text(s, sx + 1, y, w - 2, small_text, n == c.at ? strong : 0x8CA3BA, 1, n == c.at);
                part(sx, i.y + 1, w, rh - 2, i.id, P_PICK, n);
                sx += w;
            }
        } else if (kd == STEP) {
            q.box(cx, y - ch / 2, wide, ch, 4, 0x0E1D2F); q.frame(cx, y - ch / 2, wide, ch, 4, 0x34506F, .6f);
            for (int s = -1; s < 2; s += 2) {
                const float ax = s < 0 ? cx : E - 18;
                q.box(ax + 1.2f, y - ch / 2 + 1.2f, 15.6f, ch - 2.4f, 3, 0x24405F, can(i.id, s) ? 1 : .35f);
                arrow(q, ax + 9, y, (float)s, 3, !can(i.id, s) ? 0x4F6781 : sel ? kGold : 0xB9CADB);
                part(ax, i.y + 1, 18, rh - 2, i.id, s < 0 ? P_LESS : P_MORE);
            }
            q.text(c.text, cx + 19, y, wide - 38, std::max(9.8f, tiny), strong, 1);
        } else {
            const float bar = wide - 36, at = g_conf.volume / 100.f;
            q.box(cx, y - 2, bar, 4, 2, 0x0E1D2F); q.frame(cx, y - 2, bar, 4, 2, 0x34506F, .5f);
            if (at > 0) q.box(cx, y - 2, std::max(4.f, bar * at), 4, 2, 0x3F82D6);
            q.disc(cx + bar * at, y, 5, sel ? kGold : 0xDCE8F4); q.disc(cx + bar * at, y, 2, 0x24405F);
            q.text(c.text, E - 30, y, 30, std::max(9.8f, tiny), 0xFFFFFF, 2);
            part(cx, i.y + 1, bar, rh - 2, i.id, P_SLIDE);
        }
    }
    d->PopAxisAlignedClip();
    if (g_scroll_max > 0) {                         // how much more there is
        const float bx = R + (tight ? 2.5f : 3.5f), len = A * A / total;
        p.box(bx, top, 2.2f, A, 1.1f, 0x0E1D2F); p.box(bx, top + (A - len) * g_scroll / g_scroll_max, 2.2f, len, 1.1f, 0x5E7FA3);
    }
    done();
}
