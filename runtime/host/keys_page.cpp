#include "keys_page.h"
#include "ui.h"
#include <windows.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
using Microsoft::WRL::ComPtr;
void osd(const std::wstring& s);

// ---- the state ---------------------------------------------------------------------------------------------------
enum Zone { Z_GAME, Z_PROG, Z_STICK, Z_BAR };       // the pad's buttons, the program's functions, the dead zone, the buttons below
enum { BAR_GUIDE, BAR_DEFAULT, BAR_BACK, BARS };
static const int kGame = ACT_START + 1, kProg = ACT_COUNT - kGame;
static int g_zone, g_at, g_slot;                    // g_at: which one of its zone
static PadConf* g_tab;                              // null: the keyboard
static std::vector<PadConf*> g_tabs;
static std::vector<PadNow> g_pads;
static const PadConf* g_last;                       // the controller used last
static const PadConf* g_by;                         // what the hints speak of: null the keyboard
static bool g_wait;                                 // for the input to use
static ULONGLONG g_wait_end;
static Catch g_catch;
static Guide g_guide;
static bool g_wide = true;                          // the functions in two columns, as drawn last

struct Spot { D2D1_RECT_F r; int zone, at, slot; }; // for the mouse; zones from 100 on are not for the cursor
enum { S_TAB = 100, S_SKIP, S_PREV, S_CANCEL };
static std::vector<Spot> g_spots;

static bool connected(const PadConf* c) { return std::any_of(g_pads.begin(), g_pads.end(), [&](auto& p) { return p.conf == c; }); }
static bool has_stick(const PadConf* c) { return c && (c->type != PT_OTHER || std::any_of(g_pads.begin(), g_pads.end(), [&](auto& p) { return p.conf == c && p.sticks; })); }
static void tabs_make() {
    g_tabs = {nullptr};
    for (auto& p : g_pads) if (std::find(g_tabs.begin(), g_tabs.end(), p.conf) == g_tabs.end()) g_tabs.push_back(p.conf);
    if (g_pads.empty()) g_tabs.push_back(&g_conf.xbox);     // to be looked at without one
    if (g_tab && std::find(g_tabs.begin(), g_tabs.end(), g_tab) == g_tabs.end()) g_tabs.push_back(g_tab);      // pulled out while its page is open
}
static int (&binds())[ACT_COUNT][kBinds] { return g_tab ? g_tab->bind : g_conf.key; }
static int none() { return g_tab ? -1 : 0; }
static void changed() { if (g_tab) g_tab->keep = true; }
static int action() { return g_zone == Z_GAME ? g_at : g_zone == Z_PROG ? kGame + g_at : -1; }

bool keys_busy() { return g_wait || g_guide.on(); }
static void guide_start() { g_wait = false; g_guide.start(binds(), none()); }
static void guide_said(Guide::Said s) {
    if (s == Guide::DONE) { changed(); config_save(); osd(T(L"按鍵設定完成")); }
    if (s == Guide::CANCELLED) osd(T(L"已取消，按鍵維持原樣"));
}
void keys_open(PadConf* guide) {
    g_pads = input_pads();
    g_wait = false; g_guide.step = -1;
    g_zone = Z_GAME; g_at = ACT_UP; g_slot = 0;
    g_tab = guide ? guide : g_last && connected(g_last) ? const_cast<PadConf*>(g_last) : g_pads.empty() ? nullptr : g_pads[0].conf;
    g_by = nullptr;
    tabs_make();
    if (guide) guide_start();
}

static void tab_step(int d) {
    const int n = (int)g_tabs.size(), i = (int)(std::find(g_tabs.begin(), g_tabs.end(), g_tab) - g_tabs.begin());
    g_tab = g_tabs[(i + d + n) % n];
    if (g_zone == Z_STICK && !has_stick(g_tab)) { g_zone = Z_BAR; g_at = 0; }
}
static void dead_step(int d) { g_conf.deadzone = std::clamp(g_conf.deadzone + d * 5, 5, 90); }

bool keys_nav(int n, const PadConf* by) {
    g_by = by;
    if (n == N_PREV || n == N_NEXT) { tab_step(n == N_NEXT ? 1 : -1); return false; }
    if (n == N_BACK) return true;
    const int cols = g_wide ? 2 : 1, rows = kProg / cols;       // of the functions
    auto to = [](int z, int at, int slot = -1) { g_zone = z; g_at = at; if (slot >= 0) g_slot = slot; };
    auto below = [&] { if (has_stick(g_tab)) to(Z_STICK, 0); else to(Z_BAR, BAR_GUIDE); };
    switch (g_zone) {
    case Z_GAME:
        if (n == N_UP) g_at ? to(Z_GAME, g_at - 1) : to(Z_BAR, BAR_GUIDE);
        if (n == N_DOWN) g_at + 1 < kGame ? to(Z_GAME, g_at + 1) : to(Z_BAR, BAR_GUIDE);
        if (n == N_RIGHT) g_slot = 1;
        if (n == N_LEFT) { if (g_slot) g_slot = 0; else to(Z_PROG, std::clamp(g_at - (kGame - rows), 0, rows - 1) + (cols - 1) * rows, 1); }
        break;
    case Z_PROG:
        if (n == N_UP) g_at % rows ? to(Z_PROG, g_at - 1) : below();
        if (n == N_DOWN) g_at % rows + 1 < rows ? to(Z_PROG, g_at + 1) : below();
        if (n == N_LEFT) { if (g_slot) g_slot = 0; else if (g_at >= rows) to(Z_PROG, g_at - rows, 1); }
        if (n == N_RIGHT) { if (!g_slot) g_slot = 1; else if (g_at + rows < kProg) to(Z_PROG, g_at + rows, 0); else to(Z_GAME, kGame - rows + g_at % rows, 0); }
        break;
    case Z_STICK:
        if (n == N_LEFT) dead_step(-1);
        if (n == N_RIGHT || n == N_OK) dead_step(1);
        if (n == N_UP) to(Z_PROG, rows - 1);
        if (n == N_DOWN) to(Z_BAR, BAR_GUIDE);
        return false;
    case Z_BAR:
        if (n == N_LEFT && g_at) --g_at;
        if (n == N_RIGHT && g_at + 1 < BARS) ++g_at;
        if (n == N_UP) { if (has_stick(g_tab) && g_at == 0) to(Z_STICK, 0); else to(Z_GAME, kGame - 1); }
        if (n == N_DOWN) to(Z_GAME, 0);
        if (n == N_OK && g_at == BAR_GUIDE) guide_start();
        if (n == N_OK && g_at == BAR_DEFAULT) {
            if (g_tab) { g_tab->defaults(); changed(); } else g_conf.default_keys();
            osd((g_tab ? pad_title(*g_tab) : std::wstring(T(L"鍵盤"))) + T(L"：已恢復預設"));
        }
        return n == N_OK && g_at == BAR_BACK;
    }
    const int a = action();
    if (a < 0) return false;
    if (n == N_OK) { g_wait = true; g_wait_end = GetTickCount64() + 8000; g_catch.start(); }
    if (n == N_CLEAR && a != ACT_MENU) { config_bind(binds(), none(), a, g_slot, none()); changed(); }      // the way to the menu stays
    return false;
}

bool keys_key(int vk) {
    if (g_guide.on()) {
        const bool pad = g_tab != nullptr;
        if (vk == VK_ESCAPE) guide_said(g_guide.cancel());
        else if (vk == VK_NEXT || (pad && (vk == VK_RETURN || vk == VK_RIGHT))) guide_said(g_guide.skip());
        else if (vk == VK_PRIOR || (pad && (vk == VK_LEFT || vk == VK_BACK))) g_guide.back();
        else if (!pad) guide_said(g_guide.take(vk));
        return true;
    }
    if (g_wait) {
        if (vk != VK_ESCAPE && !g_tab) { config_bind(g_conf.key, 0, action(), g_slot, vk); g_wait = false; }
        if (vk == VK_ESCAPE) g_wait = false;
        return true;
    }
    if (vk == 'Q' || vk == 'E') { keys_nav(vk == 'E' ? N_NEXT : N_PREV, nullptr); return true; }
    return false;
}

void keys_mouse(float x, float y, bool clear, bool& leave) {
    leave = false;
    for (const Spot& s : g_spots) {
        if (x < s.r.left || x >= s.r.right || y < s.r.top || y >= s.r.bottom) continue;
        if (g_guide.on()) {
            if (s.zone == S_SKIP) guide_said(g_guide.skip());
            if (s.zone == S_PREV) g_guide.back();
            if (s.zone == S_CANCEL) guide_said(g_guide.cancel());
            return;
        }
        if (g_wait) { g_wait = false; return; }
        if (s.zone == S_TAB) { if (s.at < (int)g_tabs.size()) { g_tab = g_tabs[s.at]; tab_step(0); } return; }
        if (s.zone >= S_TAB) return;
        g_zone = s.zone; g_at = s.at;
        if (s.zone == Z_STICK) { dead_step(s.slot); return; }
        if (s.slot >= 0) g_slot = s.slot;
        leave = keys_nav(clear ? N_CLEAR : N_OK, nullptr);
        return;
    }
    if (g_wait) g_wait = false;
}

bool keys_pads(const std::vector<PadNow>& pads) {
    g_pads = pads;
    const ULONGLONG now = GetTickCount64();
    uint64_t bits = 0;
    const PadConf* used = nullptr;
    for (auto& p : pads) { if (p.conf == g_tab) bits |= p.bits; if (p.bits) used = p.conf; }
    if (used && used != g_last) {                   // the page follows the controller that is taken up
        g_last = used;
        if (!keys_busy() && connected(used)) g_tab = const_cast<PadConf*>(used);
    }
    tabs_make();
    if (g_guide.on()) { if (g_tab) guide_said(g_guide.feed(bits, now)); return true; }
    if (!g_wait) return false;
    if (g_tab) if (const int c = g_catch.feed(bits, now); c >= 0) { config_bind(g_tab->bind, -1, action(), g_slot, c); changed(); g_wait = false; return true; }
    if (now > g_wait_end && g_catch.code < 0) g_wait = false;
    return true;
}

// ---- drawing -------------------------------------------------------------------------------------------------------
static const uint32_t kInk = 0xE4EBF3, kDim = 0x9FB6CC, kGold = 0xF2D27A, kPanel = 0x10243A, kBox = 0x182F49, kLine = 0x2F4C6B, kSel = 0x2C5B8A;
static uint32_t mix(uint32_t a, uint32_t b, float t) {
    auto c = [&](int s) { return (uint32_t)std::lround((a >> s & 255) * (1 - t) + (b >> s & 255) * t) << s; };
    return c(16) | c(8) | c(0);
}
static uint32_t action_color(int a) { return a == ACT_A ? 0x3FA860 : a == ACT_B ? 0xE2B93B : a == ACT_C ? 0x3F82D6 : a == ACT_START ? 0xCC463E : a >= ACT_X && a <= ACT_R ? 0x8E9AA8 : 0x6F8296; }

struct Pen {                                        // everything in units of a page 360 high
    ID2D1DeviceContext* d;
    IDWriteFactory* w;
    float k, ox, oy;                                // pixels to a unit, the page's corner
    ComPtr<ID2D1SolidColorBrush> b;
    ComPtr<ID2D1Factory> f;
    ComPtr<ID2D1StrokeStyle> round;
    Pen(ID2D1DeviceContext* d_, IDWriteFactory* w_, float k_, float ox_, float oy_) : d(d_), w(w_), k(k_), ox(ox_), oy(oy_) {
        d->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &b);
        d->GetFactory(&f);
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &round);
    }
    ID2D1Brush* ink(uint32_t rgb, float a = 1) { b->SetColor(D2D1::ColorF(rgb, a)); return b.Get(); }
    D2D1_POINT_2F p(float x, float y) { return {ox + x * k, oy + y * k}; }
    D2D1_RECT_F r(float x, float y, float w_, float h) { return {ox + x * k, oy + y * k, ox + (x + w_) * k, oy + (y + h) * k}; }
    float line(float w_) { return std::max(1.f, w_ * k); }
    void box(float x, float y, float w_, float h, float rad, uint32_t rgb, float a = 1) { d->FillRoundedRectangle(D2D1::RoundedRect(r(x, y, w_, h), rad * k, rad * k), ink(rgb, a)); }
    void frame(float x, float y, float w_, float h, float rad, uint32_t rgb, float t = 1, float a = 1) { d->DrawRoundedRectangle(D2D1::RoundedRect(r(x, y, w_, h), rad * k, rad * k), ink(rgb, a), line(t)); }
    void disc(float x, float y, float rad, uint32_t rgb, float a = 1) { d->FillEllipse(D2D1::Ellipse(p(x, y), rad * k, rad * k), ink(rgb, a)); }
    void ring(float x, float y, float rad, uint32_t rgb, float t = 1, float a = 1) { d->DrawEllipse(D2D1::Ellipse(p(x, y), rad * k, rad * k), ink(rgb, a), line(t)); }
    void stroke(float x, float y, float x2, float y2, uint32_t rgb, float t) { d->DrawLine(p(x, y), p(x2, y2), ink(rgb), line(t), round.Get()); }
    ComPtr<ID2D1PathGeometry> path(std::initializer_list<D2D1_POINT_2F> v, bool curves) {      // first point, then corners, or three points for each curve
        ComPtr<ID2D1PathGeometry> g;
        ComPtr<ID2D1GeometrySink> s;
        if (FAILED(f->CreatePathGeometry(&g)) || FAILED(g->Open(&s))) return g;
        std::vector<D2D1_POINT_2F> q;
        for (auto& a : v) q.push_back(p(a.x, a.y));
        s->BeginFigure(q[0], D2D1_FIGURE_BEGIN_FILLED);
        if (curves) for (size_t i = 1; i + 2 < q.size(); i += 3) s->AddBezier({q[i], q[i + 1], q[i + 2]}); else s->AddLines(q.data() + 1, (UINT32)q.size() - 1);
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        return g;
    }
    void shape(ID2D1Geometry* g, uint32_t rgb, uint32_t edge, float t) { d->FillGeometry(g, ink(rgb)); if (t > 0) d->DrawGeometry(g, ink(edge), line(t), round.Get()); }
    ComPtr<IDWriteTextLayout> layout(const std::wstring& s, float size, bool bold, float& width) {
        ComPtr<IDWriteTextFormat> t;
        ComPtr<IDWriteTextLayout> l;
        w->CreateTextFormat(ui_font(), nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size * k, ui_locale(), &t);
        width = 0;
        if (!t) return l;
        t->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        w->CreateTextLayout(s.c_str(), (UINT32)s.size(), t.Get(), 9999, 999, &l);
        DWRITE_TEXT_METRICS m{};
        if (l) l->GetMetrics(&m);
        width = m.widthIncludingTrailingWhitespace / k;
        return l;
    }
    float wide(const std::wstring& s, float size, bool bold = false) { float x; layout(s, size, bold, x); return x; }
    // centred on the line cy; made smaller where it would not fit. Returns its width.
    float text(const std::wstring& s, float x, float cy, float room, float size, uint32_t rgb, int align = 0, bool bold = false) {
        float n;
        auto l = layout(s, size, bold, n);
        if (n > room && n > 0) { size = std::max(size * room / n * .99f, size * .5f); l = layout(s, size, bold, n); }
        if (!l) return 0;
        DWRITE_TEXT_METRICS m{};
        l->GetMetrics(&m);
        const float at = align == 1 ? x + (room - n) / 2 : align == 2 ? x + room - n : x;
        d->DrawTextLayout({ox + at * k, oy + cy * k - m.height / 2}, l.Get(), ink(rgb), D2D1_DRAW_TEXT_OPTIONS_NONE);
        return n;
    }
    void cross(float cx, float cy, float arm, float half, uint32_t rgb, uint32_t edge, uint32_t lit, int on, float t) {    // a d-pad; on: a bit per direction
        const float a = arm, h = half;
        auto g = path({{cx - h, cy - a}, {cx + h, cy - a}, {cx + h, cy - h}, {cx + a, cy - h}, {cx + a, cy + h}, {cx + h, cy + h}, {cx + h, cy + a}, {cx - h, cy + a}, {cx - h, cy + h}, {cx - a, cy + h}, {cx - a, cy - h}, {cx - h, cy - h}}, false);
        shape(g.Get(), rgb, edge, t);
        const float l = a - h;
        if (on & 1) box(cx - h, cy - a, 2 * h, l, h * .25f, lit);
        if (on & 2) box(cx - h, cy + h, 2 * h, l, h * .25f, lit);
        if (on & 4) box(cx - a, cy - h, l, 2 * h, h * .25f, lit);
        if (on & 8) box(cx + h, cy - h, l, 2 * h, h * .25f, lit);
    }
};

// What an input looks like, without its key cap: returns the width it needs; draws it when cx is given.
static float glyph(Pen& p, const PadConf* c, int code, float size, float cx, float cy, float room, uint32_t ink, bool draw) {
    const float s = size;
    auto words = [&](const std::wstring& t) { if (draw) p.text(t, cx - room / 2, cy, room, s, ink, 1); return std::min(room, p.wide(t, s)); };
    if (!c) return words(key_name(code));
    if (code < 0) return words(L"—");
    const bool other = c->type == PT_OTHER, sony = c->type >= PT_PS3 && c->type <= PT_EDGE;
    if (other ? code >= HID_HAT && code < HID_AXIS : code <= PAD_RIGHT) {
        if (draw) p.cross(cx, cy, s * .62f, s * .22f, mix(kBox, ink, .42f), 0, ink, 1 << (other ? (code - HID_HAT) % 4 : code), 0);
        return s * 1.3f;
    }
    if (other && code < HID_HAT) return words(p.wide(pad_name(PT_OTHER, code), s) <= room ? pad_name(PT_OTHER, code) : std::to_wstring(code + 1));
    if (other) return words(pad_name(PT_OTHER, code));
    if (code >= PAD_LS_UP) {                        // a stick with its letter and the way it is pushed
        const int way = (code - PAD_LS_UP) % 4;
        const float dx = way == 2 ? -1.f : way == 3 ? 1.f : 0, dy = way == 0 ? -1.f : way == 1 ? 1.f : 0;
        if (draw) {
            const float x = cx - s * .45f, ax = cx + s * .72f, h = s * .38f;
            p.ring(x, cy, s * .58f, ink, s * .1f);
            p.text(code < PAD_RS_UP ? L"L" : L"R", x - s, cy, 2 * s, s * .78f, ink, 1, true);
            auto g = p.path({{ax + dx * h, cy + dy * h}, {ax - dx * h * .6f + dy * h, cy - dy * h * .6f + dx * h}, {ax - dx * h * .6f - dy * h, cy - dy * h * .6f - dx * h}}, false);
            p.shape(g.Get(), ink, 0, 0);
        }
        return s * 2.2f;
    }
    if (code >= PAD_A && code <= PAD_Y) {           // the four in a lozenge, as printed
        const float r = s * .62f;
        if (draw && sony) {
            static const uint32_t col[4] = {0x8FB4EE, 0xF08A8A, 0xE6A0CF, 0x74D3B4};
            const uint32_t q = col[code - PAD_A];
            const float t = s * .15f, a = s * .40f;
            if (code == PAD_A) { p.stroke(cx - a, cy - a, cx + a, cy + a, q, t); p.stroke(cx - a, cy + a, cx + a, cy - a, q, t); }
            if (code == PAD_B) p.ring(cx, cy, s * .47f, q, t);
            if (code == PAD_X) p.frame(cx - a, cy - a, 2 * a, 2 * a, 0, q, t);
            if (code == PAD_Y) { auto g = p.path({{cx, cy - s * .5f}, {cx + s * .52f, cy + s * .38f}, {cx - s * .52f, cy + s * .38f}}, false); p.d->DrawGeometry(g.Get(), p.ink(q), p.line(t), p.round.Get()); }
        } else if (draw) {
            static const uint32_t xb[4] = {0x6CC26B, 0xE0716A, 0x6AA5E8, 0xE8C552};
            const uint32_t q = c->type == PT_XBOX ? xb[code - PAD_A] : ink;
            p.ring(cx, cy, r, q, s * .1f);
            p.text(pad_name(c->type, code), cx - s, cy, 2 * s, s * .85f, q, 1, true);
        }
        return s * 1.3f;
    }
    if ((code == PAD_L3 || code == PAD_R3) && !sony) {      // the stick itself pressed; Sony has a short name for it
        const std::wstring t = T(L"按下");
        const float n = p.wide(t, s * .8f), all = s * 1.35f + n, x = cx - all / 2;
        if (draw) { p.ring(x + s * .58f, cy, s * .58f, ink, s * .1f); p.text(code == PAD_L3 ? L"L" : L"R", x - s * .42f, cy, 2 * s, s * .78f, ink, 1, true); p.text(t, x + s * 1.35f, cy, n + 1, s * .8f, ink); }
        return all;
    }
    if (c->type == PT_XBOX && code == PAD_START) { if (draw) for (int i = -1; i < 2; ++i) p.stroke(cx - s * .42f, cy + i * s * .3f, cx + s * .42f, cy + i * s * .3f, ink, s * .11f); return s * 1.2f; }
    if (c->type == PT_XBOX && code == PAD_BACK) {
        if (draw) { p.frame(cx - s * .5f, cy - s * .42f, s * .64f, s * .54f, s * .08f, ink, s * .1f); p.box(cx - s * .16f, cy - s * .12f, s * .68f, s * .58f, s * .08f, kBox); p.frame(cx - s * .14f, cy - s * .1f, s * .64f, s * .54f, s * .08f, ink, s * .1f); }
        return s * 1.3f;
    }
    return words(pad_name(c->type, code));
}
static void cap(Pen& p, const PadConf* c, int code, float x, float y, float w, float h, bool sel, bool lit) {
    const bool empty = c ? code < 0 : code <= 0;
    const float cx = x + w / 2, cy = y + h / 2;
    if (empty && !sel) { p.frame(x, y, w, h, 3.5f, kLine, .6f, .7f); p.text(L"—", x, cy, w, h * .5f, 0x4F6781, 1); return; }
    p.box(x, y, w, h, 3.5f, sel ? kSel : lit ? 0x44688E : 0x24405F);
    p.frame(x, y, w, h, 3.5f, sel ? kGold : lit ? 0xDCE8F4 : 0x3D5D80, sel ? 1.3f : .7f);
    glyph(p, c, code, h * .58f, cx, cy, w - 6, sel ? 0xFFFFFF : kInk, true);
}
// Our own drawing of a pad like the Saturn's, 300 x 176. on: a bit per action pressed; mark: the one chosen; ask: it blinks
static void saturn(Pen& p, float x, float y, float k, uint32_t on, int mark, bool ask) {
    Pen q(p.d, p.w, p.k * k, p.ox + x * p.k, p.oy + y * p.k);
    const bool blink = ask && GetTickCount64() / 350 % 2 == 0;
    auto lit = [&](int a) { return (on >> a & 1) != 0; };
    auto color = [&](int a) { const uint32_t c = action_color(a); return a == mark && blink ? kGold : lit(a) ? mix(c, 0xFFFFFF, .45f) : mix(c, 0x24374C, .22f); };
    // L and R look out from behind the body
    for (int s = 0; s < 2; ++s) {
        auto X = [&](float v) { return s ? 300 - v : v; };
        const int a = s ? ACT_R : ACT_L;
        auto g = q.path({{X(34), 48}, {X(38), 22}, {X(76), 10}, {X(120), 11}, {X(127), 11}, {X(129), 15}, {X(129), 21}, {X(129), 40}, {X(60), 46}, {X(34), 48}}, true);
        q.shape(g.Get(), a == mark && blink ? kGold : lit(a) ? 0xD9E4EF : 0x4C6079, a == mark ? kGold : 0x7C92AB, a == mark ? 2.6f : 1.2f);
        q.text(s ? L"R" : L"L", X(84) - 20, 20, 40, 11.5f, lit(a) || (a == mark && blink) ? 0x14263A : 0xEAF0F7, 1, true);
    }
    auto body = q.path({{58, 32}, {88, 24}, {118, 26}, {150, 26}, {182, 26}, {212, 24}, {242, 32}, {282, 43}, {298, 92}, {293, 134}, {289, 168}, {256, 176}, {236, 158},
                        {218, 142}, {196, 139}, {150, 139}, {104, 139}, {82, 142}, {64, 158}, {44, 176}, {11, 168}, {7, 134}, {2, 92}, {18, 43}, {58, 32}}, true);
    q.shape(body.Get(), 0x2B3F56, 0x7C92AB, 1.6f);
    q.disc(76, 86, 36, 0x1F3044); q.ring(76, 86, 36, 0x4A617B, 1);
    const int dir = (int)(on & 15), md = mark >= ACT_UP && mark <= ACT_RIGHT ? 1 << mark : 0;
    q.cross(76, 86, 28, 9.5f, 0x5B7089, 0x93A8BF, 0xF1F6FB, dir, 1.1f);
    if (md) q.cross(76, 86, 28, 9.5f, 0x5B7089, 0x93A8BF, blink || !ask ? kGold : mix(kGold, 0x5B7089, .6f), md, 0);
    static const float at[6][3] = {{187, 116, 14}, {219, 102, 14}, {251, 86, 14}, {178, 83, 10}, {206, 70, 10}, {234, 56, 10}};
    static const wchar_t* const name[6] = {L"A", L"B", L"C", L"X", L"Y", L"Z"};
    for (int i = 0; i < 6; ++i) {
        const int a = ACT_A + i;
        const float X = at[i][0], Y = at[i][1], r = at[i][2];
        q.disc(X, Y + 1.5f, r + 1.5f, 0x16263A);
        if (lit(a)) q.disc(X, Y, r + 5, 0xFFFFFF, .28f);
        q.disc(X, Y, r, color(a));
        q.ring(X, Y, a == mark ? r + 3.2f : r, a == mark ? kGold : mix(action_color(a), 0xFFFFFF, .35f), a == mark ? 2.6f : 1);
        q.text(name[i], X - r, Y, 2 * r, r * 1.15f, a == ACT_B || lit(a) || (a == mark && blink) ? 0x14263A : 0xFFFFFF, 1, true);
    }
    if (lit(ACT_START)) q.box(121, 100, 42, 24, 12, 0xFFFFFF, .28f);
    q.box(125, 104, 34, 16, 8, color(ACT_START));
    q.frame(125, 104, 34, 16, 8, mark == ACT_START ? kGold : 0xE39A95, mark == ACT_START ? 2.6f : 1);
    q.text(L"START", 126, 112, 32, 8.5f, lit(ACT_START) || (mark == ACT_START && blink) ? 0x14263A : 0xFFFFFF, 1, true);
}
static void action_label(Pen& p, int a, float x, float cy, float room, bool sel) {
    const uint32_t ink = sel ? 0xFFFFFF : kInk;
    if (a <= ACT_RIGHT) { p.cross(x + 7, cy, 6.5f, 2.3f, 0x5B7089, 0, kInk, 1 << a, 0); p.text(T(kActionName[a]), x + 18, cy, room - 18, 11, ink); return; }
    if (a <= ACT_START) {
        static const wchar_t* const n[] = {L"A", L"B", L"C", L"X", L"Y", L"Z", L"L", L"R"};
        const uint32_t c = mix(action_color(a), 0x24374C, .12f);
        if (a == ACT_START) { p.box(x, cy - 5, 26, 10, 5, c); p.text(L"START", x + 1, cy, 24, 6.8f, 0xFFFFFF, 1, true); return; }
        if (a >= ACT_L) p.box(x, cy - 5, 14, 10, 3, c); else p.disc(x + 7, cy, 6.6f, c);
        p.text(n[a - ACT_A], x - 3, cy, 20, 9, a == ACT_B ? 0x14263A : 0xFFFFFF, 1, true);
        if (a == ACT_C || a == ACT_B) p.text(a == ACT_C ? T(L"確定") : T(L"取消"), x + 18, cy, room - 18, 11, ink);
        return;
    }
    p.text(T(kActionName[a]), x, cy, room, 11, ink);
}
static float hint(Pen& p, float x, float cy, const PadConf* c, int code, const wchar_t* key, const std::wstring& what) {       // a small cap and what it does
    const float s = 7.5f;
    const float w = key ? p.wide(key, s) + 7 : std::max(13.f, glyph(p, c, code, s, 0, 0, 70, kInk, false) + 6);
    p.box(x, cy - 6, w, 12, 2.5f, 0x24405F); p.frame(x, cy - 6, w, 12, 2.5f, 0x3D5D80, .6f);
    if (key) p.text(key, x, cy, w, s, kInk, 1); else glyph(p, c, code, s, x + w / 2, cy, w - 4, kInk, true);
    return x + w + 4 + p.text(what, x + w + 4, cy, 200, 8.8f, kDim) + 11;
}

void keys_draw(ID2D1DeviceContext* d, IDWriteFactory* write, float width, float height, const std::wstring& note) {
    const float k = std::min(height / 360, width / 480), W = std::min(width / k, 640.f), H = 360;
    Pen p(d, write, k, (width - W * k) / 2, (height - H * k) / 2);
    g_spots.clear();
    auto spot = [&](float x, float y, float w, float h, int zone, int at, int slot = -1) { g_spots.push_back({p.r(x, y, w, h), zone, at, slot}); };
    g_wide = W > 590;
    p.box(4, 4, W - 8, H - 8, 9, kPanel, .97f);
    p.frame(4, 4, W - 8, H - 8, 9, 0x3A5A7E, 1);
    const float L = 14, R = W - 14;

    // the title, and a tab for each device
    const float tx = L + p.text(T(L"按鍵設定"), L, 21, 130, 15.5f, kGold, 0, true) + 12;
    const PadConf* hc = g_by && connected(g_by) ? g_by : nullptr;
    const int pc = hc ? nav_code(*hc, N_PREV) : -1, nc = hc ? nav_code(*hc, N_NEXT) : -1;
    auto side = [&](float x, int code, const wchar_t* key) {
        p.box(x, 14, 18, 14, 3, 0x24405F); p.frame(x, 14, 18, 14, 3, 0x3D5D80, .6f);
        if (hc && code >= 0) glyph(p, hc, code, 8, x + 9, 21, 15, kDim, true); else p.text(key, x, 21, 18, 8, kDim, 1);
    };
    const int nt = (int)g_tabs.size();
    std::vector<std::wstring> names;
    std::vector<float> ws;
    float all = 0;
    for (PadConf* c : g_tabs) {
        std::wstring s = c ? pad_title(*c) : T(L"鍵盤");
        if (s.size() > 22) s = s.substr(0, 21) + L"…";
        if (c && !connected(c)) s += T(L"（未連接）");
        names.push_back(s); ws.push_back(p.wide(s, 10.5f, true) + 20); all += ws.back() + 4;
    }
    const float room = R - tx - 48, squeeze = std::min(1.f, (room - 4 * nt) / std::max(1.f, all - 4 * nt));
    float x = tx;
    side(x, pc, L"Q"); x += 24;
    for (int i = 0; i < nt; ++i) {
        const bool on = g_tabs[i] == g_tab;
        const float w = ws[i] * squeeze;
        p.box(x, 11, w, 20, 5, on ? kSel : kBox);
        p.frame(x, 11, w, 20, 5, on ? kGold : kLine, on ? 1.1f : .7f);
        p.text(names[i], x + 5, 21, w - 10, 10.5f, on ? 0xFFFFFF : kDim, 1, on);
        spot(x, 11, w, 20, S_TAB, i);
        x += w + 4;
    }
    side(x + 2, nc, L"E");

    // on the right the game's buttons, on the left the drawing and below it the functions
    const float top = 39, bottom = 302, rh = 18.4f, gw = g_wide ? 288.f : 226.f, gx = R - gw, lw = gx - 10 - L;
    const int cols = g_wide ? 2 : 1, rows = kProg / cols;
    const float fh = 20 + rows * rh, fy = bottom - fh;
    uint32_t on = input_actions(g_pads);
    const auto& t = binds();
    const int mark = g_guide.on() ? g_guide.step : action();
    auto row = [&](int a, float rx, float ry, float rw, float label) {
        const int zone = a < kGame ? Z_GAME : Z_PROG, at = a < kGame ? a : a - kGame;
        const bool here = !g_guide.on() ? g_zone == zone && g_at == at : g_guide.step == a;
        if (here) p.box(rx - 4, ry + .4f, rw + 8, rh - .8f, 4, 0x1F4467);
        action_label(p, a, rx, ry + rh / 2, label - 4, here);
        const float cw = (rw - label - 4) / 2;
        for (int s = 0; s < 2; ++s) {
            const float X = rx + label + s * (cw + 4), Y = ry + 1.7f, h = rh - 3.4f;
            const bool sel = here && (g_guide.on() ? !s : g_slot == s);
            if (sel && (g_wait || g_guide.on())) {
                const bool lit = GetTickCount64() / 350 % 2 == 0;
                p.box(X, Y, cw, h, 3.5f, lit ? kGold : kSel); p.text(T(L"請按…"), X + 2, Y + h / 2, cw - 4, h * .58f, lit ? 0x14263A : 0xFFFFFF, 1, true);
            } else cap(p, g_tab, t[a][s], X, Y, cw, h, sel, on >> a & 1);
            spot(X, ry, cw, rh, zone, at, s);
        }
    };
    p.box(gx, top, gw, bottom - top, 6, kBox, .75f);
    p.text(T(L"遊戲按鍵"), gx + 9, top + 11.5f, 100, 10, kGold, 0, true);
    const float gl = g_wide ? 74.f : 56.f, gc = (gw - 18 - gl - 4) / 2;
    p.text(T(L"主要"), gx + 9 + gl, top + 11.5f, gc, 8.5f, kDim, 1); p.text(T(L"備用"), gx + 13 + gl + gc, top + 11.5f, gc, 8.5f, kDim, 1);
    for (int a = 0; a < kGame; ++a) row(a, gx + 9, top + 21 + a * rh, gw - 18, gl);

    p.box(L, fy, lw, fh, 6, kBox, .75f);
    p.text(T(L"程式功能"), L + 9, fy + 10.5f, 100, 10, kGold, 0, true);
    const float cw = (lw - 18 - (cols - 1) * 10) / cols;
    for (int i = 0; i < kProg; ++i) row(kGame + i, L + 9 + i / rows * (cw + 10), fy + 18.5f + i % rows * rh, cw, g_wide ? 51.f : 60.f);

    // the drawing with, below it, what matters most
    const float dh = fy - 6 - top, foot = 19, dk = std::min((lw - 16) / 300, (dh - foot - 6) / 176);
    p.box(L, top, lw, dh, 6, kBox, .75f);
    saturn(p, L + (lw - 300 * dk) / 2, top + 4 + (dh - foot - 6 - 176 * dk) / 2, dk, on, mark, g_guide.on() || g_wait);
    if (g_guide.on()) {
        const wchar_t* const ask = g_tab ? T(L"請按手把上要當作「%ls」的按鍵") : T(L"請按鍵盤上要當作「%ls」的按鍵");
        wchar_t s[200];
        swprintf(s, 200, ask, T(kActionName[g_guide.step]));
        p.box(L + 5, top + dh - foot - 3, lw - 10, foot, 4, 0x3B3216); p.frame(L + 5, top + dh - foot - 3, lw - 10, foot, 4, kGold, .9f);
        p.text(std::wstring(s), L + 9, top + dh - foot / 2 - 3, lw - 18, 10.5f, 0xFFF0C4, 1, true);
    } else {
        const PadConf* c = g_tab;
        auto first = [&](int a) { return t[a][0] != none() ? t[a][0] : t[a][1]; };
        const float cy = top + dh - foot / 2 - 2;
        const std::wstring ok = T(L"確定"), no = T(L"取消"), where = c && (c->type == PT_SWITCH || c->type == PT_JOYCON) ? T(L"（看位置，不看字）") : L"";
        const float s = 10, g1 = glyph(p, c, first(ACT_C), s, 0, 0, 60, kInk, false), g2 = glyph(p, c, first(ACT_B), s, 0, 0, 60, kInk, false), w1 = p.wide(ok, s), w2 = p.wide(no, s), w3 = p.wide(where, s * .85f);
        float X = L + (lw - (g1 + g2 + w1 + w2 + w3 + 26)) / 2;
        glyph(p, c, first(ACT_C), s, X + g1 / 2, cy, g1 + 1, kInk, true); X += g1 + 5; p.text(ok, X, cy, 99, s, kDim); X += w1 + 16;
        glyph(p, c, first(ACT_B), s, X + g2 / 2, cy, g2 + 1, kInk, true); X += g2 + 5; p.text(no, X, cy, 99, s, kDim); X += w2; p.text(where, X, cy, 160, s * .85f, kDim);
    }

    // the dead zone, and the buttons
    const float by = bottom + 5, bh = 23, bc = by + bh / 2;
    auto button = [&](const std::wstring& s, float X, float w, bool sel, int zone, int at) {
        p.box(X, by, w, bh, 5, sel ? kSel : 0x24405F); p.frame(X, by, w, bh, 5, sel ? kGold : 0x3D5D80, sel ? 1.3f : .8f);
        p.text(s, X + 5, bc, w - 10, 11, sel ? 0xFFFFFF : kInk, 1, sel);
        spot(X, by, w, bh, zone, at);
    };
    const float bw = (gw - 12) / 3;
    if (g_guide.on()) {
        // held for longer an input means one of the other three: the bar shows which
        const uint64_t ms = g_guide.in.code >= 0 ? GetTickCount64() - g_guide.in.since : 0;
        const wchar_t* const name[3] = {T(L"略過"), T(L"上一個"), T(L"取消設定")};
        const int now = ms >= Guide::CANCEL_MS ? 2 : ms >= Guide::BACK_MS ? 1 : ms >= Guide::SKIP_MS ? 0 : -1;
        for (int i = 0; i < 3; ++i) button(name[i], gx + i * (bw + 6), bw, now == i, S_SKIP + i, 0);
        wchar_t s[64];
        swprintf(s, 64, L"%d / %d", g_guide.step + 1, (int)Guide::kSteps);
        p.text(s, L + 4, bc, 44, 10.5f, kGold);
        const float bx = L + 52, blen = lw - 56;
        p.box(bx, bc - 3, blen, 6, 3, 0x0B1A2B);
        const float part = g_tab && ms > 150 ? std::min(1.f, ms / (float)Guide::CANCEL_MS) : g_guide.step / (float)Guide::kSteps;
        if (part > 0) p.box(bx, bc - 3, std::max(6.f, blen * part), 6, 3, g_tab && ms > 150 ? 0x5C9BDD : kGold);
    } else {
        const wchar_t* const name[BARS] = {T(L"依序設定"), T(L"恢復預設"), T(L"返回")};
        for (int i = 0; i < BARS; ++i) button(name[i], gx + i * (bw + 6), bw, g_zone == Z_BAR && g_at == i, Z_BAR, i);
        if (has_stick(g_tab)) {
            const bool sel = g_zone == Z_STICK;
            p.box(L, by, lw, bh, 5, sel ? 0x1F4467 : kBox, sel ? 1.f : .75f); if (sel) p.frame(L, by, lw, bh, 5, kGold, 1.3f);
            p.text(T(L"搖桿推多少才動"), L + 9, bc, lw - 128, 10.5f, sel ? 0xFFFFFF : kInk);
            wchar_t s[32];
            swprintf(s, 32, L"%d%%", g_conf.deadzone);
            const float vx = L + lw - 112;
            p.text(L"◀", vx, bc, 14, 9, sel ? kGold : kDim, 1); p.text(s, vx + 14, bc, 32, 10.5f, kGold, 1, true); p.text(L"▶", vx + 46, bc, 14, 9, sel ? kGold : kDim, 1);
            spot(vx - 4, by, 34, bh, Z_STICK, 0, -1); spot(vx + 30, by, 34, bh, Z_STICK, 0, 1); spot(L, by, lw, bh, Z_STICK, 0, 0);
            float st[4] = {};
            for (auto& q : g_pads) if (q.conf == g_tab) for (int i = 0; i < 4; ++i) if (std::fabs(q.stick[i]) > std::fabs(st[i])) st[i] = q.stick[i];
            for (int i = 0; i < (g_tab->type == PT_OTHER ? 1 : 2); ++i) {
                const float cx = L + lw - 38 + i * 24, r = 9.5f, a = st[2 * i], b = st[2 * i + 1], len = std::max(1.f, std::sqrt(a * a + b * b));
                p.disc(cx, bc, r, 0x0B1A2B); p.ring(cx, bc, r, 0x5E7792, .7f);
                p.disc(cx, bc, r * g_conf.deadzone / 100, 0x3D5D80, .9f);
                const bool out = std::sqrt(a * a + b * b) >= g_conf.deadzone / 100.f;
                p.disc(cx + a / len * r, bc - b / len * r, 2.2f, out ? kGold : kDim);
            }
        }
    }

    // what does what, in the words of the device in the player's hands
    const float hy = 344;
    x = L + 2;
    if (!note.empty() && !keys_busy()) p.text(note, x, hy, R - x, 10, kGold, 0, true);
    else if (g_guide.on()) {
        x = hint(p, x, hy, nullptr, 0, L"PgDn", T(L"略過")); x = hint(p, x, hy, nullptr, 0, L"PgUp", T(L"上一個")); x = hint(p, x, hy, nullptr, 0, L"Esc", T(L"取消"));
        if (g_tab) p.text(T(L"按住手把任一鍵：1 秒略過，2 秒上一個，3 秒取消"), x, hy, R - x, 8.8f, kDim);
    } else if (g_wait) {
        x = hint(p, x, hy, nullptr, 0, L"Esc", T(L"取消"));
        wchar_t s[100];
        const ULONGLONG now = GetTickCount64();
        swprintf(s, 100, T(L"不按的話 %d 秒後自動取消"), g_wait_end > now ? (int)((g_wait_end - now + 999) / 1000) : 0);
        p.text(s, x, hy, R - x, 8.8f, kDim);
    } else {
        if (hc) {
            x = hint(p, x, hy, hc, nav_code(*hc, N_OK), nullptr, T(L"變更"));
            if (nav_code(*hc, N_CLEAR) >= 0) x = hint(p, x, hy, hc, nav_code(*hc, N_CLEAR), nullptr, T(L"清除"));
            x = hint(p, x, hy, hc, nav_code(*hc, N_BACK), nullptr, T(L"返回"));
        } else {
            x = hint(p, x, hy, nullptr, 0, L"Enter", T(L"變更")); x = hint(p, x, hy, nullptr, 0, L"Delete", T(L"清除"));
            x = hint(p, x, hy, nullptr, 0, L"Esc", T(L"返回")); x = hint(p, x, hy, nullptr, 0, L"Q  E", T(L"切換裝置"));
        }
        p.text(T(L"滑鼠：左鍵變更，右鍵清除"), x, hy, R - x, 8.8f, 0x6F87A0, 2);
    }
}
