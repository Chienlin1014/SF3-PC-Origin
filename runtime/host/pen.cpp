#include "pen.h"
#include "ui.h"
#include <unordered_map>
std::string* g_pen_log;
uint32_t mix(uint32_t a, uint32_t b, float t) {
    auto c = [&](int s) { return (uint32_t)std::lround((a >> s & 255) * (1 - t) + (b >> s & 255) * t) << s; };
    return c(16) | c(8) | c(0);
}

IDWriteTextLayout* Pen::layout(const std::wstring& s, float size, bool bold, float& width, float room) {
    struct Made { ComPtr<IDWriteTextLayout> l; float w; };
    static std::unordered_map<std::wstring, Made> all;
    static std::unordered_map<int, ComPtr<IDWriteTextFormat>> formats;
    const int px = (int)std::lround(size * k * 8), kind = px * 4 + bold * 2 + (g_ui != 0);
    const std::wstring key = s + L'\1' + std::to_wstring(kind) + L'\1' + std::to_wstring((int)(room * k));
    if (auto it = all.find(key); it != all.end()) { width = it->second.w / k; return it->second.l.Get(); }
    if (all.size() > 1500) all.clear();             // values that change, other window sizes
    if (formats.size() > 200) formats.clear();
    auto& t = formats[kind];
    if (!t) {
        w->CreateTextFormat(ui_font(), nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, std::max(1, px) / 8.f, ui_locale(), &t);
        if (t) t->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    Made m{};
    if (t) w->CreateTextLayout(s.c_str(), (UINT32)s.size(), t.Get(), room > 0 ? room * k : 9999, 999, &m.l);
    if (m.l) {
        if (room > 0) m.l->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        DWRITE_TEXT_METRICS q{};
        m.l->GetMetrics(&q);
        m.w = q.widthIncludingTrailingWhitespace;
    }
    width = m.w / k;
    return (all[key] = m).l.Get();
}
static void said(const char* what, const D2D1_RECT_F& r, float px, float squeeze, const std::wstring& s) {
    char u[1200] = "", n[1400];
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, u, sizeof u, nullptr, nullptr);
    std::snprintf(n, sizeof n, "%s\t%.1f\t%.1f\t%.1f\t%.1f\t%.2f\t%.2f\t%s\n", what, r.left, r.top, r.right, r.bottom, px, squeeze, u);
    *g_pen_log += n;
}
float Pen::text(const std::wstring& s, float x, float cy, float room, float size, uint32_t rgb, int align, bool bold, float a) {
    float n;
    const float asked = size;
    auto l = layout(s, size, bold, n);
    if (n > room && n > 0) { size = std::max(size * room / n * .99f, size * .5f); l = layout(s, size, bold, n); }
    if (!l) return 0;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    const float at = align == 1 ? x + (room - n) / 2 : align == 2 ? x + room - n : x;
    d->DrawTextLayout({ox + at * k, oy + cy * k - m.height / 2}, l, ink(rgb, a), D2D1_DRAW_TEXT_OPTIONS_NONE);
    if (g_pen_log) said("text", {ox + at * k, oy + (cy - size * .5f) * k, ox + (at + n) * k, oy + (cy + size * .5f) * k}, size * k, size / asked, s);
    return n;
}
void Pen::lines(const std::wstring& s, float x, float cy, float room, float size, uint32_t rgb) {
    float n;
    auto l = layout(s, size, false, n, room);
    if (!l) return;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    d->DrawTextLayout({ox + x * k, oy + cy * k - m.height / 2}, l, ink(rgb), D2D1_DRAW_TEXT_OPTIONS_NONE);
    if (g_pen_log) said("text", {ox + x * k, oy + cy * k - m.height / 2, ox + (x + n) * k, oy + cy * k + m.height / 2}, size * k, 1, s);
}

float glyph(Pen& p, const PadConf* c, int code, float size, float cx, float cy, float room, uint32_t ink, bool draw) {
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
float hint(Pen& p, float x, float cy, const PadConf* c, int code, const wchar_t* key, const std::wstring& what) {       // a small cap and what it does
    const float s = 7.5f;
    const float w = key ? p.wide(key, s) + 7 : std::max(13.f, glyph(p, c, code, s, 0, 0, 70, kInk, false) + 6);
    p.box(x, cy - 6, w, 12, 2.5f, 0x24405F); p.frame(x, cy - 6, w, 12, 2.5f, 0x3D5D80, .6f);
    if (key) p.text(key, x, cy, w, s, kInk, 1); else glyph(p, c, code, s, x + w / 2, cy, w - 4, kInk, true);
    return x + w + 4 + p.text(what, x + w + 4, cy, 200, 8.8f, kDim) + 11;
}
